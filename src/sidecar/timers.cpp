#include "sidecar/timers.h"
#include "sidecar/element.h"
#include "zge/math.h"

namespace xmn::sidecar {
using zge::x87;

namespace {
uint32_t& last_number() { return guest::ref<uint32_t>(0x85c79c); } // of all sets together
using Elements = Map<addr, TimerSet::Timers>;
} // namespace

void destroy_timers(TimerSet::Timers* t) {
    t->table = TimerSet::kTimersTable;
    if (t->root) release_subtree(t->root.get());
    t->root = {};
}
void destroy_elements(Elements::Node* n) {
    if (n->less) destroy_elements(n->less.get());
    if (n->more) destroy_elements(n->more.get());
    destroy_timers(&n->value);
    release(n, kOldObject);
}
void erase_element(Elements* m, const Ptr<Elements::Node>* at) {
    // As erase_node, but the value of the node goes with it.
    if (Elements::Node* const n = at->get()) destroy_timers(&n->value);
    erase_node(&m->root, at);
}
void hang_element(Elements*, Elements::Node* made, Elements::Node* at) {
    while (at->key != made->key) {
        auto& next = made->key < at->key ? at->less : at->more;
        if (!next) {
            next = zge::ptr_to(made);
            made->parent = zge::ptr_to(at);
            return;
        }
        at = next.get();
    }
    destroy_timers(&made->value);
    release(made, kOldObject);
}

TimerSet* TimerSet::construct() {
    table = kTable;
    ticking_table = kTickingTable;
    watched_table = kWatchedTable;
    elements = {kMapTable, {}};
    return this;
}
void TimerSet::destruct() {
    table = kTable;
    ticking_table = kTickingTable;
    watched_table = kWatchedTable;
    elements.table = kMapTable;
    if (elements.root) destroy_elements(elements.root.get());
    elements.root = {};
    watched_table = kInterfaceTable;
    ticking_table = kInterfaceTable;
    table = kDeadTable;
}

TimerSet::Timers& TimerSet::timers_of(addr element) {
    if (auto* const n = elements.find(element)) return n->value;
    const Timers none{kTimersTable, {}};
    Ptr<Elements::Node> made{};
    insert_pair(&elements, &made, &element, &none);
    return elements.find(element)->value;
}
Timer* timer_of(TimerSet::Timers* t, uint32_t number) {
    if (auto* const n = t->find(number)) return &n->value;
    const Timer none{};
    Ptr<TimerSet::Timers::Node> made{};
    insert_pair(t, &made, &number, &none);
    return &t->find(number)->value;
}

uint32_t TimerSet::add(float period, addr element) {
    ++last_number();
    Timers& own = timers_of(element);
    uint32_t number = last_number();
    if (!own.root) port::virtual_call<void>(guest::ptr(element), Element::Watch, guest::to_guest(&watched_table));
    else {
        auto* n = own.root.get();
        while (n->more) n = n->more.get();
        number = n->key + 1;
        last_number() = number;
    }
    Timer* const made = timer_of(&timers_of(element), number);
    *made = {period, period, 0, {}};
    port::garbage(made->unused_9, sizeof(made->unused_9));
    return last_number();
}
int32_t TimerSet::add_numbered(float period, addr element, uint32_t number) {
    if (!timers_of(element).root) port::virtual_call<void>(guest::ptr(element), Element::Watch, guest::to_guest(&watched_table));
    Timer* const made = timer_of(&timers_of(element), number);
    *made = {period, period, 0, {}};
    port::garbage(made->unused_9, sizeof(made->unused_9));
    return 1;
}
int32_t TimerSet::remove(addr element, uint32_t number) {
    auto* const own = elements.find(element);
    if (!own) return 0;
    auto* const n = own->value.find(number);
    if (!n) return 0;
    n->value.is_removed = 1;
    return 1;
}
void TimerSet::forget(addr element) {
    auto* const n = elements.find(element);
    if (!n) return;
    const Ptr<Elements::Node> at = zge::ptr_to(n);
    erase_element(&elements, &at);
}

void TimerSet::tick(float seconds) {
    // First the removed timers go, and the elements that have none left.
    for (Ptr<Elements::Node> e = zge::ptr_to(leftmost(elements.root.get())); e;) {
        Ptr<Elements::Node> following = e;
        step(&following);
        Timers& own = e->value;
        for (Ptr<Timers::Node> t = zge::ptr_to(leftmost(own.root.get())); t;) {
            Ptr<Timers::Node> after = t;
            step(&after);
            if (t->value.is_removed) erase_node(&own.root, &t);
            t = after;
        }
        if (!own.root) {
            port::virtual_call<void>(guest::ptr(e->key), Element::Unwatch, guest::to_guest(&watched_table));
            erase_element(&elements, &e);
        }
        e = following;
    }
    for (Ptr<Elements::Node> e = zge::ptr_to(leftmost(elements.root.get())); e; step(&e))
        for (Ptr<Timers::Node> t = zge::ptr_to(leftmost(e->value.root.get())); t; step(&t)) {
            Timer& timer = t->value;
            timer.left = float(x87(timer.left) - seconds);
            if (!(timer.left <= 0)) continue;
            const port::Temporary<ElementEvent> rung;
            rung->code = ElementEvent::Timer;
            rung->bytes = 0x10;
            rung->timer = {t->key, float(x87(timer.period) - timer.left)};
            port::virtual_call<void>(guest::ptr(e->key), Element::Send, &*rung);
            timer.left = timer.period;
        }
}
} // namespace xmn::sidecar
