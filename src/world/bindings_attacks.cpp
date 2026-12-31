#include "world/attack_files.h"
#include "world/bindings.h"
#include "world/original.h"

namespace xmn::world {
namespace {
using port::function;
using port::method;
template <addr At, addr Label> void name_text(void* object, const char* text) {
    set_text(guest::ref<Ptr<const char>>(guest::to_guest(object) + At), text, guest::ptr<const char>(Label));
}
constexpr port::Binding kFiles[] = {
    method<&construct_attack>(0x4f1760, "world::construct_attack"),
    method<&destruct_attack>(0x4f1840, "world::destruct_attack"),
    method<&name_text<0x40, text::kAttackImpactLabel.at>>(0x4f18c0, "world::name_impact_animation_of_attack"),
    method<&name_text<0x44, text::kDeathAnimationLabel.at>>(0x4f1910, "world::name_death_animation_of_attack"),
    method<&name_text<0x4c, text::kBlockKeyLabel.at>>(0x4f2f00, "world::name_block_key"),
    method<&destroy_attack>(0x4f1960, "world::destroy_attack"),
    method<&construct_attacks>(0x4f1980, "world::construct_attacks"),
    method<&destruct_attacks>(0x4f19a0, "world::destruct_attacks"),
    function<&load_attacks>(0x4f1a60, "world::load_attacks"),
    function<&attacks_of_file>(0x4f2af0, "world::attacks_of_file"),
    function<&choose_hit_sound>(0x4f2b60, "world::choose_hit_sound"),
    method<&share_attacks>(0x4f2bf0, "world::share_attacks"),
    method<&read_attacks>(0x4f2c40, "world::read_attacks"),
    method<&construct_reaction>(0x4f2c60, "world::construct_reaction"),
    method<&destruct_reaction>(0x4f2cc0, "world::destruct_reaction"),
    method<&construct_reaction_set>(0x4f2d30, "world::construct_reaction_set"),
    method<&name_text<4, text::kImpactLabel.at>>(0x4f2d70, "world::name_impact_animation"),
    method<&name_text<8, text::kDeathLabel.at>>(0x4f2dc0, "world::name_death_animation"),
    method<&name_text<0x40, text::kBlockLabel.at>>(0x4f2e10, "world::name_block_animation"),
    method<&name_text<0x44, text::kBlockLeftLabel.at>>(0x4f2e60, "world::name_left_block_animation"),
    method<&name_text<0x48, text::kBlockRightLabel.at>>(0x4f2eb0, "world::name_right_block_animation"),
    method<&put_reaction>(0x4f2f50, "world::put_reaction"),
    method<&destroy_reaction>(0x4f2fa0, "world::destroy_reaction"),
    method<&destroy_reaction_set>(0x4f2fc0, "world::destroy_reaction_set"),
    method<&construct_reactions>(0x4f30b0, "world::construct_reactions"),
    method<&destruct_reactions>(0x4f3100, "world::destruct_reactions"),
    method<&load_reactions>(0x4f31c0, "world::load_reactions"),
    method<&read_reactions>(0x4f3f10, "world::read_reactions"),
};
}
std::vector<std::span<const port::Binding>> attack_bindings() { return {kFiles}; }
} // namespace xmn::world
