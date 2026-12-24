#include "render/overlay.h"
#include "render/present.h"
#include "core/log.h"
#include "render/clock.h"
#include "render/pipelines.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <format>
#include <imgui.h>
#include <unistd.h>

namespace xmn::render {
using d3d9::CommandType;
using d3d9::Draw;
using d3d9::kNone;
namespace {
constexpr size_t kHistory = 240;

constexpr const char* kVertex = R"(
layout(location = 0) in vec2 position;
layout(location = 1) in vec2 coordinates;
layout(location = 2) in vec4 tint;
layout(XMN_UBO(0), std140) uniform Screen { vec4 scale; }; // z: space of the target, w: white in cd/m2
layout(location = 0) out vec2 uv;
layout(location = 1) out vec4 color;
void main() {
    uv = coordinates;
    color = tint;
    gl_Position = vec4(position.x * scale.x - 1.0, 1.0 - position.y * scale.y, 0.0, 1.0);
}
)";
constexpr const char* kFragment = R"(
layout(XMN_TEX(0)) uniform sampler2D image;
layout(XMN_UBO(0), std140) uniform Screen { vec4 scale; };
layout(location = 0) in vec2 uv;
layout(location = 1) in vec4 color;
layout(location = 0) out vec4 result;
void main() {
    result = color * texture(image, uv);
    if (scale.z != 0.0) result.rgb = to_window(pow(result.rgb, vec3(2.2)) * scale.w / 80.0, int(scale.z));
}
)";

const char* const kCompare[] = {"never", "<", "=", "<=", ">", "!=", ">=", "always"};
const char* const kBlend[] = {"0", "1", "src", "1-src", "src.a", "1-src.a", "dst.a", "1-dst.a", "dst", "1-dst", "src.a sat", "const", "1-const"};
const char* const kBlendOp[] = {"+", "-", "rev -", "min", "max"};
const char* const kCull[] = {"none", "clockwise", "counter-clockwise"};
const char* const kTopology[] = {"points", "lines", "line strip", "triangles", "triangle strip"};
const char* const kStencil[] = {"keep", "zero", "replace", "incr", "decr", "invert", "incr wrap", "decr wrap"};
const char* const kFormat[] = {"-", "R8", "RG8", "RGBA8", "BGRA8", "RGB10A2", "R16", "RG16", "RGBA16", "RG8S", "RGBA8S", "RG16S", "RGBA16S", "R16F", "RG16F", "RGBA16F", "R32F",
                               "RG32F", "RGBA32F", "R11G11B10F", "R32U", "RG32U", "BC1", "BC2", "BC3", "D16", "D24S8", "D32F", "D32FS8"};
static_assert(std::size(kFormat) == size_t(gpu::Format::D32FS8) + 1);

ImGuiKey key_of(SDL_Keycode k) {
    if (k >= SDLK_A && k <= SDLK_Z) return ImGuiKey(ImGuiKey_A + int(k - SDLK_A));
    if (k >= SDLK_0 && k <= SDLK_9) return ImGuiKey(ImGuiKey_0 + int(k - SDLK_0));
    switch (k) {
    case SDLK_TAB: return ImGuiKey_Tab;
    case SDLK_LEFT: return ImGuiKey_LeftArrow;
    case SDLK_RIGHT: return ImGuiKey_RightArrow;
    case SDLK_UP: return ImGuiKey_UpArrow;
    case SDLK_DOWN: return ImGuiKey_DownArrow;
    case SDLK_PAGEUP: return ImGuiKey_PageUp;
    case SDLK_PAGEDOWN: return ImGuiKey_PageDown;
    case SDLK_HOME: return ImGuiKey_Home;
    case SDLK_END: return ImGuiKey_End;
    case SDLK_DELETE: return ImGuiKey_Delete;
    case SDLK_BACKSPACE: return ImGuiKey_Backspace;
    case SDLK_SPACE: return ImGuiKey_Space;
    case SDLK_RETURN: return ImGuiKey_Enter;
    case SDLK_KP_ENTER: return ImGuiKey_KeypadEnter;
    case SDLK_ESCAPE: return ImGuiKey_Escape;
    case SDLK_LCTRL: return ImGuiKey_LeftCtrl;
    case SDLK_RCTRL: return ImGuiKey_RightCtrl;
    case SDLK_LSHIFT: return ImGuiKey_LeftShift;
    case SDLK_RSHIFT: return ImGuiKey_RightShift;
    default: return ImGuiKey_None;
    }
}

double resident_megabytes() {
    long pages = 0, resident = 0;
    if (FILE* f = std::fopen("/proc/self/statm", "r")) {
        if (std::fscanf(f, "%ld %ld", &pages, &resident) != 2) resident = 0;
        std::fclose(f);
    }
    return double(resident) * double(sysconf(_SC_PAGESIZE)) / 1048576;
}
void text(const std::string& s) { ImGui::TextUnformatted(s.data(), s.data() + s.size()); }
void rows(const char* title, const float* v, uint32_t count) {
    if (!ImGui::TreeNode(title)) return;
    for (uint32_t n = 0; n < count; ++n, v += 4) ImGui::Text("%3u  %12.5g %12.5g %12.5g %12.5g", n, double(v[0]), double(v[1]), double(v[2]), double(v[3]));
    ImGui::TreePop();
}
bool can_show(const d3d9::TextureResource& t) { return t.gpu && t.desc.kind == gpu::TextureKind::Tex2D && samples_of(t) == 1 && t.desc.sampled && !gpu::is_depth(t.desc.format); }
void image(const d3d9::TextureResource& t, float width) {
    const float aspect = float(t.desc.height) / float(t.desc.width);
    ImGui::Image(ImTextureRef(ImTextureID(reinterpret_cast<uintptr_t>(t.gpu.get()))), {width, width * aspect});
}
} // namespace

struct Overlay::Ui {
    ImGuiContext* context = nullptr;
    gpu::Ref<gpu::Program> program;
    std::vector<gpu::Ref<gpu::Texture>> textures;  // made for ImGui
    std::array<float, kHistory> present{}, cpu{}, gpu{};
    size_t next = 0, filled = 0;
    int64_t last_draw = 0, last_memory = 0;
    double memory = 0;
    float scale = 0;
    std::string fps;                               // refreshed twice a second, or nobody can read it
    int64_t last_fps = 0;

    bool wireframe = false, highlight = true, limited = false;
    int selected = -1, limit = 0, texture = -1;

    void build(const OverlayInput&, bool& frozen);
    void timing(const OverlayInput&);
    void draws(const OverlayInput&, bool& frozen);
    void inspect(const d3d9::Frame&, const Draw&);
    void texture_list(const OverlayInput&);
    void render(gpu::Device&, gpu::Texture* target, const OverlayInput&);
    void update_textures(gpu::Device&, ImDrawData&);
};

Overlay::Overlay() : ui_(std::make_unique<Ui>()) {}
Overlay::~Overlay() {
    if (!ui_->context) return;
    ImGui::SetCurrentContext(ui_->context);
    for (ImTextureData* t : ImGui::GetPlatformIO().Textures) { t->SetTexID(ImTextureID_Invalid); t->SetStatus(ImTextureStatus_Destroyed); }
    ImGui::DestroyContext(ui_->context);
}

bool Overlay::event(const SDL_Event& e) {
    if (!visible()) return false;
    SDL_Event copy = e;
    float density = 1;
    const auto window_scale = [&](SDL_WindowID id) { if (SDL_Window* w = SDL_GetWindowFromID(id)) density = SDL_GetWindowPixelDensity(w); };
    bool mine = false;
    switch (e.type) {
    case SDL_EVENT_MOUSE_MOTION: window_scale(e.motion.windowID); copy.motion.x *= density; copy.motion.y *= density; mine = wants_mouse_; break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN: mine = wants_mouse_; break;
    case SDL_EVENT_MOUSE_WHEEL: mine = wants_mouse_; break;
    // The game sees every release, or a button that went down before could stay down.
    case SDL_EVENT_MOUSE_BUTTON_UP: case SDL_EVENT_KEY_UP: break;
    case SDL_EVENT_KEY_DOWN: mine = wants_keyboard_; break;
    default: return false;
    }
    const std::lock_guard lock(mutex_);
    if (events_.size() < 256) events_.push_back(copy);
    return mine;
}

void Overlay::add_frame(float present_ms, float cpu_ms, float gpu_ms) {
    Ui& u = *ui_;
    u.present[u.next] = present_ms;
    u.cpu[u.next] = cpu_ms;
    u.gpu[u.next] = gpu_ms;
    u.next = (u.next + 1) % kHistory;
    u.filled = std::min(u.filled + 1, kHistory);
}

void Overlay::apply(ExecuteOptions& o) const {
    if (!visible()) return;
    o.wireframe = ui_->wireframe;
    if (!frozen_) return;
    if (ui_->limited) o.draw_limit = uint32_t(ui_->limit);
    if (ui_->highlight && ui_->selected >= 0) o.highlight = uint32_t(ui_->selected);
}

void Overlay::reset() {
    ui_->program = {};
    ui_->textures.clear();
    if (!ui_->context) return;
    ImGui::SetCurrentContext(ui_->context);
    for (ImTextureData* t : ImGui::GetPlatformIO().Textures)
        if (t->Status != ImTextureStatus_Destroyed) { t->SetTexID(ImTextureID_Invalid); t->SetStatus(ImTextureStatus_WantCreate); }
}

void Overlay::draw(gpu::Device& device, gpu::Texture* target, const OverlayInput& in) {
    Ui& u = *ui_;
    if (!u.context) {
        IMGUI_CHECKVERSION();
        u.context = ImGui::CreateContext();
        ImGui::SetCurrentContext(u.context);
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        io.BackendRendererName = "xmn_gpu";
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures | ImGuiBackendFlags_RendererHasVtxOffset;
        ImGui::StyleColorsDark();
        ImGui::GetStyle().WindowRounding = 4;
    }
    ImGui::SetCurrentContext(u.context);
    ImGuiIO& io = ImGui::GetIO();
    std::vector<SDL_Event> events;
    {
        const std::lock_guard lock(mutex_);
        events.swap(events_);
    }
    for (const SDL_Event& e : events) switch (e.type) {
        case SDL_EVENT_MOUSE_MOTION: io.AddMousePosEvent(e.motion.x, e.motion.y); break;
        case SDL_EVENT_MOUSE_WHEEL: io.AddMouseWheelEvent(-e.wheel.x, e.wheel.y); break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP:
            if (e.button.button >= 1 && e.button.button <= 3) io.AddMouseButtonEvent(e.button.button == 1 ? 0 : e.button.button == 3 ? 1 : 2, e.button.down);
            break;
        default: if (const ImGuiKey k = key_of(e.key.key); k != ImGuiKey_None) io.AddKeyEvent(k, e.key.down); break;
    }
    const auto& size = target->desc();
    io.DisplaySize = {float(size.width), float(size.height)};
    const int64_t now = now_ns();
    io.DeltaTime = std::clamp(u.last_draw ? float(double(now - u.last_draw) / 1e9) : 1 / 60.f, 1e-4f, 0.25f);
    u.last_draw = now;
    if (const float scale = std::clamp(std::round(float(size.height) / 270) / 4, 1.f, 4.f); scale != u.scale) {
        ImGui::GetStyle().ScaleAllSizes(u.scale > 0 ? scale / u.scale : scale);
        ImGui::GetStyle().FontScaleDpi = scale;
        u.scale = scale;
    }

    ImGui::NewFrame();
    ImGui::SetNextWindowPos({8 * u.scale, 8 * u.scale});
    ImGui::SetNextWindowBgAlpha(0.45f);
    if (ImGui::Begin("rate", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
        if (now - u.last_fps > 500'000'000 && u.filled) {
            double sum = 0;
            const size_t count = std::min<size_t>(u.filled, 60);
            for (size_t n = 1; n <= count; ++n) sum += double(u.present[(u.next + kHistory - n) % kHistory]);
            u.fps = sum > 0 ? std::format("{:.0f} fps", 1000 * double(count) / sum) : "";
            u.last_fps = now;
        }
        text(in.status.empty() ? u.fps : u.fps + "  " + in.status);
    }
    ImGui::End();
    if (visible()) u.build(in, frozen_);
    ImGui::Render();
    u.render(device, target, in);
    wants_mouse_ = io.WantCaptureMouse;
    wants_keyboard_ = io.WantTextInput;
}

// ---- contents ---------------------------------------------------------------------------------------------------
void Overlay::Ui::build(const OverlayInput& in, bool& frozen) {
    ImGui::SetNextWindowPos({8 * scale, 48 * scale}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize({620 * scale, 640 * scale}, ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Developer")) {
        ImGui::Checkbox("Freeze frame", &frozen);
        ImGui::SameLine();
        ImGui::Checkbox("Wireframe", &wireframe);
        if (ImGui::BeginTabBar("tabs")) {
            if (ImGui::BeginTabItem("Timing")) { timing(in); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem("Draws")) { draws(in, frozen); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem("Textures")) { texture_list(in); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem("Camera")) {
                if (in.frame && in.frame->has_camera) {
                    const auto &v = in.frame->view, &p = in.frame->projection;
                    // The eye in world space: minus the translation, turned back.
                    std::array<float, 3> eye{};
                    for (size_t a = 0; a < 3; ++a) eye[a] = -(v[12] * v[a * 4] + v[13] * v[a * 4 + 1] + v[14] * v[a * 4 + 2]);
                    ImGui::Text("Position  %.3f  %.3f  %.3f", double(eye[0]), double(eye[1]), double(eye[2]));
                    ImGui::Text("Forward   %.3f  %.3f  %.3f", double(v[2] * p[11]), double(v[6] * p[11]), double(v[10] * p[11])); // p[11]: 1 or -1, the side the camera looks to
                    if (p[5] != 0 && p[0] != 0) ImGui::Text("Field of view  %.1f x %.1f degrees", 2 * std::atan(1 / double(std::abs(p[0]))) * 57.29578, 2 * std::atan(1 / double(std::abs(p[5]))) * 57.29578);
                    rows("View", v.data(), 4);
                    rows("Projection", p.data(), 4);
                } else ImGui::TextUnformatted("This frame has no 3D camera.");
                if (in.interpolating) {
                    const InterpolationReport& r = in.interpolation;
                    ImGui::SeparatorText("Frame interpolation");
                    ImGui::Text("%s  3D draws %u, matched %u, moved smoothly %u, teleported %u", r.cut ? "CUT" : "ok", r.solid, r.matched, r.blended, r.teleported);
                }
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }
    ImGui::End();
}

void Overlay::Ui::timing(const OverlayInput& in) {
    text(std::format("{} | {} | {}", in.info->api == gpu::Api::Vulkan ? "Vulkan" : "OpenGL", in.info->name, in.info->driver));
    std::vector<float> sorted(present.begin(), present.begin() + long(filled));
    std::ranges::sort(sorted);
    if (!sorted.empty()) {
        double sum = 0;
        for (const float v : sorted) sum += double(v);
        const float p99 = sorted[(sorted.size() * 99 + 99) / 100 - 1], p50 = sorted[sorted.size() / 2];
        ImGui::Text("Present  average %.2f ms, median %.2f, 99 %% %.2f, worst %.2f", sum / double(sorted.size()), double(p50), double(p99), double(sorted.back()));
        const float high = std::max(p99 * 1.5f, 1.f), width = ImGui::GetContentRegionAvail().x, height = 60 * scale;
        ImGui::PlotLines("##present", present.data(), int(kHistory), int(next), "present ms", 0, high, {width, height});
        ImGui::PlotLines("##cpu", cpu.data(), int(kHistory), int(next), "render thread ms", 0, high, {width, height});
        ImGui::PlotLines("##gpu", gpu.data(), int(kHistory), int(next), "GPU ms", 0, high, {width, height});
    }
    if (now_ns() - last_memory > 1'000'000'000) { last_memory = now_ns(); memory = resident_megabytes(); }
    const ExecuteStats& s = in.executor->stats();
    ImGui::Text("Draws %u, skipped %u, passes %u", s.draws, s.skipped_draws, s.passes);
    ImGui::Text("Updates moved out of passes %u, buffers renamed %u, targets copied %u, resolves %u", s.hoisted_updates, s.renamed_buffers, s.feedback_copies, s.resolves);
    ImGui::Text("Uploaded %.2f MB, video memory %.0f of %.0f MB, memory %.0f MB", double(in.gpu.uploaded_bytes) / 1048576, double(in.gpu.video_memory_used) / 1048576,
                double(in.info->video_memory) / 1048576, memory);
    ImGui::Text("Pipelines since the start %u, created in this frame %u", in.pipelines_created, in.gpu.pipelines_created);
    if (ImGui::BeginTable("passes", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) {
        ImGui::TableSetupColumn("Pass");
        ImGui::TableSetupColumn("GPU ms", ImGuiTableColumnFlags_WidthFixed, 90 * scale);
        ImGui::TableHeadersRow();
        for (const gpu::Timing& t : *in.timings) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            text(t.name);
            ImGui::TableNextColumn();
            ImGui::Text("%.3f", t.milliseconds);
        }
        ImGui::EndTable();
    }
}

void Overlay::Ui::draws(const OverlayInput& in, bool& frozen) {
    if (!in.frame) { ImGui::TextUnformatted("No frame yet."); return; }
    const d3d9::Frame& f = *in.frame;
    const int count = int(f.draws.size());
    if (!frozen) ImGui::TextUnformatted("Freeze the frame to step through its draws.");
    else {
        ImGui::Checkbox("Stop after", &limited);
        ImGui::SameLine();
        if (ImGui::ArrowButton("less", ImGuiDir_Left)) --limit;
        ImGui::SameLine();
        if (ImGui::ArrowButton("more", ImGuiDir_Right)) ++limit;
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-90 * scale);
        ImGui::SliderInt("draws", &limit, 0, count);
        limit = std::clamp(limit, 0, count);
        ImGui::Checkbox("Outline the selected draw", &highlight);
    }
    if (ImGui::BeginTable("draws", 7, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable, {0, ImGui::GetContentRegionAvail().y * 0.5f})) {
        ImGui::TableSetupScrollFreeze(0, 1);
        for (const char* name : {"Draw", "Caller", "Count", "Target", "Pipeline", "Texture", "Kind"}) ImGui::TableSetupColumn(name);
        ImGui::TableHeadersRow();
        ImGuiListClipper clip;
        clip.Begin(count);
        while (clip.Step())
            for (int n = clip.DisplayStart; n < clip.DisplayEnd; ++n) {
                const Draw& d = f.draws[size_t(n)];
                const d3d9::Targets& t = f.targets[d.targets];
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                if (ImGui::Selectable(std::to_string(n).c_str(), selected == n, ImGuiSelectableFlags_SpanAllColumns)) { selected = n; limit = n + 1; }
                ImGui::TableNextColumn(); ImGui::Text("%08x", d.caller);
                ImGui::TableNextColumn(); ImGui::Text("%u", d.count);
                ImGui::TableNextColumn(); ImGui::Text("%ux%u", t.width, t.height);
                ImGui::TableNextColumn(); ImGui::Text("%u", d.pipeline->id);
                ImGui::TableNextColumn(); if (d.texture_count && d.textures[0].texture) ImGui::Text("%u", d.textures[0].texture->id);
                ImGui::TableNextColumn(); ImGui::TextUnformatted(is_flat_draw(f, d) ? "2D" : d.pipeline->desc.blend[0].enable ? "blended" : "3D");
            }
        ImGui::EndTable();
    }
    if (selected >= 0 && selected < count && ImGui::BeginChild("state")) inspect(f, f.draws[size_t(selected)]);
    if (selected >= 0 && selected < count) ImGui::EndChild();
}

void Overlay::Ui::inspect(const d3d9::Frame& f, const Draw& d) {
    const gpu::PipelineDesc& p = d.pipeline->desc;
    const gpu::BlendTarget& b = p.blend[0];
    ImGui::Text("%s, %s %u from %u, base vertex %d, cull %s", kTopology[int(p.topology)], d.indexed ? "indices" : "vertices", d.count, d.first, d.base_vertex, kCull[int(p.cull)]);
    ImGui::Text("Depth test %s %s, write %s, bias %g slope %g", p.depth_test ? "on" : "off", kCompare[int(p.depth_compare)], p.depth_write ? "on" : "off", double(d.depth_bias), double(d.slope_bias));
    if (b.enable) ImGui::Text("Blend  %s * src %s %s * dst, mask %x", kBlend[int(b.src)], kBlendOp[int(b.op)], kBlend[int(b.dst)], b.write_mask);
    else ImGui::Text("Blend off, mask %x", b.write_mask);
    if (p.stencil)
        for (const gpu::StencilFace* s : {&p.front, &p.back})
            ImGui::Text("Stencil %s: %s, reference %u, fail %s, depth fail %s, pass %s", s == &p.front ? "front" : "back", kCompare[int(s->compare)], d.stencil_reference, kStencil[int(s->fail)],
                        kStencil[int(s->depth_fail)], kStencil[int(s->pass)]);
    ImGui::Text("Viewport %g %g %g x %g, depth %g to %g", double(d.viewport.x), double(d.viewport.y), double(d.viewport.width), double(d.viewport.height), double(d.viewport.min_depth), double(d.viewport.max_depth));
    if (d.params != kNone) {
        const auto& v = *f.at<shader::DrawParams>(d.params);
        ImGui::Text("Alpha test %s %g, fog %u, %g to %g, density %g", d.pipeline->pixel_key.alpha_test || d.pipeline->fixed_pixel.common.alpha_test ? kCompare[(v.alpha_func - 1) & 7] : "off", double(v.alpha_ref), v.fog_enable,
                    double(v.fog_start), double(v.fog_end), double(v.fog_density));
    }
    for (uint32_t n = 0; n < d.texture_count; ++n) {
        const d3d9::TextureResource* t = d.textures[n].texture;
        if (!t) continue;
        ImGui::Text("Sampler %u: texture %u, %ux%u %s, %u levels", n, t->id, t->desc.width, t->desc.height, kFormat[int(t->desc.format)], t->desc.levels);
        if (can_show(*t)) image(*t, 128 * scale);
    }
    if (d.vs_float != kNone) rows("Vertex constants", f.at<float>(d.vs_float), d.vs_float_bytes / 16);
    if (d.ps_float != kNone) rows("Pixel constants", f.at<float>(d.ps_float), d.ps_float_bytes / 16);
    if (d.fixed_vertex != kNone) {
        const auto& v = *f.at<shader::FixedVertex>(d.fixed_vertex);
        rows("World-view matrix", v.world_view[0], 4);
        rows("Projection matrix", v.projection, 4);
    }
    if (const auto* c = static_cast<const Pipeline*>(d.pipeline->render_data)) {
        text(std::format("Program {}", c->program->name));
        if (ImGui::TreeNode("Vertex shader")) { text(c->program->vertex->result.text); ImGui::TreePop(); }
        if (ImGui::TreeNode("Fragment shader")) { text(c->program->fragment->result.text); ImGui::TreePop(); }
    }
}

void Overlay::Ui::texture_list(const OverlayInput& in) {
    const auto& all = in.executor->textures();
    const d3d9::TextureResource* chosen = nullptr;
    if (ImGui::BeginTable("textures", 6, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV, {0, ImGui::GetContentRegionAvail().y * 0.45f})) {
        ImGui::TableSetupScrollFreeze(0, 1);
        for (const char* name : {"Id", "Size", "Format", "Levels", "Use", "Hash"}) ImGui::TableSetupColumn(name);
        ImGui::TableHeadersRow();
        ImGuiListClipper clip;
        clip.Begin(int(all.size()));
        while (clip.Step())
            for (int n = clip.DisplayStart; n < clip.DisplayEnd; ++n) {
                const d3d9::TextureResource& t = *all[size_t(n)];
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                if (ImGui::Selectable(std::to_string(t.id).c_str(), texture == int(t.id), ImGuiSelectableFlags_SpanAllColumns)) texture = int(t.id);
                ImGui::TableNextColumn(); ImGui::Text("%ux%u", t.desc.width, t.desc.height);
                ImGui::TableNextColumn(); ImGui::TextUnformatted(kFormat[int(t.desc.format)]);
                ImGui::TableNextColumn(); ImGui::Text("%u", t.desc.levels);
                ImGui::TableNextColumn(); ImGui::TextUnformatted(t.render_target ? "target" : t.depth_stencil ? "depth" : t.dynamic ? "dynamic" : "");
                ImGui::TableNextColumn(); text(std::format("{:016x}", t.content_hash.load(std::memory_order_relaxed)));
            }
        ImGui::EndTable();
    }
    for (const d3d9::TextureResource* t : all) if (int(t->id) == texture) chosen = t;
    if (chosen && can_show(*chosen)) image(*chosen, std::min(ImGui::GetContentRegionAvail().x, float(chosen->desc.width) * scale));
}

// ---- drawing ------------------------------------------------------------------------------------------------------
void Overlay::Ui::update_textures(gpu::Device& device, ImDrawData& data) {
    if (!data.Textures) return;
    for (ImTextureData* t : *data.Textures) {
        auto* own = reinterpret_cast<gpu::Texture*>(uintptr_t(t->TexID));
        if (t->Status == ImTextureStatus_WantCreate) {
            gpu::Ref<gpu::Texture> made = device.create_texture({.width = uint32_t(t->Width), .height = uint32_t(t->Height), .name = "overlay"});
            if (!made) continue;
            const uint32_t pitch = uint32_t(t->GetPitch());
            device.update_texture(made.get(), {.width = uint32_t(t->Width), .height = uint32_t(t->Height)}, {static_cast<const std::byte*>(t->GetPixels()), size_t(pitch) * size_t(t->Height)}, pitch);
            t->SetTexID(ImTextureID(reinterpret_cast<uintptr_t>(made.get())));
            t->SetStatus(ImTextureStatus_OK);
            textures.push_back(std::move(made));
        } else if (t->Status == ImTextureStatus_WantUpdates) {
            const uint32_t pitch = uint32_t(t->GetPitch());
            for (const ImTextureRect& r : t->Updates)
                device.update_texture(own, {.x = r.x, .y = r.y, .width = r.w, .height = r.h},
                                      {static_cast<const std::byte*>(t->GetPixelsAt(r.x, r.y)), size_t(pitch) * (r.h - 1u) + size_t(r.w) * size_t(t->BytesPerPixel)}, pitch);
            t->SetStatus(ImTextureStatus_OK);
        } else if (t->Status == ImTextureStatus_WantDestroy && t->UnusedFrames > 0) {
            std::erase_if(textures, [&](const auto& r) { return r.get() == own; });
            t->SetTexID(ImTextureID_Invalid);
            t->SetStatus(ImTextureStatus_Destroyed);
        }
    }
}

void Overlay::Ui::render(gpu::Device& device, gpu::Texture* target, const OverlayInput& in) {
    ImDrawData& data = *ImGui::GetDrawData();
    update_textures(device, data);
    if (!program) program = device.create_program({kVertex, std::string(kToWindow) + kFragment, "overlay"});
    if (!program || data.TotalVtxCount == 0) return;
    gpu::PipelineDesc p;
    p.program = program.get();
    p.attribute_count = 3;
    p.attributes[0] = {0, 0, gpu::VertexFormat::Float2, offsetof(ImDrawVert, pos)};
    p.attributes[1] = {1, 0, gpu::VertexFormat::Float2, offsetof(ImDrawVert, uv)};
    p.attributes[2] = {2, 0, gpu::VertexFormat::UByte4N, offsetof(ImDrawVert, col)};
    p.strides[0] = sizeof(ImDrawVert);
    p.blend[0] = {.enable = true, .src = gpu::Blend::SrcAlpha, .dst = gpu::Blend::InvSrcAlpha, .src_alpha = gpu::Blend::One, .dst_alpha = gpu::Blend::InvSrcAlpha};
    const std::array<float, 4> screen{2 / data.DisplaySize.x, 2 / data.DisplaySize.y, float(in.space), in.white};

    struct List { gpu::Slice vertices, indices; };
    std::vector<List> lists;
    for (const ImDrawList* l : data.CmdLists)
        lists.push_back({device.upload(std::as_bytes(std::span(l->VtxBuffer.Data, size_t(l->VtxBuffer.Size)))), device.upload(std::as_bytes(std::span(l->IdxBuffer.Data, size_t(l->IdxBuffer.Size))))});
    device.set_uniforms(0, device.upload(std::as_bytes(std::span(screen))));

    gpu::PassDesc pass;
    pass.name = "overlay";
    pass.color[0] = {.texture = target};
    device.begin_pass(pass);
    device.set_pipeline(p);
    gpu::SamplerDesc sampler;
    for (int n = 0; n < data.CmdLists.Size; ++n) {
        if (!lists[size_t(n)].vertices.buffer || !lists[size_t(n)].indices.buffer) continue;
        device.set_vertex_buffer(0, lists[size_t(n)].vertices.buffer, lists[size_t(n)].vertices.offset);
        device.set_index_buffer(lists[size_t(n)].indices.buffer, lists[size_t(n)].indices.offset, sizeof(ImDrawIdx) == 4);
        for (const ImDrawCmd& c : data.CmdLists[n]->CmdBuffer) {
            if (c.UserCallback) continue;
            const int x = std::max(0, int(c.ClipRect.x)), y = std::max(0, int(c.ClipRect.y));
            const int w = std::min(int(c.ClipRect.z), int(data.DisplaySize.x)) - x, h = std::min(int(c.ClipRect.w), int(data.DisplaySize.y)) - y;
            auto* texture = reinterpret_cast<gpu::Texture*>(uintptr_t(c.GetTexID()));
            if (w <= 0 || h <= 0 || !texture) continue;
            device.set_scissor({x, y, w, h});
            device.set_texture(0, texture, sampler);
            device.draw_indexed(c.IdxOffset, c.ElemCount, int32_t(c.VtxOffset));
        }
    }
    device.end_pass();
}
} // namespace xmn::render
