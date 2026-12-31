// Emitters of particles, and what a level releases at its end.
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/emitter.h"
#include "zge/particle.h"

namespace xmn::zge {
struct ChunkReader;
struct DepthTable;
struct LevelGrid;
struct Birth;
struct Ball;
Particle* new_particle(EmitterKind*);
void end_particle(EmitterKind*, Particle*);
void end_emitter_particle(EmitterKind*, Particle*);
void set_start(EmitterKind*, addr);
void set_start_context(EmitterKind*, uint32_t);
uint32_t start_context(const EmitterKind*);
void random_angle(const EmitterKind*, int16_t*);
void random_start(const EmitterKind*, Vector*);
void first_velocity(const EmitterKind*, Vector*);
void begin(EmitterKind*, Birth*, float);
Particle* add_particle(EmitterKind*, const Birth*);
Particle* start_plain(EmitterKind*, uint32_t, float);
Particle* start_turned(EmitterKind*, uint32_t, float);
Particle* start_geometry(EmitterKind*, uint32_t, float);
Particle* start_emitter(EmitterKind*, uint32_t, float);
Particle* start_in_a_row(EmitterKind*, uint32_t, float);
int32_t start_some(EmitterKind*, uint32_t);
Vector* place_now(const Particle*, const EmitterKind*, Vector*, Vector*);
void axes_now(Matrix*, const Vector*, const EmitterKind*, const Particle*);
void bounce_from_planes(EmitterKind*, void*);
void bounce_from_ball(EmitterKind*, const Ball*, const float*);
void bounce_within_ball(EmitterKind*, void*);
void bounce_within_box(EmitterKind*, void*);
void follow_path(EmitterKind*, void*);
void step_kind(EmitterKind*);
void update_kind(EmitterKind*);
void update_emitter_kind(EmitterKind*);
void set_largest_shift(float);
int draw_emitter(Emitter*);
void start_particle_memory();
void release_calls(EmitterKind*);
void apply_forces(EmitterKind*);
void add_start_call(EmitterKind*);
void set_kind_values(EmitterKind*, Buffer*);
void* material_of_kind(const EmitterKind*);
Buffer* values_of_kind(const EmitterKind*);
uint32_t elements_of_kind(const EmitterKind*);
float lifetime_of_kind(const EmitterKind*);
uint32_t kind_is_visible(const EmitterKind*);
uint32_t kind_is_fresh(const EmitterKind*);
uint32_t name_of_kind(const EmitterKind*);
void set_name_of_kind(EmitterKind*, uint32_t);
float time_of_kind(const EmitterKind*);
void set_emitter_values(Emitter*, Buffer*);
void set_emitter_material(Emitter*, void*);
void set_emitter_kind(Emitter*, EmitterKind*);
void forget_time(Emitter*);
void use_emitter(Emitter*);
void restart_time(Emitter*);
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
using port::registers_std;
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
    function<&restart_emitter_time>(0x441540, "zge::restart_emitter_time"),
    function<&give_back_force>(0x43f7e0, "zge::give_back_force"),
    function<&read_emitter_group>(0x43fd80, "zge::read_emitter_group"),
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
    function<&elements_of_kind>(0x440dc0, "zge::elements_of_kind"),
    function<&lifetime_of_kind>(0x440dd0, "zge::lifetime_of_kind"),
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
    function<&restart_time>(0x4417b0, "zge::restart_time"),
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
constexpr port::Binding kParticles[] = {
    function<&random_start>(0x443480, "zge::random_start"),
    function<&first_velocity>(0x4437c0, "zge::first_velocity"),
    registers<&random_angle, At::None, At::Esi, At::Edx>(0x443e00, "zge::random_angle"),
    function<&set_start>(0x443e90, "zge::set_start"),
    function<&set_start_context>(0x443ea0, "zge::set_start_context"),
    function<&start_context>(0x443eb0, "zge::start_context"),
    registers<&begin, At::None, At::Edi>(0x443ec0, "zge::begin_particle"),
    function<&step_kind>(0x4441d0, "zge::step_kind"),
    function<&start_plain>(0x4445b0, "zge::start_plain"),
    function<&start_turned>(0x4445e0, "zge::start_turned"),
    function<&end_particle>(0x444620, "zge::end_particle"),
    function<&update_kind>(0x444660, "zge::update_kind"),
    function<&set_largest_shift>(0x444680, "zge::set_largest_shift"),
    function<&draw_emitter>(0x444690, "zge::draw_emitter"),
    function<&start_geometry>(0x444870, "zge::start_geometry"),
    function<&draw_emitter>(0x4448c0, "zge::draw_geometry_emitter"),
    function<&start_emitter>(0x4448d0, "zge::start_emitter"),
    function<&end_emitter_particle>(0x444960, "zge::end_emitter_particle"),
    function<&update_emitter_kind>(0x4449b0, "zge::update_emitter_kind"),
    function<&start_in_a_row>(0x444c80, "zge::start_in_a_row"),
    function<&start_in_a_row>(0x444e40, "zge::start_turned_in_a_row"),
    registers<&begin_again, At::None, At::Ebx, At::Eax>(0x445110, "zge::begin_again"),
    function<&add_particle>(0x444e50, "zge::add_particle"),
    function<&start_some>(0x445050, "zge::start_some"),
    registers<&place_now, At::Eax, At::Ecx, At::Esi, At::Edi>(0x445190, "zge::place_now"),
    registers<&axes_now, At::None, At::Esi, At::Eax, At::Ecx>(0x445460, "zge::axes_now"),
    function<&bounce_from_planes>(0x445910, "zge::bounce_from_planes"),
    registers<&bounce_from_ball, At::None, At::Eax>(0x445bc0, "zge::bounce_from_ball"),
    function<&bounce_within_ball>(0x445ea0, "zge::bounce_within_ball"),
    function<&bounce_within_box>(0x445f60, "zge::bounce_within_box"),
    function<&follow_path>(0x4460b0, "zge::follow_path"),
    registers<&set_programs, At::None, At::Eax>(0x446160, "zge::set_programs"),
    registers<&new_particle, At::Eax, At::Ecx>(0x4a9e40, "zge::new_particle"),
    registers_std<&set_colours, At::None, At::Ebx>(0x4a9550, "zge::ParticleColours.set"),
    registers<&set_up_fading, At::None, At::Esi>(0x4a9ba0, "zge::EmitterKind.set_up_fading"),
    registers<&drop_spark_picture, At::None, At::Eax, At::Ecx>(0x4a9d60, "zge::drop_spark_picture"),
    registers<&rebase_birth_times, At::None, At::Eax>(0x4a9dc0, "zge::EmitterKind.rebase_birth_times"),
    function<&reset_depth_sort>(0x4a9e90, "zge::reset_depth_sort"),
    function<&build_corners_of_seen_kinds>(0x4a9ef0, "zge::build_corners_of_seen_kinds"),
    registers<&make_corners, At::None, At::Eax>(0x4bbfb0, "zge::make_corners"),
    registers<&free_corners, At::None, At::Esi>(0x4bc030, "zge::free_corners"),
    registers<&start_flipbook, At::None, At::Esi, At::Eax>(0x4bc090, "zge::start_flipbook"),
    port::registers_std<&next_picture, At::None, At::Esi, At::Eax, At::Xmm0, At::Stack, At::Stack, At::Stack, At::Stack, At::Stack>(0x4bc180, "zge::next_picture"),
    function<&picture_by_life>(0x4bc210, "zge::picture_by_life"),
    function<&picture_in_loop>(0x4bc220, "zge::picture_in_loop"),
    function<&picture_forth_and_back>(0x4bc250, "zge::picture_forth_and_back"),
    function<&picture_in_own_loop>(0x4bc280, "zge::picture_in_own_loop"),
    function<&picture_first_only>(0x4bc2f0, "zge::picture_first_only"),
    function<&make_corners_of_changing>(0x4bc300, "zge::make_corners_of_changing"),
    registers<&make_corners_of_still, At::None, At::Esi>(0x4bc6a0, "zge::make_corners_of_still"),
    function<&make_turned_corners_of_changing>(0x4bc920, "zge::make_turned_corners_of_changing"),
    registers<&make_turned_corners_of_still, At::None, At::Esi>(0x4bcce0, "zge::make_turned_corners_of_still"),
};
} // namespace
std::vector<std::span<const port::Binding>> emitter_bindings() { return {kEmitters, kParticles}; }
} // namespace xmn::zge
