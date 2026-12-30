#pragma once
// What the rewritten part of the library still asks of the original one: its user interface, its runtime, and the log and the timers that
// are services of their own.
#include "sidecar/package.h"
#include "sidecar/ui.h"

namespace xmn::sidecar::original {
// ---- "CSidecarUI"
inline constexpr port::Original<Element*(UserInterface*, Element* in, uint32_t id, uint32_t detached)> create_element{"xmen", 0x734c00};
inline constexpr port::Original<ElementBehavior*(UserInterface*, uint32_t kind, const uint8_t* entry, uint8_t* block)> create_behavior{"xmen", 0x735240};
inline constexpr port::Original<void(UserInterface*, Element*, ElementEvent*)> post_event{"xmen", 0x735500};
inline constexpr port::Original<void(UserInterface*, Element*)> discard_element{"xmen", 0x7356f0};

// ---- services: made when they are asked for the first time
struct Service {
    addr get, make, set;
    void* operator()() const {
        const auto plain = [](addr at) { return port::Original<addr()>{"xmen", at, port::Convention::Cdecl}(); };
        if (!plain(get)) port::Original<void(addr)>{"xmen", set, port::Convention::Cdecl}(plain(make));
        return guest::ptr(plain(get));
    }
};
inline constexpr Service kRuntime{0x72efc0, 0x72efe0, 0x72efd0}, kLog{0x730760, 0x730a40, 0x730770}, kProfiler{0x733910, 0x734400, 0x733920};

// ---- "CSidecarRuntime": resources of a kind of their own
inline constexpr port::Original<int32_t(void* runtime, Resource*)> register_resource{"xmen", 0x72f310};
inline constexpr port::Original<void(void* runtime, Resource*)> unregister_resource{"xmen", 0x72f3b0};

// "IOutputLog": its functions take the object as their first argument and remove nothing from the stack
enum LogFunction : uint32_t { Warning = 1, Error = 2 };
template <class... A> void log_message(LogFunction f, const char* format, A... args) {
    void* const log = kLog();
    const addr function = guest::ref<addr>(guest::ref<addr>(guest::to_guest(log)) + f * 4);
    port::Original<void(void*, const char*, A...)>::call(function, port::Convention::Cdecl, log, format, args...);
}

// "IProfileManager": named timers and counters. The handle of a running timer is the caller's.
enum ProfilerFunction : uint32_t { StartTimer = 0, PauseTimer = 1, ResumeTimer = 2, StopTimer = 3, Count = 5 };
class Timer {
    port::Temporary<uint32_t> handle_;
    void tell(ProfilerFunction f) { port::virtual_call<void>(kProfiler(), f, &*handle_); }
public:
    void start(addr name) { port::virtual_call<void>(kProfiler(), StartTimer, guest::ptr<const char>(name), &*handle_); }
    void pause() { tell(PauseTimer); }
    void resume() { tell(ResumeTimer); }
    void stop() { port::virtual_call<void>(kProfiler(), StopTimer, *handle_); }
};
inline void count(addr name, int32_t by) { port::virtual_call<void>(kProfiler(), Count, guest::ptr<const char>(name), by); }
} // namespace xmn::sidecar::original
