#pragma once
// GLSL to SPIR-V with a cache on disk, and what the backend needs to know about a compiled stage.
#include <array>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace xmn::gpu {
struct Hash128 {
    uint64_t a = 0, b = 0;
    bool operator==(const Hash128&) const = default;
};
struct Hash128Hasher { size_t operator()(const Hash128& h) const { return h.a; } };
Hash128 hash128(std::string_view data, uint64_t seed = 0); // MurmurHash3, 128 bits

enum class Stage : uint8_t { Vertex, Fragment, Compute };

// What a sampler declaration expects. Numbers index the substitutes for unset textures.
enum class SampledDim : uint8_t { Tex2D, Cube, Tex3D, Tex2DArray, Tex2DMS, Count };
enum class SampledType : uint8_t { Float, Shadow, Uint, Count };
struct SampledKind {
    SampledDim dim = SampledDim::Tex2D;
    SampledType type = SampledType::Float;
    bool operator==(const SampledKind&) const = default;
};

// Bindings of descriptor set 1, also the bit numbers of Reflection::used. Set 0 holds the uniform blocks.
constexpr uint32_t kTextures = 24, kStorages = 8, kImages = 8, kUniforms = 8;
constexpr uint32_t kStorageBinding = kTextures, kImageBinding = kStorageBinding + kStorages, kSceneBinding = kImageBinding + kImages, kBindings = kSceneBinding + 1;
constexpr uint64_t kTextureBits = (uint64_t(1) << kTextures) - 1, kImageBits = uint64_t((1u << kImages) - 1) << kImageBinding;
constexpr uint64_t kStorageBits = uint64_t((1u << kStorages) - 1) << kStorageBinding, kSceneBit = uint64_t(1) << kSceneBinding;

struct Reflection {
    uint64_t used = 0, written = 0;               // bits as above; `written`: storage that is not readonly
    uint8_t uniforms = 0;
    uint32_t inputs = 0, outputs = 0;             // locations
    std::array<SampledKind, kTextures> textures{};
};
// False when the text is not SPIR-V or uses a resource outside the slots of gpu.h.
bool reflect(const std::vector<uint32_t>& spirv, Reflection&, std::string& error);

class ShaderCompiler {
public:
    ShaderCompiler(std::filesystem::path cache_dir, bool ray_query); // empty: no cache
    ~ShaderCompiler();
    ShaderCompiler(const ShaderCompiler&) = delete;
    ShaderCompiler& operator=(const ShaderCompiler&) = delete;
    // The name under which the compiled stage is cached.
    Hash128 key(Stage, std::string_view source) const;
    // Any thread. Empty on failure, with the compiler's messages in `error`. Line numbers are those of `source`.
    std::vector<uint32_t> compile(Stage, std::string_view source, const char* name, std::string& error);
    // The first translation of a process takes some hundred milliseconds, which would be seen when all shaders so far came from the disk.
    void warm_up();
    // From the disk only; any thread.
    std::vector<uint32_t> cached(const Hash128&) const;
private:
    std::vector<uint32_t> translate(Stage, std::string_view source, const char* name, std::string& error);
    std::string preamble(Stage) const;
    std::filesystem::path file(const Hash128&) const;
    std::filesystem::path dir_;
    std::array<Hash128, 3> preamble_hash_;
    bool ray_query_;
    void* compiler_ = nullptr;
    std::mutex mutex_;                            // for the rest
    std::condition_variable done_;
    std::unordered_set<Hash128, Hash128Hasher> busy_;
    std::unordered_map<Hash128, std::vector<uint32_t>, Hash128Hasher> ready_;
};

// Files with a checksum: a damaged cache reads as missing.
std::string read_checked(const std::filesystem::path&);
bool write_checked(const std::filesystem::path&, std::string_view data);
} // namespace xmn::gpu
