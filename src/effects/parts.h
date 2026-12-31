#pragma once
// Parts of a running effect ("VFXNode"): a tree, in which each part holds the element that shows something. The base belongs to the engine.
#include "heroes/effect_elements.h"

namespace xmn::effects {
using guest::addr;
using heroes::EffectElement, heroes::EffectOfElement, heroes::Vector, heroes::Matrix;
using port::Ptr;
struct Definition;
struct Part;
struct PlaceGiver {                                        // the side of a part that others ask for places
    addr table;
    uint32_t unknown_04;
    Ptr<Part> first_child;
};
struct Part {
    addr table;
    Ptr<Part> next, previous;                              // children of the same parent
    zge::AnyPtr giver;                                     // of the place, when the part has none of its own
    PlaceGiver place;                                      // 10
    uint32_t unknown_1c;
    Ptr<EffectOfElement> effect;                           // 20
    Ptr<Definition> definition;
    Ptr<EffectElement> element;
    float time;
    uint32_t flags;                                        // 30: heroes::EffectPart::Flag
};
static_assert(offsetof(Part, effect) == 0x20 && sizeof(Part) == 0x34);

struct TransformPart : Part {
    uint32_t unknown_34[2];
    uint32_t is_out_of_view;                               // 3c
    static TransformPart* release(TransformPart*, uint32_t how);
    static void join(TransformPart*, PlaceGiver* parent);
    static void draw(TransformPart*, uint32_t);
    static void look_for_view(TransformPart*);
};
static_assert(offsetof(TransformPart, is_out_of_view) == 0x3c);
// The same part as a giver of places: it asks its element, or, while that does not exist, what gives the place to the part itself.
struct TransformPlace : PlaceGiver {
    Part* part() { return guest::ptr<Part>(guest::to_guest(this) - offsetof(Part, place)); }
    static uint32_t is_in_view(TransformPlace*);
    static void get_matrix(TransformPlace*, Matrix* to, uint32_t);
    static void get_place(TransformPlace*, Vector* to, uint32_t);
    static addr matrix(TransformPlace*, uint32_t);
    static addr where(TransformPlace*, uint32_t);
    static void let_go(TransformPlace*);
    static addr model(TransformPlace*);
};
struct GroupPart : Part {
    uint32_t unknown_34;                                   // the second argument of make_part, always 0
    static GroupPart* release(GroupPart*, uint32_t how);
    static uint32_t argument(const GroupPart*);           // unknown_34
};
struct TargetPart : Part {
    uint32_t unknown_34[2];
    static TargetPart* release(TargetPart*, uint32_t how);
};
} // namespace xmn::effects
