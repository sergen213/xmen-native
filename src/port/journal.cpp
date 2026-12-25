#include "port/journal.h"
#include "core/log.h"
#include "runtime/internal.h"
#include <algorithm>
#include <atomic>
#include <memory>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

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
std::vector<Range> g_ranges;                               // writable memory that is watched
std::atomic<uint32_t> g_index[0x80000];                    // page number -> slot + 1

// Used by the fault handler, which may run with the guest's thread pointer: no errno, no thread-local data.
__attribute__((always_inline)) inline long raw(long n, long a, long b = 0, long c = 0) {
    long r;
    asm volatile("syscall" : "=a"(r) : "0"(n), "D"(a), "S"(b), "d"(c) : "rcx", "r11", "memory");
    return r;
}
void protect(Range r, int prot) { if (r.last > r.first) raw(SYS_mprotect, r.first, r.last - r.first, prot); }

__attribute__((no_stack_protector, no_sanitize("address"))) bool on_write(uint64_t where) {
    if (!g_active.load(std::memory_order_acquire) || where >= 0x80000000) return false;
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
    raw(SYS_mprotect, page, kPage, PROT_READ | PROT_WRITE);
    return true;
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

bool Journal::active() { return g_active; }
bool Journal::foreign_write() { return g_foreign; }
bool Journal::begin(Range ignored) {
    if (!g_memory) {
        void* const p = mmap(nullptr, sizeof(Memory), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
        if (p == MAP_FAILED) return false;
        g_memory = static_cast<Memory*>(p);
        set_write_filter(&on_write);
    }
    collect_ranges();
    g_ignored = ignored;
    // Pages that lie completely in the ignored part stay writable.
    const Range quiet{(ignored.first + kPage - 1) & ~(kPage - 1), ignored.last & ~(kPage - 1)};
    std::vector<Range> cut;
    for (const Range& r : g_ranges) {
        if (quiet.first >= r.last || quiet.last <= r.first) { cut.push_back(r); continue; }
        if (quiet.first > r.first) cut.push_back({r.first, quiet.first});
        if (quiet.last < r.last) cut.push_back({quiet.last, r.last});
    }
    g_ranges = std::move(cut);
    g_garbage.clear();
    g_released.clear();
    g_released.reserve(4096);
    watch_released_blocks(&g_released);
    g_thread = gettid();
    g_again = false;
    g_foreign = false;
    g_active.store(true, std::memory_order_release);
    for (const Range& r : g_ranges) protect(r, PROT_READ);
    return true;
}
void Journal::rewind() {
    const uint32_t n = std::min(g_used.load(), kMost);
    for (uint32_t i = 0; i < n; ++i) {
        std::memcpy(g_memory->first[i], ptr(g_slots[i].page), kPage);
        std::memcpy(ptr(g_slots[i].page), g_memory->before[i], kPage);
    }
    g_again = true;
    for (uint32_t i = 0; i < n; ++i) protect({g_slots[i].page, g_slots[i].page + kPage}, PROT_READ);
}
void Journal::ignore(Range r) { g_garbage.push_back(r); }
void Journal::stop() {
    watch_released_blocks(nullptr);
    for (const Range& r : g_ranges) protect(r, PROT_READ | PROT_WRITE);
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
        return !holds(g_ignored) && std::ranges::none_of(g_garbage, holds) && std::ranges::none_of(g_released, holds);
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
    return found;
}
void Journal::restart() {
    const uint32_t n = std::min(g_used.load(), kMost);
    for (uint32_t i = 0; i < n; ++i) std::memcpy(ptr(g_slots[i].page), g_memory->before[i], kPage); // unprotects as every write
}
void Journal::finish() {
    for (const Range& r : g_ranges) protect(r, PROT_READ | PROT_WRITE);
    const uint32_t n = std::min(g_used.load(), kMost);
    for (uint32_t i = 0; i < n; ++i) std::memcpy(ptr(g_slots[i].page), g_memory->first[i], kPage);
    stop();
}
} // namespace xmn::port
