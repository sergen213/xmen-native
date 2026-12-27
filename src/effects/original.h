#pragma once
// Addresses of the original that the definitions of effects use: engine functions, pools and virtual tables.
#include "heroes/original.h"
#include "heroes/original_scenes.h"
#include "zge/camera.h"

namespace xmn::effects::original {
using port::addr;
using heroes::original::Global;
using heroes::original::plain, heroes::original::method;

// ---- bases that belong to the engine
inline constexpr auto create_definition = method<void(void*, uint32_t name)>(0x45e190);
inline constexpr auto end_definition = method<void(void*)>(0x45e220);
inline constexpr auto create_function = method<void(void*, uint32_t name)>(0x479520);
inline constexpr auto end_function = method<void(void*)>(0x4795b0);
inline constexpr auto function_of_name = plain<void*(uint32_t name)>(0x4795f0); // nullptr: none that is in use
inline constexpr Global<zge::HashTable> definitions{0x4a48034};
inline constexpr auto create_part = method<void(void*, void* effect, const void* definition)>(0x44efc0);
inline constexpr auto end_part = method<void(void*)>(0x44f070);
inline constexpr auto make_element_of = method<void(void* part)>(0x44f100);
inline constexpr auto draw_part = method<void(void*, uint32_t)>(0x44f160);

// ---- memory
inline constexpr auto allocate_definition = plain<void*(uint32_t bytes, uint32_t line, addr text)>(0x46bd10);
inline constexpr auto free_definition = plain<void(void*)>(0x46bd30);
inline constexpr auto allocate_part = plain<void*(uint32_t bytes, uint32_t line, addr text)>(0x46bce0);
inline constexpr auto free_part = plain<void(void*)>(0x46bd00);
inline constexpr auto set_effect_heap_size = plain<void(uint32_t)>(0x46bd40);
inline constexpr uint32_t kPartLine = 0x605, kElementLine = 0x60e, kBindingLine = 0x610, kFunctionLine = 0x611; // kinds of memory, for the lists of the heap
inline constexpr addr kBindingText = 0x7ceafc, kGroupListText = 0x7ce668, kMaterialListText = 0x7ce6ac, kTransformText = 0x7ce8e0, kActionText = 0x7ce6f0, kDirectorText = 0x7b8d74;
inline constexpr addr kLightText = 0x7ce878, kModelText = 0x7c6294, kLightningText = 0x7ce814, kEmitterText = 0x7c6260, kGroupText = 0x7ce6a4, kBeamText = 0x7ce7e0, kTargetText = 0x7ad060;
inline constexpr addr kSoundText = 0x7ce8ec, kScorchMarkText = 0x7cea10, kAdsrText = 0x7cea98, kPerlinText = 0x7cea3c, kSineText = 0x7cea54, kCurveText = 0x7cea68, kSwitchText = 0x7cea80;
inline constexpr Global<zge::ClassPool> transform_parts{0x8d8858}, group_parts{0x4ab1104};

// ---- virtual tables
inline constexpr addr kTransformTable = 0x7ce8b8, kActionTable = 0x7ce6c8, kDirectorTable = 0x7ce8f8, kLightTable = 0x7ce850, kModelTable = 0x7c626c, kLightningTable = 0x7ce7ec;
inline constexpr addr kEmitterTable = 0x7c62a0, kGroupTable = 0x7ce67c, kBeamTable = 0x7ce7b8, kTargetTable = 0x7ce734, kSoundTable = 0x7ceb98, kScorchMarkTable = 0x7ce9e8;
inline constexpr addr kSoundSetTable = 0x7ceb90, kSoundSetBaseTable = 0x7ac244;
inline constexpr addr kAdsrTable = 0x7cea8c, kPerlinTable = 0x7cea30, kSineTable = 0x7cea48, kCurveTable = 0x7cea5c, kSwitchTable = 0x7cea74;
struct PartTables { addr part, place; };                   // a part is also something that gives a place
inline constexpr PartTables kTransformPart{0x7ceadc, 0x7ceaa4}, kGroupPart{0x7ceb40, 0x7ceb08}, kTargetPart{0x7ce798, 0x7ce760};

// ---- pictures and running effects
inline constexpr auto find_texture = plain<addr(const char* path)>(0x420270);
inline constexpr auto create_material = plain<addr()>(0x46c330);
inline constexpr auto add_texture = plain<void(addr material, addr texture)>(0x46c720);
inline constexpr auto set_material_state = plain<void(addr material, int layer, int state, int value)>(0x46c7a0);
inline constexpr auto release_material = plain<int(addr)>(0x46c410);
inline constexpr auto effect_of_name = plain<heroes::EffectOfElement*(uint32_t name)>(0x44ea60);
inline constexpr auto turn_effect = method<void(heroes::EffectOfElement*, uint32_t is_on)>(0x44e8d0);
inline constexpr auto stop_effect = method<void(heroes::EffectOfElement*)>(0x44e950);
inline constexpr auto compare_with_view = plain<uint32_t(const zge::Camera*, const heroes::Vector* ball)>(0x45c850); // 1: it is outside
} // namespace xmn::effects::original
