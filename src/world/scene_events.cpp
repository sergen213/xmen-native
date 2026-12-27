#include "world/scene_events.h"
#include "world/cut_scene.h"
#include "world/level_things.h"
#include "world/objectives.h"
#include "zge/text.h"
#include <algorithm>
#include <bit>

namespace xmn::world {
namespace {
namespace old = original;
template <class Event> Event* new_event() { return static_cast<Event*>(take(guest::ref<Pool>(Event::kPool))); }
// The functions that read hand the address on to the C library of the game.
template <class T, auto Read, class... More> T value_in(zge::XmlDocument* xml, const char* key, T usual, More... more) {
    port::Temporary<T> v;
    Read(xml, key, usual, &*v, more...);
    return *v;
}
uint32_t name_in(zge::XmlDocument* xml, const char* key) { return value_in<uint32_t, zge::read_name>(xml, key, 0, nullptr); }
float number_in(zge::XmlDocument* xml, const char* key, float usual = 0) { return value_in<float, zge::read_range>(xml, key, usual, nullptr); }
uint32_t flag_in(zge::XmlDocument* xml, const char* key, int32_t usual) { return uint32_t(value_in<int32_t, zge::read_flag>(xml, key, usual)); }
int32_t whole_in(zge::XmlDocument* xml, const char* key, int32_t usual) { return value_in<int32_t, zge::read_number>(xml, key, usual); }
uint8_t byte_in(zge::XmlDocument* xml, const char* key, uint8_t usual) { return value_in<uint8_t, zge::read_byte>(xml, key, usual); }
bool cut_scenes_are_off() { return guest::ref<uint32_t>(guest::ref<addr>(old::game_objects() + 8)) == 7; }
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
    set_scene_unknown_94(e->moves_camera);
    set_scene_unknown_90(e->stops_enemies);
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
    old::construct_speech_sound(guest::to_guest(&e->sound), 0);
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
    old::destruct_speech_sound(guest::to_guest(&e->sound));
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
    if ((e->sound.kind & 7) != 1) old::set_sound(sound + 0x28, &e->sound);
    if (e->speed != kSame) guest::ref<float>(sound + 0x54) = e->speed;
    if (e->distance != kSame) guest::ref<float>(sound + 0x58) = e->distance * x87(e->distance);
    if (e->plays != kSameState) {
        if (e->plays) PointSound::start(s, e->once & 1);
        else old::end_source(sound + 0x30);
    }
    if (e->volume != kSameVolume) guest::ref<float>(sound + 0x50) = e->volume * x87(kVolumes);
    if (!e->source) return;
    const addr source = guest::to_guest(find_thing(e->source));
    if (source && source != object) old::attach_sound(guest::ptr(sound + 0x30), guest::ptr(source));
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
    struct ColorSet { uint32_t name, bytes, blend, unknown_0c; uint8_t colors[3][4]; float blur; uint32_t unknown_20; uint8_t unknown_24, unknown_25[3]; uint32_t kind; addr camera; };
    static_assert(sizeof(ColorSet) == 0x30);
    constexpr uint8_t kKinds = 3, kBlends = 6;
    Local<ColorSet> set;
    set->name = e->setting;
    set->bytes = sizeof(ColorSet) - sizeof set->name;
    for (auto& color : set->colors) std::copy_n(e->color, 4, color);
    set->blur = e->blur;
    set->unknown_20 = 0;
    set->unknown_24 = 1;
    set->camera = old::skeleton_of(port::virtual_call<addr>(guest::ptr(old::camera()), 6));
    port::garbage(&set->unknown_0c, 4);
    port::garbage(set->unknown_25, 3);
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
SetEmitEvent* SetEmitEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    const uint32_t on = flag_in(xml, "state", 0);
    SetEmitEvent* const e = new_event<SetEmitEvent>();
    old::construct_emit_event(e, track, frame, name, on);
    e->table = kTable;
    return e;
}
void SetEmitEvent::fire(SetEmitEvent* e, addr scene) {
    old::fire_emit_event(e, scene);
    switch_sound_of(e, scene, e->on);
}
SetVisibleEvent* SetVisibleEvent::read(addr track, zge::XmlDocument* xml) {
    const uint32_t name = name_in(xml, "event");
    const float frame = number_in(xml, "frame");
    const uint32_t on = flag_in(xml, "state", 0), part = name_in(xml, "part");
    SetVisibleEvent* const e = new_event<SetVisibleEvent>();
    old::construct_visible_event(e, track, frame, name, on, part);
    e->table = kTable;
    return e;
}
void SetVisibleEvent::fire(SetVisibleEvent* e, addr scene) {
    old::fire_visible_event(e, scene);
    if (const addr entity = old::object_of_scene(scene, e, 0); entity && !old::scene_runs())
        port::virtual_call<void>(guest::ptr(entity), 8, e->on ? zge::name_hash(0, "ActivateSound") : zge::name_hash(0, "DeactivateSound"), 0);
}
} // namespace xmn::world
