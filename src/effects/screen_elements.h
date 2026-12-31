#pragma once
// Elements that order an effect over the whole picture, and two that show nothing.
#include "heroes/effect_elements.h"
#include "zge/bloom.h"
#include "zge/screen_filters.h"

namespace xmn::effects {
using guest::addr;
using heroes::EffectElement;

struct TemplateElement : EffectElement {
    TemplateElement* create(const void* from);
    TemplateElement* release(uint32_t how);
};
struct MessageElement : EffectElement {
    MessageElement* create(const void* from);
    MessageElement* release(uint32_t how);
};
// The next three give the values of their definitions to the effect. A function of the effect can move some of them: it asks
// for the place of the value by the name of the attribute, which also sets `changed`.
struct BloomElement : EffectElement {
    uint32_t effect;                                       // 14
    zge::BloomSettings settings;                           // 18
    uint16_t changed, unknown_2a;                          // 28
    BloomElement* create(const void* from);
    void update(float seconds);
    uint8_t* value_to_write(uint32_t name);                // nullptr: there is none that can be moved
    BloomElement* release(uint32_t how);
};
struct SaturationElement : EffectElement {
    uint32_t effect;                                       // 14
    zge::SaturationSettings settings;                      // 18
    uint16_t changed, unknown_46;                          // 44
    SaturationElement* create(const void* from);
    void update(float seconds);
    void* value_to_write(uint32_t name);
    SaturationElement* release(uint32_t how);
};
struct MotionBlurElement : EffectElement {
    uint32_t unknown_14, effect;                           // 14
    zge::MotionBlurSettings settings;                      // 1c
    uint16_t changed, unknown_56;                          // 54
    MotionBlurElement* create(const void* from);
    void update(float seconds);
    uint8_t* value_to_write(uint32_t name);                // always one of the two strengths
    MotionBlurElement* release(uint32_t how);
};
struct LensFlareElement : EffectElement {                  // orders the flare when it is made
    LensFlareElement* create(const void* from);
    LensFlareElement* release(uint32_t how);
};
static_assert(sizeof(TemplateElement) == 0x14 && sizeof(BloomElement) == 0x2c && sizeof(SaturationElement) == 0x48);
static_assert(sizeof(MotionBlurElement) == 0x58 && offsetof(MotionBlurElement, settings) == 0x1c && offsetof(SaturationElement, changed) == 0x44);
} // namespace xmn::effects
