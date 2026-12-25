#include "heroes/mission.h"
#include "heroes/original.h"
#include <limits>
#include <cstring>

namespace xmn::heroes {
namespace {
struct Text {
    char characters[64];
};
// The original wants texts in its own memory. It only reads them.
template <class F> void with_text(const char* text, F call) {
    port::Temporary<Text> copy;
    std::strncpy(copy->characters, text, sizeof copy->characters - 1);
    call(static_cast<const char*>(copy->characters));
}
}

void Mission::provide(std::initializer_list<const char*> names) {
    for (const char* const n : names) with_text(n, [&](const char* text) { original::provide_function(this, text, "execute"_id); });
}
void Mission::withdraw(std::initializer_list<const char*> names) {
    for (const char* const n : names) with_text(n, [&](const char* text) { original::withdraw_function(this, text); });
}
void Mission::listen_to_group(uint32_t group) { original::listen_to_group(this, group); }
void Mission::ignore_group(uint32_t group) { original::ignore_group(this, group); }
void Mission::listen_to_spawn(uint32_t spawn) { original::listen_to_spawn(this, spawn); }
void Mission::ignore_spawn(uint32_t spawn) { original::ignore_spawn(this, spawn); }
void Mission::listen_to_damage(uint32_t object) { original::listen_to_damage(this, object); }
void Mission::listen_to_damage_of(uint32_t entity) { original::listen_to_damage_of(this, entity); }
void Mission::ignore_damage(uint32_t object) { original::ignore_damage(this, object); }

void play(uint32_t director) { original::play_director(director, 1, 0); }
Ptr<Director> play_and_keep(uint32_t director) { return keep(original::play_director(director, 0, 0)); }
void end(Ptr<Director>& kept) {
    if (!kept) return;
    original::end_director(kept.get());
    kept = {};
}
uint32_t play_later(float seconds, uint32_t director) { return original::play_later(seconds, director, 0); }
void call(uint32_t function) { original::call(function, 0); }
uint32_t call_later(float seconds, uint32_t function, uint32_t argument) { return original::call_later(seconds, function, argument, 0); }
uint32_t count_down(float seconds, uint32_t function) { return original::call_later(seconds, function, 0, 1); }
Clock* the_clock() { return original::clock(); }
void ClockPointer::cancel(uint32_t timer) const { original::cancel(clock.get(), timer); }
void ClockPointer::cancel_if_set(uint32_t& timer) const {
    if (!timer) return;
    cancel(timer);
    timer = 0;
}
void cancel(uint32_t timer) { original::cancel(the_clock(), timer); }
void cancel_if_set(uint32_t& timer) {
    if (!timer) return;
    cancel(timer);
    timer = 0;
}
void set_objective(uint32_t change, uint32_t objective) { original::set_objective(change, objective); }
void show_hint(uint32_t text) { original::show_hint(text, 0); }
void keep_collected_items() { original::keep_collected_items(); }
void drop_collected_items() { original::drop_collected_items(); }
void say(uint32_t group, uint32_t line) {
    if (Fighter* const f = living_member(static_cast<Group*>(require_entity(group, Kind::Group)), 0)) f->speak(line);
}
void say_nearby(uint32_t group, uint32_t line) {
    if (Fighter* const f = living_member(static_cast<Group*>(require_entity(group, Kind::Group)), 0)) original::speak(f, line, nullptr, 0, 30.0f, 0, 0);
}
Difficulty difficulty() { return Difficulty(original::difficulty()); }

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

void Hero::allow(Power p, bool on) { original::allow_power(this, uint32_t(p), on); }
bool Hero::has_used(Power p) { return original::has_used_power(this, uint32_t(p)) != 0; }
bool Hero::healthy() { return original::healthy(this) != 0; }
bool Hero::teleporting() { return original::teleporting(this) != 0; }
zge::x87 Hero::cooldown() { return original::cooldown(this); }

Hero* the_hero() { return original::the_hero(0); }
Entity* find_entity(uint32_t name) { return original::find_entity(name, 0); }
void* cast_entity(Entity* e, Kind kind) { return original::dynamic_cast_(e, 0, original::kEntityType, original::type_of(kind), 0); }
void* cast_character(Hero* h, Kind kind) { return original::dynamic_cast_(h, 0, original::type_of(Kind::Character), original::type_of(kind), 0); }
Fighter* fighter_with(Health* h) { return static_cast<Fighter*>(original::dynamic_cast_(h, 0, original::kDamageableType, original::type_of(Kind::Fighter), 0)); }
uint32_t find_animation(const char* name) {
    uint32_t found = 0;
    with_text(name, [&](const char* text) { found = original::animation(text); });
    return found;
}
Relay* new_relay(const char* name, uint32_t function, uint32_t calls, uint32_t unknown_5, uint32_t enabled) {
    Relay* made = nullptr;
    with_text(name, [&](const char* text) { made = original::make_relay(text, function, "execute"_id, calls, unknown_5, enabled); });
    return made;
}
void Marker::attach(uint32_t name) {
    Objective* const o = original::find_objective(guest::ref<Ptr<uint8_t>>(original::kObjectives).get(), name);
    if (o->marker_count == (o->marker_room & 0x3fffffff)) original::grow_array(&o->markers, 4);
    o->markers.get()[o->marker_count++] = keep(this);
    objective = keep(o);
}
void Fighter::speak(uint32_t line) {
    if (!health.dead()) original::speak(this, line, original::bone_place(this, mouth), 0, std::numeric_limits<float>::max(), 0, voice);
}
void Fighter::order(uint32_t what, uint32_t argument) {
    struct Order { uint32_t behaviour, argument; };
    port::Temporary<Order> order;
    *order = {what, argument};
    receive("BehaviorMessage"_id, guest::to_guest(&*order));
}
void hurt_protected(Fighter* f, float amount, uint32_t kind) {
    port::Temporary<Damage> damage;
    original::make_damage(&*damage, amount, kind, 0);
    original::let_damage_pass(&f->damage_filter, 0, 0);
    port::virtual_call<void>(&f->health, 0, &*damage, 0u);
    original::let_damage_pass(&f->damage_filter, 1, 0);
}
bool read_position(Entity* e, Vector* to) {
    const Vector* const p = e->position();
    if (!p) return false;
    to->x = p->x;
    to->y = p->y;
    to->z = p->z;
    return true;
}
Entity* require_entity(uint32_t name, Kind kind, uint32_t unknown_2) {
    Entity* const e = original::find_entity(name, unknown_2);
    if (!cast_entity(e, kind)) with_text("couldn't find entity with hash 0x%08x", [&](const char* text) { original::complain(original::format(text, name, 0), 0); });
    return e;
}
Director* new_director(const void* definition) {
    auto* const made = static_cast<Director*>(original::allocate_director(sizeof(Director)));
    return made ? original::make_director(made, definition, 1) : nullptr;
}
Group* require_group(uint32_t name) { return original::require_group(name, 0); }
Fighter* group_slot(Group* g, uint32_t slot) { return original::group_slot(g, slot); }
Fighter* living_member(Group* g, uint32_t index) { return original::living_member(g, index); }

void camera_follows(Entity* e) { original::camera_follows(guest::ref<Ptr<uint32_t>>(original::kCamera).get(), e, 0); }
void camera_leaves(Entity* e) { original::camera_leaves(guest::ref<Ptr<uint32_t>>(original::kCamera).get(), e); }
Marker* new_marker(uint32_t place, uint32_t objective) {
    Marker* const m = static_cast<Marker*>(zge::operator_new(sizeof(Marker)));
    if (!m) return nullptr;
    original::make_marker(m, place);
    m->attach(objective);
    return m;
}

void Voice::load(uint32_t name) { original::load_voice(this, name, 0, 1); }
void Voice::play() { original::play_voice(this, 0, 0, 0, 1.0f); }

uint32_t random_below(uint32_t count) { return count ? next_random() % count : 0; }
} // namespace xmn::heroes
