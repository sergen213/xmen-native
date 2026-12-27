#pragma once
// Containers that the game shares with the physics: growing arrays and two maps with open addressing.
#include "movement/world.h"

namespace xmn::movement {
// A map from texts to numbers. The memory: a number of the text for each entry (kFree: none), then the texts, then the values.
struct NameMap {
    static constexpr uint32_t kFree = 0xffffffff;
    Ptr<uint32_t> all;
    int32_t count, mask;                           // the room is mask + 1, a power of two
    NameMap* construct();
    void free();
    void set(const char* name, uint32_t value);    // the text itself is not copied
    int32_t find(const char* name) const;          // behind the last entry: not there
    void remove(int32_t);
    int32_t first() const;
    uint32_t value(int32_t i) const { return all.get()[(mask + 1) * 2 + i]; }
    void resize(int32_t room);
};
// The same from objects to numbers. A free entry is 0.
struct ObjectMap {
    Ptr<addr> all;
    int32_t count, mask;
    ObjectMap* construct();
    void free();
    void set(addr object, uint32_t value);
    int32_t find(addr object) const;
    uint32_t get(addr object, uint32_t* value) const; // 1: not there
    void remove(int32_t);
    int32_t first() const { return next(-1); }
    int32_t next(int32_t) const;
    uint32_t value(int32_t i) const { return all.get()[mask + 1 + i]; }
    bool* has(bool* result, int32_t i) const;      // also asked of a NameMap
    void resize(int32_t room);
};
// The memory of the physics, as far as every kind of it has the same fields.
struct Memory {
    uint32_t table, unknown_04[3], unknown_10, unknown_14, users, unknown_1c;
    addr pile, unknown_24, pile_start, pile_end;   // 20: room for single function calls
    uint32_t unknown_30[7];
    Memory* construct();
    void set_pile(addr start, uint32_t bytes);
};
static_assert(offsetof(Memory, pile) == 0x20 && sizeof(Memory) == 0x4c);

// Which layers of the world touch each other. A thing says: layer (5 bits), its part of the group, the part that it ignores (5 bits each),
// group (16 bits).
struct LayerFilter {
    uint32_t table;
    uint16_t bytes, users;
    uint32_t tables[4];                            // it answers in five roles
    uint32_t last_group, touched[32];
    LayerFilter* construct();
    bool* touch(bool* result, uint32_t a, uint32_t b) const;
    void allow(uint32_t layers, uint32_t others), forbid(uint32_t layers, uint32_t others); // one bit for each layer
};
static_assert(offsetof(LayerFilter, touched) == 0x1c);
struct ShapeRay;
bool* ray_touches(void* role, bool* result, const ShapeRay*, void* parts, uint32_t part); // the role of the filter for parts of a shape
} // namespace xmn::movement
