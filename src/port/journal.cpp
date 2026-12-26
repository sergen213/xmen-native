#include "port/journal.h"
#include "core/log.h"
#include "runtime/internal.h"
#include <algorithm>
#include <atomic>
#include <cpuid.h>
#include <cstdlib>
#include <format>
#include <linux/perf_event.h>
#include <string_view>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <utility>

namespace xmn::port {
namespace {
using namespace guest;
constexpr addr kPage = 4096;
constexpr uint32_t kMost = 0x5000;                         // pages one call may write: 80 MiB; the start of the engine heap clears 64
struct Slot { addr page; bool second; };                   // second: written after rewind()
struct Memory { uint8_t before[kMost][kPage], first[kMost][kPage]; };
Memory* g_memory;
Slot g_slots[kMost];
std::atomic<uint32_t> g_used{0};
std::atomic<bool> g_active{false}, g_foreign{false};
bool g_again;
pid_t g_thread;
Range g_ignored;
std::vector<Range> g_garbage;
std::vector<Pages> g_released;                             // blocks the code gave back: nobody may read them any more
std::vector<Range> g_free;                                 // the same of the game's own allocators, in the current run
std::vector<Range> g_ranges;                               // writable memory that is watched
std::atomic<uint32_t> g_index[0x80000];                    // page number -> slot + 1

// Used by the fault handler, which may run with the guest's thread pointer: no errno, no thread-local data.
__attribute__((always_inline)) inline long raw(long n, long a, long b = 0, long c = 0, long d = 0) {
    long r;
    register long r10 asm("r10") = d;
    asm volatile("syscall" : "=a"(r) : "0"(n), "D"(a), "S"(b), "d"(c), "r"(r10) : "rcx", "r11", "memory");
    return r;
}

// Two ways to notice writes. With protection keys all watched memory carries one key for good, and a processor register of the checking
// thread forbids writing to it; a page that was written gets key 0 until the end. Otherwise the pages are made read-only each time.
long g_key = 0;                                            // 0: no protection keys
uint32_t g_pkru_offset = 0;                                // in the state that a signal saves
std::atomic<bool> g_pages_changed{true};
Range g_quiet;                                             // unused stack: whole pages in it may be written without a record
constexpr uint32_t kMostQuiet = 4096;
addr g_quiet_pages[kMostQuiet];                            // of these, the ones opened by a write
uint32_t g_quiet_count = 0;

__attribute__((always_inline)) inline void set_rights(uint32_t pkru) { asm volatile("wrpkru" : : "a"(pkru), "c"(0), "d"(0) : "memory"); }
__attribute__((always_inline)) inline void set_key(addr first, addr last, long key, int prot = PROT_READ | PROT_WRITE) {
    if (last > first) raw(SYS_pkey_mprotect, first, last - first, prot, key);
}
void protect(Range r, int prot) { if (r.last > r.first) raw(SYS_mprotect, r.first, r.last - r.first, prot); }
__attribute__((always_inline)) inline void open_page(addr page) {
    if (g_key) set_key(page, page + kPage, 0); else raw(SYS_mprotect, page, kPage, PROT_READ | PROT_WRITE);
}
void close_pages(Range r) { if (g_key) set_key(r.first, r.last, g_key); else protect(r, PROT_READ); }
void close_written_pages() {                               // neighbours in one call
    const uint32_t n = std::min(g_used.load(), kMost);
    for (uint32_t i = 0; i < n;) {
        const addr first = g_slots[i].page;
        uint32_t k = 1;
        while (i + k < n && g_slots[i + k].page == first + k * kPage) ++k;
        close_pages({first, first + k * kPage});
        i += k;
    }
}

__attribute__((no_stack_protector, no_sanitize("address"))) bool on_write(uint64_t where, ucontext_t* u) {
    if (g_key && u->uc_mcontext.gregs[REG_ERR] & 0x20 && (!g_active.load(std::memory_order_acquire) || raw(SYS_gettid, 0) != g_thread)) {
        // A thread that is older than the key: give it all rights once.
        auto* const state = reinterpret_cast<uint8_t*>(u->uc_mcontext.fpregs);
        *reinterpret_cast<uint64_t*>(state + 512) |= 1u << 9;
        *reinterpret_cast<uint32_t*>(state + g_pkru_offset) = 0;
        return true;
    }
    if (!g_active.load(std::memory_order_acquire) || where >= 0x80000000) return false;
    if (g_key && where >= g_quiet.first && where < g_quiet.last) {
        const addr page = addr(where) & ~(kPage - 1);
        if (g_quiet_count < kMostQuiet) g_quiet_pages[g_quiet_count++] = page; else g_foreign = true;
        open_page(page);
        return true;
    }
    const addr page = addr(where) & ~(kPage - 1);
    bool watched = false;
    for (const Range& r : g_ranges) watched |= page >= r.first && page < r.last;
    if (!watched) return false;
    if (raw(SYS_gettid, 0) != g_thread) g_foreign.store(true, std::memory_order_relaxed);
    if (const uint32_t known = g_index[page / kPage].load(std::memory_order_relaxed)) {
        if (g_again) g_slots[known - 1].second = true;
    } else {
        const uint32_t i = g_used.fetch_add(1);
        if (i >= kMost) { g_used = kMost; g_foreign = true; }
        else {
            __builtin_memcpy(g_memory->before[i], reinterpret_cast<const void*>(uintptr_t(page)), kPage);
            if (g_again) __builtin_memcpy(g_memory->first[i], g_memory->before[i], kPage); // the original did not touch it
            g_slots[i] = {page, g_again};
            g_index[page / kPage].store(i + 1, std::memory_order_release);
        }
    }
    open_page(page);
    return true;
}
void on_pages_changed(Pages p, bool executable) {
    if (executable) set_key(p.first, p.last, 0, PROT_READ | PROT_WRITE | PROT_EXEC); else set_key(p.first, p.last, g_key);
    g_pages_changed = true;
}
// XMN_PORT_WATCH=address (hexadecimal): who writes this word while the two versions of a function run. The processor watches it; when the
// comparison finds a difference there, the log gets the last writes of both, with the callers. Host addresses: for addr2line -e PROGRAM.
extern "C" const char __executable_start, etext; // NOLINT(bugprone-reserved-identifier): the linker gives this symbol its name
struct Hit { uint64_t code; uint32_t value; bool in_guest; uint32_t callers; uint64_t stack[24]; };
constexpr uint32_t kMostHits = 16;
addr g_watched = 0;
Hit g_hits[2][kMostHits];                                  // original, new
uint32_t g_hit_count[2];
__attribute__((no_stack_protector, no_sanitize("address"))) bool on_watched_write(ucontext_t* u) {
    if (!g_active.load(std::memory_order_acquire)) return true;
    const auto& r = u->uc_mcontext.gregs;
    Hit& h = g_hits[g_again][g_hit_count[g_again]++ % kMostHits];
    h.code = uint64_t(r[REG_RIP]);
    h.in_guest = uint16_t(r[REG_CSGSFS]) == 0x23;
    h.value = ref<uint32_t>(g_watched);
    h.callers = 0;
    const auto first = uint64_t(&__executable_start), last = uint64_t(&etext), sp = uint64_t(r[REG_RSP]);
    for (uint32_t i = 0; i < 1024 && h.callers < std::size(h.stack); ++i) {
        const uint64_t v = h.in_guest ? *reinterpret_cast<const uint32_t*>(sp + i * 4) : *reinterpret_cast<const uint64_t*>(sp + i * 8);
        if (h.in_guest ? v > 0x401006 && v < 0x7a4e42 && (ref<uint8_t>(addr(v) - 5) == 0xe8 || ref<uint8_t>(addr(v) - 2) == 0xff || ref<uint8_t>(addr(v) - 3) == 0xff || ref<uint8_t>(addr(v) - 6) == 0xff) : v > first && v < last)
            h.stack[h.callers++] = v;
    }
    return true;
}
void watch_word() {
    static bool done = false;
    if (std::exchange(done, true)) return;
    const char* const at = std::getenv("XMN_PORT_WATCH");
    if (!at) return;
    perf_event_attr a{};
    a.type = PERF_TYPE_BREAKPOINT;
    a.size = sizeof a;
    a.bp_type = 2;                                         // HW_BREAKPOINT_W
    a.bp_addr = g_watched = addr(std::strtoul(at, nullptr, 16)) & ~3u;
    a.bp_len = 4;
    a.sample_period = 1;
    a.exclude_kernel = a.exclude_hv = a.precise_ip = 1;
    a.sigtrap = a.remove_on_exec = 1;
    set_trap_filter(&on_watched_write);
    if (syscall(SYS_perf_event_open, &a, 0, -1, -1, 0) < 0) log::error(log::Cat::Compat, "XMN_PORT_WATCH: the system refuses to watch {:#x}", g_watched);
}
void tell_writers() {
    const auto first = uint64_t(&__executable_start);
    std::string text = std::format("writes to {:#x}:", g_watched);
    for (const uint32_t run : {0u, 1u}) {
        text += std::format("\n {}: {} writes", run ? "new" : "original", g_hit_count[run]);
        for (uint32_t i = g_hit_count[run] - std::min(g_hit_count[run], kMostHits); i < g_hit_count[run]; ++i) {
            const Hit& h = g_hits[run][i % kMostHits];
            text += std::format("\n  {:#x} by {} {:#x}, from", h.value, h.in_guest ? "guest" : "host", h.in_guest ? h.code : h.code - first);
            for (uint32_t k = 0; k < h.callers; ++k) text += std::format(" {:#x}", h.in_guest ? h.stack[k] : h.stack[k] - first);
        }
    }
    log::error(log::Cat::Compat, "{}", text);
}
void collect_ranges() {
    g_ranges.clear();
    std::vector<Range> modules;
    for (const char* name : {"xmen", "msvcr71"})
        if (const Module* m = find_module(name)) {
            modules.push_back({m->base, m->base + ((m->size + kPage - 1) & ~(kPage - 1))});
            const addr pe = m->base + ref<uint32_t>(m->base + 0x3c);
            const uint32_t sections = ref<uint16_t>(pe + 6);
            for (uint32_t i = 0; i < sections; ++i) {
                const addr s = pe + 24 + ref<uint16_t>(pe + 20) + i * 40;
                if (!(ref<uint32_t>(s + 36) & 0x80000000)) continue; // IMAGE_SCN_MEM_WRITE
                const addr first = m->base + ref<uint32_t>(s + 12);
                g_ranges.push_back({first, first + ((std::max(ref<uint32_t>(s + 8), ref<uint32_t>(s + 16)) + kPage - 1) & ~(kPage - 1))});
            }
        }
    for (const Pages& p : executable_pages()) modules.push_back({p.first, p.last});
    std::ranges::sort(modules, {}, &Range::first);
    addr at = kArenaBase;
    for (const Range& m : modules) {
        if (m.last <= kArenaBase) continue;
        if (m.first > at) g_ranges.push_back({at, m.first});
        at = std::max(at, m.last);
    }
    g_ranges.push_back({at, arena_end()});
}
} // namespace

void Journal::prepare() {
    static bool done = false;
    if (std::exchange(done, true)) return;
    const char* const way = std::getenv("XMN_PORT_JOURNAL");
    if (way && std::string_view(way) == "pages") return;
    unsigned size = 0, offset = 0, c = 0, d = 0;
    if (!__get_cpuid_count(0xd, 9, &size, &offset, &c, &d) || !offset) return;
    const long key = raw(SYS_pkey_alloc, 0, 0);
    if (key <= 0) return;
    g_key = key;
    g_pkru_offset = offset;
    allow_protection_keys();
    set_write_filter(&on_write);
    set_rights(0);                                         // threads started from now on inherit this
    collect_ranges();
    for (const Range& r : g_ranges) set_key(r.first, r.last, g_key);
    set_page_watcher(&on_pages_changed);
}
bool Journal::active() { return g_active; }
bool Journal::foreign_write() { return g_foreign; }
bool Journal::begin(Range ignored) {
    if (!g_memory) {
        void* const p = mmap(nullptr, sizeof(Memory), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
        if (p == MAP_FAILED) return false;
        g_memory = static_cast<Memory*>(p);
        set_write_filter(&on_write);
    }
    if (!g_key || g_pages_changed.exchange(false)) collect_ranges();
    g_ignored = ignored;
    // Pages that lie completely in the ignored part stay writable.
    const Range quiet{(ignored.first + kPage - 1) & ~(kPage - 1), ignored.last & ~(kPage - 1)};
    g_quiet = quiet;
    if (!g_key) {
        std::vector<Range> cut;
        for (const Range& r : g_ranges) {
            if (quiet.first >= r.last || quiet.last <= r.first) { cut.push_back(r); continue; }
            if (quiet.first > r.first) cut.push_back({r.first, quiet.first});
            if (quiet.last < r.last) cut.push_back({quiet.last, r.last});
        }
        g_ranges = std::move(cut);
    }
    watch_word();
    g_hit_count[0] = g_hit_count[1] = 0;
    g_garbage.clear();
    g_free.clear();
    g_released.clear();
    g_released.reserve(4096);
    watch_released_blocks(&g_released);
    g_thread = gettid();
    g_again = false;
    g_foreign = false;
    g_active.store(true, std::memory_order_release);
    if (g_key) set_rights(2u << (2 * g_key)); else for (const Range& r : g_ranges) protect(r, PROT_READ);
    return true;
}
void Journal::rewind() {
    const uint32_t n = std::min(g_used.load(), kMost);
    for (uint32_t i = 0; i < n; ++i) {
        std::memcpy(g_memory->first[i], ptr(g_slots[i].page), kPage);
        std::memcpy(ptr(g_slots[i].page), g_memory->before[i], kPage);
    }
    g_again = true;
    g_free.clear();
    close_written_pages();
}
void Journal::ignore(Range r) { g_garbage.push_back(r); }
void Journal::released(Range r) { if (r.last > r.first) g_free.push_back(r); }
void Journal::taken(Range r) {
    for (size_t i = g_free.size(); i-- > 0;) {
        const Range old = g_free[i];
        if (old.first >= r.last || old.last <= r.first) continue;
        g_free[i] = g_free.back();
        g_free.pop_back();
        released({old.first, r.first});
        released({r.last, old.last});
    }
}
void Journal::stop() {
    watch_released_blocks(nullptr);
    if (g_key) {
        set_rights(0);
        close_written_pages();
        for (; g_quiet_count; --g_quiet_count) close_pages({g_quiet_pages[g_quiet_count - 1], g_quiet_pages[g_quiet_count - 1] + kPage});
    } else for (const Range& r : g_ranges) protect(r, PROT_READ | PROT_WRITE);
    g_active.store(false, std::memory_order_release);
    const uint32_t n = std::min(g_used.load(), kMost);
    for (uint32_t i = 0; i < n; ++i) g_index[g_slots[i].page / kPage] = 0;
    g_used = 0;
}
std::vector<Difference> Journal::compare() {
    std::vector<Difference> found;
    watch_released_blocks(nullptr);
    std::erase_if(g_released, [](const Pages& p) { return !is_released(p.first); });
    const auto matters = [](addr a) {
        const auto holds = [a](const auto& r) { return a >= r.first && a < r.last; };
        return !holds(g_ignored) && std::ranges::none_of(g_garbage, holds) && std::ranges::none_of(g_released, holds) && std::ranges::none_of(g_free, holds);
    };
    const uint32_t n = std::min(g_used.load(), kMost);
    for (uint32_t i = 0; i < n; ++i) {
        const addr page = g_slots[i].page;
        const uint8_t* const now = ptr<uint8_t>(page);
        const uint8_t* const want = g_memory->first[i];
        if (std::memcmp(now, want, kPage) == 0) continue;
        for (addr k = 0; k < kPage && found.size() < kMostDifferences; ++k)
            if (now[k] != want[k] && matters(page + k)) found.push_back({page + k, want[k], now[k]});
    }
    if (g_watched && std::ranges::any_of(found, [](const Difference& d) { return (d.at & ~3u) == g_watched; })) tell_writers();
    return found;
}
void Journal::restart() {
    const uint32_t n = std::min(g_used.load(), kMost);
    for (uint32_t i = 0; i < n; ++i) std::memcpy(ptr(g_slots[i].page), g_memory->before[i], kPage); // unprotects as every write
}
void Journal::finish() {
    if (g_key) set_rights(0); else for (const Range& r : g_ranges) protect(r, PROT_READ | PROT_WRITE);
    const uint32_t n = std::min(g_used.load(), kMost);
    for (uint32_t i = 0; i < n; ++i) std::memcpy(ptr(g_slots[i].page), g_memory->first[i], kPage);
    stop();
}
} // namespace xmn::port
