#include "game/code.h"
#include <algorithm>
#include <charconv>
#include <format>
#include <utility>

namespace xmn::game {
namespace {
std::vector<uint8_t> relative(uint8_t opcode, guest::addr where, guest::addr target, size_t length) {
    std::vector<uint8_t> v(length, 0x90);
    const uint32_t distance = target - (where + 5);
    v[0] = opcode;
    std::memcpy(v.data() + 1, &distance, 4);
    return v;
}
} // namespace

std::vector<uint8_t> bytes_of(std::string_view hex) {
    std::vector<uint8_t> out;
    for (size_t i = 0; i + 1 < hex.size(); i += 2) {
        while (hex[i] == ' ') ++i;
        std::from_chars(hex.data() + i, hex.data() + i + 2, out.emplace_back(), 16);
    }
    return out;
}
guest::addr place_code(std::string_view hex) {
    static guest::addr next = 0, end = 0;
    const std::vector<uint8_t> bytes = bytes_of(hex);
    const auto size = guest::addr((bytes.size() + 15) & ~size_t(15));
    if (end - next < size) { next = guest::alloc_pages(0x1000, true); end = next + 0x1000; }
    std::ranges::copy(bytes, guest::ptr<uint8_t>(next));
    return std::exchange(next, next + size);
}

void Plan::patch(guest::addr where, std::string_view expected, std::string_view bytes) { changes_.push_back({Kind::Bytes, where, bytes_of(expected), bytes_of(bytes)}); }
void Plan::operand(guest::addr where, std::string_view expected, uint32_t value) {
    Change c{Kind::Bytes, where, bytes_of(expected), bytes_of(expected)};
    std::memcpy(c.bytes.data() + c.bytes.size() - 4, &value, 4);
    changes_.push_back(std::move(c));
}
void Plan::before(guest::addr where, std::string_view expected, const char* name, guest::Handler h) { changes_.push_back({Kind::Before, where, bytes_of(expected), {}, name, h}); }
void Plan::instead(guest::addr where, std::string_view expected, const char* name, guest::Handler h, uint32_t arg_bytes, guest::addr* original) {
    changes_.push_back({Kind::Instead, where, bytes_of(expected), {}, name, h, arg_bytes, original});
}
void Plan::call(guest::addr where, guest::addr target, const char* name, guest::Handler h, uint32_t arg_bytes) {
    changes_.push_back({Kind::Call, where, relative(0xe8, where, target, 5), {}, name, h, arg_bytes});
}
void Plan::jump(guest::addr where, std::string_view expected, guest::addr code) {
    std::vector<uint8_t> old = bytes_of(expected);
    std::vector<uint8_t> bytes = relative(0xe9, where, code, old.size());
    changes_.push_back({Kind::Bytes, where, std::move(old), std::move(bytes)});
}

bool Plan::apply(std::string& error) const {
    for (const Change& c : changes_)
        if (!std::ranges::equal(c.expected, std::span(guest::ptr<uint8_t>(c.where), c.expected.size()))) {
            error = std::format("Xmen.exe is not the known version: the code at {:#x} differs.", c.where);
            return false;
        }
    for (const Change& c : changes_) {
        const auto length = uint32_t(c.expected.size());
        guest::addr original = c.where;
        switch (c.kind) {
        case Kind::Bytes: guest::patch(c.where, c.expected, c.bytes); break;
        case Kind::Before: original = guest::hook_before(c.where, c.name, c.handler, length); break;
        case Kind::Instead: original = guest::hook(c.where, c.name, c.handler, c.arg_bytes, length); break;
        case Kind::Call:
            original = guest::make_thunk(c.name, c.handler, c.arg_bytes);
            if (original) guest::patch(c.where, c.expected, relative(0xe8, c.where, original, 5));
            break;
        }
        if (!original) { error = std::format("The change at {:#x} could not be installed.", c.where); return false; }
        if (c.original) *c.original = original;
    }
    return true;
}
} // namespace xmn::game
