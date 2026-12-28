#include "heroes/color_effects.h"
#include "heroes/original.h"
#include "zge/camera.h"
#include "zge/renderer.h"

namespace xmn::heroes {
using namespace original;
namespace {
zge::Camera* camera() { return guest::ptr<zge::Camera>(skeleton(the_camera()->model())); }
// What `f` does counts for the part of the picture that the effect has chosen.
template <class F> void with_choice(const ColorEffect* e, F&& f) {
    zge::set_section(camera(), e->drawing_section);
    zge::set_clears_depth(camera(), e->clears_depth);
    f();
    zge::set_section(camera(), 0);
    zge::set_clears_depth(camera(), 0);
}
template <class T> void append(PhysicsArray<Ptr<T>>* to, T* what) {
    if (uint32_t(to->count) == to->most()) grow_array(to, sizeof(Ptr<T>));
    to->data.get()[to->count++] = keep(what);
}
}
ColorEffect* ColorEffect::create() {
    table = kColorEffectTable;
    kind = Once;
    runs = clears_depth = drawing_section = 0;
    name = next = usual_next = effect = 0;
    set = last_set = {};
    seconds = usual_seconds = time = blend_seconds = usual_blend_seconds = varies = 0;
    first.bytes = now.bytes = last.bytes = sizeof(ScreenColors);
    return this;
}
ColorEffect* ColorEffect::release(uint8_t frees) {
    table = kColorEffectTable;
    if (effect) remove_screen_effect(effect);
    if (frees & 1) zge::operator_delete(this);
    return this;
}
void ColorEffect::vary() {
    static const float kPart = 4.65661287e-10f;
    const x87 more = x87(int32_t(next_random() & 0x7fffffff)) * kPart * varies;
    if (!(more > 0)) return;
    const auto brighten = [&](uint8_t (&to)[4], const uint8_t (&from)[4]) {
        for (uint32_t i = 0; i < 4; ++i) to[i] = uint8_t(std::min(uint32_t(from[i]) + uint8_t(int64_t(x87(int32_t(from[i])) * more)), 255u));
    };
    brighten(first.from, set->colors.from);
    brighten(first.to, set->colors.to);
    brighten(last.from, last_set->colors.from);
    brighten(last.to, last_set->colors.to);
}
void ColorEffect::stop() {
    runs = 0;
    with_choice(this, [&] {
        remove_screen_effect(effect);
        effect = 0;
    });
}
void start_color_effect(ColorEffect* e) {
    e->seconds = e->usual_seconds;
    e->blend_seconds = e->usual_blend_seconds;
    e->runs = 1;
    e->time = 0;
    e->next = e->usual_next;
    e->first = e->now = e->set->colors;
    e->last = e->last_set->colors;
    e->now.bytes = sizeof(ScreenColors);
    with_choice(e, [&] {
        if (e->effect) remove_screen_effect(e->effect);
        e->effect = make_screen_effect("Saturation"_id, &e->now);
    });
}
ColorSet* find_color_set(uint32_t name) {
    for (int32_t i = 0; i < color_sets->count; ++i)
        if (ColorSet* const s = color_sets->data.get()[i].get(); s->name == name) return s;
    return nullptr;
}
ColorEffect* find_color_effect(uint32_t name) {
    for (int32_t i = 0; i < color_effects->count; ++i)
        if (ColorEffect* const e = color_effects->data.get()[i].get(); e->name == name) return e;
    return nullptr;
}
void start_color_effect_named(uint32_t name) {
    if (ColorEffect* const e = find_color_effect(name)) start_color_effect(e);
}
void change_color_effect(uint32_t name, uint32_t set, float seconds, uint32_t next) {
    ColorEffect* const e = find_color_effect(name);
    if (!e || !e->runs) return;
    if (!set) return e->stop();
    const ColorSet* const to = find_color_set(set);
    e->first = e->now;
    e->last = to->colors;
    e->blend_seconds = e->seconds = seconds;
    e->time = 0;
    e->next = next;
}
void add_color_set(const ColorSet* s) {
    if (find_color_set(s->name)) return;
    auto* const made = static_cast<ColorSet*>(zge::operator_new(sizeof(ColorSet)));
    *made = *s;
    append(&*color_sets, made);
}
void add_color_effect(const ColorEffectDefinition* d) {
    if (d->kind != ColorEffect::Once && d->kind != ColorEffect::Blends) return;
    const bool blends = d->kind == ColorEffect::Blends;
    ColorSet *const first = blends ? find_color_set(d->set) : nullptr, *const last = blends ? find_color_set(d->last_set) : nullptr;
    auto* const e = static_cast<ColorEffect*>(zge::operator_new(sizeof(ColorEffect)));
    if (e) e->create();
    e->name = d->name;
    e->drawing_section = d->drawing_section;
    e->clears_depth = d->clears_depth & 1;
    e->next = d->next;
    e->kind = ColorEffect::Kind(d->kind);
    e->seconds = d->seconds;
    if (blends) {
        e->usual_next = d->next;
        e->usual_seconds = d->seconds;
        e->blend_seconds = e->usual_blend_seconds = d->blend_seconds;
        e->set = keep(first);
        e->last_set = keep(last);
        e->vary();
    } else {
        e->set = keep(find_color_set(d->set));
        e->now = e->set->colors;
    }
    append(&*color_effects, e);
}
void update_color_effects(float seconds) {
    for (int32_t i = 0; i < color_effects->count; ++i) {
        ColorEffect* const e = color_effects->data.get()[i].get();
        if (!e->runs) continue;
        if (e->kind == ColorEffect::Once) {
            const x87 left = x87(e->seconds) - seconds;
            e->seconds = float(left);
            if (left < 0) e->stop();
            continue;
        }
        if (e->kind != ColorEffect::Blends) continue;
        e->time = float(x87(seconds) + e->time);
        if (e->time > e->seconds) {
            e->stop();
            if (ColorEffect* const next = find_color_effect(e->next)) {
                next->vary();
                next->first = next->now = e->now;
                start_color_effect(next);
            }
        } else if (e->time < e->blend_seconds) {
            const x87 part = x87(e->time) / e->blend_seconds;
            const auto blend = [&](uint8_t (ScreenColors::* c)[4]) {
                for (uint32_t k = 0; k < 4; ++k) {
                    const int32_t from = (e->first.*c)[k], to = (e->last.*c)[k];
                    (e->now.*c)[k] = uint8_t(int64_t(x87(to - from) * part + x87(from)));
                }
            };
            blend(&ScreenColors::from);
            blend(&ScreenColors::to);
            blend(&ScreenColors::color);
            e->now.bytes = sizeof(ScreenColors);
            e->now.strength = float((x87(e->last.strength) - e->first.strength) * part + e->first.strength);
            with_choice(e, [&] { change_screen_effect(e->effect, &e->now); });
        }
    }
}
void remove_color_effects() {
    for (int32_t i = 0; i < color_sets->count; ++i) {
        zge::operator_delete(color_sets->data.get()[i].get());
        color_sets->data.get()[i] = {};
    }
    clear_array(&*color_sets);
    for (int32_t i = 0; i < color_effects->count; ++i) {
        Ptr<ColorEffect>& e = color_effects->data.get()[i];
        if (e && e->runs) e->stop();
        if (e) port::virtual_call<void>(e.get(), 0, 1u);
        e = {};
    }
    clear_array(&*color_effects);
}
} // namespace xmn::heroes
