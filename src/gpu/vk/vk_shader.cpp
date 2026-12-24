#include "gpu/vk/vk_shader.h"
#include <shaderc/shaderc.h>
#include <bit>
#include <cstring>
#include <format>
#include <fstream>
#include <iterator>
#include "core/atomic_file.h"

namespace xmn::gpu {
Hash128 hash128(std::string_view data, uint64_t seed) {
    constexpr uint64_t c1 = 0x87c37b91114253d5, c2 = 0x4cf5ad432745937f;
    const auto mix = [](uint64_t k) {
        k = (k ^ k >> 33) * 0xff51afd7ed558ccd;
        k = (k ^ k >> 33) * 0xc4ceb9fe1a85ec53;
        return k ^ k >> 33;
    };
    uint64_t h1 = seed, h2 = seed;
    const char* p = data.data();
    size_t left = data.size();
    for (; left; ) {
        uint64_t k[2]{};
        const size_t n = left < 16 ? left : 16;
        std::memcpy(k, p, n);
        p += n;
        left -= n;
        h1 ^= std::rotl(k[0] * c1, 31) * c2;
        if (n == 16) h1 = (std::rotl(h1, 27) + h2) * 5 + 0x52dce729;
        h2 ^= std::rotl(k[1] * c2, 33) * c1;
        if (n == 16) h2 = (std::rotl(h2, 31) + h1) * 5 + 0x38495ab5;
    }
    h1 ^= data.size();
    h2 ^= data.size();
    h1 += h2;
    h2 += h1;
    h1 = mix(h1);
    h2 = mix(h2);
    h1 += h2;
    h2 += h1;
    return {h1, h2};
}

std::string read_checked(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    std::string all{std::istreambuf_iterator<char>(in), {}};
    Hash128 want;
    if (all.size() < sizeof want) return {};
    std::memcpy(&want, all.data(), sizeof want);
    all.erase(0, sizeof want);
    return hash128(all) == want ? all : std::string();
}
bool write_checked(const std::filesystem::path& path, std::string_view data) {
    const Hash128 h = hash128(data);
    std::string all(reinterpret_cast<const char*>(&h), sizeof h);
    all += data;
    return write_file_atomic(path, all);
}

// ---- reflection -------------------------------------------------------------------------------------
namespace spv { // the few numbers of the SPIR-V specification that are needed here
enum Op : uint32_t { TypeInt = 21, TypeFloat = 22, TypeImage = 25, TypeSampledImage = 27, TypeArray = 28, TypeStruct = 30, TypePointer = 32, Variable = 59,
                     Decorate = 71, MemberDecorate = 72, TypeAccelerationStructure = 5341 };
enum Decoration : uint32_t { BuiltIn = 11, NonWritable = 24, Location = 30, Binding = 33, DescriptorSet = 34 };
enum Dim : uint32_t { Dim3D = 2, DimCube = 3 };
enum StorageClass : uint32_t { Input = 1, Output = 3 };
constexpr uint32_t kMagic = 0x07230203;
} // namespace spv

bool reflect(const std::vector<uint32_t>& code, Reflection& r, std::string& error) {
    if (code.size() < 5 || code[0] != spv::kMagic || code[3] > 1u << 22) { error = "not SPIR-V"; return false; }
    struct Id {
        uint32_t op = 0, type = 0;                // type: what a pointer, a sampled image or an array refers to
        SampledKind sampled;
        uint32_t set = ~0u, binding = ~0u, location = ~0u;
        bool readonly = false, builtin = false, unsigned_int = false;
        uint32_t storage = 0;
    };
    std::vector<Id> ids(code[3]);
    std::vector<uint32_t> variables;
    for (size_t at = 5; at < code.size();) {
        const uint32_t words = code[at] >> 16, op = code[at] & 0xffff;
        if (!words || at + words > code.size()) { error = "damaged SPIR-V"; return false; }
        const uint32_t* w = &code[at];
        at += words;
        const auto id = [&](uint32_t n) -> Id& { return ids[w[n] < ids.size() ? w[n] : 0]; };
        switch (op) {
        case spv::Decorate:
            switch (w[2]) {
            case spv::DescriptorSet: id(1).set = w[3]; break;
            case spv::Binding: id(1).binding = w[3]; break;
            case spv::Location: id(1).location = w[3]; break;
            case spv::NonWritable: id(1).readonly = true; break;
            case spv::BuiltIn: id(1).builtin = true; break;
            default: break;
            }
            break;
        case spv::MemberDecorate:               // glslang marks the members of a readonly block
            if (w[3] == spv::NonWritable) id(1).readonly = true;
            break;
        case spv::TypeInt: id(1).unsigned_int = w[3] == 0; [[fallthrough]];
        case spv::TypeFloat: case spv::TypeStruct: case spv::TypeAccelerationStructure: id(1).op = op; break;
        case spv::TypeImage: {
            Id& t = id(1);
            t.op = op;
            t.sampled.dim = w[3] == spv::DimCube ? SampledDim::Cube : w[3] == spv::Dim3D ? SampledDim::Tex3D
                          : w[6] ? SampledDim::Tex2DMS : w[5] ? SampledDim::Tex2DArray : SampledDim::Tex2D;
            t.sampled.type = w[4] == 1 ? SampledType::Shadow : id(2).op == spv::TypeInt ? SampledType::Uint : SampledType::Float;
            break;
        }
        case spv::TypeSampledImage: id(1).op = op; id(1).type = w[2]; break;
        case spv::TypeArray: id(1).op = op; id(1).type = w[2]; break;
        case spv::TypePointer: id(1).op = op; id(1).type = w[3]; break;
        case spv::Variable: id(2).type = w[1]; id(2).storage = w[3]; variables.push_back(w[2]); break;
        default: break;
        }
    }
    const auto target = [&](uint32_t id) -> const Id& { return ids[id < ids.size() ? id : 0]; };
    for (const uint32_t n : variables) {
        const Id& v = target(n);
        const Id& type = target(target(v.type).type);
        if (v.storage == spv::Input && !v.builtin && v.location < 32) r.inputs |= 1u << v.location;
        if (v.storage == spv::Output && !v.builtin && v.location < 32) r.outputs |= 1u << v.location;
        if (v.binding == ~0u) continue;
        const uint32_t set = v.set == ~0u ? 0 : v.set;
        if (type.op == spv::TypeArray || set > 1 || (set == 0 && v.binding >= kUniforms) || (set == 1 && v.binding >= kBindings)) {
            error = "resource outside the slots of gpu.h, or an array of resources";
            return false;
        }
        if (set == 0) { r.uniforms |= 1u << v.binding; continue; }
        const uint64_t bit = uint64_t(1) << v.binding;
        r.used |= bit;
        if (bit & kTextureBits) r.textures[v.binding] = target(type.type).sampled;
        if (bit & (kStorageBits | kImageBits) && !v.readonly && !type.readonly) r.written |= bit;
    }
    return true;
}

// ---- compiler ---------------------------------------------------------------------------------------
ShaderCompiler::ShaderCompiler(std::filesystem::path cache_dir, bool ray_query) : dir_(std::move(cache_dir)), ray_query_(ray_query) {
    unsigned version = 0, revision = 0;
    shaderc_get_spv_version(&version, &revision);
    compiler_ = shaderc_compiler_initialize();    // safe to share between threads
    for (int s = 0; s < 3; ++s) preamble_hash_[s] = hash128(preamble(Stage(s)), uint64_t(version) << 32 | revision);
}
ShaderCompiler::~ShaderCompiler() { if (compiler_) shaderc_compiler_release(static_cast<shaderc_compiler_t>(compiler_)); }

std::string ShaderCompiler::preamble(Stage stage) const {
    std::string s = "#version 460\n";
    if (ray_query_ && stage == Stage::Compute)
        s += "#extension GL_EXT_ray_query : require\n#define XMN_TLAS set = 1, binding = " + std::to_string(kSceneBinding) + "\n";
    s += "#define XMN_VULKAN 1\n"
         "#define XMN_UBO(n) set = 0, binding = n\n"
         "#define XMN_TEX(n) set = 1, binding = n\n"
         "#define XMN_SSBO(n) set = 1, binding = (n + " + std::to_string(kStorageBinding) + ")\n"
         "#define XMN_IMG(n) set = 1, binding = (n + " + std::to_string(kImageBinding) + ")\n"
         "#define VERTEX_INDEX gl_VertexIndex\n"
         "#define INSTANCE_INDEX gl_InstanceIndex\n"
         "#line 1\n";
    return s;
}
Hash128 ShaderCompiler::key(Stage stage, std::string_view source) const {
    const Hash128& p = preamble_hash_[size_t(stage)];
    const Hash128 h = hash128(source, p.a ^ uint64_t(stage));
    return {h.a, h.b ^ p.b};
}
std::filesystem::path ShaderCompiler::file(const Hash128& h) const { return dir_ / std::format("{:016x}{:016x}.spv", h.a, h.b); }

std::vector<uint32_t> ShaderCompiler::cached(const Hash128& h) const {
    if (dir_.empty()) return {};
    const std::string data = read_checked(file(h));
    if (data.empty()) return {};
    std::vector<uint32_t> code(data.size() / 4);
    std::memcpy(code.data(), data.data(), code.size() * 4);
    return code;
}

std::vector<uint32_t> ShaderCompiler::compile(Stage stage, std::string_view source, const char* name, std::string& error) {
    const Hash128 h = key(stage, source);
    {
        std::unique_lock lock(mutex_);
        done_.wait(lock, [&] { return !busy_.contains(h); }); // another thread may be at it (prepare_program)
        if (const auto i = ready_.find(h); i != ready_.end()) return i->second;
        busy_.insert(h);
    }
    std::vector<uint32_t> code = cached(h);
    if (code.empty()) {
        code = translate(stage, source, name, error);
        if (!code.empty() && !dir_.empty()) write_checked(file(h), {reinterpret_cast<const char*>(code.data()), code.size() * 4});
    }
    {
        const std::lock_guard lock(mutex_);
        busy_.erase(h);
        if (!code.empty()) ready_.emplace(h, code);
    }
    done_.notify_all();
    return code;
}

void ShaderCompiler::warm_up() {
    std::string error;
    translate(Stage::Vertex, "void main() { gl_Position = vec4(0); }", "warm-up", error);
}

std::vector<uint32_t> ShaderCompiler::translate(Stage stage, std::string_view source, const char* name, std::string& error) {
    if (!compiler_) { error = "shaderc could not be started"; return {}; }
    const std::string text = preamble(stage) + std::string(source);
    const std::string tag = std::string(name && *name ? name : "shader") + (stage == Stage::Vertex ? ".vert" : stage == Stage::Fragment ? ".frag" : ".comp");
    shaderc_compile_options_t options = shaderc_compile_options_initialize();
    shaderc_compile_options_set_target_env(options, shaderc_target_env_vulkan, shaderc_env_version_vulkan_1_3);
    shaderc_compile_options_set_target_spirv(options, shaderc_spirv_version_1_6);
    shaderc_compile_options_set_suppress_warnings(options);
    const shaderc_shader_kind kind = stage == Stage::Vertex ? shaderc_vertex_shader : stage == Stage::Fragment ? shaderc_fragment_shader : shaderc_compute_shader;
    shaderc_compilation_result_t result = shaderc_compile_into_spv(static_cast<shaderc_compiler_t>(compiler_), text.data(), text.size(), kind, tag.c_str(), "main", options);
    shaderc_compile_options_release(options);
    std::vector<uint32_t> code;
    if (result && shaderc_result_get_compilation_status(result) == shaderc_compilation_status_success) {
        code.resize(shaderc_result_get_length(result) / 4);
        std::memcpy(code.data(), shaderc_result_get_bytes(result), code.size() * 4);
    } else {
        error = result ? shaderc_result_get_error_message(result) : "shaderc ran out of memory";
    }
    if (result) shaderc_result_release(result);
    return code;
}
} // namespace xmn::gpu
