// What moves on materials.
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/material.h"

namespace xmn::zge {
struct PictureSettings;
struct MovingSettings;
struct FadingSettings;
void set_material_speed(float);
float material_speed();
MaterialChange* change_of(const Material*, uint32_t);
void* moving_part(MaterialChange*);
void add_pictures(uint32_t, Material*, const PictureSettings*);
void set_moving(MaterialChanges*, uint32_t, const MovingSettings*);
void add_moving(Material*, uint32_t, const MovingSettings*);
void set_fading(uint32_t, MaterialChanges*, const FadingSettings*);
void add_blinking(Material*, uint32_t, const float*);
void restart_changes_of(const GraphicObject*);
void fade(MaterialChanges*, uint32_t, float);
namespace {
using port::At;
using port::function;
using port::registers;
constexpr port::Binding kMaterials[] = {
    registers<&add_changes, At::Eax, At::Esi>(0x43ded0, "zge::add_changes"),
    function<&change_of>(0x43df30, "zge::change_of"),
    function<&moving_part>(0x43df50, "zge::moving_part"),
    function<&start_material_changes>(0x43df70, "zge::start_material_changes"),
    function<&end_material_changes>(0x43dfd0, "zge::end_material_changes"),
    function<&set_material_speed>(0x43e010, "zge::set_material_speed"),
    function<&material_speed>(0x43e020, "zge::material_speed"),
    function<&update_material>(0x43e080, "zge::update_material"),
    registers<&restart_changes, At::None, At::Eax>(0x43ed50, "zge::restart_changes"),
    function<&restart_changes_of>(0x43ee30, "zge::restart_changes_of"),
    registers<&set_moving, At::None, At::Edx, At::Ecx, At::Eax>(0x43eea0, "zge::set_moving"),
    registers<&set_fading, At::None, At::Eax, At::Ecx, At::Edx>(0x43f110, "zge::set_fading"),
    registers<&fade, At::None, At::Ecx, At::Edx>(0x43f210, "zge::fade"),
    registers<&add_blinking, At::None, At::Eax, At::Ebx>(0x43f2c0, "zge::add_blinking"),
    registers<&add_moving, At::None, At::Eax, At::Ebx>(0x43f350, "zge::add_moving"),
    registers<&add_pictures, At::None, At::Eax>(0x43f490, "zge::add_pictures"),
    registers<&copy_changes, At::None, At::Eax>(0x43f670, "zge::copy_changes"),
    registers<&release_changes, At::None, At::Eax>(0x43f740, "zge::release_changes"),
    registers<&set_texture, At::None, At::Eax, At::Ebx>(0x46c690, "zge::set_texture"),
    registers<&find_texture, At::Eax, At::Esi>(0x4804a0, "zge::find_texture"),
    registers<&set_texture_matrix, At::None, At::Esi, At::Edi>(0x48c7a0, "zge::set_texture_matrix"),
};
} // namespace
std::vector<std::span<const port::Binding>> material_bindings() { return {kMaterials}; }
} // namespace xmn::zge
