#pragma once
// The two kinds of behaviors that the library brings: animation of the values of other behaviors ("CAnimationBehavior") and a picture of
// another package inside an element ("CUIDrawableBehavior"). The program's own kinds are in src/menus.
#include "sidecar/element.h"

namespace xmn::sidecar {
struct UserInterface;

// "IBehaviorFactory": one for each kind, counted by its users. Its functions are AddUser (shared with the program's), RemoveUser and Create.
struct BehaviorFactory {
    enum Function : uint32_t { AddUser = 0, Release = 1, Create = 2 };
    static constexpr addr kAnimationTable = 0x7f6180, kDrawableTable = 0x7f6104;
    addr table;
    uint32_t users;
};

// The block of an animation behavior in a package: which resource has its animations, and the one that plays. The lists inside the
// resource are places counted from their ends, like the descriptions of elements.
struct AnimationData {
    uint32_t resource;
    int32_t current;                                        // -1: none; the one to start when the element is loaded
    float speed;
};

struct AnimationBehavior {
    enum Function : uint32_t { Hear = 0, Release = 1 };
    static constexpr addr kTable = 0x7f6b30, kInterfaceTable = 0x7d0198;
    addr table;
    Ptr<AnimationData> data;
    float time;                                             // of the animation that plays, in seconds
    uint32_t unused_c;
    uint32_t timer;                                         // of the user interface; 0: none

    AnimationBehavior* construct(addr entry, AnimationData* block);
    void destruct() { table = kInterfaceTable; }
    void release_self();                                    // and frees it
    bool hear(Element*, ElementEvent*);
    void start(Element*, int32_t animation);
    void stop(Element*);                                    // takes the timer away
    // Moves the animation `seconds` further and writes what its tracks then say into the blocks of the behaviors they name.
    void step(Element*, const uint8_t* animation, float seconds);
};
static_assert(sizeof(AnimationBehavior) == 0x14 && offsetof(AnimationBehavior, timer) == 0x10);
// The word of another behavior that a track writes: `target` names the element below this one, the kind of behavior and the place in its
// block. 0 if one of them is missing.
uint8_t* animated_word(Element*, const uint8_t* target);
// The shorter way from `from` to `to` (quaternions), `share` of the way: the values of a track of kind 3.
void between_rotations(const float* from, const float* to, float share, float* out);

struct DrawableBehavior {
    enum Function : uint32_t { Hear = 0, Release = 1 };
    static constexpr addr kTable = 0x7f6ba4, kInterfaceTable = 0x7d0198;
    addr table;
    Ptr<char> package;                                      // its path, in the block of the behavior; "": none
    Ptr<UserInterface> child;                               // the picture of the package

    DrawableBehavior* construct(addr entry, char* block);
    void destruct();
    void release_self();                                    // and frees it
    int32_t load(Element*);                                 // the picture below the element, once; 0 if it cannot
    bool hear(Element*, ElementEvent*);
};
static_assert(sizeof(DrawableBehavior) == 0xc);

// The factories' own functions (slots 1 and 2 of their tables).
void release_animation_factory(BehaviorFactory*);
void release_drawable_factory(BehaviorFactory*);
AnimationBehavior* create_animation(BehaviorFactory*, addr entry, AnimationData* block);
DrawableBehavior* create_drawable(BehaviorFactory*, addr entry, char* block);
} // namespace xmn::sidecar
