// Test option: what the free part of a guest stack holds. A function that reads a word of its frame that nothing set gets what
// earlier calls left there; with two different values the course of the original differs exactly if such a word matters.
//
// XMN_STACK_FILL=xx          one byte in hexadecimal. Alone: the stack is filled below every call from our side into guest code.
// XMN_STACK_FILL_AT=a:n,...  instead: at the entry of these functions of the program. a: address in hexadecimal, n: bytes of
//                            whole instructions there (at least 5, none with a relative address). Not for a bound function.
// XMN_STACK_FILL_BYTES=n     how far below (default 16384). m:n fills only from m to n bytes below, to find the word.
//
// Only memory below esp is written, which nothing owns: the records of an exception and the objects thrown lie above the esp of
// the handlers that run while it is dispatched.
#include "core/log.h"
#include "runtime/internal.h"
#include <algorithm>
#include <cstdlib>
#include <string_view>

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

void fill_below(const Thread& t, addr esp) {
    const addr low = t.stack_base + 0x2000;                  // the guard of the fault handlers
    const addr first = esp - low > g_stack_fill.to ? esp - g_stack_fill.to : low;
    const addr last = esp - low > g_stack_fill.from ? esp - g_stack_fill.from : low;
    if (first < last) std::memset(ptr(first), g_stack_fill.value, last - first);
}

void fill_at_entry(Call& c) { fill_below(*current(), c.r.esp); }
} // namespace

void fill_stack_before_call(const Thread& t, addr esp) {
    if (g_stack_fill.value >= 0 && !g_stack_fill.at) fill_below(t, esp);
}

void hook_stack_fill() {
    if (g_stack_fill.value < 0) return;
    log::info(log::Cat::Compat, "XMN_STACK_FILL: the free stack is filled with {:02x}, {} to {} bytes below {}", g_stack_fill.value,
        g_stack_fill.from, g_stack_fill.to, g_stack_fill.at ? g_stack_fill.at : "every call into the program");
    std::string_view list = g_stack_fill.at ? g_stack_fill.at : "";
    while (!list.empty()) {
        const std::string one(list.substr(0, list.find(',')));
        list.remove_prefix(std::min(list.size(), one.size() + 1));
        char* end = nullptr;
        const auto at = addr(std::strtoul(one.c_str(), &end, 16));
        const auto length = *end == ':' ? uint32_t(std::strtoul(end + 1, nullptr, 10)) : 0;
        if (length < 5 || ref<uint8_t>(at) == 0xe9 || !hook_before(at, "stack fill", &fill_at_entry, length))
            log::error(log::Cat::Compat, "XMN_STACK_FILL_AT: {} cannot be hooked", one);
    }
}
} // namespace xmn::guest
