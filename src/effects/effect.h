#pragma once
// A running effect ("VFXHandle"): its place, the tree of its parts, and what others attached to it.
#include "effects/definitions.h"
#include "effects/original.h"
#include "effects/parts.h"

namespace xmn::effects {
struct HolderLink { addr table; Ptr<HolderLink> next, previous; Ptr<PlaceGiver> holder; }; // hangs the effect on what gives its place
struct Effect;
struct Modifier {                                          // what a game rule attached to an effect; a class for each kind
    enum Kind : uint32_t { Targets = 2, Tag, Vectors, Mask };
    addr table;
    zge::Link link;
    uint32_t kind;                                         // 0c
    static Modifier* of(zge::Link* l) { return guest::ptr<Modifier>(guest::to_guest(l) - offsetof(Modifier, link)); }
};
struct TargetLink { Ptr<Effect> effect; Ptr<TargetLink> next, previous; };
struct TargetsModifier : Modifier {                        // effects that end with this one
    Ptr<TargetLink> first;
    void add(Effect*);
    static void destruct(TargetsModifier*);
    static TargetsModifier* release(TargetsModifier*, uint32_t how);
    static void update(TargetsModifier*, float);           // forgets those that are over
};
struct NumberModifier : Modifier {                         // a tag or a mask
    uint32_t value;
    static NumberModifier* release_tag(NumberModifier*, uint32_t how);
    static NumberModifier* release_mask(NumberModifier*, uint32_t how);
};
struct VectorValue {
    addr table;
    zge::HashEntry entry;                                  // key: the name
    uint32_t unknown_14[3];
    float x, y, z;                                         // 20
    uint32_t unknown_2c;
    static VectorValue* release(VectorValue*, uint32_t how);
};
static_assert(offsetof(VectorValue, x) == 0x20);
struct VectorsModifier : Modifier {
    zge::HashTable values;                                 // 10
    VectorValue* set(uint32_t name, const Vector*);        // nullptr: it has ten already
    static void destruct(VectorsModifier*);
    static VectorsModifier* release(VectorsModifier*, uint32_t how);
};
struct FunctionInstance {                                  // moves one number of an element
    addr table;
    uint32_t unknown_04[2];
    zge::HashEntry entry;                                  // 0c, key: the name
    Ptr<FunctionDefinition> definition;                    // 1c
    Ptr<const struct NumberKind> kind;
    zge::AnyPtr element;                                   // 24
    float time, phase, half_range;
    zge::AnyPtr value;                                     // 34
    static FunctionInstance* construct(FunctionInstance*, FunctionDefinition*, void* element, const NumberKind*);
    static void destruct(FunctionInstance*);
    static uint32_t step(FunctionInstance*, float seconds); // 0: it is over
    static void write(FunctionInstance*, float);
};
static_assert(offsetof(FunctionInstance, value) == 0x34);
struct NumberKind { uint32_t unknown_00[3]; uint32_t name; addr reader; }; // of a number that a function can move; reader says whether it is a byte
struct Order {                                             // what shall be shown where; an effect begins as a copy of it
    addr table;
    uint32_t unknown_04[7];
    zge::HashEntry entry;                                  // 20, key: the name of the effect
    uint32_t unknown_30[4];
    Matrix place;                                          // 40
    Ptr<Part> part;                                        // 80
    uint32_t unknown_84;
    Ptr<PlaceGiver> holder;                                // 88: goes to the effect
    Ptr<Definition> definition;
    uint16_t flags, unknown_92;                            // 90
    void copy(const Order*);
};
struct Effect : Order {
    enum Flag : uint16_t {
        TurnsWithHolder = 1, MovesWithHolder = 2, Lasts = 0xc, GoesWithHolder = 0x10, StartsLater = 0x20,
        PlaceIsOld = 0x200, ViewIsOld = 0x400, IsForgotten = 0x800, IsOutOfView = 0x1000, HasStopped = 0x4000,
    };
    uint32_t unknown_94[3];
    HolderLink link;                                       // a0
    PlaceGiver giver;                                      // b0
    uint32_t unknown_bc;
    Matrix world;                                          // c0
    Ptr<zge::FrameCall> frame_call;                        // 100
    float time;
    uint32_t is_on;                                        // 108
    int32_t users;
    zge::List modifiers;                                   // 110
    Ptr<Part> root;                                        // 11c
    Ptr<zge::HashTable> functions;                         // 120
    Ptr<Ptr<Effect>> reference;                            // 124: a variable that forgets the effect when it stops

    Effect* construct(Order*);
    void destruct();
    void start();
    void add_function(FunctionInstance*);
    Modifier* find(uint32_t kind) const;
    void add(Modifier*);
    void find_world(Matrix* to);
    const Matrix& up_to_date();
    static Effect* release(Effect*, uint32_t how);
    static void look_for_view(Effect*);
    static void get_matrix(Effect*, Matrix* to);
    static const Matrix* matrix(Effect*);
    static void get_place(Effect*, Vector* to);
    static const Vector* where(Effect*);
    static FunctionInstance* function_named(Effect*, uint32_t name);
    static void advance(Effect*, float seconds);
    static uint32_t add_target(Effect*, Effect*);
    static void set_tag(Effect*, uint32_t);
    static void clear_mask(Effect*);
    static void set_vector(Effect*, uint32_t name, const Vector*);
    static void turn_on(Effect*, uint32_t name);           // a part of a group
    static void turn(Effect*, uint32_t on);
    static void stop(Effect*);
    static void restart(Effect*, float seconds);
};
static_assert(sizeof(Order) == 0x94 && offsetof(Effect, giver) == 0xb0 && offsetof(Effect, world) == 0xc0 && offsetof(Effect, root) == 0x11c && sizeof(Effect) == 0x128);
Effect* find_effect(uint32_t name);                        // nullptr: none that is in use
NumberModifier* mask_of(Effect*);
void forget_reference(Ptr<Effect>*);
void set_reference(Ptr<Effect>*, Effect*);
int draw_effect(Effect*);                                  // called every frame
void tell_effect_that_holder_is_gone(void* holder, Effect*);
// What only the restart of a mission's objectives asks for: every running effect is let go by whoever holds it; one that stays with its
// part forgets the effects that its elements have made.
void let_go_of_all_effects();
void stop_effect_of_moved_holder(void* holder, Effect*); // what a director's holder of an effect tells when it is moved away
Order* delete_order(Order*, uint32_t release);           // slot 0; release & 1: the memory too

// The side of an effect that its parts ask for places.
struct EffectGiver : PlaceGiver {
    Effect* effect() { return guest::ptr<Effect>(guest::to_guest(this) - offsetof(Effect, giver)); }
    static uint32_t is_in_view(EffectGiver*);
    static void get_matrix(EffectGiver*, Matrix* to, uint32_t);
    static void get_place(EffectGiver*, Vector* to, uint32_t);
    static const Matrix* matrix(EffectGiver*, uint32_t);
    static const Vector* where(EffectGiver*, uint32_t);
    static addr model(EffectGiver*);
    static void let_go(EffectGiver*);
};
// ---- parts
enum PartFlag : uint32_t { IsOn = 1, HasEnded = 2, NeverAgain = 0xc, IsOver = 0x10, ChildrenAreOver = 0x20, StaysWithPart = 0x40, HasNoView = 0x200, IsDone = 0x400 };
uint32_t visit_children(PlaceGiver*, addr visitor, const void* argument); // 0: a visitor ended it
Part* construct_part(Part*, Effect*, Definition*);
void destruct_part(Part*);
Part* release_part(Part*, uint32_t how);
Modifier* modifier_of_part(Part*, uint32_t kind);
void make_element(Part*);
uint32_t update_part(Part*, float seconds);
void collect_from_children(Part*, const void* argument);
void join_part(Part*, PlaceGiver* parent);
void draw_part_and_children(Part*);
// What a part does for itself and, with `children`, passes on to them.
void drop_part_pictures(Part*);
void stop_part(Part*, uint32_t children);
void restart_part(Part*, float seconds);
void finish_part(Part*, uint32_t children);
void begin_part(Part*, uint32_t children);
void forget_part_effects(Part*, uint32_t children);      // its element lets go of the effects that it has made
void let_go_of_part(PlaceGiver*);
uint32_t is_part_on(Part*);
uint32_t part_is_done(Part*);                              // and all of its children
namespace visitors {                                       // for visit_children(); 0 ends the visit
int update(Part*, PlaceGiver*, const float* seconds);
int draw(Part*, PlaceGiver*, const void*);
int drop_pictures(Part*, PlaceGiver*, const void*);
int stop(Part*, PlaceGiver*, const void*);
int forget_effects(Part*, PlaceGiver*, const void*);
int restart(Part*, PlaceGiver*, const float* seconds);
int let_go(Part*, PlaceGiver*, const void*);
int finish(Part*, PlaceGiver*, const void*);
int begin(Part*, PlaceGiver*, const void*);
int ask(Part*, PlaceGiver*, uint32_t* done);
int collect(Part*, PlaceGiver*, const void* argument);
}
} // namespace xmn::effects
