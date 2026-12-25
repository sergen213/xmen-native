// How to make each behaviour, by name; and what every entity remembers of its behaviours.
#include "world/behavior_tree.h"

namespace xmn::world {
using zge::name_hash;
namespace {
constexpr uint32_t kKinds = 0x80;                          // places of a hash table that goes on at the next free place
BehaviorKind* kinds() { return original::behavior_kinds(); }
uint32_t place_of(uint32_t name) {
    uint32_t i = name % kKinds;
    while (kinds()[i].name != name && kinds()[i].name) i = (i + 1) % kKinds;
    return i;
}
}
BehaviorKind* find_behavior_kind(void*, uint32_t name) {
    BehaviorKind* const k = &kinds()[place_of(name)];
    return k->name ? k : nullptr;
}
void add_behavior_kind(void*, uint32_t name, const BehaviorKind* kind) { kinds()[place_of(name)] = *kind; }
void remove_behavior_kind(void*, uint32_t name) {
    uint32_t hole = place_of(name);
    if (!kinds()[hole].name) return;
    for (uint32_t i = (hole + 1) % kKinds; kinds()[i].name; i = (i + 1) % kKinds) {
        const uint32_t home = kinds()[i].name % kKinds;
        const bool stays = i > hole ? home > hole && home <= i : home > hole || home <= i;
        if (stays) continue;
        kinds()[hole] = kinds()[i];
        hole = i;
    }
    kinds()[hole].name = 0;
}
void* construct_registry(uint32_t* self) {
    if (original::registries() < 1)
        for (uint32_t i = 0; i < kKinds; ++i) kinds()[i].name = 0;
    ++original::registries();
    *self = 0;
    return self;
}
void* behavior_registry() {
    zge::AnyPtr& registry = original::registry();
    if (!registry) registry = {guest::to_guest(construct_registry(guest::ptr<uint32_t>(original::allocate(4))))};
    return registry.get();
}
void destruct_registry() {
    if (original::registry()) {
        --original::registries();
        zge::operator_delete(original::registry().get());
    }
    original::registry() = {};
}
Behavior* create_behavior(void* self, uint32_t name, const char* text) {
    if (const BehaviorKind* const k = find_behavior_kind(self, name)) return port::Original<Behavior*()>::call(k->create, port::Convention::Cdecl);
    if (text) original::format_text_of_text(text::kNoBehaviorNamed, text);
    else original::format_text(text::kNoBehaviorNumbered, name);
    return nullptr;
}
int ask_condition(void* self, uint32_t name, BehaviorTree* tree, BehaviorSettings* s, uint32_t node) {
    return port::Original<int(BehaviorTree*, BehaviorSettings*, uint32_t)>::call(find_behavior_kind(self, name)->condition, port::Convention::Cdecl, tree, s, node);
}
BehaviorRecord* create_record(void* self, uint32_t name) {
    const BehaviorKind* const k = find_behavior_kind(self, name);
    return k && k->create_record ? port::Original<BehaviorRecord*()>::call(k->create_record, port::Convention::Cdecl) : nullptr;
}
void register_behavior(void* self, const char* name, addr create, addr condition, addr create_record) {
    const BehaviorKind kind{name_hash(0, name), create, condition, create_record};
    add_behavior_kind(self, kind.name, &kind);
}
int unregister_behavior(void* self, const char* name) {
    remove_behavior_kind(self, name_hash(0, name));
    return 1;
}

// ---- records
struct BehaviorRecords : zge::Tree {};
BehaviorRecord* find_record(BehaviorRecords* records, uint32_t node) {
    const RecordEntry* const e = zge::find<RecordEntry>(*records, node);
    return e ? e->record.get() : nullptr;
}
BehaviorRecords* construct_records(BehaviorRecords* records) {
    zge::create(records, original::kCompareNumbers, 1);
    if (!original::record_users() && !original::record_memory()) original::record_memory() = to_ptr(zge::create_pool(sizeof(RecordEntry), 0x20, 0, 0, 0));
    ++original::record_users();
    return records;
}
void destruct_records(BehaviorRecords* records) {
    zge::clear(records, {original::kDeleteRecord}, nullptr);
    if (--original::record_users() || !original::record_memory()) return;
    zge::destroy(original::record_memory().get());
    original::record_memory() = {};
}
void add_record(BehaviorRecords* records, uint32_t name, const char* text, BehaviorRecord* record, uint32_t node) {
    RecordEntry* const e = static_cast<RecordEntry*>(zge::take(original::record_memory().get()));
    std::memset(static_cast<void*>(e), 0, sizeof *e);
    std::strncpy(e->text, text, sizeof e->text - 1);
    e->key = node;
    e->name = name;
    e->record = to_ptr(record);
    zge::insert(records, e);
}
int delete_record(RecordEntry* e, uint32_t) {
    if (!e) return 1;
    if (e->record) port::virtual_call<void*>(e->record.get(), 0, 1);
    e->record = {};
    zge::give_back(original::record_memory().get(), e);
    return 1;
}
void update_records(BehaviorRecords* records, float dt) {
    original::record_time_step() = dt;
    zge::for_each(records, {original::kUpdateRecord}, nullptr);
}
int update_record(RecordEntry* e, uint32_t) {
    if (!e) return 0;
    port::virtual_call<void>(e->record.get(), 1, original::record_time_step());
    return 1;
}
} // namespace xmn::world
