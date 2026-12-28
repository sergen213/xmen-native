#pragma once
// Textures from picture files, in place of the functions of D3DX that make them: the same calls on the device and the same bytes. Only what the
// game's files hold is read: PNG of four 8-bit channels, TGA of true colour (24 and 32 bits) and Windows bitmaps of 4, 8 and 24 bits, all
// uncompressed. Anything else is refused and said in the log.
#include "runtime/guest.h"
#include <span>

namespace xmn::zge {
struct PictureInfo { uint32_t width, height, depth, levels, format, kind, file; }; // D3DXIMAGE_INFO
// How the game asks for a texture.
enum class PictureUse {
    AsStored, // one level of 32 bits with the size of the picture: the page for keys and its pointers
    Whole,    // all smaller levels, in the format of the file: the loading picture
    Font,     // all smaller levels, four bits a colour: the letters of the page for keys
};
// On the given device. 0, or the error that D3DX gives; then texture and info stay as they are. Whole and Font need sides that are powers of two: D3DX would
// resample other pictures, and the game has none that it asks for in this way.
int32_t make_picture_texture(guest::addr device, std::span<const uint8_t> file, PictureUse, guest::addr* texture, PictureInfo* = nullptr);
// The same from a file of the game, named as the game names it.
int32_t make_picture_texture_from_file(guest::addr device, const char* file, PictureUse, guest::addr* texture, PictureInfo* = nullptr);
} // namespace xmn::zge
