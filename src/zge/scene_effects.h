#pragma once
// Effects over the whole picture and in the sky ("zgefx"): bloom, lens flares, the sea. A kind of effect is registered by name; what is
// created of it gets a place in one list that is updated and drawn in every frame.
#include "zge/containers.h"

namespace xmn::zge {
struct Camera;
struct EffectKind;
struct RunningEffect {
    enum Flag : uint32_t { Updated = 1, Drawn = 2, Removed = 4 }; // Removed: when the update of all is over
    Ptr<EffectKind> kind;
    uint32_t flags;
    uint16_t unknown_08, unknown_0a;
    Ptr<Camera> camera;                                 // of a bloom
    uint32_t unknown_10[2];
};
static_assert(sizeof(RunningEffect) == 0x18);
struct EffectKind : TreeNode {                          // the key is the hash of the name
    uint32_t one : 1, updated : 1, drawn : 1, count : 10, unknown_flags : 19; // one: its creation gives a handle
    uint32_t unknown_18, unknown_1c;
    Callback<void(EffectKind*)> start, end;
    Callback<int(RunningEffect*, uint32_t)> create;     // 0: it does not work
    Callback<void(RunningEffect*)> update, draw, remove;
    Callback<void(RunningEffect*, uint32_t)> change;
};
static_assert(sizeof(EffectKind) == 0x3c);
constexpr uint32_t kNoEffect = ~0u;

int start_scene_effects();                              // 0 if they run already
int end_scene_effects();                                // 0 if they do not run
uint32_t register_effect(const char* name, const EffectKind*); // its hash; 0 if there is one with this name
void register_effect_kind(const char* name, bool updated, bool drawn, const addr (&)[5]); // create, update, draw, remove, change
uint32_t create_effect(uint32_t name, uint32_t argument); // the address, 0 for kinds without a handle, or kNoEffect
void change_effect(uint32_t effect, uint32_t argument);
void remove_effect(uint32_t effect);
int update_scene_effects(void*);
int draw_scene_effects(void*);
} // namespace xmn::zge
