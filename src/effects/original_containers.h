#pragma once
// The variables and tables of the containers and of the heap of effects.
#include "effects/original.h"

namespace xmn::effects::original {
inline constexpr addr kEngineHeap = 0x9b4df0;
inline constexpr addr kContainers = 0x4a567f0;             // zge::List
inline constexpr Global<zge::ClassPool> bone_containers{0x4ab1170}, point_containers{0x4ab1290}, container_matrices{0x4ab1088};
inline constexpr addr kContainerTable = 0x7fb1c4, kBoneContainerTable = 0x7fb18c, kPointContainerTable = 0x7fb1fc;
inline constexpr addr kFoundChild = 0x49b50d4, kFindChild = 0x40db40; // what the visitor finds, and the visitor
inline constexpr addr kLinkType = 0x8bb494, kEffectType = 0x8bb424, kPartType = 0x8bb4ac; // for dynamic_cast
inline constexpr addr kHeap = 0x4a56800, kHeapMemory = 0x4aaf508, kHeapName = image::text<0x7fb230, "VFX heap">();
inline const image::Start<uint32_t> kHeapBytes{0x85d1fc, 0xbb800};  // how large the heap of effects will be
} // namespace xmn::effects::original
