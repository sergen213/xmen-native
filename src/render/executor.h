#pragma once
// Executes the command list of a frame on a gpu::Device.
//
// Commands are grouped into passes. For each pass the list is read twice: collect() looks at everything up to the point where
// the pass has to end, does all work that belongs outside a pass (creating and filling resources, resolves, copies) and
// resolves every draw to gpu objects; record() then only issues the draws. Work that the game placed between two draws is
// moved in front of the pass when none of the earlier draws can notice; otherwise it ends the pass.
//
// Clears of whole targets are kept back until something needs the target, which turns them into the load operation of the pass.
#include "d3d9/frame.h"
#include "gpu/gpu.h"
#include "render/pipelines.h"
#include <algorithm>
#include <deque>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace xmn::render {
struct ExecuteStats {
    uint32_t draws = 0, skipped_draws = 0, passes = 0, hoisted_updates = 0, renamed_buffers = 0, feedback_copies = 0, resolves = 0;
};

// Where the enhanced renderer attaches; see docs/rendering.md. Called outside passes, between begin_frame and end_frame.
struct FrameCamera { std::array<float, 16> view{}, projection{}; }; // row vectors, as D3DMATRIX
struct ScenePoint {
    const d3d9::Frame* frame = nullptr;
    const d3d9::Targets* targets = nullptr;        // of the main scene
    uint32_t command = 0;                          // the first command that has not been executed
    std::span<const std::byte> data;               // replaces Frame::data (interpolated constants)
    bool has_camera = false;                       // of the picture, which may lie between two steps of the game
    std::array<float, 16> view{}, projection{};
    gpu::Viewport viewport;                        // as recorded, of the scene's first draw
};
class Hooks {
public:
    virtual ~Hooks() = default;
    virtual void frame_begins(const ScenePoint&) {}
    virtual void opaque_done(const ScenePoint&) {} // everything solid is in colour and depth; particles and glass follow
    virtual void scene_done(const ScenePoint&) {}  // the last 3D draw is done; the game's own glow and the HUD follow
    virtual void before_hud(const ScenePoint&) {}  // the next draw belongs to the HUD
    virtual std::array<float, 2> scene_shift() const { return {}; } // pixels, added to the viewport of the 3D draws of the main scene
    // Another pipeline for a blended 3D draw of the main scene; null: the ordinary one.
    virtual const gpu::PipelineDesc* scene_pipeline(Pipeline&, const d3d9::Draw&) { return nullptr; }
    virtual bool leave_out(const d3d9::Draw&) { return false; } // for every draw: true when something of the enhanced picture replaces it
    virtual void device_lost() {}                  // drop every gpu object
};
// Positions in Frame::commands, found by analyse_scene(); kNone where the frame has no such place.
struct SceneLayout { uint32_t targets = d3d9::kNone, first = d3d9::kNone, opaque_end = d3d9::kNone, scene_end = d3d9::kNone, hud = d3d9::kNone; };
SceneLayout analyse_scene(const d3d9::Frame&);
bool is_flat_draw(const d3d9::Frame&, const d3d9::Draw&); // 2D: menus, HUD, full-screen filters

// Sees every pass; for the frame dump and the overlay. Called outside passes.
class Observer {
public:
    virtual ~Observer() = default;
    virtual void pass_done(const d3d9::Frame&, const d3d9::Targets&, std::span<const uint32_t> /*commands*/) = 0;
};

struct ExecuteOptions {
    std::span<const std::byte> data;               // instead of Frame::data, same layout; empty: Frame::data
    const FrameCamera* camera = nullptr;           // instead of the frame's own, when `data` was changed
    bool replay = false;                           // the frame was executed before: only pictures are drawn again
    bool wireframe = false;
    bool pass_timings = false;
    uint32_t draw_limit = ~0u;                     // developer overlay: later draws are left out
    uint32_t highlight = ~0u;                      // developer overlay: this draw alone, as wireframe on top
    Observer* observer = nullptr;
    Hooks* hooks = nullptr;
};

class Executor {
public:
    explicit Executor(PipelineCache&);
    ~Executor();
    void set_device(gpu::Device*);                 // null first when the device is lost; the next one gets all resources again

    void execute(d3d9::Frame&, const ExecuteOptions&); // between begin_frame and end_frame
    // Resource commands only (create, update, destroy), for a frame that is never shown.
    void execute_resources(d3d9::Frame&);
    void hold_destroys(bool on) { hold_destroys_ = on; } // while a frame may be replayed, its resources must stay
    void release_held();
    bool poll_queries(bool wait);                  // true while results are outstanding

    // The colour or depth texture in a form that can be sampled: resolved, with pending clears done. Outside passes.
    gpu::Texture* readable(d3d9::TextureResource&);
    // The texture itself for others to read and write, with pending clears done. Outside passes.
    gpu::Texture* lend(d3d9::TextureResource&);
    // Draws a rectangle of a texture into a rectangle of a target. Outside passes.
    void draw_quad(gpu::Texture* from, const gpu::Region&, gpu::Texture* to, const gpu::Region&, gpu::Filter);
    // For hooks: a draw of the frame that is being executed once more, inside a pass and with a viewport of the caller. vs_float
    // takes the place of the recorded constants of the vertex shader when it has a buffer. The draw must have been drawn before.
    void draw_again(const d3d9::Draw&, const gpu::PipelineDesc&, const gpu::Slice& vs_float = {});
    static std::span<const std::byte> contents(const d3d9::BufferResource&); // as last filled by the game; empty when it was never drawn with
    void forget_bindings() { bound_ = {}; uniforms_ = {}; } // after somebody else used the device
    void answer_with_nothing(d3d9::Frame&);        // the device is gone: fulfil promises and queries

    gpu::Device& device() { return *device_; }
    const ExecuteStats& stats() const { return stats_; } // of the last execute()
    const std::vector<d3d9::TextureResource*>& textures() const { return textures_; }

private:
    struct TextureData {
        size_t slot = 0;                           // in textures_
        uint64_t attached = 0, sampled = 0;        // number of the pass that last did so
        gpu::Ref<gpu::Texture> snapshot;           // copy for draws that read the target they write
        std::vector<std::vector<std::byte>> content; // per layer and level, to repair a lost device
        bool generated_mips = false;
        uint64_t sampled_frame = 0;                // execute() that last sampled it
        bool rerun = false;                        // changed after use within one frame: a replay must repeat the updates
    };
    struct BufferData {
        size_t slot = 0;
        struct Reads {                             // bytes that draws of one pass, or one frame, have read
            uint64_t number = 0, begin = 0, end = 0;
            void add(uint64_t n, uint64_t b, uint64_t e) {
                if (number != n) { number = n; begin = b; end = e; }
                else { begin = std::min(begin, b); end = std::max(end, e); }
            }
            bool overlap(uint64_t n, uint64_t b, uint64_t e) const { return number == n && b < end && begin < e; }
        } pass, frame;
        bool rerun = false;
        std::vector<std::byte> content;
    };
    struct QueryPart { uint32_t gpu = 0; bool done = false; uint32_t divide = 1; uint64_t samples = 0; };
    struct QueryData { std::vector<std::shared_ptr<QueryPart>> parts; bool active = false; };
    struct Segment { uint32_t begin = 0, end = 0; gpu::Slice slice; };
    struct Prepared {
        const d3d9::Draw* draw = nullptr;
        const gpu::PipelineDesc* pipeline = nullptr;
        std::array<gpu::Slice, 4> streams{};
        gpu::Slice indices;
        std::array<gpu::Texture*, 8> textures{};
        bool shifted = false;                      // Hooks::scene_shift() applies
    };
    struct Op { d3d9::CommandType type; uint32_t index; };       // Draw: prepared_; others: Frame::commands
    struct PendingClear {
        d3d9::TextureResource* texture; uint8_t level, layer;
        bool color, depth, stencil;
        std::array<float, 4> value; float z; uint8_t s;
    };
    struct Bound { gpu::Texture* texture = nullptr; gpu::SamplerDesc sampler; bool srgb = false; };

    static TextureData& of(d3d9::TextureResource& t) { return *static_cast<TextureData*>(t.render_data); }
    static BufferData& of(d3d9::BufferResource& b) { return *static_cast<BufferData*>(b.render_data); }

    uint32_t collect(d3d9::Frame&, uint32_t from, uint32_t to);
    void record(d3d9::Frame&);
    void upload(const d3d9::Frame&);
    void set_texture(uint32_t slot, gpu::Texture*, const gpu::SamplerDesc&, bool srgb);
    void set_uniforms(uint32_t slot, const gpu::Slice&);
    gpu::Slice slice(uint32_t offset, uint64_t size); // of the uploaded data

    bool add_draw(d3d9::Frame&, const d3d9::Command&, uint32_t number); // false: the pass must end first
    bool add_clear(d3d9::Frame&, const d3d9::Command&, uint32_t number);
    bool update_buffer(const d3d9::Frame&, const d3d9::Command&);
    bool update_texture(const d3d9::Frame&, const d3d9::Command&);
    void destroy(const d3d9::Command&);
    void destroy_later(const d3d9::Command&);

    void create_texture(d3d9::TextureResource&);
    uint32_t usable_samples(uint32_t wanted);
    void create_buffer(d3d9::BufferResource&);
    void fill(d3d9::TextureResource&);             // from the kept content
    void keep(d3d9::TextureResource&, const gpu::Region&, const std::byte*, uint32_t pitch);
    void stretch(const d3d9::Command&);
    void color_fill(const d3d9::Command&);
    void read_back(const d3d9::Command&);

    bool in_pass(const d3d9::TextureResource* t) const {
        const auto* d = t ? static_cast<const TextureData*>(t->render_data) : nullptr;
        return d && (d->attached == pass_ || d->sampled == pass_);
    }
    void open(const d3d9::Targets&);
    bool equal_samples(const d3d9::Targets&);
    void defer_clear(PendingClear);
    void flush_clears(const d3d9::TextureResource*); // null: all
    void forget_clears(const d3d9::TextureResource*, int level = -1, int layer = -1);
    void clear_now(const PendingClear&);
    void unbind(const gpu::Texture*);

    void split_query();                            // closes the running part and starts the next one when a query is active
    void close_part();
    void begin_query(d3d9::QueryResource&);
    void end_query(d3d9::QueryResource&);

    PipelineCache& cache_;
    gpu::Device* device_ = nullptr;
    ExecuteStats stats_;
    ExecuteOptions options_;
    std::vector<d3d9::TextureResource*> textures_;
    std::vector<d3d9::BufferResource*> buffers_;
    gpu::Ref<gpu::Buffer> defaults_;               // stream 15
    gpu::Ref<gpu::Program> quad_;

    // The frame.
    uint64_t frame_ = 0;
    const std::byte* data_ = nullptr;
    std::vector<Segment> segments_;
    size_t last_segment_ = 0;
    std::vector<PendingClear> clears_;
    std::array<Bound, 24> bound_{};
    std::array<gpu::Slice, 8> uniforms_{};

    // The pass that is being collected.
    uint64_t pass_ = 0;
    const d3d9::TextureResource* scene_depth_ = nullptr; // of the main scene, while hooks are active
    std::array<float, 2> shift_{};
    const d3d9::Targets* targets_ = nullptr;       // null: nothing to draw yet
    TargetFormats formats_;
    std::vector<Op> ops_;
    std::vector<Prepared> prepared_;
    std::vector<uint32_t> pass_commands_;
    std::vector<d3d9::Command> graveyard_;         // destroyed while the pass still uses them
    std::vector<gpu::Ref<gpu::Buffer>> replaced_;  // renamed buffers the pass still reads
    std::vector<gpu::Ref<gpu::Buffer>> spare_;
    std::vector<std::pair<uint32_t, uint32_t>> sample_counts_; // asked for, given
    std::deque<gpu::PipelineDesc> altered_;        // wireframe versions, valid until the end of the frame

    std::vector<d3d9::Command> held_;
    bool hold_destroys_ = false;

    std::vector<d3d9::QueryResource*> active_queries_, waiting_queries_;
    std::vector<std::shared_ptr<QueryPart>> open_parts_; // the GPU has not answered yet
    std::shared_ptr<QueryPart> running_part_;
    bool recording_ = false;
};
} // namespace xmn::render
