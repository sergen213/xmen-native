#pragma once
// Addresses of the original that the definitions of effects use: engine functions, pools and virtual tables.
#include "heroes/original.h"
#include "heroes/original_scenes.h"
#include "zge/camera.h"
#include "zge/frame.h"
#include "zge/memory.h"

namespace xmn::effects::original {
using port::addr;
using heroes::original::Global;
using heroes::original::plain, heroes::original::method;

// ---- bases that belong to the engine
inline constexpr auto create_definition = method<void(void*, uint32_t name)>(0x45e190);
inline constexpr auto end_definition = method<void(void*)>(0x45e220);
inline constexpr Global<zge::HashTable> definitions{0x4a48034};
inline constexpr Global<zge::HashTable> function_definitions{0x4a923d0};
inline constexpr addr kFunctionDefinitionTable = 0x7fb450;
inline constexpr auto create_part = method<void(void*, void* effect, const void* definition)>(0x44efc0);
inline constexpr auto end_part = method<void(void*)>(0x44f070);
inline constexpr auto make_element_of = method<void(void* part)>(0x44f100);
inline constexpr auto draw_part = method<void(void*, uint32_t)>(0x44f160);

// ---- running effects
inline constexpr auto end_place_giver = method<void(void*)>(0x46b7c0), end_holder_link = method<void(void*)>(0x46b740);
inline constexpr Global<zge::HashTable> effects{0x4a453d8};
inline constexpr Global<zge::Heap> effect_heap{0x4a56800};
inline constexpr Global<zge::FrameList> frame_list{0x49c55f4};
// Of all effects. kTextureStore: of zge::TextureStore*. kDoomed: of the list of what shall be destroyed. kUnusedTurn: a zge::Quaternion.
inline constexpr addr kSpeed = 0x85cd2c, kFlags = 0x4aaf3bc, kNoName = 0x49c5240, kDefaultName = 0x49c5260, kTextureStore = 0x49c5264, kDoomed = 0x4ab12d8, kUnusedTurn = 0x49c5250;
inline float effect_speed() { return guest::ref<float>(kSpeed); }
inline bool effects_start_at_once() { return guest::ref<uint8_t>(kFlags) & 1; }
inline uint32_t no_name() { return guest::ref<uint32_t>(kNoName); }
inline constexpr addr kNameBetween = 0x7fa6d0, kEffectFile = 0x7fad20, kReadsByte = 0x59e378;
inline constexpr addr kDrawEffect = 0x44dfa0, kHolderIsGone = 0x44dff0; // what effects tell others to call
inline constexpr addr kUpdateChild = 0x44de50, kDrawChild = 0x44de70, kDropPicturesOfChild = 0x44dea0, kStopChild = 0x44deb0, kRestartChild = 0x44def0, kLetGoOfChild = 0x44df10;
inline constexpr addr kFinishChild = 0x44df30, kBeginChild = 0x44df50, kAskChild = 0x44df70, kCollectFromChild = 0x44df80, kVectorChanged = 0x44de80;
inline constexpr Global<zge::ClassPool> effect_pool{0x4ab1128}, parts{0x4ab1248}, vector_values{0x4ab10e0}, vector_sets{0x4ab1194}, tags{0x4ab1200}, targets{0x4ab126c}, containers{0x4ab12b4};
template <class T> void give_back(T* object, zge::ClassPool& pool) {
    *reinterpret_cast<zge::AnyPtr*>(object) = pool.unused;
    pool.unused = {guest::to_guest(object)};
}

// ---- lines and screens
inline const heroes::Vector& world_up() { return guest::ref<heroes::Vector>(0x85cf60); }
inline uint32_t& path_precision() { return guest::ref<uint32_t>(0x4aaf4c0); }
inline uint32_t screen_width() { return guest::ref<uint32_t>(0x85cd9c); }
inline uint32_t screen_height() { return guest::ref<uint32_t>(0x85cda0); }
inline const heroes::Matrix* projection(const zge::Camera* c) { return guest::ptr<const heroes::Matrix>(guest::to_guest(c) + 0x3a0); }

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
inline constexpr Global<zge::ClassPool> template_elements{0x8d5f90}, message_elements{0x8d5e8c}, bloom_elements{0x8d5be4}, saturation_elements{0x8d5ef8},
    motion_blur_elements{0x8d5ed4}, lens_flare_elements{0x8d5e20};

// ---- virtual tables
inline constexpr addr kTransformTable = 0x7ce8b8, kActionTable = 0x7ce6c8, kDirectorTable = 0x7ce8f8, kLightTable = 0x7ce850, kModelTable = 0x7c626c, kLightningTable = 0x7ce7ec;
inline constexpr addr kEmitterTable = 0x7c62a0, kGroupTable = 0x7ce67c, kBeamTable = 0x7ce7b8, kTargetTable = 0x7ce734, kSoundTable = 0x7ceb98, kScorchMarkTable = 0x7ce9e8,
    kTrailTable = 0x7ce884;
inline constexpr addr kTemplateTable = 0x7ce6fc, kMessageTable = 0x7ce924, kBloomTable = 0x7ce958, kSaturationTable = 0x7ce984, kMotionBlurTable = 0x7ce9b0, kLensFlareTable = 0x7ce824;
inline constexpr addr kTemplateText = 0x7ce724, kMessageText = 0x7ce94c, kBloomText = 0x7fb304, kSaturationText = 0x7fe330, kMotionBlurText = 0x7ce9d8, kLensFlareText = 0x7fe374,
    kTrailText = 0x7ce8ac;
inline constexpr addr kTemplateElementTable = 0x7c6d0c, kMessageElementTable = 0x7c694c, kBloomElementTable = 0x7c6414, kSaturationElementTable = 0x7c6ae4,
    kMotionBlurElementTable = 0x7c6a5c, kLensFlareElementTable = 0x7c673c;
inline constexpr addr kLensFlareOrder = 0x8d5c90;              // what the effect "LensFlare" is created with, one for all
inline constexpr addr kTemplateFunctionTable = 0x7cea20;
inline constexpr addr kSoundSetTable = 0x7ceb90, kSoundSetBaseTable = 0x7ac244;
inline constexpr addr kAdsrTable = 0x7cea8c, kPerlinTable = 0x7cea30, kSineTable = 0x7cea48, kCurveTable = 0x7cea5c, kSwitchTable = 0x7cea74, kTemplateTable = 0x7cea20, kTemplateInstanceTable = 0x7c6f88, kTemplateText = 0x7ce724;
struct PartTables { addr part, place; };                   // a part is also something that gives a place
inline constexpr PartTables kTransformPart{0x7ceadc, 0x7ceaa4}, kGroupPart{0x7ceb40, 0x7ceb08}, kTargetPart{0x7ce798, 0x7ce760}, kPart{0x7facb0, 0x7fac78};
inline constexpr PartTables kBaseTables{0x7fb17c, 0x7fb144}, kEffectTables{0x7fac0c, 0x7fabd4}; // of the link to what it hangs on, and as a giver of places
inline constexpr addr kEffectTable = 0x7fac1c, kOrderTable = 0x7bb1a4, kDefinitionTable = 0x7faf38, kFunctionInstanceTable = 0x7fb420;
inline constexpr addr kTargetsTable = 0x7facf8, kTagTable = 0x7fac48, kMaskTable = 0x7fac38, kVectorsTable = 0x7fac58, kModifierTable = 0x7fac68, kVectorValueTable = 0x7face0, kValueTable = 0x7fad08;

// ---- pictures and running effects
inline constexpr auto create_material = plain<addr()>(0x46c330);
inline constexpr auto add_texture = plain<void(addr material, addr texture)>(0x46c720);
inline constexpr auto set_material_state = plain<void(addr material, int layer, int state, int value)>(0x46c7a0);
inline constexpr auto release_material = plain<int(addr)>(0x46c410);
inline constexpr auto effect_of_name = plain<heroes::EffectOfElement*(uint32_t name)>(0x44ea60);
inline constexpr auto turn_effect = method<void(heroes::EffectOfElement*, uint32_t is_on)>(0x44e8d0);
inline constexpr auto stop_effect = method<void(heroes::EffectOfElement*)>(0x44e950);
inline constexpr auto compare_with_view = plain<uint32_t(const zge::Camera*, const heroes::Vector* ball)>(0x45c850); // 1: it is outside
} // namespace xmn::effects::original
