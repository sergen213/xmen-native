#pragma once
// Graphics device interface with a Vulkan 1.3 and an OpenGL 4.5 implementation.
//
// Conventions are those of Direct3D 9 on both backends: clip space y up, depth 0..1, texture and target origin at the top
// left, winding named as seen on the screen. Vulkan uses a negative viewport height, OpenGL uses
// glClipControl(GL_UPPER_LEFT, GL_ZERO_TO_ONE) and the first vertex as provoking vertex.
//
// Every call must come from the one thread that created the device (the render thread), except where noted. The window
// belongs to the main thread. Objects are reference counted; the backend keeps the GPU side alive until the GPU is done
// with it, so callers may drop references at any time on the render thread.
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

struct SDL_Window;

namespace xmn::gpu {

// ---- objects ----------------------------------------------------------------------------------------
class Object {
public:
    virtual ~Object() = default;
    void retain() { ++refs_; }
    void release() { if (--refs_ == 0) dispose(); }
protected:
    virtual void dispose() { delete this; }  // backends queue the GPU objects for later
private:
    uint32_t refs_ = 0;                      // render thread only
};
template <class T> class Ref {
public:
    Ref() = default;
    Ref(T* p) : p_(p) { if (p_) p_->retain(); }
    Ref(const Ref& o) : Ref(o.p_) {}
    Ref(Ref&& o) noexcept : p_(std::exchange(o.p_, nullptr)) {}
    Ref& operator=(Ref o) noexcept { std::swap(p_, o.p_); return *this; }
    ~Ref() { if (p_) p_->release(); }
    T* get() const { return p_; }
    T* operator->() const { return p_; }
    explicit operator bool() const { return p_; }
private:
    T* p_ = nullptr;
};

enum class Format : uint8_t {
    None,
    R8, RG8, RGBA8, BGRA8, RGB10A2, R16, RG16, RGBA16,          // unsigned normalised
    RG8S, RGBA8S, RG16S, RGBA16S,                               // signed normalised (bump maps)
    R16F, RG16F, RGBA16F, R32F, RG32F, RGBA32F, R11G11B10F,
    R32U, RG32U,
    BC1, BC2, BC3,
    D16, D24S8, D32F, D32FS8,                                   // D24S8 may be stored as D32FS8
};
bool is_depth(Format);
bool has_stencil(Format);
bool is_compressed(Format);
uint32_t block_bytes(Format);                                   // bytes per texel, or per 4x4 block when compressed

enum class TextureKind : uint8_t { Tex2D, Cube, Tex3D, Tex2DArray };
enum class Swizzle : uint8_t { R, G, B, A, Zero, One };
struct TextureDesc {
    TextureKind kind = TextureKind::Tex2D;
    Format format = Format::RGBA8;
    uint32_t width = 1, height = 1, depth = 1;                  // depth: slices of Tex3D, layers of Tex2DArray
    uint32_t levels = 1, samples = 1;
    bool sampled = true, target = false, storage = false;       // target: colour or depth attachment, by format
    std::array<Swizzle, 4> swizzle{Swizzle::R, Swizzle::G, Swizzle::B, Swizzle::A}; // for sampling
    const char* name = "";
};
class Texture : public Object {
public:
    const TextureDesc& desc() const { return desc_; }
protected:
    explicit Texture(const TextureDesc& d) : desc_(d) {}
    TextureDesc desc_;
};

struct BufferDesc {
    uint64_t size = 0;
    bool vertex = false, index = false, uniform = false, storage = false, acceleration_input = false;
    const char* name = "";
};
class Buffer : public Object {
public:
    const BufferDesc& desc() const { return desc_; }
protected:
    explicit Buffer(const BufferDesc& d) : desc_(d) {}
    BufferDesc desc_;
};
struct Slice { Buffer* buffer = nullptr; uint64_t offset = 0, size = 0; };

// Shaders are GLSL without a #version line. The backend puts a preamble in front that defines
//   #version, the extensions it needs, XMN_VULKAN or XMN_OPENGL, and the layout macros
//   XMN_UBO(n) n < 8, XMN_TEX(n) n < 24, XMN_IMG(n) n < 8, XMN_SSBO(n) n < 8, XMN_TLAS (Vulkan with ray tracing only)
//   used as  layout(XMN_UBO(0), std140) uniform Block { ... };   layout(XMN_TEX(3)) uniform sampler2D name;
//            layout(XMN_IMG(0), rgba16f) uniform image2D name;
//   VERTEX_INDEX, INSTANCE_INDEX (starting at zero for draw(first = 0)).
// Compiled code is cached on disk by the hash of the full text.
class Program : public Object {};
struct ProgramDesc { std::string_view vertex, fragment; const char* name = ""; };       // fragment may be empty for depth only
struct ComputeDesc { std::string_view source; const char* name = ""; };

// ---- fixed state ------------------------------------------------------------------------------------
enum class VertexFormat : uint8_t {
    Float1, Float2, Float3, Float4, Color /* BGRA8 normalised */, UByte4 /* 0..255 */, UByte4N, Short2, Short4, Short2N, Short4N,
    UShort2N, UShort4N, Half2, Half4,
};
struct Attribute {
    uint8_t location = 0, stream = 0;
    VertexFormat format = VertexFormat::Float4;
    uint16_t offset = 0;
    bool operator==(const Attribute&) const = default;
};
constexpr uint32_t kMaxAttributes = 16, kMaxStreams = 16, kMaxTargets = 4;

enum class Compare : uint8_t { Never, Less, Equal, LessEqual, Greater, NotEqual, GreaterEqual, Always };
enum class StencilOp : uint8_t { Keep, Zero, Replace, IncrementClamp, DecrementClamp, Invert, IncrementWrap, DecrementWrap };
enum class Blend : uint8_t {
    Zero, One, SrcColor, InvSrcColor, SrcAlpha, InvSrcAlpha, DstAlpha, InvDstAlpha, DstColor, InvDstColor, SrcAlphaSaturate,
    Constant, InvConstant,
};
enum class BlendOp : uint8_t { Add, Subtract, ReverseSubtract, Min, Max };
enum class Cull : uint8_t { None, Clockwise, CounterClockwise };  // the winding that is removed
enum class Topology : uint8_t { Points, Lines, LineStrip, Triangles, TriangleStrip }; // fans are converted by the caller

struct StencilFace {
    StencilOp fail = StencilOp::Keep, depth_fail = StencilOp::Keep, pass = StencilOp::Keep;
    Compare compare = Compare::Always;
    bool operator==(const StencilFace&) const = default;
};
struct BlendTarget {
    bool enable = false;
    Blend src = Blend::One, dst = Blend::Zero, src_alpha = Blend::One, dst_alpha = Blend::Zero;
    BlendOp op = BlendOp::Add, op_alpha = BlendOp::Add;
    uint8_t write_mask = 0xf;                                   // bit 0 red .. bit 3 alpha
    bool operator==(const BlendTarget&) const = default;
};
// Everything that is compiled into a pipeline. Target formats and sample count come from the pass.
struct PipelineDesc {
    Program* program = nullptr;
    Topology topology = Topology::Triangles;
    std::array<Attribute, kMaxAttributes> attributes{};
    uint8_t attribute_count = 0;
    std::array<uint16_t, kMaxStreams> strides{};                // 0: the same vertex for all (default values)
    uint16_t instance_streams = 0;                              // bit n: stream n advances per instance
    Cull cull = Cull::None;
    bool wireframe = false;
    bool depth_test = false, depth_write = false;
    Compare depth_compare = Compare::LessEqual;
    bool depth_clamp = false;
    bool stencil = false;
    StencilFace front, back;                                    // front: clockwise on the screen, as in Direct3D
    uint8_t stencil_read = 0xff, stencil_write = 0xff;
    std::array<BlendTarget, kMaxTargets> blend{};
    bool alpha_to_coverage = false;
    uint32_t sample_mask = ~0u;
    bool operator==(const PipelineDesc&) const = default;
};

enum class Filter : uint8_t { Nearest, Linear };
enum class MipFilter : uint8_t { None, Nearest, Linear };
enum class Address : uint8_t { Wrap, Mirror, Clamp, Border, MirrorOnce };
struct SamplerDesc {
    Filter min = Filter::Linear, mag = Filter::Linear;
    MipFilter mip = MipFilter::None;
    Address u = Address::Clamp, v = Address::Clamp, w = Address::Clamp;
    uint8_t anisotropy = 1;
    uint8_t max_level = 0;                                      // the most detailed level that may be used
    float lod_bias = 0;
    uint32_t border_argb = 0;                                   // backends without custom borders pick the nearest of black, white, transparent
    bool compare = false;                                       // sampler2DShadow
    Compare compare_op = Compare::LessEqual;
    bool operator==(const SamplerDesc&) const = default;
};

// ---- passes -----------------------------------------------------------------------------------------
enum class Load : uint8_t { Load, Clear, Discard };
struct Attachment {
    Texture* texture = nullptr;
    uint8_t level = 0;
    uint16_t layer = 0;                                         // cube face, array layer
    Load load = Load::Load;
    Texture* resolve = nullptr;                                 // written at the end of the pass when the texture is multisampled
    bool store = true;
};
struct PassDesc {
    std::array<Attachment, kMaxTargets> color{};
    std::array<std::array<float, 4>, kMaxTargets> clear_color{};
    Attachment depth;
    Load stencil_load = Load::Load;
    float clear_depth = 1;
    uint8_t clear_stencil = 0;
    const char* name = "";
};
struct Viewport { float x = 0, y = 0, width = 0, height = 0, min_depth = 0, max_depth = 1; };
struct Rect { int32_t x = 0, y = 0, width = 0, height = 0; };
struct Region { uint32_t level = 0, layer = 0, x = 0, y = 0, z = 0, width = 0, height = 0, depth = 1; };

// ---- ray tracing (optional) ------------------------------------------------------------------------------
class AccelerationStructure : public Object {};
struct RayGeometry { Slice vertices; uint32_t stride = 0, vertex_count = 0; Slice indices; bool index32 = false; uint32_t index_count = 0; bool opaque = true; }; // float3 at offset 0
struct RayInstance { AccelerationStructure* geometry = nullptr; std::array<float, 12> transform{} /* 3x4, row major */; uint32_t id = 0; uint8_t mask = 0xff; bool double_sided = true; };
class RayTracing {                                              // used from compute shaders through GL_EXT_ray_query
public:
    virtual ~RayTracing() = default;
    virtual Ref<AccelerationStructure> build_geometry(std::span<const RayGeometry>, bool fast_build) = 0;
    virtual Ref<AccelerationStructure> build_scene(std::span<const RayInstance>) = 0;
    virtual void set_scene(AccelerationStructure*) = 0;         // XMN_TLAS
};

// ---- device -----------------------------------------------------------------------------------------
enum class Api : uint8_t { Vulkan, OpenGL };
struct DeviceDesc {
    SDL_Window* window = nullptr;                               // null: no presentation (tests, --headless)
    std::string cache_dir;                                      // empty: no disk cache
    std::string gpu;                                            // part of the wanted device name
    bool vsync = true, hdr = false, validation = false;
};
struct DeviceInfo {
    Api api = Api::Vulkan;
    std::string name, driver, api_version;
    uint32_t max_samples = 1, max_anisotropy = 1, max_texture_size = 0;
    uint64_t video_memory = 0;
    bool ray_query = false, compute = true, software = false;
};
// What the values in the window's picture mean. Srgb: as the game writes them. ScRgb: linear light, 1.0 = 80 cd/m2, may be larger.
// Hdr10: PQ and BT.2020.
enum class ColorSpace : uint8_t { Srgb, ScRgb, Hdr10 };
struct Statistics {                                             // since begin_frame
    uint32_t draws = 0, passes = 0, pipelines_bound = 0, pipelines_created = 0, programs_created = 0;
    uint64_t uploaded_bytes = 0, video_memory_used = 0;
};
struct Timing { std::string name; double milliseconds = 0; };

class Device {
public:
    virtual ~Device() = default;                                // waits for the GPU
    virtual const DeviceInfo& info() const = 0;
    virtual RayTracing* ray_tracing() { return nullptr; }

    // Creation returns null and fills last_error() on failure.
    virtual Ref<Texture> create_texture(const TextureDesc&) = 0; // contents undefined
    virtual Ref<Buffer> create_buffer(const BufferDesc&) = 0;    // GPU memory
    virtual Ref<Program> create_program(const ProgramDesc&) = 0;
    virtual Ref<Program> create_compute(const ComputeDesc&) = 0;
    // Any thread. Compiles into the backend's cache ahead of time, so that create_program with the same text is quick.
    virtual void prepare_program(const ProgramDesc&) {}
    virtual const std::string& last_error() const = 0;

    // Frames. begin_frame blocks while too many frames are in flight (two).
    virtual void begin_frame() = 0;
    virtual void end_frame() = 0;                               // submits
    virtual bool lost() const = 0;

    // Memory that lives until the end of the current frame: vertex, index, uniform or storage data. Aligned to 256 bytes.
    virtual Slice upload(std::span<const std::byte>) = 0;

    // Outside passes. Work keeps its order relative to the passes around it.
    virtual void update_buffer(Buffer*, uint64_t offset, std::span<const std::byte>) = 0;
    virtual void copy_buffer(Slice from, Slice to) = 0;
    virtual void update_texture(Texture*, const Region&, std::span<const std::byte>, uint32_t row_pitch) = 0; // pitch of block rows when compressed
    virtual void copy_texture(Texture* from, const Region&, Texture* to, const Region&) = 0;     // same format and size
    virtual void blit_texture(Texture* from, const Region&, Texture* to, const Region&, Filter) = 0; // scales and converts colour
    virtual void resolve_texture(Texture* from, Texture* to) = 0;     // whole multisampled colour or depth texture
    virtual void generate_mips(Texture*) = 0;
    virtual void clear_texture(Texture*, std::array<float, 4> color_or_depth) = 0;
    virtual void dispatch(Program* compute, uint32_t x, uint32_t y, uint32_t z) = 0;

    virtual void begin_pass(const PassDesc&) = 0;
    virtual void end_pass() = 0;
    virtual void set_viewport(const Viewport&) = 0;             // begin_pass sets the full target
    virtual void set_scissor(const Rect&) = 0;                  // begin_pass sets the full target
    virtual void set_stencil_reference(uint8_t) = 0;
    virtual void set_blend_constant(std::array<float, 4>) = 0;
    virtual void set_depth_bias(float constant, float slope) = 0; // constant in units of the depth range (0..1), as Direct3D 9
    virtual void set_pipeline(const PipelineDesc&) = 0;
    virtual void set_vertex_buffer(uint32_t stream, Buffer*, uint64_t offset) = 0; // stride comes from the pipeline
    virtual void set_index_buffer(Buffer*, uint64_t offset, bool index32) = 0;
    // Clears that respect the scissor, inside a pass.
    virtual void clear_attachments(uint32_t color_mask, std::array<float, 4> color, bool depth, float z, bool stencil, uint8_t s, const Rect&) = 0;
    virtual void draw(uint32_t first, uint32_t count, uint32_t instances = 1) = 0;
    virtual void draw_indexed(uint32_t first, uint32_t count, int32_t base_vertex, uint32_t instances = 1) = 0;

    // Resources for draws and dispatches. They stay bound until replaced; begin_frame clears them. Unset textures read as
    // opaque black. Reading a texture that is also a target of the current pass is an error, except a read-only depth target.
    virtual void set_uniforms(uint32_t slot, const Slice&) = 0;
    virtual void set_storage(uint32_t slot, const Slice&) = 0;
    virtual void set_texture(uint32_t slot, Texture*, const SamplerDesc&, bool srgb = false) = 0;
    virtual void set_image(uint32_t slot, Texture*, uint32_t level = 0) = 0;

    // Reads back a colour or depth texture, waiting for the GPU. Rows are tightly packed in the texture's format
    // (depth formats: 32-bit float). Also valid between begin_frame and end_frame, outside passes.
    virtual std::vector<std::byte> read_texture(Texture*, const Region&) = 0;
    virtual void flush() = 0;                                   // submits and waits; frame continues

    // Occlusion queries inside passes. Results arrive later; query_result returns false until then.
    virtual uint32_t begin_query() = 0;
    virtual void end_query(uint32_t) = 0;
    virtual bool query_result(uint32_t, uint64_t& samples, bool wait) = 0; // frees the query when it returns true

    // Presentation. The returned texture is a colour target of the window's size in pixels, null while minimised.
    virtual Texture* acquire_backbuffer() = 0;
    virtual void present() = 0;                                 // after end_frame
    virtual void set_vsync(bool) = 0;
    virtual ColorSpace color_space() const { return ColorSpace::Srgb; } // of the picture from acquire_backbuffer
    virtual float peak_nits() const { return 0; }               // brightest highlight of the display; 0 = not known
    virtual void window_resized(uint32_t width, uint32_t height) = 0; // any thread; takes effect at the next acquire

    // Diagnostics. Scopes nest and become debug groups and GPU timings of the frame two or three frames ago.
    virtual void begin_scope(const char* name) = 0;
    virtual void end_scope() = 0;
    virtual const std::vector<Timing>& timings() const = 0;
    virtual Statistics statistics() const = 0;
};

// Must be called on the thread that will render. For OpenGL the window needs SDL_WINDOW_OPENGL and the attributes set by
// prepare_window(), for Vulkan SDL_WINDOW_VULKAN. Without a window OpenGL uses a surfaceless EGL context.
uint64_t prepare_window(Api);                                   // main thread, before SDL_CreateWindow; returns SDL window flags
std::unique_ptr<Device> create_device(Api, const DeviceDesc&, std::string& error);
std::unique_ptr<Device> create_vulkan_device(const DeviceDesc&, std::string& error);  // src/gpu/vk
std::unique_ptr<Device> create_opengl_device(const DeviceDesc&, std::string& error);  // src/gpu/gl
} // namespace xmn::gpu
