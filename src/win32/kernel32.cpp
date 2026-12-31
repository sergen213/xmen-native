#include "win32/internal.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <ctime>
#include <linux/futex.h>
#include <map>
#include <mutex>
#include <strings.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <thread>
#include <unistd.h>
#include <chrono>
#include <condition_variable>
#include <utility>
#include <vector>

namespace xmn::win32 {
Options g_options;
Host* g_host = nullptr;

namespace {
int64_t monotonic_ns() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1'000'000'000LL + t.tv_nsec; }
// Guest time = base + (real - since) * speed, or only what advance_clock() adds.
std::mutex g_clock_mutex;
int64_t g_clock_base = 1'000'000'000LL, g_clock_since = monotonic_ns();
double g_clock_speed = 1;
bool g_clock_manual = false;

// ---- process and environment --------------------------------------------------------------------------
uint32_t GetVersion() { return 0x0a280105; }                    // Windows XP
uint32_t GetVersionExA(uint32_t* v) {
    v[1] = 5; v[2] = 1; v[3] = 2600; v[4] = 2;
    std::strcpy(ptr<char>(to_guest(v + 5)), "Service Pack 2");
    if (v[0] >= 156) { v[37] = 2; v[38] = 0x00010100; }         // OSVERSIONINFOEX: SP 2.0, workstation
    return 1;
}
addr GetCommandLineA() { static const addr a = guest::strdup(std::format("\"{}\\{}\"", kGuestDir, kExeName)); return a; }
void GetStartupInfoA(uint32_t* s) { std::memset(s, 0, 68); s[0] = 68; }
uint32_t GetModuleHandleA(const char* name) {
    if (!name) return find_module("")->base;
    if (const Module* m = find_module(name)) return m->base;
    if (!has_module(name)) { set_last_error(126); return 0; }
    // System modules have no image; the handle only needs to be stable and to work with GetProcAddress.
    static std::mutex mutex;
    static std::map<std::string, addr, std::less<>> fake;
    std::lock_guard l(mutex);
    auto [it, fresh] = fake.try_emplace(name, 0);
    if (fresh) it->second = guest::strdup(name);
    return it->second;
}
uint32_t LoadLibraryA(const char* path) { // system modules are asked for with the path of the system folder
    std::string_view name(path);
    if (const auto cut = name.find_last_of("\\/"); cut != name.npos) name.remove_prefix(cut + 1);
    const uint32_t h = GetModuleHandleA(std::string(name).c_str());
    if (!h) log::debug(Cat::Compat, "LoadLibrary: {} is not available", path);
    return h;
}
uint32_t FreeLibrary(uint32_t) { return 1; }
uint32_t GetProcAddress(uint32_t module, const char* name) {
    const uint32_t key = to_guest(name);
    if (const Module* m = module_at(module)) return key < 0x10000 ? module_export(*m, "", key) : module_export(*m, name);
    const addr f = key < 0x10000 ? find_export(ptr<char>(module), "#" + std::to_string(key)) : find_export(ptr<char>(module), name);
    if (!f) set_last_error(127);
    return f;
}
uint32_t GetModuleFileNameA(uint32_t module, char* out, uint32_t size) {
    const Module* m = module ? module_at(module) : nullptr;
    const std::string s = std::format("{}\\{}", kGuestDir, m && m != find_module("") ? m->path.filename().string() : kExeName);
    if (!size) return 0;
    const uint32_t n = std::min<uint32_t>(uint32_t(s.size()), size - 1);
    std::memcpy(out, s.data(), n); out[n] = 0;
    return n;
}
addr GetEnvironmentStrings() { return alloc(4); }
addr GetEnvironmentStringsW() { return alloc(4); }
uint32_t FreeEnvironmentStringsA(uint32_t a) { guest::free(a); return 1; }
uint32_t FreeEnvironmentStringsW(uint32_t a) { guest::free(a); return 1; }
addr GetCommandLineW() { return 0; }
uint32_t GetEnvironmentVariableA(const char*, char* out, uint32_t n) { if (n) out[0] = 0; set_last_error(203); return 0; }
uint32_t SetEnvironmentVariableA(const char*, const char*) { return 1; }
uint32_t GetCurrentProcess() { return 0xffffffff; }
uint32_t GetCurrentThread() { return 0xfffffffe; }
uint32_t GetCurrentProcessId() { return uint32_t(getpid()); }
uint32_t GetCurrentThreadId() { return current_thread_id(); }
void ExitProcess(uint32_t code) { request_exit(code); exit_thread(code); }
uint32_t TerminateProcess(uint32_t, uint32_t code) { ExitProcess(code); return 1; }
uint32_t GetLastError() { return last_error(); }
void SetLastError(uint32_t e) { set_last_error(e); }
uint32_t SetErrorMode(uint32_t) { return 0; }
uint32_t SetUnhandledExceptionFilter(uint32_t) { return 0; }
uint32_t UnhandledExceptionFilter(uint32_t) { return 1; }
uint32_t IsBadCodePtr(uint32_t p) { return p < 0x10000 || p >= 0x7fff0000; }
uint32_t IsBadReadPtr(uint32_t p, uint32_t n) { return n && (p < 0x10000 || p >= 0x7fff0000 || n > 0x7fff0000 - p); }
uint32_t IsBadWritePtr(uint32_t p, uint32_t n) { return IsBadReadPtr(p, n); }
void DebugBreak() { log::warn(Cat::Compat, "DebugBreak from {}", describe(caller_address())); }
struct SystemInfo { uint16_t arch, reserved; uint32_t page, low, high, mask, count, type, granularity; uint16_t level, revision; };
void GetSystemInfo(SystemInfo* s) { *s = {0, 0, 4096, 0x10000, 0x7ffeffff, 1, 1, 586, 0x10000, 15, 0x0401}; } // one processor: the game's own worker threads stay in lock step
void GlobalMemoryStatus(uint32_t* m) {
    // Fixed plausible values: the original treats sizes as signed 32-bit numbers.
    constexpr uint32_t MiB = 1u << 20;
    const uint32_t v[8] = {32, 25, 512 * MiB, 384 * MiB, 1024 * MiB, 896 * MiB, 0x7ffe0000, 0x70000000};
    std::memcpy(m, v, sizeof v);
}
uint32_t IsProcessorFeaturePresent(uint32_t f) { return f == 2 /* CMPXCHG8B */ || f == 3 /* MMX */ || f == 6 /* SSE */ || f == 8 /* RDTSC */ || f == 10 /* SSE2 */; }

// ---- memory ---------------------------------------------------------------------------------------------
uint32_t HeapCreate(uint32_t, uint32_t, uint32_t) { return 0x00a70000; }
uint32_t HeapDestroy(uint32_t) { return 1; }
addr HeapAlloc(uint32_t, uint32_t flags, uint32_t n) { return alloc(n, flags & 8); }
addr HeapReAlloc(uint32_t, uint32_t flags, addr p, uint32_t n) {
    if (flags & 0x10) { const size_t have = alloc_size(p); if (have == size_t(-1) || n > have) return 0; }
    return guest::realloc(p, n, flags & 8);
}
uint32_t HeapFree(uint32_t, uint32_t, addr p) { guest::free(p); return 1; }
uint32_t HeapSize(uint32_t, uint32_t, addr p) { return uint32_t(alloc_size(p)); }
uint32_t GetProcessHeap() { return 0x00140000; }
uint32_t HeapValidate(uint32_t, uint32_t, uint32_t) { return 1; }
uint32_t HeapCompact(uint32_t, uint32_t) { return 0x100000; }
std::mutex g_regions_mutex;
std::map<addr, uint32_t> g_regions;                           // reservations made by VirtualAlloc
addr VirtualAlloc(addr where, uint32_t n, uint32_t type, uint32_t protect) {
    std::lock_guard l(g_regions_mutex);
    if (where && !(type & 0x2000)) {                            // commit inside a reservation: already usable
        auto it = g_regions.upper_bound(where);
        if (it != g_regions.begin() && where < std::prev(it)->first + std::prev(it)->second) return where;
    }
    const addr a = alloc_pages(n, protect & 0xf0, where & ~0xffffu);
    if (a) g_regions[a] = (n + 0xffff) & ~0xffffu;
    else { log::warn(Cat::Compat, "VirtualAlloc of {} KiB at {:#x} failed", n / 1024, where); set_last_error(8); }
    return a;
}
uint32_t VirtualFree(addr p, uint32_t n, uint32_t type) {
    std::lock_guard l(g_regions_mutex);
    if (type & 0x4000) { madvise(ptr(p & ~0xfffu), n, MADV_DONTNEED); return 1; } // decommit: zero when committed again
    const auto it = g_regions.find(p);
    if (it == g_regions.end()) { set_last_error(487); return 0; }
    free_pages(p, it->second);
    g_regions.erase(it);
    return 1;
}
uint32_t VirtualProtect(addr p, uint32_t n, uint32_t protect, uint32_t* old) {
    if (old) *old = 4;
    // NOLINTNEXTLINE(clang-analyzer-security.MmapWriteExec): the guest writes to pages that it has made executable
    if (protect & 0xf0) mprotect(ptr(p & ~0xfffu), ((p & 0xfff) + n + 0xfff) & ~0xfffu, PROT_READ | PROT_WRITE | PROT_EXEC);
    return 1;
}
uint32_t VirtualQuery(addr p, uint32_t* m, uint32_t n) {
    if (n < 28) return 0;
    const Module* module = module_at(p);
    addr base = module ? module->base : p & ~0xffffu;
    uint32_t size = module ? module->size : 0x10000;
    { std::lock_guard l(g_regions_mutex); auto it = g_regions.upper_bound(p); if (it != g_regions.begin() && p < std::prev(it)->first + std::prev(it)->second) { base = std::prev(it)->first; size = std::prev(it)->second; } }
    const addr page = p & ~0xfffu;
    const uint32_t v[7] = {page, base, 4, base + size - page, 0x1000, 4, module ? 0x1000000u : 0x20000u};
    std::memcpy(m, v, 28);
    return 28;
}
addr LocalAlloc(uint32_t flags, uint32_t n) { return alloc(n, flags & 0x40); }
uint32_t LocalFree(addr p) { guest::free(p); return 0; }

// ---- threads and synchronisation -----------------------------------------------------------------------
// With a manual clock the game's own threads take turns with its main thread: a thread that sleeps goes on when the main thread has
// moved the time that far (a step, or a Sleep or wait of its own), and the main thread waits until it sleeps again or has ended.
// Otherwise a run would depend on how far the sound and save threads get in real time.
class Turns {
public:
    uint32_t create(addr entry, addr param, uint32_t stack, bool suspended, uint32_t* id) {
        std::unique_lock l(mutex_);
        uint32_t own = 0;
        const uint32_t h = create_thread(entry, param, stack, suspended, &own);
        if (id) *id = own;
        if (!h) return h;
        const auto it = workers_.try_emplace(own, h, entry, suspended).first;
        if (!suspended) settle(l, it);
        return h;
    }
    bool is_worker() { std::lock_guard l(mutex_); return workers_.contains(current_thread_id()); }
    void sleep(uint32_t ms) {
        std::unique_lock l(mutex_);
        Worker& w = workers_.at(current_thread_id());
        rest(l, w, time_ + int64_t(std::max(ms, 1u)) * 1'000'000);
    }
    void idle(bool on) {
        std::lock_guard l(mutex_);
        Worker& w = workers_.at(current_thread_id());
        w.due = kNever;
        w.idle = on;
        changed_.notify_all();
    }
    void advance(int64_t ns) {
        std::unique_lock l(mutex_);
        const int64_t end = time_ + ns;
        for (;;) {
            auto next = workers_.end();
            for (auto it = workers_.begin(); it != workers_.end();) {
                if (it->second.object->signaled()) { it = workers_.erase(it); continue; }
                if (it->second.idle && it->second.due <= end && (next == workers_.end() || it->second.due < next->second.due)) next = it;
                ++it;
            }
            if (next == workers_.end()) break;
            time_ = std::max(time_, next->second.due);
            next->second.idle = false;
            changed_.notify_all();
            settle(l, next);
        }
        time_ = end;
    }
    void end_terminated() {
        std::unique_lock l(mutex_);
        for (auto it = workers_.begin(); it != workers_.end(); ++it) {
            if (!it->second.object->terminated || it->second.due == kNever) continue;
            it->second.idle = false;
            changed_.notify_all();
            settle(l, it);
        }
    }
private:
    static constexpr int64_t kNever = INT64_MAX;
    struct Worker {
        Worker(uint32_t h, addr e, bool suspended) : object(handles().as<ThreadObject>(h)), entry(e), idle(suspended) {}
        decltype(handles().as<ThreadObject>(0)) object; addr entry; int64_t due = kNever; bool idle;
    };
    using Workers = std::map<uint32_t, Worker>;
    void rest(std::unique_lock<std::mutex>& l, Worker& w, int64_t due) {
        w.due = due; w.idle = true;
        changed_.notify_all();
        while (w.idle && !has_exited() && !w.object->terminated) changed_.wait_for(l, std::chrono::milliseconds(20));
        w.idle = false;
    }
    void settle(std::unique_lock<std::mutex>& l, Workers::iterator it) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(60); // a busy machine is no reason to go on without it
        while (!it->second.idle && !it->second.object->signaled() && !has_exited()) {
            changed_.wait_for(l, std::chrono::microseconds(200));
            if (std::chrono::steady_clock::now() > end) { log::warn(Cat::Compat, "the thread at {:#x} does not come to rest; this run may not repeat", it->second.entry); return; }
        }
    }
    std::mutex mutex_;
    std::condition_variable changed_;
    Workers workers_;
    int64_t time_ = 0;
};
Turns& turns() { static Turns& t = *new Turns; return t; }

uint32_t CreateThread(uint32_t, uint32_t stack, addr entry, addr param, uint32_t flags, uint32_t* id) {
    log::debug(Cat::Compat, "thread at {} from {}", describe(entry), describe(caller_address()));
    if (g_clock_manual) return turns().create(entry, param, stack ? stack : 0x100000, flags & 4, id);
    return create_thread(entry, param, stack ? stack : 0x100000, flags & 4, id);
}
uint32_t ResumeThread(uint32_t h) { auto t = handles().as<ThreadObject>(h); return t ? t->resume() : ~0u; }
void ExitThread(uint32_t code) { exit_thread(code); }
uint32_t CloseHandle(uint32_t h) { if (handles().close(h)) return 1; set_last_error(6); return 0; }
thread_local std::vector<std::array<uint32_t, 4>> t_apcs;
bool run_apcs() {
    if (t_apcs.empty()) return false;
    for (const auto& [routine, a, b, c] : std::exchange(t_apcs, {})) call(routine, {a, b, c});
    return true;
}
// Guest milliseconds to real ones, for waits with a time limit.
uint32_t real_ms(uint32_t ms) { return ms == ~0u || g_clock_speed == 1 ? ms : uint32_t(double(ms) / g_clock_speed); }
uint32_t SleepEx(uint32_t ms, uint32_t alertable) {
    check_terminated();
    if (alertable && run_apcs()) return 0xc0;
    if (g_clock_manual) {
        if (turns().is_worker()) { turns().sleep(ms); check_terminated(); }
        else turns().advance(int64_t(std::max(ms, 1u)) * 1'000'000); // a loop of Sleep(0) must get past the sleep of the thread it waits for
        return 0;
    }
    ms = real_ms(ms);
    if (!ms) { sched_yield(); return 0; }
    if (ms > 50) { const std::array<uint32_t, 0> none{}; wait_objects(none, false, ms); return 0; } // interruptible at exit
    timespec t{time_t(ms / 1000), long(ms % 1000) * 1'000'000};
    clock_nanosleep(CLOCK_MONOTONIC, 0, &t, nullptr);
    return 0;
}
void Sleep(uint32_t ms) { SleepEx(ms, 0); }
uint32_t CreateSemaphoreA(uint32_t, int32_t initial, int32_t most, const char*) {
    if (initial < 0 || most <= 0 || initial > most) { set_last_error(87); return 0; }
    set_last_error(0);
    return handles().add(new SemaphoreObject(initial, most));
}
uint32_t ReleaseSemaphore(uint32_t h, int32_t n, int32_t* previous) {
    auto s = handles().as<SemaphoreObject>(h);
    if (!s) { set_last_error(6); return 0; }
    if (!s->put(n, previous)) { set_last_error(298); return 0; }
    return 1;
}
uint32_t DuplicateHandle(uint32_t, uint32_t from, uint32_t, uint32_t* to, uint32_t, uint32_t, uint32_t options) {
    if (from == 0xfffffffe) { *to = open_current_thread(); return *to != 0; }
    Object* o = handles().get(from);
    if (!o) { set_last_error(6); return 0; }
    if (to) *to = handles().add(o); else o->release();
    if (options & 1) handles().close(from);
    return 1;
}
struct ThreadRef { // a real handle or the pseudo handle of the calling thread
    uint32_t handle, own = 0;
    explicit ThreadRef(uint32_t h) : handle(h) { if (h == 0xfffffffe) handle = own = open_current_thread(); }
    ~ThreadRef() { if (own) handles().close(own); }
};
uint32_t SetThreadPriority(uint32_t h, int32_t p) { const ThreadRef r(h); auto t = handles().as<ThreadObject>(r.handle); if (!t) { set_last_error(6); return 0; } t->priority = p; return 1; }
int32_t GetThreadPriority(uint32_t h) { const ThreadRef r(h); auto t = handles().as<ThreadObject>(r.handle); if (!t) { set_last_error(6); return 0x7fffffff; } return t->priority; }
std::mutex g_event_mutex;
std::map<std::string, EventObject*, std::less<>> g_named_events; // kept for the process lifetime
uint32_t CreateEventA(uint32_t, uint32_t manual, uint32_t initial, const char* name) {
    set_last_error(0);
    if (!name) return handles().add(new EventObject(manual, initial));
    std::lock_guard l(g_event_mutex);
    auto [it, fresh] = g_named_events.try_emplace(name, nullptr);
    if (fresh) it->second = new EventObject(manual, initial);
    else set_last_error(183);
    it->second->retain();
    return handles().add(it->second);
}
uint32_t CreateMutexA(uint32_t, uint32_t owned, const char* name) { // one process, so a new name never exists already
    set_last_error(0);
    log::debug(Cat::Compat, "mutex {}", name ? name : "");
    return handles().add(new MutexObject(owned ? current_thread_id() : 0));
}
uint32_t ReleaseMutex(uint32_t h) { auto m = handles().as<MutexObject>(h); return m && m->unlock(current_thread_id()); }
// The thread ends at its next Sleep or wait instead of anywhere: the original dies when it is stopped while it holds a lock
// (the game stops its sound thread this way at every level change).
uint32_t TerminateThread(uint32_t h, uint32_t) {
    const ThreadRef r(h);
    auto t = handles().as<ThreadObject>(r.handle);
    if (!t) { set_last_error(6); return 0; }
    log::debug(Cat::Compat, "TerminateThread of thread {:#x} from {}", t->id, describe(caller_address()));
    t->terminated = true;
    wake_all_waiters();
    if (g_clock_manual) turns().end_terminated();
    return 1;
}
uint32_t SetEvent(uint32_t h) { auto e = handles().as<EventObject>(h); if (!e) return 0; e->set(); return 1; }
uint32_t ResetEvent(uint32_t h) { auto e = handles().as<EventObject>(h); if (!e) return 0; e->reset(); return 1; }
uint32_t wait_in_turn(std::span<const uint32_t> hs, bool all, uint32_t ms) {
    if (turns().is_worker()) { turns().idle(true); const uint32_t r = wait_objects(hs, all, ms); turns().idle(false); return r; }
    for (uint32_t waited = 0;; ++waited) {
        const uint32_t r = wait_objects(hs, all, waited < 2000 ? 0 : 1); // after two seconds of their time also give real time
        if (r != 258 || waited >= ms || has_exited()) return r;
        turns().advance(1'000'000);
    }
}
uint32_t WaitForSingleObjectEx(uint32_t h, uint32_t ms, uint32_t alertable) {
    check_terminated();
    if (alertable && run_apcs()) return 0xc0;
    uint32_t result;
    { const ThreadRef r(h); result = g_clock_manual ? wait_in_turn({&r.handle, 1}, false, ms) : wait_objects({&r.handle, 1}, false, real_ms(ms)); }
    check_terminated();
    return result;
}
uint32_t WaitForSingleObject(uint32_t h, uint32_t ms) { return WaitForSingleObjectEx(h, ms, 0); }
uint32_t WaitForMultipleObjects(uint32_t n, const uint32_t* h, uint32_t all, uint32_t ms) { return g_clock_manual ? wait_in_turn({h, n}, all, ms) : wait_objects({h, n}, all, real_ms(ms)); }

// A fair ticket lock. Windows 2000 handed critical sections over in arrival order; with an unfair lock the drawing
// thread re-acquires the menu lock for whole frames and starves the window thread, which delays mouse input.
struct CriticalSection { uint32_t debug, reserved, recursion, owner, next, serving; };
static_assert(sizeof(CriticalSection) == 24);
void wake_critical_section(CriticalSection* c) { syscall(SYS_futex, &c->serving, FUTEX_WAKE_PRIVATE, 1 << 30, nullptr, nullptr, 0); }
void InitializeCriticalSection(CriticalSection* c) { *c = {}; }
void DeleteCriticalSection(CriticalSection* c) { *c = {}; }
void EnterCriticalSection(CriticalSection* c) {
    const uint32_t me = current_thread_id();
    if (std::atomic_ref(c->owner).load(std::memory_order_relaxed) == me) { ++c->recursion; return; }
    const uint32_t ticket = std::atomic_ref(c->next).fetch_add(1);
    for (uint32_t s; (s = std::atomic_ref(c->serving).load(std::memory_order_acquire)) != ticket;)
        syscall(SYS_futex, &c->serving, FUTEX_WAIT_PRIVATE, s, nullptr, nullptr, 0);
    std::atomic_ref(c->owner).store(me, std::memory_order_relaxed);
    c->recursion = 1;
}
void LeaveCriticalSection(CriticalSection* c) {
    if (std::atomic_ref(c->owner).load(std::memory_order_relaxed) != current_thread_id()) return;
    if (--c->recursion) return;
    std::atomic_ref(c->owner).store(0, std::memory_order_relaxed);
    const uint32_t now = std::atomic_ref(c->serving).fetch_add(1, std::memory_order_seq_cst) + 1;
    if (std::atomic_ref(c->next).load(std::memory_order_seq_cst) != now) wake_critical_section(c);
}
int32_t InterlockedIncrement(int32_t* v) { return std::atomic_ref(*v).fetch_add(1) + 1; }
int32_t InterlockedDecrement(int32_t* v) { return std::atomic_ref(*v).fetch_sub(1) - 1; }
int32_t InterlockedExchange(int32_t* v, int32_t n) { return std::atomic_ref(*v).exchange(n); }
int32_t InterlockedCompareExchange(int32_t* v, int32_t n, int32_t expected) { std::atomic_ref(*v).compare_exchange_strong(expected, n); return expected; }

std::mutex g_tls_mutex;
uint32_t g_tls_next = 0;
// The slots are where Windows keeps them, in the thread's TEB, so that fast32.S can reach them.
uint32_t& tls_slot(uint32_t i) { return ref<uint32_t>(current_teb() + 0xe10 + i * 4); }
uint32_t TlsAlloc() { std::lock_guard l(g_tls_mutex); return g_tls_next < 64 ? g_tls_next++ : ~0u; }
uint32_t TlsGetValue(uint32_t i) { set_last_error(0); return i < 64 ? tls_slot(i) : 0; }
uint32_t TlsSetValue(uint32_t i, uint32_t v) { if (i >= 64) return 0; tls_slot(i) = v; return 1; }
uint32_t TlsFree(uint32_t) { return 1; }

// ---- time ------------------------------------------------------------------------------------------------
constexpr int64_t kFrequency = 3'579'545; // the ACPI timer every contemporary machine reported
uint32_t QueryPerformanceFrequency(int64_t* f) { *f = kFrequency; return 1; }
uint32_t QueryPerformanceCounter(int64_t* c) {
    const int64_t ns = clock_ns();
    *c = ns / 1'000'000'000 * kFrequency + ns % 1'000'000'000 * kFrequency / 1'000'000'000;
    return 1;
}
uint32_t GetTickCount() { return now_ms(); }
struct SystemTime { uint16_t year, month, weekday, day, hour, minute, second, ms; };
void GetLocalTime(SystemTime* s) {
    timespec t; clock_gettime(CLOCK_REALTIME, &t);
    tm v; localtime_r(&t.tv_sec, &v);
    *s = {uint16_t(v.tm_year + 1900), uint16_t(v.tm_mon + 1), uint16_t(v.tm_wday), uint16_t(v.tm_mday), uint16_t(v.tm_hour), uint16_t(v.tm_min), uint16_t(v.tm_sec), uint16_t(t.tv_nsec / 1'000'000)};
}
void GetSystemTime(SystemTime* s) {
    timespec t; clock_gettime(CLOCK_REALTIME, &t);
    tm v; gmtime_r(&t.tv_sec, &v);
    *s = {uint16_t(v.tm_year + 1900), uint16_t(v.tm_mon + 1), uint16_t(v.tm_wday), uint16_t(v.tm_mday), uint16_t(v.tm_hour), uint16_t(v.tm_min), uint16_t(v.tm_sec), uint16_t(t.tv_nsec / 1'000'000)};
}
uint32_t SetSystemTime(const SystemTime*) { set_last_error(1314); return 0; }  // the game never gets to change the clock
uint32_t SetLocalTime(const SystemTime*) { set_last_error(1314); return 0; }
uint32_t GetTimeZoneInformation(uint8_t* z) {
    std::memset(z, 0, 172);
    const time_t now = time(nullptr);
    tm v; localtime_r(&now, &v);
    const int32_t bias = int32_t(-v.tm_gmtoff / 60);
    std::memcpy(z, &bias, 4);
    return 0;
}

// ---- resources -------------------------------------------------------------------------------------------
// Handles are the address of the 16-byte resource data entry.
uint32_t find_resource_dir(addr base, addr dir, const char* key) {
    const uint32_t named = ref<uint16_t>(dir + 12), ids = ref<uint16_t>(dir + 14);
    const uint32_t id = to_guest(key);
    for (uint32_t i = 0; i < named + ids; ++i) {
        const uint32_t name = ref<uint32_t>(dir + 16 + i * 8), child = ref<uint32_t>(dir + 20 + i * 8);
        bool match = !key;
        if (key && id < 0x10000) match = name == id;
        else if (key && (name >> 31)) {
            const addr s = base + (name & 0x7fffffff);
            const uint32_t n = ref<uint16_t>(s);
            match = std::strlen(key) == n;
            for (uint32_t k = 0; match && k < n; ++k) match = toupper(key[k]) == toupper(ref<uint16_t>(s + 2 + k * 2));
        }
        if (match) return child;
    }
    return 0;
}
uint32_t FindResourceA(uint32_t module, const char* name, const char* type) {
    const addr image = module ? module : find_module("")->base;
    const addr nt = image + ref<uint32_t>(image + 0x3c);
    const addr base = image + ref<uint32_t>(nt + 24 + 96 + 16);
    uint32_t at = find_resource_dir(base, base, type);
    if (at >> 31) at = find_resource_dir(base, base + (at & 0x7fffffff), name);
    if (at >> 31) at = find_resource_dir(base, base + (at & 0x7fffffff), nullptr);
    if (!at) { set_last_error(1814); return 0; }
    return base + at;
}
uint32_t LoadResource(uint32_t module, uint32_t res) { return res ? (module ? module : find_module("")->base) + ref<uint32_t>(res) : 0; }
uint32_t LockResource(uint32_t data) { return data; }
uint32_t SizeofResource(uint32_t, uint32_t res) { return res ? ref<uint32_t>(res + 4) : 0; }


// ---- movable memory: a handle is the block itself -------------------------------------------------------------
addr GlobalAlloc(uint32_t flags, uint32_t n) { return alloc(n, flags & 0x40); }
uint32_t GlobalFree(addr p) { guest::free(p); return 0; }
uint32_t GlobalSize(addr p) { return uint32_t(alloc_size(p)); }
uint32_t GlobalUnlock(addr) { return 0; }

int32_t lstrlenA(const char* s) { return s ? int32_t(std::strlen(s)) : 0; }
int32_t lstrcmpiA(const char* a, const char* b) { return strcasecmp(a, b); }
uint32_t GetDriveTypeA(const char*) { return 3; }
uint32_t GetLogicalDrives() { return 4; }
void OutputDebugStringA(const char* s) { log::debug(Cat::Compat, "debug output: {}", s); }
} // namespace

int64_t clock_ns() {
    std::lock_guard l(g_clock_mutex);
    return g_clock_manual ? g_clock_base : g_clock_base + int64_t(double(monotonic_ns() - g_clock_since) * g_clock_speed);
}
namespace {
void rebase_clock() { const int64_t now = clock_ns(); std::lock_guard l(g_clock_mutex); g_clock_base = now; g_clock_since = monotonic_ns(); }
} // namespace
void set_manual_clock(bool on) { rebase_clock(); std::lock_guard l(g_clock_mutex); g_clock_manual = on; }
void advance_clock(int64_t ns) { { std::lock_guard l(g_clock_mutex); g_clock_base += ns; } turns().advance(ns); }
void set_clock_speed(double speed) { rebase_clock(); std::lock_guard l(g_clock_mutex); g_clock_speed = speed; }
uint32_t now_ms() { return uint32_t(clock_ns() / 1'000'000); }
void queue_apc(addr routine, uint32_t a, uint32_t b, uint32_t c) { t_apcs.push_back({routine, a, b, c}); }

extern "C" {
extern const uint8_t xmn_kernel32_begin[], xmn_kernel32_end[], xmn_kernel32_get_last_error[], xmn_kernel32_set_last_error[], xmn_kernel32_tls_get[], xmn_kernel32_tls_set[],
    xmn_kernel32_enter[], xmn_kernel32_leave[], xmn_kernel32_enter_slow[], xmn_kernel32_wake[];
}
namespace {
// Replaces the thunks of the most frequent calls with guest code (fast32.S). A trace needs the thunks, and direct calls want them.
void register_fast_calls() {
    if (std::getenv("XMN_TRACE") || direct_mode() != Direct::Off) return;
    const size_t size = size_t(xmn_kernel32_end - xmn_kernel32_begin); // NOLINT(clang-analyzer-security.PointerSub): both labels stand in one block of fast32.S
    const addr code = alloc_code(size);
    if (!code) return;
    std::memcpy(ptr(code), xmn_kernel32_begin, size);
    const auto at = [&](const uint8_t* label) { return code + addr(label - xmn_kernel32_begin); }; // NOLINT(clang-analyzer-security.PointerSub): as above
    ref<addr>(at(xmn_kernel32_enter_slow) + 1) = find_export("kernel32", "EnterCriticalSection");
    ref<addr>(at(xmn_kernel32_wake) + 1) = stdcall_thunk<wake_critical_section>("wake critical section");
    export_symbol("kernel32", "GetLastError", at(xmn_kernel32_get_last_error));
    export_symbol("kernel32", "SetLastError", at(xmn_kernel32_set_last_error));
    export_symbol("kernel32", "TlsGetValue", at(xmn_kernel32_tls_get));
    export_symbol("kernel32", "TlsSetValue", at(xmn_kernel32_tls_set));
    export_symbol("kernel32", "EnterCriticalSection", at(xmn_kernel32_enter));
    export_symbol("kernel32", "LeaveCriticalSection", at(xmn_kernel32_leave));
}
} // namespace

void register_kernel32() {
    constexpr const char* k = "kernel32";
    XMN_EXPORT(k, GetVersion); XMN_EXPORT(k, GetVersionExA); XMN_EXPORT(k, GetCommandLineA); XMN_EXPORT(k, GetCommandLineW); XMN_EXPORT(k, GetStartupInfoA); XMN_EXPORT(k, GetModuleHandleA); XMN_EXPORT(k, LoadLibraryA); XMN_EXPORT(k, FreeLibrary); XMN_EXPORT(k, GetProcAddress); XMN_EXPORT(k, GetModuleFileNameA);
    XMN_EXPORT(k, GetEnvironmentStrings); XMN_EXPORT(k, GetEnvironmentStringsW); XMN_EXPORT(k, FreeEnvironmentStringsA); XMN_EXPORT(k, FreeEnvironmentStringsW); XMN_EXPORT(k, GetEnvironmentVariableA); XMN_EXPORT(k, SetEnvironmentVariableA);
    XMN_EXPORT(k, GetCurrentProcess); XMN_EXPORT(k, GetCurrentThread); XMN_EXPORT(k, GetCurrentProcessId); XMN_EXPORT(k, GetCurrentThreadId); XMN_EXPORT(k, ExitProcess); XMN_EXPORT(k, TerminateProcess); XMN_EXPORT(k, GetLastError); XMN_EXPORT(k, SetLastError); XMN_EXPORT(k, SetErrorMode);
    XMN_EXPORT(k, SetUnhandledExceptionFilter); XMN_EXPORT(k, UnhandledExceptionFilter); XMN_EXPORT(k, IsBadCodePtr); XMN_EXPORT(k, IsBadReadPtr); XMN_EXPORT(k, IsBadWritePtr); XMN_EXPORT(k, DebugBreak); XMN_EXPORT(k, GetSystemInfo); XMN_EXPORT(k, GlobalMemoryStatus); XMN_EXPORT(k, IsProcessorFeaturePresent);
    XMN_EXPORT(k, GetProcessHeap); XMN_EXPORT(k, HeapCreate); XMN_EXPORT(k, HeapDestroy); XMN_EXPORT(k, HeapAlloc); XMN_EXPORT(k, HeapReAlloc); XMN_EXPORT(k, HeapFree); XMN_EXPORT(k, HeapSize); XMN_EXPORT(k, HeapValidate); XMN_EXPORT(k, HeapCompact); XMN_EXPORT(k, VirtualAlloc); XMN_EXPORT(k, VirtualFree); XMN_EXPORT(k, VirtualProtect); XMN_EXPORT(k, VirtualQuery);
    XMN_EXPORT(k, LocalAlloc); XMN_EXPORT(k, LocalFree); XMN_EXPORT(k, GlobalAlloc); XMN_EXPORT(k, GlobalFree); XMN_EXPORT(k, GlobalSize); XMN_EXPORT(k, GlobalUnlock);
    XMN_EXPORT(k, CreateThread); XMN_EXPORT(k, ResumeThread); XMN_EXPORT(k, ExitThread); XMN_EXPORT(k, TerminateThread); XMN_EXPORT(k, SetThreadPriority); XMN_EXPORT(k, GetThreadPriority); XMN_EXPORT(k, CloseHandle); XMN_EXPORT(k, DuplicateHandle); XMN_EXPORT(k, Sleep); XMN_EXPORT(k, SleepEx);
    XMN_EXPORT(k, CreateEventA); XMN_EXPORT(k, SetEvent); XMN_EXPORT(k, ResetEvent); XMN_EXPORT(k, CreateMutexA); XMN_EXPORT(k, ReleaseMutex); XMN_EXPORT(k, CreateSemaphoreA); XMN_EXPORT(k, ReleaseSemaphore); XMN_EXPORT(k, WaitForSingleObject); XMN_EXPORT(k, WaitForSingleObjectEx); XMN_EXPORT(k, WaitForMultipleObjects);
    XMN_EXPORT(k, InitializeCriticalSection); XMN_EXPORT(k, DeleteCriticalSection); XMN_EXPORT(k, EnterCriticalSection); XMN_EXPORT(k, LeaveCriticalSection);
    XMN_EXPORT(k, InterlockedIncrement); XMN_EXPORT(k, InterlockedDecrement); XMN_EXPORT(k, InterlockedExchange); XMN_EXPORT(k, InterlockedCompareExchange); XMN_EXPORT(k, TlsAlloc); XMN_EXPORT(k, TlsGetValue); XMN_EXPORT(k, TlsSetValue); XMN_EXPORT(k, TlsFree);
    XMN_EXPORT(k, QueryPerformanceFrequency); XMN_EXPORT(k, QueryPerformanceCounter); XMN_EXPORT(k, GetTickCount); XMN_EXPORT(k, GetLocalTime); XMN_EXPORT(k, GetSystemTime); XMN_EXPORT(k, SetSystemTime); XMN_EXPORT(k, SetLocalTime); XMN_EXPORT(k, GetTimeZoneInformation);
    XMN_EXPORT(k, FindResourceA); XMN_EXPORT(k, LoadResource); XMN_EXPORT(k, LockResource); XMN_EXPORT(k, SizeofResource); XMN_EXPORT(k, lstrlenA); XMN_EXPORT(k, lstrcmpiA); XMN_EXPORT(k, GetDriveTypeA); XMN_EXPORT(k, GetLogicalDrives); XMN_EXPORT(k, OutputDebugStringA);
    register_fast_calls();
}

void install(const Options& o, Host& host) {
    init_memory();
    g_options = o;
    g_host = &host;
    load_registry(o.registry_file);
    register_kernel32();
    register_files();
    register_locale();
    register_registry();
    register_user32();
    register_misc();
    register_dsound();
    register_dinput8();
}
void shutdown() { shutdown_audio(); flush_registry(); }
} // namespace xmn::win32
