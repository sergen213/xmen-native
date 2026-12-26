#pragma once
// The files that describe the attacks of enemies and how victims react to them. Each is read once and shared.
#include "world/ai_entity.h"

namespace xmn::world {
struct Attacks { addr table; Ptr<Ptr<AttackInfo>> list; }; // of one type of enemy
struct Reactions { addr table; Ptr<ReactionSet> list[0x80]; };

void set_text(Ptr<const char>& to, const char* text, const char* label); // a copy; label: what the heap calls it

AttackInfo* construct_attack(AttackInfo*);
void destruct_attack(AttackInfo*);
AttackInfo* destroy_attack(AttackInfo*, uint32_t with_memory);
Attacks* construct_attacks(Attacks*);
void destruct_attacks(Attacks*);                           // the last one deletes what was read
int load_attacks(const char* path, int32_t file);          // always 1
Ptr<AttackInfo>* attacks_of_file(const char* path);        // 0: no room for another file
int read_attacks(Attacks*, const char* path);              // 0: failed
void share_attacks(Attacks*);                              // finds their sounds
void choose_hit_sound(SoundRef*);                          // by material; a common one if there is none

Reaction* construct_reaction(Reaction*);
void destruct_reaction(Reaction*);
Reaction* destroy_reaction(Reaction*, uint32_t with_memory);
ReactionSet* construct_reaction_set(ReactionSet*);
ReactionSet* destroy_reaction_set(ReactionSet*, uint32_t with_memory);
int put_reaction(ReactionSet*, int32_t at, Reaction*);
Reactions* construct_reactions(Reactions*);
void destruct_reactions(Reactions*);
int load_reactions(Reactions*, const char* path, int32_t file); // always 1
int read_reactions(Reactions*, const char* path);
} // namespace xmn::world
