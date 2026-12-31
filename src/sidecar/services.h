#pragma once
// The services of the library that are made when they are first asked for: its output log, its profiler and its input manager
// ("IOutputLog", "IProfileManager", "IInputManager"). Each is a singleton that the library destroys when it ends.
#include "sidecar/containers.h"

namespace xmn::sidecar {
// ---- "COutputLog": hands each message, formatted, to its listeners. Listeners have a function for each of the three kinds.
struct Log {
    enum Function : uint32_t { Print = 0, Warning = 1, Error = 2, AddListener = 3, RemoveListener = 4 };
    static constexpr addr kTable = 0x7f620c, kInterfaceTable = 0x7f61f4, kListenersTable = 0x7f6208;
    addr table;
    Set<addr> listeners;

    void destruct();
    // The values follow `format` on the caller's stack, which is where `values` points.
    void write(Function kind, const char* format, addr values);
    int32_t add_listener(addr listener);                    // 0 if it is one already
    int32_t remove_listener(addr listener);                 // 0 if it is none
};
static_assert(sizeof(Log) == 0xc);
inline Ptr<Log>& log_instance() { return guest::ref<Ptr<Log>>(0x9b17c4); }
Log* log_service();
Log* make_log();
void delete_log(Log*);
// A message as a caller of the library sends it: through the table, with the values on the stack.
template <class... A> void log_message(Log::Function kind, const char* format, A... args) {
    Log* const log = log_service();
    const addr function = guest::ref<addr>(log->table + kind * 4);
    port::Original<void(Log*, const char*, A...)>::call(function, port::Convention::Cdecl, log, format, args...);
}

// ---- "CProfileManager": named timers and counters for the developers of the library. It is made switched off, and nothing in the program
// switches it on, so that its functions only answer 1. It is still made, registered with the runtime and destroyed like any service.
struct Profiler {
    enum Function : uint32_t { Start = 0, Pause = 1, Resume = 2, Stop = 3, Count = 5 };
    static constexpr addr kTable = 0x7f6868, kTickingTable = 0x7f6864, kCountersTable = 0x7f685c, kTimersTable = 0x7f6860, kDeadTable = 0x7f6830, kInterfaceTable = 0x7f6858;
    addr table, ticking_table;
    Map<uint32_t, uint32_t> counters, timers;               // by the sum of a name; always empty
    uint8_t is_on, unused_19[3];                            // never read here

    Profiler* construct();
    void destruct();
};
static_assert(sizeof(Profiler) == 0x1c);
inline Ptr<Profiler>& profiler_instance() { return guest::ref<Ptr<Profiler>>(0x9b47d8); }
Profiler* profiler();
Profiler* make_profiler();
void delete_profiler(Profiler*);

// ---- "CInputManager": what each player's buttons and axes read, by their numbers. The program writes them; changes are told to every
// picture at the next tick of the runtime.
struct InputAxis { float now, step; };                      // step: how far `now` moved since it was told
struct InputPlayer {
    enum Function : uint32_t { Set = 0 };
    static constexpr addr kTable = 0x7f6d68, kReadingTable = 0x7f6d60, kTickingTable = 0x7f6d5c, kAxesTable = 0x7f6d58, kDeadReadingTable = 0x7f5f18, kDeadTable = 0x7f6858;
    addr table, reading_table, ticking_table;
    uint32_t number;
    Map<uint32_t, InputAxis> axes;

    InputPlayer* construct(uint32_t of_player);
    void destruct();
    int32_t set(uint32_t axis, float value);
    void tell_changes();
};
static_assert(sizeof(InputPlayer) == 0x18);
struct InputManager {
    enum Function : uint32_t { AddPlayer = 0, RemovePlayer = 1, Player = 2 };
    static constexpr addr kTable = 0x7f6328, kInterfaceTable = 0x7f6314, kPlayersTable = 0x7f6324;
    addr table;
    Map<uint32_t, Ptr<InputPlayer>> players;

    void destruct();
    int32_t add_player(uint32_t number);                    // 0 if there is one with the number
    InputPlayer* player(uint32_t number) const;
    int32_t remove_player(uint32_t number);                 // 0 if there is none
};
static_assert(sizeof(InputManager) == 0xc);
inline Ptr<InputManager>& input_manager_instance() { return guest::ref<Ptr<InputManager>>(0x9b47cc); }
InputManager* input_manager();
InputManager* make_input_manager();
void delete_input_manager(InputManager*);
} // namespace xmn::sidecar
