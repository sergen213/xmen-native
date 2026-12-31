#include "zge/animation.h"
#include "zge/material.h"
#include "zge/graphic_object.h"
#include "heroes/hero_fade.h"
#include "heroes/effects.h"
#include "world/movement.h"
#include "world/program.h"
#include "world/original.h"
#include "zge/components.h"
#include "zge/director.h"
#include "heroes/geometry.h"
#include "heroes/original.h"
#include "heroes/original_scenes.h"
#include "heroes/teleport_smoke.h"

namespace xmn::heroes {
using namespace original;
namespace {
const float kOne = 1, kNone = 0, kTenth = 0.100000001f;
}
HeroFade* HeroFade::create() {
    set_only_00 = 0;
    bursts = make_teleport_bursts();
    return this;
}
void make_hero_fade() {
    *hero_fade_state = {};
    if (!the_hero()) return;
    auto* const made = static_cast<HeroFade*>(zge::operator_new(sizeof(HeroFade)));
    if (made) hero_fade_state->particles = keep(made->create());
}
void destroy_hero_fade() {
    hero_fade_state->active = 0;
    if (HeroFade* const f = hero_fade_state->particles.get()) {
        delete_particles(f->bursts);
        zge::operator_delete(f);
    }
}
void fade_model(uint32_t model, float opacity) {
    static const float kAll = 255, kBrightness = 8;
    zge::set_opacity(guest::ptr<zge::GraphicObject>(model), opacity < kNone ? 0u : opacity > kOne ? 0xffu : uint8_t(int64_t(x87(opacity) * kAll)));
    if (opacity < kNone) opacity = 0;
    const x87 more = (kOne - x87(opacity)) * kBrightness;
    const StackObject<Vector> light;
    const float red = float(kTenth * more + kOne);
    *light = {red, red, float(more + kOne), 1};
    set_light(model, light.get());
}
void fade_hero(float to) {
    HeroFadeState& s = *hero_fade_state;
    if (guest::ref<uint32_t>(kSceneMode)) return;
    s.to = to;
    s.comes_back = to == 0;
    s.phase = to == 0 ? 3 : 2;
    Hero* const h = the_hero();
    if (!h) return;
    const uint32_t model = model_of(h);
    x87 way = x87(s.to) - s.now;
    if (to != 0) way = way / to;                   // the goal is the time, too
    s.speed = float(way);
    set_model_flag_18(model, 1);
    s.active = 1;
}
void update_hero_fade(float seconds) {
    static const float kMost = 0.600000024f;
    HeroFadeState& s = *hero_fade_state;
    if (!s.active || guest::ref<uint32_t>(kSceneMode)) return;
    bool there = false;
    const auto advance = [&](auto&& reached) {
        const x87 now = x87(s.speed) * seconds + s.now;
        s.now = float(now);
        if (!reached(now)) return;
        s.now = s.to;
        s.speed = 0;
        there = true;
    };
    if (s.speed > kNone) {
        if (s.now <= s.to) advance([&](x87 now) { return !(now < s.to); });
    } else if (s.speed <= kNone && !(s.now < s.to)) advance([&](x87 now) { return now <= s.to; });
    Hero* const h = the_hero();
    if (!h) return;
    const uint32_t model = model_of(h);
    if (s.speed == kNone || there) {
        if (s.comes_back) {
            if (model) {
                set_model_flag_18(model, 0);
                fade_model(model, 1);
                set_light(model, &*usual_light);
            }
            s.active = s.comes_back = s.phase = 0;
            return;
        }
        s.phase = 1;
    }
    if (model) fade_model(model, float(kOne - x87(s.now) * kMost));
}

// ---- pictures ---------------------------------------------------------------------------------------------------------------------------
ScreenPicture* ScreenPicture::create(const char* name) {
    *this = {};
    const addr mesh = find_mesh(type_of_text(0, name));
    if (!mesh) return this;
    node = make_mesh_node(mesh, 5);
    if (!node) return this;
    set_node_kind(node, 1);
    enable_node(node, 0, 1);
    show_node(node, 0, 1);
    return this;
}
void ScreenPicture::destroy() {
    if (node) destroy_node(node, 1);
    *this = {};
}
uint32_t ScreenPicture::hide() {
    if (!node) return 0;
    show_node(node, 0, 1);
    return 1;
}
uint32_t ScreenPicture::show(const Vector* place, float distance, uint32_t opacity) {
    if (!node) return 0;
    shown = 1;
    const x87 wanted = x87(distance) * kTenth;
    const float size = wanted < kOne ? kOne : float(wanted);
    const StackMatrix m;
    *m.get() = {{{size, 0, 0, 0}, {0, size, 0, 0}, {0, 0, size, 0}, {place->x, place->y, place->z, 1}}};
    set_node_matrix(node, m.get());
    update_node(guest::ptr<uint8_t>(node));
    show_node(node, 1, 1);
    set_node_kind(node, 1);
    zge::set_opacity(guest::ptr<zge::GraphicObject>(node), opacity);
    return 1;
}
uint32_t ScreenPicture::show_from_camera(const Vector* place, uint32_t opacity) {
    Vector eye{};
    if (const Vector* const v = the_camera()->position()) geometry::put(&eye, *v);
    const x87 x = x87(eye.x) - place->x, y = x87(eye.y) - place->y, z = x87(eye.z) - place->z;
    return show(place, float(zge::square_root(z * z + y * y + x * x)), opacity);
}

// ---- the Silver Samurai -----------------------------------------------------------------------------------------------------------------
void update_samurai_teleports(float seconds) {
    static constexpr Tuning<float> delay{0x8d5acc};
    if (!*silver_samurai) return;
    auto& all = *samurai_teleports;
    for (int32_t i = 0; i < all.count; ++i) {
        SamuraiTeleport* const t = all.data.get()[i].get();
        if (!t) continue;
        SilverSamurai& s = **silver_samurai;
        const x87 time = x87(seconds) + s.time;    // counts once for each teleport
        s.time = float(time);
        const bool appears = t->appears & 1;
        const auto at_most_one = [](x87 part) { return kOne < part ? x87(kOne) : part; };
        const auto change = [&](SamuraiTeleport::Change* c, x87 part, bool grows) {
            const float next = float((x87(c->to) - c->from) * part + c->now);
            c->now = (grows ? next < c->to : next > c->to) ? next : c->to;
        };
        if (!appears || time > delay) {
            const x87 part = at_most_one(appears ? x87(seconds) / (x87(t->seconds) - delay) : x87(seconds) / s.vanish_seconds);
            change(&t->height, part, appears);
            change(&t->width, part, !appears);
            const StackObject<Vector> size;
            *size = {t->width.now, t->height.now, t->width.now, 0};
            zge::set_scale(guest::ptr<zge::BonePose>(t->node), reinterpret_cast<const zge::Vector*>(size.get()));
        }
        mark_changed(t->model);
        refresh_pose(t->model);
        const float part = float(at_most_one(x87(seconds) / t->seconds));
        t->place.y = float((x87(t->rise_to) - t->rise_from) * part + t->place.y);
        move_model(t->model, &t->place);
        const x87 opacity = (x87(t->opacity.to) - t->opacity.from) * part + t->opacity.now;
        t->opacity.now = (appears ? opacity > t->opacity.to : opacity < t->opacity.to) ? float(opacity) : t->opacity.to;
        for (const uint32_t material : (*silver_samurai)->materials) zge::set_material_opacity(guest::ptr<zge::Material>(material), 0, 1, uint32_t(int64_t(x87(t->opacity.now))));
        if ((*silver_samurai)->time < t->seconds) continue;
        show_node(model_of(reinterpret_cast<Entity*>(silver_samurai->get())), 0, 1);
        zge::operator_delete(all.data.get()[i].get());
        all.data.get()[i] = {};
        all.data.get()[i] = all.data.get()[--all.count];
        i = std::max(i - 1, 0);
    }
}
void remove_samurai_teleports() {                  // not all: the one that takes the first place stays
    auto& all = *samurai_teleports;
    for (int32_t i = 0; i < all.count; ++i) {
        Ptr<SamuraiTeleport>& t = all.data.get()[i];
        if (!t) continue;
        zge::operator_delete(t.get());
        t = {};
        t = all.data.get()[--all.count];
        i = std::max(i - 1, 0);
    }
}
uint32_t make_locator(const char* name) {
    auto* const o = static_cast<uint8_t*>(zge::operator_new(0x40));
    if (!o) return 0;
    name_entity(o, name);
    const uint32_t at = guest::to_guest(o);
    zge::fill_bytes(o + 0x28, 0, 0x18);
    guest::ref<uint32_t>(at) = kLocatorTable;
    return at;
}
uint32_t follow_locator(Locator* l, uint32_t skipped, uint32_t) {
    if (skipped) return 0;
    const uint32_t name = guest::ref<uint32_t>(l->settings + 0xc);
    const addr objects = guest::ref<uint32_t>(xmn::world::objects_of_mode() + 0xc);
    void* const other = guest::ptr<zge::ComponentHub>(objects + 0x38)->find(name);
    auto* const self = reinterpret_cast<zge::Entity*>(l);
    if (!other) {
        auto* const figure = port::virtual_call<zge::SceneObject*>(l, 6);
        self->attach(nullptr);
        zge::destroy(figure);
        guest::ptr<zge::ComponentRegistry>(guest::ref<uint32_t>(xmn::world::objects_of_mode() + 0xc) + 4)->end(reinterpret_cast<zge::Component*>(l));
        return 1;
    }
    const port::Temporary<Vector> place;
    *place = {0, 0, 0, 0}; // the original sets neither the fourth number nor, without a place of the other one, the rest (docs/parity.md)
    if (const Vector* const p = port::virtual_call<const Vector*>(other, 13)) std::memcpy(static_cast<void*>(&*place), p, 12);
    if (l->has_offset) {
        const StackMatrix m;
        port::virtual_call<void>(other, 14, m.get());
        Vector &across = m.get()->row[0], &up = m.get()->row[1], &ahead = m.get()->row[2];
        make_one_long(&ahead);
        make_one_long(&up);
        make_one_long(&across);
        // The sums are kept with the x87's precision where the original keeps them in its registers.
        const x87 forward_x = x87(ahead.x) * l->offset[2];
        ahead.y = float(x87(ahead.y) * l->offset[2]);
        ahead.z = float(x87(ahead.z) * l->offset[2]);
        for (float* const f : {&up.x, &up.y, &up.z}) *f = float(x87(*f) * l->offset[1]);
        for (float* const f : {&across.x, &across.y, &across.z}) *f = float(x87(*f) * l->offset[0]);
        const x87 x = forward_x + place->x, y = x87(ahead.y) + place->y;
        place->z = float(x87(ahead.z) + place->z);
        place->x = float(x87(up.x) + x);
        const x87 y2 = x87(up.y) + y, z2 = x87(up.z) + place->z;
        place->x = float(x87(across.x) + place->x);
        place->y = float(x87(across.y) + y2);
        place->z = float(x87(across.z) + z2);
    }
    port::virtual_call<void>(l, 2, &*place);
    return 1;
}
void clear_unknown_5b5a10() {
    *set_only_8d5b88 = 0;
    clear_array(&*cleared_with_tracers);
}
} // namespace xmn::heroes
