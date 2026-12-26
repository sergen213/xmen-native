#pragma once
// The buttons that Wolverine's player has to press in time to kill somebody with a finishing move (assets/Critical/cstimes.xml).
#include "heroes/physics_original.h"

namespace xmn::heroes {
struct CriticalButtons {                           // pressed together
    char text[8];                                  // for example "XY" or "BL1", at most 6
    uint32_t buttons[3];                           // 08: see button_number
    uint32_t count;
    float time, seconds;                           // 18: from when and for how long
    CriticalButtons* create(const char* text_, float time_, float seconds_);
};
struct CriticalSection {                           // of a boss who has several phases
    uint32_t table;
    PhysicsArray<Ptr<CriticalButtons>> steps;      // 04
    float damage;                                  // 10
    void destroy();
    CriticalSection* release(uint8_t frees);
};
struct CriticalSet {                               // for one opponent
    uint32_t table, name;
    PhysicsArray<Ptr<CriticalSection>> sections;   // 08
    void destroy();
    CriticalSet* release(uint8_t frees);
};
struct CriticalTimes {
    uint32_t table;
    PhysicsArray<Ptr<CriticalSet>> sets;           // 04
    CriticalTimes* load(const char* file);
    void destroy();
    CriticalTimes* release(uint8_t frees);
};
static_assert(sizeof(CriticalButtons) == 0x20 && sizeof(CriticalSection) == 0x14 && sizeof(CriticalSet) == 0x14 && sizeof(CriticalTimes) == 0x10);
int32_t button_number(const char* text);           // X, Y, A, B, L1, L2, R1, R2; for others 0
} // namespace xmn::heroes
