#include "world/level_things.h"
#include "world/objectives.h"
#include "world/original.h"
#include "zge/entity.h"
#include "zge/original.h"
#include "zge/text.h"

namespace xmn::world {
using zge::name_hash;
namespace {
namespace old = original;
constexpr uint32_t kExecute = name_hash(0, "execute");
Timer* timer_of(const zge::QueueEntry& due) { return guest::ptr<Timer>(due.item); }
int32_t milliseconds(x87 seconds) { return int32_t(float(seconds * 1000)); }
int tell(void* who, uint32_t message, uint32_t data) { return port::virtual_call<int>(who, 8, message, data); }
void tell_receiver(const Timer& t) { if (void* const who = find_object(t.receiver, 0)) tell(who, t.message, t.data); }
Timer* new_timer(uint32_t counts_up, uint32_t receiver, uint32_t message, uint32_t data, uint32_t is_shown) {
    Timer* const t = guest::ptr<Timer>(old::allocate(sizeof(Timer)));
    *t = {counts_up, ++old::newest_timer(), receiver, message, data, is_shown};
    return t;
}
void hide(Clocks* c) {
    zge::operator_delete(c->shown.get());
    c->shown = {};
    old::hide_clock(old::clock_display(), 0);
}
}
void start_clock(float seconds, uint32_t receiver, uint32_t message, uint32_t data, uint32_t shown) {
    Clocks* const c = clocks();
    if (shown) Clocks::show(c, seconds, receiver, message, data, 0, 0);
    else Clocks::add(c, seconds, receiver, message, data);
}
Clocks* clocks() {
    Ptr<Clocks>& all = old::all_clocks();
    if (!all) {
        Clocks* const c = guest::ptr<Clocks>(old::allocate(sizeof(Clocks)));
        c->queue.create(0, 0x14);
        c->now = 0;
        c->shown = {};
        all = to_ptr(c);
    }
    return all.get();
}
void delete_clocks() {
    Ptr<Clocks>& all = old::all_clocks();
    if (!all) return;
    Clocks::clear(all.get());
    all->queue.destroy();
    zge::operator_delete(all.get());
    all = {};
}
void Clocks::restart(Clocks* c) { if (c->shown) c->value = c->start; }
Timer* Clocks::find(Clocks* c, uint32_t number) {
    if (!number) return nullptr;
    if (c->shown && c->shown->number == number) return c->shown.get();
    Timer* found = nullptr;
    const zge::QueueEntry* const due = c->queue.entries.get();
    for (int32_t i = 1; i <= c->queue.used; ++i) if (timer_of(due[i])->number == number) found = timer_of(due[i]);
    return found;
}
uint32_t Clocks::add(Clocks* c, float seconds, uint32_t receiver, uint32_t message, uint32_t data) {
    Timer* const t = new_timer(0, receiver, message, data, 0);
    c->queue.add(c->now - uint32_t(int32_t(float(seconds * x87(-1000)))), guest::to_guest(t));
    return t->number;
}
uint32_t Clocks::show(Clocks* c, float seconds, uint32_t receiver, uint32_t message, uint32_t data, uint32_t counts_up, uint32_t tells_nobody) {
    c->shown = to_ptr(new_timer(counts_up, receiver, message, data, 1));
    c->tells_nobody = tells_nobody;
    const int32_t time = milliseconds(seconds);
    if (!counts_up) c->value = c->start = time, c->until = 0;
    else if (counts_up == 1) c->value = c->start = 0, c->until = time;
    old::show_clock(old::clock_display(), 0);
    return c->shown->number;
}
int Clocks::stop(Clocks* c, uint32_t number) {
    if (c->shown && c->shown->number == number) {
        hide(c);
        return 1;
    }
    Timer* const t = find(c, number);
    if (!t) return 0;
    const int result = c->queue.remove(guest::to_guest(t));
    zge::operator_delete(t);
    return result;
}
int32_t Clocks::time_of(Clocks* c, uint32_t number) {
    const Timer* const t = find(c, number);
    if (!t) return 0;
    if (t->is_shown) return c->value;
    const zge::QueueEntry* const due = c->queue.entries.get();
    for (int32_t i = 1; i <= c->queue.used; ++i) if (timer_of(due[i]) == t) return int32_t(due[i].key - c->now);
    return 0;
}
void Clocks::add_time(Clocks* c, int32_t milliseconds_more) {
    if (!c->shown) return;
    c->value += milliseconds_more;
    old::show_clock_change(old::clock_display(), milliseconds_more);
}
void Clocks::update(Clocks* c, float dt) {
    const int32_t passed = milliseconds(dt);
    c->now += uint32_t(passed);
    if (c->shown) {
        bool is_over = false;
        if (c->shown->counts_up == 0) c->value -= passed, is_over = c->until > c->value;
        else if (c->shown->counts_up == 1) c->value += passed, is_over = c->until < c->value;
        old::set_clock(old::clock_display(), c->value);
        if (is_over && !c->tells_nobody) {
            tell_receiver(*c->shown);
            hide(c);
        }
    }
    while (!c->queue.is_empty()) {
        const zge::QueueEntry* const first = c->queue.first();
        if (!first || c->now < first->key) return;
        Timer* const t = timer_of(*c->queue.take());
        tell_receiver(*t);
        zge::operator_delete(t);
    }
}
void Clocks::clear(Clocks* c) {
    while (!c->queue.is_empty()) {
        zge::QueueEntry* const due = c->queue.take();
        zge::operator_delete(timer_of(*due));
        due->item = 0;
    }
    if (c->shown) hide(c);
    c->now = 0;
}

// ---- functions of the scripts
uint32_t execute_later(float seconds, uint32_t receiver, uint32_t data, uint32_t is_shown) {
    Clocks* const c = clocks();
    return is_shown ? Clocks::show(c, seconds, receiver, kExecute, data, 0, 0) : Clocks::add(c, seconds, receiver, kExecute, data);
}
uint32_t play_director_later(float seconds, uint32_t director, uint32_t is_shown) { return execute_later(seconds, name_hash(0, "PlayDirector"), director, is_shown); }
uint32_t difficulty() { return guest::ref<uint32_t>(old::game_settings() + 0x24); }
void* find_object(uint32_t name, uint32_t type) {
    const addr all = old::named_objects();
    return guest::ptr(type ? old::find_in_class(all, type, name) : old::find_named(all, name));
}
void* find_thing(uint32_t name) {
    if (!old::front_end_runs()) if (const addr e = old::find_named(old::named_objects(), name)) return guest::ptr(e);
    zge::SceneObject* const object = guest::ptr<zge::SceneObject>(old::find_figure(name, 0, 0));
    return object ? zge::entity_of(object) : nullptr;
}
addr start_effect_on(uint32_t name, uint32_t ends_itself, addr model) {
    const addr definition = old::find_effect(name);
    if (!definition) return 0;
    const addr memory = old::effect_memory(0xb0);
    const addr effect = memory ? old::construct_effect(memory, definition, 1) : 0;
    guest::ref<uint32_t>(effect + 0x3c) = ends_itself ? 0 : 1;
    if (model) guest::ref<addr>(effect + 0x94) = model;
    port::virtual_call<void>(guest::ptr(effect), 3, 0);
    return ends_itself ? 0 : effect;
}
int execute(uint32_t name, uint32_t data) {
    void* const who = guest::ptr(old::find_named(old::named_objects(), name));
    return who ? tell(who, kExecute, data) : 0;
}
int send_script_message(uint32_t message, void* who) {
    struct News { uint32_t message; addr who; };
    void* const manager = guest::ptr(old::find_named(old::named_objects(), name_hash(0, "ScriptMessageManager")));
    if (!manager) return 0;
    port::Temporary<News> news;
    *news = {message, guest::to_guest(who)};
    return tell(manager, kExecute, guest::to_guest(&*news));
}
int tell_objectives(uint32_t message, uint32_t objective) { return tell(old::objective_manager(), message, objective); }
void show_objective_text(uint32_t name, uint32_t stops_game) { ObjectiveManager::show_named_text(static_cast<ObjectiveManager*>(old::objective_manager()), name, stops_game, 5); }

// ---- relays
Relay* Relay::create(const char* name, const void* source) {
    constexpr uint32_t kNone = name_hash(0, "NONE");
    Relay* const r = guest::ptr<Relay>(old::allocate(sizeof(Relay)));
    old::construct_entity(r, name, source);
    r->count = r->wanted = r->receiver = r->is_enabled = r->data = 0;
    r->waits_for = r->message = kNone;
    r->table = old::kRelayTable;
    return r;
}
int Relay::count_message(Relay* r) {
    if (++r->count != r->wanted) return 0;
    r->is_enabled = 0;
    void* const who = find_object(r->receiver, 0);
    return who ? tell(who, r->message, r->data) : 0;
}
int Relay::receive(Relay* r, uint32_t name, void*) { return r->is_enabled && name == r->waits_for ? count_message(r) : 0; }
Relay* create_relay(const char* name, uint32_t receiver, uint32_t waits_for, uint32_t wanted, uint32_t data, uint32_t is_enabled) {
    Relay* const r = guest::ptr<Relay>(old::make_component_of_class(old::registry_of_game(), text::kRelay, name, nullptr));
    r->receiver = receiver;
    r->waits_for = waits_for;
    r->data = data;
    r->message = kExecute;
    r->wanted = wanted;
    r->is_enabled = is_enabled;
    return r;
}
} // namespace xmn::world
