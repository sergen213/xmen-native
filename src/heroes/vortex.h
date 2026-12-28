#pragma once
// The whirlwind in the middle of the last room of AlkWOD. It catches whoever and whatever comes near: things circle up in it, characters are
// turned into its direction.
#include "heroes/hero.h"
#include "zge/containers.h"

namespace xmn::heroes {
struct Vortex {
    struct Victim {
        uint32_t table;
        Ptr<Entity> entity;
        port::addr body;                           // of the physics, or 0
        Ptr<void*> other;                          // c: neither a hero nor a fighter
        Ptr<Hero> hero;
        Ptr<Fighter> fighter;                      // 14
        float time;
        uint8_t is_character, unknown_1d[3];
        Victim* construct(Entity*, port::addr body_);
        uint8_t is_valid() const { return body || hero || fighter; }
        void push(const Vector* velocity);
        void read_velocity(Vector* to) const, read_place(Vector* to) const; // of a fighter: nothing
        x87 mass() const;
    };
    static_assert(sizeof(Victim) == 0x20);
    uint32_t table;
    uint8_t unknown_04[0xc];
    PhysicsArray<Victim> victims;                  // 10
    uint32_t unknown_1c;
    Vector centre;                                 // 20
    float radius, half_height, seconds, width;     // 30: the wind is in a ring as thick as `width`
    float set_only_40, set_only_44, speed, unknown_4c;
    Vortex* construct(const Vector* centre_, float radius_, float half_height_, float seconds_, float width_, float set_only_40_, float set_only_44_, float speed_);
    Vortex* release(uint32_t how);
    void update(float seconds_), catch_things(float seconds_), carry(float seconds_);
    void add(const Victim*), turn_into_wind(const Victim*);
    Entity* has(const Entity*) const;
    void blow(const Vector* place, const Vector* velocity, float mass, Vector* force, float);
private:
    void remove(int32_t index);
};
static_assert(sizeof(Vortex) == 0x50 && offsetof(Vortex, radius) == 0x30);
} // namespace xmn::heroes
