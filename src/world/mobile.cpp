#include "movement/proxy.h"
#include "world/sound_slot.h"
#include "world/program.h"
#include "world/character_proxy.h"
#include "zge/shape_phantom.h"
#include "zge/physics_world.h"
#include "world/paths.h"
#include "world/target.h"
#include "world/mobile.h"
#include "world/weapons_ray.h"
#include "world/aiming.h"
#include "world/entity.h"
#include "world/movement_tools.h"
#include "zge/original.h"
#include "zge/scene.h"
#include <cstring>

namespace xmn::world {
using zge::name_hash;
namespace {
namespace old = original;
using moves::put, moves::scale, moves::dot_zyx, moves::cross;
constexpr uint32_t kDeath = name_hash(0, "DEATH"), kCreate = name_hash(0, "CREATE"), kDespawn = name_hash(0, "DESPAWN");
constexpr uint32_t kOrderForBehavior = 0x17b87ce, kNextPath = 0x34dbee5; // messages to its behaviour
constexpr float kLongEnough = 10;                          // seconds until it goes without waiting for its effects
Mobile* from_inner(addr inner, size_t offset) { return guest::ptr<Mobile>(inner - addr(offset)); }
Mobile* damaged(addr inner) { return from_inner(inner, offsetof(Mobile, damage_interface)); }
Mobile* marked(addr inner) { return from_inner(inner, offsetof(Mobile, radar_mark)); }
Mobile* touching(addr inner) { return from_inner(inner, offsetof(Mobile, contact_listener)); }
MobileBehavior* mind(const Mobile* m) { return guest::ptr<MobileBehavior>(m->behavior); }
int ask(const Mobile* m, uint32_t question, uint32_t data) { return port::virtual_call<int>(mind(m), 3, question, data); }
int velocity_argument(Mobile* m) { return int(guest::to_guest(&m->velocity)); }
void set_tables(Mobile* m, bool own) {
    const auto& inner = own ? old::kMobileInnerTables : old::kNoMobileInnerTables;
    addr* const at[] = {&m->damage_interface, &m->watcher, &m->contact_listener, &m->task, &m->radar_mark};
    for (int i = 0; i < 5; ++i) *at[i] = inner[i];
}
void hurt_mobile(Mobile* m, uint32_t reason) { port::virtual_call<void>(&m->damage_interface, 4, 0, reason); }
void set_pools_empty(Mobile* m) { port::virtual_call<void>(&m->pools, 3, 0.0f, 0); }
void leave_physics(Mobile* m) {
    m->call<void>(Mobile::Enable, 0);
    m->call<void>(Mobile::Unknown69);
}
void add_push(Mobile* m, x87 x, x87 y, x87 z) {
    m->push.x = x + m->push.x;
    m->push.y = y + m->push.y;
    m->push.z = z + m->push.z;
}
void apply_push(Mobile* m) {
    Vec& v = m->velocity;
    v.x = m->push.x + x87(v.x), v.y = m->push.y + x87(v.y), v.z = m->push.z + x87(v.z);
    m->call<int>(Mobile::SetVelocityOfBody, &v);
}
// Looks along a direction; it gets the length 1.
void look_along(Mobile* m, Vec* way) {
    old::matrix_along(&m->axes, way);
    m->call<void>(Mobile::SetAxes, &m->axes);
}
void fly_ahead(Mobile* m, float speed) {
    const Vec& ahead = m->axes.forward;
    m->velocity.x = speed * x87(ahead.x), m->velocity.y = speed * x87(ahead.y), m->velocity.z = speed * x87(ahead.z);
    m->call<int>(Mobile::SetVelocityOfBody, &m->velocity);
}
// The products are rounded or not as the original has them.
Matrix axes_of_rotation(const Vec& q) {
    const x87 x2 = x87(q.x) + q.x, y2 = x87(q.y) + q.y;
    const float z2 = x87(q.z) + q.z;
    const float xx = q.x * x2, xy = q.x * y2, xz = q.x * x87(z2), yy = q.y * y2, yz = z2 * x87(q.y), zz = q.z * x87(z2), wx = q.w * x2;
    const x87 wy = q.w * y2, wz = q.w * x87(z2);
    Matrix m;
    m.right = {float(1 - (zz + x87(yy))), float(xy + wz), float(xz - wy), 0};
    m.up = {float(xy - wz), float(1 - (zz + x87(xx))), float(wx + x87(yz)), 0};
    m.forward = {float(wy + xz), float(yz - x87(wx)), float(1 - (yy + x87(xx))), 0};
    return m;
}
}

// ---- creation and end
Mobile* Mobile::construct(Mobile* m, const char* name, const MobileSource* source) {
    construct_anim_object(m, name, source);
    set_tables(m, false);
    old::join_targets(&m->watcher);
    m->is_marked = 1;
    port::Temporary<addr> mark;                            // the list copies the address from here
    *mark = guest::to_guest(&m->radar_mark);
    add_radar_mark(old::radar(), &*mark);
    m->table = old::kMobileTable;
    set_tables(m, true);
    FlyingSound::construct(reinterpret_cast<FlyingSound*>(m->flying_sound));
    std::memset(m->flying_sound + 0x60, 0, 12);            // the sound's place before the first update; the original never sets it
    for (SoundSlot& s : m->engine_sound) xmn::world::VoiceSlot::construct(guest::ptr<world::VoiceSlot>(guest::to_guest(&s)));
    m->engine_flags &= ~1u;
    HealthPools::construct(&m->pools, guest::to_guest(&m->damage_interface));
    m->behavior = m->phantom = m->proxy = 0;
    m->age = 0;
    m->exchanged_53c = 0;
    m->death_director = 0;
    m->is_enabled = 1;
    m->death_effect = m->effect = 0;
    m->cleared_58c = 0;
    m->parts = {{}, 0, 0x80000000};
    m->cleared_59c[0] = m->cleared_59c[1] = m->targetable = m->cleared_5a8[0] = 0;
    m->cruise_speed = m->acceleration = m->drag = m->speed = 0;
    m->falls = m->knows_distance = m->stays_level = 0;
    m->cleared_6c0[0] = m->cleared_6c0[1] = m->always_moves = 0;
    m->starts_at_1 = 1;
    m->path_name = m->path = m->on_path = m->path_segment = m->path_is_over = 0;
    m->path_part = 0;
    m->destination = m->velocity = m->path_last_place = {};
    init(m, source->order.get());
    if (const addr effects = m->definition->effects) {
        port::Temporary<addr> made;
        old::start_figure_effect(effects, kCreate, guest::to_guest(m->entity()->get_scene_object()), &*made, 0);
        old::hold_effect(&m->effect, *made);
    }
    return m;
}
Mobile* Mobile::create(const char* name, const MobileSource* source) { return construct(guest::ptr<Mobile>(old::allocate(sizeof(Mobile))), name, source); }
void Mobile::destruct(Mobile* m) {
    constexpr uint32_t kForeign = 0x80000000, kRoom = 0x3fffffff;
    m->table = old::kMobileTable;
    set_tables(m, true);
    stop_sounds(m);
    delete_directors(m);
    remove_body(m);
    if (m->behavior) port::virtual_call<void>(mind(m), 4, 1), m->behavior = 0;
    xmn::zge::hide(guest::ptr<zge::SceneObject>(guest::to_guest(m->entity()->get_scene_object())), 0);
    if (!(m->parts.room & kForeign)) old::release_physics(m->parts.items.value, (m->parts.room & kRoom) * 4);
    old::drop_effect(&m->effect);
    old::drop_effect(&m->death_effect);
    HealthPools::destruct(&m->pools);
    xmn::world::VoiceSlot::destruct(guest::ptr<world::VoiceSlot>(guest::to_guest(&m->engine_sound[1])));
    xmn::world::VoiceSlot::destruct(guest::ptr<world::VoiceSlot>(guest::to_guest(&m->engine_sound[0])));
    FlyingSound::destruct(reinterpret_cast<FlyingSound*>(m->flying_sound));
    leave_radar(&m->radar_mark);
    m->contact_listener = old::kNoMobileInnerTables[2];
    m->watcher = old::kNoMobileInnerTables[1];
    old::leave_targets(&m->watcher);
    destruct_anim_object(m);
}
Mobile* Mobile::destroy(Mobile* m, uint32_t with_memory) {
    destruct(m);
    if (with_memory & 1) zge::operator_delete(m);
    return m;
}
namespace {
void create_directors(Mobile* m, addr model) {
    addr created = 0;
    const MobileDefinition* const d = m->definition.get();
    for (int32_t i = 0; i < d->director_count; ++i) {
        const auto [key, name] = d->directors[i];
        m->directors[i] = 0;
        if (!name) continue;
        const addr definition = old::find_effect(name);
        if (!definition) {
            old::mobile_warned() |= 1;                     // a message "mobile director ... not found" that nobody sees
            continue;
        }
        const addr memory = old::ending_effect_memory(0xc0);
        const addr director = memory ? old::construct_ending_effect(memory, definition, 1) : 0;
        m->directors[i] = director;
        guest::ref<addr>(director + 0x94) = model;
        guest::ref<uint32_t>(director + 0x3c) = 1;
        if (key == kDeath) m->death_director = director;
        else if (key == kCreate) {
            created = director;
            port::virtual_call<void>(guest::ptr(director), 3, 0);
        }
    }
    if (!created) return;
    for (int32_t i = 0; i < d->director_count; ++i)
        if (m->directors[i] && m->directors[i] != created) port::virtual_call<void>(guest::ptr(m->directors[i]), 19, created);
}
void create_pools(Mobile* m) {
    HealthPools* const pools = &m->pools;
    for (uint32_t i = 0; i < HealthPools::kPools; ++i) HealthPools::set_pool_of(pools, int32_t(i), &m->definition->pools[i]);
    port::virtual_call<void>(pools, 7);
    for (int32_t i = 0; i < m->definition->filter_count; ++i) HealthPools::add_filter_of(pools, &m->definition->filters[i]);
    HealthPools::set_kind(pools, m->definition->freezes);
}
}
void Mobile::init(Mobile* m, const MobileOrder* order) {
    struct Text { char text[0xa4]; };
    port::Temporary<Text> name;
    if (order) std::strcpy(name->text, order->definition.get());
    else {
        const addr properties = m->call<addr>(Properties);
        zge::text_property(properties, 6, 4, name->text);
        m->path_name = zge::whole_property(properties, 4, 0x24);
    }
    MobileDefinition* const d = mobile_definition(mobile_definitions(), name->text);
    m->definition = to_ptr(d);
    m->sound.sound = d->sound(0x864);
    for (const auto& kind : old::mobile_behavior_kinds())
        if (kind.name == d->behavior && kind.create) {
            m->call<void>(SetBehavior, port::Original<addr(void*)>::call(kind.create, port::Convention::Cdecl, m));
            break;
        }
    if (!m->proxy) m->call<void>(CreateBody);
    addr model;
    if (order) {
        m->cruise_speed = d->navigator.cruise_speed;
        m->acceleration = d->navigator.acceleration;
        ask(m, kOrderForBehavior, order->for_behavior);
        m->call<uint32_t>(Exchange53c, m->exchanged_53c);
        m->call<void>(SetFilter, order->layer, order->group);
        m->call<void>(MoveTo, order->place.get());
        m->call<void>(Rotate, order->rotation.get());
        m->call<int>(SetVelocity, order->velocity.get());
        model = order->model;
        m->path_name = order->path;
    } else model = m->model();
    Local<Vec> here;
    m->call<int>(PlaceOf, &*here);
    put(m->first_place, *here);
    m->call<int>(VelocityOf, &*here);
    put(m->first_velocity, *here);
    Local<Matrix> axes;
    m->call<int>(GetAxes, &*axes);
    m->first_axes = *axes;
    create_directors(m, model);
    create_pools(m);
    m->targetable = uint32_t(d->targetable);
    m->call<int>(PlaceOf, &*here);
    m->call<void>(SetDestination, &*here);
    using Navigator = MobileDefinition::Navigator;
    m->moves = d->navigator.model;
    if (m->moves == Navigator::FollowsPath) {
        if (m->path_name) m->path = guest::to_guest(zge::find_path(m->path_name));
        if (m->path_name && m->path) m->path_segment = nearest_segment(path_at(m->path), m->call<const Vec*>(Place));
        else m->moves = 0;
    }
    m->sight_cosine = zge::cosine(x87(float(angle_steps(d->navigator.vision_angle * x87(kStepsPerDegree)) * x87(kRadiansPerStep))));
    m->turn_speed = d->navigator.most_rotation;
    const Vec* const voice = voice_place(m, m->voice_bone);
    if (m->sound.sound) old::start_sound(&m->sound, m->sound.sound, 1, voice, velocity_argument(m), 0, 1, 0, 0, 0, 0, 1, 0);
}
void Mobile::stop_sounds(Mobile* m) {
    const Vec* where = voice_place(m, m->voice_bone);
    if (m->sound.sound) old::start_sound(&m->sound, m->sound.sound, 0, where, velocity_argument(m), 0, 1, 0, 0, 0, 0, 1, 0);
    MobileDefinition* d = m->call<MobileDefinition*>(Definition);
    where = voice_place(m, m->voice_bone);
    old::end_flying_sound(m->flying_sound, d->sound(0x8d0), where, velocity_argument(m), 0, 1, 0);
    d = m->call<MobileDefinition*>(Definition);
    where = voice_place(m, m->voice_bone);
    old::start_sound(m->engine_sound, d->sound(0x8a4), 0, where, velocity_argument(m), 0, 1, 0, 0, 0, 0, 1, 0);
}
void Mobile::create_body(Mobile* m) {
    const addr world = guest::to_guest(zge::physics_world());
    const Vec* const p = m->call<const Vec*>(Place);
    const Vec here = p ? *p : Vec{};
    constexpr uint32_t kLayer = 5;
    const float radius = m->definition->radius;
    const addr memory = old::allocate_physics_block(0x10, 0x24);
    guest::ref<uint16_t>(memory + 4) = 0x10;
    const addr shape = old::construct_sphere(memory, radius);
    Local<Matrix> at;
    at->right.x = at->up.y = at->forward.z = 1;
    m->phantom = guest::to_guest(guest::ptr<zge::EntityShapePhantom>(old::allocate_counted(zge::EntityShapePhantom::kBytes, zge::original::kPhantoms))
        ->create(reinterpret_cast<zge::Entity*>(m), guest::ptr<zge::Shape>(shape), reinterpret_cast<const zge::Matrix*>(&*at), kLayer));
    old::remove_user(shape);
    old::add_phantom(world, m->phantom);
    Local<old::ProxyInfo> info;
    movement::set_defaults(reinterpret_cast<movement::ProxyInfo*>(&*info));
    info->position = {here.x, here.y, here.z, 0};
    info->up = {0, -1, 0, 0};
    info->unknown_40 = info->unknown_44 = 0;
    info->phantom = m->phantom;
    info->unknown_50 = std::bit_cast<uint32_t>(radius);
    info->most_planes = 16;
    m->proxy = guest::to_guest(CharacterProxy::construct(guest::ptr<CharacterProxy>(old::allocate_counted(0x100, 0x31)), &*info, reinterpret_cast<SceneEntity*>(m)));
    const Vec& none = old::nowhere();
    old::shape_offset_of_proxy(m->proxy) = {none.x, none.y, none.z, 0};
    old::add_proxy_listener(m->proxy, &m->contact_listener);
}
void Mobile::remove_body(Mobile* m) {
    const addr world = guest::to_guest(zge::physics_world());
    if (m->proxy) {
        old::remove_proxy_listener(m->proxy, &m->contact_listener);
        old::remove_user(m->proxy);
        m->proxy = 0;
    }
    if (m->phantom) {
        if (m->is_enabled) old::remove_phantom(world, m->phantom);
        old::remove_user(m->phantom);
        m->phantom = 0;
    }
}

// ---- small things
MobileDefinition* Mobile::get_definition(Mobile* m) { return m->definition.get(); }
void Mobile::set_behavior(Mobile* m, addr behavior) { m->behavior = behavior; }
uint32_t Mobile::exchange_53c(Mobile* m, uint32_t v) { return std::exchange(m->exchanged_53c, v); }
uint32_t Mobile::set_falls(Mobile* m, uint32_t v) { return std::exchange(m->falls, v); }
uint32_t Mobile::set_stays_level(Mobile* m, uint32_t v) { return std::exchange(m->stays_level, v); }
void Mobile::set_moves(Mobile* m, uint32_t v) { m->moves = v; }
int Mobile::message(Mobile* m, uint32_t name, void* data) {
    constexpr uint32_t kUpdate = 0, kDeleteDirectors = 2, kRespawns = 0x7282044, kDied = 4, kVanished = 5;
    if (m->behavior && ask(m, name, guest::to_guest(data)) == 1) return 1;
    switch (name) {
    case kUpdate: m->call<void>(Update, *static_cast<const float*>(data)); return 1;
    case kDeleteDirectors: m->call<void>(DeleteDirectors); return 1;
    case name_hash(0, "die"): hurt_mobile(m, kDied); return 1;
    case kDespawn: hurt_mobile(m, kVanished); return 1;
    case kRespawns:
        if (m->definition->respawns) m->call<void>(21);
        return 1;
    case name_hash(0, "IGC_Enable"):
        if (!m->is_enabled && m->flags & HiddenByScene) {
            m->flags &= ~HiddenByScene;
            m->call<void>(Enable, 1);
        }
        return object_message(m, name, data);
    case name_hash(0, "IGC_disable"):
        if (m->is_enabled) {
            m->flags = (m->flags & ~HiddenByScene) | (m->is_enabled & 1 ? uint32_t(HiddenByScene) : 0u);
            m->call<void>(Enable, 0);
        }
        return object_message(m, name, data);
    case 0x59c6ea4: return object_message(m, name, data);
    default: return 0;
    }
}
void Mobile::touches(addr inner, void* news) { if (const Mobile* const m = touching(inner); m->behavior) port::virtual_call<void>(mind(m), 8, news); }
void Mobile::leaves(addr inner, void* news) { if (const Mobile* const m = touching(inner); m->behavior) port::virtual_call<void>(mind(m), 9, news); }
int Mobile::place_of(Mobile* m, Vec* to) {
    const Vec* const p = m->call<const Vec*>(Place);
    if (!p) return m->call<int>(PlaceOfBody, to);
    *to = *p;
    return 1;
}
void Mobile::set_axes(Mobile* m, const Matrix* axes) {
    Local<Vec> rotation;
    old::rotation_of(&*rotation, axes);
    m->call<void>(Rotate, &*rotation);
}
int Mobile::velocity_of(Mobile* m, Vec* to) {
    *to = m->velocity;
    return 1;
}
void Mobile::set_size(Mobile* m, float size) {
    const addr model = m->model();
    Local<Vec> all;
    *all = {size, size, size, 0};
    old::scale_figure(model, &*all);
}
void Mobile::set_acceleration(Mobile* m, float v) {
    const float most = m->definition->navigator.acceleration;
    const float limited = v < most ? v : most;
    m->acceleration = limited > 0 ? limited : 0;
}
void Mobile::set_drag(Mobile* m, float v) { m->drag = v < 1 ? v > 0 ? v : 0 : 1; }
void Mobile::set_cruise_speed(Mobile* m, float v) { m->cruise_speed = near_zero(v) ? 0 : v; }
void Mobile::enable(Mobile* m, uint32_t on) {
    if (m->is_enabled == on) return;
    m->is_enabled = on;
    xmn::zge::hide(guest::ptr<zge::SceneObject>(m->model()), on ? 1 : 0);
    const addr world = guest::to_guest(zge::physics_world());
    if (on) old::add_phantom(world, m->phantom);
    else old::remove_phantom(world, m->phantom);
}
void Mobile::set_filter(Mobile* m, uint32_t layer, uint32_t group) { if (m->phantom) old::collision_filter(m->phantom) = group << 16 | layer; }
void Mobile::set_destination(Mobile* m, const Vec* place) {
    put(m->destination, *place);
    m->knows_distance = 0;
}
x87 Mobile::distance_left(Mobile* m) {
    if (!m->knows_distance) {
        Local<Vec> here;
        m->call<int>(PlaceOf, &*here);
        const x87 x = m->destination.x - x87(here->x), y = m->destination.y - x87(here->y), z = m->destination.z - x87(here->z);
        m->knows_distance = 1;
        m->distance = root(squared_zyx(x, y, z));
    }
    return m->distance;
}
void Mobile::move_to(Mobile* m, const Vec* place) {
    m->call<int>(SetPlaceOfBody, place);
    m->call<int>(SetPlace, place);
}
void Mobile::rotate(Mobile* m, const Vec* to) {
    Local<Vec> rotation;
    *rotation = *to;
    if (m->stays_level == 1) {
        Local<Matrix> axes;
        *axes = axes_of_rotation(*rotation);
        Local<Vec> ahead;
        *ahead = axes->forward;
        level_basis(&*axes, &*ahead);
        old::rotation_of(&*rotation, &*axes);
    }
    if (m->phantom) {
        Local<Matrix> axes, transform;
        *axes = axes_of_rotation(*rotation);
        m->call<int>(PlaceOf, &axes->position);
        zge::copy_axes_flat(&*transform, &*axes);
        old::move_phantom(m->phantom, &*transform);
    }
    m->call<int>(SetTurn, &*rotation);
}
int Mobile::axes_of(Mobile* m, Matrix* to) {
    if (m->call<int>(0)) return m->entity()->matrix(moves::engine(to));
    if (!m->phantom) return 0;
    zge::copy_axes_and_place(to, &old::transform_of_phantom(m->phantom));
    return 1;
}
int Mobile::turn_of(Mobile* m, Vec* to) {
    if (m->call<int>(0)) return m->entity()->turn(reinterpret_cast<zge::Quaternion*>(to));
    if (!m->phantom) return 0;
    Local<Matrix> axes;
    zge::copy_axes_and_place(&*axes, &old::transform_of_phantom(m->phantom));
    old::rotation_of(to, &*axes);
    return 1;
}
int Mobile::set_place_of_body(Mobile* m, const Vec* place) {
    if (!m->proxy) return 0;
    const Vec& offset = old::shape_offset_of_proxy(m->proxy);
    Local<Vec> middle;
    *middle = {place->x + offset.x, place->y + offset.y, place->z + offset.z, 0 + offset.w};
    old::set_place_of_body(m->proxy, &*middle);
    return 1;
}
int Mobile::set_velocity_of_body(Mobile* m, const Vec* velocity) {
    Local<Vec> v;
    *v = {velocity->x, velocity->y, velocity->z, 0};
    old::set_velocity_of_body(m->proxy, &*v);
    return 1;
}

// ---- its effects
addr Mobile::find_director(Mobile* m, uint32_t key, int32_t* index) {
    const MobileDefinition* const d = m->definition.get();
    for (int32_t i = 0; i < d->director_count; ++i) {
        if (d->directors[i].key != key) continue;
        if (index) *index = i;
        return m->directors[i];
    }
    return 0;
}
void Mobile::play_director(Mobile* m, uint32_t key, uint32_t) {
    if (const addr director = m->call<addr>(FindDirector, key, 0)) port::virtual_call<void>(guest::ptr(director), 3, 0);
}
void Mobile::delete_directors(Mobile* m) {
    for (int32_t i = 0; i < m->definition->director_count; ++i)
        if (m->directors[i]) old::release_object(m->directors[i]), m->directors[i] = 0;
    m->death_director = 0;
}
void Mobile::start_death(Mobile* m) {
    if (m->death_director) port::virtual_call<void>(guest::ptr(m->death_director), 3, 0);
    const addr effects = m->definition->effects;
    if (!effects) return;
    port::Temporary<addr> made;
    old::start_figure_effect(effects, kDeath, m->model(), &*made, 0x10);
    old::hold_effect(&m->death_effect, *made);
    if (m->effect) old::end_effect(m->effect);
}
int Mobile::death_is_over(Mobile* m) {
    return m->death_director ? port::virtual_call<uint8_t>(guest::ptr(m->death_director), 18) : !m->death_effect;
}
void Mobile::explode(Mobile* m, float) {
    Local<Vec> center;
    m->call<int>(PlaceOf, &*center);
    const auto& e = m->definition->explosion;
    port::Temporary<Damage> damage;
    damage->amount = e.damage;
    damage->type = uint32_t(e.type);
    damage->from = {guest::to_guest(m)};
    world::explode(&*center, e.radius, &*damage, e.impulse, 0, 1, 0);
}

// ---- damage
int Mobile::hurt(addr inner, Damage* damage, HealthPools::Result* to) {
    Mobile* const m = damaged(inner);
    port::Temporary<HealthPools::Result> own;
    if (!to) to = &*own;
    const HealthPools::Pool& health = m->pools.pools[0];
    const auto points = [&] { return int32_t(float(m->definition->points / x87(health.most) * health.now)); };
    const float before = health.now;
    const int32_t points_before = points();
    const int result = port::virtual_call<int>(&m->pools, 12, damage, to);
    if (!result) return 0;
    to->points_lost = uint32_t(points_before - points());
    const float part = health.most != 0 ? float((before - x87(health.now)) / health.most) : 0;
    const Vec* const where = voice_place(m, m->voice_bone);
    old::play_death_sound(m->definition->sound(0x890), part, where, velocity_argument(m));
    if (!m->is_beaten()) {
        struct Push { uint32_t unknown_00[4]; Vec impulse; };
        const Push* const push = guest::ptr<const Push>(damage->push);
        if (!push) return result;
        const Vec& p = push->impulse;
        if (near_zero(float(squared_xyz(p.x, p.y, p.z)))) return result;
        const x87 by = 1 / x87(m->definition->mass), x = by * p.x;
        const float y = by * p.y, z = by * p.z;
        Vec& v = m->velocity;
        v.x = x + v.x, v.y = y + x87(v.y), v.z = z + x87(v.z);
        m->call<int>(SetVelocityOfBody, &v);
        return result;
    }
    stop_sounds(m);
    if (m->behavior) mind(m)->change(MobileBehavior::OfState, MobileBehavior::Dies);
    return result;
}
uint32_t Mobile::directors_are_over(Mobile* m) {
    constexpr uint32_t kHasEnded = 18;                     // slot of an effect
    for (int32_t i = 0; i < m->definition->director_count; ++i)
        if (m->directors[i] && !port::virtual_call<uint8_t>(guest::ptr(m->directors[i]), kHasEnded)) return 0;
    return 1;
}
uint32_t Mobile::can_be_targeted(addr inner) {
    Mobile* const m = from_inner(inner, offsetof(Mobile, watcher));
    return m->targetable && !port::virtual_call<int>(&m->damage_interface, 5);
}
x87 Mobile::points_now(addr inner, uint32_t pool) { return damaged(inner)->pools.pools[pool].now; }
x87 Mobile::most_points(addr inner, uint32_t pool) { return damaged(inner)->pools.pools[pool].most; }
uint32_t Mobile::is_dead(addr inner) { return damaged(inner)->is_beaten(); }

// ---- the radar
int Mobile::is_on_radar(addr inner) {
    const Mobile* const m = marked(inner);
    return !m->is_beaten() && m->definition->on_radar && m->is_enabled;
}
int Mobile::radar_angle(addr inner) {
    Local<Matrix> axes;
    marked(inner)->call<int>(GetAxes, &*axes);
    return int32_t(float(zge::arc_tangent(axes->forward.x, axes->forward.z) * kStepsPerRadian));
}

// ---- steps
void MobileBehavior::next(MobileBehavior* b, uint32_t part) { b->change(part, (&b->state)[part] + 1); }
void Mobile::update(Mobile* m, float dt) {
    if (m->sound.first.flags & 1 || m->sound.second.flags & 1) {
        const Vec* const where = voice_place(m, m->voice_bone);
        if (m->sound.sound) update_sound(&m->sound, m->sound.sound, dt, where, 0);
    }
    m->voice_moved = 1;
    old::move_flying_sound(m->flying_sound, m->definition->sound(0x8d0), dt, voice_place(m, m->voice_bone), 0);
    update_sound(m->engine_sound, m->definition->sound(0x8a4), dt, voice_place(m, m->voice_bone), 0);
    m->knows_distance = 0;
    if (m->is_enabled && !near_zero(dt)) {
        m->age = dt + x87(m->age);
        port::virtual_call<void>(&m->pools, 10, dt);
        if (!m->is_beaten()) {
            m->call<void>(StepOutside, dt);
            m->call<void>(Move, dt);
        }
    }
    if (m->behavior) port::virtual_call<void>(mind(m), 7, dt);
}
int Mobile::step_task(addr inner, float dt) {
    Mobile* const m = from_inner(inner, offsetof(Mobile, task));
    MobileBehavior* const b = mind(m);
    const auto is_over = [&] {
        b->change(MobileBehavior::OfState, MobileBehavior::Over);
        return 0;
    };
    switch (b->state) {
    case MobileBehavior::Dies:
        if (b->step == 0) {
            set_pools_empty(m);
            m->call<void>(StartDeath);
            m->call<void>(Explode, dt);
            leave_physics(m);
            MobileBehavior::next(b, MobileBehavior::OfStep);
            return 0;
        }
        return b->step != 1 || m->call<int>(DeathIsOver) || !(b->time < kLongEnough) ? is_over() : 1;
    case MobileBehavior::Vanishes:
        if (b->step == 0) {
            set_pools_empty(m);
            m->call<void>(PlayDirector, kDespawn, 0);
            leave_physics(m);
            MobileBehavior::next(b, MobileBehavior::OfStep);
            return 0;
        }
        return b->step != 1 || m->call<int>(DirectorsAreOver) || !(b->time < kLongEnough) ? is_over() : 1;
    case MobileBehavior::Unknown6:
        if (uint32_t(b->step) > 3) return is_over();
        if (b->step == 0) leave_physics(m);
        MobileBehavior::next(b, MobileBehavior::OfStep);
        return 1;
    case MobileBehavior::Over:
        if (!m->definition->respawns) old::leave_update_list(guest::ref<addr>(xmn::world::objects_of_mode() + 0xc) + 4, reinterpret_cast<AIEntity*>(m));
        return 1;
    default: return 1;
    }
}
void Mobile::step_outside(Mobile* m, float dt) { if (!m->is_beaten()) m->call<void>(Unknown86, dt); }
void Mobile::move(Mobile* m, float dt) {
    if (m->is_beaten()) return;
    put(m->place, *old::place_of_body(m->proxy));
    m->call<int>(SetPlace, &m->place);
    const float full_size = m->definition->full_size_distance;
    if (!near_zero(full_size)) {
        const Vec* const eye = port::virtual_call<const Vec*>(guest::ptr(old::camera()), 13); // without one the original reads unset memory
        const Vec from = eye ? *eye : Vec{};
        const x87 squared = squared_zyx(from.x - x87(m->place.x), from.y - x87(m->place.y), from.z - x87(m->place.z));
        const float size = squared > x87(full_size) * full_size ? float(root(absolute(float(squared))) / full_size) : 1.0f;
        m->call<void>(SetSize, size);
    }
    if (near_zero(m->cruise_speed) && near_zero(m->acceleration) && !m->falls && !m->always_moves) return;
    m->call<int>(GetAxes, &m->axes);
    m->push = {};
    if (m->moves < 4) m->call<void>(FlyByDefault + m->moves, dt);
    Local<old::StepInfo> info;
    info->dt = dt;
    info->per_second = 1 / x87(dt);
    old::step_proxy(m->proxy, &*info, &old::gravity_of(guest::to_guest(zge::physics_world())));
}
int Mobile::set_velocity(Mobile* m, const Vec* velocity) {
    Vec& v = m->velocity;
    v = *velocity;
    const x87 squared = squared_xyz(v.x, v.y, v.z);
    if (squared > x87(m->cruise_speed) * m->cruise_speed) scale(v, m->cruise_speed / root(absolute(float(squared))));
    return m->call<int>(SetVelocityOfBody, &v);
}
x87 Mobile::apply_drag(Mobile* m, float) {
    if (near_zero(m->drag)) return 0;
    const x87 by = m->drag * x87(-1);
    const float z = by * m->velocity.z;
    add_push(m, by * m->velocity.x, by * m->velocity.y, z);
    return by * m->speed;
}
void Mobile::fall(Mobile* m, float) {
    if (!m->falls) return;
    const Vec& g = old::gravity_of(guest::to_guest(zge::physics_world()));
    add_push(m, g.x, g.y, g.z);
}
void Mobile::drift(Mobile* m, float dt) {
    Vec& v = m->velocity;
    const float squared = squared_xyz(v.x, v.y, v.z);
    if (near_zero(squared)) return;
    m->speed = root(absolute(squared));
    const float speed = m->call<x87>(Drag, dt) + m->speed;
    m->speed = speed;
    x87 brake = dt * x87(m->acceleration);
    if (brake > speed) brake = speed;
    brake = -brake;
    m->speed = speed + brake;
    const float y = brake * v.y, z = brake * v.z;
    add_push(m, brake * v.x, y, z);
    m->call<void>(Fall, dt);
    apply_push(m);
}
void Mobile::chase(Mobile* m, float dt) {
    Vec d{float(m->destination.x - x87(m->place.x)), float(m->destination.y - x87(m->place.y)), float(m->destination.z - x87(m->place.z)), 0};
    const float distance = m->call<x87>(Distance);
    if (near_zero(distance)) return;
    scale(d, 1 / x87(distance));
    Vec& v = m->velocity;
    m->speed = root(squared_zyx(v.x, v.y, v.z));
    Vec way = m->axes.forward;
    if (!near_zero(m->speed)) way = v, normalize(way, root(squared_xyz(v.x, v.y, v.z)));
    const x87 exact = dot_zyx(way, d);
    const float cosine = exact;
    if (exact < m->sight_cosine) d = way;                  // it does not see where it wants to go
    else if (!near_zero(float(cosine - x87(1)))) {
        const x87 turned = dt * x87(m->turn_speed);
        const float degrees = turned;
        if (zge::cosine(x87(float(angle_steps(turned * kStepsPerDegree) * x87(kRadiansPerStep)))) > cosine) {
            Vec axis = cross(way, d);
            if (near_zero(float(cosine - x87(-1)))) axis = absolute(way.y) > 0.949999988f ? m->axes.right : m->axes.up;
            rotate_about(&d, &way, &axis, degrees);
        }
        Local<Vec> ahead;
        *ahead = d;
        old::matrix_along(&m->axes, &*ahead);
        d = *ahead;
    }
    scale(d, m->cruise_speed);
    Vec change{float(d.x - x87(v.x)), float(d.y - x87(v.y)), 0, 0};
    const x87 z = d.z - x87(v.z);
    change.z = z;
    const float length = root(z * change.z + x87(change.y) * change.y + x87(change.x) * change.x);
    if (!near_zero(length)) {
        const x87 most = dt * x87(m->acceleration);
        if (length > most) scale(change, most / length);
    }
    m->speed = m->call<x87>(Drag, dt) + m->speed;
    add_push(m, change.x, change.y, change.z);
    m->call<void>(Fall, dt);
    apply_push(m);
    m->call<void>(SetAxes, &m->axes);
}
namespace {
Vec way_to(const Mobile* m, float part) {
    const Vec& there = path_place(m->path, part);
    return {float(there.x - x87(m->place.x)), float(there.y - x87(m->place.y)), float(there.z - x87(m->place.z)), 0};
}
// Asks its behaviour for the path after this one.
bool take_next_path(Mobile* m) {
    port::Temporary<uint32_t> name;
    *name = zge::whole_property(guest::to_guest(zge::settings_of_path(path_at(m->path))), 4, 0);
    if (ask(m, kNextPath, guest::to_guest(&*name)) == 1) return false; // it goes on by itself
    m->path_name = *name;
    m->path = guest::to_guest(zge::find_path(*name));
    return m->path;
}
void change_speed_on_path(Mobile* m, float part, float length, float dt) {
    const float a = m->acceleration;
    if (near_zero(a)) return;
    const x87 time = m->speed / x87(a), rest = (1 - x87(part)) * length;
    if (time * time * a * 0.5f < rest) {
        if (!(m->speed < m->cruise_speed)) return;
        const x87 speed = dt * x87(a) + m->speed;
        m->speed = speed;
        if (speed > m->cruise_speed) m->speed = m->cruise_speed;
        return;
    }
    const x87 speed = m->speed - dt * x87(a);
    m->speed = speed;
    if (speed < 0) m->speed = 0, m->path_is_over = 1;
}
}
void Mobile::go_along_path(Mobile* m, float dt) {
    constexpr float kJump = 10;
    if (!m->path) return;
    if (m->path_is_over) return m->call<void>(Drift, dt);
    const float part = follow_path(m->path, &m->place, &m->path_segment, &m->path_last_place, kJump);
    Local<Vec> way;
    const Vec& there = path_place(m->path, part);
    *way = {float(there.x - x87(m->place.x)), float(there.y - x87(m->place.y)), 0, 0};
    const x87 z = there.z - x87(m->place.z);
    way->z = z;
    if (!m->on_path) {
        if (!(z * way->z + x87(way->y) * way->y + x87(way->x) * way->x <= 1)) {
            *way = way_to(m, part);
            float speed = 0;
            if (dt > 1e-5f) speed = root(squared_zyx(way->x, way->y, way->z)) / dt;
            if (speed > m->cruise_speed) speed = m->cruise_speed;
            look_along(m, &*way);
            return fly_ahead(m, speed);
        }
        m->on_path = 1;
        m->path_part = part;
    }
    look_along(m, &path_direction(m->path, part));
    const float length = zge::length_of_path(path_at(m->path));
    change_speed_on_path(m, part, length, dt);
    const x87 exact = dt * x87(m->speed) / length + m->path_part;
    const float next = exact;
    m->path_part = next;
    if (!(exact < 1)) m->path_is_over = 1;
    if (m->path_is_over) {
        if (!take_next_path(m)) return m->call<void>(Drift, dt);
        m->path_is_over = 0;
        m->path_part = 1;
        m->on_path = 0;
    } else {
        *way = way_to(m, next);
        const Vec& none = old::nowhere();
        if (!(near_zero(float(none.x - x87(way->x))) && near_zero(float(none.y - x87(way->y))) && near_zero(float(none.z - x87(way->z))))) {
            normalize(*way, root(squared_zyx(way->x, way->y, way->z)));
            look_along(m, &*way);
        }
    }
    fly_ahead(m, m->speed);
}
} // namespace xmn::world
