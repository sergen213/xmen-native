#include "zge/graphic_object.h"
#include "heroes/effect_elements.h"
#include "zge/physics_world.h"
#include "zge/emitter.h"
#include "heroes/geometry.h"
#include "heroes/original.h"
#include "heroes/original_scenes.h"
#include "heroes/scenes.h"
#include "world/sound_play.h"
#include <cmath>

namespace xmn::heroes {
using namespace original;
namespace {
using geometry::put;
const float kOne = 1, kNone = 0, kHundredth = 0.00999999978f, kAll = 255;
constexpr uint32_t kUnset = 0xc640e6b7;            // -12345.67 stands for a number that the file does not give
template <class T> T* begin(T* e, const void* from, uint32_t table) {
    e->create(from);
    e->table = table;
    return e;
}
template <class T> T* give_back(T* e, uint32_t how, zge::ClassPool& pool) {
    if (!(how & 1)) return e;
    *reinterpret_cast<zge::AnyPtr*>(e) = pool.unused;
    pool.unused = {guest::to_guest(e)};
    return e;
}
struct DirectorDefinition : ElementDefinition { uint32_t scene; };
struct TargetDefinition : ElementDefinition { uint32_t target; };
struct MarkDefinition : ElementDefinition { uint32_t material; float seconds, fades_in, fades_out, size, pause, way; uint8_t color[4]; float scatter; }; // pause, way: until the next one
struct LightDefinition : ElementDefinition { float color[3], direction[3], reach, spot[3]; uint16_t groups; float intensity; };
struct ModelDefinition : ElementDefinition { uint32_t mesh; float opacity; uint16_t flags; uint32_t turns, phase; };
struct TransformDefinition : ElementDefinition { uint32_t unknown_34, object, bone; float place[3], angles[3], scales[3]; uint16_t flags; };
static_assert(offsetof(MarkDefinition, scatter) == 0x54 && offsetof(LightDefinition, intensity) == 0x60 && offsetof(ModelDefinition, phase) == 0x44);
static_assert(offsetof(TransformDefinition, flags) == 0x64);
}
uint32_t EffectPart::is_on() { return is_part_on(this); }
const EffectValue* value_of(uint8_t* modifier, uint32_t name) {
    if (!modifier) return nullptr;
    const addr link = find_in_table(modifier + 0x10, name);
    return link ? guest::ptr<const EffectValue>(link - 4) : nullptr;
}

// ---- scenes and targets -----------------------------------------------------------------------------------------------------------------
DirectorElement* DirectorElement::create(const void* from) {
    begin<zge::VfxElement>(this, from, kDirectorElementTable);
    director = {};
    is_over = 0;
    const void* const scene = find_director(defined_as<DirectorDefinition>().scene);
    if (!scene) return this;
    auto* const d = reinterpret_cast<Director*>(static_cast<SceneInstance*>(take_from_scene_pool(kScenePool))->construct_base(scene, 1));
    director = keep(d);
    d->model = part()->model();
    d->is_kept = 1;
    d->start();
    return this;
}
DirectorElement* DirectorElement::release(uint32_t how) {
    table = kDirectorElementTable;
    if (director) end_director(director.get());
    end();
    return give_back(this, how, *director_elements);
}
void DirectorElement::update(float seconds) {
    update_modifiers(seconds);
    if (!director || !port::virtual_call<bool>(director.get(), 18)) return;
    if (effect()->flags & EffectOfElement::Ending) is_over |= 1;
    part()->flags |= EffectPart::Over;
}
void DirectorElement::stop() {
    is_over |= 1;
    part()->flags |= EffectPart::Over;
}
TargetElement* TargetElement::create(const void* from) {
    begin<zge::VfxElement>(this, from, kTargetElementTable);
    const uint32_t target = defined_as<TargetDefinition>().target;
    clear_entry(&link);
    name = target;
    add_entry(&*targets, &link);
    return this;
}
TargetElement* TargetElement::release(uint32_t how) {
    table = kTargetElementTable;
    remove_entry(&*targets, &link);
    end();
    return give_back(this, how, *target_elements);
}
uint32_t find_targets(uint32_t name, const Vector* place, float reach, addr, Ptr<EffectPart>* to, uint32_t most) {
    uint32_t count = 0;
    for (addr l = find_in_table(&*targets, name); l; l = next_in_table(l)) {
        TargetElement* const t = guest::ptr<TargetElement>(l - offsetof(TargetElement, link));
        if (!t->part()->is_on() || !t->part()->element) continue;
        const Vector& at = *t->where();
        const x87 x = x87(at.x) - place->x, y = x87(at.y) - place->y, z = x87(at.z) - place->z, both = x87(reach) + t->part()->definition->reach;
        if (both * both < z * z + y * y + x * x) continue;
        to[count++] = Ptr<EffectPart>{guest::to_guest(t->part())};
        if (count >= most) break;
    }
    return count;
}

// ---- sounds -----------------------------------------------------------------------------------------------------------------------------
namespace {
// The set of an element has five voices behind its table, and its slots are pairs and three more.
constexpr uint32_t kVoices = 5, kSlots[] = {0, 8, 0x14, 0x1c, 0x24};
Voice* voice(SoundElement* e, uint32_t i) { return reinterpret_cast<Voice*>(e->sounds + 4 + i * 8); }
addr slot(SoundElement* e, uint32_t at) { return guest::to_guest(e->slots + at); }
void play_steps(SoundElement* e, uint32_t on) { update_steps(slot(e, 0), guest::to_guest(e->sounds), on, &e->place, 0, 1, 1, slot(e, 0x14), slot(e, 0x1c), slot(e, 0x24), 0, 1, 0); }
}
SoundElement* SoundElement::create(const void* from) {
    zge::VfxElement::create(from);
    set_table(sounds, kSoundGroupTable);
    for (uint32_t i = 0; i < kVoices; ++i) make_voice(voice(this, i), 0);
    for (const uint32_t at : kSlots) {
        make_slot(slot(this, at));
        if (at == 8) slots[0x10] &= 0xfe;
    }
    table = kSoundElementTable;
    set_table(sounds, kElementSoundsTable);
    const uint32_t definition = guest::ref<uint32_t>(guest::to_guest(from) + 0x8c);
    read_sounds(sounds, definition ? definition + 0x34 : 0);
    port::virtual_call<void>(part()->giver.get(), 3, &place, part());
    stop_sound(slot(this, 0x14));
    play_steps(this, 1);
    return this;
}
void SoundElement::destroy() {
    table = kSoundElementTable;
    set_table(sounds, kElementSoundsTable);
    stop_sound(slot(this, 0x1c));
    stop_sound(slot(this, 0x24));
    play_steps(this, 0);
    for (const uint32_t at : {0x14, 0x1c, 0x24}) stop_sound(slot(this, at));
    for (uint32_t i = std::size(kSlots); i--;) destroy_slot(slot(this, kSlots[i]));
    set_table(sounds, kSoundGroupTable);
    for (uint32_t i = kVoices; i--;) forget_voice(voice(this, i));
    end();
}
SoundElement* SoundElement::release(uint32_t how) {
    destroy();
    return give_back(this, how, *sound_elements);
}
void SoundElement::restart(uint32_t) {
    get_place(&place);
    stop_sound(slot(this, 0x14));
    play_steps(this, 1);
}
void SoundElement::update(float seconds) {
    constexpr uint8_t kPlays = 1, kState = 7;
    update_modifiers(seconds);
    get_place(&place);
    world::LoopPlayer::move(reinterpret_cast<world::LoopPlayer*>(slots), reinterpret_cast<const world::SoundSet*>(sounds), seconds, reinterpret_cast<const world::Vec*>(&place), nullptr);
    for (const uint32_t at : kSlots) if (slots[at + 4] & kPlays) return;
    if ((sounds[0x20] & kState) != 1 || (sounds[0x28] & kState) != 1) return;
    part()->flags |= EffectPart::Over | EffectPart::SoundOver;
    part()->flags &= ~uint32_t(EffectPart::Lasts);
    part()->definition->flags &= 0x7f;
}

// ---- marks on walls ---------------------------------------------------------------------------------------------------------------------
MarkElement* MarkElement::create(const void* from_) {
    begin<zge::VfxElement>(this, from_, kMarkElementTable);
    time = 0;
    last = {};
    leaves = 0;
    from = {};
    material = defined_as<MarkDefinition>().material;
    if (material) leaves = 1;
    return this;
}
MarkElement* MarkElement::release(uint32_t how) {
    table = kMarkElementTable;
    end();
    return give_back(this, how, *mark_elements);
}
void MarkElement::update(float seconds) {
    static const float kTenth = 0.100000001f;
    constexpr uint32_t kMost = 10, kAbsurd = 20, kTransform = 4, kFrom = 0xa030981;
    update_modifiers(seconds);
    if (!leaves) return;
    const MarkDefinition& d = defined_as<MarkDefinition>();
    const StackObject<Vector> at;
    get_place(at.get());
    const x87 x = x87(last.x) - at->x, y = x87(last.y) - at->y, z = x87(last.z) - at->z;
    const float way = float(zge::square_root(x87(std::fabs(float(z * z + y * y + x * x)))));
    if (!(d.pause > kNone && time > d.pause) && !(way > d.way)) {
        time = float(x87(seconds) + time);
        return;
    }
    uint32_t count = 1;
    if (d.way > kTenth) {                          // as many as fit in; it has jumped when they are too many
        count = uint32_t(int64_t(x87(way) / d.way));
        count = count > kAbsurd || !count ? 1 : std::min(count, kMost);
    }
    if (const EffectValue* const v = value_of(modifier(kTransform), kFrom)) from = {v->vector[0], v->vector[1], v->vector[2], from.w};
    else put(&from, {at->x, float(x87(at->y) - kOne), at->z, 0});
    // The original wants to spread them on the way from the last one, but gives all of them the same place.
    while (count--) {
        const StackObject<WallPicture> p;
        *p = {};
        p->turned = 1;
        p->seconds = d.seconds;
        p->fades_in = d.fades_in;
        p->fades_out = d.fades_out;
        p->size = d.size;
        p->scatter = d.scatter;
        p->material = material;
        put(&p->place, *at);
        put(&p->direction, geometry::between(from, *at));
        std::memcpy(p->color, d.color, 4);
        add_wall_picture(p.get());
    }
    time = 0;
    put(&last, *at);
}

// ---- lights -----------------------------------------------------------------------------------------------------------------------------
LightElement* LightElement::create(const void* from) {
    constexpr uint32_t kPoint = 2;
    begin<zge::VfxElement>(this, from, kLightElementTable);
    const LightDefinition& d = defined_as<LightDefinition>();
    light = keep(make_light<Light>(kPoint));
    Light& l = *light;
    l.name = d.name;
    l.number = 0;
    l.color = {d.color[0], d.color[1], d.color[2], 1};
    l.last_search = 0;
    l.flags = (l.flags & ~uint16_t(0x38)) | 5;
    port::virtual_call<void>(part()->giver.get(), 3, &l.place, part());
    put(&l.direction, {d.direction[0], d.direction[1], d.direction[2], 0});
    l.reach = d.reach;
    for (uint32_t i = 0; i < 3; ++i) l.spot[i] = d.spot[i];
    l.groups = d.groups;
    l.intensity = d.intensity;
    l.numbers[0] = l.numbers[1] = l.numbers[2] = 0;
    l.extra = l.extra_bytes = 0;
    place_light(&l);
    changes = 0;
    last = {};
    return this;
}
LightElement* LightElement::release(uint32_t how) {
    table = kLightElementTable;
    destroy_light(light.get());
    end();
    return give_back(this, how, *light_elements);
}
void LightElement::update(float seconds) {
    constexpr uint16_t kChanged = 4, kEverywhere = 8;
    // It also compares the fourth number, which nobody sets: what lies on the stack there decides whether a light at rest is placed again,
    // and this changes the order in the lists of lights. What lies there comes from the modifiers, so they run where the original has them.
    const port::Frame frame = port::Frame::aligned(0x20);
    Vector& at = *frame.local<Vector>(0x10);
    frame.next_call(1);
    original::update_modifiers(this, seconds);
    frame.next_call(1);
    get_place(&at);
    if (std::memcmp(&last, &at, 12) != 0) {
        if (!(light->flags & kEverywhere)) {
            frame.next_call(2);
            mark_light_area(light.get(), 0);
        }
        std::memcpy(&last, &at, 12);
        put(&light->place, at);
        frame.next_call(1);
        place_light(light.get());
        light->flags |= kChanged;
    }
    if (changes & 1) light->flags |= kChanged;
}
float* LightElement::number(uint32_t name) {
    if (name != "Intensity"_id) return nullptr;
    changes |= 1;
    return &light->intensity;
}

// ---- models -----------------------------------------------------------------------------------------------------------------------------
ModelElement* ModelElement::create(const void* from) {
    enum : uint16_t { Bit0 = 1, HasBody = 2 };
    begin<zge::VfxElement>(this, from, kModelElementTable);
    const ModelDefinition& d = defined_as<ModelDefinition>();
    const bool has_body = d.flags & HasBody;
    node = make_mesh_node(d.mesh, has_body ? 1 : 5);
    enable_node(node, has_body, 1);
    show_node(node, 1, 1);
    zge::set_opacity(guest::ptr<zge::GraphicObject>(node), uint32_t(int64_t(x87(d.opacity) * kAll)));
    restart_changes_of(node);
    set_draw_phase(node, d.phase == 0x4c99 ? 3 : d.phase == 0x6346151 ? 4 : d.phase == "PostShadow"_id ? 2 : 0);
    uint32_t& flags = guest::ref<uint32_t>(node + 0x1c);
    flags = (flags & ~0x10000u) | uint32_t(d.flags & Bit0) << 16;
    opacity = d.opacity;
    phase = New;
    place = last_place = corner = last_corner = {};
    placed_at = time = 0;
    turn();
    return this;
}
ModelElement* ModelElement::release(uint32_t how) {
    table = kModelElementTable;
    destroy_node(node, 1);
    end();
    return give_back(this, how, *model_elements);
}
void ModelElement::turn() {
    constexpr uint32_t kNever = 0x53425, kNever2 = 0x30;
    const ModelDefinition& d = defined_as<ModelDefinition>();
    if (d.flags & 2 && phase == Flies) return;
    if (!d.turns || d.turns == kNever || d.turns == kNever2) return set_node_matrix(node, matrix());
    const Matrix& eye = *matrix_of_camera(find_camera(0), 1);
    const Matrix& m = *matrix();
    // The axes of the camera with the lengths of its own. The third one gets the root of the first one's length instead, when it is not 1.
    const StackMatrix turned;
    x87 first = 1;
    for (uint32_t i = 0; i < 3; ++i) {
        const Vector& own = m.row[i];
        x87 square = x87(own.x) * own.x + x87(own.y) * own.y + x87(own.z) * own.z;
        if (i) square = float(square);
        put(&turned.get()->row[i], eye.row[i]);
        if (square == kOne) continue;
        const x87 length = zge::square_root(x87(std::fabs(float(i == 2 ? first : square))));
        if (!i) first = length;
        geometry::scale(&turned.get()->row[i], length);
    }
    put(&turned.get()->row[3], m.row[3]);
    set_node_matrix(node, turned.get());
}
float* ModelElement::number(uint32_t name) { return name == kOpacityName ? &opacity : nullptr; }
void ModelElement::update(float seconds) {
    static const float kFastest = 5;
    if (effect()->users <= 0) return;
    update_modifiers(seconds);
    time = float(x87(seconds) + time);
    zge::set_opacity(guest::ptr<zge::GraphicObject>(node), uint32_t(int64_t(x87(opacity) * kAll)));
    if (!(defined_as<ModelDefinition>().flags & 2)) return turn();
    // A place of the model in which all axes count: when it has moved, it moves on by itself.
    const auto corner_of = [](Vector* to, const Matrix& m) {
        const auto sum = [&](float Vector::* c) { return (m.row[0].*c + m.row[1].*c) + (m.row[2].*c + m.row[3].*c); };
        *to = {sum(&Vector::x), sum(&Vector::y), sum(&Vector::z), sum(&Vector::w)};
    };
    if (phase == New) {
        const Matrix& m = *matrix();
        put(&place, m.row[3]);
        corner_of(&corner, m);
        phase = Placed;
        placed_at = time;
    } else if (phase == Placed) {
        const Matrix& m = *matrix();
        const float passed = float(x87(time) - placed_at);
        if (passed < kHundredth) return;
        put(&last_place, m.row[3]);
        corner_of(&last_corner, m);
        const StackObject<Quaternion> rotation;
        const StackObject<Vector> body_place, body_rotation, speed;
        turn_of_matrix(rotation.get(), &m);
        zge::copy_to_physics(reinterpret_cast<zge::Vector*>(body_place.get()), reinterpret_cast<const zge::Vector*>(&last_place));
        rotation_to_physics(body_rotation.get(), rotation.get());
        Vector way = geometry::between(place, last_place);
        const x87 exact_z = x87(last_place.z) - place.z;
        const x87 length = zge::square_root(exact_z * way.z + x87(way.y) * way.y + x87(way.x) * way.x);
        const float quick = float(length / passed), fast = quick < kFastest ? quick : kFastest;
        if (fast > kHundredth) {
            const x87 by = kOne / length;
            way = {float(x87(float(by * way.x)) * fast), float(x87(float(by * way.y)) * fast), float(by * way.z * fast), 0};
        } else way = {};
        *speed = {way.x, way.y, way.z, 0};
        if (const addr body = body_of_node(node)) {
            place_body(body, body_place.get(), body_rotation.get());
            wake_body(body);
            port::virtual_call<void>(guest::ref<zge::AnyPtr>(body + 0x50).get(), 21, speed.get());
            port::virtual_call<void>(this, 10);
            phase = Flies;
        }
    }
    turn();
}

// ---- places -----------------------------------------------------------------------------------------------------------------------------
void TransformElement::set_own() {
    static const float kUnits = 182.044449f;       // of a degree
    const auto units = [](float degrees) { return int16_t(int32_t(int64_t(x87(degrees) * kUnits))); };
    zge::set_axes(&own, zge::quaternion_of(zge::Angles{units(angles[0]), units(angles[1]), units(angles[2])}));
    for (uint32_t i = 0; i < 3; ++i) geometry::scale(&own.row[i], scales[i]);
}
TransformElement* TransformElement::create(const void* from) {
    constexpr uint32_t kSelf = 0x58ce3, kNoName = 0x30;
    enum : uint16_t { TurnsWith = 1, MovesWith = 2, Once = 4 };
    begin<zge::VfxElement>(this, from, kTransformElementTable);
    const TransformDefinition& d = defined_as<TransformDefinition>();
    for (uint32_t i = 0; i < 3; ++i) {
        angles[i] = d.angles[i];
        scales[i] = d.scales[i];
    }
    set_own();
    put(&own.row[3], {d.place[0], d.place[1], d.place[2], 0});
    giver = holder = {};
    now = own;
    flags = 0;
    if (d.flags & TurnsWith) flags = Turns;
    if (d.flags & MovesWith) flags |= Follows;
    zge::AnyPtr made;
    if (d.object == kSelf) made = effect()->holder;
    else if (d.object && d.object != kNoName) {
        const StackObject<uint32_t> groups, light_flags;
        *groups = *light_flags = 0;
        if (const addr o = find_object_of_level(0, d.object, groups.get(), light_flags.get(), 0)) {
            uint32_t* const h = take_holder();
            holder = zge::AnyPtr{h ? guest::to_guest(reinterpret_cast<zge::ObjectHolder*>(h)->construct(o, kStopEffectOf, this)) : 0};
            flags |= OwnsHolder;
            made = holder;
        }
    }
    if (made && d.bone && d.bone != kNoName) {
        giver = zge::AnyPtr{port::virtual_call<uint32_t>(made.get(), 9, d.bone, kStopEffectOf, this)};
        if (giver) flags |= OwnsBone;
    }
    if (!giver) giver = made;
    if (d.flags & Once) until_fixed = flags & (Turns | Follows);
    return this;
}
void TransformElement::destroy() {
    table = kTransformElementTable;
    for (const auto& [which, owned] : {std::pair{&holder, OwnsHolder}, std::pair{&giver, OwnsBone}}) {
        if (!*which || !(flags & owned)) continue;
        guest::ref<uint32_t>(guest::to_guest(which->get()) + 0x20) = 0;
        port::virtual_call<void>(which->get(), 0, 1u);
        *which = {};
    }
    end();
}
TransformElement* TransformElement::release(uint32_t how) {
    destroy();
    return give_back(this, how, *transform_elements);
}
void TransformElement::let_go() {
    if (!giver) return;
    for (const auto& [which, owned] : {std::pair{&holder, OwnsHolder}, std::pair{&giver, OwnsBone}}) {
        if (!*which || !(flags & owned)) continue;
        guest::ref<uint32_t>(guest::to_guest(which->get()) + 0x20) = 0;
        port::virtual_call<void>(which->get(), 12);
    }
    flags |= LetGo;
}
void TransformElement::update(float seconds) {
    update_modifiers(seconds);
    if (flags & Moves) set_own();
}
float* TransformElement::number(uint32_t name) {
    constexpr uint32_t kPlaceX = 0x53ab8, kTurnX = 0x57498, kScaleX = "ScaleX"_id;
    if (name - kPlaceX < 3) return &own.row[3].x + (name - kPlaceX);
    if (name - kTurnX < 3) {
        flags |= Moves;
        return angles + (name - kTurnX);
    }
    if (name - kScaleX < 3) {
        flags |= Moves;
        return scales + (name - kScaleX);
    }
    return nullptr;
}
void TransformElement::get_position_now(Vector* to, uint32_t passed_on) {
    void* const from = place_giver();
    const Vector& p = own.row[3];
    if ((flags & (Turns | Follows)) == (Turns | Follows)) {
        const StackMatrix above;
        port::virtual_call<void>(from, 2, above.get(), passed_on);
        const Matrix& a = *above.get();
        const auto part = [&](float Vector::*k) { return (a.row[0].*k * p.x + a.row[1].*k * p.y) + (a.row[2].*k * p.z + a.row[3].*k); };
        const Vector sum{part(&Vector::x), part(&Vector::y), part(&Vector::z), 1};
        *to = sum;
    } else if (!(flags & Turns) && (flags & Follows)) {
        const port::Temporary<Vector> at;
        port::virtual_call<void>(from, 3, &*at, passed_on);
        to->x = float(x87(at->x) + p.x);
        to->y = float(x87(at->y) + p.y);
        to->z = float(x87(at->z) + p.z);
        to->w = 1;
    } else *to = {p.x, p.y, p.z, 1};
}
void TransformElement::fix() {
    if (!(defined_as<TransformDefinition>().flags & 4) || flags & Fixed) return;
    port::virtual_call<void>(this, 16, &now, 0u);
    port::virtual_call<void>(this, 12, &own);
    flags = (flags & ~until_fixed) | Fixed;
}
void* TransformElement::place_giver() const { return giver && effect()->users > 0 ? giver.get() : part()->giver.get(); }
void TransformElement::place_now(Matrix* to, uint32_t passed_on) {
    const StackMatrix above;
    port::virtual_call<void>(place_giver(), 2, above.get(), passed_on);
    if ((flags & (Turns | Follows)) == (Turns | Follows)) return zge::multiply(to, own, *above.get());
    if (flags & Turns) {
        zge::multiply(to, own, *above.get());
        put(&to->row[3], own.row[3]);
        return;
    }
    if (flags & Follows) {
        const Vector& a = above.get()->row[3];
        put(&to->row[3], {float(x87(a.x) + own.row[3].x), float(x87(a.y) + own.row[3].y), float(x87(a.z) + own.row[3].z), 0});
    } else to->row[3] = own.row[3];
    for (uint32_t i = 0; i < 3; ++i) to->row[i] = own.row[i];
}
void TransformElement::get_last_place(Vector* to) const { put(to, now.row[3]); }
void stop_effect_of(void*, const TransformElement* t) { // when the object it hung on is gone
    EffectOfElement* const e = t->effect();
    if (e->users <= 0 || e->flags & EffectOfElement::Ending) return;
    if (e->flags & EffectOfElement::NeedsHolder) port::virtual_call<void>(&e->attached, 12);
    else stop_effect(guest::to_guest(e));
}

// ---- particles --------------------------------------------------------------------------------------------------------------------------
SkeletonEmitter* SkeletonEmitter::create() {
    ready = 0;
    joints = {};
    definition = kind_is_fresh = 0;
    set_only_20 = 0.5f;
    set_only_40 = -1;
    set_only_44 = 0;
    step = 0xffffffff;
    for (uint32_t& u : set_only_30) u = 0;
    return this;
}
bool SkeletonEmitter::set_up(uint32_t node, uint32_t definition_, uint32_t bones, float start_, float end_) {
    constexpr uint32_t kPeople = 0x4da15e, kPeopleBones = 11, kSerpentBones = 35;
    skeleton = guest::ref<uint32_t>(node + 0x38);
    if (!skeleton) return false;
    const Ptr<const char>* names;
    if (bones == kPeople) {
        names = guest::ptr<Ptr<const char>>(kEmitterBones);
        count = kPeopleBones;
    } else if (bones == "Serpent"_id) {
        names = guest::ptr<Ptr<const char>>(kSerpentEmitterBones);
        count = kSerpentBones;
    } else return false;
    definition = definition_;
    start = start_;
    end = end_;
    kind_is_fresh = is_kind_fresh(definition) != 0;
    joints = keep(static_cast<Joint*>(zge::operator_new(count * sizeof(Joint))));
    set_particle_placer(definition, kPlaceParticle);
    set_particle_owner(definition, this);
    for (uint32_t i = 0; i < count; ++i) {
        Joint& j = joints.get()[i];
        j.part = i ? float(x87(i) / x87(count - 1)) : 0;
        j.bone = find_bone(skeleton, type_of_text(0, names[i].get()));
        if (j.bone) continue;
        zge::operator_delete(joints.get());
        joints = {};
        return false;
    }
    ready = 1;
    return true;
}
void SkeletonEmitter::joint(uint32_t i, Vector* to) {
    if (step != *step_number) {
        for (uint32_t k = 0; k < count; ++k) {
            const StackMatrix m;
            bone_matrix(skeleton, joints.get()[k].bone, m.get(), !kind_is_fresh);
            put(&joints.get()[k].place, m.get()->row[3]);
        }
        step = *step_number;
    }
    put(to, joints.get()[i].place);
}
bool SkeletonEmitter::between(uint32_t from, uint32_t to, float part, Vector* place) {
    static const float kSame = 9.99999975e-06f;
    if (!ready) return false;
    Vector a{}, b{};
    joint(from, &a);
    joint(to, &b);
    const Vector way = geometry::between(a, b);
    const x87 square = (x87(b.z) - a.z) * way.z + x87(way.y) * way.y + x87(way.x) * way.x;
    if (square < kSame) return false;
    const x87 length = zge::square_root(square), by = kOne / length;
    const float far = float(length * part);
    const x87 z = by * way.z;
    put(place, {float(x87(float(by * way.x)) * far + a.x), float(x87(float(by * way.y)) * far + a.y), float(x87(float(z * far)) + a.z), 0});
    return true;
}
// Looks from where the joint would be if all bones had the same length. The game counts how far it had to go.
void SkeletonEmitter::find(float part, uint32_t* from, float* rest) {
    static const float kSame = 9.99999975e-06f;
    *from = 0;
    *rest = 0;
    if (part < kNone || part > kOne || part == kNone) return;
    if (part == kOne) {
        *from = count - 2;
        *rest = kOne;
        return;
    }
    auto& all = *joint_searches;
    ++all.searches;
    const Joint* const j = joints.get();
    const uint32_t last = count - 1;
    uint32_t i = uint32_t(int64_t(x87(__builtin_floor(double(x87(last) * part)))));
    const uint32_t first = i;
    bool found = false;
    if (!(part < j[i].part))
        for (; i < last; ++i) {
            ++all.steps;
            if ((found = part <= j[i + 1].part)) break;
        }
    if (!found)
        for (i = first - 1;; --i) {
            ++all.steps;
            if (part <= j[i + 1].part) break;
        }
    *from = i;
    const x87 length = x87(j[i + 1].part) - j[i].part;
    if (length > kSame) *rest = float((x87(part) - j[i].part) / length);
    all.average = float(x87(all.steps) / x87(all.searches));
}
uint32_t place_particle(uint32_t definition) {     // called by the particles for each new one
    static const float kUnit = 4.65661287e-10f;
    struct Birth { Vector place, velocity; uint32_t rest[12]; }; // rest: 0; the original leaves the angle in it unset (src/game/leftovers.cpp)
    const StackObject<Vector> at;
    const StackObject<Birth> birth;
    get_particle_place(definition, at.get());
    const Vector before{at->x, at->y, at->z, 0};
    auto* const s = guest::ptr<SkeletonEmitter>(particle_owner(definition));
    if (!s) return 0;
    const float part = float(x87(int32_t(next_random() & 0x7fffffff)) * kUnit * (x87(s->end) - s->start) + s->start);
    uint32_t from;
    float rest;
    s->find(part, &from, &rest);
    Vector on{};
    if (!s->between(from, from + 1, rest, &on)) return 0;
    put(&birth->place, {float(x87(on.x) + before.x), float(x87(on.y) + before.y), float(x87(on.z) + before.z), 0});
    put(&birth->velocity, before);
    choose_particle_velocity(definition, &birth->velocity);
    return make_particle(definition, birth.get());
}
EmitterElement* EmitterElement::create(const void* from) {
    begin<zge::VfxElement>(this, from, kEmitterElementTable);
    particles = {};
    definition = 0;
    bones = {};
    return this;
}
void EmitterElement::destroy() {
    table = kEmitterElementTable;
    if (SkeletonEmitter* const s = bones.get()) {
        if (s->definition) set_particle_owner(s->definition, nullptr);
        if (s->joints) zge::operator_delete(s->joints.get());
        zge::operator_delete(s);
    }
    if (particles) destroy_particles(guest::to_guest(particles.get()));
    if (definition) destroy_particle_definition(definition);
    end();
}
EmitterElement* EmitterElement::release(uint32_t how) {
    destroy();
    return give_back(this, how, *emitter_elements);
}
bool EmitterElement::start() {
    constexpr uint8_t kNumbers[] = {4, 5, 0, 1, 2, 3, 6, 7, 0xe, 0xf, 8, 9, 0xa, 0xb, 0xc, 0xd}; // which one of the particles, in the order of the file
    constexpr uint32_t kDependsOnSpeed = 0x10, kTransform = 1;
    const EmitterDefinition& d = defined_as<EmitterDefinition>();
    definition = copy_particles(d.particles);
    if (!definition) return false;
    name_particles(definition, type_of_text(name_of_particles(definition), guest::ptr<const char>(kEmitterCloneText)));
    const uint32_t made = make_particles(definition, skin_of_particles(d.particles));
    particles = Ptr<uint8_t>{made};
    if (!made) return false;
    bones_from = d.bones_from;
    bones_to = d.bones_to;
    if (d.bones && effect()->holder) {
        auto* const s = static_cast<SkeletonEmitter*>(zge::operator_new(sizeof(SkeletonEmitter)));
        if (s) s->create();
        bones = keep(s);
        if (s && !s->set_up(port::virtual_call<uint32_t>(effect()->holder.get(), 11), definition, d.bones, 0, 1)) {
            if (s->definition) set_particle_owner(s->definition, nullptr);
            if (s->joints) zge::operator_delete(s->joints.get());
            zge::operator_delete(s);
            bones = {};
        }
    }
    set_particle_count(definition, 1);
    particles.get()[4] |= 1;
    shown = 1;
    flags = had_particles = changes = 0;
    most = kOne > d.most_change ? kOne : d.most_change;
    last_velocity = velocity = {};
    depends_on_speed = d.depends_on_speed > kHundredth;
    uint8_t* const values = modifier(kTransform);
    move_particles(made, matrix());
    for (uint32_t i = 0; i < std::size(kNumbers); ++i) {
        uint32_t n = d.numbers[i];
        if (!i && values) {
            const EffectValue* const v = value_of(values, *emit_rate_name);
            if (!v) continue;
            n = std::bit_cast<uint32_t>(v->number);
        } else if (n == kUnset) continue;
        set_particle_number(definition, kNumbers[i], std::bit_cast<float>(n));
    }
    if (depends_on_speed) set_particle_number(definition, kDependsOnSpeed, d.depends_on_speed);
    const x87 r = rate_of_particles(definition);
    usual_rate = r < kHundredth ? kHundredth : float(r);
    return true;
}
void EmitterElement::stop() {
    if (!(flags & Over) && !are_particles_endless(definition) && !bones) {
        flags |= Over;
        part()->flags |= EffectPart::Over;
    }
    flags |= Stopped;
    set_particle_count(definition, 0);
}
void EmitterElement::take_value(const uint32_t* message) {
    constexpr uint32_t kRate = 4;
    if (message[3] == *emit_rate_name) zge::set_kind_number(guest::ptr<zge::EmitterKind>(definition), kRate, message[5]);
}
void EmitterElement::restart(uint32_t) {
    restart_particles(definition, defined_as<EmitterDefinition>().restarts_with);
    set_particle_count(definition, 0);
}
float* EmitterElement::number(uint32_t name) {
    const auto changed = [&](Change c, float* n) {
        changes |= c;
        return n;
    };
    switch (name) {
    case "EmitRate"_id: return changed(Rate, &rate);
    case "InitialSpeed"_id: return changed(Speed, &speed);
    case "BoundingVolumeRadius"_id: return changed(Radius, &radius);
    case "BoundingVolumeX"_id: return changed(BoxX, &box[0]);
    case "BoundingVolumeX"_id + 1: return changed(BoxY, &box[1]);
    case "BoundingVolumeZ"_id: return changed(BoxZ, &box[2]);
    case "SkelEmitStart"_id: return changed(Bones, &bones_from);
    case "SkelEmitEnd"_id: return changed(Bones, &bones_to);
    default: return nullptr;
    }
}
void EmitterElement::update(float seconds) {
    constexpr uint32_t kRate = 4, kSpeed = 0, kRadius = 8, kBox = 9, kShare = 6;
    update_modifiers(seconds);
    move_particles(guest::to_guest(particles.get()), matrix());
    if (bones && effect()->holder && !(guest::ref<uint8_t>(guest::to_guest(effect()->holder.get()) + 4) & 1)) {
        changes |= Bones;                          // the original means to ask for it, but sets it
        bones->start = bones_from;
        bones->end = bones_to;
    }
    if (part()->is_on() != shown) {
        set_particle_count(definition, part()->is_on());
        shown = part()->is_on();
    }
    const uint32_t count = count_of_particles(definition);
    if (!count) {
        if (effect()->flags & EffectOfElement::Ending) flags |= Over;
        if (had_particles && (!(part()->flags & EffectPart::Lasts) || flags & Stopped)) part()->flags |= EffectPart::Over;
    }
    had_particles = count;
    if (changes & Rate) set_particle_number(definition, kRate, rate);
    if (changes & Speed) set_particle_number(definition, kSpeed, speed);
    if (changes & Radius) set_particle_number(definition, kRadius, radius);
    for (uint32_t i = 0; i < 3; ++i) if (changes & (BoxX << i)) set_particle_number(definition, kBox + i, box[i]);
    if (!depends_on_speed) return;
    const float passed = *effect_seconds;
    if (passed < kHundredth) return;
    // Gives less while the speed of its place changes.
    const uint8_t* const p = particles.get();
    const Vector &at = *reinterpret_cast<const Vector*>(p + 0x50), &before = *reinterpret_cast<const Vector*>(p + 0x60);
    Vector& v = velocity;
    put(&v, geometry::between(before, at));
    const x87 way = zge::square_root(x87(v.x) * v.x + x87(v.y) * v.y + x87(v.z) * v.z);
    if (way > kHundredth) {
        const float fast = float(way / passed);
        geometry::make_unit(&v, x87(v.y) * v.y + x87(v.z) * v.z + x87(v.x) * v.x);
        geometry::scale(&v, fast);
    } else v = {};
    const x87 x = x87(v.x) - last_velocity.x, y = x87(v.y) - last_velocity.y, z = x87(v.z) - last_velocity.z;
    x87 change = zge::square_root(z * z + y * y + x * x);
    change = change > kHundredth ? change / passed : x87(kNone);
    if (!(change < most)) change = most;
    float share = float((kOne - change / most) * usual_rate);
    if (kHundredth > share) share = kHundredth;
    set_particle_number(definition, kShare, share);
    put(&last_velocity, v);
}
} // namespace xmn::heroes
