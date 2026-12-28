// Words that the original reads before it sets them (docs/parity.md). The rewritten functions use one value for each; here the
// original's own code does the same, for XMN_PORT=original and check. All of it is code in the guest, not a call to us, so that a
// comparison can follow a function through it.
#include "game/internal.h"
#include <string>

namespace xmn::game {
namespace {
// The bytes at `where` become a jump to `before` + those bytes + a jump back.
void add_before(Plan& plan, guest::addr where, std::string_view expected, const std::string& before) {
    const std::string code = before + std::string(expected) + "e900000000";
    const guest::addr stub = place_code(code);
    const guest::addr end = stub + guest::addr(code.size() / 2);
    guest::ref<uint32_t>(end - 4) = where + guest::addr(expected.size() / 2) - end;
    plan.jump(where, expected, stub);
}
} // namespace

void plan_leftovers(Plan& plan) {
    // The direction of Storm's lightning = 0 (on the stack, in front of its first use; the bytes are two x87 instructions).
    add_before(plan, 0x5a697f, "d9442424d84c2424", "c744241c00000000" "c744242000000000" "c744242400000000");
}
} // namespace xmn::game
