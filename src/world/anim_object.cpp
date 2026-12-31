#include "world/sound_events.h"
#include "world/sound_slot.h"
#include "world/game_state.h"
#include "world/sound_files.h"
#include "world/sound_program.h"
#include "world/sound_sets.h"
#include "world/anim_object.h"
#include "world/entity.h"
#include "world/original.h"
#include "zge/graphic_object.h"
#include "zge/animation.h"
#include "zge/animation_player.h"
#include "zge/light.h"
#include "zge/original.h"
#include "zge/text.h"

namespace xmn::world {
using zge::name_hash;
namespace {
namespace old = original;
constexpr uint32_t kUpdate = 0, kIsEnabled = 0x59c6ea4, kLightChannel = 0x54d80a1, kPlayDirector = 0xb13ccc2, kUnknownSound = 0xf431a44; // messages without a known name
constexpr uint32_t kEventSound = 0x84a2884, kStepSounds = 0xedcc594;
constexpr float kFull = 255;
bool plays(const SoundSlot& s) { return s.flags & 1; }
addr slot(const SoundSlot& s) { return guest::to_guest(&s); }
addr field(const AnimationMark* m, uint32_t name) { return zge::event_number(guest::ptr<const zge::AnimationEvent>(m->fields), name); }
zge::SceneObject* shown(AnimObject* o) { return guest::ptr<zge::SceneObject>(o->model()); }
void play_mark(addr sound, const Vec* where, uint32_t velocity, uint32_t voice, addr to) {
    if (to) old::play_in_slot(to, sound, where, velocity, voice, 0, 1, -1);
    else old::play_sound(guest::ptr(sound), where, int(velocity), int(voice), 1);
}
AnimObject* begin(AnimObject* o) {
    xmn::world::VoiceSlot::construct(guest::ptr<world::VoiceSlot>(slot(o->sound.first)));
    o->table = old::kGameEntityTable;
    xmn::world::VoiceSlot::construct(guest::ptr<world::VoiceSlot>(slot(o->sound.second)));
    o->sound.flags &= 0xfe;
    o->sound.sound = 0;
    o->flags = (o->flags & ~(AnimObject::PlayFlags | AnimObject::HiddenByScene)) | AnimObject::Animated | AnimObject::Enabled | AnimObject::WasAnimated;
    o->table = old::kAnimObjectTable;
    o->playing = 0;
    o->voice_moved = 1;
    o->voice_bone = 0;
    const addr properties = guest::to_guest(o->entity()->unknown_12());
    zge::GraphicObject* const object = o->entity()->object();
    if (!properties || !object) return o;
    uint32_t layers = zge::has_property(properties, 1, 1) ? 1 : 0;
    if (zge::has_property(properties, 1, 2)) layers |= 2;
    old::set_layers(object, layers);
    return o;
}
// The level switches it off or on; whether it was animated before is kept meanwhile.
void enable(AnimObject* o, bool on) {
    using F = AnimObject;
    if (on) o->flags = (o->flags & ~F::Animated) | F::Enabled | (o->flags & F::WasAnimated ? uint32_t(F::Animated) : 0u);
    else o->flags = (o->flags & ~(F::Enabled | F::Animated | F::WasAnimated)) | (o->flags & F::Animated ? uint32_t(F::WasAnimated) : 0u);
    if (!zge::is_animated(shown(o))) return;
    if (on) old::show_parts(o->model());
    else old::hide_parts(o->model());
}
void play_named_director(AnimObject* o, const AnimationMark* mark) {
    const uint32_t name = field(mark, name_hash(0, "DIRECTOR")), at = field(mark, name_hash(0, "THIS"));
    const addr definition = old::find_effect(name);
    if (!definition) return;
    const addr memory = old::effect_memory(0xb0);
    const addr effect = memory ? old::construct_effect(memory, definition, 1) : 0;
    guest::ref<uint32_t>(effect + 0x3c) = 0;
    void* const who = at ? guest::ptr(old::find_named(old::named_objects(), at)) : o;
    if (who) guest::ref<addr>(effect + 0x94) = port::virtual_call<addr>(who, 6);
    port::virtual_call<void>(guest::ptr(effect), 3, 0);
}
}

// ---- its voice
void update_sound(void* slots, addr sound, float, const Vec* where, uint32_t velocity) {
    auto& s = *static_cast<SoundSlots*>(slots);
    if (s.flags & 1) {
        if (plays(s.first)) old::move_speech(slot(s.first), where, int(velocity), int(sound + 4));
        if (plays(s.second)) old::move_speech(slot(s.second), where, int(velocity), int(sound + 0xc));
        return;
    }
    xmn::world::VoiceSlot::stop(guest::ptr<world::VoiceSlot>(slot(s.first)));
    xmn::world::VoiceSlot::stop(guest::ptr<world::VoiceSlot>(slot(s.second)));
}
const Vec* voice_place(void* object, uint32_t bone) {
    AnimObject* const o = static_cast<AnimObject*>(object);
    const addr model = o->model();
    if (guest::ptr<zge::SceneObject>(model)->kind() != zge::SceneObject::Model) return reinterpret_cast<const Vec*>(o->entity()->place());
    if (!o->voice_moved && !bone) return &o->voice_at;
    addr part = bone ? old::bone_with_number(model, int32_t(bone)) : 0;
    if (!part) part = old::first_bone(model);
    Local<Matrix> m;
    old::matrix_of_bone(model, part, &*m, 0);
    o->voice_moved = bone;
    o->voice_at.x = m->position.x, o->voice_at.y = m->position.y, o->voice_at.z = m->position.z;
    return &o->voice_at;
}
void update_own_sound(AnimObject* o, float dt) {
    if (plays(o->sound.first) || plays(o->sound.second)) {
        const Vec* const where = voice_place(o, o->voice_bone);
        if (o->sound.sound) update_sound(&o->sound, o->sound.sound, dt, where, 0);
    }
    o->voice_moved = 1;
}
void start_own_sound(SoundSlots* s, uint32_t on, const Vec* where, const Vec* velocity, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    if (s->sound) old::start_sound(s, s->sound, int(on), where, int(guest::to_guest(velocity)), int(a), int(b), 0, 0, 0, int(c), int(d), 0);
}
int goes_on(const SoundSet* s) { return s->goes_on.is_set(); }
int is_streamed(void* sounds) { return static_cast<const SoundSet*>(sounds)->goes_on_too.is_set(); }
void* named_voice(void* sound, uint32_t name, uint32_t otherwise) {
    enum Kind : uint8_t { One = 1, Many = 2 };
    struct Entry { uint32_t unknown_00; addr voice; uint8_t kind; };
    for (;;) {
        const Entry* const e = guest::ptr<Entry>(old::find_voice(guest::to_guest(sound), name, 0));
        if (e && (e->kind == One || e->kind == Many) && e->voice && (guest::ref<uint8_t>(e->voice + 4) & 7) != 1) return guest::ptr(e->voice);
        if (!otherwise) return nullptr;
        name = otherwise;
        otherwise = 0;
    }
}
uint32_t material_of_ground(addr ground, uint32_t part) {
    port::Temporary<uint32_t> kind;
    return material_of_kind(xmn::world::surface_of_part(ground, part, &*kind) ? *kind : 0);
}
uint32_t sound_mark(const AnimationMark* mark, const Vec* where, uint32_t velocity, uint32_t voice, uint32_t name, addr to) {
    if (const addr sound = field(mark, name)) play_mark(sound, where, velocity, voice, to);
    return 1;
}
uint32_t voice_mark(const AnimationMark* mark, const Vec* where, uint32_t velocity, uint32_t voice, addr to) {
    return sound_mark(mark, where, velocity, voice, name_hash(0, "SOUND"), to);
}
uint32_t step_mark(const AnimationMark* mark, const Vec* where, uint32_t velocity, uint32_t voice, uint32_t ground, addr to) {
    addr sound = field(mark, kStepSounds);
    if (!sound || !ground) return 1;
    const addr list = guest::ref<addr>(sound);
    if ((guest::ref<uint8_t>(sound + 4) & 7) == 4 && list) sound = guest::to_guest(named_voice(guest::ptr(list), ground, material_of_kind(0)));
    if (!sound) return 1;
    play_mark(sound, where, velocity, voice, to);
    old::step_was_heard(where, ground, voice);
    return 1;
}

// ---- xmenAnimObj
AnimObject* create_anim_object(const char* name, const void* source) {
    auto* const o = static_cast<AnimObject*>(zge::operator_new(sizeof(AnimObject)));
    return o ? construct_anim_object(o, name, source) : nullptr;
}
AnimObject* construct_anim_object(AnimObject* o, const char* name, const void* source) {
    old::construct_entity(o, name, source);
    return begin(o);
}
AnimObject* construct_unnamed_object(AnimObject* o) {
    o->entity()->create();
    return begin(o);
}
void AnimObject::object_place(AnimObject* o, Vec* to) {
    zge::GraphicObject* const object = reinterpret_cast<zge::GraphicObject*>(o->entity()->object());
    zge::bring_up_to_date(object);
    const Vec& at = guest::ref<Vec>(guest::to_guest(object) + 0x90);
    to->x = at.x, to->y = at.y, to->z = at.z;
}
void destruct_anim_object(AnimObject* o) {
    o->table = old::kAnimObjectTable;
    if (o->scene_object) xmn::zge::stop_animations(guest::ptr<zge::SceneObject>(guest::to_guest(o->entity()->get_scene_object())));
    xmn::world::VoiceSlot::destruct(guest::ptr<world::VoiceSlot>(slot(o->sound.second)));
    xmn::world::VoiceSlot::destruct(guest::ptr<world::VoiceSlot>(slot(o->sound.first)));
    o->table = old::kGameEntityTable;
    old::destruct_entity(o);
}
AnimObject* delete_anim_object(AnimObject* o, uint32_t with_memory) {
    destruct_anim_object(o);
    if (with_memory & 1) zge::operator_delete(o);
    return o;
}
int activate_object(AnimObject* o) {
    xmn::world::give_sounds_of_figure(reinterpret_cast<world::Entity*>(o), 0);
    return 1;
}
uint32_t start_animation(AnimObject* o, uint32_t animation, float blend, uint32_t flags, uint32_t done, uint32_t who) {
    if (!(o->flags & AnimObject::Animated)) return 0;
    o->flags = (o->flags & ~AnimObject::PlayFlags) | (flags & AnimObject::PlayFlags);
    o->playing = animation;
    return old::start_figure_animation(o->model(), animation, blend, flags, done, who);
}
int object_message(AnimObject* o, uint32_t name, void* data) {
    switch (name) {
    case kUpdate: {
        update_own_sound(o, *static_cast<const float*>(data));
        const addr sound = o->sound.sound;
        return sound && (goes_on(guest::ptr<const SoundSet>(sound)) || is_streamed(guest::ptr(sound)));
    }
    case name_hash(0, "IGC_Enable"): enable(o, true); return 1;
    case name_hash(0, "IGC_disable"): enable(o, false); return 1;
    case kIsEnabled: *static_cast<uint32_t*>(data) = o->flags & AnimObject::Enabled ? 1 : 0; return 1;
    case name_hash(0, "ActivateSound"):
        start_own_sound(&o->sound, 1, voice_place(o, o->voice_bone), nullptr, 0, 1, 0, 1);
        old::listen_for_all(old::named_objects(), o);
        return 1;
    case name_hash(0, "DeactivateSound"):
        if (const Vec* const where = voice_place(o, o->voice_bone); o->sound.sound) old::start_sound(&o->sound, o->sound.sound, 0, where, 0, 0, 1, 0, 0, 0, 0, 1, 0);
        old::ignore_all(old::named_objects(), o);
        return 1;
    case kPlayDirector: play_named_director(o, static_cast<const AnimationMark*>(data)); return 1;
    case name_hash(0, "SOUND"):
    case kUnknownSound: {
        const Vec* const where = voice_place(o, o->voice_bone);
        const uint32_t voice = o->call<uint32_t>(5);
        if (const addr sound = field(static_cast<const AnimationMark*>(data), kEventSound)) old::play_sound(guest::ptr(sound), where, 0, int(voice), 1);
        return 1;
    }
    default: return 0;
    }
}

// ---- xmenAnimLight
AnimLight* construct_anim_light(AnimLight* o, const char* name, const SceneSource* source) {
    construct_unnamed_object(o);
    o->table = old::kAnimLightTable;
    o->entity()->set_name(name);
    o->entity()->set_light(source->light.get());
    zge::Light* const light = zge::light_of(o->entity()->get_scene_object());
    auto* const colour = reinterpret_cast<uint8_t*>(&light->unknown_80[3]);
    for (int i = 0; i < 4; ++i) colour[i] = uint8_t(int32_t(float(light->colour[i] * x87(kFull))));
    std::memcpy(o->colour, colour, 4);
    return o;
}
AnimLight* create_anim_light(const char* name, const SceneSource* source) {
    return construct_anim_light(guest::ptr<AnimLight>(old::allocate(0x80)), name, source);
}
AnimLight* delete_anim_light(AnimLight* o, uint32_t with_memory) {
    o->table = old::kAnimLightTable;
    if (const Vec* const where = voice_place(o, o->voice_bone); o->sound.sound) old::start_sound(&o->sound, o->sound.sound, 0, where, 0, 1, 1, 0, 0, 0, 0, 1, 0);
    destruct_anim_object(o);
    if (with_memory & 1) zge::operator_delete(o);
    return o;
}
int activate_light(AnimLight* o) {
    xmn::world::give_sounds_of_light(reinterpret_cast<world::Entity*>(o), 0);
    return 1;
}
int light_message(AnimLight* o, uint32_t name, void* data) {
    const bool on = name == name_hash(0, "ActivateSound");
    if (name == kLightChannel) set_light_channel(o, static_cast<const ChannelNews*>(data));
    else if (on || name == name_hash(0, "DeactivateSound")) {
        if (const Vec* const where = voice_place(o, o->voice_bone); o->sound.sound) old::start_sound(&o->sound, o->sound.sound, on, where, 0, 1, 1, 0, 0, 0, 0, 1, 0);
    } else return object_message(o, name, data);
    return 1;
}
void set_light_channel(AnimLight* o, const ChannelNews* news) {
    constexpr uint16_t kChanged = 4;
    Local<Vec> value;
    *value = old::nowhere();
    zge::sample(&value->x, news->track.get(), news->hint, news->time);
    const auto light = [&] { return zge::light_of(shown(o)); };
    const auto to_byte = [](x87 v) { return int32_t(float(v)); };
    const uint32_t name = guest::ref<uint32_t>(news->track.value);
    switch (name) {
    case name_hash(0, "Color"):
    case name_hash(0, "Multiplier"): {
        port::Temporary<std::array<uint8_t, 4>> colour;
        const bool whole = name == name_hash(0, "Color");
        for (uint32_t i = 0; i < 3; ++i) {
            const int32_t v = whole ? to_byte((*value)[i] * x87(kFull)) : to_byte(x87(o->colour[i]) * value->x);
            (*colour)[i] = whole ? uint8_t(v) : uint8_t(v < 255 ? v > 0 ? v : 0 : 255);
        }
        (*colour)[3] = o->colour[3];
        zge::set_colour(shown(o), colour->data());
        break;
    }
    case name_hash(0, "Attenuation Far Start"): {
        zge::Light* const l = light();
        l->flags |= kChanged;
        l->unknown_80[2] = std::bit_cast<uint32_t>(float(value->x / x87(l->radius)));
        break;
    }
    case name_hash(0, "Attenuation Far End"): {
        zge::Light* const l = light();
        const float radius = value->x;
        l->flags |= kChanged;
        l->unknown_80[2] = std::bit_cast<uint32_t>(float(l->radius * x87(std::bit_cast<float>(l->unknown_80[2])) / radius));
        zge::set_radius(l, radius);
        break;
    }
    default: break;
    }
}
void light_channel_changed(zge::SceneObject* object, zge::Pose*, uint32_t hint, const zge::ChannelTrack* track, float time) {
    port::Temporary<ChannelNews> news;
    *news = {time, hint, to_ptr(track)};
    port::virtual_call<void>(zge::entity_of(object), 8, kLightChannel, &*news);
}
void listen_to_light_channels() {
    for (const OriginalText& name : text::kLightChannels) xmn::zge::add_channel_listener(name, old::kLightChannelChanged, 0);
}
void ignore_light_channels() {
    for (const OriginalText& name : text::kLightChannels) xmn::zge::remove_channel_listener(name);
}
} // namespace xmn::world
