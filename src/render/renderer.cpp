#include "render/renderer.h"
#include "core/log.h"
#include "render/clock.h"
#include "render/dump.h"
#include "render/enhance.h"
#include "render/executor.h"
#include "render/interpolate.h"
#include "render/overlay.h"
#include "render/picture.h"
#include "render/pipelines.h"
#include "render/present.h"
#include "render/profile.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <pthread.h>
#include <sys/prctl.h>
#include <thread>

namespace xmn::render {
using d3d9::CommandType;
using d3d9::Frame;
using log::Cat;
namespace {
// One recorded picture may wait while another is executed; a longer queue would only add delay between input and picture.
constexpr size_t kWaitingFrames = 1, kSpareFrames = 6;
constexpr int64_t kWarmBudget = 2'000'000;         // per picture, for pipelines of earlier runs
constexpr int64_t kIdleBudget = 8'000'000;         // while no frame is waiting
constexpr int64_t kLossWindow = 600'000'000'000;   // A picture that crashes the driver does so again after every recovery, about every 30 s:
constexpr int kMaxLosses = 1;                     // one new start in ten minutes, then no picture rather than a fault loop

bool answers_the_game(const Frame& f) {
    for (const auto& c : f.commands) if (c.type == CommandType::ReadTexture || c.type == CommandType::QueryBegin) return true;
    return false;
}

bool draws_something(const Frame& f) {
    return !f.draws.empty() || std::ranges::any_of(f.commands, [](const auto& c) {
        return c.type == CommandType::Clear || c.type == CommandType::StretchRect || c.type == CommandType::ColorFill;
    });
}

class RendererImpl final : public Renderer {
public:
    explicit RendererImpl(const RendererDesc& d)
        : desc_(d), settings_(d.settings), cache_(d.cache_dir, std::clamp(std::thread::hardware_concurrency() / 4, 1u, 4u)), executor_(cache_) {}

    ~RendererImpl() override {
        {
            const std::lock_guard lock(mutex_);
            stop_ = true;
        }
        wake_.notify_all();
        space_.notify_all();
        wait_for([this] { return finished_; });
        if (thread_.joinable()) thread_.join();
    }

    bool start(std::string& error) {
        thread_ = std::thread([this] { run(); });
        wait_for([this] { return started_ || finished_; });
        const std::lock_guard lock(mutex_);
        error = start_error_;
        return started_;
    }

    // ---- FrameSink, guest threads
    void submit(std::unique_ptr<Frame> frame) override {
        cache_.announce(*frame);
        std::unique_lock lock(mutex_);
        space_.wait(lock, [&] { return stop_ || queue_.size() < kWaitingFrames; });
        if (finished_) {                           // nobody will execute it; at least nobody waits for it either
            for (const auto& c : frame->commands) if (c.type == CommandType::ReadTexture) c.result->set_value({});
            return;
        }
        queue_.push_back(std::move(frame));
        lock.unlock();
        wake_.notify_all();
    }
    std::unique_ptr<Frame> recycle() override {
        {
            const std::lock_guard lock(mutex_);
            if (!spare_.empty()) {
                std::unique_ptr<Frame> f = std::move(spare_.back());
                spare_.pop_back();
                return f;
            }
        }
        return std::make_unique<Frame>();
    }
    gpu::DeviceInfo device_info() const override { return info_; }
    void video_mode(uint32_t width, uint32_t height, bool) override {
        const std::lock_guard lock(mutex_);
        game_width_ = int(width);
        game_height_ = int(height);
    }

    // ---- main thread
    void set_settings(const Settings& s) override {
        const std::lock_guard lock(mutex_);
        settings_ = s;
        settings_changed_ = true;
    }
    void window_resized(int width, int height) override {
        {
            const std::lock_guard lock(mutex_);
            if (width == window_width_ && height == window_height_) return;
            window_width_ = width;
            window_height_ = height;
            resized_ = redraw_ = true;
        }
        wake_.notify_all();
    }
    void set_active(bool visible, bool focused) override {
        {
            const std::lock_guard lock(mutex_);
            redraw_ |= visible && !visible_;
            visible_ = visible;
            focused_ = focused;
        }
        wake_.notify_all();
    }
    PictureRect picture() const override {
        const std::lock_guard lock(mutex_);
        const int w = picture_width_ ? picture_width_ : game_width_, h = picture_height_ ? picture_height_ : game_height_;
        PictureRect r = fit_picture(window_width_, window_height_, w, h);
        r.game_width = game_width_ ? game_width_ : w;
        r.game_height = game_height_ ? game_height_ : h;
        return r;
    }
    FrameStats take_stats() override {
        const std::lock_guard lock(mutex_);
        FrameStats s = std::exchange(stats_, {});
        if (s.presents) { s.cpu_ms /= double(s.presents); s.gpu_ms /= double(s.presents); }
        s.draws = stats_.draws = last_.draws;
        s.passes = stats_.passes = last_.passes;
        s.uploaded_bytes = last_.uploaded_bytes;
        s.video_memory = last_.video_memory;
        s.passes_gpu = last_.passes_gpu;
        return s;
    }
    const gpu::DeviceInfo& info() const override { return info_; }
    bool lost() const override { return lost_; }

    bool save_picture(const std::filesystem::path& path, bool window, uint64_t from) override {
        Request r;
        r.window = window;
        r.from = from;
        return ask(picture_request_, r) && save_png(r.picture, path);
    }
    bool dump_frame(const std::filesystem::path& folder) override {
        Request r;
        r.folder = folder;
        return ask(dump_request_, r) && r.ok;
    }

    bool overlay_event(const void* event) override { return overlay_.event(*static_cast<const SDL_Event*>(event)); }
    void toggle_overlay() override { overlay_.toggle(); wake_.notify_all(); }
    void set_status_text(std::string text) override {
        const std::lock_guard lock(mutex_);
        status_ = std::move(text);
    }

private:
    struct Request { bool window = false, done = false, ok = false; uint64_t from = 0; std::filesystem::path folder; Picture picture; };

    // Waits until the render thread did something. SDL creates OpenGL contexts on the main thread, so that thread keeps serving SDL.
    template <class P> void wait_for(P done) {
        const bool pump = desc_.window && SDL_IsMainThread();
        std::unique_lock lock(mutex_);
        while (!done()) {
            if (!pump) { answer_.wait(lock); continue; }
            lock.unlock();
            SDL_PumpEvents();
            lock.lock();
            answer_.wait_for(lock, std::chrono::milliseconds(1), done);
        }
    }
    bool ask(Request*& slot, Request& r) {
        const std::lock_guard one(request_mutex_);
        std::unique_lock lock(mutex_);
        slot = &r;
        redraw_ = true;
        wake_.notify_all();
        answer_.wait_for(lock, std::chrono::seconds(r.folder.empty() ? 10 : 60), [&] { return r.done || finished_; });
        slot = nullptr;
        return r.done;
    }

    void run();
    bool open_device(std::string& error);
    void close_device();
    void recover();
    void idle();
    void process(std::unique_ptr<Frame>);
    void repeat();                                 // the held frame again, at a new moment or with other overlay settings
    void present(gpu::Texture* picture, const Frame*);
    void configure_enhancer();
    void compose(gpu::Texture* target, gpu::ColorSpace);
    void execute_shown(bool replay);
    void apply_settings();
    void finish_picture(int64_t begun, bool game_frame);
    void give_back(std::unique_ptr<Frame>);
    void drop_history();
    bool interpolating() const { return settings_now_.graphics().frame_interpolation; }
    bool keeps_frames() const { return interpolating() || overlay_.visible(); }

    const RendererDesc desc_;
    gpu::DeviceInfo info_;
    std::atomic<bool> lost_{false};

    // Shared, under mutex_.
    mutable std::mutex mutex_;
    std::condition_variable wake_, space_, answer_;
    std::deque<std::unique_ptr<Frame>> queue_;
    std::vector<std::unique_ptr<Frame>> spare_;
    Settings settings_;
    std::string start_error_, status_;
    bool stop_ = false, started_ = false, finished_ = false;
    bool settings_changed_ = true, resized_ = false, redraw_ = false, visible_ = true, focused_ = true;
    int window_width_ = 0, window_height_ = 0, game_width_ = 0, game_height_ = 0, picture_width_ = 0, picture_height_ = 0;
    FrameStats stats_, last_;
    uint64_t last_number_ = 0;                        // render thread: the game picture shown last
    Request *picture_request_ = nullptr, *dump_request_ = nullptr;
    std::mutex request_mutex_;                     // one request at a time

    // Render thread.
    PipelineCache cache_;
    Executor executor_;
    Presenter presenter_;
    Overlay overlay_;
    Interpolator interpolator_;
    StepClock step_clock_;
    Pacer pacer_;
    std::unique_ptr<gpu::Device> device_;
    Enhancer enhancer_{executor_, cache_};
    bool enhanced_ = false;                        // Classic never calls the enhancer
    Settings settings_now_;
    std::unique_ptr<Frame> previous_, current_;    // the last two steps, while something may draw them again
    bool matched_ = false;                         // interpolator_ knows previous_ and current_
    bool repeatable_ = false, partial_ = false;    // current_ is all of its picture; a partial list came after the last picture
    float shown_position_ = 1;
    gpu::Ref<gpu::Texture> last_picture_, offscreen_;
    std::array<uint16_t, 768> gamma_{};
    bool has_gamma_ = false, visible_now_ = true, queries_ = false;
    PictureRect rect_;
    int window_now_width_ = 0, window_now_height_ = 0;
    int64_t last_present_ = 0, interval_ = 0;
    std::vector<int64_t> losses_;
    std::thread thread_;
};

// ---- device ----------------------------------------------------------------------------------------------------
bool RendererImpl::open_device(std::string& error) {
    gpu::DeviceDesc d;
    d.window = desc_.window;
    d.cache_dir = desc_.cache_dir.string();
    d.vsync = settings_now_.vsync;
    d.hdr = settings_now_.hdr;
    d.validation = desc_.validation;
    device_ = gpu::create_device(desc_.api, d, error);
    if (!device_) return false;
    cache_.set_device(device_.get());
    executor_.set_device(device_.get());
    return true;
}

void RendererImpl::close_device() {
    last_picture_ = {};
    offscreen_ = {};
    presenter_.reset();
    overlay_.reset();
    enhancer_.device_lost();
    executor_.set_device(nullptr);
    cache_.set_device(nullptr);
    device_.reset();
}

void RendererImpl::recover() {
    const int64_t now = now_ns();
    losses_.push_back(now);
    std::erase_if(losses_, [&](int64_t t) { return now - t > kLossWindow; });
    log::warn(Cat::Renderer, "the graphics device was lost; opening it again");
    close_device();
    std::string error = "it was lost too often";
    if (losses_.size() <= size_t(kMaxLosses) && open_device(error)) {
        configure_enhancer();
        if (window_now_width_ > 0) device_->window_resized(uint32_t(window_now_width_), uint32_t(window_now_height_));
        return;
    }
    log::error(Cat::Renderer, "no picture any more: {}", error);
    drop_history();
    lost_ = true;
}

// ---- the thread --------------------------------------------------------------------------------------------------
void RendererImpl::run() {
    pthread_setname_np(pthread_self(), "render");
    prctl(PR_SET_TIMERSLACK, 1);
    {
        const std::lock_guard lock(mutex_);
        settings_now_ = settings_;
    }
    std::string error;
    if (!open_device(error)) {
        const std::lock_guard lock(mutex_);
        start_error_ = error.empty() ? "the graphics device cannot be opened" : error;
        finished_ = true;
        answer_.notify_all();
        return;
    }
    {
        const std::lock_guard lock(mutex_);
        info_ = device_->info();
        started_ = true;
    }
    answer_.notify_all();

    for (;;) {
        std::unique_ptr<Frame> frame;
        bool again = false;
        {
            std::unique_lock lock(mutex_);
            const bool frozen = overlay_.frozen() && current_ && repeatable_ && !stop_;
            const auto ready = [&] { return stop_ || redraw_ || (!queue_.empty() && !frozen); };
            if (!ready()) {
                const bool moving = current_ && repeatable_ && previous_ && interpolating() && shown_position_ < 1;
                if (!lost_ && (frozen || moving)) again = true;
                else if (!lost_ && (queries_ || cache_.warm_pending())) {
                    lock.unlock();
                    idle();
                    continue;
                } else wake_.wait(lock, ready);
            }
            if (!again) {
                if (!queue_.empty() && !frozen) {
                    frame = std::move(queue_.front());
                    queue_.pop_front();
                } else if (stop_) break;
                redraw_ = false;                   // without a new frame the last one is drawn again
            }
        }
        space_.notify_one();
        if (lost_) {
            if (frame) { executor_.answer_with_nothing(*frame); give_back(std::move(frame)); }
            continue;
        }
        apply_settings();
        if (frame) process(std::move(frame));
        else repeat();
        if (device_->lost()) recover();
        else cache_.save_if_changed();
    }
    drop_history();
    executor_.release_held();
    if (device_) close_device();
    {
        const std::lock_guard lock(mutex_);
        finished_ = true;
    }
    answer_.notify_all();
}

void RendererImpl::apply_settings() {
    bool vsync_changed = false, settings_changed = false, resized = false, was_interpolating = interpolating();
    bool focused;
    {
        const std::lock_guard lock(mutex_);
        if (settings_changed_) {
            vsync_changed = settings_.vsync != settings_now_.vsync;
            settings_now_ = settings_;
            settings_changed_ = false;
            settings_changed = true;
        }
        resized = std::exchange(resized_, false);
        window_now_width_ = window_width_;
        window_now_height_ = window_height_;
        visible_now_ = visible_;
        focused = focused_;
    }
    if (settings_changed) {
        // These options need passes of their own; the others are part of the game's draws or of the presentation.
        const Graphics &g = settings_now_.graphics(), classic;
        enhanced_ = g.post_aa != classic.post_aa || g.contact_shadows || g.ambient_occlusion != classic.ambient_occlusion || g.reflections != classic.reflections ||
                    g.global_illumination != classic.global_illumination || g.volumetrics != classic.volumetrics || g.bloom > 0 || g.tone_map != classic.tone_map ||
                    g.soft_particles || g.sharpening > 0 || g.shadows != classic.shadows || g.improved_ice;
        configure_enhancer();
    }
    if (vsync_changed) device_->set_vsync(settings_now_.vsync);
    if (resized) device_->window_resized(uint32_t(std::max(window_now_width_, 0)), uint32_t(std::max(window_now_height_, 0)));
    if (was_interpolating && !interpolating()) { give_back(std::move(previous_)); matched_ = false; }
    int limit = settings_now_.fps_limit;
    if (!visible_now_) limit = settings_now_.background_fps > 0 ? settings_now_.background_fps : 30;
    else if (!focused && settings_now_.background_fps > 0) limit = limit > 0 ? std::min(limit, settings_now_.background_fps) : settings_now_.background_fps;
    interval_ = limit > 0 ? 1'000'000'000 / limit : 0;
}

void RendererImpl::idle() {
    if (std::exchange(queries_, false)) executor_.poll_queries(true);
    if (cache_.warm_pending()) {
        const int64_t begun = now_ns();
        device_->begin_frame();
        while (cache_.warm_one() && now_ns() - begun < kIdleBudget) {}
        device_->end_frame();
    }
    if (device_->lost()) recover();
}

void RendererImpl::give_back(std::unique_ptr<Frame> f) {
    if (!f) return;
    f->clear();
    const std::lock_guard lock(mutex_);
    if (spare_.size() < kSpareFrames) spare_.push_back(std::move(f));
}

void RendererImpl::drop_history() {
    give_back(std::move(previous_));
    give_back(std::move(current_));
    matched_ = repeatable_ = false;
}

void RendererImpl::process(std::unique_ptr<Frame> frame) {
    device_->begin_frame();
    const int64_t begun = thread_cpu_ns();
    device_->begin_scope("frame");
    const bool keep = keeps_frames(), part = !frame->presents;
    const bool draws = !part || draws_something(*frame);
    // What the previous frame destroyed was kept for repeating it; nobody will do that any more.
    if (draws) executor_.release_held();
    executor_.hold_destroys(keep);
    if (!keep) drop_history();

    if (part) {                                    // the game waits for a result in the middle of a picture, or loads something
        executor_.execute(*frame, {});
        queries_ = executor_.poll_queries(false);
        device_->end_scope();
        device_->end_frame();
        if (draws) {                               // the frame that follows is only the rest of its picture
            partial_ = true;
            repeatable_ = false;
        }
        give_back(std::move(frame));
        return;
    }
    if (!current_ || frame->step != current_->step) {
        step_clock_.arrived(frame->step, frame->recorded_ns);
        give_back(std::move(previous_));
        previous_ = std::move(current_);
    } else give_back(std::move(current_));
    current_ = std::move(frame);
    repeatable_ = !std::exchange(partial_, false);
    matched_ = false;
    execute_shown(false);
    finish_picture(begun, true);
    if (!keep) give_back(std::move(current_));
}

void RendererImpl::repeat() {
    device_->begin_frame();
    const int64_t begun = thread_cpu_ns();
    device_->begin_scope("frame");
    if (current_ && repeatable_) execute_shown(true);
    else present(last_picture_.get(), nullptr);
    finish_picture(begun, false);
}

void RendererImpl::execute_shown(bool replay) {
    ExecuteOptions o;
    FrameCamera camera;
    o.replay = replay;
    const bool smooth = interpolating() && previous_ && repeatable_;
    shown_position_ = 1;
    if (smooth) {
        if (!replay && answers_the_game(*current_)) { executor_.execute(*current_, o); o.replay = true; } // the game must see its own picture
        if (!matched_) {
            interpolator_.prepare(*previous_, *current_);
            matched_ = true;
            const InterpolationReport& r = interpolator_.report();
            if (r.cut) enhancer_.cut();
            log::trace(Cat::Renderer, "step {}: {} 3D draws, {} matched, {} blended, {} jumped{}", current_->step, r.solid, r.matched, r.blended, r.teleported, r.cut ? ", cut" : "");
        }
        shown_position_ = overlay_.frozen() ? 1 : step_clock_.position(now_ns());
        o.data = interpolator_.blend(shown_position_);
        camera = interpolator_.camera(shown_position_);
        o.camera = &camera;
    }
    if (enhanced_) o.hooks = &enhancer_;
    overlay_.apply(o);
    o.pass_timings = overlay_.visible();
    std::unique_ptr<FrameDump> dump;
    Request* request;
    {
        const std::lock_guard lock(mutex_);
        request = dump_request_ && !dump_request_->done ? dump_request_ : nullptr;
        if (request) dump = std::make_unique<FrameDump>(executor_, request->folder);
    }
    if (dump) executor_.hold_destroys(true);       // it describes the resources afterwards
    o.observer = dump.get();
    executor_.execute(*current_, o);
    if (dump) {
        const bool ok = dump->finish(*current_);
        const std::lock_guard lock(mutex_);
        if (dump_request_ == request) { request->ok = ok; request->done = true; }
        answer_.notify_all();
    }
    queries_ = executor_.poll_queries(false);

    d3d9::TextureResource* back = current_->back_buffer;
    has_gamma_ = current_->has_gamma;
    if (has_gamma_) gamma_ = current_->gamma;
    present(back ? executor_.readable(*back) : nullptr, current_.get());
}

// ---- presentation ------------------------------------------------------------------------------------------------
void RendererImpl::configure_enhancer() {
    float headroom = 1;
    if (device_->color_space() != gpu::ColorSpace::Srgb) {
        const float peak = device_->peak_nits() > 0 ? device_->peak_nits() : 1000; // what most HDR displays accept
        headroom = std::clamp(peak / float(settings_now_.paper_white), 1.f, 16.f);
    }
    enhancer_.configure(settings_now_.graphics(), headroom);
}

void RendererImpl::compose(gpu::Texture* target, gpu::ColorSpace space) {
    const auto& t = target->desc();
    const int w = last_picture_ ? int(last_picture_->desc().width) : 0, h = last_picture_ ? int(last_picture_->desc().height) : 0;
    const std::array<uint16_t, 768>* gamma = has_gamma_ ? &gamma_ : nullptr;
    gpu::Texture* picture = last_picture_.get();
    if (space != gpu::ColorSpace::Srgb) picture = enhancer_.hdr_light(picture, float(settings_now_.paper_white), std::exchange(gamma, nullptr));
    presenter_.draw(*device_, picture, target, fit_picture(int(t.width), int(t.height), w, h), gamma, space);
    if (!overlay_.visible() && !settings_now_.overlay) return;
    OverlayInput in;
    in.frame = current_.get();
    in.executor = &executor_;
    in.info = &info_;
    in.timings = &device_->timings();
    in.gpu = device_->statistics();
    in.interpolation = interpolator_.report();
    in.interpolating = interpolating();
    in.space = space;
    in.white = float(settings_now_.paper_white);
    in.pipelines_created = cache_.created();
    {
        const std::lock_guard lock(mutex_);
        in.status = status_;
    }
    overlay_.draw(*device_, target, in);
}

void RendererImpl::present(gpu::Texture* picture, const Frame* frame) {
    last_picture_ = picture;
    if (frame) last_number_ = frame->number;
    Request* request;
    int width = window_now_width_, height = window_now_height_;
    {
        const std::lock_guard lock(mutex_);
        if (picture) { picture_width_ = int(picture->desc().width); picture_height_ = int(picture->desc().height); }
        request = picture && picture_request_ && !picture_request_->done && last_number_ >= picture_request_->from && (!picture_request_->from || shown_position_ >= 1) ? picture_request_ : nullptr;
    }
    if (request) {
        gpu::Texture* source = picture;
        if (request->window) {                     // composed again, because the pictures of a swapchain cannot always be read
            if (width <= 0 || height <= 0) { width = int(picture->desc().width); height = int(picture->desc().height); }
            if (!offscreen_ || int(offscreen_->desc().width) != width || int(offscreen_->desc().height) != height)
                offscreen_ = device_->create_texture({.width = uint32_t(width), .height = uint32_t(height), .target = true, .name = "window picture"});
            source = offscreen_.get();
            if (source) compose(source, gpu::ColorSpace::Srgb); // files hold ordinary pictures
        }
        Picture p;
        if (source) {
            const auto& d = source->desc();
            p = to_picture(device_->read_texture(source, {.width = d.width, .height = d.height}), d.width, d.height, d.format, false);
        }
        const std::lock_guard lock(mutex_);
        if (picture_request_ == request) { request->picture = std::move(p); request->done = true; }
        answer_.notify_all();
    }
}

void RendererImpl::finish_picture(int64_t begun, bool game_frame) {
    gpu::Texture* window = desc_.window && visible_now_ ? device_->acquire_backbuffer() : nullptr;
    if (window) compose(window, device_->color_space());
    executor_.forget_bindings();
    if (const int64_t start = now_ns(); cache_.warm_pending()) while (cache_.warm_one() && now_ns() - start < kWarmBudget) {}
    device_->end_scope();
    const gpu::Statistics g = device_->statistics();
    device_->end_frame();
    const int64_t recorded = thread_cpu_ns();
    pacer_.wait(interval_);
    if (window) device_->present();
    XMN_FRAME();
    const int64_t shown = now_ns();

    double gpu_ms = 0;
    for (const gpu::Timing& t : device_->timings()) if (t.name == "frame") gpu_ms += t.milliseconds;
    const float cpu_ms = float(double(recorded - begun) / 1e6), present_ms = last_present_ ? float(double(shown - last_present_) / 1e6) : 0;
    last_present_ = shown;
    overlay_.add_frame(present_ms, cpu_ms, float(gpu_ms));
    const std::lock_guard lock(mutex_);
    ++stats_.presents;
    stats_.game_frames += game_frame;
    stats_.cpu_ms += cpu_ms;
    stats_.gpu_ms += gpu_ms;
    if (stats_.present_ms.size() < 4096 && present_ms > 0) stats_.present_ms.push_back(present_ms);
    stats_.pipelines_created += g.pipelines_created;
    last_.draws = executor_.stats().draws;
    last_.passes = g.passes;
    last_.uploaded_bytes = g.uploaded_bytes;
    last_.video_memory = g.video_memory_used;
    last_.passes_gpu = device_->timings();
}
} // namespace

std::unique_ptr<Renderer> Renderer::create(const RendererDesc& desc, std::string& error) {
    auto r = std::make_unique<RendererImpl>(desc);
    if (!r->start(error)) return nullptr;
    return r;
}
} // namespace xmn::render
