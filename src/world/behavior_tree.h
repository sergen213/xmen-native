#pragma once
// The tree of behaviours of an entity (assets/BTrees/*.xml): one set of nodes for each kind of enemy, one BehaviorTree for each enemy.
#include "world/behavior.h"

namespace xmn::world {
// List of the engine that remembers where a walk over it is.
template <class T> struct List {
    Ptr<Ptr<T>> items;
    int32_t current;                                       // -1: none
    uint16_t count, room;
    uint32_t unknown_0c;

    zge::PointerArray* array() { return reinterpret_cast<zge::PointerArray*>(this); }
    void append(T* item) { zge::append(array(), item); }
    void remove(T* item) { zge::remove(array(), item); }
    T* first() {
        if (!count) { current = -1; return nullptr; }
        current = 0;
        return items.get()[0].get();
    }
    T* next() {
        if (current >= 0 && ++current < count) return items.get()[current].get();
        current = -1;
        return nullptr;
    }
    T* last() {
        current = int32_t(count) - 1;
        return current < 0 ? nullptr : items.get()[current].get();
    }
    T* at(int32_t i) const { return i < count ? items.get()[i].get() : nullptr; }
};

struct BehaviorNode {
    int32_t index, parent;
    Ptr<BehaviorNode> entered_from;                        // when a routing key of another node led here
    uint32_t name;
    char text[0x44];
    BehaviorSettings settings;
    enum State : uint32_t { Open, Refused, Allowed, Entered, Used, Leaf, Masked, Unlucky }; // names from their use
    uint32_t state, was_active, before_current;            // before_current: may interrupt the running behaviour
    Ptr<List<BehaviorNode>> children;
};
static_assert(sizeof(BehaviorNode) == 0x130 && offsetof(BehaviorNode, settings) == 0x54 && offsetof(BehaviorNode, state) == 0x120);

// How long ago the entity did something of each kind (distance_kind of the behaviours).
struct ActionTimes {
    struct Kind { uint32_t kind; float left, since; } kinds[5];
    Ptr<const ActionTimes> settings;
};
static_assert(sizeof(ActionTimes) == 0x40);

struct RunningBehaviors {                                  // the nodes of one file
    Ptr<BehaviorNode> nodes[0xaa];
    int32_t count;
    uint32_t users, name;
    float luck;                                            // 0 to 100, for "ProbabilityScheme"
    uint32_t luck_counts;
    Ptr<ActionTimes> times;
    uint32_t unknown_2c0;
    Ptr<BehaviorNode> root;
    uint32_t unknown_2c8;

    BehaviorNode* at(int32_t i) const { return nodes[i].get(); }
    BehaviorNode* with_key(uint32_t my_key) const {
        for (int32_t i = 0; i < count; ++i) if (nodes[i]->settings.my_key == my_key) return nodes[i].get();
        return nullptr;
    }
};
static_assert(sizeof(RunningBehaviors) == 0x2cc && offsetof(RunningBehaviors, luck) == 0x2b4);

struct BehaviorCell { Ptr<Behavior> behavior; int32_t times; };
struct BehaviorTree {
    Ptr<List<BehaviorNode>> active;
    Ptr<RunningBehaviors> nodes;
    Ptr<AIEntity> owner;
    uint32_t name, mask, mask_before;
    Ptr<Behavior> current, previous;
    Ptr<BehaviorNode> wanted;                              // by a message that came while it chose
    uint32_t stopped, chooses, time_of_question, questions;
    Ptr<ActionTimes> times;
    Ptr<BehaviorCell> cells[0xaa];
    uint32_t unknown_2e0;
    int32_t cell_count;
    Ptr<BehaviorCell> cell_memory;

    BehaviorCell& cell(const BehaviorNode* n) const { return *cells[n->index]; }
};
static_assert(offsetof(BehaviorTree, previous) == 0x1c && offsetof(BehaviorTree, times) == 0x34 && offsetof(BehaviorTree, cell_memory) == 0x2e8);

// ---- registry: how to make each behaviour, and its condition
struct BehaviorKind { uint32_t name; addr create, condition, create_record; };
BehaviorKind* find_behavior_kind(void*, uint32_t name);
void add_behavior_kind(void*, uint32_t name, const BehaviorKind*);
void remove_behavior_kind(void*, uint32_t name);
void* construct_registry(uint32_t*);
void* behavior_registry();
void destruct_registry();
Behavior* create_behavior(void*, uint32_t name, const char* text);
int ask_condition(void*, uint32_t name, BehaviorTree*, BehaviorSettings*, uint32_t node);
BehaviorRecord* create_record(void*, uint32_t name);
void register_behavior(void*, const char* name, addr create, addr condition, addr create_record);
int unregister_behavior(void*, const char* name);

// ---- records of an entity, sorted by node
struct RecordEntry : zge::TreeNode { uint32_t name; char text[0x40]; Ptr<BehaviorRecord> record; };
static_assert(offsetof(RecordEntry, record) == 0x58 && sizeof(RecordEntry) == 0x5c);
BehaviorRecord* find_record(BehaviorRecords*, uint32_t node);
BehaviorRecords* construct_records(BehaviorRecords*);
void destruct_records(BehaviorRecords*);
void add_record(BehaviorRecords*, uint32_t name, const char* text, BehaviorRecord*, uint32_t node);
int delete_record(RecordEntry*, uint32_t);
void update_records(BehaviorRecords*, float dt);
int update_record(RecordEntry*, uint32_t);

// ---- times
ActionTimes* reset_times(ActionTimes*);
ActionTimes* copy_times(ActionTimes*, const ActionTimes*);
void update_times(ActionTimes*, float dt, uint32_t kind);
ActionTimes::Kind* times_of(ActionTimes*, uint32_t kind);

// ---- nodes
uint32_t mask_of_key(uint32_t name);
BehaviorSettings* settings_at(RunningBehaviors*, int32_t node);
BehaviorSettings* settings_with_key(RunningBehaviors*, uint32_t, uint32_t my_key);
BehaviorNode* node_with_key(RunningBehaviors*, uint32_t, uint32_t my_key);
void open_nodes(RunningBehaviors*, BehaviorNode* root);
int contains_node(RunningBehaviors*, BehaviorNode*, int32_t node);
int mark_before_current(RunningBehaviors*, BehaviorNode*, Behavior* current);
BehaviorNode* running_child(RunningBehaviors*, BehaviorNode*, BehaviorTree*);
void finish_unused(RunningBehaviors*, BehaviorTree*);
void activate_chosen(RunningBehaviors*, BehaviorTree*);
void count_use(RunningBehaviors*, AIEntity*, int32_t node);
void forget_uses(RunningBehaviors*, AIEntity*, int32_t node);
Behavior* create_for_node(RunningBehaviors*, BehaviorNode*, BehaviorTree*);
void create_all(RunningBehaviors*, BehaviorTree*);
void delete_all(RunningBehaviors*, BehaviorTree*);
void prepare_tree(RunningBehaviors*, BehaviorTree*, BehaviorNode* root);
void release_tree(RunningBehaviors*, BehaviorTree*, BehaviorNode* root);
BehaviorNode* next_node(RunningBehaviors*, BehaviorNode*, BehaviorTree*, BehaviorNode* start);
BehaviorNode* route(RunningBehaviors*, BehaviorNode*, BehaviorTree*, float dt);
Behavior* behavior_with_key(RunningBehaviors*, uint32_t my_key, BehaviorTree*);
Behavior* choose_behavior(RunningBehaviors*, BehaviorTree*, float dt, BehaviorNode* start);

// ---- the tree of an entity
void behavior_set_active(Behavior*, int on);
void behavior_prepare_record(Behavior*);
BehaviorTree* construct_tree(BehaviorTree*, const char* name, AIEntity*);
void destruct_tree(BehaviorTree*);
int has_masked(BehaviorTree*);
void set_behavior(BehaviorTree*, Behavior*);
void clear_active(BehaviorTree*);
void update_tree(BehaviorTree*, float dt);
int tree_message(BehaviorTree*, uint32_t kind, void* data);

// ---- files
// The library holds the trees that were read, by name.
BehaviorLibrary* behavior_library();
RunningBehaviors* behaviors_named(BehaviorLibrary*, const char* name);
RunningBehaviors* construct_nodes(RunningBehaviors*, const char* name);
void read_nodes(RunningBehaviors*, const char* name);
BehaviorNode* add_node(RunningBehaviors*, const char* name);
BehaviorNode* read_node(RunningBehaviors*, void* xml, BehaviorNode* parent, const char* tree);
void destruct_nodes(RunningBehaviors*);
} // namespace xmn::world
