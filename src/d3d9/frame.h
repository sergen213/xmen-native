#pragma once
// What the Direct3D 9 front end hands to the render thread: a self-contained list of everything one picture consists of.
//
// Ownership: the front end (guest threads, under the device lock) creates the resource objects below and refers to them by
// plain pointers. The render thread owns the `gpu` members and nobody else touches them. A resource ends with a Destroy
// command; because commands run in order, every pointer in an earlier command or draw is valid when it is executed. A
// renderer that keeps draws of an earlier frame (interpolation) must drop those that mention a destroyed resource.
#include "gpu/gpu.h"
#include "shader/shader.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <future>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace xmn::d3d9 {
struct TextureResource {
    uint32_t id = 0;                               // unique for the life of the process
    gpu::TextureDesc desc;
    uint32_t d3d_format = 0;
    bool render_target = false, depth_stencil = false, dynamic = false, back_buffer = false;
    std::atomic<uint64_t> content_hash{0};         // of the top level as last uploaded; for texture replacement and recognition
    gpu::Ref<gpu::Texture> gpu, resolved;          // resolved: single-sampled copy of a multisampled target, for sampling
    bool resolved_current = false;
    void* render_data = nullptr;                   // owned by the renderer
};
struct BufferResource {
    uint32_t id = 0, size = 0;
    bool index = false, index32 = false, dynamic = false;
    gpu::Ref<gpu::Buffer> gpu;
    void* render_data = nullptr;
};
struct ShaderResource {
    uint32_t id = 0;
    bool vertex = false;
    std::vector<uint32_t> code;
    shader::Info info;
    uint64_t hash = 0;                             // of the bytecode; stable between runs
};
struct QueryResource {
    uint32_t id = 0;
    std::atomic<bool> ready{false};
    std::atomic<uint64_t> samples{0};
    uint32_t gpu_query = 0;
    void* render_data = nullptr;
};

// Everything that decides shader code and fixed state, shared by all draws that look alike. Lives until the process ends.
struct PipelineState {
    uint32_t id = 0;
    const ShaderResource* vs = nullptr;            // null: fixed function
    const ShaderResource* ps = nullptr;
    uint64_t vs_hash = 0, ps_hash = 0;             // survive the shader objects
    shader::VertexKey vertex_key;
    shader::FixedVertexKey fixed_vertex;
    shader::PixelKey pixel_key;
    shader::FixedPixelKey fixed_pixel;
    gpu::PipelineDesc desc;                        // program is filled in by the renderer
    // What the vertex data means, for renderers that look at geometry: stream and offset of the position, or -1.
    int8_t position_stream = -1, normal_stream = -1;
    uint16_t position_offset = 0, normal_offset = 0;
    gpu::VertexFormat position_format{}, normal_format{};
    void* render_data = nullptr;
};

struct Targets {
    std::array<TextureResource*, gpu::kMaxTargets> color{};
    std::array<uint8_t, gpu::kMaxTargets> color_level{}, color_layer{};
    TextureResource* depth = nullptr;
    uint8_t depth_level = 0, depth_layer = 0;
    uint32_t width = 0, height = 0;
    bool operator==(const Targets&) const = default;
};
struct StreamBinding { BufferResource* buffer = nullptr; uint32_t offset = 0; };   // buffer null: offset into Frame::data
struct TextureBinding { TextureResource* texture = nullptr; gpu::SamplerDesc sampler; bool srgb = false; };
constexpr uint32_t kNone = ~0u;
constexpr uint32_t kDefaultStream = 15;           // stride 0; reads (0, 0, 0, 1) for inputs the vertex does not have

struct Draw {
    PipelineState* pipeline = nullptr;
    const ShaderResource* vs = nullptr;           // as in the pipeline; null: fixed function
    const ShaderResource* ps = nullptr;
    uint32_t targets = 0;                         // index into Frame::targets
    std::array<StreamBinding, 4> streams{};       // streams above 3 are not used by any draw seen so far and are refused
    uint8_t stream_count = 0;
    bool indexed = false, index32 = false;
    StreamBinding indices;
    uint32_t first = 0, count = 0, instances = 1; // indices or vertices, after conversion of fans
    int32_t base_vertex = 0;
    uint32_t min_vertex = 0, vertex_count = 0;    // range that indexed draws touch, before base_vertex
    std::array<TextureBinding, 8> textures{};     // pixel samplers
    uint8_t texture_count = 0;
    // Offsets into Frame::data (256-byte aligned) of the uniform blocks of shader.h, kNone when the shader has none.
    uint32_t vs_float = kNone, vs_int = kNone, ps_float = kNone, ps_int = kNone, params = kNone, fixed_vertex = kNone;
    uint32_t vs_float_bytes = 0, ps_float_bytes = 0;
    gpu::Viewport viewport;                       // includes the half-pixel shift of Direct3D 9
    gpu::Rect scissor;
    uint8_t stencil_reference = 0;
    float depth_bias = 0, slope_bias = 0;
    std::array<float, 4> blend_constant{};
    uint32_t caller = 0;                          // guest address that issued the draw; groups draws by engine function
};

enum class CommandType : uint8_t {
    CreateTexture, CreateBuffer, DestroyTexture, DestroyBuffer, DestroyQuery,
    UpdateTexture, UpdateBuffer, GenerateMips,
    Clear, Draw, StretchRect, ColorFill, ReadTexture, QueryBegin, QueryEnd, QueryDone, Marker,
};
struct Command {
    CommandType type{};
    uint8_t flags = 0;                            // Clear: D3DCLEAR_*; UpdateBuffer: 1 = the whole buffer is replaced; StretchRect: 1 = linear
    uint32_t index = 0;                           // Draw: Frame::draws. Clear: Frame::targets. Marker: value
    TextureResource* texture = nullptr;           // target of the operation
    TextureResource* source = nullptr;
    BufferResource* buffer = nullptr;
    QueryResource* query = nullptr;
    gpu::Region region, source_region;            // Clear: region = rectangle in pixels, already clipped to the viewport
    uint32_t data = 0, bytes = 0, pitch = 0;      // in Frame::data; UpdateBuffer: region.x = byte offset in the buffer
    std::array<float, 4> color{};
    float depth = 1;
    uint32_t stencil = 0;
    std::promise<std::vector<std::byte>>* result = nullptr; // ReadTexture: rows tightly packed in the gpu format
};

// Growing does not write zeros first: a picture has megabytes of data, and all of it gets overwritten.
template <class T> struct Uninitialized : std::allocator<T> {
    template <class U> struct rebind { using other = Uninitialized<U>; };
    template <class U, class... A> void construct(U* p, A&&... a) {
        if constexpr (sizeof...(A) == 0) ::new (static_cast<void*>(p)) U;
        else ::new (static_cast<void*>(p)) U(std::forward<A>(a)...);
    }
};
using Bytes = std::vector<std::byte, Uninitialized<std::byte>>;

struct Frame {
    uint64_t number = 0;                          // counts Present calls
    uint64_t step = 0;                            // simulation step of the game that this picture shows
    bool presents = false;                        // false: a partial list, submitted because the game waits for a result
    TextureResource* back_buffer = nullptr;
    int64_t recorded_ns = 0;                      // CLOCK_MONOTONIC at Present
    Bytes data;
    std::vector<Targets> targets;
    std::vector<Draw> draws;
    std::vector<Command> commands;
    // The game sets its brightness and fades to black through the gamma ramp of the display: 256 values each for red, green
    // and blue. Presentation applies it to the whole picture; screenshots and read-backs do not contain it.
    bool has_gamma = false;
    std::array<uint16_t, 768> gamma{};
    // Known to the game layer (src/game), for enhanced rendering; valid when has_camera.
    bool has_camera = false;
    std::array<float, 16> view{}, projection{};   // row vectors, as D3DMATRIX

    template <class T> const T* at(uint32_t offset) const { return reinterpret_cast<const T*>(data.data() + offset); }
    void clear() { data.clear(); targets.clear(); draws.clear(); commands.clear(); presents = false; back_buffer = nullptr; has_camera = has_gamma = false; }
};

// The render thread, as the front end sees it.
class FrameSink {
public:
    virtual ~FrameSink() = default;
    virtual void submit(std::unique_ptr<Frame>) = 0;   // blocks while too many frames wait
    virtual std::unique_ptr<Frame> recycle() = 0;      // an empty frame, with the memory of an old one when possible
    virtual gpu::DeviceInfo device_info() const = 0;
    virtual void video_mode(uint32_t width, uint32_t height, bool fullscreen) = 0; // CreateDevice and Reset
};

struct FrontEndOptions {
    std::array<int, 2> native_size{};                  // the size the back buffer gets when the game asks for its screen size; 0 = as asked
    int multisample = 0;                               // samples forced on the back buffer and its depth buffer
    int max_anisotropy = 0;                            // 0 = as the game asks
    bool trilinear = false;                            // smooth transitions between mipmaps where the game asks for the nearest
    bool force_vsync_off = true;                       // the presentation side paces
};
void set_sink(FrameSink*);                             // before the game creates the device; null = everything is discarded
void set_options(const FrontEndOptions&);
void set_frame_hook(void (*)(Frame&));                 // called on the guest thread before a presenting frame is submitted
void register_d3d9();                                  // exports for the guest
struct Counters { uint64_t frames = 0, draws = 0, calls_failed = 0; uint32_t textures = 0, buffers = 0, shaders = 0, pipelines = 0; uint64_t texture_bytes = 0; };
Counters counters();
} // namespace xmn::d3d9
