#pragma once
// The crystals of MMoldNCB. A memory bank is behind a shield crystal; guardian crystals around it make enemies come out. Destroying
// the shield wakes the guardians of one wave, destroying all of them opens the bank, and a button then destroys it. Each crystal hears
// of the damage of its destructible and is a mark on the radar; both are interfaces of the original, with its tables.
#include "heroes/objects.h"

namespace xmn::heroes {
struct MMoldNCB;

struct CrystalMark {                               // the part of a crystal that the radar keeps
    uint32_t table;
    uint8_t visible;
    uint8_t unused[3];
};

struct CrystalEffect {                             // the picture of one state of a crystal
    uint32_t started;
    Ptr<Director> director;
    void show();
};

struct GuardianCrystal {
    enum State : uint32_t { Shielded, Active, Destroyed };
    uint32_t table;
    CrystalMark mark;
    Ptr<SpawnManager> spawners[3];                                                  // 0c
    Ptr<Destructible> crystal;                                                      // 18
    Ptr<Trigger> flame;                                                             // hurts while the crystal is shielded
    uint32_t points[3];                                                             // 20: where each spawner lets enemies out for it
    uint32_t state;
    Ptr<MMoldNCB> mission;                                                          // 30
    Ptr<Director> created;                                                          // the effects are placed by it
    CrystalEffect effects[3];                                                       // 38: of each state

    GuardianCrystal* construct(uint32_t crystal_name, uint32_t flame_name, uint32_t spawner_a, uint32_t spawner_b, uint32_t spawner_c,
        uint32_t point_a, uint32_t point_b, uint32_t point_c, MMoldNCB* of);
    void destruct();
    GuardianCrystal* destroy(uint32_t flags);
    void set_state(uint32_t to);
    void damaged(uint32_t, uint32_t);              // told by the destructible
    static void mark_position(CrystalMark*, Vector* to);
    static uint32_t mark_shown(CrystalMark*);
};
static_assert(offsetof(GuardianCrystal, crystal) == 0x18 && offsetof(GuardianCrystal, state) == 0x2c && sizeof(GuardianCrystal) == 0x50);

struct MemoryBank {
    enum State : uint32_t { Active, Shielded, Exposed, Buttonable, Destroyed };
    uint32_t table;
    CrystalMark mark;
    Ptr<Destructible> shield;                                                       // 0c
    Ptr<Button> button;
    Ptr<Trigger> flame, hurt;                                                       // 14
    Ptr<Trigger> button_text;                                                       // 1c
    uint32_t state;
    Ptr<MMoldNCB> mission;                                                          // 24
    Ptr<Director> created;
    CrystalEffect effects[5];                                                       // 2c: of each state

    MemoryBank* construct(uint32_t shield_name, uint32_t flame_name, uint32_t button_name, uint32_t text_name, uint32_t hurt_name, MMoldNCB* of);
    void destruct();
    MemoryBank* destroy(uint32_t flags);
    void set_state(uint32_t to);
    void damaged(uint32_t, uint32_t);
    static void mark_position(CrystalMark*, Vector* to);
    static uint32_t mark_shown(CrystalMark*);
private:
    void restart_hint_clock();
};
static_assert(offsetof(MemoryBank, state) == 0x20 && offsetof(MemoryBank, effects) == 0x2c && sizeof(MemoryBank) == 0x54);
} // namespace xmn::heroes
