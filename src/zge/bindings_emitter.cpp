// Emitters of particles, and what a level releases at its end.
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/emitter.h"

namespace xmn::zge {
struct ChunkReader;
struct DepthTable;
struct LevelGrid;
void start_particle_memory();
void release_calls(EmitterKind*);
void apply_forces(EmitterKind*);
void add_start_call(EmitterKind*);
void set_kind_values(EmitterKind*, Buffer*);
uint32_t material_moves(const EmitterKind*);
void* material_of_kind(const EmitterKind*);
Buffer* values_of_kind(const EmitterKind*);
uint32_t number_28_of_kind(const EmitterKind*);
float number_38_of_kind(const EmitterKind*);
void show_kind(EmitterKind*, uint32_t);
uint32_t kind_is_visible(const EmitterKind*);
uint32_t kind_is_fresh(const EmitterKind*);
uint32_t name_of_kind(const EmitterKind*);
void set_name_of_kind(EmitterKind*, uint32_t);
float time_of_kind(const EmitterKind*);
void set_kind_number(EmitterKind*, uint32_t, uint32_t);
void set_emitter_values(Emitter*, Buffer*);
void set_emitter_material(Emitter*, void*);
void set_emitter_kind(Emitter*, EmitterKind*);
void forget_time(Emitter*);
void use_emitter(Emitter*);
void set_emitter_seconds(float);
void set_emitter_speed(float);
int keep_material(void*, EmitterReading*);
uint32_t type_named(uint32_t);
int read_settings(ChunkReader*, EmitterReading*);
int read_place(ChunkReader*, EmitterReading*);
int read_emitter_values(ChunkReader*, EmitterReading*);
int read_kind(ChunkReader*, void*);
int read_emitter(ChunkReader*, void*);
int read_force(ChunkReader*, void*);
void release_texture(void*);
void release_objects(LevelGrid*);
void release_geometries(LevelGrid*);
void release_textures(LevelGrid*);
void release_models(LevelGrid*);
namespace {
using port::At;
using port::function;
using port::registers;
constexpr port::Binding kEmitters[] = {
    function<&read_force>(0x43f800, "zge::read_force"),
    registers<&type_named, At::Eax, At::Esi>(0x43fa00, "zge::type_named"),
    registers<&apply_forces, At::None, At::Eax>(0x43faf0, "zge::apply_forces"),
    registers<&add_start_call, At::None, At::Eax>(0x43fc70, "zge::add_start_call"),
    registers<&set_kind_values, At::None, At::Ebx, At::Edi>(0x43fcd0, "zge::set_kind_values"),
    registers<&set_emitter_values, At::None, At::Stack, At::Edi>(0x43fd10, "zge::set_emitter_values"),
    function<&keep_material>(0x43fd60, "zge::keep_material"),
    function<&read_settings>(0x43fda0, "zge::read_emitter_settings"),
    function<&read_kind>(0x43ff10, "zge::read_emitter_kind"),
    function<&read_emitter>(0x43ffe0, "zge::read_emitter"),
    function<&read_place>(0x4402a0, "zge::read_emitter_place"),
    function<&read_emitter_values>(0x440300, "zge::read_emitter_values"),
    function<&set_emitter_seconds>(0x440320, "zge::set_emitter_seconds"),
    function<&update_emitters>(0x440330, "zge::update_emitters"),
    function<&draw_emitters>(0x4405d0, "zge::draw_emitters"),
    function<&start_emitters>(0x440640, "zge::start_emitters"),
    function<&end_emitters>(0x4407b0, "zge::end_emitters"),
    function<&clear_emitters>(0x440820, "zge::clear_emitters"),
    function<&create_kind>(0x440900, "zge::create_emitter_kind"),
    registers<&delete_kind, At::None, At::Eax>(0x440b70, "zge::delete_emitter_kind"),
    function<&release_kind>(0x440c10, "zge::release_emitter_kind"),
    function<&copy_kind>(0x440c70, "zge::copy_emitter_kind"),
    function<&find_kind>(0x440d30, "zge::find_emitter_kind"),
    function<&material_of_kind>(0x440da0, "zge::material_of_kind"),
    function<&values_of_kind>(0x440db0, "zge::values_of_kind"),
    function<&number_28_of_kind>(0x440dc0, "zge::number_28_of_kind"),
    function<&number_38_of_kind>(0x440dd0, "zge::number_38_of_kind"),
    function<&show_kind>(0x440de0, "zge::show_kind"),
    function<&kind_is_visible>(0x440e00, "zge::kind_is_visible"),
    function<&name_of_kind>(0x440e10, "zge::name_of_kind"),
    function<&set_name_of_kind>(0x440e20, "zge::set_name_of_kind"),
    function<&set_kind_number>(0x440e30, "zge::set_kind_number"),
    registers<&material_moves, At::Eax, At::Eax>(0x440fd0, "zge::material_moves"),
    registers<&add_call, At::Eax, At::Edi>(0x441010, "zge::add_particle_call"),
    function<&release_calls>(0x441070, "zge::release_particle_calls"),
    registers<&run_calls, At::None, At::Esi, At::Edi>(0x4411a0, "zge::run_particle_calls"),
    function<&create_emitter>(0x441200, "zge::create_emitter"),
    function<&release_emitter>(0x441340, "zge::release_emitter"),
    function<&copy_emitter>(0x441440, "zge::copy_emitter"),
    registers<&forget_time, At::None, At::Esi>(0x4414f0, "zge::forget_time"),
    function<&find_emitter>(0x4415a0, "zge::find_emitter"),
    registers<&set_emitter_kind, At::None, At::Ecx, At::Eax>(0x441610, "zge::set_emitter_kind"),
    registers<&set_emitter_material, At::None, At::Esi, At::Edi>(0x441690, "zge::set_emitter_material"),
    function<&set_emitter_speed>(0x4417a0, "zge::set_emitter_speed"),
    function<&time_of_kind>(0x4417f0, "zge::time_of_kind"),
    function<&kind_is_fresh>(0x441800, "zge::kind_is_fresh"),
    function<&use_emitter>(0x441810, "zge::use_emitter"),
    registers<&create_depth_table, At::Eax, At::Ebx>(0x441a90, "zge::create_depth_table"),
    registers<&put_by_depth, At::None, At::Edx, At::Edi>(0x441b30, "zge::put_by_depth"),
    registers<&visit_by_depth, At::None, At::Eax, At::Ebx>(0x441ba0, "zge::visit_by_depth"),
    function<&start_particle_memory>(0x441be0, "zge::start_particle_memory"),
    function<&release_spare_particles>(0x441c40, "zge::release_spare_particles"),
    registers<&take_particles, At::Eax, At::Eax>(0x441ec0, "zge::take_particles"),
    registers<&release_particles, At::None, At::Stack, At::Ecx>(0x441ff0, "zge::release_particles"),
    registers<&release_objects, At::None, At::Esi>(0x4423e0, "zge::release_objects"),
    registers<&release_geometries, At::None, At::Esi>(0x442430, "zge::release_geometries"),
    registers<&release_texture, At::None, At::Eax>(0x442470, "zge::release_texture"),
    registers<&release_textures, At::None, At::Esi>(0x4424d0, "zge::release_textures"),
    registers<&release_models, At::None, At::Esi>(0x442510, "zge::release_models"),
};
} // namespace
std::vector<std::span<const port::Binding>> emitter_bindings() { return {kEmitters}; }
} // namespace xmn::zge
