#include "core/atomic_file.h"
#include "core/log.h"
#include "gpu/gl/gl_objects.h"
#include <cstring>
#include <fstream>

namespace xmn::gpu::gl {
namespace {
constexpr std::string_view preamble = R"(#version 450 core
#define XMN_OPENGL 1
#define XMN_UBO(n) binding = n
#define XMN_TEX(n) binding = n
#define XMN_IMG(n) binding = n
#define XMN_SSBO(n) binding = n
#define VERTEX_INDEX gl_VertexID
#define INSTANCE_INDEX gl_InstanceID
#line 1
)";
constexpr std::string_view mirror_begin = "#define main xmn_main\n#line 1\n";
constexpr std::string_view mirror_end = "\n#undef main\nvoid main() { xmn_main(); gl_Position.y = -gl_Position.y; }\n";

uint64_t hash(std::string_view text, uint64_t h) { // FNV-1a
    for (const char c : text) h = (h ^ uint8_t(c)) * 0x100000001b3;
    return h;
}
constexpr uint64_t seed_name = 0xcbf29ce484222325, seed_check = 0x9ae16a3b2f90404f;

struct FileHeader {
    char magic[4] = {'X', 'G', 'L', '1'};
    uint32_t format = 0;
    uint64_t driver = 0, check = 0;
    uint64_t size = 0, content = 0;  // of the driver's data that follows
};
} // namespace

void ProgramCache::init(const Api& gl, const std::string& folder, std::string_view driver) {
    gl_ = &gl;
    driver_ = hash(driver, seed_name);
    GLint formats = 0;
    gl.GetIntegerv(GL_NUM_PROGRAM_BINARY_FORMATS, &formats);
    if (!folder.empty() && formats > 0) folder_ = folder + "/opengl";
}

GLuint ProgramCache::graphics(std::string_view vertex, std::string_view fragment, std::string& error) {
    const std::array stages{Stage{GL_VERTEX_SHADER, vertex}, Stage{GL_FRAGMENT_SHADER, fragment}};
    return make(std::span(stages).first(fragment.empty() ? 1 : 2), error);
}
GLuint ProgramCache::compute(std::string_view source, std::string& error) {
    const Stage stage{GL_COMPUTE_SHADER, source};
    return make({&stage, 1}, error);
}

GLuint ProgramCache::make(std::span<const Stage> stages, std::string& error) {
    const Api& gl = *gl_;
    const std::string_view variant = mirrored_ ? mirror_end : "";
    uint64_t name = hash(variant, hash(preamble, seed_name)), check = hash(variant, hash(preamble, seed_check));
    for (const Stage& s : stages) {
        const std::string_view kind(reinterpret_cast<const char*>(&s.kind), sizeof s.kind);
        name = hash(s.text, hash(kind, name));
        check = hash(s.text, hash(kind, check));
    }
    const std::string path = folder_.empty() ? std::string() : std::format("{}/{:016x}.bin", folder_, name);
    if (!path.empty())
        if (const GLuint program = load(path, check)) { ++loaded_; return program; }

    std::array<GLuint, 2> shaders{};
    const GLuint program = gl.CreateProgram();
    bool ok = program != 0;
    for (size_t n = 0; ok && n < stages.size(); ++n) {
        shaders[n] = compile(stages[n], error);
        if (shaders[n]) gl.AttachShader(program, shaders[n]);
        else ok = false;
    }
    if (ok) {
        if (!path.empty()) gl.ProgramParameteri(program, GL_PROGRAM_BINARY_RETRIEVABLE_HINT, GL_TRUE);
        gl.LinkProgram(program);
        GLint linked = 0, length = 0;
        gl.GetProgramiv(program, GL_LINK_STATUS, &linked);
        if (!linked) {
            gl.GetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
            std::string text(size_t(std::max(length, 1)), '\0');
            gl.GetProgramInfoLog(program, length, nullptr, text.data());
            error = std::string("link: ") + text.c_str();
            ok = false;
        }
    }
    for (const GLuint s : shaders) if (s) gl.DeleteShader(s);
    if (!ok) { gl.DeleteProgram(program); return 0; }
    if (!path.empty()) store(path, check, program);
    return program;
}

GLuint ProgramCache::compile(const Stage& stage, std::string& error) {
    const Api& gl = *gl_;
    const GLuint shader = gl.CreateShader(stage.kind);
    const bool mirror = mirrored_ && stage.kind == GL_VERTEX_SHADER;
    const std::array<std::string_view, 4> parts{preamble, mirror ? mirror_begin : "", stage.text, mirror ? mirror_end : ""};
    std::array<const GLchar*, 4> text{};
    std::array<GLint, 4> length{};
    for (size_t n = 0; n < parts.size(); ++n) { text[n] = parts[n].data(); length[n] = GLint(parts[n].size()); }
    gl.ShaderSource(shader, GLsizei(parts.size()), text.data(), length.data());
    gl.CompileShader(shader);
    GLint compiled = 0, size = 0;
    gl.GetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled) return shader;
    gl.GetShaderiv(shader, GL_INFO_LOG_LENGTH, &size);
    std::string info(size_t(std::max(size, 1)), '\0');
    gl.GetShaderInfoLog(shader, size, nullptr, info.data());
    error = std::string(stage.kind == GL_VERTEX_SHADER ? "vertex: " : stage.kind == GL_FRAGMENT_SHADER ? "fragment: " : "compute: ") + info.c_str();
    gl.DeleteShader(shader);
    return 0;
}

GLuint ProgramCache::load(const std::string& path, uint64_t check) {
    std::ifstream file(path, std::ios::binary);
    FileHeader h;
    const FileHeader expected;
    if (!file.read(reinterpret_cast<char*>(&h), sizeof h) || std::memcmp(h.magic, expected.magic, sizeof h.magic) != 0 ||
        h.driver != driver_ || h.check != check || h.size == 0 || h.size > 64u << 20) return 0;
    std::string data(size_t(h.size), '\0');
    // A damaged binary could crash the driver, so its content is checked first.
    if (!file.read(data.data(), std::streamsize(data.size())) || hash(data, seed_check) != h.content) return 0;
    const Api& gl = *gl_;
    const GLuint program = gl.CreateProgram();
    gl.ProgramBinary(program, h.format, data.data(), GLsizei(data.size()));
    GLint linked = 0;
    gl.GetProgramiv(program, GL_LINK_STATUS, &linked);
    if (linked) return program;
    gl.DeleteProgram(program);
    return 0;
}

void ProgramCache::store(const std::string& path, uint64_t check, GLuint program) {
    const Api& gl = *gl_;
    GLint size = 0;
    gl.GetProgramiv(program, GL_PROGRAM_BINARY_LENGTH, &size);
    if (size <= 0) return;
    std::string data(sizeof(FileHeader) + size_t(size), '\0');
    GLsizei written = 0;
    GLenum format = 0;
    gl.GetProgramBinary(program, size, &written, &format, data.data() + sizeof(FileHeader));
    if (written <= 0) return;
    data.resize(sizeof(FileHeader) + size_t(written));
    FileHeader h;
    h.format = format;
    h.driver = driver_;
    h.check = check;
    h.size = uint64_t(written);
    h.content = hash(std::string_view(data).substr(sizeof h), seed_check);
    std::memcpy(data.data(), &h, sizeof h);
    if (!write_file_atomic(path, data)) {
        log::warn(log::Cat::Renderer, "the shader cache {} cannot be written", folder_);
        folder_.clear();
    }
}
} // namespace xmn::gpu::gl
