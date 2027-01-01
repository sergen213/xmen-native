#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/texture_stores.h"
#include "zge/textures.h"

namespace xmn::zge {
namespace {
using port::At;
using port::function;
using port::function_std;
using port::registers_std;
using port::registers;

constexpr port::Binding kImages[] = {
    registers<&allocate_pixels, At::Eax, At::Eax, At::Ecx>(0x47fcd0, "zge::allocate_pixels"),
    registers<&release_image_data, At::Eax, At::Edi>(0x47fd30, "zge::release_image_data"),
    function<&start_images>(0x47fd90, "zge::start_images"),
    function<&end_images>(0x47fe20, "zge::end_images"),
    function<&create_image>(0x47fe70, "zge::create_image"),
    function<&release_image>(0x47feb0, "zge::release_image"),
    function<&read_image>(0x47fed0, "zge::read_image"),
};
constexpr port::Binding kTextures[] = {
    function<&prepare_texture>(0x480070, "zge::prepare_texture"),
    function<&read_texture_chunk>(0x4800d0, "zge::read_texture_chunk"),
    function<&read_texture_header>(0x480170, "zge::read_texture_header"),
    function<&start_textures>(0x480270, "zge::start_textures"),
    function<&end_textures>(0x4802d0, "zge::end_textures"),
    function<&new_texture>(0x480320, "zge::new_texture"),
    function<&texture_of_programs>(0x4a83f0, "zge::texture_of_programs"),
    function<&drop_texture>(0x480350, "zge::drop_texture"),
    registers<&make_texture, At::Eax, At::Eax, At::Stack>(0x480390, "zge::make_texture"),
    function<&create_texture>(0x480450, "zge::create_texture"),
    function<&fill_texture>(0x4804e0, "zge::fill_texture"),
    function<&start_texture_files>(0x480530, "zge::start_texture_files"),
    registers<&release_card_picture, At::None, At::Esi>(0x4805a0, "zge::release_card_picture"),
    registers<&forget_bound_texture, At::None, At::Edx>(0x480a70, "zge::forget_bound_texture"),
    registers<&make_card_picture, At::Eax, At::Ecx, At::Eax, At::Stack>(0x480ac0, "zge::make_card_picture"),
    registers<&fill_surface, At::None, At::Eax, At::Stack>(0x480c00, "zge::fill_surface"),
    registers<&upload_image, At::Eax, At::Esi, At::Ebx>(0x4810e0, "zge::upload_image"),
    function<&read_xbox_texture>(0x4813e0, "zge::read_xbox_texture"),
    function<&make_plain_texture>(0x481810, "zge::make_plain_texture"),
};
constexpr port::Binding kStores[] = {
    function_std<&destroy_texture_store>(0x4a7b00, "zge::destroy_texture_store"),
    registers_std<&add_to_store, At::Eax, At::Edi, At::Esi, At::Stack>(0x4a7cb0, "zge::add_to_store"),
    registers<&texture_from_file, At::Eax, At::Eax>(0x4a7d60, "zge::texture_from_file"),
    registers<&find_or_load_texture, At::Eax, At::Eax, At::Ecx>(0x4a7e40, "zge::find_or_load_texture"),
    function<&release_texture_stores>(0x4a8090, "zge::release_texture_stores"),
    function<&read_zmp>(0x4ba5d0, "zge::read_zmp"),
    function<&read_bmp>(0x4ba5e0, "zge::read_bmp"),
    function<&is_bmp>(0x4ba8f0, "zge::is_bmp"),
    function<&has_alpha_palette>(0x4ba910, "zge::has_alpha_palette"),
    function<&is_tga>(0x4bab30, "zge::is_tga"),
    function<&read_tga>(0x4ba9d0, "zge::read_tga"),
    registers<&read_picture_chunk, At::Eax, At::Eax, At::Stack, At::Stack>(0x47ff20, "zge::read_picture_chunk"),
    function<&read_bmp_chunk>(0x4ba990, "zge::read_bmp_chunk"),
    function<&read_zmp_chunk>(0x4ba9b0, "zge::read_zmp_chunk"),
    function<&read_tga_chunk>(0x4baba0, "zge::read_tga_chunk"),
};
} // namespace
std::vector<std::span<const port::Binding>> texture_bindings() { return {kImages, kTextures, kStores}; }
} // namespace xmn::zge
