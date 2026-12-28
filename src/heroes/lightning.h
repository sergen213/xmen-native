#pragma once
// Storm's lightning, with which she helps in some missions, and the electric arcs of the reactor (mission 12).
#include "heroes/effects.h"
#include "heroes/hero_parts.h"

namespace xmn::heroes {
struct StormLightning {
    static constexpr uint32_t kBolts = 5;
    uint32_t table, sounds;
    uint32_t bolt;                                 // 08: the one that comes now; 0: she waits
    int32_t more_targets;                          // 0c: after this one
    Vector place;                                  // 10
    Ptr<Entity> target, storm;                     // 20
    uint32_t has_target;
    float since_bolt, set_only_30, bolt_time;
    float charge;                                  // 38
    uint8_t unknown_3c[0x14];
    uint32_t is_ordered;                           // 50: at a certain target, by a mission
    uint32_t bolts;                                // 54: for each target
    float damage, damage_of_many, seconds_to_charge, cost; // 58
    Ptr<uint8_t> ends[kBolts], strips[kBolts];     // 68: pictures
    StormLightning* create();
    void destroy();
    StormLightning* release_lightning(uint8_t frees);
    void forget_target(uint32_t);
    void choose_place(Vector* to, Entity* near);
    void strike(Entity* storm_, uint32_t, uint32_t);              // whoever is there
    void strike_at(Entity* storm_, uint32_t, Entity* target_);
    void hurt(const Vector* at, Entity* attacker);
    void update(float seconds);
};
static_assert(offsetof(StormLightning, target) == 0x20 && offsetof(StormLightning, is_ordered) == 0x50 && offsetof(StormLightning, ends) == 0x68 && sizeof(StormLightning) == 0x90);
void make_storm_lightning(), destroy_storm_lightning();

struct ElectricArc {                               // between two nodes of the level
    PlayingSlot slots[2];
    uint8_t flags, unknown_11[3];
    Ptr<uint8_t> sounds;                           // 14
    Ptr<uint8_t> node;                             // 18: when it moves
    uint32_t set_only_1c;
    Vector from, to;                               // 20
    float set_only_40;
    uint32_t index;
    uint8_t unknown_48[8];
    Vector middle;                                 // 50; the fourth number is the length
    Ptr<uint8_t> end, strip;                       // 60: pictures
    uint8_t unknown_68[8];
    ElectricArc* create(uint32_t index_, const Vector* from_, const Vector* to_, uint8_t* sounds_);
    void destroy();
    uint8_t update(float seconds, const Vector* camera, const void* view);
};
static_assert(offsetof(ElectricArc, from) == 0x20 && offsetof(ElectricArc, middle) == 0x50 && offsetof(ElectricArc, end) == 0x60 && sizeof(ElectricArc) == 0x70);
void make_electric_arcs(), destroy_electric_arcs();
} // namespace xmn::heroes
