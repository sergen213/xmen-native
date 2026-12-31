#include "core/c_library.h"
#include <algorithm>
#include <cfenv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>

namespace xmn::c_library {
namespace {
using x87 = long double;

x87 arc_tangent(x87 y, x87 x) { asm volatile("fpatan" : "+t"(x) : "u"(y) : "st(1)", "fpsr"); return x; }     // of y / x
x87 square_root(x87 v) { asm volatile("fsqrt" : "+t"(v) : : "fpsr"); return v; }
x87 pi() { x87 v; asm volatile("fldpi" : "=t"(v)); return v; }
x87 not_a_number() { return -std::numeric_limits<x87>::quiet_NaN(); } // the processor's "indefinite"

// What msvcr71 does with a number that is not in [-1, 1] for the arc functions. false: it computes it.
bool outside_arc(x87 x, x87& result, x87 at_one, x87 at_minus_one) {
    static const volatile double kZero = 0;
    const double d = double(x);
    if (std::isnan(d)) { result = x + kZero; return true; }
    if (std::fabs(d) < 1) return false;
    result = d == 1 ? at_one : d == -1 ? at_minus_one : not_a_number();
    return true;
}
} // namespace

x87 arc_cosine(x87 x) {
    x87 result;
    if (outside_arc(x, result, 0, pi())) return result;
    static const volatile float kOne = 1;
    return arc_tangent(square_root((x87(kOne) + x) * (x87(kOne) - x)), x);
}
x87 arc_sine(x87 x) {
    x87 result;
    static const volatile long double kQuarterTurn = 1.57079632679489661923L; // all 64 bits, in whatever precision
    const x87 quarter_turn = kQuarterTurn;
    if (outside_arc(x, result, quarter_turn, -quarter_turn)) return result;
    static const volatile float kOne = 1;
    return arc_tangent(x, square_root((x87(kOne) + x) * (x87(kOne) - x)));
}

// ---- rand -----------------------------------------------------------------------------------------------------------------------------------
namespace {
thread_local uint32_t t_random = 1;
}
int32_t random_number() {
    t_random = t_random * 214013u + 2531011u;
    return int32_t((t_random >> 16) & 0x7fff);
}
void seed_random(uint32_t seed) { t_random = seed; }

// ---- printf ---------------------------------------------------------------------------------------------------------------------------------
namespace {
struct Out {
    char* to;
    size_t room;
    size_t length = 0;
    void put(char c) {
        if (length < room) to[length] = c;
        ++length;
    }
    void put(const char* text, size_t n) { for (size_t i = 0; i < n; ++i) put(text[i]); }
    void repeat(char c, int n) { for (; n > 0; --n) put(c); }
};
// The digits that msvcr71 works with: at most 17, and where the point stands. "1#INF" and the like for what is no number.
struct Digits {
    std::string text;
    int point = 0;
    bool negative = false;
};
Digits digits_of(double v) {
    Digits d;
    d.negative = std::signbit(v) && v != 0;            // msvcr71 writes no sign before a zero
    if (!std::isfinite(v)) {
        uint64_t bits;
        std::memcpy(&bits, &v, sizeof bits);
        const uint64_t mantissa = bits & 0x000fffffffffffffull;
        d.point = 1;
        if (!mantissa) d.text = "1#INF";
        else if (d.negative && mantissa == 0x0008000000000000ull) d.text = "1#IND";
        else d.text = mantissa & 0x0008000000000000ull ? "1#QNAN" : "1#SNAN";
        return d;
    }
    if (v == 0) { d.text = "0"; return d; }
    char buffer[40];
    std::snprintf(buffer, sizeof buffer, "%.16e", std::fabs(v));
    d.text = buffer[0];
    d.text.append(buffer + 2, 16);
    d.point = int(std::strtol(buffer + 19, nullptr, 10)) + 1;
    while (d.text.size() > 1 && d.text.back() == '0') d.text.pop_back();
    return d;
}
// Keeps `keep` digits, a half upwards. The point moves if the rounding reaches in front of the first digit.
std::string rounded(Digits& d, int keep) {
    std::string out;
    const size_t n = size_t(std::max(keep, 0));
    for (size_t i = 0; i < n; ++i) out += i < d.text.size() ? d.text[i] : '0';
    if (keep >= 0 && size_t(keep) < d.text.size() && d.text[size_t(keep)] >= '5') {
        size_t i = out.size();
        while (i && out[i - 1] == '9') out[--i] = '0';
        if (i) ++out[i - 1];
        else {
            out.insert(out.begin(), '1');
            if (!out.empty() && keep > 0) out.pop_back();
            ++d.point;
        }
    }
    return out;
}
std::string fixed(Digits d, int precision) {
    std::string digits = rounded(d, d.point + precision);
    std::string out;
    if (d.point <= 0) out = "0";
    else {
        out = digits.substr(0, size_t(d.point));
        out.resize(size_t(d.point), '0');
    }
    if (precision > 0) {
        out += '.';
        for (int i = 0; i < precision; ++i) {
            const int at = d.point + i;
            out += at >= 0 && size_t(at) < digits.size() ? digits[size_t(at)] : '0';
        }
    }
    return out;
}
std::string with_exponent(Digits d, int precision, bool upper) {
    const bool zero = d.text == "0";
    const std::string digits = rounded(d, precision + 1);
    std::string out(1, digits[0]);
    if (precision > 0) out += '.', out.append(digits, 1, size_t(precision));
    const int exponent = zero ? 0 : d.point - 1;
    char buffer[24];
    std::snprintf(buffer, sizeof buffer, "%c%c%03d", upper ? 'E' : 'e', exponent < 0 ? '-' : '+', std::abs(exponent));
    return out + buffer;
}
std::string general(const Digits& d, int precision, bool upper, bool keep_zeros) {
    Digits probe = d;
    rounded(probe, precision);
    const int exponent = probe.point - 1;                  // of a zero: -1
    std::string out = exponent < -4 || exponent >= precision ? with_exponent(d, precision - 1, upper) : fixed(d, precision - 1 - exponent);
    if (keep_zeros) return out;
    const size_t point = out.find('.');
    if (point == std::string::npos) return out;
    size_t end = out.find_first_of("eE", point);
    if (end == std::string::npos) end = out.size();
    size_t last = end;
    while (last > point + 1 && out[last - 1] == '0') --last;
    if (last == point + 1) last = point;
    out.erase(last, end - last);
    return out;
}

enum Flag : unsigned { Left = 1, Plus = 2, Blank = 4, Alternate = 8, Zero = 16 };
void field(Out& out, unsigned flags, int width, const char* prefix, const char* body, size_t length) {
    const int pad = width - int(std::strlen(prefix)) - int(length);
    if (!(flags & (Left | Zero))) out.repeat(' ', pad);
    out.put(prefix, std::strlen(prefix));
    if ((flags & (Left | Zero)) == Zero) out.repeat('0', pad);
    out.put(body, length);
    if (flags & Left) out.repeat(' ', pad);
}

void print(Out& out, const char* f, const uint32_t* values) {
    const auto word = [&values] { return *values++; };
    const auto two_words = [&values] {
        const uint64_t v = uint64_t(values[0]) | uint64_t(values[1]) << 32;
        values += 2;
        return v;
    };
    const auto address = [](uint32_t a) { return reinterpret_cast<char*>(uintptr_t(a)); };
    while (*f) {
        if (*f != '%') { out.put(*f++); continue; }
        ++f;
        unsigned flags = 0;
        for (;; ++f) {
            if (*f == '-') flags |= Left;
            else if (*f == '+') flags |= Plus;
            else if (*f == ' ') flags |= Blank;
            else if (*f == '#') flags |= Alternate;
            else if (*f == '0') flags |= Zero;
            else break;
        }
        int width = 0, precision = -1;
        if (*f == '*') {
            ++f;
            width = int(word());
            if (width < 0) flags |= Left, width = -width;
        } else
            while (is_digit(*f)) width = width * 10 + (*f++ - '0');
        if (*f == '.') {
            ++f;
            precision = 0;
            if (*f == '*') {
                ++f;
                precision = int(word());
                if (precision < 0) precision = -1;
            } else
                while (is_digit(*f)) precision = precision * 10 + (*f++ - '0');
        }
        bool is_short = false, is_long = false, is_64 = false;
        for (;; ++f) {
            if (*f == 'h') is_short = true;
            else if (*f == 'l' || *f == 'w') is_long = true;
            else if (*f == 'L') {
            } else if (*f == 'I' && f[1] == '6' && f[2] == '4') is_64 = true, f += 2;
            else if (*f == 'I' && f[1] == '3' && f[2] == '2') f += 2;
            else break;
        }
        const char type = *f;
        if (!type) break;
        ++f;
        precision = std::min(precision, 512);
        switch (type) {
        case 'c': case 'C': {
            const uint32_t v = word();
            const char c = char(v);
            const bool wide = type == 'C' ? !is_short : is_long;
            field(out, flags, width, "", &c, wide && uint16_t(v) > 255 ? 0 : 1);
            break;
        }
        case 's': case 'S': {
            const uint32_t v = word();
            const bool wide = type == 'S' ? !is_short : is_long;
            const size_t most = precision < 0 ? size_t(INT32_MAX) : size_t(precision);
            if (!wide) {
                const char* const text = v ? address(v) : "(null)";
                field(out, flags, width, "", text, strnlen(text, most));
            } else {
                std::string narrow;
                const char16_t* text = v ? reinterpret_cast<const char16_t*>(address(v)) : u"(null)";
                for (size_t i = 0; i < most && text[i] && text[i] <= 255; ++i) narrow += char(text[i]);
                field(out, flags, width, "", narrow.data(), narrow.size());
            }
            break;
        }
        case 'd': case 'i': case 'u': case 'o': case 'x': case 'X': case 'p': {
            const bool is_signed = type == 'd' || type == 'i';
            uint64_t v;
            if (is_64) v = two_words();
            else {
                const uint32_t w = word();
                if (is_short) v = is_signed ? uint64_t(int64_t(int16_t(w))) : uint64_t(uint16_t(w));
                else v = is_signed ? uint64_t(int64_t(int32_t(w))) : uint64_t(w);
            }
            const char* prefix = "";
            if (is_signed) {
                if (int64_t(v) < 0) v = 0 - v, prefix = "-";
                else if (flags & Plus) prefix = "+";
                else if (flags & Blank) prefix = " ";
            }
            const unsigned base = type == 'o' ? 8 : type == 'x' || type == 'X' || type == 'p' ? 16 : 10;
            if (type == 'p') precision = 8;
            const char* const letters = type == 'X' || type == 'p' ? "0123456789ABCDEF" : "0123456789abcdef";
            if (precision >= 0) flags &= ~unsigned(Zero);
            else precision = 1;
            if ((flags & Alternate) && v && base == 16) prefix = type == 'x' ? "0x" : "0X";
            std::string body;
            for (; v; v /= base) body += letters[v % base];
            while (int(body.size()) < precision) body += '0';
            if ((flags & Alternate) && base == 8 && (body.empty() || body.back() != '0')) body += '0';
            std::reverse(body.begin(), body.end());
            field(out, flags, width, prefix, body.data(), body.size());
            break;
        }
        case 'e': case 'E': case 'f': case 'g': case 'G': {
            const uint64_t bits = two_words();
            double v;
            std::memcpy(&v, &bits, sizeof v);
            const Digits d = digits_of(v);
            const bool upper = type == 'E' || type == 'G';
            if (precision < 0) precision = 6;
            std::string body;
            if (type == 'f') body = fixed(d, precision);
            else if (type == 'e' || type == 'E') body = with_exponent(d, precision, upper);
            else body = general(d, precision ? precision : 1, upper, flags & Alternate);
            if ((flags & Alternate) && body.find('.') == std::string::npos) {
                const size_t at = body.find_first_of("eE");
                body.insert(at == std::string::npos ? body.size() : at, 1, '.');
            }
            const char* const prefix = d.negative ? "-" : flags & Plus ? "+" : flags & Blank ? " " : "";
            field(out, flags, width, prefix, body.data(), body.size());
            break;
        }
        case 'n': {
            const uint32_t v = word();
            if (is_short) *reinterpret_cast<int16_t*>(address(v)) = int16_t(out.length);
            else *reinterpret_cast<int32_t*>(address(v)) = int32_t(out.length);
            break;
        }
        default: out.put(type); break;                     // "%%", and a letter that means nothing stands for itself
        }
    }
}
} // namespace

int format(char* to, const char* f, const uint32_t* values) {
    Out out{to, SIZE_MAX};
    print(out, f, values);
    to[out.length] = 0;
    return int(out.length);
}
int format(char* to, size_t room, const char* f, const uint32_t* values) {
    Out out{to, room};
    print(out, f, values);
    if (out.length < room) to[out.length] = 0;
    return out.length <= room ? int(out.length) : -1;
}

// ---- scanf ----------------------------------------------------------------------------------------------------------------------------------
namespace {
int digit_value(char c) { return is_digit(c) ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 99; }
// The decimal number at `p`, as msvcr71 reads one: digits, a point, an exponent (strtod takes d for e, scanf does not). Empty: none.
// Only 21 digits count; the ones behind them are read as 0.
std::string decimal_at(const char* p, const char** end, bool d_too) {
    std::string number;
    const char* at = p;
    int significant = 0;
    bool any = false;
    const auto digits = [&] {
        for (; is_digit(*at); ++at, any = true) {
            if (*at != '0' || significant) ++significant;
            number += significant > 21 ? '0' : *at;
        }
    };
    if (*at == '+' || *at == '-') number += *at++;
    digits();
    if (*at == '.') {
        number += *at++;
        digits();
    }
    if (!any) return {};
    if (*at == 'e' || *at == 'E' || (d_too && (*at == 'd' || *at == 'D'))) {
        const char* e = at + 1;
        std::string exponent = "e";
        if (*e == '+' || *e == '-') exponent += *e++;
        if (is_digit(*e)) {
            while (is_digit(*e)) exponent += *e++;
            number += exponent;
            at = e;
        }
    }
    if (end) *end = at;
    return number;
}
// msvcr71 takes the nearest number, but the one towards 0 when the text lies exactly between two.
template <class T> T nearest_of(const std::string& number, T (*parse)(const char*, char**)) {
    const bool negative = number[0] == '-';
    const int before = std::fegetround();
    std::fesetround(FE_TOWARDZERO);
    const T low = parse(number.c_str(), nullptr);
    const long double low_long = std::strtold(number.c_str(), nullptr);
    std::fesetround(negative ? FE_DOWNWARD : FE_UPWARD);
    const long double high_long = std::strtold(number.c_str(), nullptr);
    std::fesetround(FE_TONEAREST);
    const T high = std::nextafter(low, negative ? -std::numeric_limits<T>::infinity() : std::numeric_limits<T>::infinity());
    // differences of neighbours are exact whatever precision the x87 unit of the thread is set to
    const bool between = low_long == high_long && low_long != low && low_long - low == high - low_long;
    const T result = between ? low : parse(number.c_str(), nullptr);
    std::fesetround(before);
    return result;
}
} // namespace

double to_number(const char* text, const char** end) {
    const char* p = text;
    while (is_space(*p)) ++p;
    const std::string number = decimal_at(p, end, true);
    if (number.empty()) {
        if (end) *end = text;
        return 0;
    }
    const double value = nearest_of<double>(number, std::strtod);
    // strtod gives +0 for a number that is too small to be one; scanf keeps its sign
    return value == 0 && number.find_first_of("123456789") < number.find('e') ? 0.0 : value;
}

int scan(const char* text, const char* f, void* to) {
    while (*f && *f != '%') ++f;
    const char type = *f ? f[1] : 0;
    const char* p = text;
    while (is_space(*p)) ++p;
    if (!*p) return -1;
    // -1: the text ends before there is a number
    if (type == 'f') {
        const std::string number = decimal_at(p, nullptr, false);
        if (number.empty()) {
            if (*p == '+' || *p == '-') ++p;
            if (*p == '.') ++p;
            return *p ? 0 : -1;
        }
        *static_cast<float*>(to) = nearest_of<float>(number, std::strtof);
        return 1;
    }
    bool negative = false;
    if (*p == '-' || *p == '+') negative = *p++ == '-';
    int base = type == 'x' || type == 'X' ? 16 : type == 'o' ? 8 : 10;
    bool any = false;
    if ((type == 'x' || type == 'X' || type == 'i') && *p == '0') {
        any = true;
        ++p;
        if (*p == 'x' || *p == 'X') {
            base = 16;
            any = false;                                    // a digit must follow
            ++p;
        }
        else if (type == 'i') base = 8;
    }
    uint32_t value = 0;
    for (; digit_value(*p) < base; ++p, any = true) value = value * uint32_t(base) + uint32_t(digit_value(*p));
    if (!any) return *p ? 0 : -1;
    *static_cast<uint32_t*>(to) = negative ? 0 - value : value;
    return 1;
}
} // namespace xmn::c_library
