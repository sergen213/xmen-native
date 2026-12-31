#include "port/direct.h"
#include "core/log.h"
#include "runtime/internal.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <mutex>
#include <string_view>
#include <utility>

namespace xmn::port {
namespace {
std::mutex g_mutex;
std::map<std::pair<addr, const char*>, uint64_t> g_unbound_calls; // by target and name of the caller
std::FILE* g_stats;
guest::Crossings g_before;
std::chrono::steady_clock::time_point g_last_step;
uint32_t g_stats_step;

void unbound(addr target, const char* caller) {
    const std::lock_guard lock(g_mutex);
    if (g_unbound_calls[{target, caller}]++ == 0) log::info(log::Cat::Compat, "direct: the segment is entered for {} from {}", guest::describe(target), caller);
}
} // namespace

void direct_begin(Mode mode) {
    const char* const wish = std::getenv("XMN_DIRECT");
    const std::string_view value = wish ? wish : "";
    // A comparison puts the original back and runs it: that needs the segment, and so does the original alone.
    if (mode == Mode::Native && value == "on") guest::set_direct(guest::Direct::On);
    else if (mode == Mode::Native && value == "strict") {
        guest::set_direct(guest::Direct::Strict);
        guest::set_unbound_observer(&unbound);
    }
    if (const char* const path = std::getenv("XMN_DIRECT_STATS")) {
        g_stats = std::fopen(path, "w");
        if (!g_stats) log::error(log::Cat::Compat, "direct: cannot write {}", path);
    }
}

void direct_step(uint32_t step) {
    if (!g_stats) return;
    const guest::Crossings now = guest::crossings();
    const auto time = std::chrono::steady_clock::now();
    if (g_last_step.time_since_epoch().count()) // what happened since the step before belongs to that step
        std::fprintf(g_stats, "%u %llu %llu %lld\n", g_stats_step, static_cast<unsigned long long>(now.entered - g_before.entered), static_cast<unsigned long long>(now.left - g_before.left),
            static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(time - g_last_step).count()));
    g_stats_step = step;
    g_before = now;
    g_last_step = time;
}

void direct_report() {
    if (g_stats) std::fflush(g_stats);
    if (guest::direct_mode() == guest::Direct::Off) return;
    const guest::Crossings total = guest::crossings();
    log::info(log::Cat::Compat, "direct: the segment was entered {} times, {} calls left it", total.entered, total.left);
    if (guest::direct_mode() != guest::Direct::Strict) return;
    const std::lock_guard lock(g_mutex);
    log::info(log::Cat::Compat, "direct: {} pairs of target and caller entered the segment", g_unbound_calls.size());
    for (const auto& [call, count] : g_unbound_calls) log::info(log::Cat::Compat, "direct: entered {} times for {} from {}", count, guest::describe(call.first), call.second);
}
} // namespace xmn::port
