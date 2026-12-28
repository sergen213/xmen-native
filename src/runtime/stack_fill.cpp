// Test option: what the free part of a guest stack holds. A function that reads a word of its frame that nothing set gets what
// earlier calls left there; with two different values the course of the original differs exactly if such a word matters.
//
// XMN_STACK_FILL=xx          one byte in hexadecimal. Alone: the stack is filled below every call from our side into guest code.
// XMN_STACK_FILL_AT=a:n,...  instead: at the entry of these functions of the program. a: address in hexadecimal, n: bytes of
//                            whole instructions there (at least 5, none with a relative address). Not for a bound function.
// XMN_STACK_FILL_AT=@FILE    the same for a list that tools/port_frames.py writes: every function with locals, each with its frame.
// XMN_STACK_FILL_BYTES=n     at most how far below (default 16384). m:n leaves the first m bytes below esp, to find the word.
//
// Only memory below esp is written, which nothing owns: the records of an exception and the objects thrown lie above the esp of
// the handlers that run while it is dispatched. At an entry the program fills its own stack, without leaving guest code and
// without writing anything else there: what differs comes from the value alone.
#include "core/log.h"
#include "runtime/internal.h"
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string_view>
#include <vector>

namespace xmn::guest {
namespace {
struct StackFill { int value = -1; uint32_t from = 0, to = 0x4000; const char* at = nullptr; };

const StackFill g_stack_fill = [] {
    StackFill s;
    const char* const value = std::getenv("XMN_STACK_FILL");
    if (!value || !*value) return s;
    s.value = int(std::strtoul(value, nullptr, 16) & 0xff);
    if (const char* const bytes = std::getenv("XMN_STACK_FILL_BYTES")) {
        char* end = nullptr;
        const auto first = uint32_t(std::strtoul(bytes, &end, 10));
        if (*end == ':') s.from = first, s.to = uint32_t(std::strtoul(end + 1, nullptr, 10));
        else s.to = first;
    }
    s.at = std::getenv("XMN_STACK_FILL_AT");
    return s;
}();

// The function at `at` begins in a copy that first fills below esp. `start`: its first bytes; `distances`: where in them a call or
// jump holds a distance. eax, ecx and edi wait in unused words of the thread's TEB; no flag changes.
bool fill_at(addr at, std::span<const uint8_t> start, uint32_t frame, std::span<const uint32_t> distances) {
    const uint32_t to = std::min(g_stack_fill.to, frame) & ~3u, from = std::min(g_stack_fill.from, to);
    std::vector<uint8_t> code;
    const auto put = [&](std::initializer_list<uint8_t> bytes) { code.insert(code.end(), bytes); };
    const auto word = [&](uint32_t v) { for (int i = 0; i < 4; ++i, v >>= 8) code.push_back(uint8_t(v)); };
    constexpr uint32_t kEax = kTebThread + 8, kEcx = kEax + 4, kEdi = kEcx + 4; // kTebThread holds 8 bytes
    put({0x64, 0xa3}); word(kEax);                           // mov fs:[..], eax
    put({0x64, 0x89, 0x0d}); word(kEcx);                     // mov fs:[..], ecx
    put({0x64, 0x89, 0x3d}); word(kEdi);                     // mov fs:[..], edi
    put({0x8d, 0xbc, 0x24}); word(0u - to);                  // lea edi, [esp - to]
    put({0xb9}); word((to - from) / 4);                      // mov ecx, words
    put({0xb8}); word(uint32_t(g_stack_fill.value) * 0x01010101u);
    put({0xf3, 0xab});                                       // rep stosd
    put({0x64, 0x8b, 0x3d}); word(kEdi);
    put({0x64, 0x8b, 0x0d}); word(kEcx);
    put({0x64, 0xa1}); word(kEax);
    const addr copy = alloc_code(code.size() + start.size() + 5);
    if (!copy || std::memcmp(ptr(at), start.data(), start.size()) != 0) return false; // changed by something else
    const size_t begin = code.size();
    code.insert(code.end(), start.begin(), start.end());
    std::memcpy(ptr(copy), code.data(), code.size());
    for (uint32_t offset : distances)
        if (offset + 4 <= start.size()) ref<uint32_t>(copy + addr(begin) + offset) += at - (copy + addr(begin));
    const auto jump = [](addr where, addr target) {
        ref<uint8_t>(where) = 0xe9;
        const uint32_t distance = target - (where + 5);
        std::memcpy(ptr(where + 1), &distance, 4);
    };
    jump(copy + addr(code.size()), at + addr(start.size()));
    jump(at, copy);                                          // what follows it stays: the autopilot reads a mission's variable there
    return true;
}

uint32_t hook_listed(const char* file) {
    std::ifstream list(file);
    uint32_t done = 0;
    for (std::string line; std::getline(list, line);) {
        std::istringstream words(line);
        addr at = 0;
        uint32_t length = 0, frame = 0;
        std::string hex;
        if (!(words >> std::hex >> at >> std::dec >> length >> frame >> hex) || length < 5 || hex.size() != 2 * length) continue;
        std::vector<uint8_t> start(length);
        for (uint32_t i = 0; i < length; ++i) start[i] = uint8_t(std::strtoul(hex.substr(2 * i, 2).c_str(), nullptr, 16));
        std::vector<uint32_t> distances;
        for (uint32_t offset; words >> offset;) distances.push_back(offset);
        done += fill_at(at, start, frame, distances);
    }
    return done;
}

uint32_t hook_named(std::string_view list) {
    uint32_t done = 0;
    while (!list.empty()) {
        const std::string one(list.substr(0, list.find(',')));
        list.remove_prefix(std::min(list.size(), one.size() + 1));
        char* end = nullptr;
        const auto at = addr(std::strtoul(one.c_str(), &end, 16));
        const auto length = *end == ':' ? uint32_t(std::strtoul(end + 1, nullptr, 10)) : 0;
        if (length >= 5 && ref<uint8_t>(at) != 0xe9 && fill_at(at, {ptr<uint8_t>(at), length}, g_stack_fill.to, {})) ++done;
        else log::error(log::Cat::Compat, "XMN_STACK_FILL_AT: {} cannot be hooked", one);
    }
    return done;
}
} // namespace

void fill_stack_before_call(const Thread& t, addr esp) {
    if (g_stack_fill.value < 0 || g_stack_fill.at) return;
    const addr low = t.stack_base + 0x2000;                  // the guard of the fault handlers
    const addr first = esp - low > g_stack_fill.to ? esp - g_stack_fill.to : low;
    const addr last = esp - low > g_stack_fill.from ? esp - g_stack_fill.from : low;
    if (first < last) std::memset(ptr(first), g_stack_fill.value, last - first);
}

void hook_stack_fill() {
    if (g_stack_fill.value < 0) return;
    if (!g_stack_fill.at) {
        log::info(log::Cat::Compat, "XMN_STACK_FILL: the free stack is filled with {:02x} below every call into the program", g_stack_fill.value);
        return;
    }
    const uint32_t done = *g_stack_fill.at == '@' ? hook_listed(g_stack_fill.at + 1) : hook_named(g_stack_fill.at);
    log::info(log::Cat::Compat, "XMN_STACK_FILL: filled with {:02x}, {} to {} bytes below, at the entry of {} functions", g_stack_fill.value,
        g_stack_fill.from, g_stack_fill.to, done);
}
} // namespace xmn::guest
