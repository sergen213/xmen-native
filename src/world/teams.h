#pragma once
// Teams of enemies: they keep out of each other's way and share the attacks.
#include "world/ai_entity.h"

namespace xmn::world {
struct Team {
    Ptr<Ptr<AIEntity>> members;                            // hkArray: its memory comes from Havok
    int32_t count;
    uint32_t capacity;
    uint32_t key;
    uint32_t unknown_10[2];

    Ptr<AIEntity>* begin() const { return members.get(); }
    Ptr<AIEntity>* end() const { return members.get() + count; }
};
static_assert(sizeof(Team) == 0x18);
struct TeamManager {
    static constexpr int32_t kTeams = 8;
    Ptr<Team> teams[kTeams];
    int32_t count;
};
static_assert(sizeof(TeamManager) == 0x24);

x87 squared_distance_to_team(Team*, AIEntity* who);       // to the nearest other member; the largest number for a team of one
Team* nearest_team(TeamManager*, AIEntity*, float within); // within: squared; the last one that is
TeamManager* team_manager();                               // the only one, created at the first call
void destroy_team_manager();
// How an entity finds its team: alone or with others near it, a numbered team, ...
enum class Join : uint32_t { Nearest, First1, First2, Within, Numbered, First5 };
bool join_team(TeamManager*, AIEntity*, uint32_t how, const uint32_t* what);
void leave_teams(TeamManager*, AIEntity*);
void leave_team(TeamManager*, AIEntity*, Team*);
Team* create_team(TeamManager*, AIEntity*);                // nullptr with 8 teams
void clear_teams(TeamManager*);
Team* team_with_key(TeamManager*, uint32_t);
Team* team_of(TeamManager*, AIEntity*);
int32_t index_of_team(TeamManager*, AIEntity*);            // -1 without one
bool may_use_behavior(TeamManager*, AIEntity*, uint32_t behavior, uint32_t most); // not too many of the others use it
bool has_free_shot(TeamManager*, AIEntity*);               // nobody of its team stands in the way

Team* construct_team(Team*, AIEntity*);
void destruct_team(Team*);
bool add_to_team(Team*, AIEntity*);
void remove_from_team(Team*, AIEntity*);
AIEntity* first_member(Team*);
AIEntity* team_member(Team*, int32_t index);
AIEntity* nearest_member(Team*, AIEntity* to);
int side_of_nearest(Team*, AIEntity*, float within);       // 1: go right, 0: left, 4: nobody there
AIEntity* ally_in_front(Team*, AIEntity*, float within);   // one that does not walk
int count_in_range(Team*, AIEntity*, float least, float most); // members that are this far from its target
} // namespace xmn::world
