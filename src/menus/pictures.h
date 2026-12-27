#pragma once
// Shapes that the menus draw: corners in units of the menus, and a matrix to the pixels of the window.
#include "menus/components.h"

namespace xmn::menus {
struct Vertex {
    float x, y, z;
    uint32_t unknown_0c;
    float u, v;
    Colour colour;
    uint32_t unknown_1c;
};
static_assert(sizeof(Vertex) == 0x20);
template <uint32_t Corners> struct Shape { addr material; Ptr<const Vertex> corners[Corners]; };
inline constexpr uint32_t kBlended = 0x2000004;             // flags of the drawing functions

// The origin comes to `at`. Pixels are centred on whole numbers, hence half a pixel.
zge::Matrix pixels_of(const zge::Vector& scale, const zge::Vector* at);
float pixels_across(float units);
float pixels_down(float units);
addr texture_of(addr material);
struct TextureSize { uint16_t width, height; };
TextureSize size_of_texture(addr material);
} // namespace xmn::menus
