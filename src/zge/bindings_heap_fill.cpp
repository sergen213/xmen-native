// The places of the original where memory of the engine is taken, for XMN_ENGINE_HEAP_FILL (see memory.h). Installed only while it is set.
#include "core/log.h"
#include "zge/memory.h"
#include <map>

namespace xmn::zge {
namespace {
using guest::ref;

// The pool of a class is inlined into the original: after `if (!unused) grow();` every take reaches `at`, where the element is still
// the pool's first. pool 0: it is in ebp or ebx.
struct Site { addr at; addr pool; const char* code; };
constexpr Site kTakes[] = {
    {0x409ac3, 0x4ab0e8c, "a1ac0eab04"}, {0x409eae, 0x4ab0eb0, "8b35d00eab04"}, {0x409f23, 0x4ab0814, "a13408ab04"},
    {0x40aedd, 0x4ab0ed4, "a1f40eab04"}, {0x40b941, 0x4ab0838, "8b3d5808ab04"}, {0x40ba54, 0x4ab1060, "8b3d8010ab04"},
    {0x42024e, 0x4ab1128, "568b354811ab04"}, {0x431458, 0x4ab0ed4, "a1f40eab04"}, {0x43bc77, 0x4ab0e8c, "a1ac0eab04"},
    {0x43bd67, 0x4ab114c, "8b0d6c11ab04"}, {0x43bdef, 0x4ab0e8c, "a1ac0eab04"}, {0x43d9e3, 0x4ab0e68, "8b0d880eab04"},
    {0x44dd83, 0x4ab1104, "a12411ab04"}, {0x44ddd3, 0x4ab114c, "a16c11ab04"}, {0x44de03, 0x4ab12b4, "a1d412ab04"},
    {0x44de33, 0x4ab1170, "a19011ab04"}, {0x44e783, 0x4ab126c, "a18c12ab04"}, {0x44e821, 0x4ab1200, "a12012ab04"},
    {0x44eb0b, 0x4ab1224, "8b354412ab04"}, {0x44ebeb, 0x4ab1194, "8b35b411ab04"}, {0x44edc0, 0x4ab11b8, "8b35d811ab04"},
    {0x44ef50, 0x4ab10e0, "8b350011ab04"}, {0x45e356, 0x4ab1248, "8b0d6812ab04"}, {0x46b95c, 0x4ab1088, "578b3da810ab04"},
    {0x46b9db, 0x4ab1290, "8b35b012ab04"}, {0x46ba34, 0x4ab1170, "8b359011ab04"}, {0x474e09, 0x4ab0ac0, "a1e00aab04"},
    {0x475264, 0x4ab085c, "a17c08ab04"}, {0x479218, 0x4ab0b74, "a1940bab04"}, {0x4793bc, 0x4ab0d90, "a1b00dab04"},
    {0x48694f, 0x4ab12e4, "8b150413ab04"}, {0x486bc3, 0x4ab12e4, "8b2d0413ab04"}, {0x4908d8, 0x4ab0cdc, "a1fc0cab04"},
    {0x4909bc, 0x4ab0d00, "a1200dab04"}, {0x490b63, 0x4ab0e20, "a1400eab04"}, {0x490dbf, 0x4ab0934, "8b0d5409ab04"},
    {0x490f28, 0x4ab0e44, "a1640eab04"}, {0x49104b, 0x4ab0c70, "a1900cab04"}, {0x49120a, 0x4ab0d48, "a1680dab04"},
    {0x49136a, 0x4ab0a9c, "a1bc0aab04"}, {0x491488, 0x4ab0d24, "a1440dab04"}, {0x4915ec, 0x4ab09c4, "a1e409ab04"},
    {0x49179b, 0x4ab0b98, "a1b80bab04"}, {0x49191b, 0x4ab0bbc, "a1dc0bab04"}, {0x491b4c, 0x4ab0b50, "8b0d700bab04"},
    {0x491c9b, 0x4ab0c28, "a1480cab04"}, {0x491dab, 0x4ab0c04, "a1240cab04"}, {0x491ebb, 0x4ab0be0, "a1000cab04"},
    {0x491fc8, 0x4ab0ae4, "a1040bab04"}, {0x492206, 0x4ab0b2c, "8b354c0bab04"}, {0x4923f6, 0x4ab0b08, "8b35280bab04"},
    {0x49253c, 0x4ab0a78, "a1980aab04"}, {0x4926f7, 0x4ab0db4, "a1d40dab04"}, {0x49280c, 0x4ab0dd8, "a1f80dab04"},
    {0x492918, 0x4ab0a0c, "a12c0aab04"}, {0x492aaa, 0x4ab0910, "a13009ab04"}, {0x492b58, 0x4ab0880, "a1a008ab04"},
    {0x492d66, 0x4ab0a30, "a1500aab04"}, {0x49342c, 0x4ab097c, "a19c09ab04"}, {0x493721, 0x4ab0c94, "a1b40cab04"},
    {0x493b21, 0x4ab0a54, "a1740aab04"}, {0x493ba3, 0x4ab08a4, "568b35c408ab04"}, {0x493df9, 0x4ab0c4c, "a16c0cab04"},
    {0x4941d5, 0x4ab1308, "a12813ab04"}, {0x4945e2, 0x4ab0dfc, "8b351c0eab04"}, {0x494690, 0x4ab08c8, "568b35e808ab04"},
    {0x49483e, 0x4ab085c, "a17c08ab04"}, {0x49496c, 0x4ab0cb8, "a1d80cab04"}, {0x494aec, 0x4ab0d6c, "a18c0dab04"},
    {0x494c84, 0x4ab09a0, "a1c009ab04"}, {0x494def, 0x4ab0958, "a17809ab04"}, {0x494f91, 0x4ab09e8, "a1080aab04"},
    {0x495113, 0x4ab0f64, "a1840fab04"}, {0x495183, 0x4ab103c, "a15c10ab04"}, {0x495243, 0x4ab0ff4, "a11410ab04"},
    {0x49541f, 0x4ab0fd0, "a1f00fab04"}, {0x4bbf59, 0x4ab0fac, "a1cc0fab04"}, {0x4cb33f, 0x8bd800, "8b0d20d88b00"},
    {0x4cb3ef, 0x8bd824, "8b0d44d88b00"}, {0x50da73, 0x8cb298, "a1b8b28c00"}, {0x51b2e3, 0x8cb4d4, "a1f4b48c00"},
    {0x51bab3, 0x8cb5b8, "a1d8b58c00"}, {0x51bb03, 0x8cb5dc, "a1fcb58c00"}, {0x51bb53, 0x8cb600, "a120b68c00"},
    {0x51bba3, 0x8cb624, "a144b68c00"}, {0x51bbf3, 0x8cb66c, "a18cb68c00"}, {0x51bc43, 0x8cb690, "a1b0b68c00"},
    {0x51bc93, 0x8cb6b4, "a1d4b68c00"}, {0x52cb23, 0x8cc704, "a124c78c00"}, {0x52cd23, 0x8cc728, "a148c78c00"},
    {0x52d223, 0x8cc74c, "a16cc78c00"}, {0x52d463, 0x8cc794, "a1b4c78c00"}, {0x52d6c3, 0x8cc7b8, "a1d8c78c00"},
    {0x52d8b3, 0x8cc7dc, "a1fcc78c00"}, {0x52d943, 0x8cc800, "a120c88c00"}, {0x52da43, 0x8cc824, "a144c88c00"},
    {0x52e433, 0x8cc850, "a170c88c00"}, {0x52ec13, 0x8cc88c, "a1acc88c00"}, {0x52f003, 0x8cc8f8, "a118c98c00"},
    {0x52f053, 0x8cc91c, "a13cc98c00"}, {0x52f113, 0x8cc940, "a160c98c00"}, {0x52fa13, 0x8cc96c, "a18cc98c00"},
    {0x52fbf3, 0x8cc990, "a1b0c98c00"}, {0x530e13, 0x8cc9b4, "a1d4c98c00"}, {0x532a13, 0x8cca30, "a150ca8c00"},
    {0x532fc3, 0x8cca9c, "a1bcca8c00"}, {0x533293, 0x8ccac0, "a1e0ca8c00"}, {0x533933, 0x8ccae4, "a104cb8c00"},
    {0x533c33, 0x8ccb08, "a128cb8c00"}, {0x533e23, 0x8ccb2c, "a14ccb8c00"}, {0x534493, 0x8ccb50, "a170cb8c00"},
    {0x534803, 0x8ccb74, "a194cb8c00"}, {0x534b63, 0x8ccb98, "a1b8cb8c00"}, {0x534db3, 0x8ccbbc, "a1dccb8c00"},
    {0x535013, 0x8ccbf8, "a118cc8c00"}, {0x5356f3, 0x8ccc58, "a178cc8c00"}, {0x535853, 0x8ccc7c, "a19ccc8c00"},
    {0x535953, 0x8cccd0, "a1f0cc8c00"}, {0x535fb3, 0x8ccd00, "a120cd8c00"}, {0x5360d3, 0x8ccd48, "a168cd8c00"},
    {0x536123, 0x8ccd6c, "a18ccd8c00"}, {0x536803, 0x8ccdf0, "a110ce8c00"}, {0x536973, 0x8cce14, "a134ce8c00"},
    {0x53fb53, 0x8cd22c, "a14cd28c00"}, {0x53fba3, 0x8cd250, "a170d28c00"}, {0x53fbf3, 0x8cd274, "a194d28c00"},
    {0x53fc43, 0x8cd298, "a1b8d28c00"}, {0x53fc93, 0x8cd2bc, "a1dcd28c00"}, {0x53fce3, 0x8cd304, "a124d38c00"},
    {0x53fd33, 0x8cd328, "a148d38c00"}, {0x53fd83, 0x8cd34c, "a16cd38c00"}, {0x53fdd3, 0x8cd370, "a190d38c00"},
    {0x53fe23, 0x8cd394, "a1b4d38c00"}, {0x53fe73, 0x8cd3b8, "a1d8d38c00"}, {0x53fec3, 0x8cd3dc, "a1fcd38c00"},
    {0x53ff13, 0x8cd400, "a120d48c00"}, {0x53ff63, 0x8cd424, "a144d48c00"}, {0x53ffb3, 0x8cd448, "a168d48c00"},
    {0x540003, 0x8cd46c, "a18cd48c00"}, {0x540053, 0x8cd490, "a1b0d48c00"}, {0x5400a3, 0x8cd4b4, "a1d4d48c00"},
    {0x5400f3, 0x8cd4d8, "a1f8d48c00"}, {0x540143, 0x8cd4fc, "a11cd58c00"}, {0x540193, 0x8cd520, "a140d58c00"},
    {0x5401e3, 0x8cd544, "a164d58c00"}, {0x540233, 0x8cd568, "a188d58c00"}, {0x540283, 0x8cd58c, "a1acd58c00"},
    {0x5402d3, 0x8cd5b0, "a1d0d58c00"}, {0x540323, 0x8cd5d4, "a1f4d58c00"}, {0x540373, 0x8cd5f8, "a118d68c00"},
    {0x5403c3, 0x8cd61c, "a13cd68c00"}, {0x540413, 0x8cd640, "a160d68c00"}, {0x540463, 0x8cd664, "a184d68c00"},
    {0x5404b3, 0x8cd688, "a1a8d68c00"}, {0x540503, 0x8cd6ac, "a1ccd68c00"}, {0x540553, 0x8cd6d0, "a1f0d68c00"},
    {0x5405a3, 0x8cd6f4, "a114d78c00"}, {0x5405f3, 0x8cd718, "a138d78c00"}, {0x540643, 0x8cd73c, "a15cd78c00"},
    {0x540693, 0x8cd760, "a180d78c00"}, {0x5406e3, 0x8cd784, "a1a4d78c00"}, {0x540733, 0x8cd7a8, "a1c8d78c00"},
    {0x540783, 0x8cd7cc, "a1ecd78c00"}, {0x5407d3, 0x8cd7f0, "a110d88c00"}, {0x540823, 0x8cd814, "a134d88c00"},
    {0x540873, 0x8cd838, "a158d88c00"}, {0x5408c3, 0x8cd85c, "a17cd88c00"}, {0x540913, 0x8cd880, "a1a0d88c00"},
    {0x540963, 0x8cda78, "a198da8c00"}, {0x5409b3, 0x8cda9c, "a1bcda8c00"}, {0x540a03, 0x8cdac0, "a1e0da8c00"},
    {0x540a53, 0x8cdae4, "a104db8c00"}, {0x540aa3, 0x8cdb08, "a128db8c00"}, {0x540af3, 0x8cdb2c, "a14cdb8c00"},
    {0x540b43, 0x8cdb50, "a170db8c00"}, {0x540b93, 0x8cdb74, "a194db8c00"}, {0x540be3, 0x8cdb98, "a1b8db8c00"},
    {0x540c33, 0x8cdbbc, "a1dcdb8c00"}, {0x540c83, 0x8cdbe0, "a100dc8c00"}, {0x540cd3, 0x8cdc04, "a124dc8c00"},
    {0x540d23, 0x8cdc28, "a148dc8c00"}, {0x540d73, 0x8cdc4c, "a16cdc8c00"}, {0x540dc3, 0x8cdc70, "a190dc8c00"},
    {0x540e13, 0x8cdc94, "a1b4dc8c00"}, {0x540e63, 0x8cdcb8, "a1d8dc8c00"}, {0x540eb3, 0x8cdcdc, "a1fcdc8c00"},
    {0x540f03, 0x8cdd00, "a120dd8c00"}, {0x540f53, 0x8cdd24, "a144dd8c00"}, {0x540fa3, 0x8cdd48, "a168dd8c00"},
    {0x540ff3, 0x8cdd6c, "a18cdd8c00"}, {0x541043, 0x8cdd90, "a1b0dd8c00"}, {0x541093, 0x8cddb4, "a1d4dd8c00"},
    {0x5410e3, 0x8cddd8, "a1f8dd8c00"}, {0x541293, 0x8cd2e0, "568b3500d38c00"}, {0x5a3e23, 0x8d0714, "a134078d00"},
    {0x5a3ea5, 0x0, "8b45208b08"}, {0x5b2f63, 0x8d5a08, "a1285a8d00"}, {0x5b48d4, 0x0, "8b43208b08"},
    {0x5b86c3, 0x8d5b98, "a1b85b8d00"}, {0x5b93d3, 0x8d5bc0, "a1e05b8d00"}, {0x5ba043, 0x8d5be4, "a1045c8d00"},
    {0x5ba1b3, 0x8d5c08, "a1285c8d00"}, {0x5baac3, 0x8d5c3c, "a15c5c8d00"}, {0x5bb773, 0x8d5e20, "a1405e8d00"},
    {0x5bba33, 0x8d5e44, "a1645e8d00"}, {0x5bcb13, 0x8d5e68, "a1885e8d00"}, {0x5bd2f3, 0x8d5e8c, "a1ac5e8d00"},
    {0x5bd583, 0x8d5eb0, "a1d05e8d00"}, {0x5bdc03, 0x8d5ed4, "a1f45e8d00"}, {0x5bdea3, 0x8d5ef8, "a1185f8d00"},
    {0x5be2b3, 0x8d5f1c, "a13c5f8d00"}, {0x5be403, 0x8d5f40, "a1605f8d00"}, {0x5be793, 0x8d5f6c, "a18c5f8d00"},
    {0x5be823, 0x8d5f90, "a1b05f8d00"}, {0x5bef93, 0x8d5fb4, "a1d45f8d00"}, {0x5bfd83, 0x8d5fd8, "a1f85f8d00"},
    {0x5bfee3, 0x8d5ffc, "a11c608d00"}, {0x5c0043, 0x8d6020, "a140608d00"}, {0x5c00e3, 0x8d6044, "a164608d00"},
    {0x5c0373, 0x8d6068, "a188608d00"}, {0x5c0653, 0x8d608c, "a1ac608d00"}, {0x5c0703, 0x8d60b0, "a1d0608d00"},
    {0x5e5453, 0x8d7fc0, "a1e07f8d00"}, {0x5e5887, 0x8d7fc0, "8b0de07f8d00"}, {0x5e5983, 0x8d7fe4, "a104808d00"},
    {0x5e5b63, 0x8d8008, "a128808d00"}, {0x5e5bd7, 0x8d8008, "8b3528808d00"}, {0x5e5d83, 0x8d8074, "a194808d00"},
    {0x5e60d3, 0x8d8098, "8b0db8808d00"}, {0x5e6263, 0x8d80bc, "8b0ddc808d00"}, {0x5e6379, 0x8d80e0, "8b0424568b3500818d00"},
    {0x5e6419, 0x8d8104, "8b0424568b3524818d00"}, {0x5e67d0, 0x8d8128, "8b0d48818d00"}, {0x5e6979, 0x8d814c, "8b0d6c818d00"},
    {0x5e6a1b, 0x8d8170, "8b0d90818d00"}, {0x5e6e55, 0x8d8194, "8b0db4818d00"}, {0x5e6fbf, 0x8d81b8, "8b0dd8818d00"},
    {0x5e704b, 0x8d81dc, "8b0dfc818d00"}, {0x5e70db, 0x8d8200, "8b0d20828d00"}, {0x5e784f, 0x8d8224, "8b0d44828d00"},
    {0x5e793f, 0x8d8248, "8b54240c8b0d68828d00"}, {0x5e7a1a, 0x8d826c, "8b0d8c828d00"}, {0x5e7aa7, 0x8d8290, "8b0db0828d00"},
    {0x5e7b2b, 0x8d82b4, "8b0dd4828d00"}, {0x5e7ba7, 0x8d82d8, "8b0df8828d00"}, {0x5e7eb2, 0x8d82fc, "8b0d1c838d00"},
    {0x5e80e7, 0x8d8320, "8b0d40838d00"}, {0x5e8263, 0x8d8344, "a164838d00"}, {0x5e8609, 0x8d8368, "8b0d88838d00"},
    {0x5e86ec, 0x8d838c, "8b0dac838d00"}, {0x5e884b, 0x8d83b0, "8b0dd0838d00"}, {0x5e89b9, 0x8d83d4, "8b0df4838d00"},
    {0x5e8d1d, 0x8d83f8, "8b0d18848d00"}, {0x5e8def, 0x8d841c, "8b0d3c848d00"}, {0x5e9156, 0x8d8440, "8b0d60848d00"},
    {0x5e935f, 0x8d8464, "8b0d84848d00"}, {0x5e961b, 0x8d8488, "8b0da8848d00"}, {0x5e9814, 0x8d84ac, "8b0dcc848d00"},
    {0x5e9cc2, 0x8d84d4, "8b0df4848d00"}, {0x5e9e2c, 0x8d84f8, "8b0d18858d00"}, {0x5e9ecc, 0x8d851c, "8b353c858d00"},
    {0x5e9ff2, 0x8d8540, "8b0d60858d00"}, {0x5ea099, 0x8d8564, "8b0d84858d00"}, {0x5ea2b5, 0x8d8588, "8b0da8858d00"},
    {0x5ea3a8, 0x8d85ac, "8b35cc858d00"}, {0x5ea4bc, 0x8d85d0, "8b35f0858d00"}, {0x5eb953, 0x8d8618, "568b74240c"},
    {0x5eba73, 0x8d863c, "568b74240c"}, {0x5ebbb3, 0x8d8660, "568b74240c"}, {0x5ebd13, 0x8d8684, "568b74240c"},
    {0x5ebe24, 0x8d86a8, "5355568b35c8868d00"}, {0x5ebf93, 0x8d86cc, "568b74240c"}, {0x5ec034, 0x8d86f0, "568b3510878d00"},
    {0x5ec123, 0x8d8714, "568b3534878d00"}, {0x5ec334, 0x8d8738, "53568b3558878d00"}, {0x5ec473, 0x8d875c, "53568b357c878d00"},
    {0x5ec5a3, 0x8d8780, "568b35a0878d00"}, {0x5ec773, 0x8d87a4, "568b35c4878d00"}, {0x5ecc2f, 0x8d87c8, "8b0de8878d00"},
    {0x5eec9e, 0x8d87ec, "8b0d0c888d00"}, {0x5eed9e, 0x8d8810, "8b0d30888d00"}, {0x5eee90, 0x8d8834, "8b0d54888d00"},
    {0x5ef078, 0x8d8858, "8b3578888d00"}, {0x5fe836, 0x8d887c, "8b0d9c888d00"}, {0x5fefa7, 0x8d997c, "8b359c998d00"},
    {0x61268b, 0x8ddad0, "8b0df0da8d00"},
};
std::map<addr, const Site*> g_sites;                     // by the address at which the hooked code goes on

void fill_class_element(const guest::Call& c) {
    const Site& s = *g_sites.find(c.r.eip)->second;
    const addr pool = s.pool ? s.pool : s.at == 0x5a3ea5 ? c.r.ebp : c.r.ebx;
    ClassPool& p = ref<ClassPool>(pool);
    fill_unset(static_cast<char*>(p.unused.get()) + 4, p.stride - 4); // the first word is the list's
}
// Both ends of the heap leave with eax at the header of the new block.
void fill_heap_block(guest::Call& c) {
    auto* const b = guest::ptr<UsedBlock>(c.r.eax);
    fill_unset(b + 1, b->region + b->size - guest::to_guest(b + 1));
}
void fill_pool_element(guest::Call& c) { fill_unset(guest::ptr(c.r.eax + 16), ref<Pool>(c.r.esi).bytes); } // eax: the list's link
void fill_menu_block(guest::Call& c) { fill_unset(guest::ptr(c.r.eax + 16), ref<addr>(c.r.eax) - c.r.eax - 16); } // eax: the header
// The menu scripts' allocator, before it looks into its four pools of small blocks (ecx: the allocator).
void fill_script_block(guest::Call& c) {
    for (uint32_t i = 0; i < 4; ++i)
        if (const addr first = ref<addr>(c.r.ecx + 0x14 + 16 * i)) {
            fill_unset(guest::ptr(first + 4), 60);       // blocks of 64 bytes, the first word is the list's
            return;
        }
}
std::vector<uint8_t> bytes_of(std::string_view hex) {
    const auto digit = [](char c) { return uint8_t(c <= '9' ? c - '0' : c - 'a' + 10); };
    std::vector<uint8_t> out;
    for (size_t i = 0; i + 1 < hex.size(); i += 2) out.push_back(uint8_t(digit(hex[i]) << 4 | digit(hex[i + 1])));
    return out;
}
addr hook_checked(addr at, std::string_view code, const char* name, guest::Handler h) {
    const std::vector<uint8_t> expected = bytes_of(code);
    const addr original = std::memcmp(guest::ptr(at), expected.data(), expected.size()) == 0 ? guest::hook_before(at, name, h, uint32_t(expected.size())) : 0;
    if (!original) log::error(log::Cat::Compat, "XMN_ENGINE_HEAP_FILL: the code at {:#x} differs, {} leaves memory unfilled", at, name);
    return original;
}
} // namespace

void hook_heap_fill() {
    if (engine_heap_fill < 0) return;
    hook_checked(0x40bf1d, "83c0105bc21800", "fill zge::Heap.allocate", &fill_heap_block);
    hook_checked(0x40c153, "83c0105b59c20400", "fill zge::Heap.allocate_high", &fill_heap_block);
    hook_checked(0x46297f, "83c0105ec3", "fill zge::Pool.take", &fill_pool_element);
    hook_checked(0x485f5d, "83c0105bc3", "fill menus::Memory::take", &fill_menu_block);
    hook_checked(0x610e61, "33f68d5114", "fill sidecar::ScriptAllocator::take", &fill_script_block);
    for (const Site& s : kTakes)
        if (const addr original = hook_checked(s.at, s.code, "fill zge::ClassPool.take", [](guest::Call& c) { fill_class_element(c); })) g_sites[original] = &s;
    log::info(log::Cat::Compat, "XMN_ENGINE_HEAP_FILL: memory of the engine starts as {:02x}", engine_heap_fill);
}
} // namespace xmn::zge
