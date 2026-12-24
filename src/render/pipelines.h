#pragma once
// Shader programs and pipelines for the draws of the front end.
//
// A pipeline goes through three steps: the bytecode becomes GLSL (any thread), the GLSL becomes a gpu::Program (render
// thread), and the driver builds the pipeline for the formats of the targets (render thread, first draw). To avoid stutter
// the first step starts on worker threads as soon as a frame that needs it is submitted, and every combination that was
// ever used is written to a file and built again at the next start while the game is still loading.
#include "d3d9/frame.h"
#include "gpu/gpu.h"
#include "shader/shader.h"
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <map>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace xmn::render {
struct TargetFormats {
    std::array<gpu::Format, gpu::kMaxTargets> color{};
    gpu::Format depth = gpu::Format::None;
    uint8_t samples = 1;
    bool operator==(const TargetFormats&) const = default;
};
TargetFormats formats_of(const d3d9::Targets&);
// The renderer may have given a target more samples than the front end asked for; see Executor::equal_samples().
inline uint32_t samples_of(const d3d9::TextureResource& t) { return t.gpu ? t.gpu->desc().samples : t.desc.samples; }

// One shader stage as text. `key` holds everything that decides the text, except the bytecode itself, which its hash represents.
struct StageText {
    std::string key;
    bool vertex = false;
    std::vector<uint32_t> code;                    // empty: fixed function
    std::once_flag once;                           // guards result
    shader::Result result;
};
struct ProgramEntry {
    StageText* vertex = nullptr;
    StageText* fragment = nullptr;
    std::string name;
    gpu::Ref<gpu::Program> program;                // render thread
    bool failed = false;
};
// What PipelineState::render_data points to. The desc of the PipelineState itself is never written, because guest threads read it.
struct Pipeline {
    ProgramEntry* program = nullptr;
    gpu::PipelineDesc desc;
    uint16_t textures = 0;                         // samplers that the fragment stage reads
    uint32_t color_writes = 0;                     // bit n: target n is written
    std::vector<TargetFormats> used_with;
    // The same with lines added to the fragment stage; by the number given to variant().
    struct Variant { gpu::Ref<gpu::Program> program; gpu::PipelineDesc desc; bool failed = false; };
    std::array<Variant, 8> variants;             // 0 to 2 soft particles, 3, 4 and 7 material pictures, 5 depth only, 6 ice
};

class PipelineCache {
public:
    // An empty folder: nothing is kept between runs.
    PipelineCache(const std::filesystem::path& cache_dir, unsigned workers);
    ~PipelineCache();                              // set_device(nullptr) must have been called

    void set_device(gpu::Device*);                 // render thread; drops every program of the previous device

    // Any thread: starts the translation of shaders that no earlier frame used.
    void announce(const d3d9::Frame&);
    // Render thread. Null when the shaders cannot be translated or compiled; the reason was logged once.
    Pipeline* get(d3d9::PipelineState&, const d3d9::Draw&, const TargetFormats&);
    // Render thread. Null when the shader cannot be changed this way; the caller then uses the ordinary pipeline.
    const gpu::PipelineDesc* variant(Pipeline&, size_t number, std::string_view declarations, std::string_view code);
    // Render thread. For passes that write depth only: the same without its colour output; what it discards stays discarded.
    const gpu::PipelineDesc* depth_only(Pipeline&);
    // Render thread, between begin_frame and end_frame, outside passes: builds one combination of an earlier run.
    // False when nothing is left.
    bool warm_one();
    bool warm_pending() const { return next_warm_ < warm_.size(); }
    void save_if_changed();                        // writes the list on a worker thread, at most every few seconds
    void save();

    uint32_t created() const { return created_; }

private:
    struct Known {                                 // one line of the persistent list
        StageText *vertex, *fragment;
        gpu::PipelineDesc desc;
        TargetFormats formats;
    };
    StageText* stage(std::string key, bool vertex, const std::vector<uint32_t>* code); // takes mutex_
    static void translate(StageText&);
    std::pair<StageText*, StageText*> stages_of(const d3d9::PipelineState&, const d3d9::ShaderResource* vs, const d3d9::ShaderResource* ps);
    ProgramEntry* program(StageText*, StageText*);
    bool compile(ProgramEntry&);
    void remember(const Pipeline&, const TargetFormats&);
    const gpu::PipelineDesc* make_variant(Pipeline&, Pipeline::Variant&, size_t number, const std::string& fragment);
    void load();
    std::string serialize() const;
    void work();
    gpu::Texture* warm_target(gpu::Format, uint32_t samples);

    std::filesystem::path file_;
    std::shared_mutex device_mutex_;               // workers hold it while they use the device
    gpu::Device* device_ = nullptr;

    std::mutex mutex_;                             // stages_, jobs_, seen_, write_, stop_
    std::condition_variable wake_;
    std::unordered_map<std::string, std::unique_ptr<StageText>> stages_;
    std::deque<std::pair<StageText*, StageText*>> jobs_;
    std::vector<bool> seen_;                       // by PipelineState::id
    std::string write_;                            // content for the file, taken by a worker
    bool stop_ = false;

    // Render thread only.
    std::map<std::pair<StageText*, StageText*>, std::unique_ptr<ProgramEntry>> programs_;
    std::vector<std::unique_ptr<Pipeline>> pipelines_;
    std::vector<Known> known_;
    std::unordered_set<std::string> known_keys_;
    std::vector<Known> warm_;
    size_t next_warm_ = 0;
    std::vector<std::pair<std::pair<gpu::Format, uint32_t>, gpu::Ref<gpu::Texture>>> warm_targets_;
    gpu::Ref<gpu::Buffer> zeros_;
    size_t saved_count_ = 0;
    int64_t last_save_ns_ = 0;
    uint32_t created_ = 0;

    std::vector<std::jthread> workers_;
};
} // namespace xmn::render
