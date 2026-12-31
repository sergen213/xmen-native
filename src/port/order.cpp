#include "port/order.h"
#include "core/log.h"
#include "runtime/internal.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

namespace xmn::port {
namespace {
using namespace guest;
struct Place { addr at; uint8_t first; };
struct Entry { addr at, caller, ecx, eax, argument[2]; };
constexpr uint8_t kBreakpoint = 0xcc;
constexpr greg_t kTrapFlag = 0x100;
constexpr size_t kMostEntries = 1 << 24;           // in one step
Place* g_places;                                   // sorted by address
size_t g_count;
Entry* g_entries;
size_t g_entered, g_hash;
bool g_full;
Place* g_stepped;                                  // its breakpoint is away for one instruction
uint32_t g_first = 1, g_last = 0, g_step;
std::FILE* g_file;
std::FILE* g_full_file;

void put(const Place& p, uint8_t byte) { __atomic_store_n(reinterpret_cast<uint8_t*>(uintptr_t(p.at)), byte, __ATOMIC_RELEASE); }

// In the signal handler, with the guest's thread pointer: no errno, no thread-local data.
__attribute__((no_stack_protector, no_sanitize("address"))) bool on_trap(ucontext_t* u) {
    greg_t* const r = u->uc_mcontext.gregs;
    if (g_stepped && r[REG_EFL] & kTrapFlag) {
        put(*g_stepped, kBreakpoint);
        g_stepped = nullptr;
        r[REG_EFL] &= ~kTrapFlag;
        return true;
    }
    const addr at = addr(r[REG_RIP]) - 1;
    size_t low = 0, high = g_count;
    while (low < high) { const size_t middle = (low + high) / 2; if (g_places[middle].at < at) low = middle + 1; else high = middle; }
    if (low == g_count || g_places[low].at != at) return false;
    const auto* const stack = reinterpret_cast<const addr*>(uintptr_t(addr(r[REG_RSP])));
    g_hash = (g_hash ^ at ^ size_t(stack[0]) << 32) * 0x100000001b3;
    if (g_full && g_entered < kMostEntries) g_entries[g_entered] = {at, stack[0], addr(r[REG_RCX]), addr(r[REG_RAX]), {stack[1], stack[2]}};
    ++g_entered;
    put(g_places[low], g_places[low].first);
    g_stepped = &g_places[low];
    r[REG_RIP] = at;
    r[REG_EFL] |= kTrapFlag;
    return true;
}
} // namespace

void order_begin() {
    const char* const path = std::getenv("XMN_ORDER");
    const char* const list = std::getenv("XMN_ORDER_FUNCTIONS");
    if (!path || !list) return;
    if (const char* const full = std::getenv("XMN_ORDER_FULL")) {
        char* end = nullptr;
        g_first = uint32_t(std::strtoul(full, &end, 10));
        g_last = *end == ':' ? uint32_t(std::strtoul(end + 1, nullptr, 10)) : g_first;
    }
    std::vector<addr> found;
    std::ifstream file(list);
    for (std::string line; std::getline(file, line);)
        if (const addr at = addr(std::strtoul(line.c_str(), nullptr, 16)); module_at(at) && ref<uint8_t>(at) != 0xe9) found.push_back(at);
    std::ranges::sort(found);
    found.erase(std::ranges::unique(found).begin(), found.end());
    g_file = std::fopen(path, "w");
    if (!g_file) return log::error(log::Cat::Compat, "order: cannot write {}", path);
    if (g_first <= g_last) g_full_file = std::fopen((std::string(path) + ".full").c_str(), "w"), g_entries = new Entry[kMostEntries];
    g_count = found.size();
    g_places = new Place[g_count]{};
    for (size_t i = 0; i < g_count; ++i) g_places[i] = {found[i], ref<uint8_t>(found[i])};
    set_trap_filter(&on_trap);
    for (size_t i = 0; i < g_count; ++i) put(g_places[i], kBreakpoint);
    log::info(log::Cat::Compat, "order: watching {} functions", g_count);
}

void order_step(uint32_t step) {
    if (!g_file) return;
    std::fprintf(g_file, "%u %zu %016zx\n", g_step, g_entered, g_hash);
    if (g_full) for (size_t i = 0; i < std::min(g_entered, kMostEntries); ++i) {
        const Entry& e = g_entries[i];
        std::fprintf(g_full_file, "%u %x %x %x %x %x %x\n", g_step, e.at, e.caller, e.ecx, e.eax, e.argument[0], e.argument[1]);
    }
    std::fflush(g_file);
    g_entered = g_hash = 0;
    g_step = step;
    g_full = step >= g_first && step <= g_last;
    if (g_full_file && step > g_last) std::fflush(nullptr), std::_Exit(0); // nothing more to learn
}
} // namespace xmn::port
