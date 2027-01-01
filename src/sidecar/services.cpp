#include "image/start.h"
#include "sidecar/services.h"
#include "sidecar/element.h"
#include "sidecar/package.h"
#include "sidecar/runtime.h"
#include "zge/math.h"
#include "core/c_library.h"

namespace xmn::sidecar {
namespace {
constexpr Place kNewLog{0x7f61d4, 0x17}, kOldLog{0x7f61e4, 0x17}, kNewProfiler{0x7f6650, 0x19}, kOldProfiler{0x7f6668, 0x19}, kNewInput{0x7f62b0, 0x17}, kOldInput{0x7f62c4, 0x17},
    kNewPlayer{0x7f62ec, 0x28}, kOldPlayerAtEnd{0x7f62d8, 0x1e};
constexpr addr kDestroyLog = 0x730a00, kDestroyProfiler = 0x7343c0, kDestroyInput = 0x7320f0;
inline constexpr addr kInputSource = 0x7f6300;                                           // a source path of the original: only told to the memory manager
constexpr addr kMessages[] = {0x9b17c8, 0x9b27c8, 0x9b37c8}; // a room for each kind
constexpr uint32_t kMessageBytes = 0x1000;
} // namespace

// ---- the log ----------------------------------------------------------------------------------------------------------------------------------
Log* make_log() {
    auto* const log = static_cast<Log*>(take(sizeof(Log), kNewLog));
    if (log) {
        log->table = Log::kTable;
        log->listeners = {Log::kListenersTable, {}};
    }
    register_singleton(log, kDestroyLog);
    return log;
}
Log* log_service() {
    if (!log_instance()) log_instance() = zge::ptr_to(make_log());
    return log_instance().get();
}
void Log::destruct() {
    table = kTable;
    listeners.table = kListenersTable;
    if (listeners.root) release_subtree(listeners.root.get());
    listeners.root = {};
    table = kInterfaceTable;
}
void delete_log(Log* log) {
    log_instance() = {};
    log->destruct();
    release(log, kOldLog);
}
void Log::write(Function kind, const char* format, addr values) {
    if (!listeners.root) return;
    char* const message = guest::ptr<char>(kMessages[kind]);
    c_library::format(message, kMessageBytes, format, guest::ptr<const uint32_t>(values));
    for (Ptr<Set<addr>::Node> n = zge::ptr_to(leftmost(listeners.root.get())); n; step(&n)) port::virtual_call<void>(guest::ptr(n->key), kind, static_cast<const char*>(message));
}
int32_t Log::add_listener(addr listener) {
    if (listeners.find(listener)) return 0;
    insert_key(&listeners, &listener);
    return 1;
}
int32_t Log::remove_listener(addr listener) {
    auto* const n = listeners.find(listener);
    if (!n) return 0;
    const Ptr<Set<addr>::Node> at = zge::ptr_to(n);
    erase_node(&listeners.root, &at);
    return 1;
}

// ---- the profiler -----------------------------------------------------------------------------------------------------------------------------
Profiler* Profiler::construct() {
    table = kTable;
    ticking_table = kTickingTable;
    counters = {kCountersTable, {}};
    timers = {kTimersTable, {}};
    is_on = 0;
    runtime()->ticker.add_listener(guest::to_guest(&ticking_table));
    return this;
}
void Profiler::destruct() {
    table = kTable;
    ticking_table = kTickingTable;
    runtime()->ticker.remove_listener(guest::to_guest(&ticking_table));
    for (auto* const map : {&timers, &counters}) {
        map->table = map == &timers ? kTimersTable : kCountersTable;
        if (map->root) release_subtree(map->root.get());
        map->root = {};
    }
    ticking_table = kInterfaceTable;
    table = kDeadTable;
}
Profiler* make_profiler() {
    auto* const made = static_cast<Profiler*>(take(sizeof(Profiler), kNewProfiler));
    Profiler* const p = made ? made->construct() : nullptr;
    register_singleton(p, kDestroyProfiler);
    return p;
}
Profiler* profiler() {
    if (!profiler_instance()) profiler_instance() = zge::ptr_to(make_profiler());
    return profiler_instance().get();
}
void delete_profiler(Profiler* p) {
    profiler_instance() = {};
    p->destruct();
    release(p, kOldProfiler);
}

// ---- input ------------------------------------------------------------------------------------------------------------------------------------
InputPlayer* InputPlayer::construct(uint32_t of_player) {
    table = kTable;
    reading_table = kReadingTable;
    ticking_table = kTickingTable;
    number = of_player;
    axes = {kAxesTable, {}};
    runtime()->ticker.add_listener(guest::to_guest(&ticking_table));
    return this;
}
void InputPlayer::destruct() {
    table = kTable;
    reading_table = kReadingTable;
    ticking_table = kTickingTable;
    runtime()->ticker.remove_listener(guest::to_guest(&ticking_table));
    axes.table = kAxesTable;
    if (axes.root) release_subtree(axes.root.get());
    axes.root = {};
    ticking_table = kDeadTable;
    reading_table = kDeadReadingTable;
    table = kDeadTable;
}
int32_t InputPlayer::set(uint32_t axis, float value) {
    InputAxis* const a = entry_of(&axes, axis);
    a->step = float(zge::x87(value) - zge::x87(a->now));
    a->now = value;
    return 1;
}
void InputPlayer::tell_changes() {
    for (Ptr<decltype(axes)::Node> n = zge::ptr_to(leftmost(axes.root.get())); n; step(&n)) {
        if (n->value.step == 0) continue;
        const port::Temporary<ElementEvent> event;
        event->code = ElementEvent::AxisMoved;
        event->bytes = 0x18;
        event->axis = {number, n->key, n->value.now, n->value.step};
        runtime()->tell_pictures(&*event);
        n->value.step = 0;
    }
}

InputManager* make_input_manager() {
    auto* const m = static_cast<InputManager*>(take(sizeof(InputManager), kNewInput));
    if (m) {
        m->table = InputManager::kTable;
        m->players = {InputManager::kPlayersTable, {}};
    }
    register_singleton(m, kDestroyInput);
    return m;
}
InputManager* input_manager() {
    if (!input_manager_instance()) input_manager_instance() = zge::ptr_to(make_input_manager());
    return input_manager_instance().get();
}
void InputManager::destruct() {
    table = kTable;
    for (Ptr<decltype(players)::Node> n = zge::ptr_to(leftmost(players.root.get())); n; step(&n)) {
        InputPlayer* const p = n->value.get();
        p->destruct();                                      // as in the original also for an entry without one
        release(n->value.get(), kOldPlayerAtEnd);
    }
    players.table = kPlayersTable;
    if (players.root) release_subtree(players.root.get());
    players.root = {};
    table = kInterfaceTable;
}
void delete_input_manager(InputManager* m) {
    input_manager_instance() = {};
    m->destruct();
    release(m, kOldInput);
}
int32_t InputManager::add_player(uint32_t number) {
    if (players.find(number)) return 0;
    auto* const made = static_cast<InputPlayer*>(take(sizeof(InputPlayer), kNewPlayer));
    InputPlayer* const p = made ? made->construct(number) : nullptr;
    *entry_of(&players, number) = zge::ptr_to(p);
    return 1;
}
InputPlayer* InputManager::player(uint32_t number) const {
    auto* const n = players.find(number);
    return n ? n->value.get() : nullptr;
}

int32_t InputManager::remove_player(uint32_t number) {
    Ptr<decltype(players)::Node> n = zge::ptr_to(players.find(number));
    if (!n) return 0;
    InputPlayer* const p = n->value.get();
    p->destruct();
    release(p, {kInputSource, 0x36});
    erase_node(&players.root, &n);
    return 1;
}
} // namespace xmn::sidecar
