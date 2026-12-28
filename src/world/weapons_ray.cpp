#include "world/sound_play.h"
#include "world/sound_slot.h"
#include "world/game_state.h"
#include "world/sound_files.h"
#include "world/ai_task.h"
#include "zge/physics_world.h"
#include "world/sound_program.h"
#include "world/setters.h"
#include "world/anim_object.h"
#include "world/aiming.h"
#include "world/weapons_ray.h"
#include "world/rays.h"
#include "world/sights.h"
#include "world/task_runner.h"

namespace xmn::world {
namespace {
addr sound_in(addr holder) { return holder ? holder + 4 : 0; }
void normalize_zyx(Vec& v) { normalize(v, root(squared_zyx(v.x, v.y, v.z))); }
void normalize_zxy(Vec& v) { normalize(v, root((v.z * x87(v.z) + v.x * x87(v.x)) + v.y * x87(v.y))); }
void normalize_xzy(Vec& v) { normalize(v, root((v.x * x87(v.x) + v.z * x87(v.z)) + v.y * x87(v.y))); }
void normalize_xyz(Vec& v) { normalize(v, root(squared_xyz(v.x, v.y, v.z))); }
Vec cross(const Vec& a, const Vec& b) {
    return {float(a.y * x87(b.z) - a.z * x87(b.y)), float(a.z * x87(b.x) - a.x * x87(b.z)), float(a.x * x87(b.y) - a.y * x87(b.x)), 0};
}
void negate(Vec& v) { v = {float(v.x * x87(-1)), float(v.y * x87(-1)), float(v.z * x87(-1)), v.w}; }
void stretch(Vec& v, float by) { v = {float(by * x87(v.x)), float(by * x87(v.y)), float(by * x87(v.z)), v.w}; }
// Straight ahead, as far as the beam reaches.
void go_ahead(const RayWeapon* w, Vec* to) {
    const x87 x = w->length * x87(w->frame.forward.x);
    const float y = w->length * x87(w->frame.forward.y), z = w->length * x87(w->frame.forward.z);
    to->x = x + to->x;
    to->y = y + x87(to->y);
    to->z = z + x87(to->z);
}
x87 cosine_of_cone(const RayWeapon* w) {
    float degrees = w->properties->aim_cone;
    if (w->sweeps && degrees < w->spread) degrees = w->spread;
    const int32_t steps = int16_t(int32_t(float(degrees * x87(kStepsPerDegree))));
    return zge::cosine(float(steps * x87(kRadiansPerStep)));
}
addr target_of(const RayWeapon* w) { return w->entity->target.value; }
struct Found { float part; uint32_t material; };
// The first thing in the way. The task of the owner hears of every entity the beam goes through before.
bool first_hit(RayWeapon* w, CastRay& line, uint32_t filter, bool tells, Found* found) {
    line.ray().filters = 0;
    line.ray().filter = filter;
    line.cast();
    line.sort();
    for (const RayHit& h : line) {
        found->part = h.part;
        if (void* const entity = entity_of_place(h.body); entity && entity != w->owner.get()) {
            if (tells) {
                Local<EntityEvent> event;
                event->table = original::kAttackCollisionTable;
                event->other = {guest::to_guest(entity)};
                runner_event(w->owner->tasks.get(), w->owner.get(), &*event);
                found->material = port::virtual_call<uint32_t>(entity, 5);
                end_event(reinterpret_cast<Event*>(&*event));
            } else found->material = port::virtual_call<uint32_t>(entity, 5);
            return true;
        } else if (tells && entity) continue;
        if (!original::is_body(h.body)) continue;
        const addr ground = original::owner_of(h.body);
        if (!ground) continue;
        Local<uint32_t> number;
        found->material = xmn::world::surface_of_part(guest::ref<addr>(ground + 0x14), std::bit_cast<uint32_t>(h.unknown_10), &*number) ? material_of_kind(*number) : 0;
        return true;
    }
    return false;
}
void shorten(Vec* end, const Vec& from, float part) {
    const x87 x = end->x - x87(from.x), y = end->y - x87(from.y);
    const float z = end->z - x87(from.z), partial_x = x * part;
    const x87 py = y * part, pz = z * x87(part);
    end->x = partial_x + x87(from.x);
    end->y = py + from.y;
    end->z = pz + from.z;
}

// ---- parts of the update
// The end of the beam while it sweeps: from one side of the cone to the other, faster and faster.
void sweep_end(RayWeapon* w, Vec* end) {
    float degrees = 0;
    if (!(w->time < w->delay)) {
        const x87 t = w->time - x87(w->delay);
        degrees = ((t * w->acceleration + w->first_speed) * t) * w->last_factor;
    }
    Local<Vec> way, side;
    if (w->tracks && target_of(w)) {
        w->find_goal(&w->goal);
        *way = difference(w->goal, w->from);
        normalize_zxy(*way);
        *side = cross(*way, {0, -1, 0, 0});
        rotate_about(&*way, &*way, &*side, w->tilt);
        w->axis = cross(*way, *side);
        normalize_xyz(w->axis);
        if (w->to_the_left) negate(w->axis);
        const Vec& ahead = w->frame.forward;
        const float inside = (ahead.x * x87(way->x) + ahead.z * x87(way->z)) + ahead.y * x87(way->y);
        const float cone = w->properties->aim_cone > w->spread ? w->properties->aim_cone : w->spread;
        const int32_t steps = int16_t(int32_t(float(cone * x87(kStepsPerDegree))));
        if (zge::cosine(float(steps * x87(kRadiansPerStep))) <= inside) {
            rotate_about(&w->first_way, &*way, &w->axis, float(w->spread * x87(-0.5f)));
            stretch(w->first_way, w->length);
        }
        if (w->warning_name && !w->warning) original::hold_effect(&w->warning, effect_without_place(w->warning_name, 0));
    } else if (w->warning) original::end_effect(w->warning);
    rotate_about(end, &w->first_way, &w->axis, degrees);
    end->x = end->x + x87(w->from.x);
    end->y = end->y + x87(w->from.y);
    end->z = end->z + x87(w->from.z);
}
// The end of a beam that grows. false: its goal is at its start.
bool growing_end(RayWeapon* w, Vec* end) {
    float reach = (w->time - x87(w->delay)) * w->growth;
    if (reach < 0) reach = 0;
    if (!(reach < w->length)) reach = w->length;
    Local<Vec> way;
    *way = difference(w->goal, w->from);
    const x87 length = root((way->x * x87(way->x) + way->z * x87(way->z)) + way->y * x87(way->y));
    if (near_zero(float(length))) return false;
    x87 z;
    if (length > 0) {
        const x87 part = 1 / length;
        way->x = way->x * part;
        way->y = way->y * part;
        z = way->z * part;
    } else {
        normalize(*way, length);
        z = way->z;
    }
    const float deep = z * reach;
    end->x = way->x * x87(reach) + w->from.x;
    end->y = way->y * x87(reach) + w->from.y;
    end->z = deep + x87(w->from.z);
    return true;
}
void go_on_with_scorch(RayWeapon* w, const Vec& end) {
    if (!w->scorch) return;
    if (!effect_runs(w->scorch)) original::turn_effect(w->scorch, 1);
    original::tell_effect(w->scorch, 0xa030981, &w->from);
    set_effect_place(w->scorch, &end);
}
void move_sound(FlyingSound* s, addr sound, float dt, const Vec* end) {
    original::move_flying_sound(s, sound, dt, end, 0);
    // The original finds the place on the way that is next to the ear and copies its fourth word, which nobody set.
    for (const uint32_t at : {0x4c, 0x6c}) port::garbage(guest::ptr(guest::to_guest(s) + at), 4);
}
void update_burning(RayWeapon* w, float dt) {
    if (w->aim_end && effect_runs(w->aim_end)) original::turn_effect(w->aim_end, 0);
    const RayProperties* const p = w->properties.get();
    if (p->scanning_sounds) original::end_flying_sound(&w->aim_sound, sound_in(p->scanning_sounds), &w->goal, 0, 0, 1, 0);
    w->find_start();
    set_effect_place(w->beam, &w->from);
    const x87 time = x87(dt) + w->time;
    w->time = time;
    if (p->projectile_sounds) {
        set_sound_strength(&w->beam_sound, sound_in(p->projectile_sounds), float(time / w->duration));
        original::end_flying_sound(&w->aim_sound, sound_in(p->scanning_sounds), &w->goal, 0, 0, 1, 0);
    }
    if (w->time > w->duration) return w->run(0);
    Local<Vec> end;
    if (w->sweeps) sweep_end(w, &*end);
    else if (!growing_end(w, &*end)) return w->run(0);
    CastRay line;
    line.ray().from = {w->from.x, w->from.y, w->from.z, 0};
    line.ray().to = {end->x, end->y, end->z, 0};
    Found found{0, 0};
    const bool hits = first_hit(w, line, 0xe, true, &found);
    if (hits) shorten(&*end, w->from, found.part);
    original::set_effect_kind(w->end, hits ? original::effect_on_wall() : original::effect_in_air());
    if (p->projectile_sounds) original::end_flying_sound(&w->beam_sound, sound_in(p->projectile_sounds), &*end, 0, hits ? found.material : 0, 0, 0);
    set_effect_place(w->end, &*end);
    go_on_with_scorch(w, *end);
    if (p->projectile_sounds) {
        xmn::world::PassingPlayer::note_start(reinterpret_cast<world::PassingPlayer*>(&w->beam_sound), guest::ptr<const world::PlacedSoundSet>(sound_in(p->projectile_sounds)), &w->from);
        move_sound(&w->beam_sound, sound_in(p->projectile_sounds), dt, &*end);
    }
    if (p->sounds) {
        if (w->sound.flags & 1) world::update_sound(&w->sound, sound_in(p->sounds), dt, &w->from, 0);
        w->sound.since = dt + x87(w->sound.since);
    }
}
// Between two attacks a thin beam shows where it aims.
void update_aiming(RayWeapon* w, float dt) {
    switch_ray_sounds(w, 0);
    if (!w->aim_beam || !w->aim_end) return;
    const RayProperties* const p = w->properties.get();
    AIEntity* const entity = w->entity.get();
    if (port::virtual_call<int>(&entity->damage_interface, 5) || entity->tasks->current == 0x1e) {
        if (w->aim_end && effect_runs(w->aim_end)) original::turn_effect(w->aim_end, 0);
        if (p->scanning_sounds) original::end_flying_sound(&w->aim_sound, sound_in(p->scanning_sounds), &w->goal, 0, 0, 1, 0);
        return;
    }
    if (w->aim_end && !effect_runs(w->aim_end)) original::turn_effect(w->aim_end, 1);
    w->find_start();
    set_effect_place(w->aim_beam, &w->from);
    original::start_flying_sound(&w->aim_sound, sound_in(p->scanning_sounds), &w->from, 0);
    w->find_frame();
    w->find_goal(&w->goal);
    Local<Vec> way, end;
    *way = difference(w->goal, w->from);
    normalize_xzy(*way);
    const Vec ahead = w->frame.forward;
    SightManager* const sights = target_manager();
    const float distance = target_distance(sights, entity, entity->target.get());
    const int seen = has_line_of_sight(sights, entity, entity->target.get());
    const float inside = (ahead.x * x87(way->x) + ahead.z * x87(way->z)) + ahead.y * x87(way->y);
    const float cone = cosine_of_cone(w);
    if (seen && distance <= w->length && !(inside < cone)) *end = w->goal;
    else {
        w->owner->call<void>(24, &*end);
        go_ahead(w, &*end);
    }
    CastRay line;
    line.ray().from = {w->from.x, w->from.y, w->from.z, 0};
    line.ray().to = {end->x, end->y, end->z, 0};
    Found found{0, 0};
    if (first_hit(w, line, 5, false, &found)) {
        shorten(&*end, w->from, found.part);
        if (p->scanning_sounds) original::end_flying_sound(&w->aim_sound, sound_in(p->scanning_sounds), &*end, 0, found.material, 0, 0);
    }
    set_effect_place(w->aim_end, &*end);
    if (p->scanning_sounds) {
        xmn::world::PassingPlayer::note_start(reinterpret_cast<world::PassingPlayer*>(&w->aim_sound), guest::ptr<const world::PlacedSoundSet>(sound_in(p->scanning_sounds)), &w->from);
        move_sound(&w->aim_sound, sound_in(p->scanning_sounds), dt, &*end);
    }
    if (w->scorch && effect_runs(w->scorch)) original::turn_effect(w->scorch, 0);
}
}

// ---- effects
void set_effect_place(addr effect, const Vec* place) {
    float* const to = &guest::ref<float>(effect + 0x70);
    to[0] = place->x;
    to[1] = place->y;
    to[2] = place->z;
    guest::ref<uint8_t>(effect + 0x91) |= 2;
}
int effect_runs(addr effect) {
    if (const addr driver = guest::ref<addr>(effect + 0xac); driver && !port::virtual_call<int>(guest::ptr(driver), 7)) return 0;
    return guest::ref<uint32_t>(effect + 0x108) && guest::ref<int32_t>(effect + 0x10c) > 0;
}
EffectOrder* construct_named_effect_order(EffectOrder* order, const char* name, addr owner) {
    order->table = original::kEffectOrderTable;
    order->matrix = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
    order->name = zge::name_hash(0, name);
    order->definition = 0;
    order->owner = owner;
    order->cleared_80 = 0;
    original::construct_hash_entry(&order->entry);
    order->entry[2] = 0;
    order->flags = 2;
    return order;
}
static addr create_and_forget(EffectOrder& order) {
    const addr effect = create_effect(&order);
    order.table = original::kEffectOrderTable;
    if (order.owner) port::virtual_call<void>(guest::ptr(order.owner), 0, 1);
    return effect;
}
addr effect_named(const char* name) {
    Local<EffectOrder> order;
    construct_named_effect_order(&*order, name, 0);
    return create_and_forget(*order);
}
addr effect_without_place(uint32_t name, addr owner) {
    Local<EffectOrder> order;
    reinterpret_cast<zge::EffectOrder*>(&*order)->construct(name, owner);
    return create_and_forget(*order);
}
addr effect_at(uint32_t name, addr model) {
    addr owner = 0;
    if (model) {
        owner = original::figure_owner_memory();
        original::construct_figure_owner(owner, model, 0, 0);
        guest::ref<addr>(owner) = original::kFigureOwnerTable;
        guest::ref<addr>(owner + 0x1c) = model;
    }
    Local<EffectOrder> order;
    reinterpret_cast<zge::EffectOrder*>(&*order)->construct(name, owner);
    return create_and_forget(*order);
}
void set_sound_strength(FlyingSound* s, addr sound, float part) {
    if (!(part < 1) || part > 0) {
        if (!(part < 1)) part = 1;
    } else part = 0;
    const float strength = (1 - x87(part)) * guest::ref<float>(sound + 0x3c) + part;
    const addr slots = guest::to_guest(s);
    if (guest::ref<uint8_t>(slots + 4) & 1) xmn::world::VoiceSlot::set_pitch(guest::ptr<world::VoiceSlot>(slots), strength);
    if (guest::ref<uint8_t>(slots + 0xc) & 1) xmn::world::VoiceSlot::set_pitch(guest::ptr<world::VoiceSlot>(slots + 8), strength);
}

// ---- the component
RayWeapon* construct_ray_weapon(RayWeapon* w, uint32_t second_name, uint32_t bone, RayProperties* p) {
    w->bone_name = bone;
    w->marks = 0;
    w->owner = {};
    w->begin_time = w->end_time = 0;
    w->table = original::kRayWeaponTable;
    w->on = 0;
    w->figure = w->bone = 0;
    w->entity = {};
    w->touches_all = w->shown = 1;
    w->second_name = second_name;
    w->duration = p->duration;
    w->length = p->beam_length;
    w->error = p->error;
    w->spread = p->sweep_spread;
    w->delay = p->sweep_delay;
    w->acceleration = p->sweep_acceleration;
    w->growth = p->projection_speed;
    w->fires_outside_cone = p->fires_outside_cone;
    w->tracks = p->tracks;
    w->to_the_left = 0;
    w->tilt = 0;
    w->beam = w->end = w->aim_beam = w->aim_end = w->warning = w->scorch = 0;
    w->sweeps = p->sweeps;
    w->properties = to_ptr(p);
    construct_sound(&w->sound);
    FlyingSound::construct(&w->beam_sound);
    FlyingSound::construct(&w->aim_sound);
    fill_name(w->beam_name, p->effect[0] ? p->effect : "LazerBeam");
    if (p->aim_effect[0]) fill_name(w->aim_name, p->aim_effect);
    else w->aim_name[0] = 0;
    fill_name(w->end_name, p->target_effect[0] ? p->target_effect : "LazerTarget");
    w->warning_name = p->warning_effect[0] ? zge::name_hash(0, p->warning_effect) : 0;
    if (p->scorch_effect[0]) fill_name(w->scorch_name, p->scorch_effect);
    else w->scorch_name[0] = 0;
    return w;
}
void destruct_ray_weapon(RayWeapon* w) {
    w->table = original::kRayWeaponTable;
    FlyingSound::destruct(&w->aim_sound);
    FlyingSound::destruct(&w->beam_sound);
    destruct_sound(&w->sound);
    for (addr* const effect : {&w->scorch, &w->warning, &w->aim_end, &w->aim_beam, &w->end, &w->beam}) original::drop_effect(effect);
}
RayWeapon* destroy_ray_weapon(RayWeapon* w, uint32_t free) {
    destruct_ray_weapon(w);
    if (free & 1) zge::operator_delete(w);
    return w;
}
void attach_ray_weapon(RayWeapon* w, AIEntity* owner) {
    w->owner = w->entity = to_ptr(owner);
    w->figure = original::find_child(owner->model(), w->bone_name);
    if (!w->figure) w->bone = original::find_bone(original::skeleton_of(owner->model()), w->bone_name);
    w->world = guest::to_guest(zge::physics_world());
    const auto make = [](addr* effect, const char* name) { original::hold_effect(effect, effect_named(name)); };
    if (!w->end) {
        make(&w->end, w->end_name);
        original::turn_effect(w->end, 0);
    }
    if (!w->beam) {
        make(&w->beam, w->beam_name);
        original::end_effect_at(w->beam, w->end);
        original::turn_effect(w->beam, 0);
    }
    if (!w->aim_end && w->aim_name[0]) {
        make(&w->aim_end, w->end_name);
        original::turn_effect(w->aim_end, 0);
    }
    if (!w->aim_beam && w->aim_name[0]) {
        make(&w->aim_beam, w->aim_name);
        original::end_effect_at(w->aim_beam, w->aim_end);
        original::turn_effect(w->aim_beam, 1);
    }
    if (!w->scorch && w->scorch_name[0]) {
        make(&w->scorch, w->scorch_name);
        original::turn_effect(w->scorch, 0);
    }
}
void detach_ray_weapon(RayWeapon* w) {
    switch_ray_sounds(w, 0);
    for (addr* const effect : {&w->beam, &w->end, &w->aim_beam, &w->aim_end, &w->warning}) {
        if (!*effect) continue;
        --guest::ref<int32_t>(*effect + 0x10c);
        original::drop_effect(effect);
    }
}
void find_ray_start(RayWeapon* w) {
    const auto take = [w](const Vec& p) { w->from.x = p.x, w->from.y = p.y, w->from.z = p.z; };
    if (w->figure) return take(original::matrix_of_child(w->figure)->position);
    if (w->bone) {
        Local<Matrix> at;
        original::bone_matrix(original::skeleton_of(w->owner->model()), w->bone, &*at, 0);
        return take(at->position);
    }
    if (const Vec* const own = w->owner->call<const Vec*>(13)) take(*own);
    w->from.y = w->from.y - x87(0.5f);
}
void find_ray_frame(RayWeapon* w) {
    if (w->figure) w->frame = *original::matrix_of_child(w->figure);
    if (w->bone) original::bone_matrix(original::skeleton_of(w->owner->model()), w->bone, &w->frame, 0);
    else w->owner->transform(&w->frame);
}
void find_ray_goal(RayWeapon* w, Vec* to) {
    if (AIEntity* const target = guest::ptr<AIEntity>(target_of(w)); target_of(w)) {
        if (void* const hero = original::cast<void>(target, original::kCharacterType)) port::virtual_call<void>(static_cast<uint8_t*>(hero) + 0x44, 3, to);
        else if (AIEntity* const enemy = original::cast<AIEntity>(target, original::kAIEntityType)) enemy->call<void>(24, to);
        else original::middle_of(target, to);
        return;
    }
    w->owner->call<void>(24, to);
    go_ahead(w, to);
}
void switch_ray_sounds(RayWeapon* w, uint8_t on) {
    const RayProperties* const p = w->properties.get();
    if (p->projectile_sounds && on != (w->beam_sound.flags >> 1 & 1)) {
        const addr sound = sound_in(p->projectile_sounds);
        if (on) original::start_flying_sound(&w->beam_sound, sound, &w->from, 0);
        else original::end_flying_sound(&w->beam_sound, sound, &w->goal, 0, 0, 1, 0);
    }
    switch_sound_at(&w->sound, sound_in(p->sounds), &w->from, on);
}
void run_ray_weapon(RayWeapon* w, int on) {
    if (w->end) original::turn_effect(w->end, on);
    if (w->beam) original::turn_effect(w->beam, on);
    if (w->warning) original::end_effect(w->warning);
    switch_ray_sounds(w, on != 0);
}
void burn(RayWeapon* w, uint8_t on, float) {
    if (!w->shown) return;
    w->on = on;
    if (!on) return w->run(0);
    w->find_goal(&w->goal);
    w->find_start();
    w->find_frame();
    Local<Vec> way, side;
    *way = difference(w->goal, w->from);
    normalize_zyx(*way);
    const Vec& ahead = w->frame.forward;
    const float inside = (ahead.z * x87(way->z) + ahead.y * x87(way->y)) + ahead.x * x87(way->x);
    if (cosine_of_cone(w) > inside) {
        if (!w->fires_outside_cone) {
            w->run(0);
            w->on = 0;
            return;
        }
        w->owner->call<void>(24, &w->goal);
        go_ahead(w, &w->goal);
        *way = difference(w->goal, w->from);
        normalize_zyx(*way);
    }
    w->time = 0;
    if (w->sweeps) {
        *side = cross(*way, {0, -1, 0, 0});
        const x87 least = -w->error, part = random_part();
        w->tilt = part * (w->error - least) + least;
        rotate_about(&*way, &*way, &*side, w->tilt);
        w->axis = cross(*way, *side);
        w->to_the_left = int32_t(next_random()) < 0;
        if (w->to_the_left) negate(w->axis);
        rotate_about(&w->first_way, &*way, &w->axis, float(w->spread * x87(-0.5f)));
        stretch(w->first_way, w->length);
        const x87 once = w->spread / x87(w->duration), speed = once + once;
        w->first_speed = speed;
        const x87 rest = w->spread / ((w->acceleration * x87(w->duration) * 0.5f + speed) * w->duration);
        w->last_factor = rest + rest;
        w->duration = w->delay + x87(w->duration);
    }
    w->run(1);
}
void update_ray_weapon(RayWeapon* w, float dt) {
    if (near_zero(dt)) return;
    if (w->on) update_burning(w, dt);
    else update_aiming(w, dt);
}

// ---- a sound that flies with something
FlyingSound* FlyingSound::construct(FlyingSound* s) {
    for (SoundSlot& slot : s->slots) xmn::world::VoiceSlot::construct(guest::ptr<world::VoiceSlot>(guest::to_guest(&slot)));
    for (SoundSlot& slot : s->more) xmn::world::VoiceSlot::construct(guest::ptr<world::VoiceSlot>(guest::to_guest(&slot)));
    s->slot_flags &= ~1;
    s->fade_flags &= ~3;
    s->flags &= ~3;
    s->time = s->material = s->set = 0;
    s->distance = 3.40282347e+38f;
    s->link.next = s->link.previous = to_ptr(&s->link);
    return s;
}
void FlyingSound::destruct(FlyingSound* s) {
    zge::Link &link = s->link, *const next = link.next.get(), *const previous = link.previous.get();
    if (next && previous && next != &link && previous != &link) {
        next->previous = to_ptr(previous);
        previous->next = to_ptr(next);
        link.next = link.previous = to_ptr(&link);
    }
    for (SoundSlot& slot : s->more) xmn::world::VoiceSlot::forget(guest::ptr<world::VoiceSlot>(guest::to_guest(&slot)));
    for (uint32_t i = 3; i--;) xmn::world::VoiceSlot::destruct(guest::ptr<world::VoiceSlot>(guest::to_guest(&s->more[i])));
    for (uint32_t i = 2; i--;) xmn::world::VoiceSlot::destruct(guest::ptr<world::VoiceSlot>(guest::to_guest(&s->slots[i])));
}
} // namespace xmn::world
