#pragma once
// Lists of targets. Everything that can be a target joins a register, the register tells every list, and a list keeps an entry for those
// that it accepts. In every step a list gives scores to its entries and sorts them; the lowest score is the best, below 0 it does not count.
#include "zge/octree.h"
#include "heroes/hero_parts.h"

namespace xmn::heroes {
struct TargetEntry {
    Ptr<Targetable> target;
    float score;
};
struct EntityEntry : TargetEntry {
    Ptr<Entity> entity;
    EntityEntry* construct(Targetable*);
};
struct EnemyEntry : EntityEntry {
    uint32_t side;                                 // the answer to a message; those of another side are enemies
    enum : uint32_t { Player, Enemy, Thing } what;
    EnemyEntry* construct(Targetable*);
};
static_assert(sizeof(EnemyEntry) == 0x14);
using Entries = PhysicsArray<Ptr<TargetEntry>>;

struct TargetList {
    uint32_t table;
    Entries all, found;                            // 4, 10; the second one in order

    TargetList* construct(uint32_t table_);
    TargetList* construct_base();
    void destroy();
    template <class T = void, class... A> T slot(uint32_t i, A... a) { return port::virtual_call<T>(this, i, a...); }
    void add(Targetable*);
    void remove(Targetable*);
    void score_all();
    void clear_found();
    void update();
    void sort();
    Targetable* at(int32_t i);
    int32_t index_of(Targetable*);
    Entity* entity_at(int32_t i);
    int32_t index_of_entity(Entity*);
};
struct LockingList : TargetList {                  // stays with the one that was chosen
    Ptr<TargetEntry> chosen;                       // 1c
    LockingList* construct_locking(uint32_t table_);
    void remove_and_check(Targetable*), remove_and_check_17(Targetable*);
    bool lists_chosen();
    void check_chosen(), check_chosen_17();        // chooses again when it is no longer in the list
    Entity* chosen_entity();
    Targetable* chosen_target();
    uint32_t choose(Targetable*), choose_entity(Entity*);
};
struct EnemyList : TargetList {                    // for characters of the computer
    uint32_t others;                               // 1c: fighters with a side
    port::addr score_function, order_function;     // used when they are there
    EnemyList* construct_enemies();
    uint32_t accepts(Targetable*);
    EnemyEntry* make(Targetable*);
    void release(EnemyEntry*);
    void score(EnemyEntry*);
    void sort_enemies();
    Entity* first(port::addr accepts);             // 0: the first one
};
struct IcemanList : LockingList {
    Ptr<Iceman> hero;                              // 20
    uint8_t unknown_24[0xc];
    Vector neck;                                   // 30
    Matrix aim;                                    // 40
    IcemanList* construct_for(Iceman*);
    uint32_t accepts(Targetable*);
    void prepare();
    void score(TargetEntry*);
};
static_assert(offsetof(IcemanList, aim) == 0x40);

struct BlowQuery { uint32_t unknown_00, one; Ptr<Hero> hero; uint32_t what; uint8_t unknown_10[0x10]; }; // for everybody whom a blow could reach
// What Nightcrawler looks for.
struct ChoiceQuery {
    Vector place, direction;
    float least_ahead, least_level;                // 20: cosines
    float least_distance, reach, most_distance;    // 28: the first and the last squared
    float most_height, angle_weight;
    Ptr<Nightcrawler> hero;
    uint32_t message;                              // 40: for everybody that has a score; 0: none
    uint8_t spare_44[0xc];
    void forget_padding() const {                  // the original never sets it
        port::garbage(&place.w, 4);
        port::garbage(&direction.w, 4);
        port::garbage(spare_44, sizeof spare_44);
    }
};
static_assert(sizeof(ChoiceQuery) == 0x50);
struct TargetChoice : LockingList {                // the nearest: to hit or to vault over
    ChoiceQuery query;                             // 20
    Ptr<Hero> hero;                                // 70: only when it is for hitting
    TargetChoice* construct();
    TargetChoice* construct_for(Hero*);
    void look(const ChoiceQuery*);
    uint32_t can_hit(Targetable*), can_vault(Targetable*);
    void score_to_hit(EntityEntry*), score_to_vault(EntityEntry*);
};
static_assert(offsetof(TargetChoice, hero) == 0x70);
struct AttackList : LockingList {                  // those to whom he can teleport; the player goes from one to the next
    Ptr<Nightcrawler> hero;                        // 20
    uint8_t unknown_24[0xc];
    ChoiceQuery query;                             // 30
    Ptr<Targetable> before;                        // 80: chosen at the last change
    Ptr<Targetable> wanted;                        // 84: is chosen again as soon as possible
    float since_wanted;
    Ptr<struct CameraBehaviour> camera;            // 8c: looks at the chosen one
    uint32_t stick;                                // 90: in which of nine positions; 0: the same as before
    uint32_t in_reach, searches;
    float since_hidden;                            // 9c: seconds
    AttackList* construct_for(Nightcrawler*);
    uint32_t accepts(Targetable*);
    void score(TargetEntry*);
    void search(const Vector* direction);          // nullptr: where he looks
    void turn(float seconds);
    void choose_nearest();
};
static_assert(offsetof(AttackList, before) == 0x80 && offsetof(AttackList, since_hidden) == 0x9c);
uint32_t can_be_hit(Destructible*);                // by Nightcrawler's blows

// Objects tell the lists that they are there at the next update of the register.
struct TargetRegister {
    PhysicsArray<Ptr<Targetable>> targets;
    PhysicsArray<Ptr<TargetList>> lists;
    PhysicsArray<Ptr<Targetable>> new_targets;
    PhysicsArray<Ptr<TargetList>> new_lists;
};
uint32_t join_targets(Targetable*), join_lists(TargetList*);
void leave_targets(Targetable*), leave_lists(TargetList*);
void update_register(), destroy_register();
void sort_by_score(Entries*, int32_t first, int32_t last);
void sort_by(Entries*, int32_t first, int32_t last, port::addr in_order);

// A place on the hovering sentinels where Nightcrawler can hold on. Their models mark it.
struct GrabTarget {
    uint32_t table, listener_table;
    uint32_t node;                                 // of the model
    Ptr<Fighter> owner;
    GrabTarget* construct(uint32_t node_, Fighter*);
    GrabTarget* destroy(uint32_t release);
    bool active() { return owner->attackable_active(); }
    void read_place(Vector* to);
};
void make_grab_targets(), end_grab_targets();
uint32_t find_grab_place(const uint32_t* node, uint32_t* found), add_grab_place(const uint32_t* node, Fighter*);
uint32_t has_grab_place(Fighter*), add_grab_places(Fighter*);

// ---- edges where Nightcrawler can appear ------------------------------------------------------------------------------------------
struct Edge {
    uint32_t table;
    TargetEntry entry;                             // 4: of itself
    float half_length;
    Vector place, middle, from, to;                // 10: the best point of it; ends
    Edge* construct(void* node, const Vector* from_, const Vector* to_);
    Edge* destroy(uint32_t release);
    Vector* nearest(Vector* out, const Vector* line_from, const Vector* line_to);
    x87 length();                                  // half of it
};
static_assert(sizeof(Edge) == 0x50);
struct EdgeQuery {
    Vector place, direction, up;
    Vector near, far;                              // 30: ends of the line on which he would move
    float angle_weight, least_angle;               // 50
    float most_upwards, least_upwards;             // 58: cosines
    float least_distance, reach, most_distance;    // 60: the first and the last squared
    float most_height;
    Ptr<Nightcrawler> hero;                        // 70
    uint8_t unknown_74[0xc];
};
struct BestEdges {                                 // of each of six directions
    Ptr<EdgeQuery> query;
    float limits[6];
    TargetEntry best[6];
};
static_assert(sizeof(BestEdges) == 0x4c);
struct TeleportList : TargetList {
    Ptr<Nightcrawler> hero;                        // 1c
    Ptr<Edge> chosen;
    uint8_t unknown_24[0xc];
    EdgeQuery query;                               // 30
    uint32_t set_only_b0;
    uint8_t unknown_b4[0xc];
    Vector chosen_place, wanted;                   // c0: he looks there
    float unset_height;                              // see choose()
    Ptr<zge::Octree> tree;                         // of all edges of the level
    uint32_t locked;                               // e8: bit 0
    TeleportList* construct_for(Nightcrawler*);
    void end();
    TeleportList* delete_list(uint32_t release);
    void prepare();
    void add(const void* box, Edge*);
    void choose();                                 // the best one, unless a wall is between
};
static_assert(offsetof(TeleportList, chosen_place) == 0xc0 && offsetof(TeleportList, locked) == 0xe8);
uint32_t judge_edge(Edge*, BestEdges*);
void choose_edges(EdgeQuery*, const Ptr<Edge>* edges, uint32_t count, Entries* to);
uint32_t collect_edges(uint8_t* node, TeleportList*);
uint32_t collect_edges_of_level(uint32_t scene, TeleportList*);
void make_edges(), end_edges();
uint32_t delete_edge(void*);
void add_wall_hit(NearestHit* collector, Collidable*, const RayHit*);
} // namespace xmn::heroes
