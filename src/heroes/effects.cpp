#include "zge/emitter.h"
#include "zge/graphic_object.h"
#include "heroes/effects.h"
#include "zge/physics_world.h"
#include "heroes/hero_parts.h"
#include "heroes/original.h"
#include "world/ai_task.h"
#include "heroes/wall_pictures.h"
#include "heroes/original_scenes.h"
#include "heroes/scenes.h"
#include "port/frame.h"

namespace xmn::heroes {
using namespace original;
namespace {
using port::addr;
void put(Vector* to, const Vector& v) {
    to->x = v.x;
    to->y = v.y;
    to->z = v.z;
}
uint8_t& flags_of(uint32_t body) { return guest::ref<uint8_t>(body + 4); }
}

// ---- particles -----------------------------------------------------------------------------------------------------------------------
ParticleEffect* ParticleEffect::create() {
    *this = {kParticleEffectTable, 0, 0, 0};
    return this;
}
void ParticleEffect::destroy() {
    table = kParticleEffectTable;
    if (body) release_particles(body);
    count = body = definition = 0;
}
uint32_t ParticleEffect::set_count(uint32_t value) {
    if (!body) return 0;
    count = value;
    set_particle_count(definition, value);
    return 1;
}
uint32_t ParticleEffect::show(uint32_t on) {
    if (!body) return 0;
    uint8_t& flags = flags_of(body);
    flags = uint8_t((flags & ~1u) | (on != 0));
    return 1;
}
uint32_t ParticleEffect::load_definition(uint32_t name, const char*, uint32_t copies) {
    definition = find_particles(name);
    if (!definition) return 0;
    if (copies) definition = copy_particles(definition);
    const uint32_t skin = skin_of_particles(definition);
    body = make_particles(definition, skin);
    flags_of(body) &= 0xfe;
    return 1;
}
uint32_t ParticleEffect::load(uint32_t name, const char*) {
    body = load_particles(name);
    if (!body) return 0;
    definition = guest::ref<uint32_t>(body + 0x90);
    flags_of(body) &= 0xfe;
    start_particles(body);
    return 1;
}
void* ParticleEffect::release_particles_of(uint8_t how) {
    void* room = this;
    if (how & 2) {
        room = guest::ptr<void>(guest::to_guest(this) - 4);
        for (uint32_t i = guest::ref<uint32_t>(guest::to_guest(room)); i--;) this[i].destroy();
    } else destroy();
    if (how & 1) zge::operator_delete(room);
    return room;
}
void ParticleEffect::move(const Matrix* m) { if (body) move_particles(body, m); }
uint32_t ParticleEffect::start_again(uint32_t restart) {
    if (!body) return 0;
    if (restart) xmn::zge::restart_time(guest::ptr<xmn::zge::Emitter>(body));
    set_particle_count(definition, 1);
    flags_of(body) |= 1;
    return 1;
}
uint32_t ParticleEffect::start_at(const Matrix* m, uint32_t restart) {
    if (!body) return 0;
    move_particles(body, m);
    start_again(restart);
    return 1;
}

// ---- marks of hits --------------------------------------------------------------------------------------------------------------------
namespace {
// Materials 1 to 12. The names of the pictures are not known, only their hashes; the three of a material differ in the last character.
constexpr struct { uint32_t first_picture, scene; } kBulletMarks[] = {{0x6e890d1, "BH_Concrete"_id}, {0xe4c47e1, "BH_Wood"_id}, {0x41ac4e1, "BH_Metal"_id}, {0x80ac2e1, "BH_Asphalt"_id},
    {0x76324b1, "BH_Carpet"_id}, {0xe4830d1, "BH_Snow"_id}, {0xe38e3e1, "BH_Dirt"_id}, {0x3c62e91, "BH_Grass"_id}, {0x6e429c1, "BH_Mud"_id}, {0xe4766e1, "BH_Sand"_id},
    {0x74ddd81, "BH_WaterShallow"_id}, {0xc8c2c81, "BH_WaterDeep"_id}};
constexpr uint32_t kFlesh = 0x70c7592;
constexpr struct { uint32_t material, scene; } kScratches[] = {{1, "Slash_Concrete"_id}, {2, "Slash_Wood"_id}, {3, "Slash_Metal"_id}, {0xd, 0xe109655}, {kFlesh, 0xac0d564}};
struct MarkTuning {
    static constexpr Tuning<float> size{0x8d0770}, more_size{0x8d0788}, seconds{0x8d07a0}, fades_in{0x8d07b8}, fades_out{0x8d07d0}, fuzzy{0x8d0848};
    static constexpr Tuning<float> color[4] = {{0x8d07e8}, {0x8d0800}, {0x8d0818}, {0x8d0830}};
};
template <class T> T* mark_for(uint32_t material, T* marks, int32_t count) {
    for (int32_t i = 0; i < count; ++i)
        if (marks[i].material == material) return &marks[i];
    return nullptr;
}
} // namespace
namespace {
// Makes a direction one long, where it stands; a direction of no length becomes (1, 1, 1) first.
void make_unit(Vector* v) {
    const x87 x = v->x, y = v->y, z = v->z;
    const x87 length = zge::square_root(x * x + y * y + z * z);
    if (length <= x87(0)) {
        const port::Temporary<Vector> ones;
        *ones = {1, 1, 1, 1};
        zge::normalize(v, &*ones);
        return;
    }
    const x87 factor = x87(1.0f) / length;
    v->x = float(factor * x);
    v->y = float(factor * y);
    v->z = float(factor * z);
}
}
void matrix_away(Matrix* to, Vector* direction) {
    static const float kNearlyAlongX = 0.949999988f;
    make_unit(direction);
    Vector& ahead = to->row[1];
    ahead.x = direction->x;
    ahead.y = direction->y;
    ahead.z = direction->z;
    // Across it, and across one of two axes: the one that it does not run along.
    const Vector axis = zge::absolute(direction->x) > kNearlyAlongX ? Vector{0, -1, 0, 0} : Vector{-1, 0, 0, 0};
    const Vector d = *direction;
    Vector& side = to->row[2];
    side = {float(x87(axis.y) * d.z - x87(axis.z) * d.y), float(x87(axis.z) * d.x - x87(axis.x) * d.z), float(x87(axis.x) * d.y - x87(axis.y) * d.x), 0};
    make_unit(&side);
    const Vector s = side, a = ahead;
    to->row[0] = {float(x87(a.y) * s.z - x87(a.z) * s.y), float(x87(a.z) * s.x - x87(s.z) * a.x), float(x87(s.y) * a.x - x87(a.y) * s.x), 0};
}
namespace {
void start_mark(const void* definition, Entity* victim, const Vector* place, const Vector* normal) {
    Director* const made = new_free_director(definition);
    made->is_kept = 0;
    if (victim) made->model = victim->model();
    const StackMatrix axes;
    const StackObject<Quaternion> turn;
    matrix_away(axes.get(), const_cast<Vector*>(normal)); // it is made one long where it stands
    turn_of_matrix(turn.get(), axes.get());
    guest::ref<Quaternion>(guest::to_guest(made) + 0x70) = *turn;
    put(&guest::ref<Vector>(guest::to_guest(made) + 0x60), *place);
    made->start();
}
x87 random_number() {
    static const float kPerRandom = 4.65661287e-10f;
    return x87(int32_t(next_random() & 0x7fffffff)) * kPerRandom;
}
uint32_t show_scratch(uint32_t material, Entity* victim, const Vector* place, Vector* normal) {
    const Scratch* const mark = mark_for(material, scratches->get(), *scratch_count);
    if (!mark || !mark->definition) return 0;
    put(normal, {-normal->x, -normal->y, -normal->z, 0});
    start_mark(guest::ptr<const void>(mark->definition), victim, place, normal);
    return 1;
}
uint32_t show_bullet(const port::Frame& frame, uint32_t material, const Vector* place, const Vector* normal, const Vector* direction) {
    static const float kZero = 0, kPictures = 3;
    const BulletMark* const mark = mark_for(material, bullet_marks->get(), *bullet_mark_count);
    if (!mark) return 0;
    auto* const camera = reinterpret_cast<Entity*>(the_camera());
    const StackMatrix view;
    Vector eye{};
    if (const Vector* const at = camera->position()) put(&eye, *at);
    camera->read_orientation(view.get());
    const x87 x = x87(eye.x) - place->x, y = x87(eye.y) - place->y, z = x87(eye.z) - place->z;
    const Vector& ahead = view.get()->row[2];
    if (!(ahead.z * z + ahead.x * x + ahead.y * y > kZero)) { // the camera looks there
        if (!mark->definition) return 0;
        start_mark(guest::ptr<const void>(mark->definition), nullptr, place, normal);
    }
    const uint32_t which = uint32_t(int32_t(float(random_number() * kPictures)));
    const StackObject<WallPicture> w;
    w->turned = 1;
    for (uint32_t i = 0; i < 4; ++i) w->color[i] = uint8_t(int32_t(float(MarkTuning::color[i])));
    w->material = find_material(mark->pictures[which], 0);
    put(&w->place, *place);
    put(&w->direction, *direction);
    w->fades_out = MarkTuning::fades_out;
    w->fades_in = MarkTuning::fades_in;
    w->seconds = MarkTuning::seconds;
    w->size = float(random_number() * float(MarkTuning::more_size) + float(MarkTuning::size));
    w->scatter = MarkTuning::fuzzy;
    frame.next_call(3);                            // the picture keeps padding from the stack
    add_wall_picture(w.get());
    return 1;
}
}
uint32_t make_hit_marks() {
    *bullet_mark_count = std::size(kBulletMarks);
    *bullet_marks = {guest::to_guest(zge::operator_new(sizeof(BulletMark) * std::size(kBulletMarks)))};
    for (uint32_t i = 0; i < std::size(kBulletMarks); ++i) {
        const auto& from = kBulletMarks[i];
        BulletMark& to = bullet_marks->get()[i];
        to = {i + 1, {from.first_picture, from.first_picture + 1, from.first_picture + 2}, from.scene, 0};
        to.definition = guest::to_guest(find_director(to.scene));
    }
    *scratch_count = std::size(kScratches);
    *scratches = {guest::to_guest(zge::operator_new(sizeof(Scratch) * std::size(kScratches)))};
    for (uint32_t i = 0; i < std::size(kScratches); ++i) {
        Scratch& to = scratches->get()[i];
        to = {kScratches[i].material, kScratches[i].scene, 0};
        to.definition = guest::to_guest(find_director(to.scene));
    }
    return 1;
}
uint32_t destroy_hit_marks() {
    if (bullet_marks->get()) {
        zge::operator_delete(bullet_marks->get());
        *bullet_marks = {};
    }
    if (scratches->get()) {
        zge::operator_delete(scratches->get());
        *scratch_count = 0;                        // not the pointer
    }
    return 1;
}
uint32_t show_hit_mark(uint32_t kind, const uint8_t* body, Entity* victim, uint32_t part, const Vector* place, Vector* normal, const Vector* direction) {
    const port::Frame frame = port::Frame::aligned(0x100, 32);
    const port::Temporary<uint32_t> found;
    uint32_t material = kFlesh;
    if (body) {
        read_material(guest::ref<uint32_t>(guest::to_guest(body) + 0x14), part, &*found);
        material = *found;
    } else if (!victim) return 0;
    if (!material) return 0;
    if (!kind) return show_bullet(frame, material, place, normal, direction);
    return kind == 1 ? show_scratch(material, victim, place, normal) : 0;
}

// ---- boulders of ice ------------------------------------------------------------------------------------------------------------------
namespace {
constexpr uint32_t kSets = 5, kSlots = 5;
constexpr const char* kParts[] = {"ZPEDef_IceBoulderEx_Medium_smoke", "ZPEDef_IceBoulderEx_Medium_frag", "ZPEDef_IceBoulderEx_small_frag"};
using Sets = Ptr<ParticleEffect>[kSets][std::size(kParts)];
Sets& particles() { return guest::ref<Sets>(kIceBoulderParticles); }
using Slots = Ptr<IceBoulder>[kSlots];
Slots& armed() { return guest::ref<Slots>(kArmedIceBoulders); }
// Bodies of one group do not touch each other. Havok keeps contacts with padding from the stack.
void set_filter(const port::Frame& frame, addr body, uint32_t group, uint32_t layer) {
    guest::ref<uint32_t>(body + 0x30) = group << 16 | layer;
    if (!is_in_world(guest::ptr<PhysicsObject>(body))) return;
    Physics* const world = physics();
    frame.next_call(3);
    refresh_filter(world, body, 0, 1);
}
void show_model(IceBoulder* b, uint32_t on) {
    show_node(model_of(b), on, 1);
    enable_node(model_of(b), on, 1);
}
}
void forget_ice_boulders() {
    *next_ice_boulder = 0;
    for (Ptr<IceBoulder>& b : armed()) b = {};
}
void IceBoulder::hide() {
    show_model(this, 0);
    state &= Still | Arms;
}
uint32_t IceBoulder::take_hit(const xmn::world::Damage* damage) {
    constexpr uint32_t kBreaks = 2, kBursts = 1;
    if (!(state & kBreaks) || damage->amount < 1) return 0;
    const auto broken = [&] { return uint32_t(destroyed()); };
    if (!port::virtual_call<uint32_t>(&health, 0, damage, 0u) || !broken()) return broken();
    if (state & kBursts) {
        Ptr<ParticleEffect>* const set = particles()[*ice_boulder_burst];
        if (++*ice_boulder_burst >= kSets) *ice_boulder_burst = 0;
        const port::Temporary<Matrix> at;
        *at = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
        if (const Vector* const p = port::virtual_call<const Vector*>(this, 13)) std::memcpy(&at->row[3], p, 12); // its place
        for (uint32_t i = 0; i < std::size(kParts); ++i) set[i]->start_at(&*at, 1);
    }
    if (*ice_boulder_listener) tell_ice_boulder_listener(*ice_boulder_listener, listener_argument);
    return broken();
}
void IceBoulder::set_listener(uint32_t function, uint32_t argument) {
    *ice_boulder_listener = function;
    listener_argument = argument;
}
IceBoulder* IceBoulder::construct_boulder(uint32_t name_, uint32_t source) {
    construct_destructible(this, name_, source);
    table = kIceBoulderTable;
    health.table = kIceBoulderHealthTable;
    if (!*ice_boulders_made) {
        *ice_boulders_made = 1;
        for (auto& set : particles()) {
            for (Ptr<ParticleEffect>& p : set) p = keep(static_cast<ParticleEffect*>(zge::operator_new(sizeof(ParticleEffect)))->create());
            for (uint32_t i = 0; i < std::size(kParts); ++i) set[i]->load_definition(zge::name_hash(0, kParts[i]), nullptr, 1);
        }
        for (Ptr<IceBoulder>& b : armed()) b = {};
        const addr body = body_of_entity(this);
        *ice_boulder_group = ++guest::ref<uint32_t>(zge::collision_filter() + 0x18);
        *ice_boulder_layer = guest::ref<Collidable>(collidable_in(guest::ptr<void>(body))).filter & 0xffff;
    }
    listener_argument = 0;
    state = Still;
    set_only_52c = 0;
    if (kind_of_motion(body_of_entity(this)) != kFixedMotion) set_motion(body_of_entity(this), kFixedMotion, 1, 0);
    hide();
    return this;
}
void IceBoulder::destroy_boulder() {
    table = kIceBoulderTable;
    health.table = kIceBoulderHealthTable;
    std::memset(&whole_effect, 0, 0x28);
    if (*ice_boulders_made == 1) {
        *ice_boulders_made = 0;
        for (auto& set : particles()) {
            for (const Ptr<ParticleEffect>& p : set) if (p) port::virtual_call<void>(p.get(), 0, 1u);
            for (Ptr<ParticleEffect>& p : set) p = {};
        }
    }
    destroy_destructible(this);
}
IceBoulder* IceBoulder::release_boulder(uint8_t frees) {
    destroy_boulder();
    if (frees & 1) zge::operator_delete(this);
    return this;
}
IceBoulder* new_ice_boulder(uint32_t name, uint32_t source) {
    auto* const made = static_cast<IceBoulder*>(zge::operator_new(sizeof(IceBoulder)));
    return made ? made->construct_boulder(name, source) : nullptr;
}
uint32_t IceBoulder::receive_message(uint32_t message, uint32_t argument) {
    constexpr uint32_t kReset = 2, kIgnored = 0x7282044;
    if (message == kIgnored) return 1;
    if (message != kReset) return destructible_message(this, message, argument);
    std::memset(&whole_effect, 0, 0x28);
    return 1;
}
void IceBoulder::place_at(Matrix* at, const Vector* scale_) {
    constexpr uint32_t kHealth = 5, kUsual = 20;
    const float full = float(zge::number_property(port::virtual_call<uint32_t>(this, 12), kHealth, kUsual));
    reinterpret_cast<HealthState*>(&guest::ref<uint32_t>(guest::to_guest(this) + 0xbc))->set(full);
    make_orthogonal(at, at);
    set_orientation(at);
    set_position(&at->row[3]);
    scale.x = scale_->x;
    scale.y = scale_->y;
    scale.z = scale_->z;
    scale_model(model(), &scale);
    refresh_pose(model());
    update_node_figure(model(), 0, 0);
    show_node(model_of(this), 1, 1);
    state |= Appears | Arms;
    zge::set_opacity(guest::ptr<zge::GraphicObject>(model_of(this)), 0xff);
}
void disarm_ice_boulders() {
    const port::Frame frame = port::Frame::plain(8);
    for (const Ptr<IceBoulder>& b : armed())
        if (b) set_filter(frame, body_of_entity(b.get()), *ice_boulder_group, *ice_boulder_layer);
}
void IceBoulder::arm() {
    const port::Frame frame = port::Frame::aligned(0x20);
    const uint32_t node = model_of(this);
    frame.next_call(3);
    enable_node(node, 1, 1);
    const addr body = body_of_entity(this);
    if (!body) return;
    const StackObject<Vector> rest;
    frame.next_call(0);
    wake_body(body);
    frame.next_call(1);
    port::virtual_call<void>(motion_of(body).get(), 21, rest.get());
    frame.next_call(0);
    wake_body(body);
    frame.next_call(1);
    port::virtual_call<void>(motion_of(body).get(), 22, rest.get());
    set_filter(frame, body, guest::ref<uint32_t>(guest::to_guest(the_hero()) + 0xd60), *ice_boulder_layer);
    Ptr<IceBoulder>& slot = armed()[*next_ice_boulder];
    IceBoulder* const before = slot.get();
    slot = keep(this);
    if (++*next_ice_boulder >= kSlots) *next_ice_boulder = 0;
    if (before) set_filter(frame, body_of_entity(before), *ice_boulder_group, *ice_boulder_layer);
}
void IceBoulder::update(float) {
    constexpr uint32_t kFalls = 1, kStops = 2, kMoving = 1, kFallingLayer = 3, kStillLayer = 1;
    static const float kHealthWhenFalling = 100;
    const port::Frame frame = port::Frame::aligned(0x20);
    if (!(state & Appears)) return;
    const uint32_t request = state / Request;
    if (request == kFalls) {
        const addr body = body_of_entity(this);
        set_filter(frame, body, *ice_boulder_group, kFallingLayer);
        frame.next_call(3);
        set_motion(body, kMoving, 1, 0);
        frame.next_call(0);
        wake_body(body);
        state &= ~uint32_t(Still);
        reinterpret_cast<HealthState*>(&guest::ref<uint32_t>(guest::to_guest(this) + 0xbc))->set(kHealthWhenFalling);
        const StackObject<Vector> own;
        *own = {1, 1, scale.z, 0};
        scale_model(model(), own.get());
        state &= Request - 1;
    } else if (request == kStops) {
        const addr body = body_of_entity(this);
        set_filter(frame, body, *ice_boulder_group, kStillLayer);
        frame.next_call(3);
        set_motion(body, kFixedMotion, 1, 0);
        state = (state & (Appears | Arms)) | Still;
    }
    if (state & Arms) {
        frame.inside(0, [&] { arm(); });
        state &= ~uint32_t(Arms);
    }
    if (destroyed() && !port::virtual_call<uint32_t>(this, 34) && *ice_boulder_listener) tell_ice_boulder_listener(*ice_boulder_listener, listener_argument);
}
} // namespace xmn::heroes
