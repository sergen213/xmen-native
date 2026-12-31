#include "zge/level.h"
#include "zge/node_looks.h"
#include "zge/director.h"
#include "zge/animation_script.h"
#include "zge/libraries.h"
#include "heroes/camera.h"
#include "zge/camera.h"
#include "heroes/geometry.h"
#include "heroes/hero_parts.h"
#include "heroes/original_cameras.h"
#include "heroes/original_scenes.h"
#include "zge/runtime_types.h"
#include "zge/camera.h"
#include "world/original.h"
#include <algorithm>

namespace xmn::heroes {
using namespace original;
using namespace geometry;
namespace {
const float kZero = 0, kOne = 1, kNothing = 9.99999975e-06f, kFull = 255;
constexpr Matrix kStraight{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
int32_t whole(x87 v) { return int32_t(float(v)); }
bool is_none(float v) { return zge::absolute(v) < kNothing; }

// Begins or ends what belongs to a behaviour, everything once: while it does so the list may change.
template <class F, class G> void for_each_modifier(CameraBehaviour* b, F&& visit, G&& goes_on) {
    int32_t count = b->modifiers.count;
    if (uint32_t(count) < 1) return;
    zge::PointerArray* const done = zge::create_array(uint32_t(count));
    for (uint32_t i = 0; i < uint32_t(count);) {
        CameraModifier* const m = b->modifiers.data.get()[i].get();
        const auto *const first = done->items.get(), *const last = first + done->count;
        if (std::find_if(first, last, [&](const auto& p) { return p.get() == m; }) == last) {
            visit(m);
            zge::append(done, m);
        }
        if (!goes_on()) break;
        if (b->modifiers.count == count) ++i;
        else {
            i = 0;
            count = b->modifiers.count;
        }
    }
    zge::destroy(done);
}
struct MotionBlur {                                // settings of the effect on the screen
    uint32_t bytes, camera;
    uint8_t strength, unknown_09, spare_0a[2];
    uint32_t color;
    float set_only_10, set_only_14, unknown_18, unknown_1c;
    uint8_t unknown_20, spare_21[3];
    uint32_t set_only_24;
    float set_only_28, set_only_2c, unknown_30, unknown_34;
};
static_assert(sizeof(MotionBlur) == 0x38);
void describe_blur(MotionBlur* b, GameCamera* c) {
    b->bytes = sizeof *b;
    b->camera = skeleton(c->model());
    b->strength = c->blur_strength;
    port::garbage(b->spare_0a, sizeof b->spare_0a);
    b->color = 0xffffff;
    b->set_only_10 = b->set_only_14 = 1;
    port::garbage(b->spare_21, sizeof b->spare_21);
    b->set_only_24 = 0x80808080;
    b->set_only_28 = b->set_only_2c = 1;
}
}

// ---- whom it follows --------------------------------------------------------------------------------------------------------------------
void CameraTarget::clear() {
    entity = {};
    is_hero &= ~1u;
    updated = 0;
    place = on_ground = {};
    height = 0;
}
void CameraTarget::update(float, const GameCamera* c) {
    updated = *step_number;
    const float raised = c->hero() ? height_of(c->hero()) : 0;
    Entity* const e = is_hero & 1 ? entity.get() : nullptr;
    const auto is_in_air = [&] { return port::virtual_call<uint32_t>(e, 63) != 0; };
    const float unset = port::undefined_number();
    Vector now{unset, unset, unset, 0};
    if (e) {
        if (const Vector* const p = e->position()) put(&now, *p);
        now.y = float(x87(now.y) - raised);
        if (!is_in_air()) put(&last_ground, now);
    } else {
        now = {};
        if (const Vector* const p = entity->position()) put(&now, *p);
    }
    put(&place, now);
    put(&on_ground, now);
    if (e && is_in_air()) on_ground.y = last_ground.y;
}
void GameCamera::follow(Entity* e, float height) {
    if (target_count >= std::size(targets)) return;
    CameraTarget& t = targets[target_count];
    t.entity = keep(e);
    if (!target_count) {
        const bool is_hero = e && zge::dynamic_cast_to(e, kEntityType, type_of(Kind::Character));
        t.is_hero = (t.is_hero & ~1u) | uint32_t(is_hero);
    }
    t.height = height;
    ++target_count;
}
void GameCamera::forget(Entity* e) {
    for (uint32_t i = 0; i < target_count; ++i) {
        if (targets[i].entity.get() != e) continue;
        CameraTarget& last = targets[target_count - 1];
        targets[i].entity = last.entity;
        last.clear();
        --target_count;
        return;
    }
}
Entity* GameCamera::target(uint32_t which) const { return targets[std::min(which, 1u)].entity.get(); }
Hero* GameCamera::hero() const { return target_count && targets[0].is_hero & 1 ? static_cast<Hero*>(targets[0].entity.get()) : nullptr; }
uint8_t GameCamera::follows(const Entity* e) const {
    for (uint32_t i = 0; i < target_count; ++i)
        if (targets[i].entity.get() == e) return 1;
    return 0;
}
x87 GameCamera::height_of_hero() const {
    Hero* const h = hero();
    return h ? height_of(h) : kZero;
}
void GameCamera::middle(Vector* to, uint8_t on_ground) {
    const auto place = [&](CameraTarget& t) -> const Vector& {
        if (t.updated != *step_number) t.update(0, this);
        return on_ground ? t.on_ground : t.place;
    };
    *to = {};
    for (uint32_t i = 0; i < target_count; ++i) {
        const Vector& p = place(targets[i]);
        put(to, {float(x87(p.x) + to->x), float(x87(p.y) + to->y), float(x87(p.z) + to->z), 0});
    }
    if (target_count > 1) scale(to, kOne / x87(target_count));
    if (target_count <= 1 || !(farthest > 0)) return;
    const Vector first = place(targets[0]), away = between(first, *to);
    const float distance = float(zge::square_root(x87(away.z) * away.z + x87(away.y) * away.y + x87(away.x) * away.x));
    if (is_none(distance) || !(distance > farthest)) return;
    const x87 part = x87(farthest) / distance;
    const float y = float(part * away.y), z = float(part * away.z);
    put(to, {float(part * away.x + first.x), float(x87(y) + first.y), float(x87(z) + first.z), 0});
}
x87 GameCamera::distance_for(int16_t angle) {
    static const float kPerUnit = 9.58738019e-05f;
    if (target_count != 2) return kZero;
    const StackObject<Vector> between_both;
    middle(between_both.get(), 1);
    CameraTarget& first = targets[0];
    if (first.updated != *step_number) first.update(0, this);
    const float x = float(x87(between_both->x) - first.on_ground.x);
    const x87 y = x87(between_both->y) - first.on_ground.y, z = x87(between_both->z) - first.on_ground.z;
    const float half = float(zge::square_root(z * z + y * y + x87(x) * x));
    x87 slope = x87(int32_t(int16_t(angle / 2))) * kPerUnit;
    asm volatile("fptan; fstp %%st(0)" : "+t"(slope) : : "fpsr", "st(1)");
    const float tangent = float(slope);
    if (tangent == 0 || half == 0) return kZero;
    return x87(half) / tangent;
}

// ---- behaviours -------------------------------------------------------------------------------------------------------------------------
void CameraBehaviour::remove(CameraModifier* m) {
    Ptr<CameraModifier>* const all = modifiers.data.get();
    int32_t i = 0;
    while (i < modifiers.count && all[i].get() != m) ++i;
    if (i >= modifiers.count) i = -1;              // the original writes in front of the list then
    all[i] = all[--modifiers.count];
    port::virtual_call<void>(m, 6, this);
}
CameraModifier* CameraModifier::release(uint32_t how) {
    table = kModifierTable;
    if (how & 1) zge::operator_delete(this);
    return this;
}
void GameCamera::begin(CameraBehaviour* b) {
    b->begin();
    for_each_modifier(b, [&](CameraModifier* m) { m->begin(this, b); }, [] { return true; });
}
void GameCamera::end(CameraBehaviour* b) {
    b->end();
    for_each_modifier(b, [&](CameraModifier* m) { m->end(this, b); }, [] { return true; });
}
void GameCamera::push(CameraBehaviour* b) {
    ++behaviour_count;
    int32_t below = int32_t(behaviour_count) - 2;
    for (; below >= 0 && behaviours[below]->priority < b->priority; --below) behaviours[below + 1] = behaviours[below];
    if (below >= 0 && below == int32_t(behaviour_count) - 2) end(behaviours[below].get());
    behaviours[below + 1] = keep(b);
    begin(b);
}
void GameCamera::pop() {
    if (!behaviour_count) return;
    --behaviour_count;
    CameraBehaviour* const b = behaviours[behaviour_count].get();
    behaviours[behaviour_count] = {};
    end(b);
    if (behaviour_count) begin(top());
    if (b) b->release();
}
void reset_view_camera() {
    GameCamera* const view = original::the_camera();
    zge::set_camera_kind(guest::ptr<zge::SceneObject>(port::virtual_call<addr>(view, 6)), 0);
    original::the_camera()->pop();
}
void GameCamera::clear() {
    while (behaviour_count) pop();
}
uint32_t GameCamera::remove(CameraBehaviour* b) {
    int32_t i = int32_t(behaviour_count) - 1;
    while (i >= 0 && behaviours[i].get() != b) --i;
    if (i < 0) return 0;
    const bool was_top = i + 1 == behaviour_count;
    std::copy(&behaviours[i + 1], &behaviours[behaviour_count] + 1, &behaviours[i]); // with the empty place behind them
    --behaviour_count;
    end(b);
    if (was_top && behaviour_count) begin(top());
    return 1;
}
void GameCamera::replace(CameraBehaviour* b, uint8_t keep_others) {
    if (!keep_others) clear();
    push(b);
}
void GameCamera::clear_if(uint32_t, uint8_t yes) {
    if (yes) clear();
}
CameraBehaviour* GameCamera::below(const CameraBehaviour* b) const {
    for (int32_t i = int32_t(behaviour_count) - 1; i >= 1; --i)
        if (behaviours[i].get() == b) return behaviours[i - 1].get();
    return nullptr;
}

// ---- life -------------------------------------------------------------------------------------------------------------------------------
GameCamera* GameCamera::construct(Entity* follows_) {
    constexpr uint32_t kFadedRoom = 0x10;
    construct_entity(reinterpret_cast<Hero*>(this));
    table = kGameCameraTable;
    for (CameraTarget& t : targets) t.clear();
    behaviour_count = 0;
    owned_object = {};
    blur = 0;
    farthest = 0;
    flags &= ~uint32_t(Blurs | Fades);
    zge::create(faded(), kFadedRoom);
    target_count = 0;
    std::fill(std::begin(behaviours), std::end(behaviours), Ptr<CameraBehaviour>{});
    depth_of_field = 0;
    depth_part = 1;
    depth_number_70 = 500;
    depth_number_74 = 0;
    depth_color = 0xffffffff;
    since_teleport = 0;
    set_model(reinterpret_cast<Hero*>(this), guest::to_guest(zge::make_camera_object(1)));
    restart_poses(scene_object_of(this));
    set_position(&*origin);
    set_orientation(guest::ptr<const Matrix>(kIdentity));
    set_angle(model(), 0x2aaa);
    if (follows_) follow(follows_, 0);
    let_fade(1);
    caster = {};
    return this;
}
void GameCamera::destroy_camera() {
    table = kGameCameraTable;
    stop();
    zge::destroy(faded());
    if (void* const o = owned_object.get()) {
        port::virtual_call<void>(o, 0, 1u);
        owned_object = {};
    }
    if (scene_object) {
        const uint32_t o = scene_object_of(this);
        set_model(reinterpret_cast<Hero*>(this), 0);
        delete_poses(o);
        zge::destroy_loaded<zge::LoadedObject::CameraObject>(guest::ptr<zge::SceneObject>(o));
    }
    table = kCameraEntityTable;
    destroy_entity(reinterpret_cast<Hero*>(this));
}
GameCamera* GameCamera::release(uint32_t how) {
    destroy_camera();
    if (how & 1) zge::operator_delete(this);
    return this;
}
void GameCamera::enter_level() {
    if (*front_end) return;
    set_name(reinterpret_cast<Hero*>(this), guest::ptr<const char>(kCameraText));
    add_to_scene(scene_objects(), reinterpret_cast<Hero*>(this));
}
void GameCamera::leave_level() {
    if (!*front_end) remove_from_scene(scene_objects(), reinterpret_cast<Hero*>(this));
}
Caster* construct_camera_caster(Caster* c, uint32_t margin, uint32_t filter) {
    const StackObject<zge::Box> unit;
    unit->high = {1, 1, 1, 1};
    return guest::ptr<Caster>(make_caster(guest::to_guest(c), &unit->low, &unit->high, margin, filter));
}
void destroy_camera_caster(Caster* c) {
    if (uint8_t* const p = c->phantom.get()) {
        remove_phantom(physics(), p);
        guest::ptr<PhysicsObject>(guest::to_guest(c->phantom.get()))->release();
    }
    c->end();
    c->table = kEndedRayHitsTable;
}
void GameCamera::start() {
    constexpr uint32_t kColors = 7, kNumbers = 5, kBytes = 2, kBits = 1;
    struct Colors { uint32_t fog, background, other; };
    const uint32_t c = skeleton(model());
    const StackObject<Colors> colors;
    *colors = {0x18707070, 0x80000000, 0x80202020};
    uint32_t mode = zge::level_mode(c);
    float far = 1000, fog_near = 170, fog_far = 250, level_number = 1;
    uint8_t level_flag = 1;
    if (const zge::ScenePoint* const globals = zge::find_place("Globals"_id, 0, 0)) {
        const uint32_t p = globals->values;
        zge::color_property(p, kColors, 4, &colors->background);
        zge::color_property(p, kColors, 8, &colors->fog);
        zge::color_property(p, kColors, 0x64, &colors->other);
        mode = zge::flag_property(p, kBytes, 0x68);
        fog_near = float(zge::number_property(p, kNumbers, 0x10));
        fog_far = float(zge::number_property(p, kNumbers, 0x14));
        far = float(zge::number_property(p, kNumbers, 0x18));
        level_number = float(zge::number_property(p, kNumbers, 0x7c));
        level_flag = zge::has_property(p, kBits, 0x2e0);
        reinterpret_cast<uint8_t*>(&colors->fog)[3] = uint8_t(whole(zge::number_property(p, kNumbers, 0xc)));
        if (depth_of_field) {
            remove_screen_effect(depth_of_field);
            depth_of_field = 0;
        }
        const x87 depth = zge::number_property(p, kNumbers, 0x6c);
        depth_part = float(depth);
        depth_part = depth < kOne ? depth > kZero ? float(depth) : 0 : 1;
        depth_number_70 = float(zge::number_property(p, kNumbers, 0x70));
        depth_number_74 = float(zge::number_property(p, kNumbers, 0x74));
        zge::color_property(p, kColors, 0x78, &depth_color);
        if (zge::has_property(p, kBits, 0x2e1)) start_depth_of_field();
    }
    if (mode > 2) mode = 1;
    set_background_color(c, &colors->background);
    set_fog_color(c, &colors->fog);
    set_far(c, far);
    set_fog_near(c, fog_near);
    set_fog_far(c, fog_far);
    set_level_flag(c, level_flag);
    zge::set_level_color(c, &colors->other);
    zge::set_level_mode(c, mode);
    *far_clip = far;
    zge::set_sort_bias_scale(level_number);
    keep_fog(c);
    if (!caster) caster = {allocate_named(0x1e0, 0x701, kCasterText)};
    if (caster) caster = keep(construct_camera_caster(caster.get(), 0, 6));
}
void GameCamera::stop() {
    if (Caster* const c = caster.get()) {
        destroy_camera_caster(c);
        free_block(caster.value);
        caster = {};
    }
    if (depth_of_field) {
        remove_screen_effect(depth_of_field);
        depth_of_field = 0;
    }
    for (zge::HashEntry* e = zge::first(faded()); e;) {
        auto* const f = static_cast<FadedObject*>(e);
        e = zge::following(faded(), e);
        zge::remove(faded(), f);
        f->alpha = 0xff;
        set_alpha(f->object, f->object + 0x130, 0xff, 1);
        zge::operator_delete(f);
    }
}
uint32_t GameCamera::receive_message(uint32_t message, addr arguments) {
    constexpr uint32_t kEndGame = 0x27c0cb4, kPassOn = 0x8e0c244, kAnswersOne = 0x8e0c245;
    switch (message) {
    case kEndGame:
        zge::set_script_camera(model());
        zge::run_named_script(arguments, 0);
        enter_game_state(4);
        return 1;
    case kPassOn: {
        struct Passed { Ptr<GameCamera> from; uint32_t data; };
        const addr fields = guest::ref<addr>(arguments + 4);
        uint8_t* const objects = scene_objects();
        Entity* const to = object_of_level(objects, name_field(fields, "MSGOBJECT"_id));
        const uint32_t id = name_field(fields, "MESSAGEID"_id);
        const StackObject<Passed> passed;
        *passed = {keep(this), name_field(fields, "MSGDATA"_id)};
        if (to) to->receive(id, guest::to_guest(passed.get()));
        return 1;
    }
    case kAnswersOne: return 1;
    default: return 0;
    }
}

// ---- pictures ---------------------------------------------------------------------------------------------------------------------------
void GameCamera::stop_blur() {
    flags &= ~uint32_t(Blurs);
    if (!blur) return;
    remove_screen_effect(blur);
    blur = 0;
}
void GameCamera::set_blur(uint8_t strength) {
    if (!(flags & Blurs) || !blur) return;
    blur_strength = strength;
    const StackObject<MotionBlur> b;
    describe_blur(b.get(), this);
    change_screen_effect(blur, b.get());
}
void GameCamera::start_blur(uint8_t strength) {
    stop_blur();
    flags |= Blurs;
    blur_strength = strength;
    const StackObject<MotionBlur> b;
    describe_blur(b.get(), this);
    blur = make_screen_effect("FSMotionBlur"_id, b.get());
}
FadedObject* FadedObject::construct(GameCamera* c, addr object_, float fade_out_, float fade_in_, float delay_, uint8_t least_) {
    zge::create(static_cast<zge::HashEntry*>(this));
    camera = keep(c);
    time = 0;
    fade_out = fade_out_;
    fade_in = fade_in_;
    delay = delay_;
    object = object_;
    alpha = 0xff;
    least = least_;
    key = guest::ref<uint32_t>(object_ + 0x10);
    return this;
}
void GameCamera::let_fade(uint32_t on) {
    const uint32_t was_on = flags >> 1 & 1;
    if (was_on == on) return;
    if (was_on) while (zge::HashEntry* const e = zge::first(faded())) zge::operator_delete(e);
    flags = (flags & ~uint32_t(Fades)) | (on << 1 & Fades);
}
void GameCamera::update_fades(float seconds) {
    static const float kNear = 2.25f;
    if (!(flags & Fades)) return;
    const auto entry_of = [&](addr object) { return static_cast<FadedObject*>(zge::find(faded(), guest::ref<uint32_t>(object + 0x10))); };
    const auto add = [&](addr object, float fade_out, float fade_in, float delay, uint8_t least) {
        void* const room = zge::operator_new(sizeof(FadedObject));
        zge::insert(faded(), room ? static_cast<FadedObject*>(room)->construct(this, object, fade_out, fade_in, delay, least) : nullptr);
    };
    const auto stay_hidden = [](FadedObject* f) { f->time = f->fade_out < f->time ? f->fade_out : f->time; };
    bool follows_hero = false;
    for (uint32_t i = 0; i < target_count; ++i) {
        Entity* const to = target(i);
        if (targets[i].is_hero & 1) follows_hero = true;
        if (!to || !caster) continue;
        const addr shape = model_of(to);
        const StackObject<Ray> ray;
        const float unset = port::undefined_number();
        ray->from = ray->to = {unset, unset, unset, 0};
        if (const Vector* const p = position()) put(&ray->from, *p);
        if (const Vector* const p = to->position()) put(&ray->to, *p);
        ray->filters[0] = 1;
        ray->filter = 6;
        if (!caster->done) {
            caster->prepare(&ray->from, &ray->to);
            caster->cast(ray.get());
        }
        const auto square = [](float a, float b) { const float d = b - a; return d * d; };
        const float x = square(ray->from.x, ray->to.x), y = square(ray->from.y, ray->to.y), z = square(ray->from.z, ray->to.z);
        const float distance = zge::square_root_sse(z + (y + x));

        const int32_t count = caster->found.count;
        for (int32_t k = 0; k < count; ++k) {
            Collidable* const what = caster->found.data.get()[k].what.get();
            auto* const e = guest::ptr<Entity>(entity_of(what));
            const addr object = e ? model_of(e) : object_behind(what);
            if (!object || object == shape) continue;
            if (FadedObject* const f = entry_of(object)) stay_hidden(f);
            else if (can_fade(object)) add(object, fade_out_time, fade_in_time, fade_in_delay, least_alpha);
        }
        if (!shape) continue;
        FadedObject* const f = entry_of(shape);
        if (distance <= kNear) {
            if (f) stay_hidden(f);
            // The original mixes the three times up: the delay stands where the time to disappear belongs.
            else {
                can_fade(shape);
                add(shape, character_delay, character_out_time, character_in_time, character_least_alpha);
            }
        } else if (f) {
            const x87 shown = x87(f->delay) + f->fade_out;
            if (shown > f->time) f->time = float(shown);
        }
    }

    const auto step = [&](float whole_time) { return is_none(whole_time) ? 0xff : whole(x87(seconds) / whole_time * kFull); };
    for (zge::HashEntry* e = zge::first(faded()); e;) {
        auto* const f = static_cast<FadedObject*>(e);
        e = zge::following(faded(), e);
        int32_t alpha = f->alpha;
        const int32_t least = f->least;
        if (f->time < f->fade_out) {
            alpha -= step(f->fade_out);
            if (alpha <= least) f->time = f->fade_out;
        } else {
            const x87 waits = x87(f->fade_out) + f->delay;
            const float end = float(x87(f->fade_in) + waits);
            if (f->time > end) {
                f->alpha = 0xff;
                set_alpha(f->object, f->object + 0x130, 0xff, 1);
                zge::remove(faded(), f);
                zge::operator_delete(f);
                continue;
            }
            if (x87(f->time) > waits) {
                alpha += step(f->fade_in);
                if (alpha >= 0xff) f->time = end;
            }
        }
        if (!fades_not_in_hero_view() || !follows_hero) {
            alpha = std::max(std::min(alpha, 0xff), int32_t(f->least));
            f->alpha = uint8_t(alpha);
            set_alpha(f->object, f->object + 0x130, uint32_t(alpha), 1);
        }
        f->time = float(x87(seconds) + f->time);
    }
}

// ---- moving -----------------------------------------------------------------------------------------------------------------------------
void GameCamera::update(float seconds) {
    if (!*front_end) {
        const uint32_t state = *guest::ref<Ptr<uint32_t>>(guest::to_guest(the_level()) + 8);
        if (state == 5 || state == 3) return;
    }
    for (uint32_t i = 0; i < target_count; ++i) targets[i].update(seconds, this);
    struct Found { Vector place; uint32_t angle; };
    const StackObject<Found> found;
    const StackMatrix axes;
    found->angle = 0x2aaa;
    *axes.get() = kStraight;
    auto* const angle = reinterpret_cast<int16_t*>(&found->angle);
    CameraBehaviour* const b = top();
    if (Caster* const c = caster.get()) {
        c->found.count = 0;
        guest::ref<float>(guest::to_guest(c) + 4) = 1;
        c->done = 0;
    }
    b->update(seconds, &found->place, axes.get(), angle);
    const auto is_top = [&] { return behaviour_count && top() == b; };
    if ((!*scene_runs || *film_ends) && is_top()) for_each_modifier(b, [&](CameraModifier* m) { m->change(this, b, seconds, &found->place, axes.get(), angle); }, is_top);
    set_position(&found->place);
    set_orientation(axes.get());
    if (!keeps_angle() && uint16_t(angle_of_camera(skeleton(model()))) != uint16_t(found->angle)) set_angle(model(), int32_t(found->angle));
    if (!*scene_runs) update_fades(seconds);
    if (since_teleport != 0) {
        const x87 left = x87(since_teleport) - seconds;
        since_teleport = left > kZero ? float(left) : 0;
    }
}
void GameCamera::jump() {
    CameraBehaviour* const b = behaviour_count ? top() : nullptr;
    if (b) b->jump();
    else jump_behind_hero();
}
// One metre behind him, with his axes. While it goes there it has a behaviour that does nothing.
void GameCamera::jump_behind_hero() {
    Hero* const h = hero();
    if (!h) return;
    Mover* const m = h->mover.get();
    const StackObject<CameraBehaviour> none;
    none->start_as(this, 0x80);
    none->table = kNoBehaviourTable;
    push(none.get());
    const StackObject<Vector> behind;
    *behind = between(m->axes.row[2], m->place);
    behind->w = port::undefined_number();
    set_position(behind.get());
    set_orientation(&m->axes);
    remove(none.get());
    none->table = kNoBehaviourTable;
    destroy_camera_behaviour(guest::to_guest(none.get()));
}
void GameCamera::read_upright(Matrix* to) {
    constexpr uint16_t kEighth = 0x2000;
    const StackMatrix now;
    read_orientation(now.get());
    *to = kStraight;
    Vector &right = to->row[0], &down = to->row[1], &ahead = to->row[2];
    const Matrix& m = *now.get();
    // Who looks steeply up or down looks to where the top of his head or his feet are.
    if (uint16_t(angle_of_cosine(float(zge::absolute(m.row[2].y)))) > kEighth) put(&ahead, m.row[2]);
    else put(&ahead, {float(-x87(m.row[1].x)), float(-x87(m.row[1].y)), float(-x87(m.row[1].z)), 0});
    right = cross(down, ahead);
    make_unit(&right, x87(right.x) * right.x + x87(right.y) * right.y + x87(right.z) * right.z);
    ahead = cross(right, down);
}
void GameCamera::describe_depth_of_field(DepthOfField* to) {
    static const float kMost = 255;
    std::memset(static_cast<void*>(to), 0, sizeof *to);
    to->size = sizeof *to;
    to->strength = uint8_t(zge::whole_towards_zero(x87(depth_part) * kMost));
    to->version = sizeof *to;
    to->number_70 = depth_number_70;
    to->number_74 = depth_number_74;
    to->color = depth_color;
    to->skeleton = skeleton(model());
}
void GameCamera::start_depth_of_field() {
    if (depth_of_field) return;
    const StackObject<DepthOfField> d;
    describe_depth_of_field(d.get());
    depth_of_field = make_screen_effect("DepthOfField"_id, d.get());
}
void GameCamera::animate(uint32_t animation, uint32_t a, uint32_t b, uint32_t c, uint32_t d) { play_animation(model(), animation, a, b, c, d); }
void GameCamera::show_menu(uint32_t clears) {
    const uint32_t object = model();
    if (uint8_t(clears)) clear();
    xmn::world::original::screen()->width = 640;
    xmn::world::original::screen()->height = 480;
    // A level of this box around nothing, seen from its middle to what lies ahead.
    const port::Temporary<Vector> from, to, sector;
    *from = {0, 0, 0, 0};
    *to = {0, 0, 500, 0};
    *sector = {50, 50, 50, 0};
    const port::Temporary<zge::Box> box;
    *box = {{-100, -100, -100, 0}, {100, 100, 100, 0}}; // the original sets no fourth numbers (docs/parity.md)
    zge::create_picture_set_with_level(&*sector, &*box);
    zge::look_at(guest::ptr<zge::SceneObject>(object), &*from, &*to, 0);
}
void set_blur_from_track(uint32_t object, uint32_t, uint32_t channel, uint32_t track, float time) {
    static const float kMost = 255, kLeast = 0;
    auto* const c = static_cast<GameCamera*>(guest::ptr<Entity>(entity_of_model(object)));
    const StackObject<Vector> value;
    *value = {0, 0, 0, 0};
    if (!sample_track(&value->x, track, channel, time)) return;
    float& v = value->x;
    if (!(v < kMost)) v = kMost;
    else if (!(v > kLeast)) v = kLeast;
    const uint8_t strength = uint8_t(zge::whole_towards_zero(x87(v)));
    if (!strength) c->stop_blur();
    else if (c->flags & GameCamera::Blurs) c->set_blur(strength);
    else c->start_blur(strength);
}
void set_angle_from_track(uint32_t object, uint32_t, uint32_t channel, uint32_t track, float time) {
    static const float kPerRadian = 10430.3779f;
    auto* const e = guest::ptr<Entity>(entity_of_model(object));
    const StackObject<Vector> angle;
    angle->x = 65;
    if (!sample_track(&angle->x, track, channel, time)) return;
    const int32_t steps = whole(x87(angle->x) * kPerRadian);
    set_angle(e->model(), steps);
}
} // namespace xmn::heroes
