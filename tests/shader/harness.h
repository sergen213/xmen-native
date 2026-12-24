#pragma once
// Runs generated GLSL on Mesa's software rasteriser (no window, never a graphics card) and compiles it to SPIR-V.
#include "shader/shader.h"
#include <array>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace xmn::shader::test {
using Vec4 = std::array<float, 4>;

struct Texture {
    enum Kind { Constant, Coordinates /* texel = its own coordinate: (u, v, 0.25, 0.75), (u, v, w, 0.75), cube: direction */, Depth } kind = Constant;
    unsigned dims = 0;                         // as PixelKey::dims: 0 2D, 1 cube, 2 volume
    Vec4 color{};                              // Constant; Depth: x
};
struct Bindings {
    std::map<unsigned, std::vector<std::byte>> uniforms; // by slot
    std::map<unsigned, Texture> textures;                // by XMN_TEX number
    template <class T> void set(unsigned slot, const T& data) {
        const auto bytes = std::as_bytes(std::span(&data, 1));
        uniforms[slot].assign(bytes.begin(), bytes.end());
    }
};
struct VertexResult {
    Vec4 position{}, color[2]{}, texcoord[8]{};
    float fog = 0, depth = 0, point_size = 0;
    std::array<float, 6> clip{};
};
struct PixelInput {
    std::array<Vec4, 16> varyings{};           // by location
    std::array<Vec4, 16> step{};               // change per pixel to the right, and half of it per pixel down
    float z = 0.5f;
    bool point = false;                        // one point over the whole target instead of triangles
};
struct PixelResult {
    bool drawn = false;                        // false: discarded
    std::array<Vec4, 4> color{};
    float depth = 0;
};

// False when there is no software OpenGL 4.5; `error` says why.
bool available(std::string& error);
bool run_vertex(const std::string& text, const std::array<Vec4, 16>& attributes, const Bindings&, VertexResult&, std::string& error, bool clip = false);
bool run_pixel(const std::string& text, const PixelInput&, const Bindings&, PixelResult&, std::string& error);  // the pixel at (1, 2)
bool link_opengl(const std::string& vertex, const std::string& pixel, std::string& error);
// Offsets of the members of an active uniform block, by their full names.
std::map<std::string, int> uniform_offsets(const std::string& vertex, const std::string& block, int& size, std::string& error);

// Compiles for Vulkan, links the stages and validates the SPIR-V. Either text may be empty.
bool to_spirv(const std::string& vertex, const std::string& pixel, std::string& error);
} // namespace xmn::shader::test
