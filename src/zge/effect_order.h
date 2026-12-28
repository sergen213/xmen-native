#pragma once
// Effects as the game asks for them: the order that says what shall be shown where, and the holder that keeps an effect at a scene object.
#include "zge/callback.h"
#include "zge/math.h"

namespace xmn::zge {
struct EffectOrder {                                    // "VFXInstanceInfo": what shall be shown where
    addr table;
    uint8_t unknown_04[0x1c];
    uint32_t entry[8];                                  // of a table by name
    Matrix matrix;
    uint32_t cleared_80, name, owner;                   // owner: object that says where it is; deleted with the order
    addr definition;
    uint16_t flags;
    uint8_t unknown_92[14];
    EffectOrder* construct(uint32_t name, addr owner);  // at the origin, not turned
};
static_assert(offsetof(EffectOrder, owner) == 0x88 && sizeof(EffectOrder) == 0xa0);

struct Held {                                           // what hangs on a holder
    addr table;                                         // slot 2: it hangs on the given holder now
    Ptr<Held> next, previous;
};
static_assert(sizeof(Held) == 12);

struct ObjectHolder {                                   // "ZObjContainer": stands for a scene object to the effects on it
    enum Flag : uint8_t { Gone = 1 };                   // the object is gone and `target` is a copy of its matrix
    addr table;
    uint8_t flags;
    uint8_t unknown_05[3];
    Ptr<Held> held;                                     // the newest one first
    uint32_t unknown_0c;                                // 1 at the start
    uint32_t unknown_10[2];                             // in the list of all holders
    addr target;                                        // the object, or the matrix when it is gone
    addr object;
    addr moved;                                         // told with `context`
    addr context;

    ObjectHolder* construct(addr object, addr moved, void* context); // on top of the base class of all holders
    ObjectHolder* destroy(uint32_t with_memory);
    void set_listener(addr moved, addr context);        // virtual
    addr held_object() const;                           // virtual; 0 once the object is gone
    void hang(Held*);
};
static_assert(sizeof(ObjectHolder) == 0x28 && offsetof(ObjectHolder, target) == 0x18 && offsetof(ObjectHolder, moved) == 0x20);
} // namespace xmn::zge
