#pragma once
// Vulkan 1.3 implementation of gpu::Device. How it works is described in docs/gpu.md.
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#include "gpu/checks.h"
#include "gpu/gpu.h"
#include "gpu/vk/vk_api.h"
#include "gpu/vk/vk_shader.h"

namespace xmn::gpu {
class VulkanDevice;

constexpr uint32_t kFramesInFlight = 2;
constexpr VkPipelineStageFlags2 kShaderStages = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
constexpr VkPipelineStageFlags2 kDepthStages = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
constexpr VkAccessFlags2 kWrites = VK_ACCESS_2_SHADER_WRITE_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT |
                                   VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT;

// One state for the whole image: no operation of gpu.h needs two levels or layers in different layouts at the same time,
// apart from generate_mips, which restores a common state itself.
struct ImageState {
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkPipelineStageFlags2 stages = VK_PIPELINE_STAGE_2_NONE;
    VkAccessFlags2 access = 0;
};

class VulkanTexture final : public Texture {
public:
    VulkanTexture(VulkanDevice& d, const TextureDesc& t) : Texture(t), device(d) { desc_.name = ""; }
    VkImageLayout rest() const { return is_depth(desc_.format) ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL; }
    uint32_t width(uint32_t level = 0) const { return std::max(1u, desc_.width >> level); }
    uint32_t height(uint32_t level = 0) const { return std::max(1u, desc_.height >> level); }

    VulkanDevice& device;
    VkImage image = VK_NULL_HANDLE;
    VmaAllocation memory = VK_NULL_HANDLE;         // null: belongs to the swapchain
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkImageAspectFlags aspect = 0;
    uint32_t layers = 1;
    SampledKind kind;
    bool linear = true;                            // may be filtered
    std::array<VkImageView, 2> sampled{};          // as is, sRGB
    struct View { uint8_t level; uint16_t layer; bool storage; VkImageView view; };
    std::vector<View> views;                       // of single levels, for targets and storage images

    ImageState state;
    uint64_t barrier_batch = 0;                    // the batch with a barrier for this image
    bool unrested = false;                         // listed in VulkanDevice::unrested_
    bool attached = false;                         // target of the open pass
private:
    void dispose() override;
};

class VulkanBuffer final : public Buffer {
public:
    VulkanBuffer(VulkanDevice& d, const BufferDesc& b) : Buffer(b), device(d) { desc_.name = ""; }
    void describe(BufferDesc d) { d.name = ""; desc_ = d; } // what the caller asked for; the real buffer may be larger
    VulkanDevice& device;
    VkBuffer buffer = VK_NULL_HANDLE;
    VmaAllocation memory = VK_NULL_HANDLE;
    std::byte* mapped = nullptr;
    VkDeviceAddress address = 0;                   // only with ray tracing
    uint64_t written = 0, read = 0;                // the epoch of the last access, see VulkanDevice::epoch_
private:
    void dispose() override;
};

class VulkanStructure final : public AccelerationStructure {
public:
    explicit VulkanStructure(VulkanDevice& d) : device(d) {}
    VulkanDevice& device;
    VkAccelerationStructureKHR handle = VK_NULL_HANDLE;
    Ref<Buffer> memory;
    VkDeviceAddress address = 0;
    std::vector<Ref<AccelerationStructure>> parts; // the geometry a scene refers to
private:
    void dispose() override;
};

struct ShaderModule { VkShaderModule module = VK_NULL_HANDLE; Hash128 hash; Reflection info; };

struct PipelineLayout {
    uint64_t bindings = 0;
    bool push = false;                             // set 1 is a push descriptor set
    VkDescriptorSetLayout set = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
};

class VulkanProgram final : public Program {
public:
    explicit VulkanProgram(VulkanDevice& d) : device(d) {}
    VulkanDevice& device;
    const ShaderModule* vertex = nullptr;
    const ShaderModule* fragment = nullptr;
    Reflection info;                               // both stages
    const PipelineLayout* layout = nullptr;
    VkPipeline compute = VK_NULL_HANDLE;
    uint64_t serial = 0;                           // never reused
private:
    void dispose() override;
};

// Everything a graphics pipeline is made from. With the usual extensions most of it is dynamic state and stays zero here.
struct PipelineKey {
    Hash128 vertex, fragment;
    std::array<uint8_t, kMaxTargets> color{};      // Format
    uint8_t depth = 0, samples = 1, topology = 0 /* class */, flags = 0;
    std::array<uint32_t, kMaxTargets> blend{};
    uint32_t sample_mask = 0;
    uint16_t instance_streams = 0, attribute_count = 0;
    std::array<uint32_t, kMaxAttributes> attributes{};
    bool operator==(const PipelineKey& o) const { return std::memcmp(this, &o, sizeof o) == 0; }
};
static_assert(sizeof(PipelineKey) == 128 && std::has_unique_object_representations_v<PipelineKey>);
struct PipelineKeyHasher { size_t operator()(const PipelineKey&) const; };
enum PipelineFlags : uint8_t { kWireframe = 1, kDepthClamp = 2, kAlphaToCoverage = 4 };

// State that is set by commands. The one in the command buffer is compared with the one that is wanted.
struct DynamicState {
    std::array<uint32_t, kMaxTargets> blend{};     // packed BlendTarget
    std::array<uint32_t, kMaxTargets> equation{};  // of `blend`, only in the applied state: kept while blending is off
    uint32_t sample_mask = 0;
    uint8_t samples = 0, topology = 0, cull = 0, flags = 0;
    bool depth_test = false, depth_write = false, stencil = false;
    Compare depth_compare = Compare::Always;
    uint8_t stencil_read = 0, stencil_write = 0;
    StencilFace front, back;
};
struct VertexInput {
    std::array<uint32_t, kMaxAttributes> attributes{}; // location | stream << 4 | format << 8 | offset << 16
    std::array<uint16_t, kMaxStreams> strides{};
    uint16_t streams = 0, instance_streams = 0;
    uint8_t count = 0;
    int8_t default_stream = -1;                    // supplies attributes the pipeline does not name
    bool operator==(const VertexInput&) const = default;
};

struct Features {
    bool dynamic_blend = false;                    // VK_EXT_extended_dynamic_state3
    bool dynamic_input = false;                    // VK_EXT_vertex_input_dynamic_state
    bool borders = false;
    bool bias_float = false, bias_unorm = false, bias_exact = false; // VK_EXT_depth_bias_control
    bool rays = false, mirror_once = false, debug = false, budget = false, storage_formats = false;
    uint32_t push_descriptors = 0;                 // how many a set may have; 0: none
};

// Memory for data that the CPU writes and the GPU reads once: chunks that are used again when the GPU is done with them.
class UploadRing {
public:
    UploadRing(VulkanDevice& d, bool device_local) : device_(d), device_local_(device_local) {}
    std::byte* allocate(uint64_t size, Slice& out);
    void end_frame();                              // after the last submission of the frame
    void clear() { chunks_.clear(); }
private:
    struct Chunk { Ref<Buffer> buffer; uint64_t used = 0, frame = 0, value = 0; };
    VulkanDevice& device_;
    bool device_local_;
    std::deque<Chunk> chunks_;                     // the last one is being filled; the first ones become free first
};

class VulkanDevice final : public Device, private RayTracing {
public:
    static std::unique_ptr<Device> open(const DeviceDesc&, std::string& error);
    ~VulkanDevice() override;

    const DeviceInfo& info() const override { return info_; }
    RayTracing* ray_tracing() override { return features_.rays ? this : nullptr; }
    Ref<Texture> create_texture(const TextureDesc&) override;
    Ref<Buffer> create_buffer(const BufferDesc&) override;
    Ref<Program> create_program(const ProgramDesc&) override;
    Ref<Program> create_compute(const ComputeDesc&) override;
    void prepare_program(const ProgramDesc&) override;
    const std::string& last_error() const override { return error_; }

    void begin_frame() override;
    void end_frame() override;
    bool lost() const override { return lost_; }
    Slice upload(std::span<const std::byte>) override;

    void update_buffer(Buffer*, uint64_t offset, std::span<const std::byte>) override;
    void copy_buffer(Slice from, Slice to) override;
    void update_texture(Texture*, const Region&, std::span<const std::byte>, uint32_t row_pitch) override;
    void copy_texture(Texture* from, const Region&, Texture* to, const Region&) override;
    void blit_texture(Texture* from, const Region&, Texture* to, const Region&, Filter) override;
    void resolve_texture(Texture* from, Texture* to) override;
    void generate_mips(Texture*) override;
    void clear_texture(Texture*, std::array<float, 4>) override;
    void dispatch(Program*, uint32_t x, uint32_t y, uint32_t z) override;

    void begin_pass(const PassDesc&) override;
    void end_pass() override;
    void set_viewport(const Viewport&) override;
    void set_scissor(const Rect&) override;
    void set_stencil_reference(uint8_t) override;
    void set_blend_constant(std::array<float, 4>) override;
    void set_depth_bias(float constant, float slope) override;
    void set_pipeline(const PipelineDesc&) override;
    void set_vertex_buffer(uint32_t stream, Buffer*, uint64_t offset) override;
    void set_index_buffer(Buffer*, uint64_t offset, bool index32) override;
    void clear_attachments(uint32_t color_mask, std::array<float, 4>, bool depth, float z, bool stencil, uint8_t s, const Rect&) override;
    void draw(uint32_t first, uint32_t count, uint32_t instances) override;
    void draw_indexed(uint32_t first, uint32_t count, int32_t base_vertex, uint32_t instances) override;

    void set_uniforms(uint32_t slot, const Slice&) override;
    void set_storage(uint32_t slot, const Slice&) override;
    void set_texture(uint32_t slot, Texture*, const SamplerDesc&, bool srgb) override;
    void set_image(uint32_t slot, Texture*, uint32_t level) override;

    std::vector<std::byte> read_texture(Texture*, const Region&) override;
    void flush() override;
    uint32_t begin_query() override;
    void end_query(uint32_t) override;
    bool query_result(uint32_t, uint64_t& samples, bool wait) override;

    Texture* acquire_backbuffer() override;
    void present() override;
    void set_vsync(bool) override;
    ColorSpace color_space() const override;
    float peak_nits() const override { return peak_nits_; }
    void window_resized(uint32_t width, uint32_t height) override;

    void begin_scope(const char* name) override;
    void end_scope() override;
    const std::vector<Timing>& timings() const override { return timings_; }
    Statistics statistics() const override;

private:
    friend class VulkanTexture;
    friend class VulkanBuffer;
    friend class VulkanStructure;
    friend class VulkanProgram;
    friend class UploadRing;

    // ---- vk_setup.cpp
    VulkanDevice() = default;
    bool start(const DeviceDesc&, std::string& error);
    bool make_instance(const DeviceDesc&, std::string& error);
    bool pick_gpu(const DeviceDesc&, std::string& error);
    bool make_device(std::string& error);
    bool check(VkResult, const char* what);
    void fail(std::string text);                   // last_error() and the log
    template <class T> void set_name(VkObjectType type, T handle, const char* name) {
        if (features_.debug && name && *name) name_object(type, reinterpret_cast<uint64_t>(handle), name);
    }
    void name_object(VkObjectType, uint64_t, const char* name);

    // ---- vk_objects.cpp
    struct Garbage { uint64_t value; VkObjectType type; uint64_t handle; VmaAllocation memory; };
    template <class T> void discard(VkObjectType type, T handle, VmaAllocation memory = VK_NULL_HANDLE) {
        if (handle) garbage_.push_back({next_value_, type, reinterpret_cast<uint64_t>(handle), memory});
    }
    void collect_garbage();
    VkFormat vk_format(Format) const;
    Ref<Buffer> make_buffer(uint64_t size, VkBufferUsageFlags extra, VmaMemoryUsage, VmaAllocationCreateFlags, VkMemoryPropertyFlags preferred, const char* name);
    VkImageView make_view(const VulkanTexture&, VkImageViewType, VkFormat, VkImageAspectFlags, uint32_t level, uint32_t levels, uint32_t layer, uint32_t layers,
                          const VkComponentMapping*, VkImageUsageFlags);
    VkImageView level_view(VulkanTexture&, uint32_t level, uint32_t layer, bool storage);
    VkSampler sampler(SamplerDesc, bool shadow, bool linear);
    VulkanTexture* substitute(SampledKind);        // for unset textures
    const ShaderModule* shader(Stage, std::string_view source, const char* name);
    VkShaderModule make_module(const std::vector<uint32_t>&);

    // ---- vk_pipeline.cpp
    const PipelineLayout* layout_for(uint64_t bindings, bool graphics);
    VkPipeline build_pipeline(const PipelineKey&, VkShaderModule vertex, VkShaderModule fragment, VkPipelineLayout);
    bool select_pipeline();
    void open_pipeline_cache();
    void save_pipeline_cache();                    // any thread
    void save_now_and_then();
    void warm_up(std::stop_token);
    void begin_warm_up();
    template <class F> void start_worker(F);
    void stop_worker();

    // ---- vk_commands.cpp
    struct Commands {
        VkCommandPool pool = VK_NULL_HANDLE;
        VkCommandBuffer buffer = VK_NULL_HANDLE;
        std::vector<VkDescriptorPool> descriptor_pools;
        size_t used_descriptor_pools = 0;
        uint64_t value = 0;
    };
    VkCommandBuffer cmd() { return commands_ ? commands_->buffer : open_commands(); }
    VkCommandBuffer open_commands();
    VkCommandBuffer outside() { if (rendering_) suspend_rendering(); return cmd(); } // for commands that are not allowed in a pass
    void submit(VkSemaphore signal = VK_NULL_HANDLE);
    bool wait(uint64_t value);
    void refresh_completed();
    void transition(VulkanTexture&, VkImageLayout, VkPipelineStageFlags2, VkAccessFlags2, bool discard = false);
    void to_rest(VulkanTexture&);
    void rest_textures();
    void flush_barriers();
    void before_write(VulkanBuffer&);
    void wrote(VulkanBuffer&, VkPipelineStageFlags2, VkAccessFlags2);
    void memory_barrier();
    void start_rendering();
    void suspend_rendering();
    void open_segment();
    void close_segment();
    void find_depth_slots();

    struct BindPoint {
        VkPipelineBindPoint point;
        const PipelineLayout* layout = nullptr;    // of the descriptors in set 1
        uint64_t program = 0;                      // serial
        uint64_t dirty = ~uint64_t(0);
        bool uniforms_dirty = true;
        std::array<SampledKind, kTextures> kinds{}; // what the slots were resolved for
    };
    bool bind_resources(BindPoint&, const VulkanProgram&);
    void bind_uniforms(BindPoint&, const VulkanProgram&);
    VkDescriptorSet uniform_set();
    VkDescriptorSet allocate_set(VkDescriptorSetLayout);
    bool prepare_draw();
    void apply_state();
    void bind_vertex_buffers();
    void forget_command_state();
    void mark_bound_buffers();

    // ---- vk_window.cpp
    bool create_surface();
    bool pick_surface_format();
    bool create_swapchain();
    void destroy_swapchain();

    // ---- vk_rays.cpp
    Ref<AccelerationStructure> build_geometry(std::span<const RayGeometry>, bool fast_build) override;
    Ref<AccelerationStructure> build_scene(std::span<const RayInstance>) override;
    void set_scene(AccelerationStructure*) override;
    Ref<VulkanStructure> build_structure(VkAccelerationStructureTypeKHR, VkBuildAccelerationStructureFlagsKHR, std::span<const VkAccelerationStructureGeometryKHR>,
                                         std::span<const VkAccelerationStructureBuildRangeInfoKHR>);

    VulkanApi vk_;
    VkInstance instance_ = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT messenger_ = VK_NULL_HANDLE;
    VkPhysicalDevice gpu_ = VK_NULL_HANDLE;
    VkPhysicalDeviceProperties properties_{};
    VkDevice device_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;
    uint32_t queue_family_ = 0;
    VmaAllocator allocator_ = VK_NULL_HANDLE;
    DeviceInfo info_;
    Features features_;
    std::string error_;
    bool lost_ = false, closing_ = false;
    int64_t lose_after_ = -1;                      // fault injection for tests
    VkSampleCountFlags sample_counts_ = VK_SAMPLE_COUNT_1_BIT; // that colour and depth targets have in common
    VkFormat depth24_ = VK_FORMAT_D32_SFLOAT_S8_UINT;

    // Submissions are numbered by a timeline semaphore; an object may go when the submission that could use it last is complete.
    VkSemaphore timeline_ = VK_NULL_HANDLE;
    uint64_t next_value_ = 1, submitted_ = 0, completed_ = 0;
    std::unique_ptr<Commands> commands_;           // being recorded
    std::deque<std::unique_ptr<Commands>> commands_in_flight_;
    std::deque<Garbage> garbage_;
    std::array<uint64_t, kFramesInFlight> frame_values_{};
    uint64_t frame_ = 0;
    bool in_frame_ = false;
    Statistics statistics_;

    // Barriers. Buffers share a global barrier: an epoch ends with one, and what was accessed in an older epoch is safe.
    std::vector<VkImageMemoryBarrier2> image_barriers_;
    VkPipelineStageFlags2 memory_source_ = 0;
    VkAccessFlags2 memory_source_access_ = 0;
    uint64_t batch_ = 1, epoch_ = 1;
    VkPipelineStageFlags2 written_stages_ = 0;     // by buffer writes of this epoch
    VkAccessFlags2 written_access_ = 0;
    std::vector<VulkanTexture*> unrested_;         // sampled textures in another layout than rest()

    UploadRing stream_{*this, true}, staging_{*this, false};
    Ref<Buffer> readback_;
    Ref<Buffer> zero_;                             // zeros for unset buffers, and the default vertex attribute
    std::array<Ref<Texture>, size_t(SampledDim::Count) * size_t(SampledType::Count)> substitutes_;

    struct SamplerHasher { size_t operator()(const std::array<uint32_t, 5>&) const; };
    std::unordered_map<std::array<uint32_t, 5>, VkSampler, SamplerHasher> samplers_;

    // Programs and pipelines.
    std::filesystem::path cache_dir_;
    std::unique_ptr<ShaderCompiler> compiler_;
    std::unordered_map<Hash128, std::unique_ptr<ShaderModule>, Hash128Hasher> shaders_;
    uint64_t next_serial_ = 1;
    VkDescriptorSetLayout uniform_layout_ = VK_NULL_HANDLE;
    std::mutex layouts_mutex_;
    std::vector<std::unique_ptr<PipelineLayout>> layouts_;
    VkPipelineCache pipeline_cache_ = VK_NULL_HANDLE;
    std::unordered_map<PipelineKey, VkPipeline, PipelineKeyHasher> pipelines_;
    // Pipelines of earlier runs, made by worker_ before they are needed.
    struct Warm { enum State : uint8_t { Queued, Building, Ready, Taken } state = Queued; VkPipeline pipeline = VK_NULL_HANDLE; };
    std::mutex warm_mutex_;
    std::condition_variable_any warm_changed_;
    std::unordered_map<PipelineKey, Warm, PipelineKeyHasher> warm_;
    std::vector<PipelineKey> warm_keys_;           // in the order of the file
    std::vector<PipelineKey> new_keys_;            // made by this run, for the file; under warm_mutex_
    size_t saved_pipelines_ = 0;
    std::chrono::steady_clock::time_point last_save_ = std::chrono::steady_clock::now();
    std::jthread worker_;
    std::atomic<bool> worker_busy_{false};

    // Bindings.
    struct TextureBinding { Ref<Texture> texture; SamplerDesc sampler; bool srgb = false; };
    struct ImageBinding { Ref<Texture> texture; uint32_t level = 0; };
    struct BufferBinding { Ref<Buffer> buffer; uint64_t offset = 0, size = 0; };
    std::array<TextureBinding, kTextures> textures_;
    std::array<ImageBinding, kImages> images_;
    std::array<BufferBinding, kStorages> storages_;
    std::array<BufferBinding, kUniforms> uniforms_;
    std::array<BufferBinding, kMaxStreams> streams_;
    BufferBinding index_;
    bool index32_ = false, index_dirty_ = true;
    uint32_t streams_dirty_ = ~0u;
    Ref<AccelerationStructure> scene_;
    BindPoint graphics_{.point = VK_PIPELINE_BIND_POINT_GRAPHICS}, compute_{.point = VK_PIPELINE_BIND_POINT_COMPUTE};
    void dirty_binding(uint32_t binding) { graphics_.dirty |= uint64_t(1) << binding; }
    struct UniformSet { std::array<VkBuffer, kUniforms> buffers; VkDescriptorSet set; VkDescriptorPool pool; };
    std::vector<UniformSet> uniform_sets_;
    std::vector<VkDescriptorPool> uniform_pools_;
    VkDescriptorSet current_uniform_set_ = VK_NULL_HANDLE; // null: look it up
    uint32_t uniform_range_ = 65536;

    // The open pass.
    PassDesc pass_;
    std::array<Ref<Texture>, kMaxTargets * 2 + 2> pass_textures_; // colour, their resolves, depth, its resolve
    VkExtent2D pass_size_{};
    bool pass_open_ = false, rendering_ = false;   // open: between begin_pass and end_pass; rendering: between the Vulkan commands
    bool pass_started_ = false;
    bool depth_read_only_ = false;
    uint32_t depth_slots_ = 0;                     // texture slots that hold the depth target
    uint32_t feedback_slots_ = 0;                  // texture slots whose texture was replaced because it is a target

    // Wanted state and the state in the command buffer.
    PipelineDesc pipeline_desc_;
    Ref<Program> program_;
    PipelineKey key_;                              // of bound_pipeline_
    PipelineKey pass_key_;                         // colour, depth and samples of the open pass
    DynamicState state_, applied_;
    VertexInput input_, applied_input_;
    bool pipeline_dirty_ = true, state_dirty_ = true, applied_valid_ = false, input_dirty_ = true, writes_depth_ = false;
    VkPipeline bound_pipeline_ = VK_NULL_HANDLE;
    Viewport viewport_;
    VkRect2D scissor_{};
    bool viewport_fits_ = false;
    RefusalLog refusals_;
    std::array<float, 4> blend_constant_{};
    float bias_constant_ = 0, bias_slope_ = 0;
    uint8_t stencil_reference_ = 0;
    bool viewport_dirty_ = true, scissor_dirty_ = true, bias_dirty_ = true, constant_dirty_ = true, reference_dirty_ = true;

    // Occlusion queries. Vulkan counts one at a time and not across passes, so a query is the sum of segments.
    static constexpr uint32_t kSegmentsPerPool = 512;
    struct Segment { uint32_t references = 0; uint64_t value = 0; };
    struct Query { std::vector<uint32_t> segments; bool used = false, active = false; };
    std::vector<VkQueryPool> segment_pools_;
    std::vector<Segment> segments_;
    std::vector<uint32_t> free_segments_, free_queries_, active_queries_;
    std::vector<Query> queries_;                   // the handle is index + 1
    int64_t open_segment_ = -1;

    // Scopes.
    static constexpr uint32_t kMaxScopes = 128;
    struct FrameTimes { VkQueryPool pool = VK_NULL_HANDLE; std::vector<std::string> names; uint32_t closed = 0; };
    std::array<FrameTimes, kFramesInFlight> frame_times_;
    std::vector<uint32_t> open_scopes_;
    std::vector<Timing> timings_;
    uint64_t timestamp_mask_ = 0;

    // Window.
    SDL_Window* window_ = nullptr;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkSurfaceFormatKHR surface_format_{};
    float peak_nits_ = 0;
    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    std::vector<Ref<Texture>> window_images_;
    std::vector<VkSemaphore> rendered_;            // one per image
    std::array<VkSemaphore, kFramesInFlight> acquired_{};
    std::atomic<uint64_t> window_size_{0};         // width << 32 | height
    uint64_t swapchain_size_ = 0;                  // the window_size_ it was made for
    uint32_t image_index_ = 0;
    bool vsync_ = true, hdr_ = false, swapchain_stale_ = false, suboptimal_seen_ = false;
    bool image_acquired_ = false;                  // by this frame
    bool wait_for_image_ = false;                  // the next submission waits for the presentation engine
    bool present_ready_ = false;

    Ref<Buffer> scratch_;                          // for building acceleration structures
    uint32_t scratch_alignment_ = 256;
};
} // namespace xmn::gpu
