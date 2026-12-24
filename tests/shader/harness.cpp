#include "harness.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GL/glcorearb.h>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <functional>
#include <glslang/Public/ResourceLimits.h>
#include <glslang/Public/ShaderLang.h>
#include <glslang/SPIRV/GlslangToSpv.h>
#include <memory>

#ifndef EGL_PLATFORM_SURFACELESS_MESA
#define EGL_PLATFORM_SURFACELESS_MESA 0x31DD
#endif

namespace xmn::shader::test {
namespace {
#define XMN_GL(X) \
    X(PFNGLGETSTRINGPROC, GetString) X(PFNGLCREATESHADERPROC, CreateShader) X(PFNGLSHADERSOURCEPROC, ShaderSource) X(PFNGLCOMPILESHADERPROC, CompileShader) \
    X(PFNGLGETSHADERIVPROC, GetShaderiv) X(PFNGLGETSHADERINFOLOGPROC, GetShaderInfoLog) X(PFNGLDELETESHADERPROC, DeleteShader) \
    X(PFNGLCREATEPROGRAMPROC, CreateProgram) X(PFNGLATTACHSHADERPROC, AttachShader) X(PFNGLLINKPROGRAMPROC, LinkProgram) X(PFNGLGETPROGRAMIVPROC, GetProgramiv) \
    X(PFNGLGETPROGRAMINFOLOGPROC, GetProgramInfoLog) X(PFNGLDELETEPROGRAMPROC, DeleteProgram) X(PFNGLUSEPROGRAMPROC, UseProgram) \
    X(PFNGLTRANSFORMFEEDBACKVARYINGSPROC, TransformFeedbackVaryings) X(PFNGLBEGINTRANSFORMFEEDBACKPROC, BeginTransformFeedback) \
    X(PFNGLENDTRANSFORMFEEDBACKPROC, EndTransformFeedback) X(PFNGLCREATEBUFFERSPROC, CreateBuffers) X(PFNGLNAMEDBUFFERDATAPROC, NamedBufferData) \
    X(PFNGLGETNAMEDBUFFERSUBDATAPROC, GetNamedBufferSubData) X(PFNGLDELETEBUFFERSPROC, DeleteBuffers) X(PFNGLBINDBUFFERBASEPROC, BindBufferBase) \
    X(PFNGLCREATEVERTEXARRAYSPROC, CreateVertexArrays) X(PFNGLBINDVERTEXARRAYPROC, BindVertexArray) X(PFNGLVERTEXATTRIB4FVPROC, VertexAttrib4fv) \
    X(PFNGLDRAWARRAYSPROC, DrawArrays) X(PFNGLENABLEPROC, Enable) X(PFNGLDISABLEPROC, Disable) X(PFNGLGETERRORPROC, GetError) \
    X(PFNGLCLIPCONTROLPROC, ClipControl) X(PFNGLFRONTFACEPROC, FrontFace) X(PFNGLPOINTPARAMETERIPROC, PointParameteri) X(PFNGLVIEWPORTPROC, Viewport) X(PFNGLCREATEFRAMEBUFFERSPROC, CreateFramebuffers) \
    X(PFNGLNAMEDFRAMEBUFFERTEXTUREPROC, NamedFramebufferTexture) X(PFNGLNAMEDFRAMEBUFFERDRAWBUFFERSPROC, NamedFramebufferDrawBuffers) \
    X(PFNGLNAMEDFRAMEBUFFERREADBUFFERPROC, NamedFramebufferReadBuffer) \
    X(PFNGLBINDFRAMEBUFFERPROC, BindFramebuffer) X(PFNGLCLEARBUFFERFVPROC, ClearBufferfv) X(PFNGLREADPIXELSPROC, ReadPixels) X(PFNGLDEPTHFUNCPROC, DepthFunc) \
    X(PFNGLCREATETEXTURESPROC, CreateTextures) X(PFNGLTEXTURESTORAGE2DPROC, TextureStorage2D) X(PFNGLTEXTURESTORAGE3DPROC, TextureStorage3D) \
    X(PFNGLTEXTURESUBIMAGE2DPROC, TextureSubImage2D) X(PFNGLTEXTURESUBIMAGE3DPROC, TextureSubImage3D) X(PFNGLTEXTUREPARAMETERIPROC, TextureParameteri) \
    X(PFNGLBINDTEXTUREUNITPROC, BindTextureUnit) X(PFNGLDELETETEXTURESPROC, DeleteTextures) X(PFNGLGETUNIFORMLOCATIONPROC, GetUniformLocation) \
    X(PFNGLPROGRAMUNIFORM4FVPROC, ProgramUniform4fv) X(PFNGLPROGRAMUNIFORM1FPROC, ProgramUniform1f) X(PFNGLGETUNIFORMBLOCKINDEXPROC, GetUniformBlockIndex) \
    X(PFNGLGETACTIVEUNIFORMBLOCKIVPROC, GetActiveUniformBlockiv) X(PFNGLGETACTIVEUNIFORMSIVPROC, GetActiveUniformsiv) X(PFNGLGETACTIVEUNIFORMNAMEPROC, GetActiveUniformName)
struct Functions {
#define X(type, name) type name = nullptr;
    XMN_GL(X)
#undef X
} gl;

constexpr int kSize = 4, kX = 1, kY = 2; // the target, and the pixel that is read back
GLuint framebuffer = 0;

constexpr const char* kOpenGl = "#version 450 core\n#define XMN_OPENGL 1\n#define XMN_UBO(n) binding = n\n#define XMN_TEX(n) binding = n\n";
constexpr const char* kVulkan = "#version 460\n#define XMN_VULKAN 1\n#define XMN_UBO(n) set = 0, binding = n\n#define XMN_TEX(n) set = 1, binding = n\n";

std::string start() {
    // Mesa's software driver only: these tests must not touch the graphics card.
    setenv("LIBGL_ALWAYS_SOFTWARE", "1", 1);
    setenv("GALLIUM_DRIVER", "llvmpipe", 1);
    for (const char* file : {"/usr/share/glvnd/egl_vendor.d/50_mesa.json", "/etc/glvnd/egl_vendor.d/50_mesa.json"})
        if (std::filesystem::exists(file)) setenv("__EGL_VENDOR_LIBRARY_FILENAMES", file, 1);
    const EGLDisplay display = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
    if (!display || !eglInitialize(display, nullptr, nullptr)) return "no surfaceless EGL display";
    eglBindAPI(EGL_OPENGL_API);
    const EGLint want[] = {EGL_CONTEXT_MAJOR_VERSION, 4, EGL_CONTEXT_MINOR_VERSION, 5, EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE};
    const EGLContext context = eglCreateContext(display, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, want);
    if (!context || !eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, context)) return "no OpenGL 4.5 context";
#define X(type, name) \
    if (!(gl.name = reinterpret_cast<type>(eglGetProcAddress("gl" #name)))) return "gl" #name " missing";
    XMN_GL(X)
#undef X
    const std::string renderer = reinterpret_cast<const char*>(gl.GetString(GL_RENDERER));
    if (renderer.find("llvmpipe") == renderer.npos && renderer.find("softpipe") == renderer.npos) return "not a software renderer: " + renderer;
    GLuint array;
    gl.CreateVertexArrays(1, &array);
    gl.BindVertexArray(array);
    gl.ClipControl(GL_UPPER_LEFT, GL_ZERO_TO_ONE);
    gl.FrontFace(GL_CW); // as gpu.h wants it: the front is clockwise on the screen
    gl.PointParameteri(GL_POINT_SPRITE_COORD_ORIGIN, GL_LOWER_LEFT); // window rows run downwards here, so this is the top left corner
    gl.Enable(GL_PROGRAM_POINT_SIZE);
    GLuint color[4], depth;
    gl.CreateFramebuffers(1, &framebuffer);
    gl.CreateTextures(GL_TEXTURE_2D, 4, color);
    gl.CreateTextures(GL_TEXTURE_2D, 1, &depth);
    const GLenum buffers[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2, GL_COLOR_ATTACHMENT3};
    for (int n = 0; n < 4; ++n) gl.TextureStorage2D(color[n], 1, GL_RGBA32F, kSize, kSize), gl.NamedFramebufferTexture(framebuffer, buffers[n], color[n], 0);
    gl.TextureStorage2D(depth, 1, GL_DEPTH_COMPONENT32F, kSize, kSize);
    gl.NamedFramebufferTexture(framebuffer, GL_DEPTH_ATTACHMENT, depth, 0);
    gl.NamedFramebufferDrawBuffers(framebuffer, 4, buffers);
    gl.BindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    return {};
}

GLuint compile(GLenum stage, const std::string& text, std::string& error) {
    const GLuint s = gl.CreateShader(stage);
    const char* parts[] = {kOpenGl, text.c_str()};
    gl.ShaderSource(s, 2, parts, nullptr);
    gl.CompileShader(s);
    GLint ok = 0;
    gl.GetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (ok) return s;
    char log[2048] = "";
    gl.GetShaderInfoLog(s, sizeof log, nullptr, log);
    error = std::string(log) + "\n" + text;
    gl.DeleteShader(s);
    return 0;
}
// 0 on failure.
GLuint link(const std::string& vertex, const std::string& pixel, const std::vector<const char*>& captured, std::string& error) {
    const GLuint v = compile(GL_VERTEX_SHADER, vertex, error);
    if (!v) return 0;
    const GLuint p = pixel.empty() ? 0 : compile(GL_FRAGMENT_SHADER, pixel, error);
    if (!pixel.empty() && !p) return gl.DeleteShader(v), 0;
    const GLuint program = gl.CreateProgram();
    gl.AttachShader(program, v);
    if (p) gl.AttachShader(program, p);
    if (!captured.empty()) gl.TransformFeedbackVaryings(program, static_cast<GLsizei>(captured.size()), captured.data(), GL_INTERLEAVED_ATTRIBS);
    gl.LinkProgram(program);
    gl.DeleteShader(v);
    if (p) gl.DeleteShader(p);
    GLint ok = 0;
    gl.GetProgramiv(program, GL_LINK_STATUS, &ok);
    if (ok) return program;
    char log[2048] = "";
    gl.GetProgramInfoLog(program, sizeof log, nullptr, log);
    error = std::string(log) + "\n" + vertex + "\n" + pixel;
    gl.DeleteProgram(program);
    return 0;
}

GLuint make_texture(const Texture& t) {
    GLuint name;
    const GLenum target = t.dims == 1 ? GL_TEXTURE_CUBE_MAP : t.dims == 2 ? GL_TEXTURE_3D : GL_TEXTURE_2D;
    gl.CreateTextures(target, 1, &name);
    const int size = t.kind != Texture::Coordinates ? 1 : t.dims == 0 ? 64 : 32;
    std::vector<Vec4> texels(static_cast<size_t>(size * size * (t.dims == 2 ? size : 1)));
    auto fill = [&](const std::function<Vec4(float, float, float)>& f) {
        for (int z = 0; z < (t.dims == 2 ? size : 1); ++z)
            for (int y = 0; y < size; ++y)
                for (int x = 0; x < size; ++x)
                    texels[(z * size + y) * size + x] = t.kind == Texture::Constant ? t.color : f((x + .5f) / size, (y + .5f) / size, (z + .5f) / size);
    };
    if (t.kind == Texture::Depth) {
        gl.TextureStorage2D(name, 1, GL_DEPTH_COMPONENT32F, 1, 1);
        gl.TextureSubImage2D(name, 0, 0, 0, 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, t.color.data());
        gl.TextureParameteri(name, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        gl.TextureParameteri(name, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    } else if (t.dims == 2) {
        gl.TextureStorage3D(name, 1, GL_RGBA32F, size, size, size);
        fill([](float u, float v, float w) { return Vec4{u, v, w, .75f}; });
        gl.TextureSubImage3D(name, 0, 0, 0, 0, size, size, size, GL_RGBA, GL_FLOAT, texels.data());
    } else if (t.dims == 1) {
        gl.TextureStorage2D(name, 1, GL_RGBA32F, size, size);
        for (int face = 0; face < 6; ++face) {
            fill([&](float u, float v, float) {
                const float a = 2 * u - 1, b = 2 * v - 1, l = std::sqrt(1 + a * a + b * b);
                const float d[6][3] = {{1, -b, -a}, {-1, -b, a}, {a, 1, b}, {a, -1, -b}, {a, -b, 1}, {-a, -b, -1}};
                return Vec4{d[face][0] / l, d[face][1] / l, d[face][2] / l, .75f};
            });
            gl.TextureSubImage3D(name, 0, 0, 0, face, size, size, 1, GL_RGBA, GL_FLOAT, texels.data());
        }
    } else {
        gl.TextureStorage2D(name, 1, GL_RGBA32F, size, size);
        fill([](float u, float v, float) { return Vec4{u, v, .25f, .75f}; });
        gl.TextureSubImage2D(name, 0, 0, 0, size, size, GL_RGBA, GL_FLOAT, texels.data());
    }
    gl.TextureParameteri(name, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl.TextureParameteri(name, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    for (const GLenum p : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R}) gl.TextureParameteri(name, p, GL_CLAMP_TO_EDGE);
    return name;
}

class Bound {
public:
    explicit Bound(const Bindings& b) {
        for (const auto& [slot, bytes] : b.uniforms) {
            GLuint n;
            gl.CreateBuffers(1, &n);
            // As large as any block, so that short test data is no undefined read.
            std::vector<std::byte> all(8192);
            std::copy_n(bytes.begin(), std::min(bytes.size(), all.size()), all.begin());
            gl.NamedBufferData(n, static_cast<GLsizeiptr>(all.size()), all.data(), GL_STATIC_DRAW);
            gl.BindBufferBase(GL_UNIFORM_BUFFER, slot, n);
            buffers.push_back(n);
        }
        for (const auto& [slot, t] : b.textures) {
            const GLuint n = make_texture(t);
            gl.BindTextureUnit(slot, n);
            textures.push_back(n);
        }
    }
    ~Bound() {
        gl.DeleteBuffers(static_cast<GLsizei>(buffers.size()), buffers.data());
        gl.DeleteTextures(static_cast<GLsizei>(textures.size()), textures.data());
    }
    Bound(const Bound&) = delete;
private:
    std::vector<GLuint> buffers, textures;
};
bool failed(std::string& error) {
    const GLenum e = gl.GetError();
    if (e) error = std::format("OpenGL error 0x{:x}", e);
    return e;
}
} // namespace

bool available(std::string& error) {
    static const std::string state = start();
    error = state;
    return state.empty();
}

bool run_vertex(const std::string& text, const std::array<Vec4, 16>& attributes, const Bindings& b, VertexResult& out, std::string& error, bool clip) {
    std::vector<const char*> names = {"gl_Position", "oD0", "oD1", "oT0", "oT1", "oT2", "oT3", "oT4", "oT5", "oT6", "oT7", "oFog", "gl_PointSize"};
    if (clip) names.push_back("gl_ClipDistance");
    const GLuint program = link(text, {}, names, error);
    if (!program) return false;
    std::array<float, 64> result{};
    GLuint buffer;
    gl.CreateBuffers(1, &buffer);
    gl.NamedBufferData(buffer, sizeof result, result.data(), GL_DYNAMIC_READ);
    {
        const Bound bound(b);
        gl.UseProgram(program);
        for (unsigned n = 0; n < 16; ++n) gl.VertexAttrib4fv(n, attributes[n].data());
        gl.BindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, buffer);
        gl.Enable(GL_RASTERIZER_DISCARD);
        gl.BeginTransformFeedback(GL_POINTS);
        gl.DrawArrays(GL_POINTS, 0, 1);
        gl.EndTransformFeedback();
        gl.Disable(GL_RASTERIZER_DISCARD);
        gl.GetNamedBufferSubData(buffer, 0, sizeof result, result.data());
    }
    gl.DeleteBuffers(1, &buffer);
    gl.DeleteProgram(program);
    if (failed(error)) return false;
    const float* p = result.data();
    auto read = [&](Vec4& v) { std::copy_n(p, 4, v.data()), p += 4; };
    read(out.position), read(out.color[0]), read(out.color[1]);
    for (Vec4& t : out.texcoord) read(t);
    out.fog = *p++, out.depth = *p++, out.point_size = *p++;
    std::copy_n(p, 6, out.clip.data());
    return true;
}

bool run_pixel(const std::string& text, const PixelInput& in, const Bindings& b, PixelResult& out, std::string& error) {
    constexpr float kUndrawn = -7777;
    static const std::string vertex = [] {
        std::string outputs, body;
        for (int n = 0; n < 16; ++n) {
            outputs += std::format("layout(location = {}) out {} vary{};\n", n, n == 10 ? "vec2" : "vec4", n);
            body += std::format("    vary{0} = (value[{0}] + step_[{0}] * offset){1};\n", n, n == 10 ? ".xy" : "");
        }
        // The value is reached at the centre of the pixel that is read back.
        return std::format("uniform vec4 value[16], step_[16];\nuniform float z, point;\n{}void main() {{\n"
                           "    vec2 corner = vec2(gl_VertexID & 1, gl_VertexID >> 1);\n"
                           "    float offset = (corner.x * {}.0 - {}.5) + 0.5 * (corner.y * {}.0 - {}.5);\n{}"
                           "    gl_Position = vec4(corner.x * 2.0 - 1.0, 1.0 - corner.y * 2.0, z, 1.0);\n    gl_PointSize = {}.0;\n    if (point != 0.0) gl_Position.xy = vec2(0.0);\n}}\n", outputs, kSize, kX, kSize, kY, body, kSize);
    }();
    const GLuint program = link(vertex, text, {}, error);
    if (!program) return false;
    gl.Viewport(0, 0, kSize, kSize);
    const float nothing[] = {kUndrawn, 0, 0, 0};
    for (int n = 0; n < 4; ++n) gl.ClearBufferfv(GL_COLOR, n, nothing);
    const float far = 1;
    gl.ClearBufferfv(GL_DEPTH, 0, &far);
    gl.Enable(GL_DEPTH_TEST);
    gl.DepthFunc(GL_ALWAYS);
    {
        const Bound bound(b);
        gl.UseProgram(program);
        gl.ProgramUniform4fv(program, gl.GetUniformLocation(program, "value"), 16, in.varyings[0].data());
        gl.ProgramUniform4fv(program, gl.GetUniformLocation(program, "step_"), 16, in.step[0].data());
        gl.ProgramUniform1f(program, gl.GetUniformLocation(program, "z"), in.z);
        gl.ProgramUniform1f(program, gl.GetUniformLocation(program, "point"), in.point);
        gl.DrawArrays(in.point ? GL_POINTS : GL_TRIANGLE_STRIP, 0, in.point ? 1 : 4);
        for (int n = 0; n < 4; ++n) {
            gl.NamedFramebufferReadBuffer(framebuffer, GL_COLOR_ATTACHMENT0 + static_cast<GLenum>(n));
            gl.ReadPixels(kX, kY, 1, 1, GL_RGBA, GL_FLOAT, out.color[n].data());
        }
        gl.ReadPixels(kX, kY, 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, &out.depth);
    }
    out.drawn = out.color[0][0] != kUndrawn;
    gl.DeleteProgram(program);
    return !failed(error);
}

bool link_opengl(const std::string& vertex, const std::string& pixel, std::string& error) {
    const GLuint program = link(vertex, pixel, {}, error);
    if (program) gl.DeleteProgram(program);
    return program;
}

std::map<std::string, int> uniform_offsets(const std::string& vertex, const std::string& block, int& size, std::string& error) {
    std::map<std::string, int> r;
    const GLuint program = link(vertex, {}, {}, error);
    if (!program) return r;
    const GLuint index = gl.GetUniformBlockIndex(program, block.c_str());
    if (index == GL_INVALID_INDEX) return error = "no block " + block, r;
    GLint count = 0;
    gl.GetActiveUniformBlockiv(program, index, GL_UNIFORM_BLOCK_DATA_SIZE, &size);
    gl.GetActiveUniformBlockiv(program, index, GL_UNIFORM_BLOCK_ACTIVE_UNIFORMS, &count);
    std::vector<GLint> members(static_cast<size_t>(count));
    gl.GetActiveUniformBlockiv(program, index, GL_UNIFORM_BLOCK_ACTIVE_UNIFORM_INDICES, members.data());
    for (const GLint m : members) {
        const GLuint u = static_cast<GLuint>(m);
        GLint offset;
        char name[128];
        gl.GetActiveUniformsiv(program, 1, &u, GL_UNIFORM_OFFSET, &offset);
        gl.GetActiveUniformName(program, u, sizeof name, nullptr, name);
        r[name] = offset;
    }
    gl.DeleteProgram(program);
    return r;
}

bool to_spirv(const std::string& vertex, const std::string& pixel, std::string& error) {
    static const bool initialised = glslang::InitializeProcess();
    if (!initialised) return error = "glslang does not start", false;
    const EShMessages messages = static_cast<EShMessages>(EShMsgSpvRules | EShMsgVulkanRules);
    std::vector<std::unique_ptr<glslang::TShader>> shaders;
    glslang::TProgram program;
    for (const auto& [stage, text] : {std::pair{EShLangVertex, &vertex}, std::pair{EShLangFragment, &pixel}}) {
        if (text->empty()) continue;
        auto& s = shaders.emplace_back(std::make_unique<glslang::TShader>(stage));
        const char* parts[] = {kVulkan, text->c_str()};
        s->setStrings(parts, 2);
        s->setEnvInput(glslang::EShSourceGlsl, stage, glslang::EShClientVulkan, 100);
        s->setEnvClient(glslang::EShClientVulkan, glslang::EShTargetVulkan_1_3);
        s->setEnvTarget(glslang::EShTargetSpv, glslang::EShTargetSpv_1_6);
        if (!s->parse(GetDefaultResources(), 460, false, messages)) return error = std::string(s->getInfoLog()) + "\n" + *text, false;
        program.addShader(s.get());
    }
    if (!program.link(messages)) return error = std::string(program.getInfoLog()) + "\n" + vertex + "\n" + pixel, false;
    for (const EShLanguage stage : {EShLangVertex, EShLangFragment}) {
        const glslang::TIntermediate* code = program.getIntermediate(stage);
        if (!code) continue;
        std::vector<unsigned> words;
        spv::SpvBuildLogger log;
        glslang::SpvOptions options;
        options.validate = true;
        glslang::GlslangToSpv(*code, words, &log, &options);
        const std::string text = log.getAllMessages();
        if (words.empty() || text.find("error") != text.npos) return error = text + "\n" + (stage == EShLangVertex ? vertex : pixel), false;
    }
    return true;
}
} // namespace xmn::shader::test
