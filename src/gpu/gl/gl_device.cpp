// gpu::Device for OpenGL 4.5 core with direct state access.
//
// With glClipControl(GL_UPPER_LEFT) row 0 of a target is the top of the picture, as in Direct3D and Vulkan; measure()
// explains the other way that Mesa needs. Only the window's own framebuffer is upside down, so the picture is made in a texture
// and present() copies it there mirrored.
// Every piece of context state that this file changes has a shadow; calls that would change nothing are not made.
#include "core/log.h"
#include "gpu/checks.h"
#include "gpu/gl/gl_context.h"
#include "gpu/gl/gl_debug.h"
#include "gpu/gl/gl_objects.h"
#include <atomic>
#include <bit>
#include <cmath>
#include <cstring>
#include <unordered_map>

// EXT_texture_compression_s3tc, EXT_texture_sRGB and NVX_gpu_memory_info are not part of the core header.
#ifndef GL_COMPRESSED_RGBA_S3TC_DXT1_EXT
#define GL_COMPRESSED_RGBA_S3TC_DXT1_EXT 0x83F1
#define GL_COMPRESSED_RGBA_S3TC_DXT3_EXT 0x83F2
#define GL_COMPRESSED_RGBA_S3TC_DXT5_EXT 0x83F3
#endif
#ifndef GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT1_EXT
#define GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT1_EXT 0x8C4D
#define GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT3_EXT 0x8C4E
#define GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT5_EXT 0x8C4F
#endif
#ifndef GL_GPU_MEMORY_INFO_DEDICATED_VIDMEM_NVX
#define GL_GPU_MEMORY_INFO_DEDICATED_VIDMEM_NVX 0x9047
#endif

namespace xmn::gpu::gl {
using log::Cat;

FormatInfo format_info(Format f) {
    switch (f) {
    case Format::None: break;
    case Format::R8: return {GL_R8, GL_RED, GL_UNSIGNED_BYTE};
    case Format::RG8: return {GL_RG8, GL_RG, GL_UNSIGNED_BYTE};
    case Format::RGBA8: return {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_SRGB8_ALPHA8};
    case Format::BGRA8: return {GL_RGBA8, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, GL_SRGB8_ALPHA8};
    case Format::RGB10A2: return {GL_RGB10_A2, GL_RGBA, GL_UNSIGNED_INT_2_10_10_10_REV};
    case Format::R16: return {GL_R16, GL_RED, GL_UNSIGNED_SHORT};
    case Format::RG16: return {GL_RG16, GL_RG, GL_UNSIGNED_SHORT};
    case Format::RGBA16: return {GL_RGBA16, GL_RGBA, GL_UNSIGNED_SHORT};
    case Format::RG8S: return {GL_RG8_SNORM, GL_RG, GL_BYTE};
    case Format::RGBA8S: return {GL_RGBA8_SNORM, GL_RGBA, GL_BYTE};
    case Format::RG16S: return {GL_RG16_SNORM, GL_RG, GL_SHORT};
    case Format::RGBA16S: return {GL_RGBA16_SNORM, GL_RGBA, GL_SHORT};
    case Format::R16F: return {GL_R16F, GL_RED, GL_HALF_FLOAT};
    case Format::RG16F: return {GL_RG16F, GL_RG, GL_HALF_FLOAT};
    case Format::RGBA16F: return {GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT};
    case Format::R32F: return {GL_R32F, GL_RED, GL_FLOAT};
    case Format::RG32F: return {GL_RG32F, GL_RG, GL_FLOAT};
    case Format::RGBA32F: return {GL_RGBA32F, GL_RGBA, GL_FLOAT};
    case Format::R11G11B10F: return {GL_R11F_G11F_B10F, GL_RGB, GL_UNSIGNED_INT_10F_11F_11F_REV};
    case Format::R32U: return {GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT};
    case Format::RG32U: return {GL_RG32UI, GL_RG_INTEGER, GL_UNSIGNED_INT};
    case Format::BC1: return {GL_COMPRESSED_RGBA_S3TC_DXT1_EXT, GL_COMPRESSED_RGBA_S3TC_DXT1_EXT, 0, GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT1_EXT};
    case Format::BC2: return {GL_COMPRESSED_RGBA_S3TC_DXT3_EXT, GL_COMPRESSED_RGBA_S3TC_DXT3_EXT, 0, GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT3_EXT};
    case Format::BC3: return {GL_COMPRESSED_RGBA_S3TC_DXT5_EXT, GL_COMPRESSED_RGBA_S3TC_DXT5_EXT, 0, GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT5_EXT};
    case Format::D16: return {GL_DEPTH_COMPONENT16, GL_DEPTH_COMPONENT, GL_UNSIGNED_SHORT};
    case Format::D24S8: return {GL_DEPTH24_STENCIL8, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8};
    case Format::D32F: return {GL_DEPTH_COMPONENT32F, GL_DEPTH_COMPONENT, GL_FLOAT};
    case Format::D32FS8: return {GL_DEPTH32F_STENCIL8, GL_DEPTH_STENCIL, GL_FLOAT_32_UNSIGNED_INT_24_8_REV};
    }
    return {};
}

namespace {
std::atomic<uint64_t> validation_messages;             // of all devices; the driver may report from its own thread

constexpr uint32_t kTextures = 24, kImages = 8, kUniforms = 8, kStorage = 8, kFrames = 2;
constexpr uint64_t kBlockSize = 8u << 20, kAlignment = 256;

GLenum compare(Compare c) { return GL_NEVER + GLenum(c); } // the same order as Direct3D
GLenum stencil_op(StencilOp o) {
    constexpr GLenum table[] = {GL_KEEP, GL_ZERO, GL_REPLACE, GL_INCR, GL_DECR, GL_INVERT, GL_INCR_WRAP, GL_DECR_WRAP};
    return table[size_t(o)];
}
GLenum blend_factor(Blend b) {
    constexpr GLenum table[] = {GL_ZERO, GL_ONE, GL_SRC_COLOR, GL_ONE_MINUS_SRC_COLOR, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_DST_ALPHA,
        GL_ONE_MINUS_DST_ALPHA, GL_DST_COLOR, GL_ONE_MINUS_DST_COLOR, GL_SRC_ALPHA_SATURATE, GL_CONSTANT_COLOR, GL_ONE_MINUS_CONSTANT_COLOR};
    return table[size_t(b)];
}
GLenum blend_op(BlendOp o) {
    constexpr GLenum table[] = {GL_FUNC_ADD, GL_FUNC_SUBTRACT, GL_FUNC_REVERSE_SUBTRACT, GL_MIN, GL_MAX};
    return table[size_t(o)];
}
GLenum topology(Topology t) {
    constexpr GLenum table[] = {GL_POINTS, GL_LINES, GL_LINE_STRIP, GL_TRIANGLES, GL_TRIANGLE_STRIP};
    return table[size_t(t)];
}
GLenum address(Address a) {
    constexpr GLenum table[] = {GL_REPEAT, GL_MIRRORED_REPEAT, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_BORDER, GL_MIRROR_CLAMP_TO_EDGE};
    return table[size_t(a)];
}
struct VertexType { GLint size; GLenum type; GLboolean normalized; };
VertexType vertex_type(VertexFormat f) {
    switch (f) {
    case VertexFormat::Float1: return {1, GL_FLOAT, GL_FALSE};
    case VertexFormat::Float2: return {2, GL_FLOAT, GL_FALSE};
    case VertexFormat::Float3: return {3, GL_FLOAT, GL_FALSE};
    case VertexFormat::Float4: return {4, GL_FLOAT, GL_FALSE};
    case VertexFormat::Color: return {GL_BGRA, GL_UNSIGNED_BYTE, GL_TRUE};
    case VertexFormat::UByte4: return {4, GL_UNSIGNED_BYTE, GL_FALSE};
    case VertexFormat::UByte4N: return {4, GL_UNSIGNED_BYTE, GL_TRUE};
    case VertexFormat::Short2: return {2, GL_SHORT, GL_FALSE};
    case VertexFormat::Short4: return {4, GL_SHORT, GL_FALSE};
    case VertexFormat::Short2N: return {2, GL_SHORT, GL_TRUE};
    case VertexFormat::Short4N: return {4, GL_SHORT, GL_TRUE};
    case VertexFormat::UShort2N: return {2, GL_UNSIGNED_SHORT, GL_TRUE};
    case VertexFormat::UShort4N: return {4, GL_UNSIGNED_SHORT, GL_TRUE};
    case VertexFormat::Half2: return {2, GL_HALF_FLOAT, GL_FALSE};
    case VertexFormat::Half4: return {4, GL_HALF_FLOAT, GL_FALSE};
    }
    return {4, GL_FLOAT, GL_FALSE};
}

template <class T> struct HashWords { // for keys made of 64-bit words without padding
    static_assert(std::has_unique_object_representations_v<T> && sizeof(T) % 8 == 0);
    size_t operator()(const T& key) const {
        const auto words = std::bit_cast<std::array<uint64_t, sizeof(T) / 8>>(key);
        uint64_t h = 0x9e3779b97f4a7c15;
        for (const uint64_t w : words) { h = (h ^ w) * 0xbf58476d1ce4e5b9; h ^= h >> 29; }
        return size_t(h);
    }
};

struct SamplerKey {
    uint32_t bits = 0, lod_bias = 0;
    uint64_t border = 0;
    bool operator==(const SamplerKey&) const = default;
};
constexpr SamplerKey sampler_key(const SamplerDesc& d) {
    return {uint32_t(d.min) | uint32_t(d.mag) << 1 | uint32_t(d.mip) << 2 | uint32_t(d.u) << 4 | uint32_t(d.v) << 7 | uint32_t(d.w) << 10 |
                uint32_t(d.anisotropy) << 13 | uint32_t(d.max_level & 31) << 21 | uint32_t(d.compare) << 26 | uint32_t(d.compare_op) << 27 | 1u << 30,
            std::bit_cast<uint32_t>(d.lod_bias), d.border_argb};
}

constexpr SamplerKey kPlainSampler = sampler_key({});

struct LayoutKey {
    std::array<uint32_t, kMaxAttributes> attributes{}; // location, stream, format, offset; the rest 0
    uint32_t count = 0, instance_streams = 0;
    bool operator==(const LayoutKey&) const = default;
};
struct BufferRange {
    uint64_t serial = 0, offset = 0, size = 0;
    bool operator==(const BufferRange&) const = default;
};
struct VertexArray {
    GLuint name = 0;
    uint32_t streams = 0;                              // bit mask
    std::array<BufferRange, kMaxStreams> bindings{};   // size: the stride
    uint64_t index_serial = 0;
};

struct FramebufferKey { // serial << 24 | level << 16 | layer, 0 for none
    std::array<uint64_t, kMaxTargets> color{};
    uint64_t depth = 0;
    bool operator==(const FramebufferKey&) const = default;
};
uint64_t attachment_key(const Texture* t, uint32_t level, uint32_t layer) {
    return t ? static_cast<const GlTexture*>(t)->serial << 24 | uint64_t(level) << 16 | layer : 0;
}

enum Capability : uint8_t { Scissor, DepthTest, StencilTest, CullFace, DepthClamp, OffsetFill, OffsetLine, OffsetPoint, AlphaToCoverage, SampleMask, PointSize, CapabilityCount };
constexpr GLenum capability_names[CapabilityCount] = {GL_SCISSOR_TEST, GL_DEPTH_TEST, GL_STENCIL_TEST, GL_CULL_FACE, GL_DEPTH_CLAMP, GL_POLYGON_OFFSET_FILL,
    GL_POLYGON_OFFSET_LINE, GL_POLYGON_OFFSET_POINT, GL_SAMPLE_ALPHA_TO_COVERAGE, GL_SAMPLE_MASK, GL_PROGRAM_POINT_SIZE};

enum Dirty : uint8_t { DirtyPipeline = 1, DirtyStencil = 2, DirtyBias = 4, DirtyVertices = 8, DirtyAll = 15 };
enum Kind : uint8_t { Kind2D, KindCube, Kind3D, KindArray, KindMultisample, KindCount }; // one texture of each can be bound to a unit

Rect intersect(const Rect& a, const Rect& b) {
    const int32_t x = std::max(a.x, b.x), y = std::max(a.y, b.y);
    return {x, y, std::max(std::min(a.x + a.width, b.x + b.width) - x, 0), std::max(std::min(a.y + a.height, b.y + b.height) - y, 0)};
}
bool same(const Rect& a, const Rect& b) { return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height; }

class GlDevice final : public Device {
public:
    ~GlDevice() override;
    bool init(const DeviceDesc&, std::string& error);
    Internals internals() const;

    const DeviceInfo& info() const override { return info_; }
    Ref<Texture> create_texture(const TextureDesc&) override;
    Ref<Buffer> create_buffer(const BufferDesc&) override;
    Ref<Program> create_program(const ProgramDesc&) override;
    Ref<Program> create_compute(const ComputeDesc&) override;
    const std::string& last_error() const override { return last_error_; }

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
    void set_scissor(const Rect& r) override { scissor_ = r; apply_scissor(r); }
    void set_stencil_reference(uint8_t v) override { if (stencil_reference_ != v) { stencil_reference_ = v; dirty_ |= DirtyStencil; } }
    void set_blend_constant(std::array<float, 4>) override;
    void set_depth_bias(float constant, float slope) override;
    void set_pipeline(const PipelineDesc&) override;
    void set_vertex_buffer(uint32_t stream, Buffer*, uint64_t offset) override;
    void set_index_buffer(Buffer*, uint64_t offset, bool index32) override;
    void clear_attachments(uint32_t color_mask, std::array<float, 4> color, bool depth, float z, bool stencil, uint8_t s, const Rect&) override;
    void draw(uint32_t first, uint32_t count, uint32_t instances) override;
    void draw_indexed(uint32_t first, uint32_t count, int32_t base_vertex, uint32_t instances) override;

    void set_uniforms(uint32_t slot, const Slice& s) override { if (slot < kUniforms) bind_range(GL_UNIFORM_BUFFER, slot, s, uniforms_[slot]); }
    void set_storage(uint32_t slot, const Slice& s) override { if (slot < kStorage) bind_range(GL_SHADER_STORAGE_BUFFER, slot, s, storage_[slot]); }
    void set_texture(uint32_t slot, Texture*, const SamplerDesc&, bool srgb) override;
    void set_image(uint32_t slot, Texture*, uint32_t level) override;

    std::vector<std::byte> read_texture(Texture*, const Region&) override;
    void flush() override { gl_.Finish(); }

    uint32_t begin_query() override;
    void end_query(uint32_t) override;
    bool query_result(uint32_t, uint64_t& samples, bool wait) override;

    Texture* acquire_backbuffer() override;
    void present() override;
    void set_vsync(bool on) override { context_.set_vsync(on); }
    void window_resized(uint32_t width, uint32_t height) override { window_size_.store(uint64_t(width) << 32 | height, std::memory_order_relaxed); }

    void begin_scope(const char* name) override;
    void end_scope() override;
    const std::vector<Timing>& timings() const override { return timings_; }
    Statistics statistics() const override { Statistics s = statistics_; s.video_memory_used = memory_; return s; }

private:
    struct Scope { std::string name; GLuint begin = 0, end = 0; };
    struct Frame {
        GLsync done = nullptr;
        std::vector<Ref<GlBuffer>> blocks;
        std::vector<Scope> scopes;
    };
    struct Unit { uint64_t texture = 0; SamplerKey sampler; Kind kind = Kind2D; };
    struct Query { GLuint name = 0; bool used = false; };
    struct ImageBinding { uint64_t serial = 0; uint32_t level = 0; };

    static void APIENTRY on_message(GLenum, GLenum type, GLuint, GLenum severity, GLsizei, const GLchar* text, const void*);
    bool check_allocation(const char* what);
    void label(GLenum kind, GLuint name, const char* text) { if (validation_ && text && *text) gl_.ObjectLabel(kind, name, -1, text); }
    void collect();
    void wait_for(Frame&);
    std::byte* reserve(uint64_t size, Slice&);
    // Shader writes to images and storage buffers become visible to everything that follows.
    void make_visible() { if (incoherent_) { gl_.MemoryBarrier(GL_ALL_BARRIER_BITS); incoherent_ = false; } }

    void enable(Capability, bool);
    void use_program(const GlProgram&);
    void bind_vertex_array(GLuint);
    void color_mask(uint32_t target, uint8_t mask);
    void depth_mask(bool);
    void stencil_mask(uint8_t front, uint8_t back);
    void apply_scissor(const Rect&);
    void apply_viewport(const Viewport&);
    void apply_pipeline();
    void apply_stencil();
    void apply_bias();
    void apply_vertices();
    bool prepare_draw();
    void bind_range(GLenum target, uint32_t slot, const Slice&, BufferRange& bound);
    void bind_texture(uint32_t slot, Unit&, uint64_t key, Kind, GLuint name);
    GLuint sampler(const SamplerDesc&, const SamplerKey&);
    GLuint srgb_view(GlTexture&);
    VertexArray& vertex_array(const PipelineDesc&);
    GLuint framebuffer(const FramebufferKey&, std::span<Texture* const> color, Texture* depth);
    GLuint framebuffer_of(Texture*, uint32_t level, uint32_t layer);
    void draw_blit(GlTexture& from, const Region&, GlTexture& to, const Region&, Filter);
    std::array<float, 4> probe(Program*, Format, float offset_units);
    bool measure(std::string& error);

    Context context_;
    Api gl_;
    ProgramCache programs_;
    DeviceInfo info_;
    std::string last_error_;
    Graves graves_ = std::make_shared<Graveyard>();
    uint64_t next_serial_ = 1, memory_ = 0;
    bool validation_ = false, lost_ = false, incoherent_ = false;

    std::array<Frame, kFrames> frames_;
    uint64_t frame_ = 0;
    std::vector<Ref<GlBuffer>> blocks_, free_blocks_;  // blocks_: of the frame being recorded, the last one is open
    uint64_t block_used_ = 0;
    Statistics statistics_;
    std::vector<Scope> scopes_;
    std::vector<size_t> open_scopes_;
    std::vector<GLuint> free_timers_;
    std::vector<Timing> timings_;
    std::vector<Query> queries_;
    std::vector<uint32_t> free_queries_;
    uint32_t active_query_ = 0;

    Ref<GlBuffer> zeros_;                              // for streams without a buffer
    std::array<GLuint, KindCount> black_{};
    GLuint plain_sampler_ = 0, blit_program_ = 0, blit_array_ = 0;
    std::array<float, 3> depth_units_{0x1p-16f, 0x1p-24f, 0x1p-24f};
    float anisotropy_ = 1;

    Ref<Texture> backbuffer_;
    std::atomic<uint64_t> window_size_ = 0;

    std::unordered_map<SamplerKey, GLuint, HashWords<SamplerKey>> samplers_;
    std::unordered_map<LayoutKey, VertexArray, HashWords<LayoutKey>> vertex_arrays_;
    std::unordered_map<FramebufferKey, GLuint, HashWords<FramebufferKey>> framebuffers_;

    // The current pass and what draws use.
    bool in_pass_ = false, pass_stores_ = false;
    RefusalLog refusals_;
    PassDesc pass_;
    GLuint pass_framebuffer_ = 0;
    uint32_t pass_width_ = 0, pass_height_ = 0, pass_colors_ = 0;  // pass_colors_: bit mask
    Rect scissor_;
    PipelineDesc pipeline_;
    const GlProgram* program_ = nullptr;
    VertexArray* layout_ = nullptr;
    GLenum topology_ = GL_TRIANGLES;
    uint8_t dirty_ = DirtyAll;
    uint8_t stencil_reference_ = 0;
    float bias_ = 0, slope_ = 0;
    struct Stream { GlBuffer* buffer = nullptr; uint64_t offset = 0; };
    std::array<Stream, kMaxStreams> streams_{};
    GlBuffer* index_ = nullptr;
    uint64_t index_offset_ = 0;
    bool index32_ = false;

    // Shadows of the context. The initial values are what init() sets.
    std::array<bool, CapabilityCount> enabled_{};
    std::array<Unit, kTextures> units_{};
    std::array<BufferRange, kUniforms> uniforms_{};
    std::array<BufferRange, kStorage> storage_{};
    std::array<ImageBinding, kImages> images_{};
    uint64_t bound_program_ = 0;
    GLuint bound_array_ = 0, bound_target_ = 0;
    Rect bound_scissor_{0, 0, -1, -1};
    Viewport bound_viewport_{0, 0, -1, -1, 0, 1};
    std::array<BlendTarget, kMaxTargets> blends_{};
    std::array<float, 4> blend_constant_{};
    bool depth_write_ = true, wireframe_ = false;
    Compare depth_compare_ = Compare::Less;
    Cull cull_ = Cull::CounterClockwise;               // GL_BACK
    std::array<uint8_t, 2> stencil_masks_{0xff, 0xff};
    std::array<StencilFace, 2> stencil_faces_{};
    int stencil_state_ = -1;                           // reference | read mask << 8
    uint32_t sample_mask_ = ~0u;
    float bound_slope_ = 0, bound_units_ = 0;
};

// ---- setup ------------------------------------------------------------------------------------------
void APIENTRY GlDevice::on_message(GLenum source, GLenum type, GLuint, GLenum severity, GLsizei, const GLchar* text, const void*) {
    if (source == GL_DEBUG_SOURCE_SHADER_COMPILER) return; // the caller gets these through last_error()
    if (type == GL_DEBUG_TYPE_ERROR || type == GL_DEBUG_TYPE_UNDEFINED_BEHAVIOR) {
        validation_messages.fetch_add(1, std::memory_order_relaxed);
        log::error(Cat::Renderer, "OpenGL: {}", text);
    } else if (severity != GL_DEBUG_SEVERITY_NOTIFICATION) {
        log::debug(Cat::Renderer, "OpenGL: {}", text);
    }
}

bool GlDevice::init(const DeviceDesc& d, std::string& error) {
    if (!context_.create(d, error)) return false;
    if (const char* missing = gl_.load(context_.loader())) { error = std::format("the OpenGL driver lacks {}", missing); gl_ = {}; return false; }
    GLint major = 0, minor = 0;
    gl_.GetIntegerv(GL_MAJOR_VERSION, &major);
    gl_.GetIntegerv(GL_MINOR_VERSION, &minor);
    if (major * 10 + minor < 45) { error = std::format("OpenGL {}.{} is older than 4.5", major, minor); return false; }
    validation_ = d.validation;
    if (validation_) {
        gl_.Enable(GL_DEBUG_OUTPUT);
        gl_.Enable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
        gl_.DebugMessageCallback(on_message, nullptr);
    }
    const auto text = [&](GLenum name) { return std::string(reinterpret_cast<const char*>(gl_.GetString(name))); };
    bool s3tc = false, anisotropic = false, memory = false;
    GLint extensions = 0;
    gl_.GetIntegerv(GL_NUM_EXTENSIONS, &extensions);
    for (GLint n = 0; n < extensions; ++n) {
        const std::string_view name = reinterpret_cast<const char*>(gl_.GetStringi(GL_EXTENSIONS, GLuint(n)));
        s3tc |= name == "GL_EXT_texture_compression_s3tc";
        anisotropic |= name == "GL_ARB_texture_filter_anisotropic" || name == "GL_EXT_texture_filter_anisotropic";
        memory |= name == "GL_NVX_gpu_memory_info";
    }
    if (!s3tc) { error = "the OpenGL driver cannot read DXT textures"; return false; }
    info_.api = gpu::Api::OpenGL;
    info_.name = text(GL_RENDERER);
    info_.driver = text(GL_VENDOR) + ", " + text(GL_VERSION);
    info_.api_version = std::format("{}.{}", major, minor);
    info_.software = info_.name.contains("llvmpipe") || info_.name.contains("softpipe");
    GLint size = 0, color = 1, depth = 1;
    gl_.GetIntegerv(GL_MAX_TEXTURE_SIZE, &size);
    gl_.GetIntegerv(GL_MAX_COLOR_TEXTURE_SAMPLES, &color);
    gl_.GetIntegerv(GL_MAX_DEPTH_TEXTURE_SAMPLES, &depth);
    info_.max_texture_size = uint32_t(size);
    info_.max_samples = uint32_t(std::min(color, depth));
    if (anisotropic) gl_.GetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &anisotropy_);
    info_.max_anisotropy = uint32_t(anisotropy_);
    if (memory) {
        GLint kilobytes = 0;
        gl_.GetIntegerv(GL_GPU_MEMORY_INFO_DEDICATED_VIDMEM_NVX, &kilobytes);
        info_.video_memory = uint64_t(kilobytes) << 10;
    }
    if (d.window && !d.gpu.empty() && !info_.name.contains(d.gpu))
        log::warn(Cat::Renderer, "OpenGL draws on {}; the window system decides this, not the wanted {}", info_.name, d.gpu);
    programs_.init(gl_, d.cache_dir, info_.name + "\n" + info_.driver);

    gl_.ClipControl(GL_UPPER_LEFT, GL_ZERO_TO_ONE);
    gl_.ProvokingVertex(GL_FIRST_VERTEX_CONVENTION);
    gl_.PointParameteri(GL_POINT_SPRITE_COORD_ORIGIN, GL_LOWER_LEFT); // row 0 is the top, so this puts (0, 0) at the top left
    gl_.FrontFace(GL_CW);
    gl_.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
    gl_.PixelStorei(GL_PACK_ALIGNMENT, 1);
    gl_.Disable(GL_DITHER);
    gl_.Disable(GL_FRAMEBUFFER_SRGB);
    gl_.Enable(GL_TEXTURE_CUBE_MAP_SEAMLESS);

    // Every unit has a black texture of each kind, which is what shaders read where nothing is set.
    constexpr GLenum targets[] = {GL_TEXTURE_2D, GL_TEXTURE_CUBE_MAP, GL_TEXTURE_3D, GL_TEXTURE_2D_ARRAY};
    for (size_t n = 0; n < std::size(targets); ++n) {
        gl_.CreateTextures(targets[n], 1, &black_[n]);
        if (targets[n] == GL_TEXTURE_2D || targets[n] == GL_TEXTURE_CUBE_MAP) gl_.TextureStorage2D(black_[n], 1, GL_RGBA8, 1, 1);
        else gl_.TextureStorage3D(black_[n], 1, GL_RGBA8, 1, 1, 1);
        const uint8_t black[] = {0, 0, 0, 255};
        gl_.ClearTexImage(black_[n], 0, GL_RGBA, GL_UNSIGNED_BYTE, black);
        for (GLuint unit = 0; unit < kTextures; ++unit) gl_.BindTextureUnit(unit, black_[n]);
    }
    plain_sampler_ = sampler({}, kPlainSampler);
    for (GLuint unit = 0; unit < kTextures; ++unit) {
        units_[unit].sampler = kPlainSampler;
        gl_.BindSampler(unit, plain_sampler_);
    }
    const std::vector<std::byte> nothing(kAlignment);
    const Ref<Buffer> zeros = create_buffer({.size = nothing.size(), .vertex = true, .name = "zeros"});
    if (!zeros) { error = last_error_; return false; }
    zeros_ = static_cast<GlBuffer*>(zeros.get());
    update_buffer(zeros_.get(), 0, nothing);
    gl_.CreateVertexArrays(1, &blit_array_);

    if (!measure(error)) return false;
    if (d.window) {
        window_resized(context_.initial_width(), context_.initial_height());
        context_.set_vsync(d.vsync);
    }
    return true;
}

// Draws a surface at depth 0.6 whose upper and lower edges run through the centres of rows 1 and 3, and returns the depth of
// the four rows.
std::array<float, 4> GlDevice::probe(Program* program, Format format, float offset_units) {
    std::array<float, 4> rows{};
    const Ref<Texture> target = create_texture({.format = format, .width = 4, .height = 4, .target = true});
    if (!target) return rows;
    PassDesc pass;
    pass.depth = {.texture = target.get(), .load = Load::Clear};
    begin_pass(pass);
    PipelineDesc p;
    p.program = program;
    p.topology = Topology::TriangleStrip;
    p.depth_test = p.depth_write = true;
    p.depth_compare = Compare::Always;
    set_pipeline(p);
    enable(OffsetFill, true); // set directly: apply_bias() would convert it with the unit that is wanted here
    gl_.PolygonOffset(bound_slope_ = 0, bound_units_ = offset_units);
    dirty_ &= uint8_t(~DirtyBias);
    draw(0, 4, 1);
    end_pass();
    const std::vector<std::byte> pixels = read_texture(target.get(), {.width = 1, .height = 4});
    std::memcpy(rows.data(), pixels.data(), sizeof rows);
    return rows;
}

bool GlDevice::measure(std::string& error) {
    Ref<Program> program = create_program({.vertex = "void main() { gl_Position = vec4((VERTEX_INDEX & 1) * 2 - 1, VERTEX_INDEX < 2 ? 0.25 : -0.75, 0.6, 1); }", .fragment = {}, .name = "probe"});
    if (!program) { error = last_error_; return false; }
    // One unit of glPolygonOffset is "the smallest difference that is sure to be resolved", which drivers define differently.
    // Direct3D wants plain depth, so the unit is measured. It is always a power of two.
    for (const Format f : {Format::D16, Format::D24S8, Format::D32F}) {
        constexpr float units = 4096;
        const float unit = (probe(program.get(), f, units)[2] - probe(program.get(), f, 0)[2]) / units;
        float& stored = depth_units_[f == Format::D16 ? 0 : f == Format::D24S8 ? 1 : 2];
        if (unit > 0 && std::isfinite(unit)) stored = std::exp2(std::round(std::log2(unit)));
        else log::warn(Cat::Renderer, "the size of a depth bias unit could not be measured, {} is assumed", stored);
    }
    // Direct3D gives pixels on an edge to the shape below it, and pictures of the user interface depend on that. Mesa turns the
    // rule around together with the origin. There the lower-left origin is used, and vertex stages mirror the picture instead.
    const std::array<float, 4> rows = probe(program.get(), Format::D32F, 0);
    if (rows[1] == 1 && rows[3] != 1) {
        programs_.mirror();
        gl_.ClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);
        gl_.FrontFace(GL_CCW);
    }
    pipeline_ = {};
    program_ = nullptr;
    return true;
}

GlDevice::~GlDevice() {
    if (!gl_.Finish) return; // no context, or one without the needed functions
    gl_.Finish();
    blocks_.clear();
    free_blocks_.clear();
    for (Frame& f : frames_) f.blocks.clear();
    zeros_ = {};
    backbuffer_ = {};
    collect();
    graves_->open = false; // the rest goes with the context
}

Internals GlDevice::internals() const {
    return {programs_.loaded(), uint32_t(vertex_arrays_.size()), uint32_t(samplers_.size()),
            uint32_t(framebuffers_.size()), depth_units_};
}

// ---- objects ----------------------------------------------------------------------------------------
bool GlDevice::check_allocation(const char* what) {
    const GLenum code = gl_.GetError();
    if (code == GL_NO_ERROR) return true;
    last_error_ = std::format("{}: {}", what, code == GL_OUT_OF_MEMORY ? "out of video memory" : std::format("OpenGL error {:#x}", code));
    return false;
}

Ref<Texture> GlDevice::create_texture(const TextureDesc& wanted) {
    TextureDesc d = wanted;
    d.samples = std::min(d.samples, info_.max_samples); // as the Vulkan backend: the nearest count there is, desc() tells it
    const char* name = d.name ? d.name : "";
    const FormatInfo f = format_info(d.format);
    const uint32_t largest = std::max(d.width, d.height);
    if (lost_ || !f.internal || !d.width || !d.height || !d.depth || !d.levels || largest > info_.max_texture_size || d.samples > info_.max_samples ||
        (d.samples > 1 && (d.levels > 1 || (d.kind != TextureKind::Tex2D && d.kind != TextureKind::Tex2DArray)))) {
        last_error_ = lost_ ? "the OpenGL context was lost" : std::format("texture \"{}\": {}x{}x{}, {} levels, {} samples is not possible", name, d.width, d.height, d.depth, d.levels, d.samples);
        return {};
    }
    Ref<GlTexture> t(new GlTexture(d, next_serial_++, graves_));
    const GLsizei w = GLsizei(d.width), h = GLsizei(d.height), depth = GLsizei(d.depth), levels = GLsizei(d.levels), samples = GLsizei(d.samples);
    const bool multisample = d.samples > 1;
    switch (d.kind) {
    case TextureKind::Tex2D: t->target = multisample ? GL_TEXTURE_2D_MULTISAMPLE : GL_TEXTURE_2D; break;
    case TextureKind::Cube: t->target = GL_TEXTURE_CUBE_MAP; break;
    case TextureKind::Tex3D: t->target = GL_TEXTURE_3D; break;
    case TextureKind::Tex2DArray: t->target = multisample ? GL_TEXTURE_2D_MULTISAMPLE_ARRAY : GL_TEXTURE_2D_ARRAY; break;
    }
    gl_.GetError(); // an older error must not count as this one's
    gl_.CreateTextures(t->target, 1, &t->name);
    switch (t->target) {
    case GL_TEXTURE_2D_MULTISAMPLE: gl_.TextureStorage2DMultisample(t->name, samples, f.internal, w, h, GL_TRUE); break;
    case GL_TEXTURE_2D_MULTISAMPLE_ARRAY: gl_.TextureStorage3DMultisample(t->name, samples, f.internal, w, h, depth, GL_TRUE); break;
    case GL_TEXTURE_2D: case GL_TEXTURE_CUBE_MAP: gl_.TextureStorage2D(t->name, levels, f.internal, w, h); break;
    default: gl_.TextureStorage3D(t->name, levels, f.internal, w, h, depth); break;
    }
    if (!check_allocation(name)) return {};
    if (d.swizzle != TextureDesc{}.swizzle) {
        constexpr GLint table[] = {GL_RED, GL_GREEN, GL_BLUE, GL_ALPHA, GL_ZERO, GL_ONE};
        std::array<GLint, 4> swizzle{};
        for (size_t n = 0; n < 4; ++n) swizzle[n] = table[size_t(d.swizzle[n])];
        gl_.TextureParameteriv(t->name, GL_TEXTURE_SWIZZLE_RGBA, swizzle.data());
    }
    label(GL_TEXTURE, t->name, name);
    for (uint32_t level = 0; level < d.levels; ++level) {
        const uint64_t across = is_compressed(d.format) ? (t->width(level) + 3) / 4 : t->width(level);
        const uint64_t down = is_compressed(d.format) ? (t->height(level) + 3) / 4 : t->height(level);
        const uint64_t layers = d.kind == TextureKind::Cube ? 6 : d.kind == TextureKind::Tex3D ? std::max(d.depth >> level, 1u) : d.depth;
        t->bytes += across * down * layers * d.samples * block_bytes(d.format);
    }
    memory_ += t->bytes;
    return Ref<Texture>(t.get());
}

Ref<Buffer> GlDevice::create_buffer(const BufferDesc& d) {
    if (lost_ || !d.size) { last_error_ = lost_ ? "the OpenGL context was lost" : "a buffer without a size"; return {}; }
    Ref<GlBuffer> b(new GlBuffer(d, next_serial_++, graves_));
    gl_.GetError();
    gl_.CreateBuffers(1, &b->name);
    gl_.NamedBufferStorage(b->name, GLsizeiptr(d.size), nullptr, 0);
    if (!check_allocation(d.name ? d.name : "buffer")) return {};
    label(GL_BUFFER, b->name, d.name);
    memory_ += d.size;
    return Ref<Buffer>(b.get());
}

Ref<Program> GlDevice::create_program(const ProgramDesc& d) {
    std::string error;
    const GLuint name = lost_ ? 0 : programs_.graphics(d.vertex, d.fragment, error);
    if (!name) { last_error_ = std::format("program \"{}\": {}", d.name ? d.name : "", lost_ ? "the OpenGL context was lost" : error); return {}; }
    Ref<GlProgram> p(new GlProgram(next_serial_++, graves_));
    p->name = name;
    p->point_size = d.vertex.contains("gl_PointSize");
    GLint buffers = 0;
    gl_.GetProgramInterfaceiv(name, GL_SHADER_STORAGE_BLOCK, GL_ACTIVE_RESOURCES, &buffers);
    p->stores = buffers > 0 || d.fragment.contains("imageStore") || d.fragment.contains("imageAtomic");
    GLint outputs = 0;
    if (!d.fragment.empty()) gl_.GetProgramInterfaceiv(name, GL_PROGRAM_OUTPUT, GL_ACTIVE_RESOURCES, &outputs);
    for (GLint n = 0; n < outputs; ++n) {
        constexpr GLenum wanted[] = {GL_LOCATION, GL_ARRAY_SIZE};
        std::array<GLint, 2> found{-1, 1}; // gl_FragDepth has no location
        gl_.GetProgramResourceiv(name, GL_PROGRAM_OUTPUT, GLuint(n), 2, wanted, 2, nullptr, found.data());
        if (found[0] >= 0 && found[0] < 8) p->outputs |= uint8_t(((1u << std::clamp(found[1], 1, 8)) - 1) << found[0]);
    }
    label(GL_PROGRAM, name, d.name);
    ++statistics_.programs_created;
    return Ref<Program>(p.get());
}

Ref<Program> GlDevice::create_compute(const ComputeDesc& d) {
    std::string error;
    const GLuint name = lost_ ? 0 : programs_.compute(d.source, error);
    if (!name) { last_error_ = std::format("program \"{}\": {}", d.name ? d.name : "", lost_ ? "the OpenGL context was lost" : error); return {}; }
    Ref<GlProgram> p(new GlProgram(next_serial_++, graves_));
    p->name = name;
    p->stores = true;
    label(GL_PROGRAM, name, d.name);
    ++statistics_.programs_created;
    return Ref<Program>(p.get());
}

// Deletes what lost its last reference. Only called while nothing of the caller is bound.
void GlDevice::collect() {
    if (!graves_->textures.empty()) {
        std::vector<uint64_t> serials;
        for (const GlTexture* t : graves_->textures) serials.push_back(t->serial);
        std::ranges::sort(serials);
        const auto dead = [&](uint64_t key) { return key && std::ranges::binary_search(serials, key >> 24); };
        std::erase_if(framebuffers_, [&](const auto& entry) {
            if (!dead(entry.first.depth) && std::ranges::none_of(entry.first.color, dead)) return false;
            if (bound_target_ == entry.second) bound_target_ = 0; // deleting it binds the default one
            gl_.DeleteFramebuffers(1, &entry.second);
            return true;
        });
        for (GlTexture* t : graves_->textures) {
            if (t->srgb_view) gl_.DeleteTextures(1, &t->srgb_view);
            if (t->name) gl_.DeleteTextures(1, &t->name);
            memory_ -= t->bytes;
            delete t;
        }
        graves_->textures.clear();
    }
    for (GlBuffer* b : graves_->buffers) {
        // A vertex array that is not bound would keep the memory of the buffer.
        for (auto& [key, array] : vertex_arrays_) {
            for (uint32_t n = 0; n < kMaxStreams; ++n)
                if (array.bindings[n].serial == b->serial) {
                    gl_.VertexArrayVertexBuffer(array.name, n, 0, 0, 0);
                    array.bindings[n] = {};
                }
            if (array.index_serial == b->serial) { gl_.VertexArrayElementBuffer(array.name, 0); array.index_serial = 0; }
        }
        if (b->name) { gl_.DeleteBuffers(1, &b->name); memory_ -= b->desc().size; }
        delete b;
    }
    graves_->buffers.clear();
    for (GlProgram* p : graves_->programs) { gl_.DeleteProgram(p->name); delete p; }
    graves_->programs.clear();
}

// ---- frames -----------------------------------------------------------------------------------------
void GlDevice::wait_for(Frame& f) {
    if (!f.done) return;
    for (int tries = 0; !lost_; ++tries) {
        const GLenum state = gl_.ClientWaitSync(f.done, GL_SYNC_FLUSH_COMMANDS_BIT, 1'000'000'000);
        if (state == GL_ALREADY_SIGNALED || state == GL_CONDITION_SATISFIED) break;
        if (state == GL_WAIT_FAILED || tries == 9 || gl_.GetGraphicsResetStatus() != GL_NO_ERROR) lost_ = true;
    }
    gl_.DeleteSync(f.done);
    f.done = nullptr;
    if (gl_.GetGraphicsResetStatus() != GL_NO_ERROR) lost_ = true;
    if (lost_) log::error(Cat::Renderer, "the OpenGL context was lost: the graphics device was reset or does not answer");
}

void GlDevice::begin_frame() {
    Frame& f = frames_[++frame_ % kFrames];
    wait_for(f);
    for (Ref<GlBuffer>& b : f.blocks) if (b->desc().size == kBlockSize) free_blocks_.push_back(std::move(b));
    f.blocks.clear();
    if (!f.scopes.empty()) {
        timings_.clear();
        for (Scope& s : f.scopes) {
            GLuint64 begin = 0, end = 0;
            gl_.GetQueryObjectui64v(s.begin, GL_QUERY_RESULT, &begin);
            gl_.GetQueryObjectui64v(s.end, GL_QUERY_RESULT, &end);
            timings_.push_back({std::move(s.name), end > begin ? double(end - begin) * 1e-6 : 0});
            free_timers_.push_back(s.begin);
            free_timers_.push_back(s.end);
        }
        f.scopes.clear();
    } else {
        timings_.clear();
    }

    for (uint32_t slot = 0; slot < kTextures; ++slot) set_texture(slot, nullptr, {}, false);
    for (uint32_t slot = 0; slot < kImages; ++slot) set_image(slot, nullptr, 0);
    streams_ = {};
    index_ = nullptr;
    pipeline_ = {};
    program_ = nullptr;
    layout_ = nullptr;
    dirty_ = DirtyAll;
    collect();
    if (bound_program_) { bound_program_ = 0; gl_.UseProgram(0); } // or the driver checks it against the empty bindings
    statistics_ = {};
}

void GlDevice::end_frame() {
    Frame& f = frames_[frame_ % kFrames];
    while (!open_scopes_.empty()) end_scope();
    f.scopes = std::move(scopes_);
    scopes_.clear();
    if (f.done) gl_.DeleteSync(f.done); // two ends without a begin
    f.done = gl_.FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    f.blocks.insert(f.blocks.end(), std::make_move_iterator(blocks_.begin()), std::make_move_iterator(blocks_.end()));
    blocks_.clear();
    block_used_ = 0;
    gl_.Flush();
}

std::byte* GlDevice::reserve(uint64_t size, Slice& slice) {
    const uint64_t aligned = (std::max<uint64_t>(size, 1) + kAlignment - 1) & ~(kAlignment - 1);
    if (blocks_.empty() || block_used_ + aligned > blocks_.back()->desc().size) {
        if (aligned <= kBlockSize && !free_blocks_.empty()) {
            blocks_.push_back(std::move(free_blocks_.back()));
            free_blocks_.pop_back();
        } else {
            Ref<GlBuffer> b(new GlBuffer({.size = std::max(aligned, kBlockSize)}, next_serial_++, graves_));
            constexpr GLbitfield flags = GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;
            gl_.CreateBuffers(1, &b->name);
            gl_.NamedBufferStorage(b->name, GLsizeiptr(b->desc().size), nullptr, flags);
            b->mapped = static_cast<std::byte*>(gl_.MapNamedBufferRange(b->name, 0, GLsizeiptr(b->desc().size), flags));
            label(GL_BUFFER, b->name, "upload");
            memory_ += b->desc().size;
            if (!b->mapped) { last_error_ = "no memory for uploads"; log::error(Cat::Renderer, "OpenGL: {}", last_error_); slice = {}; return nullptr; }
            blocks_.push_back(std::move(b));
        }
        block_used_ = 0;
    }
    GlBuffer* b = blocks_.back().get();
    slice = {b, block_used_, size};
    std::byte* to = b->mapped + block_used_;
    block_used_ += aligned;
    statistics_.uploaded_bytes += size;
    return to;
}

Slice GlDevice::upload(std::span<const std::byte> data) {
    Slice slice;
    if (std::byte* to = reserve(data.size(), slice); to && !data.empty()) std::memcpy(to, data.data(), data.size());
    return slice;
}

// ---- copies -----------------------------------------------------------------------------------------
void GlDevice::update_buffer(Buffer* buffer, uint64_t offset, std::span<const std::byte> data) {
    if (data.empty()) return;
    copy_buffer(upload(data), {buffer, offset, data.size()});
}

void GlDevice::copy_buffer(Slice from, Slice to) {
    if (!from.buffer || !to.buffer) return;
    make_visible();
    gl_.CopyNamedBufferSubData(static_cast<GlBuffer*>(from.buffer)->name, static_cast<GlBuffer*>(to.buffer)->name, GLintptr(from.offset), GLintptr(to.offset), GLsizeiptr(from.size));
}

void GlDevice::update_texture(Texture* texture, const Region& r, std::span<const std::byte> data, uint32_t row_pitch) {
    GlTexture& t = static_cast<GlTexture&>(*texture);
    const Format format = t.desc().format;
    const bool compressed = is_compressed(format);
    const uint64_t row = uint64_t(compressed ? (r.width + 3) / 4 : r.width) * block_bytes(format);
    const uint64_t rows = uint64_t(compressed ? (r.height + 3) / 4 : r.height) * std::max(r.depth, 1u);
    const uint64_t pitch = row_pitch ? row_pitch : row;
    if (!row || !rows) return;
    if (data.size() < pitch * (rows - 1) + row) {
        log::error(Cat::Renderer, "an update of {}x{}x{} texels needs more than {} bytes", r.width, r.height, r.depth, data.size());
        return;
    }
    Slice slice;
    std::byte* to = reserve(row * rows, slice);
    if (!to) return;
    if (pitch == row) std::memcpy(to, data.data(), row * rows);
    else for (uint64_t n = 0; n < rows; ++n) std::memcpy(to + n * row, data.data() + n * pitch, row);

    make_visible();
    const FormatInfo f = format_info(format);
    const auto* from = reinterpret_cast<const void*>(slice.offset);
    const GLint level = GLint(r.level), x = GLint(r.x), y = GLint(r.y), z = GLint(r.layer + r.z);
    const GLsizei w = GLsizei(r.width), h = GLsizei(r.height), depth = GLsizei(std::max(r.depth, 1u)), size = GLsizei(row * rows);
    gl_.BindBuffer(GL_PIXEL_UNPACK_BUFFER, static_cast<GlBuffer*>(slice.buffer)->name);
    if (t.target == GL_TEXTURE_2D) {
        if (compressed) gl_.CompressedTextureSubImage2D(t.name, level, x, y, w, h, f.internal, size, from);
        else gl_.TextureSubImage2D(t.name, level, x, y, w, h, f.format, f.type, from);
    } else { // the faces of a cube count as layers
        if (compressed) gl_.CompressedTextureSubImage3D(t.name, level, x, y, z, w, h, depth, f.internal, size, from);
        else gl_.TextureSubImage3D(t.name, level, x, y, z, w, h, depth, f.format, f.type, from);
    }
    gl_.BindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
}

void GlDevice::copy_texture(Texture* from, const Region& a, Texture* to, const Region& b) {
    make_visible();
    const GlTexture& s = static_cast<GlTexture&>(*from);
    const GlTexture& d = static_cast<GlTexture&>(*to);
    gl_.CopyImageSubData(s.name, s.target, GLint(a.level), GLint(a.x), GLint(a.y), GLint(a.layer + a.z), d.name, d.target, GLint(b.level), GLint(b.x),
                         GLint(b.y), GLint(b.layer + b.z), GLsizei(a.width), GLsizei(a.height), GLsizei(std::max(a.depth, 1u)));
}

void GlDevice::blit_texture(Texture* from, const Region& a, Texture* to, const Region& b, Filter filter) {
    make_visible();
    GlTexture& s = static_cast<GlTexture&>(*from);
    GlTexture& d = static_cast<GlTexture&>(*to);
    if (is_compressed(s.desc().format)) return draw_blit(s, a, d, b, filter); // cannot be attached to a framebuffer
    const bool depth = is_depth(s.desc().format);
    const GLbitfield what = !depth ? GL_COLOR_BUFFER_BIT : has_stencil(s.desc().format) && has_stencil(d.desc().format) ? GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT : GL_DEPTH_BUFFER_BIT;
    enable(Scissor, false);
    gl_.BlitNamedFramebuffer(framebuffer_of(from, a.level, a.layer + a.z), framebuffer_of(to, b.level, b.layer + b.z),
                             GLint(a.x), GLint(a.y), GLint(a.x + a.width), GLint(a.y + a.height), GLint(b.x), GLint(b.y), GLint(b.x + b.width), GLint(b.y + b.height),
                             what, filter == Filter::Linear && !depth ? GL_LINEAR : GL_NEAREST);
}

void GlDevice::draw_blit(GlTexture& from, const Region& a, GlTexture& to, const Region& b, Filter filter) {
    if (!blit_program_) {
        std::string error;
        blit_program_ = programs_.graphics(
            "layout(location = 0) uniform vec4 area;\nlayout(location = 0) out vec2 at;\n"
            "void main() { vec2 c = vec2(gl_VertexID == 1 ? 2 : 0, gl_VertexID == 2 ? 2 : 0); at = area.xy + c * area.zw; gl_Position = vec4(c.x * 2 - 1, 1 - c.y * 2, 0, 1); }",
            "layout(XMN_TEX(0)) uniform sampler2D source;\nlayout(location = 0) in vec2 at;\nlayout(location = 0) out vec4 color;\nvoid main() { color = textureLod(source, at, 0); }", error);
        if (!blit_program_) { log::error(Cat::Renderer, "OpenGL: the copy program: {}", error); return; }
    }
    GLuint view = 0; // one level and layer without the swizzle
    gl_.GenTextures(1, &view);
    gl_.TextureView(view, GL_TEXTURE_2D, from.name, format_info(from.desc().format).internal, a.level, 1, a.layer, 1);
    const float w = float(from.width(a.level)), h = float(from.height(a.level));
    gl_.ProgramUniform4f(blit_program_, 0, float(a.x) / w, float(a.y) / h, float(a.width) / w, float(a.height) / h);
    gl_.UseProgram(blit_program_);
    bound_program_ = 0;
    bind_vertex_array(blit_array_);
    const GLuint target = framebuffer_of(&to, b.level, b.layer + b.z);
    if (bound_target_ != target) gl_.BindFramebuffer(GL_DRAW_FRAMEBUFFER, bound_target_ = target);
    for (const Capability c : {Scissor, DepthTest, StencilTest, CullFace, AlphaToCoverage, SampleMask}) enable(c, false);
    if (blends_[0].enable) { gl_.Disablei(GL_BLEND, 0); blends_[0].enable = false; }
    if (wireframe_) { gl_.PolygonMode(GL_FRONT_AND_BACK, GL_FILL); wireframe_ = false; }
    color_mask(0, 0xf);
    apply_viewport({float(b.x), float(b.y), float(b.width), float(b.height), 0, 1});
    const Unit before = units_[0];
    gl_.BindTextureUnit(0, view);
    units_[0].texture = ~0ull; // unknown to set_texture
    if (before.texture && before.kind != Kind2D && black_[before.kind]) gl_.BindTextureUnit(0, black_[before.kind]);
    units_[0].kind = Kind2D;
    const SamplerDesc how{.min = filter, .mag = filter};
    units_[0].sampler = sampler_key(how);
    gl_.BindSampler(0, sampler(how, units_[0].sampler));
    gl_.DrawArrays(GL_TRIANGLES, 0, 3);
    set_texture(0, nullptr, {}, false);
    gl_.DeleteTextures(1, &view);
}

void GlDevice::resolve_texture(Texture* from, Texture* to) {
    const Region all{.width = from->desc().width, .height = from->desc().height};
    blit_texture(from, all, to, all, Filter::Nearest);
}

void GlDevice::generate_mips(Texture* texture) {
    if (texture->desc().levels < 2) return;
    make_visible();
    gl_.GenerateTextureMipmap(static_cast<GlTexture*>(texture)->name);
}

void GlDevice::clear_texture(Texture* texture, std::array<float, 4> value) {
    make_visible();
    const GlTexture& t = static_cast<GlTexture&>(*texture);
    const Format f = t.desc().format;
    for (GLint level = 0; level < GLint(t.desc().levels); ++level) {
        if (has_stencil(f)) {
            const struct { float depth; uint32_t stencil; } both{value[0], 0};
            gl_.ClearTexImage(t.name, level, GL_DEPTH_STENCIL, GL_FLOAT_32_UNSIGNED_INT_24_8_REV, &both);
        } else if (is_integer(f)) {
            const std::array<uint32_t, 4> whole{uint32_t(value[0]), uint32_t(value[1]), uint32_t(value[2]), uint32_t(value[3])};
            gl_.ClearTexImage(t.name, level, GL_RGBA_INTEGER, GL_UNSIGNED_INT, whole.data());
        } else {
            gl_.ClearTexImage(t.name, level, is_depth(f) ? GL_DEPTH_COMPONENT : GL_RGBA, GL_FLOAT, value.data());
        }
    }
}

void GlDevice::dispatch(Program* compute, uint32_t x, uint32_t y, uint32_t z) {
    make_visible();
    use_program(static_cast<GlProgram&>(*compute));
    dirty_ |= DirtyPipeline;
    gl_.DispatchCompute(x, y, z);
    incoherent_ = true;
}

std::vector<std::byte> GlDevice::read_texture(Texture* texture, const Region& r) {
    make_visible();
    const GlTexture* t = static_cast<GlTexture*>(texture);
    const Format format = t->desc().format;
    Ref<Texture> single;
    if (t->desc().samples > 1) {
        TextureDesc d = t->desc();
        d.samples = 1;
        d.name = "read back";
        single = create_texture(d);
        if (!single) return {};
        Region all{.layer = r.layer, .width = d.width, .height = d.height};
        blit_texture(texture, all, single.get(), all, Filter::Nearest);
        t = static_cast<GlTexture*>(single.get());
    }
    const uint32_t depth = std::max(r.depth, 1u);
    const GLint x = GLint(r.x), y = GLint(r.y), z = GLint(r.layer + r.z);
    const GLsizei w = GLsizei(r.width), h = GLsizei(r.height);
    if (is_compressed(format)) {
        std::vector<std::byte> data(size_t((r.width + 3) / 4) * ((r.height + 3) / 4) * depth * block_bytes(format));
        gl_.GetCompressedTextureSubImage(t->name, GLint(r.level), x, y, z, w, h, GLsizei(depth), GLsizei(data.size()), data.data());
        return data;
    }
    const FormatInfo f = format_info(format);
    std::vector<std::byte> data(size_t(r.width) * r.height * depth * (is_depth(format) ? 4 : block_bytes(format)));
    gl_.GetTextureSubImage(t->name, GLint(r.level), x, y, z, w, h, GLsizei(depth), is_depth(format) ? GL_DEPTH_COMPONENT : f.format,
                           is_depth(format) ? GL_FLOAT : f.type, GLsizei(data.size()), data.data());
    return data;
}

// ---- cached objects ---------------------------------------------------------------------------------
GLuint GlDevice::framebuffer(const FramebufferKey& key, std::span<Texture* const> color, Texture* depth) {
    const auto [entry, added] = framebuffers_.try_emplace(key, 0);
    if (!added) return entry->second;
    GLuint name = 0;
    gl_.CreateFramebuffers(1, &name);
    entry->second = name;
    const auto attach = [&](GLenum point, Texture* texture, uint64_t part) {
        const GlTexture& t = static_cast<GlTexture&>(*texture);
        const GLint level = GLint(part >> 16 & 0xff), layer = GLint(part & 0xffff);
        if (t.target == GL_TEXTURE_2D || t.target == GL_TEXTURE_2D_MULTISAMPLE) gl_.NamedFramebufferTexture(name, point, t.name, level);
        else gl_.NamedFramebufferTextureLayer(name, point, t.name, level, layer);
    };
    std::array<GLenum, kMaxTargets> buffers{};
    for (size_t n = 0; n < color.size(); ++n) {
        buffers[n] = color[n] ? GL_COLOR_ATTACHMENT0 + GLenum(n) : GL_NONE;
        if (color[n]) attach(buffers[n], color[n], key.color[n]);
    }
    gl_.NamedFramebufferDrawBuffers(name, kMaxTargets, buffers.data());
    if (depth) attach(has_stencil(depth->desc().format) ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT, depth, key.depth);
    if (validation_)
        if (const GLenum state = gl_.CheckNamedFramebufferStatus(name, GL_DRAW_FRAMEBUFFER); state != GL_FRAMEBUFFER_COMPLETE) {
            validation_messages.fetch_add(1, std::memory_order_relaxed);
            log::error(Cat::Renderer, "OpenGL: a combination of targets is not possible ({:#x})", state);
        }
    return name;
}

GLuint GlDevice::framebuffer_of(Texture* t, uint32_t level, uint32_t layer) {
    FramebufferKey key;
    const bool depth = is_depth(t->desc().format);
    (depth ? key.depth : key.color[0]) = attachment_key(t, level, layer);
    return framebuffer(key, {&t, depth ? 0u : 1u}, depth ? t : nullptr);
}

GLuint GlDevice::sampler(const SamplerDesc& d, const SamplerKey& key) {
    const auto [entry, added] = samplers_.try_emplace(key, 0);
    if (!added) return entry->second;
    GLuint s = 0;
    gl_.CreateSamplers(1, &s);
    entry->second = s;
    // Without mipmaps Direct3D reads the most detailed permitted level. OpenGL would read level 0 whatever the limits say.
    const bool fixed_level = d.mip == MipFilter::None && d.max_level > 0;
    const GLenum base = d.min == Filter::Linear ? GL_LINEAR : GL_NEAREST;
    const GLenum with_mips = d.min == Filter::Linear ? GL_LINEAR_MIPMAP_NEAREST : GL_NEAREST_MIPMAP_NEAREST;
    gl_.SamplerParameteri(s, GL_TEXTURE_MIN_FILTER, GLint(d.mip == MipFilter::Linear ? with_mips + 2 : d.mip == MipFilter::Nearest || fixed_level ? with_mips : base));
    gl_.SamplerParameteri(s, GL_TEXTURE_MAG_FILTER, d.mag == Filter::Linear ? GL_LINEAR : GL_NEAREST);
    gl_.SamplerParameterf(s, GL_TEXTURE_MIN_LOD, d.max_level ? float(d.max_level) : -1000.f);
    if (fixed_level) gl_.SamplerParameterf(s, GL_TEXTURE_MAX_LOD, float(d.max_level));
    gl_.SamplerParameterf(s, GL_TEXTURE_LOD_BIAS, d.lod_bias);
    gl_.SamplerParameteri(s, GL_TEXTURE_WRAP_S, GLint(address(d.u)));
    gl_.SamplerParameteri(s, GL_TEXTURE_WRAP_T, GLint(address(d.v)));
    gl_.SamplerParameteri(s, GL_TEXTURE_WRAP_R, GLint(address(d.w)));
    if (anisotropy_ > 1 && d.anisotropy > 1) gl_.SamplerParameterf(s, GL_TEXTURE_MAX_ANISOTROPY, std::min(float(d.anisotropy), anisotropy_));
    const uint32_t c = d.border_argb;
    const float border[] = {float(c >> 16 & 255) / 255, float(c >> 8 & 255) / 255, float(c & 255) / 255, float(c >> 24) / 255};
    gl_.SamplerParameterfv(s, GL_TEXTURE_BORDER_COLOR, border);
    if (d.compare) {
        gl_.SamplerParameteri(s, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        gl_.SamplerParameteri(s, GL_TEXTURE_COMPARE_FUNC, GLint(compare(d.compare_op)));
    }
    return s;
}

GLuint GlDevice::srgb_view(GlTexture& t) {
    if (t.srgb_view) return t.srgb_view;
    const GLenum format = format_info(t.desc().format).srgb;
    if (!format) return t.name;
    gl_.GenTextures(1, &t.srgb_view);
    const GLuint layers = t.desc().kind == TextureKind::Cube ? 6 : t.desc().kind == TextureKind::Tex2DArray ? t.desc().depth : 1;
    gl_.TextureView(t.srgb_view, t.target, t.name, format, 0, t.desc().levels, 0, layers);
    std::array<GLint, 4> swizzle{};
    constexpr GLint table[] = {GL_RED, GL_GREEN, GL_BLUE, GL_ALPHA, GL_ZERO, GL_ONE};
    for (size_t n = 0; n < 4; ++n) swizzle[n] = table[size_t(t.desc().swizzle[n])];
    gl_.TextureParameteriv(t.srgb_view, GL_TEXTURE_SWIZZLE_RGBA, swizzle.data());
    return t.srgb_view;
}

VertexArray& GlDevice::vertex_array(const PipelineDesc& d) {
    LayoutKey key;
    key.count = std::min<uint32_t>(d.attribute_count, kMaxAttributes);
    key.instance_streams = d.instance_streams;
    for (uint32_t n = 0; n < key.count; ++n) {
        const Attribute& a = d.attributes[n];
        key.attributes[n] = uint32_t(a.location) | uint32_t(a.stream) << 5 | uint32_t(a.format) << 10 | uint32_t(a.offset) << 16;
    }
    const auto [entry, added] = vertex_arrays_.try_emplace(key);
    VertexArray& v = entry->second;
    if (!added) return v;
    gl_.CreateVertexArrays(1, &v.name);
    for (uint32_t n = 0; n < key.count; ++n) {
        const Attribute& a = d.attributes[n];
        const VertexType t = vertex_type(a.format);
        gl_.EnableVertexArrayAttrib(v.name, a.location);
        gl_.VertexArrayAttribFormat(v.name, a.location, t.size, t.type, t.normalized, a.offset);
        gl_.VertexArrayAttribBinding(v.name, a.location, a.stream);
        v.streams |= 1u << a.stream;
    }
    for (uint32_t n = 0; n < kMaxStreams; ++n) if (v.streams & d.instance_streams & 1u << n) gl_.VertexArrayBindingDivisor(v.name, n, 1);
    return v;
}

// ---- context state ----------------------------------------------------------------------------------
void GlDevice::enable(Capability c, bool on) {
    if (enabled_[c] == on) return;
    enabled_[c] = on;
    if (on) gl_.Enable(capability_names[c]); else gl_.Disable(capability_names[c]);
}
void GlDevice::use_program(const GlProgram& p) {
    if (bound_program_ == p.serial) return;
    bound_program_ = p.serial;
    gl_.UseProgram(p.name);
}
void GlDevice::bind_vertex_array(GLuint name) { if (bound_array_ != name) gl_.BindVertexArray(bound_array_ = name); }
void GlDevice::color_mask(uint32_t target, uint8_t mask) {
    if (blends_[target].write_mask == mask) return;
    blends_[target].write_mask = mask;
    gl_.ColorMaski(target, mask & 1, mask >> 1 & 1, mask >> 2 & 1, mask >> 3 & 1);
}
void GlDevice::depth_mask(bool on) { if (depth_write_ != on) gl_.DepthMask(depth_write_ = on); }
void GlDevice::stencil_mask(uint8_t front, uint8_t back) {
    if (stencil_masks_[0] != front) gl_.StencilMaskSeparate(GL_FRONT, stencil_masks_[0] = front);
    if (stencil_masks_[1] != back) gl_.StencilMaskSeparate(GL_BACK, stencil_masks_[1] = back);
}
void GlDevice::apply_scissor(const Rect& r) {
    if (same(bound_scissor_, r)) return;
    bound_scissor_ = r;
    gl_.Scissor(r.x, r.y, std::max(r.width, 0), std::max(r.height, 0));
}
void GlDevice::apply_viewport(const Viewport& v) {
    Viewport& b = bound_viewport_;
    if (b.x != v.x || b.y != v.y || b.width != v.width || b.height != v.height) gl_.ViewportIndexedf(0, v.x, v.y, v.width, v.height);
    if (b.min_depth != v.min_depth || b.max_depth != v.max_depth) gl_.DepthRangef(v.min_depth, v.max_depth);
    b = v;
}

void GlDevice::apply_pipeline() {
    const PipelineDesc& d = pipeline_;
    use_program(*program_);
    topology_ = topology(d.topology);
    enable(PointSize, program_->point_size);
    enable(CullFace, d.cull != Cull::None);
    if (d.cull != Cull::None && cull_ != d.cull) {
        cull_ = d.cull;
        gl_.CullFace(d.cull == Cull::Clockwise ? GL_FRONT : GL_BACK); // clockwise is the front
    }
    if (wireframe_ != d.wireframe) { wireframe_ = d.wireframe; gl_.PolygonMode(GL_FRONT_AND_BACK, d.wireframe ? GL_LINE : GL_FILL); }
    enable(DepthTest, d.depth_test);
    if (d.depth_test) {
        depth_mask(d.depth_write);
        if (depth_compare_ != d.depth_compare) gl_.DepthFunc(compare(depth_compare_ = d.depth_compare));
    }
    enable(DepthClamp, d.depth_clamp);
    enable(StencilTest, d.stencil);
    enable(AlphaToCoverage, d.alpha_to_coverage);
    enable(SampleMask, d.sample_mask != ~0u);
    if (sample_mask_ != d.sample_mask) gl_.SampleMaski(0, sample_mask_ = d.sample_mask);
    for (uint32_t n = 0; n < kMaxTargets; ++n) {
        if (!(pass_colors_ & 1u << n)) continue;
        const BlendTarget& want = d.blend[n];
        BlendTarget& now = blends_[n];
        // Targets without an output keep their content; NVIDIA's driver would repeat the first output there.
        const uint8_t mask = program_->outputs & 1u << n ? want.write_mask : 0;
        color_mask(n, mask);
        if (now.enable != want.enable) { now.enable = want.enable; if (want.enable) gl_.Enablei(GL_BLEND, n); else gl_.Disablei(GL_BLEND, n); }
        if (!want.enable) continue;
        if (now.src != want.src || now.dst != want.dst || now.src_alpha != want.src_alpha || now.dst_alpha != want.dst_alpha)
            gl_.BlendFuncSeparatei(n, blend_factor(want.src), blend_factor(want.dst), blend_factor(want.src_alpha), blend_factor(want.dst_alpha));
        if (now.op != want.op || now.op_alpha != want.op_alpha) gl_.BlendEquationSeparatei(n, blend_op(want.op), blend_op(want.op_alpha));
        now = want;
        now.write_mask = mask;
    }
    VertexArray& v = vertex_array(d);
    layout_ = &v;
    dirty_ |= DirtyVertices; // the strides may differ
    if (d.stencil) dirty_ |= DirtyStencil;
}

void GlDevice::apply_stencil() {
    const PipelineDesc& d = pipeline_;
    if (!d.stencil) return;
    stencil_mask(d.stencil_write, d.stencil_write);
    const int state = stencil_reference_ | d.stencil_read << 8;
    const std::array<const StencilFace*, 2> want{&d.front, &d.back};
    for (size_t n = 0; n < 2; ++n) {
        const GLenum side = n ? GL_BACK : GL_FRONT;
        const StencilFace &w = *want[n], &now = stencil_faces_[n];
        if (state != stencil_state_ || w.compare != now.compare) gl_.StencilFuncSeparate(side, compare(w.compare), stencil_reference_, d.stencil_read);
        if (w.fail != now.fail || w.depth_fail != now.depth_fail || w.pass != now.pass) gl_.StencilOpSeparate(side, stencil_op(w.fail), stencil_op(w.depth_fail), stencil_op(w.pass));
        stencil_faces_[n] = w;
    }
    stencil_state_ = state;
}

void GlDevice::apply_bias() {
    const bool on = (bias_ != 0 || slope_ != 0) && pass_.depth.texture;
    for (const Capability c : {OffsetFill, OffsetLine, OffsetPoint}) enable(c, on);
    if (!on) return;
    const Format f = pass_.depth.texture->desc().format;
    const float units = bias_ / depth_units_[f == Format::D16 ? 0 : f == Format::D24S8 ? 1 : 2];
    if (bound_slope_ == slope_ && bound_units_ == units) return;
    gl_.PolygonOffset(bound_slope_ = slope_, bound_units_ = units);
}

void GlDevice::apply_vertices() {
    VertexArray& v = *layout_;
    bind_vertex_array(v.name);
    for (uint32_t left = v.streams; left; left &= left - 1) {
        const uint32_t n = uint32_t(std::countr_zero(left));
        const Stream& s = streams_[n];
        const GlBuffer& b = s.buffer ? *s.buffer : *zeros_.get();
        const BufferRange want{b.serial, s.offset, s.buffer ? pipeline_.strides[n] : 0u};
        if (v.bindings[n] == want) continue;
        v.bindings[n] = want;
        gl_.BindVertexBuffer(n, b.name, GLintptr(want.offset), GLsizei(want.size));
    }
}

bool GlDevice::prepare_draw() {
    if (!in_pass_ || !program_) return false;
    if (dirty_) {
        if (dirty_ & DirtyPipeline) apply_pipeline();
        if (dirty_ & DirtyStencil) apply_stencil();
        if (dirty_ & DirtyBias) apply_bias();
        if (dirty_ & DirtyVertices) apply_vertices();
        dirty_ = 0;
    }
    pass_stores_ |= program_->stores;
    ++statistics_.draws;
    return true;
}

// ---- passes -----------------------------------------------------------------------------------------
void GlDevice::begin_pass(const PassDesc& d) {
    PassShape shape;
    if (const std::string why = check_pass(d, shape); !why.empty()) { // draws and clears do nothing until the next begin_pass
        refusals_.add(d.name, why);
        return;
    }
    make_visible();
    FramebufferKey key;
    std::array<Texture*, kMaxTargets> color{};
    pass_colors_ = 0;
    for (uint32_t n = kMaxTargets; n-- > 0;) {
        const Attachment& a = d.color[n];
        if (!a.texture) continue;
        color[n] = a.texture;
        key.color[n] = attachment_key(a.texture, a.level, a.layer);
        pass_colors_ |= 1u << n;
    }
    key.depth = attachment_key(d.depth.texture, d.depth.level, d.depth.layer);
    pass_ = d;
    in_pass_ = true;
    ++statistics_.passes;
    if (validation_) gl_.PushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, -1, d.name && *d.name ? d.name : "pass");
    pass_framebuffer_ = framebuffer(key, color, d.depth.texture);
    if (bound_target_ != pass_framebuffer_) gl_.BindFramebuffer(GL_DRAW_FRAMEBUFFER, bound_target_ = pass_framebuffer_);
    pass_width_ = shape.width;
    pass_height_ = shape.height;
    dirty_ |= DirtyPipeline | DirtyBias;
    set_viewport({0, 0, float(pass_width_), float(pass_height_), 0, 1});
    set_scissor({0, 0, int32_t(pass_width_), int32_t(pass_height_)});
    enable(Scissor, true);

    std::array<GLenum, kMaxTargets + 2> unused{};
    GLsizei unused_count = 0;
    for (uint32_t n = 0; n < kMaxTargets; ++n) {
        if (!color[n]) continue;
        if (d.color[n].load == Load::Discard) unused[size_t(unused_count++)] = GL_COLOR_ATTACHMENT0 + n;
        if (d.color[n].load == Load::Clear) clear_attachments(1u << n, d.clear_color[n], false, 0, false, 0, scissor_);
    }
    if (d.depth.texture) {
        const bool stencil = has_stencil(d.depth.texture->desc().format);
        if (d.depth.load == Load::Discard) unused[size_t(unused_count++)] = GL_DEPTH_ATTACHMENT;
        if (stencil && d.stencil_load == Load::Discard) unused[size_t(unused_count++)] = GL_STENCIL_ATTACHMENT;
        clear_attachments(0, {}, d.depth.load == Load::Clear, d.clear_depth, stencil && d.stencil_load == Load::Clear, d.clear_stencil, scissor_);
    }
    if (unused_count) gl_.InvalidateNamedFramebufferData(pass_framebuffer_, unused_count, unused.data());
}

void GlDevice::end_pass() {
    if (!in_pass_) return;
    in_pass_ = false;
    incoherent_ |= pass_stores_;
    pass_stores_ = false;
    std::array<GLenum, kMaxTargets + 1> unused{};
    GLsizei unused_count = 0;
    const auto finish = [&](const Attachment& a, GLenum point) {
        if (!a.texture) return;
        if (a.resolve && a.texture->desc().samples > 1) {
            const Region from{.level = a.level, .layer = a.layer, .width = pass_width_, .height = pass_height_};
            blit_texture(a.texture, from, a.resolve, {.width = pass_width_, .height = pass_height_}, Filter::Nearest);
        }
        if (!a.store) unused[size_t(unused_count++)] = point;
    };
    for (uint32_t n = 0; n < kMaxTargets; ++n) finish(pass_.color[n], GL_COLOR_ATTACHMENT0 + n);
    finish(pass_.depth, pass_.depth.texture && has_stencil(pass_.depth.texture->desc().format) ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT);
    if (unused_count) gl_.InvalidateNamedFramebufferData(pass_framebuffer_, unused_count, unused.data());
    if (validation_) gl_.PopDebugGroup();
}

void GlDevice::set_viewport(const Viewport& v) { apply_viewport(v); }

void GlDevice::set_blend_constant(std::array<float, 4> c) {
    if (blend_constant_ == c) return;
    blend_constant_ = c;
    gl_.BlendColor(c[0], c[1], c[2], c[3]);
}

void GlDevice::set_depth_bias(float constant, float slope) {
    if (bias_ == constant && slope_ == slope) return;
    bias_ = constant;
    slope_ = slope;
    dirty_ |= DirtyBias;
}

void GlDevice::set_pipeline(const PipelineDesc& d) {
    // Equal bytes are the common case and much cheaper to see than equal members; padding can only make them differ.
    if (program_ && (std::memcmp(&d, &pipeline_, sizeof d) == 0 || d == pipeline_)) return;
    pipeline_ = d;
    program_ = static_cast<const GlProgram*>(d.program);
    dirty_ |= DirtyPipeline;
    ++statistics_.pipelines_bound;
}

void GlDevice::set_vertex_buffer(uint32_t stream, Buffer* buffer, uint64_t offset) {
    if (stream >= kMaxStreams) return;
    streams_[stream] = {static_cast<GlBuffer*>(buffer), buffer ? offset : 0};
    dirty_ |= DirtyVertices;
}

void GlDevice::set_index_buffer(Buffer* buffer, uint64_t offset, bool index32) {
    index_ = static_cast<GlBuffer*>(buffer);
    index_offset_ = offset;
    index32_ = index32;
}

void GlDevice::clear_attachments(uint32_t color, std::array<float, 4> value, bool depth, float z, bool stencil, uint8_t s, const Rect& r) {
    if (!in_pass_) return; // the textures of the last pass may be gone
    color &= pass_colors_;
    stencil = stencil && pass_.depth.texture && has_stencil(pass_.depth.texture->desc().format);
    depth = depth && pass_.depth.texture;
    const Rect area = intersect(r, scissor_);
    if (!(color || depth || stencil) || area.width <= 0 || area.height <= 0) return;
    apply_scissor(area);
    for (uint32_t n = 0; n < kMaxTargets; ++n) {
        if (!(color & 1u << n)) continue;
        color_mask(n, 0xf); // Direct3D clears ignore the masks, OpenGL clears obey them
        if (is_integer(pass_.color[n].texture->desc().format)) {
            const std::array<GLuint, 4> whole{GLuint(value[0]), GLuint(value[1]), GLuint(value[2]), GLuint(value[3])};
            gl_.ClearNamedFramebufferuiv(pass_framebuffer_, GL_COLOR, GLint(n), whole.data());
        } else {
            gl_.ClearNamedFramebufferfv(pass_framebuffer_, GL_COLOR, GLint(n), value.data());
        }
    }
    if (depth) depth_mask(true);
    if (stencil) stencil_mask(0xff, 0xff);
    const GLint stencil_value = s;
    if (depth && stencil) gl_.ClearNamedFramebufferfi(pass_framebuffer_, GL_DEPTH_STENCIL, 0, z, stencil_value);
    else if (depth) gl_.ClearNamedFramebufferfv(pass_framebuffer_, GL_DEPTH, 0, &z);
    else if (stencil) gl_.ClearNamedFramebufferiv(pass_framebuffer_, GL_STENCIL, 0, &stencil_value);
    apply_scissor(scissor_);
    dirty_ |= DirtyPipeline;
}

void GlDevice::draw(uint32_t first, uint32_t count, uint32_t instances) {
    if (!count || !instances || !prepare_draw()) return;
    if (instances == 1) gl_.DrawArrays(topology_, GLint(first), GLsizei(count));
    else gl_.DrawArraysInstanced(topology_, GLint(first), GLsizei(count), GLsizei(instances));
}

void GlDevice::draw_indexed(uint32_t first, uint32_t count, int32_t base_vertex, uint32_t instances) {
    if (!count || !instances || !index_ || !prepare_draw()) return;
    if (layout_->index_serial != index_->serial) {
        layout_->index_serial = index_->serial;
        gl_.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, index_->name);
    }
    const GLenum type = index32_ ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT;
    const auto* at = reinterpret_cast<const void*>(index_offset_ + uint64_t(first) * (index32_ ? 4 : 2));
    if (instances == 1) gl_.DrawElementsBaseVertex(topology_, GLsizei(count), type, at, base_vertex);
    else gl_.DrawElementsInstancedBaseVertex(topology_, GLsizei(count), type, at, GLsizei(instances), base_vertex);
}

// ---- bindings ---------------------------------------------------------------------------------------
void GlDevice::bind_range(GLenum target, uint32_t slot, const Slice& s, BufferRange& bound) {
    if (!s.buffer) return;
    const GlBuffer& b = static_cast<const GlBuffer&>(*s.buffer);
    const BufferRange want{b.serial, s.offset, s.size ? s.size : b.desc().size - s.offset};
    if (bound == want) return;
    bound = want;
    gl_.BindBufferRange(target, slot, b.name, GLintptr(want.offset), GLsizeiptr(want.size));
}

void GlDevice::bind_texture(uint32_t slot, Unit& unit, uint64_t key, Kind kind, GLuint name) {
    // Units hold one texture per kind. The one of another kind has to go, or a shader could still read it.
    // Multisampled ones may stay: there is no black one, and binding 0 would remove all kinds.
    if (unit.texture && unit.kind != kind && black_[unit.kind]) gl_.BindTextureUnit(slot, black_[unit.kind]);
    if (name) gl_.BindTextureUnit(slot, name);
    unit.texture = key;
    unit.kind = kind;
}

void GlDevice::set_texture(uint32_t slot, Texture* texture, const SamplerDesc& how, bool srgb) {
    if (slot >= kTextures) return;
    Unit& unit = units_[slot];
    if (!texture) {
        if (unit.texture) bind_texture(slot, unit, 0, unit.kind, black_[unit.kind]);
        if (unit.sampler != kPlainSampler) { // it might compare depths, which black has not
            unit.sampler = kPlainSampler;
            gl_.BindSampler(slot, plain_sampler_);
        }
        return;
    }
    GlTexture& t = static_cast<GlTexture&>(*texture);
    if (const uint64_t key = t.serial << 1 | uint64_t(srgb); unit.texture != key)
        bind_texture(slot, unit, key, t.desc().samples > 1 ? KindMultisample : Kind(t.desc().kind), srgb ? srgb_view(t) : t.name);
    if (const SamplerKey key = sampler_key(how); unit.sampler != key) {
        unit.sampler = key;
        gl_.BindSampler(slot, sampler(how, key));
    }
}

void GlDevice::set_image(uint32_t slot, Texture* texture, uint32_t level) {
    if (slot >= kImages) return;
    ImageBinding& bound = images_[slot];
    const GlTexture* t = static_cast<GlTexture*>(texture);
    const uint64_t serial = t ? t->serial : 0;
    if (bound.serial == serial && (!t || bound.level == level)) return;
    bound = {serial, level};
    gl_.BindImageTexture(slot, t ? t->name : 0, GLint(level), GL_TRUE, 0, GL_READ_WRITE, t ? format_info(t->desc().format).internal : GL_R8);
}

// ---- queries and scopes -----------------------------------------------------------------------------
uint32_t GlDevice::begin_query() {
    if (active_query_) { log::error(Cat::Renderer, "occlusion queries cannot overlap"); return 0; }
    if (free_queries_.empty()) {
        queries_.emplace_back();
        gl_.CreateQueries(GL_SAMPLES_PASSED, 1, &queries_.back().name);
        free_queries_.push_back(uint32_t(queries_.size()));
    }
    active_query_ = free_queries_.back();
    free_queries_.pop_back();
    queries_[active_query_ - 1].used = true;
    gl_.BeginQuery(GL_SAMPLES_PASSED, queries_[active_query_ - 1].name);
    return active_query_;
}

void GlDevice::end_query(uint32_t id) {
    if (!id || id != active_query_) return;
    gl_.EndQuery(GL_SAMPLES_PASSED);
    active_query_ = 0;
}

bool GlDevice::query_result(uint32_t id, uint64_t& samples, bool wait) {
    samples = 0;
    if (!id || id > queries_.size() || !queries_[id - 1].used) return true;
    if (id == active_query_) return false;
    Query& q = queries_[id - 1];
    if (!wait && !lost_) {
        GLuint64 ready = 0;
        gl_.GetQueryObjectui64v(q.name, GL_QUERY_RESULT_AVAILABLE, &ready);
        if (!ready) return false;
    }
    GLuint64 result = 0;
    gl_.GetQueryObjectui64v(q.name, GL_QUERY_RESULT, &result);
    samples = result;
    q.used = false;
    free_queries_.push_back(id);
    return true;
}

void GlDevice::begin_scope(const char* name) {
    if (validation_) gl_.PushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, -1, name);
    while (free_timers_.size() < 2) {
        std::array<GLuint, 32> more{};
        gl_.CreateQueries(GL_TIMESTAMP, GLsizei(more.size()), more.data());
        free_timers_.insert(free_timers_.end(), more.begin(), more.end());
    }
    Scope s{name, free_timers_[free_timers_.size() - 1], free_timers_[free_timers_.size() - 2]};
    free_timers_.resize(free_timers_.size() - 2);
    gl_.QueryCounter(s.begin, GL_TIMESTAMP);
    open_scopes_.push_back(scopes_.size());
    scopes_.push_back(std::move(s));
}

void GlDevice::end_scope() {
    if (open_scopes_.empty()) return;
    gl_.QueryCounter(scopes_[open_scopes_.back()].end, GL_TIMESTAMP);
    open_scopes_.pop_back();
    if (validation_) gl_.PopDebugGroup();
}

// ---- window -----------------------------------------------------------------------------------------
Texture* GlDevice::acquire_backbuffer() {
    const uint64_t size = window_size_.load(std::memory_order_relaxed);
    const uint32_t width = uint32_t(size >> 32), height = uint32_t(size);
    if (!width || !height || lost_) return nullptr;
    if (!backbuffer_ || backbuffer_->desc().width != width || backbuffer_->desc().height != height)
        backbuffer_ = create_texture({.format = Format::RGBA8, .width = width, .height = height, .target = true, .name = "window"});
    return backbuffer_.get();
}

void GlDevice::present() {
    if (!backbuffer_ || lost_ || !window_size_.load(std::memory_order_relaxed)) return;
    const GLint w = GLint(backbuffer_->desc().width), h = GLint(backbuffer_->desc().height);
    make_visible();
    enable(Scissor, false);
    // Copy only, never draw here: Mesa since 22.3 can mirror gl_FragCoord when draws alternate between the window and other targets
    // (test RowsKeepTheirDirectionAfterThePictureWasShown).
    // Mesa notices a new window size only when the window's framebuffer gets bound, so a named blit would keep the first size.
    gl_.BindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer_of(backbuffer_.get(), 0, 0));
    gl_.BindFramebuffer(GL_DRAW_FRAMEBUFFER, bound_target_ = 0);
    gl_.BlitFramebuffer(0, 0, w, h, 0, h, w, 0, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    if (!context_.swap()) log::warn(Cat::Renderer, "the picture could not be shown");
}
} // namespace

Internals internals(const Device& device) { return static_cast<const GlDevice&>(device).internals(); }
} // namespace xmn::gpu::gl

namespace xmn::gpu {
uint64_t opengl_validation_messages() { return gl::validation_messages.load(std::memory_order_relaxed); }

std::unique_ptr<Device> create_opengl_device(const DeviceDesc& d, std::string& error) {
    auto device = std::make_unique<gl::GlDevice>();
    if (!device->init(d, error)) return nullptr;
    return device;
}
} // namespace xmn::gpu
