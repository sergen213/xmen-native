#include "effects/screen_elements.h"
#include "effects/definitions.h"
#include "effects/original.h"
#include "zge/camera.h"
#include "zge/math.h"
#include "zge/renderer.h"
#include "zge/scene_effects.h"
#include "zge/text.h"
#include <cstring>

namespace xmn::effects {
namespace old = original;
namespace {
template <class E> E* begin(E* e, const void* from, addr table) {
    e->zge::VfxElement::create(from);
    e->table = table;
    return e;
}
template <class D> const D& definition_of(const EffectElement& e) { return *reinterpret_cast<const D*>(e.part()->definition.get()); }
template <class E> E* release_element(E* e, addr table, zge::ClassPool& pool, uint32_t how, uint32_t effect = 0) {
    e->table = table;
    if (effect) zge::remove_effect(effect);
    e->end();
    if (how & 1) old::give_back(e, pool);
    return e;
}
zge::Ptr<zge::Camera> first_camera() { return {guest::to_guest(zge::find_camera(0))}; }
// Creates the effect with the settings, or tells it that they changed, and draws into the first part of the camera's picture.
void show(uint32_t& effect, uint32_t name, const void* settings, uint16_t changed, zge::Camera* camera) {
    if (!effect) effect = zge::create_effect(name, guest::to_guest(settings));
    else if (changed & 1) zge::change_effect(effect, guest::to_guest(settings));
    zge::set_section(camera, 0);
    zge::set_clears_depth(camera, 0);
}
// The names of the ways in which two pictures are put together.
uint32_t blend_number(uint32_t name) {
    switch (name) {
    case zge::name_hash(0, "Average"): return 1;
    case zge::name_hash(0, "Add"): return 2;
    case zge::name_hash(0, "Sub"): return 3;
    case zge::name_hash(0, "Merge"): return 4;
    case 0x4146b29: return 5;                              // a name that no text of the game has
    default: return 0;
    }
}
struct LensFlareOrder {                                    // what the effect "LensFlare" is created with
    uint32_t bytes;
    uint8_t unknown_004[0xc];
    heroes::Vector place, direction;                       // 10
    uint8_t color[4];                                      // 30
    float brightness;
    uint32_t width, height, occlusion_rate, layers;        // 38
    uint32_t uses_direction;                               // 48: bit 0
    uint8_t spreads_occlusion;                             // 4c: bit 0
    uint8_t unknown_04d[0x143];
};
static_assert(sizeof(LensFlareOrder) == 0x190 && offsetof(LensFlareOrder, spreads_occlusion) == 0x4c);
} // namespace

TemplateElement* TemplateElement::create(const void* from) { return begin(this, from, old::kTemplateElementTable); }
TemplateElement* TemplateElement::release(uint32_t how) { return release_element(this, old::kTemplateElementTable, *old::template_elements, how); }
MessageElement* MessageElement::create(const void* from) { return begin(this, from, old::kMessageElementTable); }
MessageElement* MessageElement::release(uint32_t how) { return release_element(this, old::kMessageElementTable, *old::message_elements, how); }

BloomElement* BloomElement::create(const void* from) {
    begin(this, from, old::kBloomElementTable);
    const auto& d = definition_of<BloomDefinition>(*this);
    changed = 0;
    effect = 0;
    settings.camera = first_camera();
    std::memcpy(settings.light, d.light, sizeof settings.light);
    settings.blur_levels = d.blur_levels;
    settings.shows = 1;
    settings.strength = d.strength;
    settings.extreme = d.extreme;
    settings.unknown_00 = sizeof settings;
    return this;
}
void BloomElement::update(float seconds) {
    update_modifiers(seconds);
    show(effect, zge::name_hash(0, "Bloom"), &settings, changed, settings.camera.get());
}
uint8_t* BloomElement::value_to_write(uint32_t name) {
    uint8_t* to;
    switch (name) {
    case zge::name_hash(0, "Red"): to = &settings.light[0]; break;
    case zge::name_hash(0, "Green"): to = &settings.light[1]; break;
    case zge::name_hash(0, "Blue"): to = &settings.light[2]; break;
    case zge::name_hash(0, "BlurLevel"): to = &settings.blur_levels; break;
    case zge::name_hash(0, "JitterAddAlpha"): to = &settings.extreme; break;
    case zge::name_hash(0, "FinalAddAlpha"): to = &settings.strength; break;
    default: return nullptr;
    }
    changed |= 1;
    return to;
}
BloomElement* BloomElement::release(uint32_t how) { return release_element(this, old::kBloomElementTable, *old::bloom_elements, how, effect); }

SaturationElement* SaturationElement::create(const void* from) {
    begin(this, from, old::kSaturationElementTable);
    const auto& d = definition_of<SaturationDefinition>(*this);
    changed = 0;
    effect = 0;
    settings.camera = first_camera();
    settings.adds = blend_number(d.blend);
    settings.unknown = d.vertex_blend == zge::name_hash(0, "Add") ? 2 : d.vertex_blend == zge::name_hash(0, "None") ? 1 : 0;
    settings.mode = d.kind == zge::name_hash(0, "Monochrome") ? 1 : d.kind == zge::name_hash(0, "InvMonochrome") ? 2 : 0;
    std::memcpy(&settings.colour, d.blend_color, sizeof settings.colour);
    std::memcpy(&settings.first, d.min_color, sizeof settings.first);
    std::memcpy(&settings.second, d.max_color, sizeof settings.second);
    settings.only_blurred = d.only_blurred;
    settings.unknown_1c = std::bit_cast<uint32_t>(d.depth);
    settings.passes = d.passes;
    settings.bytes = sizeof settings;
    return this;
}
void SaturationElement::update(float seconds) {
    update_modifiers(seconds);
    show(effect, zge::name_hash(0, "Saturation"), &settings, changed, settings.camera.get());
}
void* SaturationElement::value_to_write(uint32_t name) {
    auto* const color = reinterpret_cast<uint8_t*>(&settings.colour);
    void* to;
    switch (name) {
    case zge::name_hash(0, "Red"): to = &color[0]; break;
    case zge::name_hash(0, "Green"): to = &color[1]; break;
    case zge::name_hash(0, "Blue"): to = &color[2]; break;
    case zge::name_hash(0, "NumPasses"): to = &settings.passes; break;
    case zge::name_hash(0, "BlurLevel"): to = &settings.only_blurred; break;
    case zge::name_hash(0, "ZValue"): to = &settings.unknown_1c; break;
    default: return nullptr;
    }
    changed |= 1;
    return to;
}
SaturationElement* SaturationElement::release(uint32_t how) { return release_element(this, old::kSaturationElementTable, *old::saturation_elements, how, effect); }

MotionBlurElement* MotionBlurElement::create(const void* from) {
    begin(this, from, old::kMotionBlurElementTable);
    const auto& d = definition_of<MotionBlurDefinition>(*this);
    changed = 0;
    effect = 0;
    settings.mode = uint8_t(blend_number(d.blend));
    settings.strength = d.strength;
    std::memcpy(&settings.colour, d.color, sizeof settings.colour);
    std::memcpy(settings.numbers, &d.layer, sizeof settings.numbers);
    settings.second_strength = d.glow_strength;
    std::memcpy(&settings.second_colour, d.glow_color, sizeof settings.second_colour);
    settings.second_numbers[0] = settings.second_numbers[1] = d.glow.scale_x; // not scale_y
    settings.second_numbers[2] = d.glow.offset_x;
    settings.second_numbers[3] = d.glow.offset_y;
    settings.camera = first_camera();
    settings.bytes = sizeof settings;
    return this;
}
void MotionBlurElement::update(float seconds) {
    update_modifiers(seconds);
    show(effect, zge::name_hash(0, "FSMotionBlur"), &settings, changed, settings.camera.get());
}
uint8_t* MotionBlurElement::value_to_write(uint32_t name) {
    changed |= 1;
    return name == zge::name_hash(0, "Glow_BlendFactor") ? &settings.second_strength : &settings.strength;
}
MotionBlurElement* MotionBlurElement::release(uint32_t how) { return release_element(this, old::kMotionBlurElementTable, *old::motion_blur_elements, how, effect); }

LensFlareElement* LensFlareElement::create(const void* from) {
    static const float kFull = 255;
    begin(this, from, old::kLensFlareElementTable);
    const auto& d = definition_of<LensFlareDefinition>(*this);
    auto& order = guest::ref<LensFlareOrder>(old::kLensFlareOrder);
    order = {};
    order.bytes = sizeof order;
    port::virtual_call<void>(part()->giver.get(), 3, &order.place, part());
    order.direction.x = 1;
    order.direction.y = order.direction.z = 0;
    for (uint32_t i = 0; i < 4; ++i) order.color[i] = uint8_t(zge::whole_towards_zero(zge::x87(d.color[i]) * kFull));
    order.brightness = d.brightness;
    order.width = order.height = d.size_x;                 // the height in the file is not used
    order.occlusion_rate = d.occlusion_rate;
    order.layers = d.layers;
    order.uses_direction = d.uses_direction & 1;
    order.spreads_occlusion = uint8_t(d.spreads_occlusion & 1);
    zge::create_effect(zge::name_hash(0, "LensFlare"), guest::to_guest(&order));
    return this;
}
LensFlareElement* LensFlareElement::release(uint32_t how) { return release_element(this, old::kLensFlareElementTable, *old::lens_flare_elements, how); }
} // namespace xmn::effects
