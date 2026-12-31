#include "zge/bind.h"
#include "zge/bindings.h"
#include "core/log.h"
#include "zge/bitmap_font.h"
#include "zge/chunk_file.h"
#include "zge/library_math.h"
#include "zge/picture_textures.h"
#include "zge/shadow.h"
#include "shader/assemble.h"
#include <algorithm>
#include <atomic>
#include <cstring>

namespace xmn::zge {
namespace {
using port::At;
using port::function;
using port::function_std;
using port::method;
using port::registers;
Matrix* multiply(Matrix* to, const Matrix* a, const Matrix* b) { library::multiply(to, *a, *b); return to; }
Matrix* transpose(Matrix* to, const Matrix* m) { *to = library::transposed(*m); return to; }

// ---- textures. D3DXCreateTextureFromFileExA: the game asks in two ways, the page for keys for one level with the size of the file, and
// D3DXCreateTextureFromFileA (0x66fd35), for the loading picture, with everything left to the library.
int32_t create_texture_from_file_ex(addr device, const char* file, uint32_t width, uint32_t height, uint32_t levels, uint32_t usage, uint32_t format, uint32_t pool, uint32_t filter, uint32_t mip_filter,
    uint32_t colour_key, PictureInfo* info, uint32_t palette, addr* texture) {
    constexpr uint32_t kDefault = uint32_t(-1), kAsInFile = uint32_t(-2), kManaged = 1, kArgb = 21, kNoFilter = 1;
    constexpr int32_t kInvalidCall = int32_t(0x8876086c);
    if (!usage && pool == kManaged && !colour_key && !palette) {
        if (width == kAsInFile && height == kAsInFile && levels == 1 && format == kArgb && filter == kNoFilter && mip_filter == kNoFilter)
            return make_picture_texture_from_file(device, file, PictureUse::AsStored, texture, info);
        if (width == kDefault && height == kDefault && levels == kDefault && !format && filter == kDefault && mip_filter == kDefault)
            return make_picture_texture_from_file(device, file, PictureUse::Whole, texture, info);
    }
    log::error(log::Cat::Resources, "a texture of {} is asked for in a way that the game does not use", file);
    return kInvalidCall;
}
int32_t create_texture_from_file(addr device, const char* file, addr* texture) { return make_picture_texture_from_file(device, file, PictureUse::Whole, texture); }
// The reader of the chunks of textures for DDS pictures (TDDS), which the original hands to D3DX. No file of the game has one.
int read_dds_picture(ChunkReader*, void*) {
    log::error(log::Cat::Resources, "a texture is stored as a DDS picture, which is not read: the game's own files have none");
    return 1;
}
int32_t prepare_font(BitmapFont* f, addr device, const uint8_t* picture, uint32_t bytes, const BitmapFont::Letters* l) { return f->prepare(device, picture, bytes, l); }

// ---- shaders. D3DXAssembleShader, for the original's own functions; ours call shader::assemble() (shader_store.cpp). The library answers with an
// ID3DXBuffer, whose methods stay the program's: they read these fields, and Release deletes nothing while a user is left. Every caller is done with
// the code before it asks again.
struct CodeBuffer {
    static constexpr addr kTable = 0x7e41e4;
    addr table;
    uint32_t users, bytes;
    addr code;
    uint32_t words[0x1000];
};
constexpr uint32_t kCodeBuffers = 8;
struct CodeBuffers {
    std::atomic<uint32_t> turn;                          // in guest memory as well: a repeated comparison must get the same buffer
    uint32_t padding[3];
    CodeBuffer buffer[kCodeBuffers];
};
CodeBuffers* g_code;                                     // taken at the start: inside a comparison the heap must not move
int32_t assemble_shader(const char* text, uint32_t length, addr, addr, uint32_t, addr* code, addr* mistakes) {
    constexpr int32_t kInvalidData = int32_t(0x88760b59);
    if (mistakes) *mistakes = 0;
    if (code) *code = 0;
    std::vector<uint32_t> words;
    if (!shader::assemble({text, strnlen(text, length)}, words) || words.size() > std::size(g_code->buffer[0].words)) return kInvalidData;
    CodeBuffer& b = g_code->buffer[g_code->turn++ % kCodeBuffers];
    b.table = CodeBuffer::kTable;
    b.users = 2;                                         // the caller and we
    b.bytes = uint32_t(words.size() * 4);
    b.code = guest::to_guest(b.words);
    std::ranges::copy(words, b.words);
    if (code) *code = guest::to_guest(&b);
    return 0;
}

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
    only_new_callers(function_std<&assemble_shader>(0x66fd5d, "zge::assemble_shader")),
    function_std<&create_texture_from_file_ex>(0x66fca1, "zge::create_texture_from_file_ex"),
    function_std<&create_texture_from_file>(0x66fd35, "zge::create_texture_from_file"),
    function<&read_dds_picture>(0x481280, "zge::read_dds_picture"),
    method<plain<&BitmapFont::construct>>(0x485f70, "zge::BitmapFont::construct"),
    method<plain<&BitmapFont::clear>>(0x485fe0, "zge::BitmapFont::destruct"),
    registers<plain<&BitmapFont::clear>, At::None, At::Esi>(0x486200, "zge::BitmapFont::clear"),
    method<&prepare_font>(0x486040, "zge::BitmapFont::prepare"),
};
}
std::vector<std::span<const port::Binding>> d3dx_bindings() {
    if (!g_code) g_code = guest::ptr<CodeBuffers>(guest::alloc(sizeof(CodeBuffers)));
    prepare_flat_shadow();
    return {kLibrary};
}
} // namespace xmn::zge
