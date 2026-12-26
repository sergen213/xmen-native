#pragma once
// Wolverine: fury, wounds that close again, and how he reacts to being hit.
#include "heroes/hero.h"

namespace xmn::heroes {
struct WolverineCommands : Commands {
    uint8_t unknown_748[0x8b8 - 0x748];
    uint32_t unknown_8b8;
    uint8_t unknown_8bc[0x1c];
    uint32_t interrupted;                          // 8d8
    uint8_t unknown_8dc, unknown_8dd[0x1f];
    uint32_t reaction;                             // 8fc: how he moves when he is hit; name
    Ptr<Fighter> attacker;
    uint8_t unknown_904[4];
    Ptr<uint8_t> attack;                           // 908: definition of his own attack that is running
    uint8_t unknown_90c[0xd1];
    uint8_t unknown_9dd, unknown_9de, unknown_9df;
    uint32_t unknown_9e0;
    uint8_t unknown_9e4[0xa8];
    uint32_t healing;                              // a8c
    static constexpr uint8_t kDodge = 0xd;
};
static_assert(offsetof(WolverineCommands, reaction) == 0x8fc && offsetof(WolverineCommands, unknown_9e0) == 0x9e0 && offsetof(WolverineCommands, healing) == 0xa8c);

// One of eleven places of his body that show what he has suffered.
struct Wolverine;
struct Wound {
    Ptr<Wolverine> owner;
    uint32_t scene;                                // name of the director that opens it
    uint32_t unknown_08, material;
    float level;                                   // 0 to 1
    uint32_t open;
    void show();
    x87 change(float by);                          // returns the new level
};

struct Wolverine : Hero {
    static constexpr Kind kind = Kind::Wolverine;
    static constexpr uint32_t kWounds = 11;
    enum Bleeding : uint32_t { Healed, Bleeds, Pause };
    uint8_t unknown_d94[0xda4 - 0xd94];
    uint8_t sounds[0xef4 - 0xda4];                 // da4
    Ptr<Wound> wounds[kWounds];                    // ef4
    uint32_t hits_on_same, last_victim;            // f20
    uint32_t next_front_wound, next_back_wound;
    float fury;                                    // f30: percent
    uint8_t in_fury;
    uint8_t unknown_f35[3];
    float fury_delay;                              // f38: seconds until fury goes down again
    uint8_t unknown_f3c[0xf68 - 0xf3c];
    uint32_t unknown_f68, unknown_f6c;
    Ptr<PhysicsObject> hit_spheres[3];             // f70: small, medium, large
    uint8_t unknown_f7c[4];
    uint32_t present_sphere;                       // f80: -1: none
    float sphere_radii[4];                         // those the spheres were made with
    HitList thrown;                                // f94: by this blow
    uint8_t unknown_1088[4];
    uint32_t bleeding;                             // 108c
    float bleeding_rate, bleeding_left, bleeding_pause;
    uint32_t in_combat;                            // 109c: a living enemy is near
    float next_look;                               // 10a0: seconds
    float healing_rate;                            // 10a4: per second
    float healable;                                // 10a8: his health closes up to this without the power to heal
    uint8_t has_met, unknown_10ad[3];              // 10ac: bit 0: this blow has touched something
    uint32_t unknown_10b0;
    uint32_t light_hits;                           // 10b4: one after the other
    float since_hit;
    uint32_t blocked_hits;                         // one after the other
    float since_damage;                            // 10c0
    uint32_t mood;                                 // 10c4
    enum Mood : uint32_t { Calm = 0, Furious = 1, Fighting = 2, CanHeal = 4 };

    WolverineCommands* controls() { return static_cast<WolverineCommands*>(commands.get()); }

    // ---- fury
    bool add_fury(float);                          // true: it is full now
    bool has_full_fury();
    void set_fury(uint32_t on);
    void hit(uint32_t victim, uint32_t);           // he has hit somebody

    // ---- health
    x87 value_of_upgrade(uint32_t which);
    x87 fortitude();
    void bleed(float seconds);
    void start_bleeding(float seconds, float rate, float pause);
    void raise_healable(float);
    void set_healable(float);
    void show_health_bars();
    void change_health(float), add_health(float), take_health(float);
    bool can_heal();
    void close_wounds(float seconds);

    void update(float seconds);
    void update_fury(float seconds);
    void update_healing(float seconds);
    void update_sounds(const Frame&, float seconds);
    uint32_t receive_message(uint32_t message, port::addr* arguments);
    uint8_t take_damage(Damage*, float* taken);    // 1: he has lost health

    // ---- blows
    struct Contact;
    void fight(float seconds);
    void choose_sphere();
    void meet(Contact&);
    bool blocks(Fighter*);
    void hit_fighter(Contact&, Fighter*, uint32_t object);
    void hit_thing(Contact&, uint32_t object, Health*);
    void hit_wall(Contact&);
    void play_hit(const Contact&, Fighter*, uint32_t sounds, uint32_t which, uint32_t shows);
    void throw_away(Fighter*);
    void shake_pad(), shake_camera();
    uint32_t ground_sound();
    void open_wound(Damage*);

    // ---- fighting
    void look_for_enemies(float seconds);
    void update_mood(uint32_t in_any_case);
    uint32_t dodges(Entity* attacker);             // it misses him
    bool is_animation_free();
    uint32_t stance();
    uint32_t reaction(uint32_t heavy, const Vector* from);
    uint32_t reaction_to(uint32_t attack, Entity* attacker, uint32_t heavy);
    void reset_attacks();
    void release_hit_spheres();
    void renew_hit_spheres();
    bool unknown_64();
    void stop_fury_picture();
};
static_assert(offsetof(Wolverine, wounds) == 0xef4 && offsetof(Wolverine, fury) == 0xf30 && offsetof(Wolverine, in_fury) == 0xf34 && offsetof(Wolverine, hit_spheres) == 0xf70);
static_assert(offsetof(Wolverine, sphere_radii) == 0xf84 && offsetof(Wolverine, bleeding) == 0x108c && offsetof(Wolverine, healable) == 0x10a8 && offsetof(Wolverine, mood) == 0x10c4);

bool is_heavy(uint32_t attack);
void set_opacity(uint32_t model, float opacity, uint32_t material);
} // namespace xmn::heroes
