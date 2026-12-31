#include "world/mission.h"
#include "world/attack_group.h"
#include "world/button.h"
#include "world/level_things.h"
#include "world/objectives.h"
#include "world/original.h"
#include "zge/text.h"

namespace xmn::world {
using zge::name_hash;
namespace {
namespace old = original;
enum ListenerSlot : uint32_t { AddDamageListener = 6, RemoveDamageListener = 7, AddSpawnListener = 44, RemoveSpawnListener = 45 };
int tell(Mission* m, int32_t state, int32_t event, uint32_t name, addr data) { return port::virtual_call<int>(m, Mission::OnEvent, state, event, name, data); }
// An event may ask for another state, and entering that one for the next: at most fifty in a row.
void follow_changes(Mission* m) {
    for (int32_t rest = 50; m->changes_state && --rest >= 0;) {
        const int32_t before = m->state;
        m->changes_state = 0;
        tell(m, before, Mission::Leave, 0, 0);
        const int32_t next = m->next_state;
        m->state = next;
        m->next_state = -1;
        tell(m, next, Mission::Enter, 0, 0);
        ObjectiveManager::enter_numbered_state(static_cast<ObjectiveManager*>(old::objective_manager()), m->state);
    }
}
void report(MissionListener* l, uint32_t name, uint32_t first, uint32_t second) {
    Mission* const m = l->mission.get();
    struct Two { uint32_t first, second; };
    port::Temporary<Two> data;
    *data = {first, second};
    const addr at = guest::to_guest(&*data);
    if (!tell(m, m->state, Mission::Report, name, at)) tell(m, Mission::kAlways, Mission::Report, name, at);
    follow_changes(m);
}
template <class T> T* object(uint32_t name, addr type) { return old::cast<T>(guest::ptr(old::find_named(old::named_objects(), name)), type); }
Ptr<MissionListener> new_listener(Mission* m, addr table) {
    auto* const l = guest::ptr<MissionListener>(old::allocate(sizeof(MissionListener)));
    if (l) *l = {table, to_ptr(m)};
    return to_ptr(l);
}
FunctionData* make_function(const char* name) { return guest::ptr<FunctionData>(old::make_component_of_class(old::registry_of_game(), text::kFunction, name, nullptr)); }
void delete_component(addr c) { old::leave_update_list(old::registry_of_game(), guest::ptr<AIEntity>(c)); }
}
Mission* Mission::construct(Mission* m) {
    m->table = old::kMissionTable;
    m->state = m->next_state = -1;
    m->of_groups = new_listener(m, old::kMissionGroupListenerTable);
    m->of_buttons = new_listener(m, old::kMissionButtonListenerTable);
    m->of_spawns = new_listener(m, old::kMissionSpawnListenerTable);
    m->of_damage = new_listener(m, old::kMissionDamageListenerTable);
    return m;
}
void Mission::destruct(Mission* m) {
    m->table = old::kMissionTable;
    if (m->of_buttons) port::virtual_call<void>(m->of_buttons.get(), 0, 1);
    if (m->of_groups) zge::operator_delete(m->of_groups.get());
    if (m->of_spawns) zge::operator_delete(m->of_spawns.get());
    if (m->of_damage) port::virtual_call<void>(m->of_damage.get(), 0, 1);
}
Mission* Mission::destroy(Mission* m, uint32_t with_memory) {
    destruct(m);
    if (with_memory & 1) zge::operator_delete(m);
    return m;
}
void Mission::reset(Mission* m) {
    tell(m, m->state, Reset, 0, 0);
    tell(m, kAlways, Reset, 0, 0);
    follow_changes(m);
    ObjectiveManager::enter_numbered_state(static_cast<ObjectiveManager*>(old::objective_manager()), m->state);
}
void Mission::go_to(Mission* m, int32_t state) {
    m->changes_state = 1;
    m->next_state = state;
}
void Mission::begin(Mission* m) {
    tell(m, kAlways, Enter, 0, 0);
    m->state = 0;
    if (!tell(m, 0, Enter, 0, 0)) tell(m, kAlways, Enter, 0, 0);
    follow_changes(m);
}
void Mission::end(Mission* m) {
    delete_component(old::find_named(old::named_objects(), name_hash(0, "funcUpdate")));
    delete_component(old::find_named(old::named_objects(), name_hash(0, "funcReset")));
    if (m->state != -1) tell(m, m->state, Leave, 0, 0);
    tell(m, kAlways, Leave, 0, 0);
}
void Mission::event(Mission* m, int32_t event, uint32_t name, addr data) {
    if (!tell(m, m->state, event, name, data) && event != Update && event != Reset && event != Unknown7) tell(m, kAlways, event, name, data);
    if (event == Update || event == Reset) tell(m, kAlways, event, name, data);
    follow_changes(m);
}
void Mission::update(Mission* m, addr seconds) { event(m, Update, 0, seconds); }
void Mission::listen_to_button(Mission* m, uint32_t name) { Button::add_listener(object<Button>(name, old::kButtonType), m->of_buttons.value); }
void Mission::ignore_button(Mission* m, uint32_t name) { Button::remove_listener(object<Button>(name, old::kButtonType), m->of_buttons.value); }
void Mission::listen_to_group(Mission* m, uint32_t name) { add_group_listener(object<AttackGroup>(name, old::kSpawnerType), m->of_groups.value, name); }
void Mission::ignore_group(Mission* m, uint32_t name) { remove_group_listener(object<AttackGroup>(name, old::kSpawnerType), m->of_groups.value); }
void Mission::listen_to_spawn(Mission* m, uint32_t name) { port::virtual_call<void>(object<void>(name, old::kEnemySpawnerType), AddSpawnListener, m->of_spawns.value, name); }
void Mission::ignore_spawn(Mission* m, uint32_t name) { port::virtual_call<void>(object<void>(name, old::kEnemySpawnerType), RemoveSpawnListener, m->of_spawns.value); }
void Mission::listen_to_damage(Mission* m, uint32_t name) { port::virtual_call<void>(object<void>(name, old::kDamageableType), AddDamageListener, m->of_damage.value); }
void Mission::listen_to_damage_of(Mission* m, void* entity) {
    if (!m->of_damage) m->of_damage = new_listener(m, old::kMissionDamageListenerTable);
    port::virtual_call<void>(old::cast<void>(entity, old::kDamageableType), AddDamageListener, m->of_damage.value);
}
void Mission::ignore_damage(Mission* m, uint32_t name) {
    const addr there = old::find_named(old::named_objects(), name);
    if (there) port::virtual_call<void>(old::cast<void>(guest::ptr(there), old::kDamageableType), RemoveDamageListener, m->of_damage.value);
}
void Mission::provide(Mission* m, const char* name, uint32_t message) {
    FunctionData* const f = make_function(name);
    port::Temporary<uint32_t> hash;
    *hash = name_hash(0, name);
    set_function_data(f, &*hash, sizeof(uint32_t));
    f->message = message;
    port::virtual_call<void>(m, Provide, f);
}
void Mission::withdraw(Mission*, const char* name) {
    const addr there = old::find_named(old::named_objects(), name_hash(0, name));
    if (old::cast<void>(guest::ptr(there), old::kFunctionType)) delete_component(there);
}
void Mission::provide_update(void*, addr code) {
    FunctionData* const f = make_function(text::kFunctionUpdate);
    f->message = 0;
    old::set_function_code(f, code);
}
void Mission::provide_reset(void*, addr code) {
    constexpr uint32_t kHeroReturns = 0x7282044;
    FunctionData* const f = make_function(text::kFunctionReset);
    f->message = kHeroReturns;
    old::set_function_code(f, code);
}

// ---- its listeners
void group_ended(MissionListener* l, uint32_t group) { report(l, name_hash(0, "GroupAllDead"), group, 0); }
void group_grew(MissionListener* l, uint32_t group, uint32_t member) { report(l, 0x2030ee5, member, group); }
void group_shrank(MissionListener* l, uint32_t group, uint32_t member) { report(l, name_hash(0, "GroupMemberRemove"), member, group); }
void button_begins(MissionListener* l, const MissionButton* b) { report(l, name_hash(0, "BeginInteraction"), b->name, 0); }
void button_finished(MissionListener* l, const MissionButton* b) { report(l, name_hash(0, "ButtonFinishInteraction"), b->name, 0); }
// The original hands the scripts one word here: its argument slot, with the caller's stack behind it. Only the missions that listen
// to buttons receive this (BridgeA, MMoldNCB), and they read no second word, so ours is 0 like that of the other two reports.
void button_cancelled(MissionListener* l, const MissionButton* b) { report(l, name_hash(0, "CancelInteraction"), b->name, 0); }
void entity_spawned(MissionListener* l, uint32_t spawner, uint32_t entity) { report(l, name_hash(0, "EntitySpawned"), entity, spawner); }
void entity_hurt(MissionListener* l, uint32_t entity, uint32_t damage) { report(l, name_hash(0, "Damage"), entity, damage); }
MissionListener* destroy_button_listener(MissionListener* l, uint32_t with_memory) {
    l->table = old::kNoButtonListenerTable;
    if (with_memory & 1) zge::operator_delete(l);
    return l;
}

// ---- programs of the levels
namespace {
void run(addr code) { old::plain<void()>(code)(); }
}
int open_program(uint32_t index) {
    old::MissionProgram& p = old::mission_programs()[index];
    p.is_open = 1;
    run(p.open);
    return 1;
}
int close_program(uint32_t index) {
    old::MissionProgram& p = old::mission_programs()[index];
    p.is_open = 0;
    run(p.close);
    return 1;
}
void start_program(uint32_t index) {
    provide_level_functions();
    if (const addr code = old::mission_programs()[index].start) run(code);
}
void end_program(uint32_t index) {
    withdraw_level_functions();
    if (const addr code = old::mission_programs()[index].end) run(code);
}
int director_function(uint32_t, uint32_t name) {
    start_effect_on(name, 1, 0);
    return 1;
}
void prepare_white_materials() {
    constexpr uint32_t kWhite = name_hash(0, "WHITE");
    uint32_t i = 0;
    while (const addr material = old::material_named(kWhite, i)) {
        old::set_material_state(material, 0, 8, 0);
        old::set_material_state(material, 0, 5, 0);
        ++i;
    }
}
void provide_level_functions() {
    prepare_white_materials();
    if (const addr venom = old::find_named(old::named_objects(), name_hash(0, "ZPE_SnakeVenom"))) port::virtual_call<void>(guest::ptr(venom), 8, name_hash(0, "Disable"), 0);
    const auto provide = [](const char* name, addr code, uint32_t place) {
        FunctionData* const f = make_function(name);
        old::level_functions()[place] = guest::to_guest(f);
        old::set_function_code(f, code);
    };
    provide(text::kActivateButtonPrompt, old::kActivateButtonPrompt, 5);
    provide(text::kDeactivateButtonPrompt, old::kDeactivateButtonPrompt, 4);
    provide(text::kDisplayText, old::kDisplayText, 3);
    provide(text::kDisplayHaltedText, old::kDisplayHaltedText, 1);
    provide(text::kPlayDirector, old::kPlayDirectorCode, 0);
    old::make_component_of_class(old::registry_of_game(), text::kAlarmClass, text::kAlarm, nullptr);
}
void withdraw_level_functions() {
    for (const uint32_t place : {5, 4, 3, 1, 0}) delete_component(old::level_functions()[place]);
    if (const addr alarm = old::find_named(old::named_objects(), name_hash(0, "Alarm"))) delete_component(alarm);
}
void set_function_data(FunctionData* f, const void* data, uint32_t bytes) {
    void* const memory = old::allocate_with_line(bytes, 1506, text::kSetFunctionData);
    f->data = guest::to_guest(memory);
    std::memcpy(memory, data, bytes);
}
} // namespace xmn::world
