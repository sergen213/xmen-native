#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/bitmap_font.h"
#include "zge/library_math.h"
#include "zge/picture_textures.h"

namespace xmn::zge {
namespace {
using port::At;
using port::function_std;
using port::method;
using port::registers;
Matrix* multiply(Matrix* to, const Matrix* a, const Matrix* b) { library::multiply(to, *a, *b); return to; }
Matrix* transpose(Matrix* to, const Matrix* m) { *to = library::transposed(*m); return to; }

// D3DXCreateTextureFromFileExA. The page for keys always asks for the size of the file, one level, 32 bits, no filter and no transparent colour.
struct PictureInfo { uint32_t width, height, depth, levels, format, kind, file; };
int32_t create_texture_from_file(addr, const char* file, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, PictureInfo* info, uint32_t, addr* texture) {
    constexpr int32_t kNotFound = int32_t(0x88760b59);
    constexpr uint32_t kColours = 21, kTexture = 3, kPng = 3;
    PictureSize size;
    if (!load_picture(file, texture, &size)) return kNotFound;
    if (info) *info = {size.width, size.height, 1, 1, kColours, kTexture, kPng};
    return 0;
}
int32_t prepare_font(BitmapFont* f, addr, const uint8_t* picture, uint32_t bytes, const BitmapFont::Letters* l) { return f->prepare(picture, bytes, l); }

// The game enters the arithmetic through jumps into a table at 0x842f10 that the library fills for the processor. The jumps (0x669..., 0x66a...,
// 0x66b..., 0x66c...) are bound, so the table and what fills it are not needed; behind them, the versions that the table names on a processor with SSE2.
constexpr port::Binding kLibrary[] = {
    function_std<&library::transform_point>(0x669d7d, "zge::library::transform_point"),
    function_std<&library::transform_direction>(0x669e90, "zge::library::transform_direction"),
    function_std<&library::normalize>(0x66a0f5, "zge::library::normalize"),
    function_std<&library::transform>(0x66a3d8, "zge::library::transform"),
    function_std<&multiply>(0x66a65e, "zge::library::multiply"),
    function_std<&transpose>(0x66a8af, "zge::library::transpose"),
    function_std<&library::invert>(0x66ab84, "zge::library::invert"),
    function_std<&library::scaling>(0x66af61, "zge::library::scaling"),
    function_std<&library::reflect>(0x66bf1d, "zge::library::reflect"),
    function_std<&library::plane_from_point_normal>(0x66c924, "zge::library::plane_from_point_normal"),
    function_std<&library::scaling>(0x66af67, "zge::library::scaling"),
    function_std<&library::reflect>(0x6a7fa2, "zge::library::reflect"),
    function_std<&library::plane_from_point_normal>(0x66c92a, "zge::library::plane_from_point_normal"),
    function_std<&multiply>(0x6a47c6, "zge::library::multiply"),
    function_std<&transpose>(0x66a8b5, "zge::library::transpose"),
    function_std<&library::transform>(0x6a4706, "zge::library::transform"),
    function_std<&library::transform_point>(0x6a5eb6, "zge::library::transform_point"),
    function_std<&library::transform_direction>(0x6a807a, "zge::library::transform_direction"),
    function_std<&library::normalize>(0x6a4ee7, "zge::library::normalize"),
    function_std<&library::normalize_xyz>(0x6a7bc7, "zge::library::normalize_xyz"),
    function_std<&library::invert>(0x6a4a32, "zge::library::invert"),
    function_std<&library::look_at>(0x66bcf9, "zge::library::look_at"),
    function_std<&library::orthographic>(0x66be51, "zge::library::orthographic"),
    function_std<&create_texture_from_file>(0x66fca1, "zge::create_texture_from_file"),
    method<plain<&BitmapFont::construct>>(0x485f70, "zge::BitmapFont::construct"),
    method<plain<&BitmapFont::clear>>(0x485fe0, "zge::BitmapFont::destruct"),
    registers<plain<&BitmapFont::clear>, At::None, At::Esi>(0x486200, "zge::BitmapFont::clear"),
    method<&prepare_font>(0x486040, "zge::BitmapFont::prepare"),
};
}
std::vector<std::span<const port::Binding>> d3dx_bindings() { return {kLibrary}; }
} // namespace xmn::zge
