#pragma once
// Animations that the program knows by a number, and the file that tells how long parts of animations last.
#include "world/original.h"
#include "zge/containers.h"

namespace xmn::world {
constexpr uint32_t kNumberedAnimations = 0x80;
addr numbered_animation(uint32_t number);                  // looked up at the first call in each level
void forget_numbered_animations();
void play_animation_of_kind(void* hero, uint32_t kind, float blend, uint32_t, uint32_t, uint32_t, uint32_t); // each hero has another one

struct AnimationTimes {                                    // xmenAnimDataManager
    struct Key { uint32_t entity, animation; };
    struct Item { zge::TreeNode node; uint32_t animation; float time; };
    struct Record { Key key; uint32_t time, unknown_0c; }; // of the file; time: 8 bits before the point, 24 behind it
    addr table;
    zge::Tree items;

    static AnimationTimes* construct(AnimationTimes*, const char* path);
    static AnimationTimes* destroy(AnimationTimes*, uint32_t with_memory);
    static void read(AnimationTimes*, const uint8_t* data, uint32_t bytes, uint32_t);
    static addr find(AnimationTimes*, uint32_t entity, uint32_t animation); // the node or 0
};
static_assert(sizeof(AnimationTimes::Item) == 0x1c && sizeof(AnimationTimes::Record) == 0x10);
int is_animation_key_less(const AnimationTimes::Key*, const AnimationTimes::Key*);
int delete_animation_time(AnimationTimes::Item*, void*);
} // namespace xmn::world
