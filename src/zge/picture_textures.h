#pragma once
// Textures from picture files, in place of those functions of D3DX that make them. The page for keys and its pointers use them.
#include "runtime/guest.h"
#include <span>

namespace xmn::zge {
struct PictureSize { uint32_t width, height; };
// One level with the colours and the size of the file, PNG or TGA. The address lies in guest memory; it stays as it is if there is no such picture.
bool load_picture(const char* file, guest::addr* texture, PictureSize* = nullptr);
// A TGA picture with sides that are powers of two; four bits a colour, with all smaller levels.
bool make_font_texture(std::span<const uint8_t> tga, guest::addr* texture);
} // namespace xmn::zge
