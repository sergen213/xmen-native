#include "port/coverage.h"
#include "core/log.h"
#include "runtime/internal.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

namespace xmn::port {
namespace {
using namespace guest;
struct Place { addr at; uint8_t first; std::atomic<bool> seen; };
struct Hit { addr at, caller; };
Place* g_places;                                   // sorted by address
size_t g_count;
Hit* g_hits;
std::atomic<uint32_t> g_hit_count{0};
std::vector<addr> g_changed;
constexpr uint8_t kBreakpoint = 0xcc;

// In the signal handler, with the guest's thread pointer: no errno, no thread-local data.
__attribute__((no_stack_protector, no_sanitize("address"))) bool on_trap(ucontext_t* u) {
    greg_t& ip = u->uc_mcontext.gregs[REG_RIP];
    const addr at = addr(ip) - 1;
    size_t low = 0, high = g_count;
    while (low < high) { const size_t middle = (low + high) / 2; if (g_places[middle].at < at) low = middle + 1; else high = middle; }
    if (low == g_count || g_places[low].at != at) return false;
    Place& p = g_places[low];
    __atomic_store_n(reinterpret_cast<uint8_t*>(uintptr_t(at)), p.first, __ATOMIC_RELEASE);
    if (!p.seen.exchange(true, std::memory_order_relaxed))
        g_hits[g_hit_count.fetch_add(1, std::memory_order_relaxed)] = {at, *reinterpret_cast<const addr*>(uintptr_t(addr(u->uc_mcontext.gregs[REG_RSP])))};
    ip = at;
    return true;
}
} // namespace

void coverage_begin() {
    const char* const list = std::getenv("XMN_COVERAGE_FUNCTIONS");
    if (!std::getenv("XMN_COVERAGE") || !list) return;
    std::vector<addr> found;
    std::ifstream file(list);
    for (std::string line; std::getline(file, line);)
        if (const addr at = addr(std::strtoul(line.c_str(), nullptr, 16)); module_at(at)) found.push_back(at);
    std::ranges::sort(found);
    found.erase(std::ranges::unique(found).begin(), found.end());
    // A jump to our own code: the function is replaced already, and code that restores it must not find a breakpoint.
    // Such a function was changed because the game uses it, so it counts as entered.
    std::erase_if(found, [](addr at) { return ref<uint8_t>(at) == 0xe9 && !module_at(at + 5 + ref<uint32_t>(at + 1)) && (g_changed.push_back(at), true); });
    g_count = found.size();
    g_places = new Place[g_count]{};
    g_hits = new Hit[g_count]{};
    set_trap_filter(&on_trap);
    for (size_t i = 0; i < g_count; ++i) {
        g_places[i].at = found[i];
        g_places[i].first = ref<uint8_t>(found[i]);
        ref<uint8_t>(found[i]) = kBreakpoint;
    }
    log::info(log::Cat::Compat, "coverage: watching {} functions", g_count);
}

void coverage_end() {
    const char* const path = std::getenv("XMN_COVERAGE");
    if (!path || !g_places) return;
    std::FILE* const f = std::fopen(path, "w");
    if (!f) { log::error(log::Cat::Compat, "coverage: cannot write {}", path); return; }
    const uint32_t n = g_hit_count;
    for (uint32_t i = 0; i < n; ++i) std::fprintf(f, "%08x %08x\n", g_hits[i].at, g_hits[i].caller);
    for (const addr at : g_changed) std::fprintf(f, "%08x 00000000\n", at);
    std::fclose(f);
    log::info(log::Cat::Compat, "coverage: {} of {} functions were entered", n, g_count);
}
} // namespace xmn::port
