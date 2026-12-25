#pragma once
// Who sees whom: for every pair of enemies the direction and distance, and what one of them knows about the other.
#include "world/ai_entity.h"

namespace xmn::world {
enum Side : uint32_t { Enemies, Heroes, BothSides };       // BothSides never occurs in the game

// What a visitor gets to decide whether one entity sees another one; it answers in the last four fields.
struct SightReport {
    float distance;
    uint32_t unknown_04[3];
    Vec here, there;
    uint32_t alertness;                                    // 0x19 calm, 0x32, 0x4b looks out
    float timer;                                           // no news while it is above 0
    uint32_t aware, line_of_sight;
};
static_assert(sizeof(SightReport) == 0x40);
using SightTest = zge::Callback<int(void* viewer, void* other, SightReport*, float dt)>;

struct SightManager {
    static constexpr uint32_t kNoRow = 999, kMembers = 49, kEnemies = 35, kHeroes = 14;
    struct Member {
        zge::AnyPtr entity;
        uint32_t side, row;                                // kNoRow: nobody keeps what it sees
        uint32_t seen;                                     // enemies in its row
        uint32_t since, updates, interval;                 // tests its sight once in so many updates
        uint32_t alertness;
        SightTest test;
        float timer;
    };
    struct Notice { zge::AnyPtr entity; float time; uint32_t noticed; }; // soon the others know (or forget) this one

    Member members[kMembers];
    uint32_t enemy_rows[kEnemies];                         // members they belong to
    uint32_t unknown_834[3];
    TargetInfo enemies[kEnemies][kHeroes];
    uint32_t hero_rows[kHeroes];
    uint32_t unknown_c038[2];
    TargetInfo heroes[kHeroes][kEnemies];
    uint32_t count;
    Notice notices[40];
    uint32_t notice_count;

    TargetInfo* row(const Member& m) { return m.row == kNoRow ? nullptr : m.side == Heroes ? heroes[m.row] : m.side == Enemies ? enemies[m.row] : nullptr; }
    Member* member(const void* entity);
    TargetInfo* find(Member& viewer, const void* other);
};
static_assert(sizeof(TargetInfo) == 0x60 && sizeof(SightManager::Member) == 0x28 && offsetof(SightManager, enemy_rows) == 0x7a8);
static_assert(offsetof(SightManager, enemies) == 0x840 && offsetof(SightManager, hero_rows) == 0xc000 && offsetof(SightManager, heroes) == 0xc040);
static_assert(offsetof(SightManager, count) == 0x17800 && offsetof(SightManager, notice_count) == 0x179e4);

SightManager* target_manager();                            // the only one, created at the first call
void destroy_target_manager();
SightManager* construct_sights(SightManager*);
int add_member(SightManager*, void* entity, uint32_t side, uint32_t interval, addr test, int no_row);
int remove_member(SightManager*, void* entity);
uint32_t take_row(SightManager*, uint32_t member, uint32_t side);
void free_rows(SightManager*, void* entity);
int move_member(SightManager*, uint32_t to, uint32_t from);
int introduce(SightManager*, uint32_t member, uint32_t side); // to all of the other side
float update_pair(SightManager*, uint32_t a, uint32_t b, float dt);
int update_sights(SightManager*, float dt);

float target_distance(SightManager*, void* viewer, void* other); // whoever of them sees the other; 0 if nobody
int has_line_of_sight(SightManager*, void* viewer, void* other);
TargetInfo* target_info(SightManager*, void* viewer, void* other);
int is_fighting(SightManager*, void* viewer, void* other);
Vec* target_direction(SightManager*, Vec* to, void* viewer, void* other);
Vec* target_local_direction(SightManager*, Vec* to, void* viewer, void* other);
void* closest_observer(SightManager*, void* entity);
int is_seen(SightManager*, void* entity);                  // by anybody

void forget(SightManager*, uint32_t side, void* entity);
void learn(SightManager*, uint32_t side, void* entity, int place);
void announce(SightManager*, void* entity);                // the others will know in a moment
void announce_loss(SightManager*, void* entity);
void set_sight_test(SightManager*, void* entity, addr test);
void set_alertness(SightManager*, void* entity, uint32_t);
void for_each_sight(SightManager*, void* entity, zge::Callback<void(void*, void*, TargetInfo*)>);
void for_each_member(SightManager*, uint32_t side, zge::Callback<int(SightManager::Member*)>);
int look_out(SightManager::Member*);
void to_local(Vec* to, const Vec* rotation, const Vec* v);

// ---- sight.cpp: the tests
int near_sight(void* viewer, void* other, SightReport*, float dt);        // 50 meters, all around
int alert_sight(void* viewer, void* other, SightReport*, float dt);       // 40 meters, all around
int calm_sight(void* viewer, void* other, SightReport*, float dt);        // 30 meters ahead
int unlimited_sight(void* viewer, void* other, SightReport*, float dt);
int endless_sight(void* viewer, void* other, SightReport*, float dt);     // 300 meters, through everything
int far_sight(void* viewer, void* other, SightReport*, float dt);         // 150 meters
int has_free_line(void* viewer, float height, void* other); // from head to head
int line_is_free(const Vec* from, const Vec* to);
int place_on_floor(const Vec* node, Vec* place, addr start_node);

// ---- target_choice.cpp: which enemy to take
struct TargetCandidate { addr source; float score; Ptr<AIEntity> entity; uint32_t is_hero; uint32_t kind; };
int rank(AIEntity*);
void choose_colossus_target(AIEntity*, TargetCandidate*);
void choose_nightcrawler_target(AIEntity*, TargetCandidate*);
void choose_sentinel_target(AIEntity*, TargetCandidate*);
void choose_given_target(AIEntity*, TargetCandidate*);
int by_rank(const TargetCandidate*, const TargetCandidate*);
int by_kind(const TargetCandidate*, const TargetCandidate*);
int by_score(const TargetCandidate*, const TargetCandidate*);
} // namespace xmn::world
