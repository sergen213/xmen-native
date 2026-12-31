#include "movement/proxy.h"
#include "zge/animation_player.h"
#include "zge/scene.h"
#include "world/figures.h"
#include "zge/physics_world.h"
#include "zge/shape_phantom.h"
#include "world/character_proxy.h"
#include "world/storm.h"
#include "world/aiming.h"
#include "world/geometry.h"
#include "world/original.h"
#include "world/places.h"
#include "world/movement_tools.h"
#include "zge/animation.h"
#include "world/sights.h"
#include "world/target.h"
#include "zge/bodies.h"
#include "zge/math.h"
#include "zge/text.h"

namespace xmn::world {
using zge::name_hash;
namespace {
namespace old = original;
constexpr float kFarAway = 1e6f, kArrived = 0.6f;
Storm* outer(addr inside, uint32_t offset) { return guest::ptr<Storm>(inside - offset); }
void set_tables(Storm* s) {
    s->table = old::kStormTable;
    s->damage_interface = old::kStormDamageTable;
    s->watcher = old::kStormWatcherTable;
    s->blip.table = old::kStormBlipTable;
}
void copy(Vec& to, const Vec* from) { if (from) to.x = from->x, to.y = from->y, to.z = from->z; }
void place_of_bone(AnimObject* o, uint32_t bone, Vec* to) {
    const addr skeleton = old::skeleton_of(o->model());
    old::bone_place(skeleton, old::find_bone(skeleton, bone), &old::nowhere(), to, 0);
}
void* friend_of(Storm* s) { return s->target ? guest::ptr(s->target) : old::player_character(0); }
void find_goal(Storm* s, const Vec& near) {
    float best = kFarAway;
    for (CoverNode* n = flying_places(ai_places())->get(); n; n = n->next.get()) {
        const Vec& at = n->place->position;
        const x87 x = at.x - x87(near.x), y = at.y - x87(near.y), z = at.z - x87(near.z);
        const x87 distance = z * z + y * y + x * x;
        if (!(distance < best)) continue;
        best = distance;
        s->goal = to_ptr(n);
    }
}
float direction_to(const Vec& at, const Vec& from, Vec& way) { // how far it is
    for (uint32_t i = 0; i < 3; ++i) way[i] = const_cast<Vec&>(at)[i] - x87(const_cast<Vec&>(from)[i]);
    const float length = root((at.z - x87(from.z)) * way.z + x87(way.x) * way.x + x87(way.y) * way.y);
    if (absolute(length) < 1e-5f) {
        const Vec& ahead = old::straight_ahead();
        way.x = ahead.x, way.y = ahead.y, way.z = ahead.z;
    } else {
        const x87 factor = 1 / x87(length);
        for (uint32_t i = 0; i < 3; ++i) way[i] = way[i] * factor;
    }
    return length;
}
// Between her view, laid flat, and this direction. Leaves the flat matrix in `axes`.
x87 angle_to(Matrix* axes, const Vec& way) {
    level_basis(axes, &axes->forward);
    const Vec& ahead = axes->forward;
    return int16_t(zge::angle_of_cosine(float(ahead.z * x87(way.z) + ahead.x * x87(way.x) + ahead.y * x87(way.y)))) * x87(kDegreesPerStep);
}
void go_on(Storm::Does next) {
    old::storm_does() = next;
    old::storm_time() = 0;
    old::storm_is_animated() = 0;
}
int fly_there(Storm* s, const Vec& here, const Vec& way, float room, float dt) {
    if (dt == 0) return 1;
    x87 step = dt * x87(8);
    if (room < step) step = room;
    Local<Vec> to;
    to->y = way.y * step;
    to->z = way.z * step;
    to->x = way.x * step + here.x;
    to->y = to->y + x87(here.y);
    to->z = to->z + x87(here.z);
    Storm::set_place(s, &*to);
    return 1;
}
void look_for_work(Storm* s, const Vec& here, float dt) {
    Local<Vec> there;
    Vec way;
    old::middle_of(friend_of(s), &*there);
    find_goal(s, *there);
    float room = direction_to(s->goal->place->position, here, way);
    if (room < 1.20000005f) {                              // she is there: looks at her friend
        if (!s->target) return;
        old::middle_of(guest::ptr(s->target), &*there);
        way.x = there->x - x87(here.x);
        way.z = there->z - x87(here.z);
        const float length = root((there->z - x87(here.z)) * way.z + x87(way.x) * way.x);
        if (absolute(length) < 1e-5f) {
            const Vec& ahead = old::straight_ahead();
            way.x = ahead.x, way.y = ahead.y, way.z = ahead.z;
        } else {
            const x87 factor = 1 / x87(length);
            way.x = way.x * factor;
            way.y = 0 * factor;
            way.z = way.z * factor;
        }
        room = length;
    }
    if (!(old::storm_time() > 0.5f)) return;
    Local<Matrix> axes;
    s->call<int>(Storm::GetAxes, &*axes);
    const x87 off = angle_to(&*axes, way);
    const float angle = off;
    if (!(off < 14)) {
        float turn = dt * x87(70);
        if (const x87 most = angle * x87(0.400000006f); turn > most) turn = most;
        s->call<int>(Storm::GetAxes, &*axes);
        auto* const m = reinterpret_cast<zge::Matrix*>(&*axes);
        zge::turn_axes_y(m, m, int16_t(int32_t(float(turn * x87(kStepsPerDegree)))));
        Storm::set_axes(s, &*axes);
        if (!(angle_to(&*axes, way) > angle)) return;      // it was the wrong way round: enough
        if (!(angle < 30) || !(room > kArrived)) return;
    } else {
        if (!(old::storm_time() > 2) || !(room > kArrived)) return;
        if (void* const target = guest::ptr(s->target); target && target != old::player_character(0)) old::strike_lightning(old::storm_beam(), s, dt, target);
    }
    go_on(Storm::Flies);
}
}
void storm_gathers() { go_on(Storm::Gathers); }
void storm_strikes() { go_on(Storm::Strikes); }
void storm_has_struck() { old::storm_does() = Storm::HasStruck; }

Storm* Storm::construct(Storm* s, const char* name, const void* source) {
    construct_anim_object(s, name, source);
    s->damage_interface = old::kNoStormDamageTable;
    s->watcher = old::kNoTargetWatcherTable;
    old::join_targets(&s->watcher);
    s->blip.table = old::kNoBlipTable;
    s->blip.is_visible = 1;
    port::Temporary<addr> mark;
    *mark = guest::to_guest(&s->blip);
    add_radar_mark(old::radar(), &*mark);
    set_tables(s);
    HealthPools::construct(&s->pools, guest::to_guest(&s->damage_interface));
    s->phantom = s->proxy = s->target = 0;
    s->time_b = 0;
    s->first_place = {};
    s->first_axes = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
    create_body(s);
    s->library = xmn::zge::open_library(text::kStormAnimations);
    reset(s);
    if (const addr definition = old::find_effect(name_hash(0, "Storm_aura"))) {
        const addr memory = old::effect_memory(0xb0);
        const addr aura = memory ? old::construct_effect(memory, definition, 1) : 0;
        guest::ref<uint32_t>(aura + 0x3c) = 1;
        guest::ref<addr>(aura + 0x94) = guest::to_guest(s->entity()->get_scene_object());
        port::virtual_call<void>(guest::ptr(aura), 3, 0);
    }
    add_member(target_manager(), s, 1, 0, 0, 0);
    s->goal = {};
    return s;
}
Storm* Storm::create(const char* name, const void* source) {
    Storm* const s = guest::ptr<Storm>(old::allocate(sizeof(Storm)));
    return s ? construct(s, name, source) : nullptr;
}
void Storm::destruct(Storm* s) {
    set_tables(s);
    if (s->library) {
        xmn::zge::close_library(s->library);
        s->library = 0;
    }
    remove_body(s);
    HealthPools::destruct(&s->pools);
    s->blip.table = old::kNoBlipTable;
    port::Temporary<addr> mark;
    *mark = guest::to_guest(&s->blip);
    remove_radar_mark(old::radar(), &*mark);
    s->watcher = old::kNoTargetWatcherTable;
    old::leave_targets(&s->watcher);
    destruct_anim_object(s);
}
Storm* Storm::destroy(Storm* s, uint32_t with_memory) {
    destruct(s);
    if (with_memory & 1) zge::operator_delete(s);
    return s;
}
uint32_t Storm::type(Storm*) { return old::storm_type(); }
int Storm::message(Storm* s, uint32_t name, void* data) {
    constexpr uint32_t kIsFriend = 0x17b87cd, kHeroReturns = 0x7282044, kForAll = 0x59c6ea4;
    switch (name) {
    case 0: s->call<void>(25, *static_cast<const float*>(data)); return 1;
    case 2: s->call<void>(44); return 1;
    case kIsFriend: *static_cast<uint32_t*>(data) = 1; return 1;
    case name_hash(0, "IGC_Enable"): old::switch_effects_of(s->model(), 1); return object_message(s, name, data);
    case name_hash(0, "IGC_disable"): old::switch_effects_of(s->model(), 0); return object_message(s, name, data);
    case kForAll: return object_message(s, name, data);
    case kHeroReturns: s->call<void>(Reset); return 1;
    case name_hash(0, "AttackTransformer"): s->target = old::find_named(old::named_objects(), guest::to_guest(data)); return 0;
    default: return 0;
    }
}
void Storm::enter(Storm* s, uint32_t level, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e, uint32_t f) {
    const uint32_t states[] = {a, b, c, d, e, f};
    for (uint32_t i = 0; level < kLevels; ++level, ++i) {
        s->states[level] = states[i];
        s->times[level] = 0;
        std::memset(s->data[level], 0, sizeof s->data[level]);
    }
}
int Storm::change_state(Storm* s, uint32_t level, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e, uint32_t f) {
    enter(s, level, a, b, c, d, e, f);
    return 1;
}
void Storm::count_times(Storm* s, float dt) { for (float& time : s->times) time = dt + x87(time); }
void Storm::reset(Storm* s) {
    std::memset(s->states, 0, sizeof s->states);
    std::memset(s->times, 0, sizeof s->times);
    std::memset(s->data, 0, sizeof s->data);
    s->health = 30;
    set_place(s, &s->first_place);
    auto* const axes = reinterpret_cast<zge::Matrix*>(&s->first_axes);
    zge::turn_axes_y(axes, axes, -0x8000);
    Local<Vec> rotation;
    old::rotation_of(&*rotation, &s->first_axes);
    set_rotation(s, &*rotation);
    s->cleared_170[0] = 0;
    old::storm_is_animated() = 0;
    old::storm_does() = Stands;
    old::storm_time() = 1;
    old::storm_unknown() = 0;
}
int Storm::start(Storm* s, float) {
    s->target = guest::to_guest(old::player_character(0));
    s->call<void>(PlayAnimation, old::find_animation(name_hash(0, "storm.idle")), 0.150000006f, 1, 0, 0);
    s->call<int>(ChangeState, 0, 2, 0, 0, 0, 0, 0);
    return 0;
}
int Storm::fly(Storm* s, float dt) {
    if (old::storm_does() == HasStruck && s->target) {
        s->target = guest::to_guest(old::player_character(0));
        old::storm_does() = Stands;
        old::storm_is_animated() = 0;
        old::storm_time() = dt;
    } else old::storm_time() = old::storm_time() + x87(dt);
    float room = 100;
    Vec here, way;
    copy(here, s->call<const Vec*>(Place));
    bool begins = false;
    if (s->goal) {
        room = direction_to(s->goal->place->position, here, way);
        if (room <= kArrived && old::storm_does() == Flies) {
            old::storm_time() = 0;
            Vec there;
            copy(there, port::virtual_call<const Vec*>(friend_of(s), Place));
            find_goal(s, there);
            old::storm_does() = Stands;
            begins = true;
        }
    }
    if (begins || !old::storm_is_animated()) {
        static constexpr uint32_t kAnimations[] = {name_hash(0, "storm.fly"), name_hash(0, "storm.idle"), name_hash(0, "storm.gather"), name_hash(0, "storm.strike")};
        const uint32_t does = old::storm_does();
        old::storm_is_animated() = 1;
        void* const animation = does < 4 ? old::find_animation(kAnimations[does]) : nullptr;
        s->call<void>(PlayAnimation, animation, 0.150000006f, 1, 0, 0);
    }
    switch (old::storm_does()) {
    case Flies: return fly_there(s, here, way, room, dt);
    case Stands: look_for_work(s, here, dt); break;
    case Strikes: if (old::storm_time() > 1.45000005f) go_on(Stands); break;
    default: break;
    }
    return 1;
}
void Storm::update(Storm* s, float dt) {
    if (s->sound.first.flags & 1 || s->sound.second.flags & 1) {
        const Vec* const where = voice_place(s, s->voice_bone);
        if (s->sound.sound) update_sound(&s->sound, s->sound.sound, dt, where, 0);
    }
    s->voice_moved = 1;
    count_times(s, dt);
    s->time_b = dt + x87(s->time_b);
    s->time_a = dt + x87(s->time_a);
    while (!s->call<int>(s->states[0] ? Update : Start, dt)) {}
}
// Turns her as the bone of her animation has turned. The places of the bone are read when it begins again, and then used by nothing.
void Storm::turn_with_animation(Storm* s, uint32_t, uint32_t, uint32_t, float time) {
    Local<Matrix> axes;
    s->call<int>(GetAxes, &*axes);
    old::start_of_animation(s->model(), &s->animation_start);
    auto* const tracks = reinterpret_cast<zge::BoneTracks*>(&s->turns);
    if (time < s->animation_time) {                        // it begins again
        if (!(x87(time) - s->animation_start > x87(1e-5f))) {
            s->turn_of_bone_then = {0, 0, 0, 1};
            s->place_of_bone_then = {};
        } else {
            if (s->turns) zge::sample_turn(tracks, 0, reinterpret_cast<zge::Quaternion*>(&s->turn_of_bone_then));
            if (s->places) zge::sample_place(tracks, 0, reinterpret_cast<zge::Vector*>(&s->place_of_bone_then));
        }
    }
    if (s->turns) {
        Local<Vec> sample;
        zge::sample_turn(tracks, float(x87(time) - s->animation_start), reinterpret_cast<zge::Quaternion*>(&*sample));
        if (s->turn_is_there) {
            Local<Vec> before, change, now;
            zge::invert(reinterpret_cast<zge::Quaternion*>(&*before), reinterpret_cast<const zge::Quaternion*>(&s->turn_of_bone_then));
            old::multiply_rotations(&*change, &*before, &*sample);
            s->turn_of_bone_then = *sample;
            old::rotation_of(&*now, &*axes);
            old::multiply_rotations(&*now, &*now, &*change);
            moves::set_axes_of_rotation(*axes, *now);
        }
    }
    s->animation_time = time;
    Local<Vec> rotation;
    old::rotation_of(&*rotation, &*axes);
    set_rotation(s, &*rotation);
}
void Storm::create_body(Storm* s) {
    const addr world = guest::to_guest(zge::physics_world());
    Vec here;
    copy(here, s->call<const Vec*>(Place));
    Local<Vec> top, bottom;
    top->y = -0.5f;
    bottom->y = -1.20000005f;
    const addr shape = old::construct_capsule(old::allocate_counted(0x30, 0x24), &*top, &*bottom, 0.5f);
    Local<Matrix> at;
    at->right.x = at->up.y = at->forward.z = 1;
    s->phantom = guest::to_guest(guest::ptr<zge::EntityShapePhantom>(old::allocate_counted(zge::EntityShapePhantom::kBytes, zge::original::kPhantoms))
                                     ->create(reinterpret_cast<zge::Entity*>(s), guest::ptr<zge::Shape>(shape), reinterpret_cast<const zge::Matrix*>(&*at), 5)); // not the one that reports contacts
    old::remove_user(shape);
    old::add_phantom(world, s->phantom);
    Local<old::ProxyInfo> info;
    movement::set_defaults(reinterpret_cast<movement::ProxyInfo*>(&*info));
    info->position = {here.x, here.y, here.z, 0};
    info->phantom = s->phantom;
    info->unknown_50 = std::bit_cast<uint32_t>(0.5f);
    info->unknown_44 = info->unknown_40 = 0;
    info->up = {0, -1, 0, 0};
    info->most_planes = 16;
    s->proxy = guest::to_guest(CharacterProxy::construct(guest::ptr<CharacterProxy>(old::allocate_counted(0x100, 0x31)), &*info, reinterpret_cast<SceneEntity*>(s)));
    const Vec& offset = old::nowhere();
    old::shape_offset_of_proxy(s->proxy) = {offset.x, offset.y, offset.z, 0};
}
void Storm::remove_body(Storm* s) {
    const addr world = guest::to_guest(zge::physics_world());
    if (s->proxy) {
        old::remove_user(s->proxy);
        s->proxy = 0;
    }
    if (s->phantom) {
        old::remove_phantom(world, s->phantom);
        old::remove_user(s->phantom);
        s->phantom = 0;
    }
}
void Storm::set_place(Storm* s, const Vec* place) {
    if (s->proxy) {
        const Vec& offset = old::shape_offset_of_proxy(s->proxy);
        Local<Vec> to;
        *to = {place->x + offset.x, place->y + offset.y, place->z + offset.z, 0 + offset.w};
        old::set_place_of_body(s->proxy, &*to);
    }
    s->call<void>(SetPlace, place);
}
void Storm::set_rotation(Storm* s, const Vec* q) {
    if (s->phantom) {
        Local<Matrix> m, transform;
        axes_of(&*m, *q);
        copy(m->position, s->call<const Vec*>(Place));
        zge::copy_axes_flat(&*transform, &*m);
        old::set_phantom_transform(s->phantom, &*transform);
    }
    s->call<void>(SetRotation, q);
}
void Storm::set_axes(Storm* s, const Matrix* axes) {
    Local<Vec> rotation;
    old::rotation_of(&*rotation, axes);
    set_rotation(s, &*rotation);
}
void Storm::set_first_axes(Storm* s, const Matrix* axes) { s->first_axes = *axes; }
void Storm::pelvis_place(AnimObject* o, Vec* to) { place_of_bone(o, name_hash(0, "Pelvis"), to); }
void Storm::foot_place(AnimObject* o, Vec* to) { place_of_bone(o, name_hash(0, "Foot_R"), to); }
uint32_t Storm::is_busy(addr inside) { return outer(inside, offsetof(Storm, damage_interface))->states[0] == 3; }
x87 Storm::points_now(addr inside, uint32_t) { return outer(inside, offsetof(Storm, damage_interface))->health; }
x87 Storm::most_points(addr, uint32_t) { return 30; }
uint32_t Storm::may_be_aimed_at(addr inside) { return port::virtual_call<int>(guest::ptr(inside - 4), 5) == 0; }
void Storm::radar_place(addr inside, float* to) {
    const Vec* const place = outer(inside, offsetof(Storm, blip))->call<const Vec*>(Place);
    if (place) to[0] = place->x, to[1] = place->y, to[2] = place->z;
}

// ---- where she appears
StormSpawn* StormSpawn::create(const char* name, const void* source) {
    StormSpawn* const s = guest::ptr<StormSpawn>(old::allocate(sizeof(StormSpawn)));
    if (!s) return nullptr;
    old::construct_entity(s, name, source);
    s->table = old::kStormSpawnTable;
    s->waits = 1;
    return s;
}
uint32_t StormSpawn::type(StormSpawn*) { return old::storm_spawn_type(); }
int StormSpawn::message(StormSpawn* s, uint32_t name, void* data) {
    constexpr uint32_t kHeroReturns = 0x7282044;
    if (name == 0) port::virtual_call<void>(s, 18, *static_cast<const float*>(data));
    else if (name == kHeroReturns) s->waits = 1;
    else return 0;
    return 1;
}
addr StormSpawn::find(StormSpawn*) {
    const addr there = old::find_in_class(old::named_objects(), name_hash(0, "STORM"), name_hash(0, "Storm"));
    return there ? guest::to_guest(old::cast<void>(guest::ptr(there), old::kStormType)) : 0;
}
int StormSpawn::spawn(StormSpawn* spawn) {
    if (find(spawn)) return 1;
    constexpr uint32_t kFigure = name_hash(0, "NPC.Storm");
    const auto place_in_world = [](addr figure, int on) {
        const addr mesh = mesh_of_model(guest::ptr<zge::SceneObject>(figure));
        if (guest::ref<uint8_t>(mesh) & 8) {
            xmn::zge::hide(guest::ptr<zge::SceneObject>(figure), on);
            xmn::zge::set_in_world(guest::ptr<zge::GraphicObject>(mesh), on, 1);
        }
        return mesh;
    };
    addr figure = old::find_figure(kFigure, 0, 0);
    if (!figure) {
        figure = load_figure(text::kNpcFile, kFigure, kFigure, 0);
        old::set_bone_name(old::skeleton_of(figure), 0, kFigure);
        place_in_world(figure, 0);
    }
    const addr mesh = place_in_world(old::copy_figure(figure, 3), 1);
    const addr made = old::make_component_of_class(old::registry_of_game(), text::kStormClass, text::kStormName, guest::ptr(mesh));
    Storm* const s = old::cast<Storm>(guest::ptr(made), old::kStormType);
    Local<Vec> place;
    if (const Vec* const p = port::virtual_call<const Vec*>(spawn, 13)) place->x = p->x, place->y = p->y, place->z = p->z;
    Local<Matrix> axes;
    port::virtual_call<int>(spawn, 14, &*axes);
    Storm::set_place(s, &*place);
    Storm::set_axes(s, &*axes);
    s->first_place.x = place->x, s->first_place.y = place->y, s->first_place.z = place->z;
    Storm::set_first_axes(s, &*axes);
    return 1;
}
int StormSpawn::place_is_free(StormSpawn* spawn) {
    constexpr uint32_t kForeign = 0x80000000, kLayer = 5;
    void* const world = zge::physics_world();
    struct Box { Vec low, high; };
    struct Pair { addr first, second; };
    struct Pairs { Ptr<Pair> items; int32_t count; uint32_t room; };
    Vec here;
    copy(here, port::virtual_call<const Vec*>(spawn, 13));
    Local<Box> box;
    box->low = {here.x - 1, here.y - 4, here.z - 1, 0};
    box->high = {here.x + 1, here.y + 0.0f, here.z + 1, 0};
    Local<Pairs> pairs;
    pairs->room = kForeign;
    old::find_in_box(guest::to_guest(world), &*box, &*pairs);
    void* const groups = guest::ptr(zge::collision_filter());
    int is_free = 1;
    for (int32_t i = 0; i < pairs->count && is_free; ++i) {
        const old::BodyPlace* const p = guest::ptr<old::BodyPlace>(zge::owner_of_collidable(pairs->items.get()[i].second));
        if (!p) continue;
        port::Temporary<uint8_t> collides;
        if (!*old::layers_collide(groups, &*collides, kLayer, p->filter)) continue;
        if (p->kind == old::BodyPlace::OfPhantom ? entity_of_place(guest::to_guest(p)) != nullptr : p->body() && !old::body_is_fixed(p->body())) is_free = 0;
    }
    if (!(pairs->room & kForeign)) old::release_physics(pairs->items.value, (pairs->room & 0x3fffffff) * sizeof(Pair));
    return is_free;
}
void StormSpawn::update(StormSpawn* s, float) {
    if (!s->waits || !place_is_free(s) || !port::virtual_call<int>(s, 19)) return;
    port::virtual_call<void>(s, 13);
    s->waits = 0;
}
} // namespace xmn::world
