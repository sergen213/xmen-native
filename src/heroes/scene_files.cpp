// Events of scenes, made from their XML elements. Every kind has a pool of its own.
#include "heroes/scene_files.h"
#include "heroes/original_scenes.h"
#include "zge/memory.h"
#include <cstring>

namespace xmn::heroes {
namespace {
using port::addr;
using namespace original;

// The attributes of one element. Calls and variables stand on the stack like those of the original: one kind forgets a value.
class Attributes {
    uint32_t node_;
    struct Room { char text[24]; uint32_t value; };
    port::Temporary<Room> room_;
    const char* text(const char* s) const {
        std::strncpy(room_->text, s, sizeof room_->text - 1);
        return room_->text;
    }
public:
    explicit Attributes(uint32_t node) : node_(node) {}
    float number(const char* name, float otherwise = 0) const {
        read_number(node_, text(name), otherwise, reinterpret_cast<float*>(&room_->value), 0);
        float v;
        std::memcpy(&v, &room_->value, sizeof v);
        return v;
    }
    uint32_t name(const char* which) const {
        read_name(node_, text(which), 0, &room_->value, 0);
        return room_->value;
    }
    int32_t whole(const char* name, int32_t otherwise) const {
        read_whole(node_, text(name), otherwise, &room_->value);
        return int32_t(room_->value);
    }
};
template <class E> E* take(addr pool) { return static_cast<E*>(take_from_scene_pool(pool)); }
// A text of the engine; short ones stand inside.
struct EngineText {
    uint32_t table;
    Ptr<char> characters;
    uint32_t unknown_08, length;
    char inside[0x40];
    void clear() {
        table = kEngineTextTable;
        if (characters && characters.get() != inside) zge::operator_delete(characters.get());
    }
};
static_assert(sizeof(EngineText) == 0x50);
template <class F> uint32_t with_attribute(uint32_t node, addr name, uint32_t otherwise, F f) {
    const port::Temporary<EngineText> text, read;
    make_text<EngineText>(&*text, kEmptyText);
    set_text<EngineText>(&*text, attribute_text<EngineText>(node, &*read, name));
    read->clear();
    const uint32_t v = text->length ? f(text->characters.get()) : otherwise;
    text->clear();
    return v;
}
}
uint32_t read_damage_source(uint32_t node, addr name) { return with_attribute(node, name, 0, damage_source_of_text); }
uint32_t read_damage_kind(uint32_t node, addr name) { return with_attribute(node, name, ~0u, damage_kind_of_text); }

// ---- characters -----------------------------------------------------------------------------------------------------------------------------
ActionEvent* construct_advance_event(ActionEvent* e, const SceneTrack* t, float frame, uint32_t name, uint32_t animation, uint32_t argument) {
    e->start(kAdvanceEventTable, t, frame, name);
    e->values[0] = guest::to_guest(t);
    e->values[1] = animation;
    e->values[2] = argument;
    return e;
}
ActionEvent* construct_idle_event(ActionEvent* e, const SceneTrack* t, float frame, float seconds, uint32_t animation) {
    e->start(kIdleEventTable, t, 0, 0);
    e->frame = frame;
    e->values[0] = guest::to_guest(t);
    std::memcpy(&e->values[1], &seconds, sizeof seconds);
    e->values[2] = animation;
    return e;
}
ActionEvent* make_advance_event(const SceneTrack* t, uint32_t node) {
    const Attributes a(node);
    const float frame = a.number("frame");
    const uint32_t target = a.name("target"), animation = a.name("animation");
    return construct_advance_event(take<ActionEvent>(kAdvanceEventPool), t, frame, target, animation, 0);
}
ActionEvent* make_idle_event(const SceneTrack* t, uint32_t node) {
    const Attributes a(node);
    const float frame = a.number("frame"), seconds = a.number("duration");
    const uint32_t animation = a.name("animation");
    return construct_idle_event(take<ActionEvent>(kIdleEventPool), t, frame, seconds, animation);
}
template <port::addr Table, port::addr Pool> SceneEvent* make_behaviour_event(const SceneTrack* t, uint32_t node) {
    const float frame = Attributes(node).number("frame");
    auto* const e = take<SceneEvent>(Pool);
    e->start(Table, t, 0, 0);
    e->frame = frame;
    return e;
}
SceneEvent* make_disable_event(const SceneTrack* t, uint32_t node) { return make_behaviour_event<kDisableEventTable, kDisableEventPool>(t, node); }
SceneEvent* make_enable_event(const SceneTrack* t, uint32_t node) { return make_behaviour_event<kEnableEventTable, kEnableEventPool>(t, node); }

// ---- scenes within scenes ---------------------------------------------------------------------------------------------------------------------
SelectEvent* construct_select_event(SelectEvent* e, const SceneTrack* t, float frame, uint32_t name, uint32_t library, const SelectEvent::Choice* choices) {
    e->start(kSelectEventTable, t, frame, name);
    e->library = library;
    if (choices) std::memcpy(e->choices, choices, sizeof e->choices);
    return e;
}
SelectEvent* make_select_event(const SceneTrack* t, uint32_t node) {
    const Frame frame = Frame::plain(0x2c);
    uint32_t* const values = frame.local<uint32_t>(0);
    // The fourth probability is never read: it is what the stack holds.
    enum : uint32_t { Library, Name, When, Choices };
    const auto read = [&](addr text, uint32_t where, uint32_t depth, bool number, float otherwise = 0) {
        frame.next_call(depth);
        if (number) read_number_at(node, text, otherwise, &values[where], 0);
        else read_name_at(node, text, 0, &values[where], 0);
    };
    read(kSelectTexts[0], Name, 6, false);
    read(kSelectTexts[1], When, 11, true);
    read(kSelectTexts[2], Library, 16, false);
    read(kSelectTexts[3], Choices, 21, false);
    read(kSelectTexts[4], Choices + 2, 6, false);
    read(kSelectTexts[5], Choices + 4, 11, false);
    read(kSelectTexts[6], Choices + 6, 16, false);
    read(kSelectTexts[7], Choices + 1, 21, true, 1);
    read(kSelectTexts[8], Choices + 3, 6, true);
    read(kSelectTexts[9], Choices + 5, 11, true);
    float when;
    std::memcpy(&when, &values[When], sizeof when);
    SelectEvent* const e = construct_select_event(take<SelectEvent>(kSelectEventPool), t, when, values[Name], values[Library], reinterpret_cast<const SelectEvent::Choice*>(&values[Choices]));
    port::garbage(&e->choices[3].probability, 4); // no instruction from 0x5e66e0 to 0x5e67fe writes [esp+28]
    return e;
}

// ---- the camera -----------------------------------------------------------------------------------------------------------------------------------
BlurEvent* construct_blur_start(BlurEvent* e, const SceneTrack* t, float frame, uint32_t name, uint8_t strength) {
    e->start(kBlurStartTable, t, frame, name);
    e->strength = strength;
    return e;
}
BlurEvent* construct_blur_stop(BlurEvent* e, const SceneTrack* t, float frame, uint32_t name, float seconds) {
    e->start(kBlurStopTable, t, frame, name);
    e->seconds = seconds;
    return e;
}
BlurEvent* make_blur_start(const SceneTrack* t, uint32_t node) {
    const Attributes a(node);
    const uint32_t name = a.name("event");
    const float frame = a.number("frame");
    const uint32_t strength = uint32_t(a.whole("blurValue", 0));
    return construct_blur_start(take<BlurEvent>(kBlurStartPool), t, frame, name, uint8_t(strength < 0xff ? strength : 0xff));
}
BlurEvent* make_blur_stop(const SceneTrack* t, uint32_t node) {
    const Attributes a(node);
    const uint32_t name = a.name("event");
    const float frame = a.number("frame"), seconds = a.number("interpolateTime");
    return construct_blur_stop(take<BlurEvent>(kBlurStopPool), t, frame, name, seconds);
}
ShakeEvent* construct_shake_event(ShakeEvent* e, const SceneTrack* t, float frame, uint32_t name, float seconds, float period_x, float period_y, float period_z, float x, float y, float z, float focus) {
    e->start(kShakeEventTable, t, frame, name);
    const float values[] = {seconds, period_x, period_y, period_z, x, y, z, focus};
    std::memcpy(e->values, values, sizeof values);
    return e;
}
ShakeEvent* make_shake_event(const SceneTrack* t, uint32_t node) {
    const Attributes a(node);
    const uint32_t name = a.name("event");
    const float frame = a.number("frame");
    float v[8];
    constexpr const char* kNames[] = {"duration", "periodX", "periodY", "periodZ", "magnitudeX", "magnitudeY", "magnitudeZ", "focalDistance"};
    for (uint32_t i = 0; i < 8; ++i) v[i] = a.number(kNames[i]);
    return construct_shake_event(take<ShakeEvent>(kShakeEventPool), t, frame, name, v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7]);
}
SplineEvent* construct_spline_event(SplineEvent* e, const SceneTrack* t, float frame, uint32_t name, uint32_t place, uint32_t target) {
    e->start(kSplineEventTable, t, frame, name);
    e->place_name = place;
    e->target_name = target;
    e->place = e->target = 0;
    return e;
}
SplineEvent* make_spline_event(const SceneTrack* t, uint32_t node) {
    const Attributes a(node);
    const uint32_t name = a.name("event");
    const float frame = a.number("frame");
    const uint32_t place = a.name("positionSpline"), target = a.name("targetSpline");
    return construct_spline_event(take<SplineEvent>(kSplineEventPool), t, frame, name, place, target);
}

// ---- damage ------------------------------------------------------------------------------------------------------------------------------------------
ApplyDamageEvent* construct_apply_damage(ApplyDamageEvent* e, const SceneTrack* t, float frame, uint32_t name, uint32_t source, uint32_t kind, float amount) {
    e->start(kApplyDamageTable, t, frame, name);
    e->source = source;
    std::memset(static_cast<void*>(&e->damage), 0, sizeof e->damage);
    e->damage.kind = kind;
    e->damage.amount = amount;
    return e;
}
ApplyDamageEvent* make_apply_damage(const SceneTrack* t, uint32_t node) {
    const Attributes a(node);
    const uint32_t name = a.name("event");
    const float frame = a.number("frame");
    const uint32_t source = a.name("source"), kind = read_damage_kind(node, kTypeText);
    const float amount = a.number("amount");
    return construct_apply_damage(take<ApplyDamageEvent>(kApplyDamagePool), t, frame, name, source, kind, amount);
}
AddRuleEvent* construct_add_rule(AddRuleEvent* e, const SceneTrack* t, float frame, uint32_t name, int32_t state, int32_t pool, int32_t output, int32_t source, int32_t kind, float factor) {
    e->start(kAddRuleTable, t, frame, name);
    e->state = state;
    e->pool = pool;
    e->output = output;
    e->source = source;
    e->kind = kind;
    e->factor = factor;
    return e;
}
AddRuleEvent* make_add_rule(const SceneTrack* t, uint32_t node) {
    const Attributes a(node);
    const uint32_t name = a.name("event");
    const float frame = a.number("frame");
    const int32_t state = a.whole("matchState", -1), pool = a.whole("matchPool", -1), output = a.whole("outputPool", 0);
    const uint32_t source = read_damage_source(node, kSourceText), kind = read_damage_kind(node, kTypeText);
    const float factor = a.number("coefficient");
    return construct_add_rule(take<AddRuleEvent>(kAddRulePool), t, frame, name, state, pool, output, int32_t(source), int32_t(kind), factor);
}
RulesEvent* construct_reset_rules(RulesEvent* e, const SceneTrack* t, float frame, uint32_t name) {
    e->start(kResetRulesTable, t, frame, name);
    return e;
}
RulesEvent* construct_add_threshold(RulesEvent* e, const SceneTrack* t, float frame, uint32_t name, float percent) {
    e->start(kAddThresholdTable, t, frame, name);
    e->percent = percent;
    return e;
}
RulesEvent* construct_reset_thresholds(RulesEvent* e, const SceneTrack* t, float frame, uint32_t name) {
    e->start(kResetThresholdsTable, t, frame, name);
    return e;
}
RulesEvent* make_reset_rules(const SceneTrack* t, uint32_t node) {
    const Attributes a(node);
    const uint32_t name = a.name("event");
    const float frame = a.number("frame");
    return construct_reset_rules(take<RulesEvent>(kResetRulesPool), t, frame, name);
}
RulesEvent* make_add_threshold(const SceneTrack* t, uint32_t node) {
    const Attributes a(node);
    const uint32_t name = a.name("event");
    const float frame = a.number("frame"), percent = a.number("percent");
    return construct_add_threshold(take<RulesEvent>(kAddThresholdPool), t, frame, name, percent);
}
RulesEvent* make_reset_thresholds(const SceneTrack* t, uint32_t node) {
    const Attributes a(node);
    const uint32_t name = a.name("event");
    const float frame = a.number("frame");
    return construct_reset_thresholds(take<RulesEvent>(kResetThresholdsPool), t, frame, name);
}

// ---- sounds ------------------------------------------------------------------------------------------------------------------------------------------
SoundEvent* construct_sound_event(SoundEvent* e, const SceneTrack* t, float frame, uint32_t name, uint32_t sound, uint32_t object, uint8_t stops_with_scene) {
    e->start(kSoundEventTable, t, frame, name);
    make_voice(&e->sound, 0);
    make_tracker(guest::to_guest(&e->tracker));
    e->stops_with_scene = uint8_t((e->stops_with_scene & ~1) | (stops_with_scene & 1));
    e->object = object;
    load_voice(&e->sound, sound, 1, 1);
    return e;
}
SoundEvent* make_sound_event(const SceneTrack* t, uint32_t node) {
    const Attributes a(node);
    const uint32_t name = a.name("event");
    const float frame = a.number("frame");
    const uint32_t sound = a.name("sound"), object = uint32_t(a.whole("sourceObject", 0));
    const uint32_t stops = with_attribute(node, kStopsText, 0, [](const char* text) { return uint32_t(*text == '0'); });
    return construct_sound_event(take<SoundEvent>(kSoundEventPool), t, frame, name, sound, object, uint8_t(stops));
}
SoundEvent* release_sound_event(SoundEvent* e, uint32_t release) {
    e->table = kSoundEventTable;
    destroy_tracker(guest::to_guest(&e->tracker));
    forget_voice(&e->sound);
    e->table = kSceneEventTable;
    if (release & 1) return_to_scene_pool(kSoundEventPool, e);
    return e;
}
} // namespace xmn::heroes
