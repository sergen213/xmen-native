#include "world/sound_slot.h"
#include "world/program.h"
#include "world/scene_events.h"
#include "world/cut_scene.h"
#include "world/director_events.h"
#include "world/event_attributes.h"
#include "world/level_things.h"
#include "world/objectives.h"
#include "world/original_director_events.h"
#include "zge/director.h"
#include "zge/emitter.h"
#include "zge/entity.h"
#include "zge/geometry.h"
#include "zge/graphic_object.h"
#include "zge/light.h"
#include "zge/scene.h"
#include "zge/text.h"
#include <algorithm>
#include <bit>

namespace xmn::world {
namespace {
namespace old = original;
template <class Event> Event* new_event() { return static_cast<Event*>(take(guest::ref<Pool>(Event::kPool))); }
bool cut_scenes_are_off() { return guest::ref<uint32_t>(guest::ref<addr>(xmn::world::objects_of_mode() + 8)) == 7; }
}
void SceneEvent::prepare(addr of, float at, uint32_t event, addr its_table) {
    track = of;
    frame = at;
    name = event;
    key = event ? event : std::bit_cast<uint32_t>(at);
    table = its_table;
}
void SceneEvent::prepare_without_name(addr of, float at, addr its_table) {
    prepare(of, at, 0, its_table);
    key = 0;                                               // the original forgets the frame here, too
}

ZoomCameraEvent* ZoomCameraEvent::construct(ZoomCameraEvent* e, addr track, float frame, uint32_t name, float goal, float seconds) {
    e->prepare(track, frame, name, kTable);
    e->goal = goal, e->seconds = seconds;
    return e;
}
ZoomCameraEvent* ZoomCameraEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame"), goal = number_in(xml, "targetFOV"), seconds = number_in(xml, "duration");
    return construct(new_event<ZoomCameraEvent>(), track, frame, name, goal, seconds);
}
FadeHeroEvent* FadeHeroEvent::construct(FadeHeroEvent* e, addr track, float frame, uint32_t name, float goal, float seconds) {
    e->prepare(track, frame, name, kTable);
    e->seconds = seconds, e->goal = goal;
    return e;
}
FadeHeroEvent* FadeHeroEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame"), goal = number_in(xml, "targetAlpha"), seconds = number_in(xml, "duration");
    return construct(new_event<FadeHeroEvent>(), track, frame, name, goal, seconds);
}

IceShaderEvent* IceShaderEvent::construct(IceShaderEvent* e, addr track, float frame, uint32_t, float seconds, float from, float to) {
    e->prepare_without_name(track, frame, kTable);
    e->seconds = seconds, e->from = from, e->to = to;
    return e;
}
IceShaderEvent* IceShaderEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame"), seconds = number_in(xml, "ttl"), from = number_in(xml, "srcOpacity"), to = number_in(xml, "destOpacity");
    return construct(new_event<IceShaderEvent>(), track, frame, name, seconds, std::clamp(from, 0.0f, 1.0f), std::clamp(to, 0.0f, 1.0f));
}

FlushObjectivesEvent* FlushObjectivesEvent::construct(FlushObjectivesEvent* e, addr track, float frame, uint32_t name, uint32_t now) {
    e->prepare(track, frame, name, kTable);
    e->now = now;
    return e;
}
FlushObjectivesEvent* FlushObjectivesEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    const uint32_t now = flag_in(xml, "overridecurrent", 1);
    return construct(new_event<FlushObjectivesEvent>(), track, frame, name, now);
}
void FlushObjectivesEvent::fire(FlushObjectivesEvent* e, addr) {
    ObjectiveManager::clear_texts(static_cast<ObjectiveManager*>(old::objective_manager()));
    if (e->now) text_was_shown();
}

// ---- cut scenes
PlayCutSceneEvent* PlayCutSceneEvent::construct(PlayCutSceneEvent* e, addr track, float frame, uint32_t name, uint32_t scene, uint32_t shows_hero, uint32_t shows_figures,
    uint32_t bars, float fade_out, float fade_in, uint32_t is_last, uint32_t moves_camera, uint32_t stops_enemies, uint32_t keeps_effects) {
    e->prepare(track, frame, name, kTable);
    e->scene = scene;
    e->shows_hero = shows_hero & 1, e->shows_figures = shows_figures & 1, e->bars = bars & 1, e->is_last = is_last & 1;
    e->moves_camera = moves_camera & 1, e->stops_enemies = stops_enemies & 1, e->keeps_effects = keeps_effects & 1;
    e->fade_out = fade_out, e->fade_in = fade_in;
    return e;
}
PlayCutSceneEvent* PlayCutSceneEvent::read(addr track, zge::XmlDocument* xml) {
    const float frame = number_in(xml, "frame");
    const uint32_t name = name_in(xml, "event"), scene = name_in(xml, "scene");
    const uint32_t hero = flag_in(xml, "hero", 0), figures = flag_in(xml, "entities", 1), bars = flag_in(xml, "letterbox", 1);
    const float out = number_in(xml, "fadeOut", 0.5f), in = number_in(xml, "fadeIn", 0.5f);
    const uint32_t last = flag_in(xml, "finalIGC", 0), camera = flag_in(xml, "cameraModifiers", 0), enemies = flag_in(xml, "disableSpawnedAI", 0), effects = flag_in(xml, "screenFX", 0);
    return construct(new_event<PlayCutSceneEvent>(), track, frame, name, scene, hero, figures, bars, out, in, last, camera, enemies, effects);
}
void PlayCutSceneEvent::fire(PlayCutSceneEvent* e, addr) {
    constexpr float kBarTime = 0.125f;
    if (cut_scenes_are_off() || !e->scene) return;
    set_frame_events(e->bars, kBarTime);
    set_frame_time(0);
    set_fades(e->fade_out, e->fade_in, 0);
    set_scene_value_94(e->moves_camera);
    set_scene_value_90(e->stops_enemies);
    set_keeps_passing(e->keeps_effects);
    show_scene_figures(e->shows_figures);
    freeze_hero(e->shows_hero);
    play_cut_scene(e->scene, e->is_last);
}
FadeCutSceneEvent* FadeCutSceneEvent::construct(FadeCutSceneEvent* e, addr track, float frame, uint32_t name, float fade_out, float fade_in) {
    e->prepare(track, frame, name, kTable);
    e->fade_out = fade_out, e->fade_in = fade_in;
    return e;
}
FadeCutSceneEvent* FadeCutSceneEvent::read(addr track, zge::XmlDocument* xml) {
    const float frame = number_in(xml, "frame");
    const uint32_t name = name_in(xml, "event");
    const float out = number_in(xml, "fadeOut"), in = number_in(xml, "fadeIn");
    return construct(new_event<FadeCutSceneEvent>(), track, frame, name, out, in);
}
void FadeCutSceneEvent::fire(FadeCutSceneEvent* e, addr) {
    if (!cut_scenes_are_off()) set_fades(e->fade_out, e->fade_in, 1);
}

// ---- sounds
SetSoundEvent* SetSoundEvent::construct(SetSoundEvent* e, addr track, float frame, uint32_t name, uint32_t sound, uint16_t volume, uint8_t plays, uint32_t source, uint8_t once, float speed, float distance) {
    e->prepare(track, frame, name, kTable);
    xmn::world::NamedSound::construct(guest::ptr<world::NamedSound>(guest::to_guest(&e->sound)), 0);
    e->source = source;
    e->volume = volume;
    e->plays = plays;
    e->once = uint8_t((e->once & 0xfe) | (once & 1));
    e->speed = speed, e->distance = distance;
    old::name_sound(&e->sound, sound, 0, 1);
    return e;
}
SetSoundEvent* SetSoundEvent::destroy(SetSoundEvent* e, uint32_t with_memory) {
    e->table = kTable;
    xmn::world::NamedSound::destruct(guest::ptr<world::NamedSound>(guest::to_guest(&e->sound)));
    return destroy_event(e, with_memory);
}
SetSoundEvent* SetSoundEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    const uint32_t sound = name_in(xml, "sound");
    int32_t volume = whole_in(xml, "volume", -1);          // 0 to 127
    const int32_t plays = whole_in(xml, "enable", -1), once = whole_in(xml, "oneShot", -1);
    const uint32_t source = name_in(xml, "sourceObject");
    const float speed = number_in(xml, "triggerSpeed", kSame), distance = number_in(xml, "triggerDistance", kSame);
    if (volume != -1) volume = volume << 9 | 0x1fe;
    return construct(new_event<SetSoundEvent>(), track, frame, name, sound, uint16_t(volume), uint8_t(plays), source, uint8_t(once) == 1, speed, distance);
}
void SetSoundEvent::fire(SetSoundEvent* e, addr scene) {
    constexpr float kVolumes = 1.52590219e-05f;
    addr object = scene ? old::object_of_scene(scene, e, 0) : 0;
    auto* s = old::cast<PointSound>(guest::ptr(object), old::kPointSoundType);
    if (!s) {
        if (!e->source) return;
        object = scene ? old::object_of_scene(scene, e, e->source) : guest::to_guest(find_thing(e->source));
        s = old::cast<PointSound>(guest::ptr(object), old::kPointSoundType);
        if (!s) return;
    }
    const addr sound = guest::to_guest(s);
    if ((e->sound.kind & 7) != 1) xmn::world::NamedSound::assign(guest::ptr<world::NamedSound>(sound + 0x28), reinterpret_cast<const world::NamedSound*>(&e->sound));
    if (e->speed != kSame) guest::ref<float>(sound + 0x54) = e->speed;
    if (e->distance != kSame) guest::ref<float>(sound + 0x58) = e->distance * x87(e->distance);
    if (e->plays != kSameState) {
        if (e->plays) PointSound::start(s, e->once & 1);
        else old::end_source(sound + 0x30);
    }
    if (e->volume != kSameVolume) guest::ref<float>(sound + 0x50) = e->volume * x87(kVolumes);
    if (!e->source) return;
    const addr source = guest::to_guest(find_thing(e->source));
    if (source && source != object) xmn::world::AttachedSource::attach(static_cast<world::AttachedSource*>(guest::ptr(sound + 0x30)), static_cast<world::Entity*>(guest::ptr(source)));
}

// ---- colours
ColorSettingEvent* ColorSettingEvent::construct(ColorSettingEvent* e, addr track, float frame, uint32_t, uint32_t setting, uint8_t kind, uint8_t blend, float blur, const uint8_t* color) {
    e->prepare_without_name(track, frame, kTable);
    e->setting = setting;
    e->kind = kind, e->blend = blend;
    e->blur = blur;
    std::copy_n(color, 4, e->color);
    return e;
}
ColorSettingEvent* ColorSettingEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    const uint32_t setting = name_in(xml, "settingName");
    const uint8_t kind = byte_in(xml, "type", 0), blend = byte_in(xml, "blendMode", 0);
    const float blur = number_in(xml, "blurLevel", 1);
    const uint8_t color[] = {byte_in(xml, "red", 0xff), byte_in(xml, "green", 0xff), byte_in(xml, "blue", 0xff), byte_in(xml, "alpha", 0xff)};
    return construct(new_event<ColorSettingEvent>(), track, frame, name, setting, kind, blend, blur, color);
}
void ColorSettingEvent::fire(ColorSettingEvent* e, addr) {
    struct ColorSet { uint32_t name, bytes, blend, padding_0c; uint8_t colors[3][4]; float blur; uint32_t cleared_20; uint8_t always_1, padding_25[3]; uint32_t kind; addr camera; };
    static_assert(sizeof(ColorSet) == 0x30);
    constexpr uint8_t kKinds = 3, kBlends = 6;
    Local<ColorSet> set;
    set->name = e->setting;
    set->bytes = sizeof(ColorSet) - sizeof set->name;
    for (auto& color : set->colors) std::copy_n(e->color, 4, color);
    set->blur = e->blur;
    set->cleared_20 = 0;
    set->always_1 = 1;
    set->camera = old::skeleton_of(port::virtual_call<addr>(guest::ptr(old::camera()), 6));
    port::garbage(&set->padding_0c, 4);
    port::garbage(set->padding_25, 3);
    if (e->kind < kKinds) set->kind = e->kind;
    else port::garbage(&set->kind, 4);
    if (e->blend < kBlends) set->blend = e->blend;
    else port::garbage(&set->blend, 4);
    old::add_color_set(&*set);
}
ColorInstructionEvent* ColorInstructionEvent::construct(ColorInstructionEvent* e, addr track, float frame, uint32_t, const ColorInstruction* instruction) {
    e->prepare_without_name(track, frame, kTable);
    e->instruction = *instruction;
    return e;
}
ColorInstructionEvent* ColorInstructionEvent::read(addr track, zge::XmlDocument* xml) {
    ColorInstruction i{};
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    i.name = name_in(xml, "instructionName");
    i.first = name_in(xml, "setting1"), i.second = name_in(xml, "setting2");
    i.seconds = number_in(xml, "ttl", 5), i.blend_seconds = number_in(xml, "interpolateTime", 5);
    i.next = name_in(xml, "executeNext");
    i.random = number_in(xml, "colorRandom");
    i.pass = byte_in(xml, "pass", 0), i.clears_depth = byte_in(xml, "clearZ", 0);
    i.has_second = i.second != 0;
    return construct(new_event<ColorInstructionEvent>(), track, frame, name, &i);
}
void ColorInstructionEvent::fire(ColorInstructionEvent* e, addr) { old::add_color_effect(&e->instruction); }
ExecuteColorEvent* ExecuteColorEvent::read(addr track, zge::XmlDocument* xml) {
    name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    const uint32_t instruction = name_in(xml, "instructionName");
    ExecuteColorEvent* const e = new_event<ExecuteColorEvent>();
    e->prepare_without_name(track, frame, kTable);
    e->instruction = instruction;
    return e;
}
void ExecuteColorEvent::fire(ExecuteColorEvent* e, addr) {
    if (!old::colors_are_locked()) old::start_color_effect(e->instruction);
}
StopColorEvent* StopColorEvent::construct(StopColorEvent* e, addr track, float frame, uint32_t, uint32_t instruction, uint32_t setting, float seconds, uint32_t next) {
    e->prepare_without_name(track, frame, kTable);
    e->instruction = instruction, e->setting = setting;
    e->seconds = seconds;
    e->next = next;
    return e;
}
StopColorEvent* StopColorEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    const uint32_t instruction = name_in(xml, "instructionName"), setting = name_in(xml, "interpolateToSetting");
    const float seconds = number_in(xml, "interpolateTime");
    const uint32_t next = name_in(xml, "executeNext");
    return construct(new_event<StopColorEvent>(), track, frame, name, instruction, setting, seconds, next);
}
void StopColorEvent::fire(StopColorEvent* e, addr) {
    if (!old::colors_are_locked()) old::change_color_effect(e->instruction, e->setting, e->seconds, e->next);
}
LockColorEvent* LockColorEvent::construct(LockColorEvent* e, addr track, float frame, uint32_t name, uint32_t unlocks) {
    e->prepare(track, frame, name, kTable);
    e->unlocks = unlocks;
    return e;
}
LockColorEvent* LockColorEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    const uint32_t unlocks = flag_in(xml, "unlock", 0);
    return construct(new_event<LockColorEvent>(), track, frame, name, unlocks);
}
void LockColorEvent::fire(LockColorEvent* e, addr) { old::colors_are_locked() = e->unlocks == 0; }

// ---- messages to entities
SendMessageEvent* SendMessageEvent::construct(SendMessageEvent* e, addr track, float frame, uint32_t name, uint32_t message, uint32_t data) {
    e->prepare(track, frame, name, kTable);
    e->message = message, e->data = data;
    return e;
}
SendMessageEvent* SendMessageEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    const uint32_t message = name_in(xml, "message"), data = name_in(xml, "data");
    return construct(new_event<SendMessageEvent>(), track, frame, name, message ? message : zge::name_hash(0, "NONE"), data);
}
void SendMessageEvent::fire(SendMessageEvent* e, addr scene) {
    const addr objects = guest::ref<addr>(scene + 0x24);
    if (!objects) return;
    const addr object = guest::ref<addr>(objects + guest::ref<uint32_t>(e->track + 0x2c) * 4);
    if (!object) return;
    if (const addr entity = old::entity_of_object(object)) port::virtual_call<void>(guest::ptr(entity), 8, e->message, e->data);
}
static void switch_sound_of(SceneEvent* e, addr scene, uint32_t on) {
    if (const addr entity = old::object_of_scene(scene, e, 0)) port::virtual_call<void>(guest::ptr(entity), 8, on ? zge::name_hash(0, "ActivateSound") : zge::name_hash(0, "DeactivateSound"), 0);
}
constexpr uint32_t kEffectObject = 8;                  // a kind of scene object: an effect stands there, with its Effect at +0x70
// ---- the engine's events "SetEmit" and "SetVisible" (zccDirectorSetEmitEvent, zccDirectorSetVisibleEvent) ----
SetEmitEvent* SetEmitEvent::construct(SetEmitEvent* e, addr track, float frame, uint32_t name, uint32_t on) {
    e->prepare(track, frame, name, kEngineTable);
    e->on = on;
    return e;
}
int set_emitters_of(zge::SceneObject* o, uint32_t on) {
    zge::visit_children(o, {old::kSetEmittersOf}, guest::ptr(on));
    if (o->kind() == zge::SceneObject::Emitter) {
        auto* const emitter = static_cast<zge::Emitter*>(o->target.get());
        zge::show_kind(static_cast<zge::EmitterKind*>(emitter->settings.get()), on);
        if (on == 1) emitter->flags |= 2;
    }
    return 1;
}
void SetEmitEvent::set_emitters(SetEmitEvent* e, zge::Director* d) {
    if (zge::SceneObject* const object = object_of(e, d)) set_emitters_of(object, e->on);
}
SetVisibleEvent* SetVisibleEvent::construct(SetVisibleEvent* e, addr track, float frame, uint32_t name, uint32_t on, uint32_t part) {
    e->prepare(track, frame, name, kEngineTable);
    e->on = on, e->part = part;
    return e;
}
int hide_part(zge::GraphicObject* o, SetVisibleEvent* e) {
    if (!o->geometry || o->geometry->part_name != e->part) return 1;
    zge::visit_tree(o, {old::kSetVisible}, guest::ptr(e->on));
    return 0;
}
void SetVisibleEvent::set_visibility(SetVisibleEvent* e, zge::Director* d) {
    zge::SceneObject* const object = object_of(e, d);
    if (!object) return;
    if (object->kind() == zge::SceneObject::Light) {
        zge::Light* const light = zge::light_of(object);
        light->flags = static_cast<uint16_t>((light->flags & ~zge::Light::On) | (e->on & 1));
    } else if (object->kind() == kEffectObject) {
        if (const addr effect = guest::ref<addr>(guest::to_guest(object) + 0x70)) old::turn_effect(effect, static_cast<int>(e->on));
    } else if (!e->part) zge::hide(object, e->on);          // sic: the state goes to what hides
    else if (object->kind() == zge::SceneObject::Model)
        zge::visit_tree(static_cast<zge::ModelInstance*>(object->target.get())->root(), {old::kHidePart}, e);
}
SetEmitEvent* SetEmitEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    const uint32_t on = flag_in(xml, "state", 0);
    SetEmitEvent* const e = new_event<SetEmitEvent>();
    construct(e, track, frame, name, on);
    e->table = kTable;
    return e;
}
void SetEmitEvent::fire(SetEmitEvent* e, addr scene) {
    set_emitters(e, guest::ptr<zge::Director>(scene));
    switch_sound_of(e, scene, e->on);
}
SetVisibleEvent* SetVisibleEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    const uint32_t on = flag_in(xml, "state", 0), part = name_in(xml, "part");
    SetVisibleEvent* const e = new_event<SetVisibleEvent>();
    construct(e, track, frame, name, on, part);
    e->table = kTable;
    return e;
}
void SetVisibleEvent::fire(SetVisibleEvent* e, addr scene) {
    set_visibility(e, guest::ptr<zge::Director>(scene));
    if (const addr entity = old::object_of_scene(scene, e, 0); entity && !old::scene_runs())
        port::virtual_call<void>(guest::ptr(entity), 8, e->on ? zge::name_hash(0, "ActivateSound") : zge::name_hash(0, "DeactivateSound"), 0);
}
} // namespace xmn::world
