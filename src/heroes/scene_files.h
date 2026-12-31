#pragma once
#include "heroes/original_scenes.h"
#include "heroes/scenes.h"
#include <cstring>

namespace xmn::heroes {
// The attributes of one element. Calls and variables stand on the stack like those of the original: one kind of event forgets a value.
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
        original::read_number(node_, text(name), otherwise, reinterpret_cast<float*>(&room_->value), 0);
        float v;
        std::memcpy(&v, &room_->value, sizeof v);
        return v;
    }
    uint32_t name(const char* which, uint32_t otherwise = 0) const {
        original::read_name(node_, text(which), otherwise, &room_->value, 0);
        return room_->value;
    }
    int32_t whole(const char* name, int32_t otherwise) const {
        original::read_whole(node_, text(name), otherwise, &room_->value);
        return int32_t(room_->value);
    }
    uint32_t flag(const char* name) const {
        original::read_flag(node_, text(name), 0, &room_->value);
        return room_->value;
    }
};
ActionEvent* construct_advance_event(ActionEvent* e, const SceneTrack* t, float frame, uint32_t name, uint32_t animation, uint32_t argument);
ActionEvent* construct_idle_event(ActionEvent* e, const SceneTrack* t, float frame, float seconds, uint32_t animation);
ActionEvent* make_advance_event(const SceneTrack* t, uint32_t node);
ActionEvent* make_idle_event(const SceneTrack* t, uint32_t node);
SceneEvent* make_disable_event(const SceneTrack* t, uint32_t node);
SceneEvent* make_enable_event(const SceneTrack* t, uint32_t node);
SelectEvent* construct_select_event(SelectEvent* e, const SceneTrack* t, float frame, uint32_t name, uint32_t library, const SelectEvent::Choice* choices);
SelectEvent* make_select_event(const SceneTrack* t, uint32_t node);
BlurEvent* construct_blur_start(BlurEvent* e, const SceneTrack* t, float frame, uint32_t name, uint8_t strength);
BlurEvent* construct_blur_stop(BlurEvent* e, const SceneTrack* t, float frame, uint32_t name, float seconds);
BlurEvent* make_blur_start(const SceneTrack* t, uint32_t node);
BlurEvent* make_blur_stop(const SceneTrack* t, uint32_t node);
ShakeEvent* construct_shake_event(ShakeEvent* e, const SceneTrack* t, float frame, uint32_t name, float seconds, float period_x, float period_y, float period_z, float x, float y, float z, float focus);
ShakeEvent* make_shake_event(const SceneTrack* t, uint32_t node);
SplineEvent* construct_spline_event(SplineEvent* e, const SceneTrack* t, float frame, uint32_t name, uint32_t place, uint32_t target);
SplineEvent* make_spline_event(const SceneTrack* t, uint32_t node);
ApplyDamageEvent* construct_apply_damage(ApplyDamageEvent* e, const SceneTrack* t, float frame, uint32_t name, uint32_t source, uint32_t kind, float amount);
ApplyDamageEvent* make_apply_damage(const SceneTrack* t, uint32_t node);
AddRuleEvent* construct_add_rule(AddRuleEvent* e, const SceneTrack* t, float frame, uint32_t name, int32_t state, int32_t pool, int32_t output, int32_t source, int32_t kind, float factor);
AddRuleEvent* make_add_rule(const SceneTrack* t, uint32_t node);
RulesEvent* construct_reset_rules(RulesEvent* e, const SceneTrack* t, float frame, uint32_t name);
RulesEvent* construct_add_threshold(RulesEvent* e, const SceneTrack* t, float frame, uint32_t name, float percent);
RulesEvent* construct_reset_thresholds(RulesEvent* e, const SceneTrack* t, float frame, uint32_t name);
RulesEvent* make_reset_rules(const SceneTrack* t, uint32_t node);
RulesEvent* make_add_threshold(const SceneTrack* t, uint32_t node);
RulesEvent* make_reset_thresholds(const SceneTrack* t, uint32_t node);
SoundEvent* construct_sound_event(SoundEvent* e, const SceneTrack* t, float frame, uint32_t name, uint32_t sound, uint32_t object, uint8_t stops_with_scene);
SoundEvent* make_sound_event(const SceneTrack* t, uint32_t node);
SoundEvent* release_sound_event(SoundEvent* e, uint32_t release);
} // namespace xmn::heroes
