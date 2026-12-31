#include "world/behavior_tree.h"

namespace xmn::world {
using zge::name_hash;
namespace {
constexpr uint32_t kProbability = name_hash(0, "ProbabilityScheme"), kSequential = name_hash(0, "SequentialScheme");
float random_percent() { return random_part() * 100; }
bool can_start(Behavior* b, BehaviorTree* tree, float dt) { return b->call<int>(3, tree, dt) != 0; }
void restart(Behavior* b) { b->call<void>(9); }
void start(Behavior* b, BehaviorTree* tree, float dt) { b->call<void>(5, tree, dt); }
void go_on(Behavior* b, BehaviorTree* tree, float dt) { b->call<void>(6, tree, dt); }
int ask(BehaviorTree* tree, BehaviorNode* n) { return ask_condition(behavior_registry(), name_hash(0, n->text), tree, &n->settings, n->index); }
Behavior* make(BehaviorNode* n, BehaviorTree* tree) {
    Behavior* const b = create_behavior(behavior_registry(), name_hash(0, n->text), n->text);
    b->owner = tree->owner;
    b->node = n->index;
    b->settings = to_ptr(&n->settings);
    behavior_prepare_record(b);
    return b;
}
// The behaviour of a node; made now when it is not there yet.
Behavior* behavior_of(RunningBehaviors*, BehaviorNode* n, BehaviorTree* tree) {
    BehaviorCell& cell = tree->cell(n);
    if (!cell.behavior) cell.behavior = to_ptr(make(n, tree));
    return cell.behavior.get();
}
}

// ---- times
void reset_times(ActionTimes* t) {
    for (uint32_t i = 0; i < 5; ++i) t->kinds[i] = {i, 0, 99.9000015f};
    t->settings = {};
}
ActionTimes* construct_times(ActionTimes* t) {
    reset_times(t);
    return t;
}
ActionTimes* copy_times(ActionTimes* t, const ActionTimes* from) {
    for (uint32_t i = 0; i < 5; ++i) t->kinds[i] = from->kinds[i];
    t->settings = to_ptr(from);
    return t;
}
void update_times(ActionTimes* t, float dt, uint32_t kind) {
    for (uint32_t i = 0; i < 5; ++i) {
        ActionTimes::Kind& k = t->kinds[i];
        if (k.left > 0) k.left = k.left - x87(dt);
        if (kind == i) {
            k.since = 0;
            continue;
        }
        if (k.since <= 0) k.left = t->settings->kinds[i].left; // it has just ended
        k.since = dt + x87(k.since);
    }
}
// A tree without times of its own keeps the address of a local variable of construct_tree(), which is gone: the original (0x51b600)
// reloads the time left from whatever lies on the stack there. Here it gets the 0 that the variable held.
static void update_times(BehaviorTree* tree, float dt, uint32_t kind) {
    ActionTimes* const t = tree->times.get();
    if (tree->nodes->times) return update_times(t, dt, kind);
    Local<ActionTimes> usual;
    reset_times(&*usual);
    const auto kept = t->settings;
    t->settings = to_ptr<const ActionTimes>(&*usual);
    bool ended[5];
    for (uint32_t i = 0; i < 5; ++i) ended[i] = kind != i && t->kinds[i].since <= 0;
    update_times(t, dt, kind);
    for (uint32_t i = 0; i < 5; ++i) if (ended[i]) port::garbage(&t->kinds[i].left, 4);
    t->settings = kept;
}
ActionTimes::Kind* times_of(ActionTimes* t, uint32_t kind) { return &t->kinds[kind]; }

// ---- nodes
uint32_t mask_of_key(uint32_t name) {
    switch (name) {
    case name_hash(0, "MaskKeyMeleeCombat"): return 1;
    case name_hash(0, "MaskKeyRangedCombat"): return 2;
    case name_hash(0, "MaskKeyAllCombat"): return 4;
    case name_hash(0, "MaskKeyPostCombat"): return 8;
    case name_hash(0, "MaskKeyNonCombat"): return 0x10;
    case name_hash(0, "MaskKeyAltMeleeCombat"): return 0x20;
    case name_hash(0, "MaskKeyBlocking"): return 0x40;
    case name_hash(0, "MaskKeyPhase1"): return 0x80;
    case name_hash(0, "MaskKeyPhase2"): return 0x100;
    case name_hash(0, "MaskKeyPhase3"): return 0x200;
    case 0xfefa471: return 0x300;                          // phases 2 and 3
    case 0xfefa472: return 0x200;
    case name_hash(0, "MaskKeyA"): return 0x400;
    case name_hash(0, "MaskKeyB"): return 0x800;
    case name_hash(0, "MaskKeyC"): return 0x1000;
    case name_hash(0, "MaskKeyEvade"): return 0x2000;
    case name_hash(0, "MaskKeyCounter"): return 0x4000;
    case 0xbe67b5b: return 0x8000;
    case name_hash(0, "MaskKeyAll"): return 0x1c;
    default: return 0;
    }
}
BehaviorSettings* settings_at(RunningBehaviors* all, int32_t node) { return all->nodes[node] ? &all->nodes[node]->settings : nullptr; }
BehaviorSettings* settings_with_key(RunningBehaviors* all, uint32_t, uint32_t my_key) {
    BehaviorNode* const n = all->with_key(my_key);
    return n ? &n->settings : nullptr;
}
BehaviorNode* node_with_key(RunningBehaviors* all, uint32_t, uint32_t my_key) { return all->with_key(my_key); }
void open_nodes(RunningBehaviors* all, BehaviorNode*) {
    for (int32_t i = 0; i < all->count; ++i) {
        BehaviorNode* const n = all->at(i);
        n->state = BehaviorNode::Open;
        n->entered_from = {};
        n->before_current = 1;
        n->was_active = 0;
    }
}
// Nodes are numbered in the order of the file: a node contains those up to its last descendant.
int contains_node(RunningBehaviors*, BehaviorNode* n, int32_t node) {
    if (node < n->index) return 0;
    BehaviorNode* last = n->children->last();
    if (!last) return 0;
    while (last->children->count) {
        if (node < last->index) return 1;
        last = last->children->last();
    }
    return node <= last->index;
}
// Marks which parents of the running behaviour may go on with their next child, and which have to wait for it.
int mark_before_current(RunningBehaviors* all, BehaviorNode*, Behavior* current) {
    if (!current) return 1;
    const bool running = current->running();
    BehaviorNode* const n = all->at(current->node);
    const int32_t repeat = n->settings.repeat;
    if (repeat == -1 || repeat > int32_t(current->updates) || running) {
        for (int32_t p = n->parent; p; p = all->at(p)->parent) all->at(p)->before_current = 0;
        return 0;
    }
    bool in_sequence = false;                              // which is not over yet: the nodes above it have to wait
    for (int32_t p = n->parent; p; p = all->at(p)->parent) {
        BehaviorNode* const parent = all->at(p);
        if (!in_sequence) {
            const auto* const children = parent->children.get();
            in_sequence = parent->settings.scheme == kSequential && children->current < int32_t(children->count) - 1;
            parent->before_current = !(current->task && current->task->status == Status::Interrupted);
        } else parent->before_current = 0;
    }
    return 1;
}
// The child that runs or has the running behaviour below it. Leaves the walk over the children there.
BehaviorNode* running_child(RunningBehaviors* all, BehaviorNode* n, BehaviorTree* tree) {
    if (!tree->current) return nullptr;
    for (BehaviorNode* child = n->children->first(); child; child = n->children->next()) {
        if (child->settings.container) {
            if (contains_node(all, child, tree->current->node)) return child;
        } else if (const Behavior* const b = tree->cell(child).behavior.get(); b && b->active) return child;
    }
    return nullptr;
}
void finish_unused(RunningBehaviors* all, BehaviorTree* tree) {
    AIEntity* const owner = tree->owner.get();
    for (int32_t i = 0; i < all->count; ++i) {
        BehaviorNode* const n = all->at(i);
        if (n->state == BehaviorNode::Leaf || n->state == BehaviorNode::Entered || !n->was_active) continue;
        if (!n->settings.container)
            if (Behavior* const b = owner->behaviors->cell(n).behavior.get()) b->call<void>(2);
        if (BehaviorRecord* const record = find_record(owner->behavior_records.get(), n->index)) record->active_for = -1;
    }
}
void activate_chosen(RunningBehaviors*, BehaviorTree* tree) {
    AIEntity* const owner = tree->owner.get();
    List<BehaviorNode>* const active = tree->active.get();
    for (BehaviorNode* n = active->first(); n; n = active->next()) {
        BehaviorRecord* const record = find_record(owner->behavior_records.get(), n->index);
        if (record && record->active_for < 0) choose_active_time(record);
        if (!n->settings.container)
            if (Behavior* const b = owner->behaviors->cell(n).behavior.get()) behavior_set_active(b, 1);
    }
}
void count_use(RunningBehaviors* all, AIEntity* owner, int32_t node) { ++owner->behaviors->cell(all->at(node)).times; }
void forget_uses(RunningBehaviors* all, AIEntity* owner, int32_t node) { owner->behaviors->cell(all->at(node)).times = 0; }
Behavior* create_for_node(RunningBehaviors*, BehaviorNode* n, BehaviorTree* tree) { return make(n, tree); }
void create_all(RunningBehaviors* all, BehaviorTree* tree) {
    for (int32_t i = 1; i < all->count; ++i)
        if (BehaviorNode* const n = all->at(i); !n->settings.container) set_behavior(tree, make(n, tree));
}
void delete_all(RunningBehaviors* all, BehaviorTree* tree) {
    AIEntity* const owner = tree->owner.get();
    for (int32_t i = 1; i < all->count; ++i) {
        if (!owner) continue;
        BehaviorCell& cell = owner->behaviors->cell(all->at(i));
        if (!cell.behavior) continue;
        cell.behavior->call<void>(1);
        cell.behavior = {};
    }
}
void prepare_tree(RunningBehaviors* all, BehaviorTree* tree, BehaviorNode*) {
    BehaviorRecords* const records = tree->owner->behavior_records.get();
    for (int32_t i = 1; i < all->count; ++i) {
        BehaviorNode* const n = all->at(i);
        if (BehaviorRecord* const record = create_record(behavior_registry(), n->name)) add_record(records, n->name, n->text, record, n->index);
    }
    create_all(all, tree);
}
void release_tree(RunningBehaviors* all, BehaviorTree* tree, BehaviorNode*) { delete_all(all, tree); }

// ---- choosing
// Which node to ask after this one.
BehaviorNode* next_node(RunningBehaviors* all, BehaviorNode* n, BehaviorTree* tree, BehaviorNode* start) {
    BehaviorNode* parent;
    for (;;) {
        all->luck_counts = 1;
        parent = n->entered_from ? n->entered_from.get() : all->at(n->parent);
        if (n->state != BehaviorNode::Entered) break;
        const uint32_t scheme = n->settings.scheme;
        List<BehaviorNode>* const children = n->children.get();
        BehaviorNode* const running = scheme == kProbability || scheme == kSequential ? running_child(all, n, tree) : nullptr;
        if (!running) return children->first();
        if (!n->before_current) {
            if (scheme == kProbability) {
                children->current = -1;
                all->luck_counts = 0;
            }
            return running;
        }
        if (scheme != kSequential) return children->first();
        if (children->current != int32_t(children->count) - 1) return children->next();
        if (n->settings.repeat) return children->first();
        // The sequence is complete: goes on behind it.
        n->state = BehaviorNode::Used;
        if (Behavior* const b = tree->cell(n).behavior.get()) restart(b);
        tree->active->remove(n);
        all->luck = random_percent();
        n->before_current = 1;
        n->state = BehaviorNode::Open;
        children->current = -1;
        tree->current = {};
        if (parent->settings.lockout) parent->state = BehaviorNode::Used;
        else if (parent->index == n->parent) return parent->children->first();
        n = parent;
    }
    const auto child_after = [](BehaviorNode* of) { return of->children->current == -1 ? of->children->first() : of->children->next(); };
    BehaviorNode* next = child_after(parent);
    if (parent->settings.scheme == kProbability) all->luck_counts = 1;
    if (next) return next;
    n->entered_from = {};
    while (!next && parent) {                              // none is left there: up
        if (Behavior* const b = tree->cell(parent).behavior.get()) restart(b);
        List<BehaviorNode>* const active = tree->active.get();
        for (int32_t i = 0; i < active->count; ++i)
            if (active->items.get()[i].get() == parent) {
                active->remove(parent);
                break;
            }
        parent->state = BehaviorNode::Used;
        if (parent->entered_from) parent = parent->entered_from.get();
        else if (parent->index == start->index || !parent->index) parent = nullptr;
        else parent = all->at(parent->parent);
        if (parent) next = child_after(parent);
    }
    return next;
}
// Impulses may lead to another node; then that one is asked next. Returns the same node if not.
BehaviorNode* route(RunningBehaviors* all, BehaviorNode* n, BehaviorTree* tree, float dt) {
    if (!n->settings.impulse) return n;
    if (!ask(tree, n)) {
        n->state = BehaviorNode::Refused;
        return n;
    }
    Behavior* const b = behavior_of(all, n, tree);
    n->state = BehaviorNode::Allowed;
    if (!can_start(b, tree, dt) || !b->call<int>(16, tree)) return n;
    BehaviorNode* const to = all->with_key(uint32_t(n->settings.routing_key));
    if (!to) {
        n->state = BehaviorNode::Allowed;
        return n;
    }
    tree->active->append(n);
    to->entered_from = to_ptr(n);
    n->state = BehaviorNode::Leaf;
    return to;
}
Behavior* behavior_with_key(RunningBehaviors* all, uint32_t my_key, BehaviorTree* tree) {
    BehaviorNode* const n = all->with_key(my_key);
    if (!n) return nullptr;
    BehaviorCell& cell = tree->owner->behaviors->cell(n);
    if (!cell.behavior && ask(tree, n)) cell.behavior = to_ptr(make(n, tree));
    return cell.behavior.get();
}
namespace {
// A "Lockout" node before the running behaviour: may it take over?
void check_lockout(RunningBehaviors* all, BehaviorTree* tree, BehaviorNode* n, Behavior* current, float dt) {
    if (!n->before_current || !current || !contains_node(all, n, current->node)) return;
    if (n->settings.scheme == kSequential) {
        const auto* const children = n->children.get();
        const BehaviorNode* const last = children->at(int32_t(children->room) - 1); // wants the last child, but takes the room for the count
        if (!last || last->index != int32_t(current->node)) return;
    }
    if (current->running() && can_start(current, tree, dt)) return;
    n->state = BehaviorNode::Used;
    if (Behavior* const b = tree->owner->behaviors->cell(n).behavior.get()) restart(b);
}
bool sequence_over(const BehaviorNode* n, Behavior* current) {
    if (n->settings.scheme != kSequential || !n->was_active) return false;
    const auto* const children = n->children.get();
    if (children->current != int32_t(children->count) - 1) return false;
    const BehaviorNode* const last = children->at(int32_t(children->count) - 1);
    if (!last || !last->was_active || last->children->count) return false;
    return !current || int32_t(current->node) != last->index || !current->running();
}
}
// Asks the nodes in the order of the file. The first behaviour that can start wins; those above it become active with it.
Behavior* choose_behavior(RunningBehaviors* all, BehaviorTree* tree, float dt, BehaviorNode* start) {
    BehaviorNode* n = start;
    mark_before_current(all, n, tree->current.get());
    Behavior* const current = tree->current.get();
    if (n == all->root.get()) n = n->children->first();
    all->luck = 0;
    all->luck_counts = 1;
    while (n) {
        const BehaviorNode* const parent = all->at(n->parent);
        if (tree->mask & n->settings.mask) n->state = BehaviorNode::Masked;
        BehaviorCell& cell = tree->owner->behaviors->cell(n);
        if (n->settings.play_once && cell.times > 0) n->state = BehaviorNode::Refused;
        if (n->settings.lockout && n->state == BehaviorNode::Open) check_lockout(all, tree, n, current, dt);
        if (n->state == BehaviorNode::Open)
            if (BehaviorNode* const to = route(all, n, tree, dt); to != n) {
                n = to;
                continue;
            }
        if (sequence_over(n, current)) n->state = BehaviorNode::Used;
        if (n->state == BehaviorNode::Open) {
            if (!ask(tree, n)) n->state = BehaviorNode::Refused;
            else {
                Behavior* b = cell.behavior.get();
                n->state = BehaviorNode::Allowed;
                if (n->settings.container) n->state = BehaviorNode::Entered;
                else {
                    b = behavior_of(all, n, tree);
                    if (can_start(b, tree, dt)) n->state = BehaviorNode::Entered;
                }
                if (parent->settings.scheme == kProbability && all->luck_counts && n->state == BehaviorNode::Entered) {
                    all->luck = all->luck - n->settings.probability * x87(100);
                    if (all->luck > 0) n->state = BehaviorNode::Unlucky;
                }
                if (n->state == BehaviorNode::Entered) {
                    tree->active->append(n);
                    if (!n->children->count) {
                        n->state = BehaviorNode::Leaf;
                        return b;
                    }
                    if (n->settings.scheme == kProbability) all->luck = random_percent();
                }
            }
        }
        n = next_node(all, n, tree, start);
    }
    return nullptr;
}

// ---- the tree of an entity
void behavior_set_active(Behavior* self, int on) {
    if (on && !self->active) self->call<void>(11);
    self->active = on;
    if (!on) return;
    AIEntity* const owner = self->owner.get();
    const BehaviorSettings* const s = settings_at(owner->behaviors->nodes.get(), self->node);
    self->block_key_before = owner->block_key;
    owner->block_key = s->block_key;
}
void behavior_prepare_record(Behavior* self) {
    if (!self->node || !self->owner) return;
    BehaviorRecord* const record = find_record(self->owner->behavior_records.get(), self->node);
    self->record = to_ptr(record);
    const BehaviorSettings* const s = self->settings.get();
    if (!s->has_random_active_time) {
        record->has_random_active_time = 0;
        return;
    }
    record->has_random_active_time = 1;
    record->random_max = s->random_active_time_max;
    record->random_min = s->random_active_time_min;
    record->active_time = random_between(record->random_min, record->random_max);
}
BehaviorTree* construct_tree(BehaviorTree* tree, const char* name, AIEntity* owner) {
    tree->cell_memory = {};
    tree->nodes = {};
    tree->mask = 0xe040;
    tree->mask_before = 0;
    tree->stopped = 0;
    tree->owner = to_ptr(owner);
    tree->name = name_hash(0, name);
    RunningBehaviors* const nodes = behaviors_named(behavior_library(), name);
    tree->nodes = to_ptr(nodes);
    tree->current = tree->previous = {};
    tree->wanted = {};
    tree->chooses = 0;
    tree->cleared_2e0 = 0;
    tree->time_of_question = 0;
    BehaviorCell* const cells = guest::ptr<BehaviorCell>(original::allocate_array(sizeof(BehaviorCell) * std::size(tree->cells)));
    tree->cell_memory = to_ptr(cells);
    tree->cell_count = nodes->count;
    for (int32_t i = 0; i < tree->cell_count; ++i) {
        cells[i] = {};
        tree->cells[i] = to_ptr(&cells[i]);
    }
    tree->active = {guest::to_guest(zge::create_array(8))};
    prepare_tree(nodes, tree, nodes->root.get());
    tree->times = {};
    ActionTimes* const times = guest::ptr<ActionTimes>(original::allocate(sizeof(ActionTimes)));
    if (nodes->times) copy_times(times, nodes->times.get());
    else {
        Local<ActionTimes> usual;                          // the original keeps the address of this local variable, too
        reset_times(&*usual);
        copy_times(times, &*usual);
    }
    tree->times = to_ptr(times);
    return tree;
}
void destruct_tree(BehaviorTree* tree) {
    if (tree->times) zge::operator_delete(tree->times.get());
    if (tree->nodes) {
        release_tree(tree->nodes.get(), tree, tree->nodes->root.get());
        forget_behaviors(behavior_library(), tree->name);
    }
    tree->owner = {};
    tree->nodes = {};
    zge::destroy(tree->active->array());
    for (int32_t i = 0; i < tree->cell_count; ++i) {
        if (Behavior* const b = tree->cells[i]->behavior.get()) b->call<void>(1);
        tree->cells[i] = {};
    }
    if (!tree->cell_memory) return;
    zge::operator_delete(tree->cell_memory.get());
    tree->cell_memory = {};
}
int has_masked(BehaviorTree* tree) {
    List<BehaviorNode>* const active = tree->active.get();
    for (const BehaviorNode* n = active->first(); n; n = active->next())
        if (tree->mask & n->settings.mask) return 1;
    return 0;
}
void set_behavior(BehaviorTree* tree, Behavior* b) {
    *tree->cells[b->node] = {to_ptr(b), 0};
}
void clear_active(BehaviorTree* tree) {
    List<BehaviorNode>* const active = tree->active.get();
    for (BehaviorNode* n = active->first(); n; n = active->next()) n->was_active = 1;
    zge::clear(active->array(), {}, nullptr);
}
namespace {
void open_all(BehaviorTree* tree) { open_nodes(tree->nodes.get(), tree->nodes->root.get()); }
// Does the current behaviour go on? Otherwise it ends here.
bool goes_on(BehaviorTree* tree) {
    Behavior* const b = tree->current.get();
    if (!b) return false;
    const BehaviorSettings* const s = settings_at(tree->nodes.get(), b->node);
    Status status = Status::Interrupted;
    if (b->task) {
        status = b->task->status;
        if (status == Status::Running && !b->last_status) {
            ++tree->cells[b->node]->times;
            b->last_status = uint32_t(status);
        }
    }
    if (!b->running() && status != Status::New) {
        b->last_status = 0;
        b->restart_delay();
        return false;
    }
    if (s->interruptible) return false;
    return tree->mask_before == tree->mask || !has_masked(tree);
}
}
void update_tree(BehaviorTree* tree, float dt) {
    if (original::milliseconds() - tree->time_of_question > 2000) tree->questions = 0;
    if (!tree->nodes || tree->stopped) return;
    if (goes_on(tree)) {
        go_on(tree->current.get(), tree, dt);
        tree->mask_before = tree->mask;
        if (tree->times) update_times(tree, dt, tree->current->distance_kind);
        return;
    }
    open_all(tree);
    clear_active(tree);
    tree->chooses = 1;
    RunningBehaviors* const nodes = tree->nodes.get();
    if (Behavior* const chosen = choose_behavior(nodes, tree, dt, nodes->root.get())) {
        tree->current = to_ptr(chosen);
        finish_unused(nodes, tree);
        tree->chooses = 0;
        if (tree->wanted) {
            clear_active(tree);
            open_all(tree);
            if (Behavior* const wanted = choose_behavior(nodes, tree, 0, tree->wanted.get())) {
                tree->previous = tree->current;
                tree->current = to_ptr(wanted);
            }
            tree->wanted = {};
        }
        Behavior* const b = tree->current.get();
        if (tree->previous.value != tree->current.value) {
            start(b, tree, dt);
            activate_chosen(nodes, tree);
            List<BehaviorNode>* const active = tree->active.get();
            for (const BehaviorNode* n = active->first(); n; n = active->next()) {}
        } else if (b->running()) go_on(b, tree, dt);
        else {
            b->call<void>(7);
            start(tree->current.get(), tree, dt);
            ++tree->current->updates;
        }
        tree->previous = tree->current;
    } else finish_unused(nodes, tree);
    tree->chooses = 0;
    if (tree->times) update_times(tree, dt, tree->current ? tree->current->distance_kind : 4);
    tree->mask_before = tree->mask;
}
// Messages of other entities and of the mission: orders to one node, or to the current behaviour.
int tree_message(BehaviorTree* tree, uint32_t kind, void* data) {
    struct Order { uint32_t name; Ptr<const uint32_t> node_key; };
    if (kind == 0x17b87b3) {                               // "may I hit you?" of an attack
        tree->time_of_question = original::milliseconds();
        ++tree->questions;
        return 0;
    }
    if (kind != 0xdc2d6b5) return 0;
    Order* const order = static_cast<Order*>(data);
    if (order->node_key && *order->node_key) {
        RunningBehaviors* const nodes = tree->nodes.get();
        const uint32_t key = *order->node_key;
        BehaviorNode* const n = nodes->with_key(key);
        if (!n) return 0;
        if (!n->settings.container) {
            Behavior* const b = behavior_with_key(nodes, key, tree);
            if (!b || b == tree->current.get() || !b->call<int>(13, order)) return 0;
        }
        if (tree->chooses) tree->wanted = to_ptr(n);
        else {
            clear_active(tree);
            if (Behavior* const b = choose_behavior(nodes, tree, 0, n)) {
                tree->previous = tree->current;
                tree->current = to_ptr(b);
                start(b, tree, 0);
                activate_chosen(nodes, tree);
                return 1;
            }
        }
    }
    if (tree->current) tree->current->call<int>(13, order);
    return 0;
}
} // namespace xmn::world
