#pragma once
// Enemies with a class of their own: MultiMan, Sabretooth, and the magic of the Silver Samurai.
#include "world/ai_task.h"
#include "world/entity.h"

namespace xmn::world {
// ---- MultiMan. The first one is of kind 2 (boss); his copies are not.
AIEntity* construct_multiman(AIEntity*, const char* name, const void* source);
AIEntity* create_multiman(const char* name, const void* source);
AIEntity* destroy_multiman(AIEntity*, uint32_t free);
uint32_t multiman_type(AIEntity*);
void update_multiman(AIEntity*, float dt);
void despawn_multiman(AIEntity*, int now);
void end_multiman(AIEntity*);
void tire_multiman(AIEntity*, uint32_t attack);            // an attack costs strength while he is split
void tire_multiman_and_drop(AIEntity*, uint32_t attack);
void choose_multiman_phase(AIEntity*);
void reabsorb_copies(AIEntity*);
void call_copy_back(AIEntity* copy);
addr effect_like(AIEntity*, uint32_t name, const Vec& place); // with the entity's rotation
void multiman_pool_event(void* damageable, uint32_t pool, uint32_t what);
int damage_multiman(addr damage_interface, Damage*, uint32_t); // his copies suffer with him

// ---- Sabretooth: stands up again until his health has gone down in seven steps
struct Sabretooth : AIEntity {
    float wounds;                                          // to be seen on his figure, percent
    float hero_time, healing, healing_factor, bonus_factor;
    uint32_t phase;
    float rest;
};
static_assert(offsetof(Sabretooth, wounds) == 0x860 && offsetof(Sabretooth, rest) == 0x878);
// While he rests between two steps his wounds close and he gets health back. upper, lower: of the phase, percent of his health; percent:
// what he has; rate: what a rest gives back; seconds: how long the rest is.
void heal_sabretooth(Sabretooth*, float upper, float lower, float percent, float rate, float seconds, float dt);
Sabretooth* construct_sabretooth(Sabretooth*, const char* name, const void* source);
uint32_t sabretooth_type(AIEntity*);
void reset_sabretooth(Sabretooth*);
void update_sabretooth(Sabretooth*, float dt);
Sabretooth* create_sabretooth(const char* name, const void* source);
Sabretooth* destroy_sabretooth(Sabretooth*, uint32_t free);
int damage_sabretooth(addr damage_interface, Damage*, uint32_t);
int ask_sabretooth(Sabretooth*, uint32_t question);
x87 slow_motion_of_sabretooth(Sabretooth*);                // seconds after a hit
// The class of a special enemy has eight virtual tables: its own and those of the interfaces inside it.
void set_enemy_tables(AIEntity*, const addr (&tables)[8]);

// ---- magic
struct MagicAttack {
    enum : uint32_t { Prepares, Runs };
    addr table;
    Ptr<AIEntity> owner;
    uint32_t attack, effect_name, director, first_director;
};
struct LightningAttack : MagicAttack {
    uint32_t unknown_18[6], cleared_30, cleared_34;
    float setting_38;                                      // of the owner's kind, by the number of its name
    uint32_t cleared_3c;
};
static_assert(sizeof(LightningAttack) == 0x40);
LightningAttack* construct_lightning(LightningAttack*, AIEntity* owner, uint32_t attack, uint32_t effect, uint32_t director);
struct QuakeAttack : MagicAttack {
    uint32_t state;
    float interval, left;                                  // seconds between two hits
    uint32_t unknown_24[3];
    Vec place;
    addr effect;
};
static_assert(offsetof(QuakeAttack, place) == 0x30 && offsetof(QuakeAttack, effect) == 0x40);
MagicAttack* construct_magic(MagicAttack*, AIEntity*, uint32_t attack, uint32_t effect, uint32_t, uint32_t);
void destruct_magic(MagicAttack*);
QuakeAttack* construct_quake(QuakeAttack*, AIEntity*, uint32_t attack, uint32_t effect);
QuakeAttack* destroy_quake(QuakeAttack*, uint32_t free);
void quake(QuakeAttack*, const Vec* place);
void start_quake(QuakeAttack*);
void end_quake(QuakeAttack*);
void update_quake(QuakeAttack*, float dt);
} // namespace xmn::world
