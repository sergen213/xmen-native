#pragma once
#include "heroes/scenes.h"

namespace xmn::heroes {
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
