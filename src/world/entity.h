#pragma once
// The functions of the class "xmenAIEntity": an enemy or ally with its weapons, reactions and commands.
#include "world/ai_entity.h"
#include "zge/text.h"

namespace xmn::world {
constexpr uint32_t kMelee = zge::name_hash(0, "MELEE"), kRanged = zge::name_hash(0, "Ranged"), kPhantomMelee = zge::name_hash(0, "PhantomMelee"),
    kRaycastMelee = zge::name_hash(0, "RaycastMelee");
struct WeaponData {
    uint8_t unknown_00[0x28];
    uint32_t shown_effect, hidden_effect;
    uint8_t unknown_30[0x50 - 0x30];
    uint32_t projectile;
};
struct WeaponDefinition { char text[0x3c]; Ptr<WeaponData> data; };
struct WeaponSlot {
    uint32_t kind, place, bone, name;                      // kind: one of the four
    Ptr<WeaponDefinition> definition;
    addr figure, effect;
    addr lights[4];                                        // particle effects
    addr component;

    bool is(uint32_t place_or_all) const { return !place_or_all || place == place_or_all; }
};
static_assert(sizeof(WeaponSlot) == 0x30);

// What a component of an entity hears.
struct News {
    enum Kind : uint32_t { Added, Updated, Animated, Unknown3, Removed, Collides, Unknown6, Unknown7 };
    uint32_t kind;
    addr entity;
    float dt;
    uint32_t animation[5], unknown_20[2], collides;
};

// ---- entity_weapons.cpp. Names or places of 0 mean all.
WeaponSlot* gun_named(AIEntity*, uint32_t name);
WeaponSlot* gun_with(AIEntity*, uint32_t projectile);
addr weapon_component(AIEntity*, uint32_t name);
int limb_of_mark(AIEntity*, uint8_t mark, uint32_t* bone, uint8_t* on); // marks in animations: 0 to 11
void weapon_mark(AIEntity*, uint8_t mark, float time);
void stop_attacks(AIEntity*, uint32_t bone);
void show_weapons(AIEntity*, uint8_t on, uint32_t place);
void light_guns(AIEntity*, uint8_t on, uint32_t place);
void change_weapon_effects(AIEntity*, uint8_t shown);
void light_weapons(AIEntity*, uint32_t on, uint32_t place);
void light_weapons_named(AIEntity*, uint32_t on, uint32_t name);
void light_weapon(AIEntity*, uint32_t on, WeaponSlot*);
void remove_weapon(AIEntity*, int32_t index);

// ---- entity.cpp
AttackInfo* attack_named(AIDefinition::Attacks*, uint32_t name);
AttackInfo* find_attack(AIEntity*, uint32_t name);
ReactionSet* reactions_named(AIDefinition::Reactions*, uint32_t name);
ReactionSet* find_reactions(AIEntity*, uint32_t name);
Reaction* reaction_at(ReactionSet*, int32_t index);
Reaction* reaction_against(ReactionSet*, uint32_t key);    // the last one with this key
int activate(AIEntity*);
void target_gone(addr watcher, void* target);
void choose_target(AIEntity*);
void set_wanted_target(AIEntity*, AIEntity*);
void set_wanted_name(AIEntity*, uint32_t name);
void find_spawner(AIEntity*);
int is_in_air(AIEntity*);
int target_is_in_air(AIEntity*);
void push(AIEntity*, const Vec* by);
void set_impulse(AIEntity*, addr bone, const Vec*);
void set_unknown_80(AIEntity*, uint32_t on);
uint32_t name_of_class(AIEntity*);
uint32_t body_kind(AIEntity*);
Vec* home(AIEntity*);
void set_home(AIEntity*, const Vec*);
float circle_time(AIEntity*);
void set_state(AIEntity*, uint32_t);
Vec* moves_by(AIEntity*);
int ask(AIEntity*, uint32_t question);
void obey(AIEntity*, uint32_t order);
int blocks_again(AIEntity*);
int may_be_countered(AIEntity*);
void drop_effects(AIEntity*);
void update_cloth(AIEntity*, float dt);
int choose_defence(AIEntity*, const AttackNotice*);
int tell_component(void* component, const void* news);
void turn_step(AIEntity*, float dt);
void change_ragdoll_part(AIEntity*, float dt);
void reach_of(uint32_t, uint32_t direction, float* degrees, float* distance);
// The interface of the radar; `mark` is the object inside the entity.
int is_on_radar(addr mark);
void radar_place(addr mark, float* to);
int radar_kind(addr mark);
void leave_radar(addr* mark);
int radar_angle(addr mark);
int direction_from(const Vec* here, const Matrix* looks, const Vec* there); // 1 front, 8 left, 2 right, 4 back
} // namespace xmn::world
