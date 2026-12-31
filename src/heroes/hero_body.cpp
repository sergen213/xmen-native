#include "movement/proxy.h"
#include "world/anim_object.h"
#include "world/sound_slot.h"
#include "zge/animation_player.h"
#include "zge/scene.h"
#include "world/figure_cloth.h"
#include "world/movement.h"
#include "world/player.h"
#include "zge/director.h"
#include "zge/physics_world.h"
#include "zge/libraries.h"
#include "heroes/tracers.h"
#include "heroes/hero_body.h"
#include <xmmintrin.h>
#include "port/frame.h"
#include "heroes/iceman.h"
#include "heroes/mission.h"
#include "heroes/nightcrawler.h"
#include "heroes/hero_parts.h"
#include "heroes/original.h"
#include "zge/runtime_types.h"
#include <charconv>
#include <cstring>

namespace xmn::heroes {
namespace {
const float kNothing = 1e-5f, kSteep = 0.6f, kFlat = 0.01f, kOne = 1;
Vector operator+(const Vector& a, const Vector& b) { return {a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w}; }
Vector operator-(const Vector& a, const Vector& b) { return {a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w}; }
Vector operator*(const Vector& a, float f) { return {a.x * f, a.y * f, a.z * f, a.w * f}; }
float dot(const Vector& a, const Vector& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vector place_of(const Vector& v) { return {v.x, v.y, v.z, 0}; }
const Vector& up() { return guest::ref<Vector>(original::kUp); }
Support& support_of(Hero* h) { return guest::ref<Support>(guest::to_guest(h->mover.get()) + 0x2c0); }
Capsule* capsule_of(Hero* h) { return port::virtual_call<Capsule*>(h, 59); }
float mass_of(Hero* h) { return original::tuning_array<float>(original::kMasses, index_of(h->who)); }

// The same obstacle as `source`, standing still and with another direction.
Constraint& add_constraint(ConstraintInput* input, const Constraint& source, const Vector& plane) {
    Constraint& c = input->constraints.get()[input->count++];
    c.friction = source.friction;
    c.friction_at_rest = source.friction_at_rest;
    c.extra_up = source.extra_up;
    c.extra_down = source.extra_down;
    c.priority = source.priority;
    c.velocity = {};
    c.plane = plane;
    return c;
}
bool is_slope(float upwards) { return upwards > kFlat && upwards < kSteep; }
// A wall in front of the slope: nobody walks up there.
Vector wall_at(const Vector& slope, const Vector& upwards, float steepness) {
    const Vector level = slope + upwards * -steepness;
    const float square = dot(level, level), estimate = zge::inverse_root_estimate(square);
    return level * (0.5f * estimate * (3.0f - square * estimate * estimate));
}
}

// ---- obstacles -----------------------------------------------------------------------------------------------------
void choose_constraints(Hero* h, const PhysicsArray<ContactPoint>* contacts, ConstraintInput* input) {
    Capsule* const capsule = capsule_of(h);
    const Vector upwards = place_of(up());
    int32_t added = 0;
    for (int32_t i = 0; i < contacts->count; ++i) {
        Constraint& c = input->constraints.get()[i];
        const float steepness = dot(c.plane, upwards);
        if (!is_slope(steepness)) continue;
        if (added < capsule->planes) {
            add_constraint(input, c, wall_at(c.plane, upwards, steepness));
            ++added;
        }
        c.extra_up = c.friction = c.extra_down = 0;
    }
    if (!capsule->is_casting || !h->passes_phantoms) return;
    for (int32_t i = 0; i < contacts->count; ++i) { // the last one takes the place and is not looked at
        if (contacts->data.get()[i].other->kind != Collidable::Phantom) continue;
        const Constraint& last = input->constraints.get()[--input->count];
        std::memcpy(&input->constraints.get()[i], &last, offsetof(Constraint, unused));
    }
}
// Nightcrawler can walk on walls: up is where his head is.
void choose_constraints_of_nightcrawler(Hero* h, const PhysicsArray<ContactPoint>* contacts, ConstraintInput* input) {
    if (static_cast<Nightcrawler*>(h)->controls()->keeps_usual_constraints()) return choose_constraints(h, contacts, input);
    const Capsule* const capsule = capsule_of(h);
    const int32_t most = capsule->contacts.count + capsule->planes - input->count;
    const Vector& down = h->mover->axes.row[1];
    const Vector upwards{-down.x, -down.y, -down.z, 0};
    int32_t added = 0;
    for (int32_t i = 0; i < input->count; ++i) {
        const Constraint& c = input->constraints.get()[i];
        const float steepness = dot(c.plane, upwards);
        bool stops = false;
        if (i < contacts->count) {
            Collidable* const other = contacts->data.get()[i].other.get();
            stops = (other->kind == Collidable::Phantom && other->owner()) || zge::dynamic_cast_to(guest::ptr<void>(original::entity_of(other)), original::kEntityType, original::kTargetableType);
        }
        if (stops) {
            if (added >= most) continue;
            const Vector& ahead = h->mover->axes.row[2];
            add_constraint(input, c, place_of(ahead) * -1.0f);
            ++added;
        } else if (is_slope(steepness) && added < most) {
            add_constraint(input, c, wall_at(c.plane, upwards, steepness));
            ++added;
        }
    }
}
// Tells what he touches how hard he comes, and the mover where he touches it.
void touch(Hero* h, const ContactPoint* contact) {
    const Mover& m = *h->mover;
    uint32_t* const met = &h->mover->at_wall;
    if (contact->other)
        if (const port::addr entity = original::entity_of(contact->other.get()))
            if (void* const feels = zge::dynamic_cast_to(guest::ptr<void>(entity), original::kEntityType, original::kFeelsContactsType)) {
                const StackObject<Vector> place, momentum;
                *place = contact->place;
                *momentum = place_of(m.velocity) * mass_of(h);
                port::virtual_call<void>(feels, 0, h, momentum.get(), place.get());
            }
    Vector velocity = place_of(m.velocity);
    if (contact->other->kind == Collidable::Body && contact->other->owner()) {
        const StackObject<Vector> its;
        velocity_at(guest::ptr<uint8_t>(contact->other->owner()), contact, its.get());
        velocity = velocity - *its;
    }
    if (!(dot(contact->normal, velocity) <= 0)) return;
    const uint32_t side = xmn::world::ground_kind(reinterpret_cast<const world::original::PlaneOfProxy*>(contact));
    if (side > 1) return;
    met[side] = 1;                                 // 298: below, 29c: at the side
    met[2] = 1;
}
// He moves heavy bodies less.
void push(Hero* h, const PushInput* input, PushOutput* output) {
    output->place = input->place;
    output->impulse = input->normal;
    const x87 mass = input->body ? original::mass_of_motion(original::motion_of(guest::to_guest(input->body.get())).get()) : x87(0);
    x87 part = mass / (mass + mass_of(h));
    if (part > kOne) part = kOne;
    output->impulse = output->impulse * float((kOne - part) * input->impulse);
}
void velocity_at(uint8_t* body, const ContactPoint* at, Vector* to) {
    const uint8_t* const motion = guest::ref<guest::Ptr<uint8_t>>(guest::to_guest(body) + 0x50).get();
    const auto row = [motion](uint32_t offset) { return _mm_loadu_ps(reinterpret_cast<const float*>(motion + offset)); };
    const __m128 from = _mm_sub_ps(_mm_loadu_ps(&at->place.x), row(0x60)), turning = row(0xe0);
    const __m128 round = _mm_sub_ps(_mm_mul_ps(_mm_shuffle_ps(turning, turning, 0xc9), _mm_shuffle_ps(from, from, 0xd2)),
                                    _mm_mul_ps(_mm_shuffle_ps(turning, turning, 0xd2), _mm_shuffle_ps(from, from, 0xc9)));
    _mm_storeu_ps(&to->x, _mm_add_ps(round, row(0xd0)));
}
uint32_t is_solid(Collidable* c) {
    if (c->kind != Collidable::Phantom) return 0;
    const uint32_t layer = c->filter & 0xffff;
    return layer == 5 || layer == 4 ? original::entity_of(c) == 0 : 1;
}
void meet(Overlap* o) {
    if (o->other && is_solid(o->other.get())) o->ignored = 1;
}

// ---- the capsule ------------------------------------------------------------------------------------------------------
uint32_t make_capsule(Hero* h) {
    const Frame frame = Frame::aligned(0xa0);
    struct Made { port::addr phantom; float radius; };
    Made* const made = frame.local<Made>(8);
    Vector* const offset = frame.local<Vector>(0x10);
    CapsuleSettings* const settings = frame.local<CapsuleSettings>(0x30);
    made->radius = 1;
    *offset = {};
    frame.next_call(4);
    port::virtual_call<void>(h, 78, &made->phantom, &h->capsule_shape, offset, &made->radius);
    frame.next_call(0);
    const Vector* const at = h->position();
    const Vector place = at ? place_of(*at) : Vector{};
    frame.next_call(0);
    movement::set_defaults(reinterpret_cast<movement::ProxyInfo*>(settings));
    settings->place = place + *offset;
    settings->velocity = {};
    settings->up = place_of(up());
    settings->phantom = made->phantom;
    settings->friction = 1;
    settings->friction_at_rest = 0;
    settings->keep_distance = 0.05f;
    settings->radius = made->radius;
    settings->most_planes = 16;
    frame.next_call(2);
    auto* const room = static_cast<PhysicsObject*>(original::allocate_physics(sizeof(Capsule), 0x31));
    room->size = sizeof(Capsule);
    frame.next_call(2);
    Capsule* const capsule = original::make_capsule(room, settings, h);
    h->body = {guest::to_guest(capsule)};
    capsule->offset = *offset;
    auto* const phantom = guest::ptr<uint8_t>(made->phantom);
    frame.next_call(2);
    original::set_phantom_place(phantom, &settings->place, 0);
    frame.next_call(1);
    original::listen_to_overlaps(phantom, guest::to_guest(h) + 0x2c);
    frame.next_call(1);
    original::add_phantom(original::physics(), phantom);
    guest::ptr<PhysicsObject>(guest::to_guest(phantom))->release();
    return h->body ? 1 : 0;
}
void end_capsule(Hero* h) {
    auto* const capsule = guest::ptr<Capsule>(guest::to_guest(h->body.get()));
    original::remove_phantom(original::physics(), capsule->phantom.get());
    original::ignore_capsule(capsule, guest::to_guest(h) + 0x40);
    guest::ptr<PhysicsObject>(guest::to_guest(capsule))->release();
    PhysicsObject* const shape = guest::ptr<PhysicsObject>(guest::to_guest(h->capsule_shape.get()));
    h->body = {};
    shape->release();
    h->capsule_shape = {};
}
void move_capsule(Hero* h, void* world, const void* step) {
    constexpr uint32_t kFalls = 8, kMoves = 4, kNoPhysics = 4;
    if (*guest::ref<Ptr<uint32_t>>(guest::to_guest(original::the_level()) + 8) == kNoPhysics) return;
    Mover* const m = h->mover.get();
    Capsule* const capsule = capsule_of(h);
    if (!(h->flags & kMoves)) return;
    Support& support = support_of(h);
    if (h->flags & kFalls) {
        const StackObject<Vector> upwards;
        upwards->y = 1;
        Vector velocity = place_of(m->velocity);
        original::look_below(capsule, upwards.get(), &support);
        if (support.state == Support::kStands) { // whatever carries him takes him along, but does not lift him
            const float square = dot(support.normal, support.normal), moves = dot(support.velocity, support.velocity);
            if (!(zge::absolute(square) < kNothing) && !(zge::absolute(moves) < kNothing))
                support.velocity = support.velocity - support.normal * dot(support.velocity, support.normal);
            velocity = velocity + support.velocity;
        }
        capsule->velocity = velocity;
    } else {
        const StackObject<Vector> place;
        *place = place_of(m->place) + capsule->offset;
        original::set_body_place(guest::ptr<uint8_t>(guest::to_guest(capsule)), place.get());
        capsule->velocity = {};
    }
    h->flags &= ~uint32_t(Hero::Moved);
    port::virtual_call<void>(capsule, 6, step, static_cast<uint8_t*>(world) + 0x20);
    if (h->flags & Hero::Moved) {                  // something has put him elsewhere
        h->put(&m->place);
        return;
    }
    xmn::world::collect_contacts(reinterpret_cast<world::MovingHero*>(h), guest::to_guest(capsule));
    if (!(h->flags & kFalls)) return;
    const Vector velocity = support.state == Support::kStands ? capsule->velocity - support.velocity : capsule->velocity;
    m->velocity.x = velocity.x;
    m->velocity.y = velocity.y;
    m->velocity.z = velocity.z;
    static_cast<IcemanMover*>(m)->speed = float(zge::square_root(x87(velocity.x) * velocity.x + x87(velocity.y) * velocity.y + x87(velocity.z) * velocity.z));
    const Vector place = *original::place_of_capsule(capsule) - capsule->offset;
    m->place.x = place.x;
    m->place.y = place.y;
    m->place.z = place.z;
}

// ---- a new hero -----------------------------------------------------------------------------------------------------------
uint32_t* make_attack_state(uint32_t* room, Hero* owner) {
    room[0] = original::kAttackStateTable;
    room[4] = room[6] = 0;
    room[5] = guest::to_guest(owner);
    return room;
}
void create(Hero* h) {
    using namespace original;
    const uint32_t object = guest::to_guest(h);
    guest::ref<addr>(object + 0xd68) = guest::to_guest(load_attack_sounds(h->who, port::virtual_call<uint32_t>(h, 5)));
    HeroFiles& files = (*all_hero_files)[uint32_t(h->who)];
    void* const transitions = zge::operator_new(0x10);
    h->transitions = keep(transitions ? load_transitions(transitions, files.transitions) : nullptr);
    h->flags |= 0xf;
    h->animation_done = 0;
    h->listed_count = 0;
    std::memset(h->listed, 0, sizeof h->listed);
    port::virtual_call<void>(h, 82);
    const uint32_t costume = guest::to_guest(zge::load_model_by_name(1, guest::ptr<char>(h->costume())));
    set_model(h, costume);
    change_model(h, mesh_of_model(costume));
    struct Name { char text[32]; };
    const port::Temporary<Name> name;
    zge::copy_text(name->text, "Player_");
    *std::to_chars(name->text + 7, name->text + sizeof name->text, h->player->pad).ptr = 0;
    set_name(h, name->text);
    guest::ref<uint32_t>(model_of(h) + 0x1c) |= 0x10000;
    void* const mover = zge::operator_new(0x5c0);
    h->mover = keep(mover ? make_mover(mover, h) : nullptr);
    if (files.used++ < 1) files.loaded = load_file(files.name);
    void* const attacks = zge::operator_new(0x40);
    h->blow_state = keep(attacks ? make_attack_state(static_cast<uint32_t*>(attacks), h) : nullptr);
    h->Hero::reset_attacks();
    std::memset(guest::ptr<void>(guest::to_guest(h->mover.get()) + 0x300), 0, 0x40);
    *index_of_present_hero = index_of(h->who);
    h->set_health(float(h->health.maximum()));
    if (const zge::ScenePoint* const start = zge::find_place("Spawn"_id, h->start_place, 0)) h->respawn_with(&start->place, &start->turn, 0);
    else port::virtual_call<void>(h, 81, kOrigin, kIdentity, 0u);
    add_to_scene(scene_objects(), h);
    h->remembered_axes = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    port::virtual_call<void>(h, 83);
    guest::ref<uint8_t>(object + 0xd80) = 0xff;
    void* const root_motion = zge::operator_new(0x90);
    h->root_motion = guest::to_guest(root_motion);
    if (root_motion) for (const uint32_t offset : {0x40u, 0x44u, 0x60u}) guest::ref<uint32_t>(h->root_motion + offset) = 0;
    guest::ref<uint32_t>(object + 0xd60) = ++guest::ref<uint32_t>(zge::collision_filter() + 0x18);
    port::virtual_call<void>(h, 67);
    port::virtual_call<void>(h, 85);
    listen_to_capsule(guest::ptr<Capsule>(guest::to_guest(h->body.get())), object + 0x40);
    guest::ref<uint32_t>(object + 0xb8) = 0;
    add_to_senses(senses(), h, 1, 0, 0, 0);
    if (h->commands) port::virtual_call<void>(h->commands.get(), 42);
    uint32_t* const shadow = make_shadow(0);
    shadow[1] = shadow[2] = h->model();
    h->cloth = {};
    port::virtual_call<void>(h, 74);
    if (CharacterEffects* const effects = effects_of(h)) effects->play_event("Create"_id, h->model(), nullptr, 0);
}
// Clothes are fitted while he stands as he was modelled.
void make_cloth(Hero* h) {
    const port::Temporary<Quaternion> straight, turned;
    original::identity(&*straight);
    *turned = *original::turn_of(h->model());
    const uint32_t model = h->model();
    original::refresh_bones(model, guest::ref<uint32_t>(model + 0x48));
    original::set_model_turn(h->model(), &*straight);
    original::update_places(h->model());
    const uint32_t shape = guest::ref<uint32_t>(original::model_of(h) + 0xc);
    if (!shape) return;
    const auto parts = [&] { return guest::ref<uint32_t>(shape + 0x54); };
    const uint32_t count = xmn::world::count_cloths(h->model(), parts());
    if (count) h->cloth = {original::make_array(count)};
    for (uint32_t i = 0; i < count; ++i) {
        void* const room = zge::operator_new(8);
        void* const cloth = room ? xmn::world::Cloth::construct(static_cast<world::Cloth*>(room)) : nullptr;
        struct Name { char text[256]; };
        const port::Temporary<Name> name;
        static constexpr char kName[] = "PMFigure_AutoCloth";
        std::memcpy(name->text, kName, sizeof kName);
        *std::to_chars(name->text + sizeof kName - 1, name->text + sizeof name->text, i).ptr = 0;
        xmn::world::Cloth::open(static_cast<world::Cloth*>(cloth), name->text, h->model(), parts());
        original::add_to_array(guest::to_guest(h->cloth.get()), cloth);
    }
    original::set_model_turn(h->model(), &*turned);
}
void respawn_at(Hero* h, uint32_t place, uint32_t reason) {
    if (const zge::ScenePoint* const at = zge::find_place("Spawn"_id, place ? place : h->start_place, 0)) h->respawn_with(&at->place, &at->turn, reason);
    else port::virtual_call<void>(h, 81, original::kOrigin, original::kIdentity, reason);
}
void respawn_near(Hero* h, uint32_t reason) {
    const StackObject<Vector> here;
    read_position(h, here.get());
    Entity* const nearest = static_cast<Entity*>(static_cast<void*>(world::nearest_player_spawn(reinterpret_cast<const world::Vec*>(here.get()), 0)));
    if (!nearest) return respawn_at(h, h->start_place, reason);
    const StackObject<Vector> there;
    read_position(nearest, there.get());
    const StackObject<Quaternion> turn;
    port::virtual_call<void>(nearest, 15, turn.get());
    h->respawn_with(there.get(), turn.get(), reason);
}

// ---- messages ------------------------------------------------------------------------------------------------------------------
Director* play_scene_of_message(Hero* h, const port::addr* arguments) {
    constexpr uint32_t kWhere = 0x58ce3;
    const uint32_t scene = original::name_field(arguments[1], "Director"_id), where = original::name_field(arguments[1], kWhere);
    const void* const definition = original::find_director(scene);
    if (!definition) return nullptr;
    Director* const d = new_free_director(definition);
    d->is_kept = 0;
    Entity* const at = where ? original::scene_object(where) : h;
    if (at) d->model = at->model();
    d->start();
    return d;
}
namespace {
void shoot_beams(Hero* h, uint32_t name) {         // the objects are a list: each one names the next
    struct Beam {
        uint32_t model;
        int32_t whole_0, whole_4;
        uint8_t first_flag, second_flag, third_flag, unknown_0f;
        float number_c, number_10, number_14;
    };
    for (; Entity* const o = name ? original::scene_object(name) : nullptr; ) {
        const auto data = [&] { return port::virtual_call<uint32_t>(o, 11); };
        const port::Temporary<Beam> b;
        b->model = h->model();
        b->whole_4 = zge::whole_property(data(), 4, 4);
        b->whole_0 = zge::whole_property(data(), 4, 0);
        b->first_flag = zge::flag_property(data(), 2, 8);
        b->second_flag = zge::flag_property(data(), 2, 9);
        b->third_flag = zge::flag_property(data(), 2, 10);
        b->number_c = float(zge::number_property(data(), 5, 0xc));
        b->number_10 = float(zge::number_property(data(), 5, 0x10));
        b->number_14 = float(zge::number_property(data(), 5, 0x14));
        original::shoot_beam(&*b);
        name = uint32_t(zge::whole_property(data(), 4, 0x18));
    }
}
}
uint32_t Hero::receive_message(uint32_t message, const port::addr* arguments) {
    constexpr uint32_t kDestroy = 0, kMessage2 = 2, kStep = 0x584a24, kStep2 = 0xf431a44, kBlow = 0x17b87a9, kWantsTargetPlace = 0x17b87cc, kIsHero = 0x17b87cd;
    constexpr uint32_t kStartTracer = 0x3ded1d4, kEndTracer = 0x7a3b074, kSwing = 0x55e4cfb, kFootfall = 0x8eb2e90, kHide = 0xabebc05, kShow = 0xb2987a5;
    constexpr uint32_t kStopAnimation = 0xa3e6495, kScene = 0xb13ccc2, kFallAsleep = 0xbf5d620, kBeams = 0xf4c3c04;
    auto* const step_voice = guest::ptr<Voice>(guest::to_guest(this) + 0xd78);
    switch (message) {
    case kDestroy:
        if (step_voice->state & 1) original::move_sound(step_voice, position(), 0, 0);
        return 1;
    case kMessage2: port::virtual_call<void>(this, 68); return 1;
    case kStep:
    case kStep2: {
        xmn::world::VoiceSlot::forget(guest::ptr<world::VoiceSlot>(guest::to_guest(step_voice)));
        const uint32_t surface = port::virtual_call<uint32_t>(this, 5);
        return original::play_step(arguments, position(), 0, surface, 0x84a2884, step_voice);
    }
    case kFootfall: {
        xmn::world::VoiceSlot::forget(guest::ptr<world::VoiceSlot>(guest::to_guest(step_voice)));
        const port::addr ground = guest::to_guest(mover.get()) + 0x2f0;
        const auto word = [&](uint32_t i) { return guest::ref<uint32_t>(ground + i * 4); };
        const uint32_t sound = word(1) ? xmn::world::material_of_ground(word(1), word(0)) : xmn::world::material_of_ground(word(3), word(2));
        const uint32_t surface = port::virtual_call<uint32_t>(this, 5);
        return original::play_footfall(arguments, position(), 0, surface, sound, step_voice);
    }
    case kBlow: {
        struct Hit { uint32_t unknown_00; float amount; uint8_t whole_4[0x28]; Vector direction; };
        const Hit& hit = guest::ref<Hit>(guest::to_guest(arguments));
        Blow& blow = guest::ref<Blow>(guest::to_guest(mover.get()) + 0x300);
        ++blow.count;
        blow.amount = float(x87(hit.amount) + blow.amount);
        blow.direction.x = float(x87(blow.direction.x) + hit.direction.x);
        blow.direction.y = float(x87(blow.direction.y) + hit.direction.y);
        blow.direction.z = float(x87(blow.direction.z) + hit.direction.z);
        commands->reset();
        port::virtual_call<void>(commands.get(), 45, 1u, 0xeu, 0u, 0u, 0u, 0u, 0u);
        port::virtual_call<void>(this, 54, hit.amount);
        return 1;
    }
    case kWantsTargetPlace: port::virtual_call<void>(this, 32, arguments); return 1;
    case kIsHero: guest::ref<uint32_t>(guest::to_guest(arguments)) = 1; return 1;
    case kStartTracer: {
        const uint32_t name = original::name_field(arguments[1], "TracerName"_id), object = original::name_field(arguments[1], 0x57a4a0a);
        if (!name || !object) return 1;
        const port::Temporary<TracerRequest> t;
        *t = {model(), name, object};
        if (original::scene_object(object)) start_tracer(&*t);
        return 1;
    }
    case kEndTracer:
        if (const uint32_t name = original::name_field(arguments[1], "TracerName"_id)) {
            const port::Temporary<TracerRequest> t;
            t->name = name;
            end_tracer(&*t);
        }
        return 1;
    case kSwing: {
        const uint32_t number = *original::field(arguments[1], 0x54674, 0), limb = limb_of_event(number);
        const auto reached = [&] { return limbs_that_wait >> (limb & 31) & 1; };
        hits[limb].count = 0;
        if (is_start_event(number)) {
            set_bit(&swinging_limbs, limb);
            set_bit(&limbs_that_wait, limb);
            return 1;
        }
        swinging_limbs &= ~(1u << (limb & 31));
        last_swing_missed = reached();
        if (last_swing_missed) blow_state.get()[6] = 0;
        limbs_that_wait &= ~(1u << (limb & 31));
        return 1;
    }
    case kHide:
    case kShow: {
        const uint32_t hides = message == kHide;
        xmn::zge::hide(guest::ptr<zge::SceneObject>(model()), hides);
        original::switch_effects_of(model(), hides);
        return 0;
    }
    case kStopAnimation: animation_done |= 2; return 1;
    case kScene: play_scene_of_message(this, arguments); return 1;
    case kFallAsleep: {
        const port::Temporary<uint32_t> state;
        *state = guest::to_guest(arguments);
        xmn::zge::time_of(guest::ptr<zge::SceneObject>(model()), reinterpret_cast<float*>(&*state));
        guest::ref<uint32_t>(guest::to_guest(this) + 0x4e8) = 1;
        guest::ref<uint32_t>(guest::to_guest(this) + 0x4ec) = *state;
        return 1;
    }
    case kBeams: {
        const uint32_t first = original::name_field(arguments[1], 0x585c36a);
        if (!original::scene_object(first)) return 0;
        shoot_beams(this, first);
        return 1;
    }
    case 0x3e68b24: case 0x49da794: case 0x49df1f4: case 0x5341474: case 0x8fc405c: case 0x98ba944: case 0x98bff24: case 0xbd25295: return 1;
    default: return 0;
    }
}
} // namespace xmn::heroes
