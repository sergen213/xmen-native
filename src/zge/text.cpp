#include "zge/text.h"
#include <cstring>

namespace xmn::zge {
char* copy_text(char* to, const char* from) {
    // Byte by byte from the front: the original may be given overlapping texts.
    for (char* at = to; (*at++ = *from++);) {}
    return to;
}
char* copy_part(char* to, const char* from, uint32_t count) {
    std::strncpy(to, from, count);
    to[count] = 0;
    return to;
}
char* append_text(char* to, const char* from) { std::memcpy(to + std::strlen(to), from, std::strlen(from) + 1); return to; }
uint32_t text_length(const char* text) { return uint32_t(std::strlen(text)); }
char* to_upper_case(char* text) {
    for (char* p = text; *p; ++p) if (*p >= 'a' && *p <= 'z') *p -= 'a' - 'A';
    return text;
}
} // namespace xmn::zge
