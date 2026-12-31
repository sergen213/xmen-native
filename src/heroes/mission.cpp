#include "world/objectives.h"
#include "world/health_pools.h"
#include "world/destructible.h"
#include "world/sound_slot.h"
#include "world/level_things.h"
#include "zge/director.h"
#include "world/mission.h"
#include "world/sound_slot.h"
#include "heroes/mission.h"
#include "heroes/original.h"
#include "zge/runtime_types.h"
#include <limits>
#include <cstring>

namespace xmn::heroes {
void Mission::provide(std::initializer_list<const char*> names) {
    for (const char* const n : names) with_text(n, [&](const char* text) { xmn::world::Mission::provide(reinterpret_cast<world::Mission*>(this), text, "execute"_id); });
}
void Mission::withdraw(std::initializer_list<const char*> names) {
    for (const char* const n : names) with_text(n, [&](const char* text) { xmn::world::Mission::withdraw(reinterpret_cast<world::Mission*>(this), text); });
}
void Mission::listen_to_group(uint32_t group) { xmn::world::Mission::listen_to_group(reinterpret_cast<world::Mission*>(this), group); }
void Mission::ignore_group(uint32_t group) { xmn::world::Mission::ignore_group(reinterpret_cast<world::Mission*>(this), group); }
void Mission::listen_to_spawn(uint32_t spawn) { xmn::world::Mission::listen_to_spawn(reinterpret_cast<world::Mission*>(this), spawn); }
void Mission::ignore_spawn(uint32_t spawn) { xmn::world::Mission::ignore_spawn(reinterpret_cast<world::Mission*>(this), spawn); }
void Mission::listen_to_damage(uint32_t object) { xmn::world::Mission::listen_to_damage(reinterpret_cast<world::Mission*>(this), object); }
void Mission::listen_to_damage_of(uint32_t entity) { xmn::world::Mission::listen_to_damage_of(reinterpret_cast<world::Mission*>(this), guest::ptr<void>(entity)); }
void Mission::ignore_damage(uint32_t object) { xmn::world::Mission::ignore_damage(reinterpret_cast<world::Mission*>(this), object); }

namespace {
enum : uint32_t { OnUpdate = uint32_t(world::Mission::Update), OnCall = uint32_t(world::Mission::Call), OnEnter = uint32_t(world::Mission::Enter),
    OnLeave = uint32_t(world::Mission::Leave), OnReset = uint32_t(world::Mission::Reset) };
world::Mission* base(Mission* m) { return reinterpret_cast<world::Mission*>(m); }
constexpr const char* kFuelTank = "NucD_FuelTankDestroyed"; // a function for the scripts, and the name of its call
// What all three answer in their states 0 and 1; true: the event is handled.
uint32_t in_test_state(Mission* m, int32_t state, uint32_t event) {
    if (state == 0 && event == OnUpdate) world::Mission::go_to(base(m), 1);
    return (state == 0 || state == 1) && (event == OnUpdate || event == OnEnter || event == OnLeave || event == OnReset);
}
}

uint32_t test_level_event(Mission* m, int32_t state, uint32_t event, uint32_t, port::addr) {
    if (state < 0) return event == OnUpdate || event == OnEnter || event == OnLeave;
    return in_test_state(m, state, event);
}
uint32_t fire_raptor_test_event(Mission* m, int32_t state, uint32_t event, uint32_t name, port::addr) {
    if (state >= 0) return in_test_state(m, state, event);
    if (event == OnEnter) m->provide({kFuelTank});
    else if (event == OnLeave) m->withdraw({kFuelTank});
    else return event == OnUpdate || (event == OnCall && name == zge::name_hash(0, kFuelTank));
    return 1;
}
uint32_t raptor_test_event(Mission* m, int32_t state, uint32_t event, uint32_t name, port::addr) {
    if (state >= 0) return in_test_state(m, state, event);
    if (event == OnEnter) m->provide({kFuelTank});
    else if (event == OnUpdate) m->withdraw({kFuelTank}); // the one above takes it back when it is left
    else return event == OnLeave || (event == OnCall && name == zge::name_hash(0, kFuelTank));
    return 1;
}

void play(uint32_t director) { original::play_director(director, 1, 0); }
Ptr<Director> play_and_keep(uint32_t director) { return keep(original::play_director(director, 0, 0)); }
void end(Ptr<Director>& kept) {
    if (!kept) return;
    xmn::zge::delete_director(reinterpret_cast<zge::Director*>(kept.get()));
    kept = {};
}
uint32_t play_later(float seconds, uint32_t director) { return xmn::world::play_director_later(seconds, director, 0); }
void call(uint32_t function) { xmn::world::execute(function, 0); }
uint32_t call_later(float seconds, uint32_t function, uint32_t argument) { return xmn::world::execute_later(seconds, function, argument, 0); }
uint32_t count_down(float seconds, uint32_t function) { return xmn::world::execute_later(seconds, function, 0, 1); }
Clock* the_clock() { return original::clock(); }
void ClockPointer::cancel(uint32_t timer) const { xmn::world::Clocks::stop(reinterpret_cast<world::Clocks*>(clock.get()), timer); }
void ClockPointer::cancel_if_set(uint32_t& timer) const {
    if (!timer) return;
    cancel(timer);
    timer = 0;
}
void cancel(uint32_t timer) { xmn::world::Clocks::stop(reinterpret_cast<world::Clocks*>(the_clock()), timer); }
void cancel_if_set(uint32_t& timer) {
    if (!timer) return;
    cancel(timer);
    timer = 0;
}
void set_objective(uint32_t change, uint32_t objective) { xmn::world::tell_objectives(change, objective); }
void show_hint(uint32_t text) { xmn::world::show_objective_text(text, 0); }
void keep_collected_items() { xmn::world::collect_checkpoint_pickups(); }
void drop_collected_items() { xmn::world::forget_checkpoint_pickups(); }
void say(uint32_t group, uint32_t line) {
    if (Fighter* const f = living_member(static_cast<Group*>(require_entity(group, Kind::Group)), 0)) f->speak(line);
}
void say_nearby(uint32_t group, uint32_t line) {
    if (Fighter* const f = living_member(static_cast<Group*>(require_entity(group, Kind::Group)), 0)) world::Speech::speak(guest::to_guest(f), line, nullptr, nullptr, 30.0f, 0, nullptr);
}
Difficulty difficulty() { return Difficulty(xmn::world::difficulty()); }

namespace hud {
void show_ally(bool on) { original::show_ally(on); }
void ally_picture(const char* material) { with_text(material, [](const char* text) { original::ally_picture(text); }); }
void ally_bars(bool health, bool power) { original::ally_bars(health, power); }
void ally_health(float percent) { original::ally_health(percent); }
void show_boss(bool on) { original::show_boss(on); }
void boss_picture(const char* material) { with_text(material, [](const char* text) { original::boss_picture(text); }); }
void boss_bars(bool health, bool power) { original::boss_bars(health, power); }
void boss_health(float percent, float second) { original::boss_health(percent, second); }
void show(Panel panel, bool on) {
    const port::addr place = panel == Panel::Hero ? original::kHeroPanel : panel == Panel::Boss ? original::kBossPanel : original::kGaugePanel;
    port::virtual_call<void>(guest::ref<Ptr<uint32_t>>(place).get(), 2, uint32_t(on));
}
} // namespace hud


Entity* find_entity(uint32_t name) { return original::find_entity(name, 0); }
void* cast_entity(Entity* e, Kind kind) { return zge::dynamic_cast_to(e, original::kEntityType, original::type_of(kind)); }
Fighter* fighter_with(Health* h) { return static_cast<Fighter*>(zge::dynamic_cast_to(h, original::kDamageableType, original::type_of(Kind::Fighter))); }
uint32_t find_animation(const char* name) {
    uint32_t found = 0;
    with_text(name, [&](const char* text) { found = original::animation(text); });
    return found;
}
Relay* new_relay(const char* name, uint32_t function, uint32_t calls, uint32_t data, uint32_t enabled) {
    Relay* made = nullptr;
    with_text(name, [&](const char* text) { made = original::make_relay(text, function, "execute"_id, calls, data, enabled); });
    return made;
}
void Marker::attach(uint32_t name) {
    Objective* const o = original::find_objective(guest::ref<Ptr<uint8_t>>(original::kObjectives).get(), name);
    if (o->marker_count == (o->marker_room & 0x3fffffff)) original::grow_array(&o->markers, 4);
    o->markers.get()[o->marker_count++] = keep(this);
    objective = keep(o);
}
void Fighter::speak(uint32_t line) {
    if (health.dead()) return;
    const auto* const at = reinterpret_cast<const world::Vec*>(original::bone_place(this, mouth));
    world::Speech::speak(guest::to_guest(this), line, at, nullptr, std::numeric_limits<float>::max(), 0, voice ? guest::ptr<world::VoiceSlot>(voice) : nullptr);
}
void Fighter::order(uint32_t what, uint32_t argument) {
    struct Order { uint32_t behaviour, argument; };
    port::Temporary<Order> order;
    *order = {what, argument};
    receive("BehaviorMessage"_id, guest::to_guest(&*order));
}
void hurt_protected(Fighter* f, float amount, uint32_t kind) {
    port::Temporary<Damage> damage;
    xmn::world::make_damage(reinterpret_cast<world::Damage*>(&*damage), amount, kind, 0);
    xmn::world::HealthPools::protect(reinterpret_cast<world::HealthPools*>(&f->damage_filter), 0, 0);
    port::virtual_call<void>(&f->health, 0, &*damage, 0u);
    xmn::world::HealthPools::protect(reinterpret_cast<world::HealthPools*>(&f->damage_filter), 1, 0);
}
bool read_position(Entity* e, Vector* to) {
    const Vector* const p = e->position();
    if (!p) return false;
    to->x = p->x;
    to->y = p->y;
    to->z = p->z;
    return true;
}
Entity* require_entity(uint32_t name, Kind kind, uint32_t type) {
    Entity* const e = original::find_entity(name, type);
    if (!cast_entity(e, kind)) with_text("couldn't find entity with hash 0x%08x", [&](const char* text) { world::show_message(original::format(text, name, 0), 0); });
    return e;
}
Director* new_director(const void* definition) {
    auto* const made = static_cast<Director*>(original::allocate_director(sizeof(Director)));
    return made ? original::make_director(made, definition, 1) : nullptr;
}
Director* new_free_director(const void* definition) {
    void* const room = original::allocate_free_director(0xb0);
    return room ? original::make_free_director(room, definition, 1) : nullptr;
}
Group* require_group(uint32_t name) { return original::require_group(name, 0); }
Fighter* group_slot(Group* g, uint32_t slot) { return original::group_slot(g, slot); }
Fighter* living_member(Group* g, uint32_t index) { return original::living_member(g, index); }

void camera_follows(Entity* e) { original::the_camera()->follow(e, 0); }
void camera_leaves(Entity* e) { original::the_camera()->forget(e); }
Marker* new_marker(uint32_t place, uint32_t objective) {
    Marker* const m = static_cast<Marker*>(zge::operator_new(sizeof(Marker)));
    if (!m) return nullptr;
    original::make_marker(m, place);
    m->attach(objective);
    return m;
}

void Voice::load(uint32_t name) { xmn::world::NamedSound::set(reinterpret_cast<world::NamedSound*>(this), name, 0, 1); }
void Voice::play() { original::play_voice(this, 0, 0, 0, 1.0f); }

uint32_t random_below(uint32_t count) { return count ? next_random() % count : 0; }
} // namespace xmn::heroes
