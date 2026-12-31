#pragma once
// What the game takes from its C library (msvcr71, Visual C++ .NET 2003) where glibc and the C++ library give other results: last digits of
// arc functions, printf, scanf, the order of qsort among equal elements. All are compared with msvcr71 itself on many inputs.
#include <cstddef>
#include <cstdint>
#include <utility>

namespace xmn::c_library {

// The C library's pow is not here: its results are those of its own SSE2 routine (zge::original::power).
// ---- math, in the precision that the calling thread's x87 control word sets -------------------------------------------------------------
long double arc_cosine(long double x);
long double arc_sine(long double x);

// ---- texts --------------------------------------------------------------------------------------------------------------------------------
// printf: `values` is the argument list of a 32-bit caller, one word each, two for a double or a 64-bit number; a text is given by its
// address, which must lie below 4 GiB. Returns the length of the text.
int format(char* to, const char* format, const uint32_t* values);
// _vsnprintf: at most `room` characters, closed by a 0 only if that still fits. -1: the text is longer than the room.
int format(char* to, size_t room, const char* format, const uint32_t* values);
// sscanf for a format with one conversion: %d %i %u %o %x %f. 1: stored; 0: the text is no number; -1: the text is empty.
int scan(const char* text, const char* format, void* to);
// printf of one word, or of one double
inline int format_word(char* to, const char* form, uint32_t value) { return format(to, form, &value); }
inline int format_number(char* to, const char* form, double value) {
    uint32_t words[2];
    __builtin_memcpy(words, &value, sizeof words);
    return format(to, form, words);
}
double to_number(const char* text, const char** end);   // strtod: decimal only, the exponent may begin with d

// ---- rand and srand: one sequence for each thread, which starts as after srand(1); 0 to 32767
int32_t random_number();
void seed_random(uint32_t seed);

// ---- characters in the "C" locale --------------------------------------------------------------------------------------------------------
inline bool is_space(int c) { return c == ' ' || (c >= '\t' && c <= '\r'); }
inline bool is_digit(int c) { return c >= '0' && c <= '9'; }
inline bool is_letter_or_digit(int c) { return is_digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

// ---- qsort --------------------------------------------------------------------------------------------------------------------------------
namespace detail {
inline void swap_elements(char* a, char* b, size_t size) {
    if (a != b)
        while (size--) std::swap(*a++, *b++);
}
} // namespace detail
// compare(a, b) as with qsort. The order of equal elements is that of the original's: quicksort around the middle of three, pieces of up to
// eight elements by moving the largest to the end.
template <class Compare> void sort(void* first, size_t count, size_t size, Compare&& compare) {
    using detail::swap_elements;
    if (count < 2 || !size) return;
    struct Piece { char* low; char* high; } waiting[30];
    int pieces = 0;
    char* low = static_cast<char*>(first);
    char* high = low + size * (count - 1);
    for (;;) {
        const size_t elements = size_t(high - low) / size + 1;
        if (elements <= 8) {
            for (char* end = high; end > low; end -= size) {
                char* largest = low;
                for (char* p = low + size; p <= end; p += size)
                    if (compare(p, largest) > 0) largest = p;
                swap_elements(largest, end, size);
            }
        } else {
            char* middle = low + (elements / 2) * size;
            if (compare(low, middle) > 0) swap_elements(low, middle, size);
            if (compare(low, high) > 0) swap_elements(low, high, size);
            if (compare(middle, high) > 0) swap_elements(middle, high, size);
            char* up = low;
            char* down = high;
            for (;;) {
                if (middle > up)
                    do up += size;
                    while (up < middle && compare(up, middle) <= 0);
                if (middle <= up)
                    do up += size;
                    while (up <= high && compare(up, middle) <= 0);
                do down -= size;
                while (down > middle && compare(down, middle) > 0);
                if (down < up) break;
                swap_elements(up, down, size);
                if (middle == down) middle = up;
            }
            down += size;
            if (middle < down)
                do down -= size;
                while (down > middle && !compare(down, middle));
            if (middle >= down)
                do down -= size;
                while (down > low && !compare(down, middle));
            // the smaller piece first, so that few wait
            if (down - low >= high - up) {
                if (low < down) waiting[pieces++] = {low, down};
                if (up < high) { low = up; continue; }
            } else {
                if (up < high) waiting[pieces++] = {up, high};
                if (low < down) { high = down; continue; }
            }
        }
        if (!pieces) return;
        --pieces;
        low = waiting[pieces].low;
        high = waiting[pieces].high;
    }
}
} // namespace xmn::c_library
