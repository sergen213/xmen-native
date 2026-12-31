// Words that the original reads before it sets them (docs/parity.md). The rewritten functions set each one in their constructor; here
// the original's own code does the same, for XMN_PORT=original and check. All of it is code in the guest, not a call to us, so that a
// comparison can follow a function through it.
#include "game/internal.h"
#include <cmath>
#include <string>

namespace xmn::game {
namespace {
std::string dword(uint32_t v) {
    constexpr char kDigits[] = "0123456789abcdef";
    std::string s;
    for (int i = 0; i < 4; ++i, v >>= 8) s += {kDigits[v >> 4 & 15], kDigits[v & 15]};
    return s;
}
// mov [reg + at], value; reg: the second byte of the instruction (0x80 eax, 0x81 ecx, 0x86 esi)
std::string set(const char* reg, uint32_t at, uint32_t value) { return std::string("c7") + reg + dword(at) + dword(value); }
// The bytes at `where` become a jump to `before` + those bytes + a jump back.
void add_before(Plan& plan, guest::addr where, std::string_view expected, const std::string& before, bool returns = false) {
    const std::string code = before + std::string(expected) + (returns ? "" : "e900000000");
    const guest::addr stub = place_code(code);
    if (!returns) {
        const guest::addr end = stub + guest::addr(code.size() / 2);
        guest::ref<uint32_t>(end - 4) = where + guest::addr(expected.size() / 2) - end;
    }
    plan.jump(where, expected, stub);
}
void power_in_place(double* base_and_exponent) { base_and_exponent[0] = std::pow(base_and_exponent[0], base_and_exponent[1]); }
} // namespace

void plan_leftovers(Plan& plan) {
    // The original's pow is that of our functions (zge::power): msvcr71's differs in the last bit, once in a thousand calls.
    // sub esp,16; fstp [esp+8]; fstp [esp]; push esp; call power_in_place; fld [esp+4]; add esp,20; ret
    const guest::addr power = place_code("83ec10" "dd5c2408" "dd1c24" "54" "e800000000" "dd442404" "83c414" "c3");
    guest::ref<uint32_t>(power + 12) = guest::cdecl_thunk<&power_in_place>("power_in_place") - (power + 16);
    plan.jump(0x775e38, "ff2598a27a00", power);
    // The low bits of the form of a material's rows (chunk "MTLT") = 0: ecx holds a word that nothing set (not at the entry, which is bound).
    add_before(plan, 0x46c173, "83e13f0bc1", "33c9");
    // heroes::FuryPicture: without a turning animation the sampled turn = 0 (its place is made there), and the fourth number
    // of the place of a new picture = 0.
    add_before(plan, 0x5a9180, "d9451433ff", "c744243000000000" "c744243400000000" "c744243800000000" "c744243c00000000");
    add_before(plan, 0x5a97d9, "8b1554d98200", "c744242000000000");
    // heroes::follow_locator: the place = 0 before it is read from the other object (mov [esp+0x20..0x2c]).
    add_before(plan, 0x5b570e, "8b462c8b780c", "c744242000000000" "c744242400000000" "c744242800000000" "c744242c00000000");
    // heroes::GameCamera::show_menu: the fourth numbers of the box of the menus' level = 0 (mov [esp+0x4c] and [esp+0x5c]).
    add_before(plan, 0x5c1bf2, "8b0dacf3aa04", "c744244c00000000" "c744245c00000000");
    // heroes::ActionEvent::fire_advance: the two places of the new task = 0 where nothing is copied into them.
    std::string places;
    for (uint32_t at = 0x10; at < 0x30; at += 4) places += "c74424" + dword(at).substr(0, 2) + dword(0);
    add_before(plan, 0x5e610b, "8bf98b4728", places);
    // sounds::Bus::level: the smallest number that is not 0 (eax: the new bus).
    add_before(plan, 0x479b0c, "f30f100544098000", set("80", 0x04, 0x00800000));
    // menus::MessageDisplay::input_pause = 115 (esi).
    add_before(plan, 0x61af18, "c706a0267d00", "c6864000000073");
    // world::AIDefinition::looks_around = 1 (esi).
    add_before(plan, 0x511ce7, "bf01000000", set("86", 0x3b0, 1));
    // world::IdleAction: limited = 1, time = 0 (eax: the new action; the bytes end with the return).
    add_before(plan, 0x4d537e, "c7003cdc7a00c3", set("80", 0x08, 1) + set("80", 0x04, 0), true);
    // world::Mobile: the place of the flying sound = 0 (eax: the new memory).
    add_before(plan, 0x4fe4a1, "8b4c24088b542404", set("80", 0xf0, 0) + set("80", 0xf4, 0) + set("80", 0xf8, 0));
    // The direction of Storm's lightning = 0 (on the stack, in front of its first use; the bytes are two x87 instructions).
    add_before(plan, 0x5a697f, "d9442424d84c2424", "c744241c00000000" "c744242000000000" "c744242400000000");
    // heroes::IceBeam::last_ice = 0 (ecx).
    add_before(plan, 0x59ef41, "8bf1894610", set("81", 0x60, 0) + set("81", 0x64, 0) + set("81", 0x68, 0));
    // The heroes' flags_504 = 0 (ecx).
    add_before(plan, 0x5d48d6, "68bc07800050", set("81", 0x504, 0));
    add_before(plan, 0x5d8686, "6850b27a0050", set("81", 0x504, 0));
    add_before(plan, 0x5dcb26, "6860b27a0050", set("81", 0x504, 0));
    // The Iceman's frozen pose: all rotation keys 0 (esi: the Iceman, edi: how many, 8 bytes each).
    // pushad; mov ebx,[esi+0x13fc]; mov ecx,edi; do { mov [ebx],0; mov [ebx+4],0; add ebx,8 } while (--ecx); popad
    add_before(plan, 0x5d46ab, "8d8e08140000", "608b9efc13000089f9c70300000000c743040000000083c3084975ed61");
    // heroes::IceTrail::is_held, backwards (edx: the piece, 94 in all): before the first one comes the last one.
    // je forwards; dec edx; jns on; mov edx,93; jmp on
    const guest::addr ring = place_code("0f8400000000" "4a" "7905" "ba5d000000" "e900000000");
    guest::ref<uint32_t>(ring + 2) = 0x5a9e30 - (ring + 6);
    guest::ref<uint32_t>(ring + 15) = 0x5a9e38 - (ring + 19);
    plan.jump(0x5a9e2b, "74034aeb08", ring);
    // heroes::Wolverine::hit: the last victim is known by its serial number, not by its address.
    // mov edx,[esp+4]; if (edx) edx = [edx+0x10]
    const guest::addr hit = place_code("8b542404" "85d2" "7403" "8b5210" "3991240f0000" "e900000000");
    guest::ref<uint32_t>(hit + 18) = 0x5daeb4 - (hit + 22);
    plan.jump(0x5daeaa, "8b5424043991240f0000", hit);
    // heroes::WolverineCommands::strike, the same: ecx = eax ? [eax+0x10] : 0, in front of the comparison and of the store.
    const std::string serial = "89c1" "85c9" "7403" "8b4910";
    const guest::addr compared = place_code(serial + "398e0c090000" "e900000000"), stored = place_code(serial + "898e0c090000" "e900000000");
    guest::ref<uint32_t>(compared + 16) = 0x59c34a - (compared + 20);
    guest::ref<uint32_t>(stored + 16) = 0x59c384 - (stored + 20);
    plan.jump(0x59c344, "39860c090000", compared);
    plan.jump(0x59c37e, "89860c090000", stored);
    // zge::Birth::angle = 0 (at +0x48 of the record on the stack), in front of the calls that hand the record on without it: a plain start,
    // a row, a place on a skeleton and a place given from outside. With leftovers there, flames are turned by a chance angle.
    add_before(plan, 0x4445cb, "8d54241852", "c784246000000000000000");
    add_before(plan, 0x444e04, "8d4424105056", "c744245800000000");
    add_before(plan, 0x5baa94, "8d4c24485157", "c784249000000000000000");
    add_before(plan, 0x5ba8b7, "8d54242c52", "c784247400000000000000");
    // Kept fields of three class pools start at 0 in a new chunk (esi: the pool, eax: the chunk, after the list is linked).
    // mov [edx],0 comes first; then for pool 0x8cca30 the three numbers at +0x20 of every element, for 0x8cca9c the one at +0x38,
    // for 0x8d0714 the one at +0x50 (the first form of a bolt of lightning is chosen by flags that are set only after it).
    const std::string start = "608b58040fb74e120fb75614";   // pushad; ebx: first element, ecx: how many, edx: from one to the next
    const std::string to = "81fe30ca8c00" "751c" "c7432000000000" "c7432400000000" "c7432800000000" "01d3" "49" "75e6" "eb14";
    const std::string at = "81fe9cca8c00" "750c" "c7433800000000" "01d3" "49" "75f4";
    const std::string flags = "81fe14078d00" "750c" "c7435000000000" "01d3" "49" "75f4";
    const guest::addr stub = place_code("c70200000000" + start + to + at + flags + "61e900000000");
    const guest::addr end = stub + guest::addr((6 + start.size() / 2 + to.size() / 2 + at.size() / 2 + flags.size() / 2 + 6));
    guest::ref<uint32_t>(end - 4) = 0x4098be - end;
    plan.jump(0x4098b8, "c70200000000", stub);
}
} // namespace xmn::game
