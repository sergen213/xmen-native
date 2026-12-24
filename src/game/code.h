#pragma once
// A list of changes to the program's code. Every place names the bytes that must be there; nothing is written unless all fit.
#include "runtime/guest.h"
#include <string>
#include <string_view>
#include <vector>

namespace xmn::game {
class Plan {
public:
    void patch(guest::addr where, std::string_view expected, std::string_view bytes);    // hexadecimal, same length
    // The 32 bit value at the end of an instruction: a constant or an address.
    void operand(guest::addr where, std::string_view expected, uint32_t value);
    // Calls the handler, then goes on with the original code; see guest::hook_before. expected: whole instructions, no relative jumps.
    void before(guest::addr where, std::string_view expected, const char* name, guest::Handler);
    // Replaces a function. original receives an address that runs the old code.
    void instead(guest::addr where, std::string_view expected, const char* name, guest::Handler, uint32_t arg_bytes, guest::addr* original = nullptr);
    // Replaces the target of one call instruction.
    void call(guest::addr where, guest::addr target, const char* name, guest::Handler, uint32_t arg_bytes);
    // Continues at guest code of ours; what the expected instructions did is up to that code.
    void jump(guest::addr where, std::string_view expected, guest::addr code);

    bool apply(std::string& error) const;

private:
    enum class Kind { Bytes, Before, Instead, Call };
    struct Change {
        Kind kind;
        guest::addr where;
        std::vector<uint8_t> expected, bytes;
        const char* name = "";
        guest::Handler handler = nullptr;
        uint32_t arg_bytes = 0;
        guest::addr* original = nullptr;
    };
    std::vector<Change> changes_;
};
std::vector<uint8_t> bytes_of(std::string_view hex);
guest::addr place_code(std::string_view hex);     // executable guest memory with this content
} // namespace xmn::game
