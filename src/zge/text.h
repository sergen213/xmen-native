#pragma once
// Text helpers of the engine. Texts are bytes that end with 0.
#include <cstdint>

namespace xmn::zge {
char* copy_text(char* to, const char* from);           // returns `to`
char* copy_part(char* to, const char* from, uint32_t count); // at most count characters; to[count] always becomes 0
char* append_text(char* to, const char* from);
uint32_t text_length(const char*);

char* to_upper_case(char* text);                         // a to z, in place, as _strupr in the "C" locale; gives the text
// Everything in the data files is found by this number: ELF hash with 28 bits, upper and lower case are the same.
// `start` continues the number of a text that stands in front; 0 for a whole name.
constexpr uint32_t name_hash(uint32_t start, const char* text) {
    uint32_t h = start;
    for (; *text; ++text) {
        const auto c = uint8_t(*text);
        h = (h << 4) + (c >= 'a' && c <= 'z' ? c - 0x20u : c);
        const uint32_t top = h & 0xf0000000;
        h = (h ^ top >> 24) & ~top;
    }
    return h;
}
} // namespace xmn::zge
