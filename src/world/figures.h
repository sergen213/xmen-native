#pragma once
// Figures from files, and putting them back into their first pose.
#include "world/original.h"

namespace xmn::zge { struct GraphicObject; struct SceneObject; }
namespace xmn::world {
addr load_figure(const char* path, uint32_t name, uint32_t new_name, int);
zge::SceneObject* figure_of_object(zge::GraphicObject*);   // a model at the place of the object
struct EffectInstance { uint32_t unknown_00[9]; Ptr<uint32_t> objects; Ptr<Ptr<const uint8_t>> definitions; uint32_t unknown_2c[3], count; };
static_assert(offsetof(EffectInstance, objects) == 0x24 && offsetof(EffectInstance, count) == 0x38);
uint32_t spawned_object(const EffectInstance*);            // the last one that the effect made
void reset_figure(zge::SceneObject*);
} // namespace xmn::world
