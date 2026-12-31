#include "heroes/effect_bolts.h"
#include "heroes/character_effects.h"
#include "heroes/geometry.h"
#include "heroes/original.h"
#include "heroes/original_scenes.h"
#include "zge/runtime_types.h"
#include <cmath>

namespace xmn::heroes {
using namespace original;
namespace {
using geometry::put;
const float kOne = 1, kNone = 0, kHundredth = 0.00999999978f, kThousandth = 0.00100000005f, kTiny = 9.99999975e-06f;
struct ActionDefinition : ElementDefinition { uint32_t effect; float reach; uint32_t unknown_3c, definition; float pause, varies, chance; uint32_t who; };
struct BeamDefinition : ElementDefinition {
    enum Flag : uint8_t { FacesTarget = 1, IsArc = 2, KeepsShape = 4 };
    uint32_t target, texture;                      // 34
    float color[4];
    uint32_t pulses;                               // 4c: 0 or 1: the alpha goes up and down
    float pulse_frequency, pulse_strength;
    uint32_t repeats;                              // 58
    float width, far_width, far;
    float shown[2], shift_seconds[2];              // 68: of the picture: how much of it, and for a whole round
    uint32_t turns, passes, fade_in, fade_out;     // 78: fades: hundredths of the way
    uint32_t picture;                              // 88
    uint8_t flags;
    uint32_t tracer;                               // 90
};
static_assert(offsetof(BeamDefinition, width) == 0x5c && offsetof(BeamDefinition, picture) == 0x88 && offsetof(BeamDefinition, tracer) == 0x90);
struct LightningDefinition : ElementDefinition {
    enum Flag : uint8_t { OnBones = 1, Unfolds = 2, Grows = 4, AnyBones = 8, WholeOffset = 0x10, AcrossTheWay = 0x20, OnlyAbove = 0x40, OnlyBelow = 0x80 };
    static constexpr uint8_t kBones = OnBones | AnyBones;
    uint8_t flags;                                 // 34
    uint32_t target;
    float seconds_vary;                            // 3c
    uint32_t texture, columns, rows, repeats;
    float width, width_varies, color[4];           // 50
    float pulse_strength, pulse_frequency;         // 68
    uint32_t steps;
    float size[2], seconds, rate;                  // 74
    uint32_t spread;                               // 84
    float target_offset, own_offset;               // 88: most distances of the ends
    uint32_t faded_ends, count, count_varies;      // 90
    uint32_t pictures, pictures_percent;           // 9c
    float nearest;                                 // a4: to the camera
    uint32_t picture, unknown_ac, pool;            // a8
};
static_assert(offsetof(LightningDefinition, width) == 0x50 && offsetof(LightningDefinition, steps) == 0x70 && offsetof(LightningDefinition, spread) == 0x84 && offsetof(LightningDefinition, pool) == 0xb0);

x87 around_zero() {                                // a random number from -1 to 1
    static const float kUnit = 4.65661287e-10f;
    const x87 part = x87(int32_t(next_random() & 0x7fffffff)) * kUnit;
    return part + part - kOne;
}
x87 part_of_one() {
    static const float kUnit = 4.65661287e-10f;
    return x87(int32_t(next_random() & 0x7fffffff)) * kUnit;
}
x87 sine_of(x87 units) {                           // cut off to 16 bits
    static const float kUnit = 9.58738019e-05f;
    return zge::sine(x87(float(x87(int32_t(int16_t(int32_t(int64_t(units))))) * kUnit)));
}
uint8_t to_byte(x87 v) { return uint8_t(int64_t(v)); }
bool is_less(const Vector& v, float than) { return std::fabs(v.x) < than && std::fabs(v.y) < than && std::fabs(v.z) < than; }
template <class T> T* give_back(T* e, uint32_t how, zge::ClassPool& pool) {
    if (!(how & 1)) return e;
    *reinterpret_cast<zge::AnyPtr*>(e) = pool.unused;
    pool.unused = {guest::to_guest(e)};
    return e;
}
uint8_t* show_and_forget(PictureRequest* r) {
    uint8_t* const made = make_picture(r);
    r->table = kPictureRequestTable;
    if (uint32_t* const holder = r->holder.get()) port::virtual_call<void>(holder, 0, 1u);
    return made;
}
struct NamedParts { Ptr<zge::List> to; uint32_t name; };
void collect_named(EffectElement* e, zge::List* list, uint32_t name) {
    zge::clear(list);
    const StackObject<NamedParts> n;
    *n = {keep(list), name};
    port::virtual_call<void>(e->effect()->root.get(), 4, n.get());
}
EffectPart* named_part(zge::Link* l) { return guest::ptr<EffectPart>(guest::to_guest(l) - 0x34); }
// Those that a modifier of the effect has chosen come first, else all targets of the level with the name.
uint32_t look_for_targets(EffectElement* e, uint8_t* chosen, uint32_t name, Ptr<EffectPart>* to, addr visitor) {
    EffectPart* const p = e->part();
    if (chosen && guest::ref<uint32_t>(guest::to_guest(chosen) + 0x10)) {
        const StackObject<TargetQuery> q;
        *q = {0, keep(to), p->definition->reach, keep(p)};
        for_each_value(reinterpret_cast<const ValueList*>(chosen + 0x10), visitor, q.get());
        return q->count;
    }
    const Vector* const place = e->where();
    return find_targets(name, place, e->part()->definition->reach, 0, to, kMostTargets);
}
}
void for_each_value(const ValueList* l, uint32_t visitor, void* argument) {
    for (const ValueList::Node* n = l->first.get(); n;) {
        const ValueList::Node* const next = n->next.get();
        if (port::Original<uint32_t(uint32_t, void*)>::call(visitor, port::Convention::Cdecl, n->value, argument) != 1) return;
        n = next;
    }
}
uint32_t add_target_in_reach(EffectElement* e, TargetQuery* q) {
    EffectElement* const own = q->from->element.get();
    if (!e) return 1;
    const Vector* const a = e->where();
    const Vector* const b = own->where();
    const x87 x = x87(a->x) - b->x, y = x87(a->y) - b->y, z = x87(a->z) - b->z, both = x87(e->part()->definition->reach) + q->reach;
    if (both * both < z * z + y * y + x * x) return 1;
    q->to.get()[q->count++] = keep(e->part());
    return q->count < kMostTargets;
}
uint32_t add_effect_in_reach(EffectOfElement* e, TargetQuery* q) {
    if (e->holder && !port::virtual_call<uint32_t>(e->holder.get(), 7)) return 1;
    if (!e->is_ready || e->users <= 0) return 1;
    return add_target_in_reach(e->root->element.get(), q);
}

// ---- actions ----------------------------------------------------------------------------------------------------------------------------
ActionElement* ActionElement::create(const void* from) {
    zge::VfxElement::create(from);
    table = kActionElementTable;
    const ActionDefinition& d = defined_as<ActionDefinition>();
    reach = d.reach;
    definition = d.definition;
    effect_name = d.effect;
    pause = d.pause;
    varies = d.varies;
    chance = d.chance;
    time = 0;
    next = float(around_zero() * varies + pause);
    who = d.who;
    if (zge::absolute(pause) < kTiny) {            // only once
        act();
        part()->flags &= ~uint32_t(EffectPart::On);
    }
    return this;
}
ActionElement* ActionElement::release(uint32_t how) {
    table = kActionElementTable;
    end();
    return give_back(this, how, *action_elements);
}
void ActionElement::act() {
    if (who == "Hero"_id) act_on(the_hero());
    else for_all_of_kind(who, kActOnObject, guest::to_guest(this));
}
void ActionElement::update(float seconds) {
    update_modifiers(seconds);
    if (!part()->is_on()) return;
    const x87 now = x87(seconds) + time;
    time = float(now);
    if (!(now > next)) return;
    act();
    next = float(around_zero() * varies + pause + time);
}
uint32_t ActionElement::act_on(Entity* e) {
    Vector place{};
    if (const Vector* const at = e->position()) put(&place, *at);
    const StackObject<Vector> own;
    get_place(own.get());
    const auto within = [&](float v, float middle) { return v >= middle - reach && v <= middle + reach; };
    if (!within(place.x, own->x) || !within(place.y, own->y) || !within(place.z, own->z)) return 0;
    if (!(part_of_one() <= chance)) return 0;
    const StackObject<PictureRequest> r;
    request_picture(r.get(), effect_name, port::virtual_call<uint32_t>(e, 6));
    r->definition = definition;
    show_and_forget(r.get());
    return 1;
}
uint32_t act_on_object(Entity* e, ActionElement* a) {
    if (e && port::virtual_call<uint32_t>(e, 6) && a) a->act_on(e);
    return 1;
}

// ---- pictures at the ends ---------------------------------------------------------------------------------------------------------------
void EndPictures::forget_old() const {
    uint32_t kept = 0;
    for (uint32_t i = 0; i < *count; ++i)
        if (EffectOfElement* const p = pictures[i].get(); p->users > 0 && !(p->flags & EffectOfElement::Forgotten)) pictures[kept++] = keep(p);
    *count = kept;
}
void EndPictures::drop() const {
    for (uint32_t i = 0; i < *count; ++i) {
        stop_effect(guest::to_guest(pictures[i].get()));
        pictures[i] = {};
    }
    *count = 0;
}
void EndPictures::adjust(uint32_t wanted, const void* definition, uint16_t flags) const {
    if (*count > wanted) {
        for (uint32_t i = wanted; i < *count; ++i) {
            stop_effect(guest::to_guest(pictures[i].get()));
            pictures[i] = {};
        }
        *count = wanted;
    } else if (*count < wanted) {
        uint32_t made = *count;
        for (uint32_t i = *count; i < std::min(wanted, kMostTargets); ++i) {
            const StackObject<PictureRequest> r;
            request_defined_picture(r.get(), definition, nullptr);
            r->flags |= flags;
            uint8_t* const p = show_and_forget(r.get());
            pictures[made] = Ptr<EffectOfElement>{guest::to_guest(p)};
            if (p) ++made;
        }
        *count = made;
    }
}

// ---- beams ------------------------------------------------------------------------------------------------------------------------------
BeamElement* BeamElement::create(const void* from) {
    constexpr uint32_t kArcPoints = 20;
    static const float kTracerWidth = 1.5f;
    zge::VfxElement::create(from);
    table = kBeamElementTable;
    const BeamDefinition& d = defined_as<BeamDefinition>();
    for (uint32_t i = 0; i < 4; ++i) color[i] = to_byte(d.color[i]);
    target_count = 0;
    alpha = color[3];
    shift_u = shift_v = time = 0;
    mark = 0;
    points = d.flags & BeamDefinition::IsArc ? kArcPoints : 2 + (d.fade_in > 0) + (d.fade_out > 0);
    strip = {};
    tracer = {};
    if (d.tracer) {
        const StackObject<TracerRequest> r;
        *r = {0, d.tracer, d.tracer};
        tracer = keep(add_tracer(r.get(), kTracerWidth));
    } else {
        if (SpriteStrip* const s = new_sprite_strip())
            strip = keep(s->create(points, SpriteStrip::Stretched, 2, d.passes, d.turns, 1, 1, 1, d.texture, !(d.flags & BeamDefinition::KeepsShape), nullptr));
        strip->set_color(reinterpret_cast<const uint32_t*>(color));
    }
    picture_count = 0;
    collect_named(this, &named, d.target);
    chosen = Ptr<uint8_t>{guest::to_guest(running_modifier(2))};
    width = d.width;
    far_width = d.far_width;
    far = d.far;
    mark_time = 0;
    last_mark = {};
    return this;
}
namespace {
// What holds a picture is told that it is gone, and the picture that it has no users.
void let_go(Ptr<EffectOfElement>* pictures, const uint32_t& count) {
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t picture = pictures[i].value;
        if (const uint32_t holder = guest::ref<uint32_t>(picture + 0x124)) {
            guest::ref<uint32_t>(holder) = 0;
            guest::ref<uint32_t>(picture + 0x124) = 0;
        }
        pictures[i]->users = 0;
        pictures[i] = {};
    }
}
}
void BeamElement::abandon_pictures() {
    let_go(pictures, picture_count);
    picture_count = 0;
    target_count = 0;
}
void LightningElement::abandon_pictures() {
    let_go(pictures, picture_count);
    picture_count = 0;
    target_count = 0;
}
void BeamElement::forget_pictures() {
    EndPictures{pictures, &picture_count}.drop();
    target_count = 0;
}
void BeamElement::destroy() {
    table = kBeamElementTable;
    forget_pictures();
    if (SpriteStrip* const s = strip.get()) {
        s->destroy();
        free_sprite_strip(s);
    }
    if (tracer) forget_tracer(&tracer);
    end();
}
BeamElement* BeamElement::release(uint32_t how) {
    destroy();
    return give_back(this, how, *beam_elements);
}
float* BeamElement::number(uint32_t name) { return name == "BeamRadius"_id ? &width : name == "TargetRadius"_id ? &far_width : nullptr; }
void BeamElement::draw() {
    static const float kNearest = 0.0500000007f, kArcStep = 0.0526315793f, kFade = 0.142857149f;
    constexpr uint32_t kArcPoints = 20, kFadePoints = 8;
    struct Work { StripPoint ends[4]; uint32_t unknown[3]; SpriteSource source; StripPoint arc[kArcPoints]; };
    if (!part()->is_on() || !strip) return;
    const BeamDefinition& d = defined_as<BeamDefinition>();
    const StackObject<Work> w;
    StripPoint* const p = w->ends;
    w->source = {shift_u, float(x87(d.shown[0]) + shift_u), shift_v, float(x87(d.shown[1]) + shift_v), d.repeats};
    const uint32_t camera = *current_camera;
    const Matrix& eye = *matrix_of_camera(camera, 1);
    p[0].alpha = p[1].alpha = 255;                 // the fades change these for all targets that follow
    for (uint32_t i = 0; i < target_count; ++i) {
        EffectElement* const target = targets[i]->element.get();
        if (!target) continue;
        get_place(&p[0].place);
        target->get_place(&p[1].place);
        const auto depth = [&](const Vector& v) {
            const x87 z = x87(v.z) - eye.row[3].z;
            return float(z * eye.row[2].z + x87(float(x87(v.y) - eye.row[3].y)) * eye.row[2].y + x87(float(x87(v.x) - eye.row[3].x)) * eye.row[2].x);
        };
        const float near = depth(p[0].place), away = depth(p[1].place);
        if (near < kNearest && away < kNearest) continue;
        if (near < kNearest || away < kNearest) {  // cut off what lies behind the camera
            StripPoint &behind = p[near < kNearest ? 0 : 1], &seen = p[near < kNearest ? 1 : 0];
            const float there = near < kNearest ? away : near, here = near < kNearest ? near : away;
            const Vector way = geometry::between(seen.place, behind.place);
            zge::add_scaled(&behind.place, &seen.place, &way, float((x87(there) - kNearest) / (x87(there) - here)));
        }
        const x87 way_z = x87(p[1].place.z) - p[0].place.z;
        Vector way = geometry::between(p[0].place, p[1].place);
        const float length = float(zge::square_root(way_z * way.z + x87(way.y) * way.y + x87(way.x) * way.x));
        if (length < kThousandth) return;
        float end_width = width;
        if (far_width > kNone) end_width = far > kNone ? float((kOne - x87(length) / far) * (x87(width) - far_width) + far_width) : far_width;
        p[0].width = width;
        p[1].width = end_width;
        if (d.flags & BeamDefinition::IsArc) {
            StripPoint* const q = w->arc;
            const float wider = float((x87(end_width) - width) * kArcStep);
            put(&q[0].place, p[0].place);
            q[0].width = width;
            q[0].alpha = 0;
            for (uint32_t k = 1; k < kArcPoints; ++k) {
                zge::add_scaled(&q[k].place, &q[k - 1].place, &way, kArcStep);
                q[k].width = float(x87(k) * wider + width);
                const uint32_t left = kArcPoints - k;
                q[k].alpha = left > kFadePoints ? p[0].alpha : float(x87(left - 1) * p[0].alpha * kFade);
            }
            strip->set_source(&w->source, q, kArcPoints, 0, 0);
            strip->draw_stretched(camera);
            return;                                // only to the first target: the original counts both loops with one variable
        }
        if (d.fade_in || d.fade_out) {
            const float wider = float(x87(end_width) - width);
            const float whole = float(zge::square_root(x87(way.z) * way.z + x87(way.y) * way.y + x87(way.x) * way.x));
            if (whole < kHundredth) return;
            const Vector last = p[1].place;
            uint32_t n = 2;
            const x87 in = x87(int32_t(d.fade_in)) * kHundredth, in_way = in * whole;
            const float in_length = float(in_way);
            if (in_way > kHundredth && x87(whole) - kHundredth > in_length) {
                zge::add_scaled(&p[1].place, &p[0].place, &way, float(x87(in_length) / whole));
                p[1].width = float(x87(float(in)) * wider + width);
                p[0].alpha = 0;
                p[2].alpha = 255;
                n = 3;
            }
            const x87 out = x87(int32_t(d.fade_out)) * kHundredth, out_way = out * whole;
            const float out_length = float(out_way);
            if (out_way > kHundredth && x87(whole) - in_length - kHundredth > out_length) {
                zge::add_scaled(&p[n - 1].place, &last, &way, float(-(x87(out_length) / whole)));
                p[n - 1].width = float((kOne - x87(float(out))) * wider + width);
                ++n;
                p[n - 1].alpha = 0;
            }
            put(&p[n - 1].place, last);
            p[n - 1].width = end_width;
            for (uint32_t k = n; k < points; ++k) {
                put(&p[k].place, p[k - 1].place);
                p[k].width = p[k - 1].width;
                p[k].alpha = p[k - 1].alpha;
            }
        }
        strip->set_source(&w->source, p, points, 0, 0);
        strip->draw_stretched(camera);
    }
}
void BeamElement::find_all_targets() {
    target_count = 0;
    if (named.count) {
        for (zge::Link* l = named.first.get(); l; l = l->next.get())
            if (EffectPart* const p = named_part(l); p->element) targets[target_count++] = keep(p);
    } else target_count = look_for_targets(this, chosen.get(), defined_as<BeamDefinition>().target, targets, kAddEffectToBeam);
}
void BeamElement::place_picture(EffectOfElement* picture, EffectElement* target, const Vector& from, const Vector& to) {
    constexpr uint32_t kTransform = 4, kNormal = 0x165b2f1;
    const StackObject<Matrix> m;
    const StackObject<Vector> up;
    const auto stand = [&] {
        picture->place.row[0] = m->row[0];
        picture->place.row[1] = m->row[1];
        picture->place.row[2] = m->row[2];
        picture->place.row[3] = {to.x, to.y, to.z, m->row[3].w};
        picture->flags |= EffectOfElement::HasPlace;
    };
    if (const EffectValue* const v = value_of(target->modifier(kTransform), kNormal)) {
        *up = {v->vector[0], v->vector[1], v->vector[2], 0};
        if (!is_less(*up, kThousandth)) {
            put(&*up, {-up->x, -up->y, -up->z, 0});
            stand_on(&*m, &*up);
            return stand();
        }
        put(&*up, geometry::between(to, from));
        if (!is_less(*up, kThousandth)) {
            stand_on(&*m, &*up);
            put(&m->row[3], to);
            return move_picture(reinterpret_cast<uint8_t*>(picture), &*m);
        }
    } else if (defined_as<BeamDefinition>().flags & BeamDefinition::FacesTarget) {
        put(&*up, geometry::between(to, from));
        if (!is_less(*up, kThousandth)) {
            stand_on(&*m, &*up);
            return stand();
        }
    }
    put(&picture->place.row[3], to);
    picture->flags |= EffectOfElement::HasPlace;
}
void BeamElement::update(float seconds) {
    static const float kRound = 6.28318024f, kUnits = 10430.3779f, kMinus = -1;
    constexpr uint32_t kChosen = 2;
    update_modifiers(seconds);
    if (!chosen) chosen = Ptr<uint8_t>{guest::to_guest(modifier(kChosen))};
    const EndPictures ends{pictures, &picture_count};
    ends.forget_old();
    target_count = 0;
    if (!part()->is_on()) {
        if (picture_count || target_count) drop_pictures();
        return;
    }
    const BeamDefinition& d = defined_as<BeamDefinition>();
    find_all_targets();
    if (d.picture) {
        ends.adjust(target_count, guest::ptr<const void>(d.picture), d.flags & BeamDefinition::FacesTarget ? 3 : 0);
        for (uint32_t i = 0; i < picture_count; ++i) { // it goes on with what the effect of its target has
            constexpr uint32_t kShared = 3;
            const addr shared = modifier_of_part(targets[i].get(), kShared);
            if (!shared) continue;
            forget_mask(pictures[i].get());
            set_mask_definition(pictures[i].get(), guest::ref<uint32_t>(shared + 0x10));
        }
    }
    const StackObject<Vector> from, to;
    for (uint32_t i = 0; i < target_count; ++i) {
        EffectElement* const target = targets[i]->element.get();
        if (!target) continue;
        get_place(&*from);
        target->get_place(&*to);
        if (tracer) set_tracer_ends(tracer.get(), &*from, &*to);
        const x87 x = x87(last_mark.x) - to->x, y = x87(last_mark.y) - to->y, z = x87(last_mark.z) - to->z;
        if (mark_time > *beam_mark_pause || zge::square_root(x87(std::fabs(float(x * x + z * z + y * y)))) > *beam_mark_way) {
            mark_time = 0;                         // a mark on the wall would follow, but no beam has a material for it
            put(&last_mark, *to);
        }
        if (i < picture_count) place_picture(pictures[i].get(), target, *from, *to);
    }
    if (d.pulses <= 1) color[3] = to_byte(sine_of(x87(d.pulse_frequency) * time * kRound * kUnits) * d.pulse_strength + d.color[3]);
    if (strip) {
        strip->set_color(reinterpret_cast<const uint32_t*>(color));
        const auto shift = [&](float* to_, float round) {
            if (round == kNone) return;
            const x87 now = kOne / x87(round) * seconds + *to_;
            *to_ = float(now);
            if (now > kOne) *to_ = float(now - kOne);
            else if (now < kMinus) *to_ = float(now + kOne);
        };
        shift(&shift_u, d.shift_seconds[0]);
        shift(&shift_v, d.shift_seconds[1]);
    }
    time = float(x87(seconds) + time);
    mark_time = float(x87(seconds) + mark_time);
}

// ---- lightning --------------------------------------------------------------------------------------------------------------------------
namespace {
Ptr<LightningStrip> end_of(LightningElement::Ring* r) { return Ptr<LightningStrip>{guest::to_guest(r)}; } // its two words look like those of a bolt
void unlink(LightningStrip* s) {
    s->next->previous = s->previous;
    s->previous->next = s->next;
    s->next = s->previous = {};
}
void push_back(LightningElement::Ring* r, LightningStrip* s) {
    s->previous = r->last;
    s->next = end_of(r);
    r->last->next = keep(s);
    r->last = keep(s);
}
bool is_empty(LightningElement::Ring* r) { return r->first.get() == end_of(r).get(); }
}
LightningElement* LightningElement::create(const void* from) {
    zge::VfxElement::create(from);
    table = kLightningElementTable;
    const LightningDefinition& d = defined_as<LightningDefinition>();
    target_count = picture_count = 0;
    time = next = 0;
    rate = new_rate = d.rate;
    flags = 0;
    bolt_count = 0;
    pulse_frequency = d.pulse_frequency;
    pulse_strength = d.pulse_strength;
    alpha = d.color[3];
    size[0] = d.size[0];
    size[1] = d.size[1];
    collect_named(this, &named, d.target);
    for (uint32_t i = 0; i < 4; ++i) color[i] = to_byte(d.color[i]);
    bolts.first = bolts.last = end_of(&bolts);
    unused.first = unused.last = end_of(&unused);
    chosen = Ptr<uint8_t>{guest::to_guest(running_modifier(2))};
    bones = {};
    bone_count = 0;
    if (d.flags & LightningDefinition::kBones) find_bones();
    is_noted = hidden = 0;
    return this;
}
void LightningElement::find_bones() {
    struct Names { Ptr<const char> name; uint32_t other; };
    constexpr uint32_t kLine = 0x60f;
    void* const holder = effect()->holder.get();
    const uint32_t model = holder ? port::virtual_call<uint32_t>(holder, 11) : 0;
    if (!model) return;
    bones = Ptr<Bone>{allocate_draw_memory(*lightning_bone_count * sizeof(Bone), kLine, kLightningBonesText)};
    const Names* const names = guest::ptr<const Names>(kLightningBones);
    for (uint32_t i = 0; i < *lightning_bone_count; ++i) {
        const uint32_t bone = find_bone(guest::ref<uint32_t>(model + 0x38), type_of_text(0, names[i].name.get()));
        bones.get()[bone_count++] = {bone, names[i].other};
    }
}
void LightningElement::forget_pictures() {
    EndPictures{pictures, &picture_count}.drop();
    target_count = 0;
}
void LightningElement::destroy() {
    table = kLightningElementTable;
    forget_pictures();
    for (Ring* const r : {&bolts, &unused})
        while (!is_empty(r)) {
            LightningStrip* const s = r->first.get();
            unlink(s);
            s->destroy();
            free_lightning_strip(s);
        }
    if (bones) free_draw_memory(guest::to_guest(bones.get()));
    if (is_noted) take_note_back();
    end();
}
void LightningElement::take_note_back() {
    is_noted = 0;
    void* const holder = effect() ? effect()->holder.get() : nullptr;
    const uint32_t model = holder ? port::virtual_call<uint32_t>(holder, 11) : 0;
    if (!model) return;
    void* const entity = guest::ptr<void>(entity_of_model(model));
    CharacterEffects* effects = nullptr;
    if (const void* const c = zge::dynamic_cast_to(entity, kEntityType, type_of(Kind::Character))) effects = guest::ref<Ptr<CharacterEffects>>(guest::to_guest(c) + 0xd68).get();
    else if (const void* const f = zge::dynamic_cast_to(entity, kEntityType, type_of(Kind::Fighter))) {
        const addr parts = guest::ref<addr>(guest::to_guest(f) + 0x4d0);
        if (parts) effects = guest::ref<Ptr<CharacterEffects>>(parts + 0x854).get();
    }
    if (effects) effects->playing = 0;
}
void LightningElement::stop() {
    flags |= Stopping;
    if (is_noted) take_note_back();
}
LightningElement* LightningElement::release(uint32_t how) {
    destroy();
    return give_back(this, how, *lightning_elements);
}
float* LightningElement::number(uint32_t name) {
    constexpr uint32_t kSizeX = 0xa9fe218, kRate = 0xcb66179;
    if (name == kRate) {
        flags |= NewRate;
        return &new_rate;
    }
    if (name - kSizeX >= 2) return nullptr;
    flags |= NewSize;
    return size + (name - kSizeX);
}
uint32_t LightningElement::find_ends(const void* definition, LightningStrip* s, Vector* own, Vector* other, Vector* own_middle, Vector* other_middle) {
    const auto add = [](Vector* to, const Vector& a, const Vector& b) { put(to, {float(x87(a.x) + b.x), float(x87(a.y) + b.y), float(x87(a.z) + b.z), 0}); };
    if (static_cast<const LightningDefinition*>(definition)->flags & LightningDefinition::kBones) {
        uint32_t from, to;
        s->get_owner_values(&from, &to);
        if (!from || !to) return 0;
        const uint32_t model = port::virtual_call<uint32_t>(effect()->holder.get(), 11);
        if (!model) return 1;
        get_bone_place(model, from, own, 0);
        if (own_middle) put(own_middle, *own);
        add(own, *own, s->own_offset);
        get_bone_place(model, to, other, 0);
        if (other_middle) put(other_middle, *other);
        add(other, *other, s->target_offset);
        return 1;
    }
    if (!s->target || !s->target->element) return 0;
    const Vector* const a = where();
    if (own_middle) put(own_middle, *a);
    add(own, *a, s->own_offset);
    const Vector* const b = s->target->element->where();
    if (other_middle) put(other_middle, *b);
    add(other, *b, s->target_offset);
    return 1;
}
void LightningElement::draw() {
    if (!part()->is_on() || is_empty(&bolts) || hidden) return;
    const uint32_t camera = *current_camera;
    const LightningDefinition& d = defined_as<LightningDefinition>();
    struct Work { Vector other_middle, own_middle, other, own; };
    const StackObject<Work> w;
    for (LightningStrip* s = bolts.first.get(); s != end_of(&bolts).get(); s = s->next.get()) {
        if (s->target && !s->target->element) continue;
        if (!find_ends(&d, s, &w->own, &w->other, &w->own_middle, &w->other_middle)) continue;
        s->set_ends(&w->own, &w->other);
        s->place_points(s->lasts, s->time, d.flags & LightningDefinition::Grows);
        const bool short_ = is_less(geometry::between(w->other_middle, w->own_middle), kHundredth);
        s->draw(camera, short_ ? 0 : guest::to_guest(&w->own_middle), short_ ? 0 : guest::to_guest(&w->other_middle));
    }
}
// A new bolt between two bones or to one of the targets. Its ends lie a little aside, in a random direction.
LightningStrip* LightningElement::start_bolt(const void* definition, uint32_t pictures_) {
    using D = LightningDefinition;
    static const float kShortest = 0.00999999978f;
    const D* const d = static_cast<const D*>(definition);
    if (!d) return nullptr;
    const bool on_bones = d->flags & D::kBones;
    if (!target_count && !on_bones) return nullptr;
    uint32_t from = 0, to = 0;
    Vector way{};
    const StackObject<Vector> first, second;
    if (on_bones) {
        void* const holder = effect()->holder.get();
        if (!holder) return nullptr;
        const Bone* const all = bones.get();
        const uint32_t i = next_random() % bone_count;
        from = all[i].bone;
        if (d->flags & D::AnyBones) {
            const uint32_t k = next_random() % bone_count;
            to = all[k != i ? k : i ? i - 1 : i + 1].bone;
        } else to = all[all[i].other].bone;
        if (!from || !to) return nullptr;
        const uint32_t model = port::virtual_call<uint32_t>(holder, 11);
        get_bone_place(model, from, &*first, 0);
        get_bone_place(model, to, &*second, 0);
        way = geometry::between(*first, *second);
        if (is_less(way, kTiny)) return nullptr;
    }
    LightningStrip* s;
    if (!is_empty(&unused)) {
        s = unused.first.get();
        unlink(s);
        s->strip->take_vertices();
    } else {
        constexpr uint32_t kAll = 100;
        const uint32_t kinds = next_random() % kAll < d->pictures_percent ? d->pictures : 1;
        s = new_lightning_strip();
        if (s) s = s->create(uint16_t(d->steps + 1), d->texture, d->columns, d->rows, d->repeats, kinds, pictures_, std::bit_cast<float>(d->spread), d->pool);
    }
    s->set_width(float(around_zero() * d->width_varies + d->width));
    s->set_size(size[0], size[1]);
    s->set_color(reinterpret_cast<const uint32_t*>(color));
    s->set_faded_ends(d->faded_ends);
    uint32_t which = 0;
    s->target = {};
    if (target_count) {
        which = next_random() % target_count;
        s->target = targets[which];
    }
    if (d->target_offset > kNone || d->own_offset > kNone) {
        Vector& up = s->up;
        zge::random_vector(&up);
        if (d->flags & D::AcrossTheWay) {          // at a right angle to the bolt
            if (!from) {
                const Vector* const own = where();
                const Vector* const other = s->target->element->where();
                way = geometry::between(*own, *other);
            }
            const float length = float(zge::square_root(x87(way.z) * way.z + x87(way.y) * way.y + x87(way.x) * way.x));
            x87 x = 0, y = 1;
            float z = 0;
            if (!(zge::absolute(length) < kTiny)) {
                const x87 by = kOne / x87(length);
                x = by * way.x;
                y = x87(float(by)) * way.y;
                z = float(x87(float(by)) * way.z);
            }
            const x87 along = x87(z) * up.z + y * up.y + x * up.x;
            const float rounded = float(along);
            const float aside = float(along * x);
            up.x = float(x87(up.x) - aside);
            up.y = float(x87(up.y) - x87(rounded) * y);
            up.z = float(x87(up.z) - x87(rounded) * z);
        }
        const float length = float(zge::square_root(x87(up.x) * up.x + x87(up.y) * up.y + x87(up.z) * up.z));
        if (zge::absolute(length) < kTiny) put(&up, {0, 1, 0, 0});
        else geometry::scale(&up, kOne / x87(length));
        const auto offset = [&](Vector* to_, float most) {
            if (!(most > kNone)) {
                *to_ = {};
                return;
            }
            x87 far = most;
            if (!(d->flags & D::WholeOffset)) far = far * part_of_one();
            put(to_, {float(far * up.x), float(far * up.y), float(far * up.z), 0});
        };
        offset(&s->target_offset, d->target_offset);
        offset(&s->own_offset, d->own_offset);
        if (d->flags & D::OnlyAbove) s->flags |= LightningStrip::OnlyAbove;
        else if (d->flags & D::OnlyBelow) s->flags |= LightningStrip::OnlyBelow;
    } else s->target_offset = s->own_offset = s->up = {};
    s->index = which;
    s->time = 0;
    const x87 lasts = around_zero() * d->seconds_vary + d->seconds;
    s->lasts = lasts < kShortest ? kShortest : float(lasts);
    push_back(&bolts, s);
    s->set_owner_values(from, to);
    if (d->flags & D::Unfolds) s->flags |= LightningStrip::Unfolds;
    ++bolt_count;
    flags |= HadBolts;
    return s;
}
void LightningElement::recycle(LightningStrip* s) {
    s->target = {};
    unlink(s);
    push_back(&unused, s);
    s->strip->return_vertices();
    --bolt_count;
}
void LightningElement::find_all_targets() {
    target_count = 0;
    if (!named.count) {
        target_count = look_for_targets(this, chosen.get(), defined_as<LightningDefinition>().target, targets, kAddEffectToLightning);
        return;
    }
    for (zge::Link* l = named.first.get(); l; l = l->next.get()) {
        EffectPart* const p = named_part(l);
        if (!p->element) continue;
        const Vector* const a = p->element->where();
        const Vector* const b = where();
        const x87 x = x87(a->x) - b->x, y = x87(a->y) - b->y, z = x87(a->z) - b->z, both = x87(p->definition->reach) + part()->definition->reach;
        if (!(both * both < x * x + z * z + y * y)) targets[target_count++] = keep(p);
    }
}
void LightningElement::update_bolts(float seconds) {
    static const float kRound = 6.28318024f, kUnits = 10430.3779f, kThird = 0.333000004f, kAll = 255;
    static const float kFactor[2] = {14323.7256f, 18495.877f}, kStart[2] = {6258.22705f, 13559.4912f}, kPart[2] = {0.9f, 0.75f};
    constexpr uint32_t kForgotten = 4;
    for (LightningStrip* s = bolts.first.get(); s != end_of(&bolts).get();) {
        LightningStrip* const following = s->next.get();
        const float now = float(x87(seconds) + s->time);
        s->time = now;
        if (!(now < s->lasts) || (s->target && s->target->flags & kForgotten)) {
            recycle(s);
            s = following;
            continue;
        }
        // All bolts of the element shine in the same way: three waves, and less the older they are.
        const float gone = float(x87(now) / s->lasts);
        const x87 exact = x87(now) * pulse_frequency * kRound;
        const float round = float(exact);
        const float first = float(sine_of(exact * kUnits));
        const float second = float(sine_of(x87(round) * kFactor[0] + kStart[0]) * kPart[0]);
        const x87 waves = sine_of(x87(round) * kFactor[1] + kStart[1]) * kPart[1] + second + first;
        x87 light = (waves * kThird * pulse_strength + alpha) * (kOne - x87(gone));
        if (light < kNone) light = kNone;
        else if (light > kAll) light = kAll;
        color[3] = to_byte(light);
        s->set_color(reinterpret_cast<const uint32_t*>(color));
        s->set_size(size[0], size[1]);
        s = following;
    }
}
void LightningElement::start_bolts() {
    const LightningDefinition& d = defined_as<LightningDefinition>();
    const uint32_t kinds = d.count_varies * 2 + 1;
    const uint32_t count = std::max(next_random() % kinds + d.count - d.count_varies, 1u);
    struct Work { Vector other, own; };
    const auto start = [&](uint32_t pictures_) {
        LightningStrip* const s = start_bolt(&d, pictures_);
        if (!s) return;
        const StackObject<Work> w;
        if (!find_ends(&d, s, &w->own, &w->other, nullptr, nullptr)) return;
        s->set_ends(&w->own, &w->other);
        if (!picture_count) return;
        EffectOfElement* const p = pictures[s->index % picture_count].get();
        put(&p->place.row[3], w->other);
        p->flags |= EffectOfElement::HasPlace;
        restart_effect(p, 0);
    };
    for (uint32_t i = 0; i < count / 2; ++i) start(2);
    if (count & 1) start(1);
}
void LightningElement::update(float seconds) {
    static const float kSoonest = 0.0333333351f;
    constexpr uint32_t kChosen = 2;
    update_modifiers(seconds);
    const LightningDefinition& d = defined_as<LightningDefinition>();
    if (d.nearest > kHundredth) {
        const uint32_t camera = find_camera(0);
        const StackObject<Vector> at;
        get_place(at.get());
        if (camera) {
            const Quaternion& front = guest::ref<Quaternion>(camera + 0x2c0); // a plane
            hidden = x87(at->z) * front.z + x87(at->y) * front.y + x87(at->x) * front.x - front.w < d.nearest;
        }
    }
    if (d.flags & LightningDefinition::kBones && !bones) find_bones();
    if (!chosen) chosen = Ptr<uint8_t>{guest::to_guest(modifier(kChosen))};
    const EndPictures ends{pictures, &picture_count};
    ends.forget_old();
    target_count = 0;
    if (!part()->is_on()) return;
    time = float(x87(seconds) + time);
    find_all_targets();
    if (d.picture) ends.adjust(target_count, guest::ptr<const void>(d.picture), 4);
    update_bolts(seconds);
    if (flags & NewRate) rate = new_rate;
    if (!(flags & Stopping) && (target_count || d.flags & LightningDefinition::kBones) && time >= next && rate > kHundredth && !hidden) {
        start_bolts();
        const x87 at = around_zero() * d.seconds_vary + kOne / x87(rate) + time;
        next = at < kSoonest ? kSoonest : float(at);
    }
    if (bolt_count || !(flags & Stopping)) return;
    flags |= Finished;
    if (flags & HadBolts) part()->flags |= EffectPart::Over;
}
} // namespace xmn::heroes
