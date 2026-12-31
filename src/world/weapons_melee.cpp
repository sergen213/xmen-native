#include "zge/bodies.h"
#include "zge/animation_player.h"
#include "zge/scene.h"
#include "world/anim_object.h"
#include "world/ai_task.h"
#include "zge/physics_world.h"
#include "world/aiming.h"
#include "world/weapons_melee.h"
#include "world/task_runner.h"

namespace xmn::world {
namespace {
struct TouchedBodies {                                     // hkAllCdBodyPairCollector
    struct Pair { uint32_t unknown_0[2]; addr body; uint32_t unknown_c; };
    addr table;
    uint8_t stops, unknown_05[3];
    Ptr<Pair> pairs;
    int32_t count;
    uint32_t room;
    Pair first[16];
};
struct TouchedEntity : EntityEvent { uint32_t unknown_c; float place[3]; }; // xmenAIAttackCollisionEvent
static_assert(sizeof(TouchedEntity) == 0x1c);

// Multiplication as the processor does it four at a time: single precision after every step.
void multiply(Matrix* to, const Matrix& a, const Matrix& m) {
    const auto row = [&](Vec& t, const Vec& r) {
        for (uint32_t i = 0; i < 3; ++i) {
            const float x = r.x * (&m.right.x)[i], y = r.y * (&m.up.x)[i], z = r.z * (&m.forward.x)[i];
            const float xy = x + y;
            (&t.x)[i] = xy + z;
        }
    };
    row(to->right, a.right);
    row(to->up, a.up);
    row(to->forward, a.forward);
    for (uint32_t i = 0; i < 3; ++i) {
        const float x = a.position.x * (&m.right.x)[i], y = a.position.y * (&m.up.x)[i], z = a.position.z * (&m.forward.x)[i];
        float sum = (&m.position.x)[i] + x;
        sum = sum + y;
        (&to->position.x)[i] = sum + z;
    }
}
void identity(Matrix* m) { *m = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 0}}; }
void drop_reference(addr object) {                         // hkReferencedObject
    if (!guest::ref<uint16_t>(object + 4)) return;
    if (!--guest::ref<uint16_t>(object + 6)) port::virtual_call<void>(guest::ptr(object), 0, 1);
}
template <class W> void prepare(W* w, addr table, addr listener, WeaponSounds* sounds) {
    w->touches_all = w->shown = 1;
    w->marks = 0;
    w->owner = {};
    w->begin_time = w->end_time = 0;
    w->table = table;
    w->listener.table = listener;
    construct_sound(&w->sound);
    w->on = 0;
    identity(&w->offset);
    w->offset.position.w = 1;
    w->sounds = to_ptr(sounds);
}
template <class W> W* destroy(W* w, uint32_t free, addr table, addr listener) {
    w->table = table;
    w->listener.table = listener;
    destruct_sound(&w->sound);
    w->listener.table = original::kPlainListenerTable;
    if (free & 1) zge::operator_delete(w);
    return w;
}
// A capsule between two points, as something in the physics world that only notices what it touches.
template <class W> void make_phantom(W* w, AIEntity* owner, const Vec& from, const Vec& to) {
    Local<Vec> a, b;
    *a = from;
    *b = to;
    Local<Transform> at;
    identity(&at->matrix);
    const addr shape_memory = original::allocate_physics_block(0x30, 0x24);
    guest::ref<uint16_t>(shape_memory + 4) = 0x30;
    const addr shape = original::construct_capsule(shape_memory, &*a, &*b, w->radius);
    const addr memory = original::allocate_physics_block(0x130, 0x2e);
    guest::ref<uint16_t>(memory + 4) = 0x130;
    w->phantom = original::construct_phantom(memory, shape, &*at, owner->collision_group << 16 | 0xe);
    original::add_phantom_listener(w->phantom, &w->listener);
    w->world = guest::to_guest(zge::physics_world());
    original::add_phantom(w->world, w->phantom);
    w->in_world = 1;
    drop_reference(shape);
}
template <class W> void strike_with(W* w, uint32_t on, float time) {
    if (!w->shown) return;
    if (uint8_t(on)) {
        w->marks |= Begins;
        w->begin_time = time;
        w->on = uint8_t(on);
        w->last_hit = 0;
    } else {
        w->marks |= Ends;
        w->end_time = time;
    }
    switch_sound(&w->sound, w->sounds.get(), w->owner.get(), on);
}
struct Pose { Vec place, turn; };
template <class W> void place_phantom(W* w, const Vec& place, const Vec* turn) {
    Local<Transform> at;
    original::set_physics_rotation(&*at, turn);
    at->matrix.position = place;
    original::move_phantom(w->phantom, &*at);
}
template <class W> void hit_what_it_touches(W* w, const Vec& place) {
    Local<TouchedBodies> touched;
    touched->table = original::kPairCollectorTable;
    touched->pairs = to_ptr(touched->first);
    touched->room = kForeignMemory | 16;
    port::virtual_call<void>(guest::ptr(w->phantom), 14, &*touched);
    const int32_t count = touched->count;
    for (int32_t i = 0; i < count; ++i) {
        void* const entity = entity_of_place(touched->pairs.get()[i].body);
        if (!entity || guest::to_guest(entity) == w->last_hit) continue;
        if constexpr (std::is_same_v<W, MeleeWeapon>) port::virtual_call<void>(w, 10, entity);
        Local<TouchedEntity> event;
        event->table = original::kAttackCollisionTable;
        event->other = {guest::to_guest(entity)};
        event->place[0] = place.x;
        event->place[1] = place.y;
        event->place[2] = place.z;
        runner_event(w->owner->tasks.get(), w->owner.get(), &*event);
        w->last_hit = guest::to_guest(entity);
        end_event(reinterpret_cast<Event*>(&*event));
    }
    if (!(touched->room & kForeignMemory)) original::release_physics(touched->pairs.value, (touched->room & 0x3fffffff) * sizeof(TouchedBodies::Pair));
}
// Moves the phantom to where the weapon is now. During an attack it goes in parts, from the time of the first mark until that of the last.
template <class W> void sweep(W* w, const Pose& now, float dt) {
    float begin = 0, end = 1;
    if (w->marks & Begins) {
        w->marks &= ~Begins;
        begin = (w->begin_time - x87(w->owner->animation_time)) / dt;
    }
    if (w->marks & Ends) end = (w->end_time - x87(w->owner->animation_time)) / dt;
    if (!w->on) return place_phantom(w, now.place, &now.turn);

    Local<Vec> old_place, old_turn, turn;
    *old_place = original::transform_of_phantom(w->phantom).position;
    original::physics_rotation_of(&*old_turn, &original::transform_of_phantom(w->phantom));
    const uint32_t parts = parts_of_way(original::shape_of(w->phantom), &*old_place, &now.place, &*old_turn, &now.turn);
    const float all = float(parts);
    const uint32_t first = uint32_t(int32_t(float(x87(parts) * begin)));
    const uint32_t last = std::min(uint32_t(int32_t(float(x87(all) * end + 1))), parts);
    for (uint32_t i = first; i < last; ++i) {
        const float part = x87(i + 1) / all, rest = 1 - part;
        original::physics_rotation_between(&*turn, &*old_turn, &now.turn, part);
        original::normalize_rotation(&*turn);
        Vec place;
        for (uint32_t k = 0; k < 4; ++k) {
            const float a = part * (&now.place.x)[k], b = rest * (&old_place->x)[k];
            place[k] = b + a;
        }
        place_phantom(w, place, &*turn);
        hit_what_it_touches(w, now.place);
    }
    if (last < parts - 1) place_phantom(w, now.place, &now.turn);
}
template <class W> void end_update(W* w) {
    if (!(w->marks & Ends)) return;
    w->marks &= ~Ends;
    w->on = 0;
}
void go_on_with_sound(SoundSource* s, WeaponSounds* sounds, float dt, const Vec* where) {
    if (s->flags & 1) world::update_sound(s, sounds->shot + 4, dt, where, 0);
    s->since = dt + x87(s->since);
}
bool refuses(const TouchEvent* e, bool also) {
    void* const entity = entity_of_place(e->body);
    return entity && also && original::cast<AIEntity>(entity, original::kCharacterType);
}
template <class W> W* owner_of(TouchListener* l) { return reinterpret_cast<W*>(reinterpret_cast<uint8_t*>(l) - offsetof(W, listener)); }
}

// ---- both
void set_touches_all(MeleeWeapon* w, uint32_t on) { w->touches_all = on; }
void strike(MeleeWeapon* w, uint32_t on, float time) { strike_with(w, on, time); }
void strike(PhantomMeleeWeapon* w, uint32_t on, float time) { strike_with(w, on, time); }
// More for a long way and a long capsule, fewer for a thick one.
uint32_t parts_of_way(addr shape, const Vec* from, const Vec* to, const Vec*, const Vec*) {
    const auto distance = [](const Vec& a, const Vec& b) {
        const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
        const float xx = x * x, yy = y * y, zz = z * z;
        const float xy = yy + xx;
        return __builtin_sqrtf(zz + xy);
    };
    const float way = distance(*to, *from);
    if (port::virtual_call<int>(guest::ptr(shape), 2) != 8) return original::most_parts(); // no capsule
    const float length = distance(guest::ref<Vec>(shape + 0x10), guest::ref<Vec>(shape + 0x20));
    const x87 thick = guest::ref<float>(shape + 0xc) + x87(0.00999999978f);
    const uint32_t parts = uint32_t(int32_t(float((x87(length) + way) / (thick + thick) * original::parts_factor()))) + 1;
    return std::min(parts, original::most_parts());
}
void refuse_touch(TouchListener* l, TouchEvent* e) { if (refuses(e, !owner_of<MeleeWeapon>(l)->touches_all)) e->refused = 1; }
void refuse_phantom_touch(TouchListener* l, TouchEvent* e) {
    const auto* const w = owner_of<PhantomMeleeWeapon>(l);
    if (refuses(e, !w->touches_all && reinterpret_cast<const WeaponProperties*>(w->sounds.get())->allows_filter)) e->refused = 1;
}

// ---- weapon in a hand
MeleeWeapon* construct_melee(MeleeWeapon* w, uint32_t figure, uint32_t second_name, uint32_t bone, WeaponSounds* sounds) {
    prepare(w, original::kMeleeTable, original::kMeleeListenerTable, sounds);
    w->figure_name = figure;
    w->second_name = second_name;
    w->bone_name = bone;
    w->figure = 0;
    w->phantom = 0;
    w->radius = w->height = 0;
    return w;
}
MeleeWeapon* destroy_melee(MeleeWeapon* w, uint32_t free) { return destroy(w, free, original::kMeleeTable, original::kMeleeListenerTable); }
MeleeWeapon* destroy_melee_listener(TouchListener* l, uint32_t free) { return destroy_melee(owner_of<MeleeWeapon>(l), free); }
void attach_melee(MeleeWeapon* w, AIEntity* owner) {
    w->owner = to_ptr(owner);
    const addr bone = original::find_bone(original::skeleton_of(owner->model()), w->bone_name);
    if (!bone) return;
    w->figure = original::copy_figure(original::find_figure(w->figure_name, 0, 0), 1);
    w->instance = mesh_of_model(guest::ptr<zge::SceneObject>(w->figure));
    xmn::zge::hide(guest::ptr<zge::SceneObject>(w->figure), 1);
    xmn::zge::set_in_world(guest::ptr<zge::GraphicObject>(w->instance), 0, 1);
    original::attach_figure(w->figure, owner->model(), bone);
    original::move_figure(w->figure, &original::nowhere());
    Local<Vec> turn;
    original::rotation_of(&*turn, original::figure_rotation());
    original::turn_figure(w->figure, &*turn);
    make_phantom(w, owner, {0, 0, 0, 0}, {0, 0, w->height, 0});
}
void leave_world(MeleeWeapon* w) {
    if (!w->phantom || !w->in_world) return;
    original::remove_phantom(guest::to_guest(zge::physics_world()), w->phantom);
    w->in_world = 0;
}
void detach_melee(MeleeWeapon* w) {
    if (!w->figure) return;
    xmn::zge::stop_animations(guest::ptr<zge::SceneObject>(w->figure));
    if (w->phantom) {
        if (w->in_world) original::remove_phantom(w->world, w->phantom);
        drop_reference(w->phantom);
        w->phantom = 0;
    }
    xmn::zge::destroy_tree(guest::ptr<zge::SceneObject>(w->figure), 0xffff);
    w->figure = 0;
}
void animate_melee(MeleeWeapon* w, uint32_t name, uint32_t blend, uint32_t flags, uint32_t, uint32_t) {
    if (w->figure) original::play_animation(w->figure, name, blend, flags, 0, 0);
}
void show_melee_figure(MeleeWeapon* w, uint32_t on) { if (w->figure) xmn::zge::hide(guest::ptr<zge::SceneObject>(w->figure), on); }
void update_melee(MeleeWeapon* w, float dt) {
    if (w->figure && w->in_world) {
        Local<Matrix> at;
        multiply(&*at, w->offset, guest::ref<Matrix>(w->instance + 0x60));
        Local<Pose> now;
        now->place = {at->position.x, at->position.y, at->position.z, 0};
        original::rotation_of(&now->turn, &*at);
        original::normalize_rotation(&now->turn);
        sweep(w, *now, dt);
        if (w->sounds->shot) go_on_with_sound(&w->sound, w->sounds.get(), dt, world::voice_place(w->owner.get(), w->owner->voice_bone));
    }
    end_update(w);
}
void collect_melee_bodies(MeleeWeapon* w, Array<addr>* to) {
    if (!w->figure) return;
    if (w->phantom && w->in_world) to->push_back(original::shape_place_of(w->phantom));
    if (const addr body = w->instance ? original::body_of_instance(w->instance) : 0) to->push_back(original::shape_place_of(body));
}

// ---- bone
PhantomMeleeWeapon* construct_phantom_melee(PhantomMeleeWeapon* w, uint32_t bone, WeaponSounds* sounds) {
    prepare(w, original::kPhantomMeleeTable, original::kPhantomMeleeListenerTable, sounds); // leaves `phantom` as it is
    w->bone_name = bone;
    w->radius = w->height = 0;
    w->attached = w->in_world = w->looks_from = 0;
    return w;
}
PhantomMeleeWeapon* destroy_phantom_melee(PhantomMeleeWeapon* w, uint32_t free) {
    return destroy(w, free, original::kPhantomMeleeTable, original::kPhantomMeleeListenerTable);
}
PhantomMeleeWeapon* destroy_phantom_melee_listener(TouchListener* l, uint32_t free) { return destroy_phantom_melee(owner_of<PhantomMeleeWeapon>(l), free); }
void attach_phantom_melee(PhantomMeleeWeapon* w, AIEntity* owner) {
    w->owner = to_ptr(owner);
    w->skeleton = original::skeleton_of(owner->model());
    w->bone = original::find_bone(w->skeleton, w->bone_name);
    if (!w->bone) return;
    owner->call<Vec*>(13);
    Local<Vec> unused;
    owner->rotation(&*unused);
    make_phantom(w, owner, {float(w->height * x87(-0.5f)), 0, 0, 0}, {float(w->height * x87(0.5f)), 0, 0, 0});
    w->attached = 1;
}
void leave_world(PhantomMeleeWeapon* w) {
    if (!w->phantom || !w->attached || !w->in_world) return;
    original::remove_phantom(guest::to_guest(zge::physics_world()), w->phantom);
    w->in_world = 0;
    switch_sound(&w->sound, w->sounds.get(), w->owner.get(), 0);
}
void detach_phantom_melee(PhantomMeleeWeapon* w) {
    if (w->bone) {
        if (w->in_world) {
            original::remove_phantom(w->world, w->phantom);
            w->in_world = 0;
        }
        if (w->phantom) port::virtual_call<void>(guest::ptr(w->phantom), 0, 1);
        w->phantom = 0;
    }
    w->attached = 0;
}
void update_phantom_melee(PhantomMeleeWeapon* w, float dt) {
    if (w->bone && w->attached && w->in_world) {
        Local<Vec> bone_place, turn;
        Local<Matrix> at;
        Local<Pose> now;
        original::bone_place(w->skeleton, w->bone, &original::nowhere(), &*bone_place, 0);
        now->place = {bone_place->x, bone_place->y, bone_place->z, 0};
        if (w->looks_from) {
            const Vec& from = original::matrix_of_child(original::find_child(w->owner->model(), w->looks_from))->position;
            Local<Vec> away;
            *away = {-float(from.x - x87(bone_place->x)), float(-(from.y - x87(bone_place->y))), float(-(from.z - x87(bone_place->z))), 0};
            original::matrix_away(&*at, &*away);
        } else {
            Local<Matrix> bone;
            original::bone_matrix(w->skeleton, w->bone, &*bone, 0);
            multiply(&*at, w->offset, *bone);
            now->place = {at->position.x, at->position.y, at->position.z, 0};
        }
        original::rotation_of(&*turn, &*at);
        const float squared = turn->x * x87(turn->x) + turn->w * x87(turn->w) + turn->z * x87(turn->z) + turn->y * x87(turn->y);
        const x87 part = 1 / root(absolute(squared));
        now->turn = {float(turn->x * part), float(turn->y * part), float(turn->z * part), float(turn->w * part)};
        sweep(w, *now, dt);
        if (w->sounds->shot) go_on_with_sound(&w->sound, w->sounds.get(), dt, &*bone_place);
    }
    end_update(w);
}
void collect_phantom_melee_body(PhantomMeleeWeapon* w, Array<addr>* to) { if (w->phantom && w->in_world) to->push_back(original::shape_place_of(w->phantom)); }
void enter_world(MeleeWeapon* w) {
    if (!w->phantom || w->in_world) return;
    original::add_phantom(guest::to_guest(zge::physics_world()), w->phantom);
    w->in_world = 1;
}
void set_shown(MeleeWeapon* w, uint32_t on) {
    if (on == w->shown) return;
    w->shown = on;
    if (w->figure) xmn::zge::hide(guest::ptr<zge::SceneObject>(w->figure), on);
    port::virtual_call<void>(w, on ? 6 : 7);
}
void enter_world(PhantomMeleeWeapon* w) {
    if (!w->phantom || !w->attached || w->in_world) return;
    original::add_phantom(guest::to_guest(zge::physics_world()), w->phantom);
    w->in_world = 1;
    const addr set = w->sounds->shot;
    if (!set) return;
    const Vec* const where = world::voice_place(w->owner.get(), w->owner->voice_bone);
    const addr sound = set + 4;
    // Not again while the one before is younger than that sound allows.
    if (std::bit_cast<uint32_t>(w->sound.since) != std::bit_cast<uint32_t>(-1.0f) && !(w->sound.since >= guest::ref<float>(sound + 0x34))) return;
    original::start_sound(&w->sound, sound, 1, where, 0, 1, 1, 0, 0, 0, 0, 1, 0);
    w->sound.flags |= 1;
    w->sound.since = 0;
}
} // namespace xmn::world
