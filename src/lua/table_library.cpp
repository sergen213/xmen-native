// ltablib.c and lmathlib.c: the functions of scripts that missions do not use. Numbers are floats; the math functions of the program
// are the processor's own instructions or msvcr71, computed on the x87 stack.
#include "lua/api.h"
#include "core/c_library.h"
#include "port/port.h"
#include "zge/math.h"
#include <cmath>

namespace xmn::lua::api {
namespace {
using x87 = zge::x87;

int32_t whole(Number n) { return int32_t(zge::whole_towards_zero(n)); }
int32_t check_integer(State* l, int32_t i) { return whole(check_number(l, i)); }
int32_t result(State* l, x87 v) {
    push_number(l, float(v));
    return 1;
}
template <x87 (*Of)(x87)> int32_t of_argument(State* l) { return result(l, Of(check_number(l, 1))); }
x87 arc_tangent_of(x87 v) { return zge::arc_tangent(v, 1); }
x87 ceiling(x87 v) { return __builtin_ceil(double(v)); }

// The argument of table.*: a table, and how long it is (aux_getn).
int32_t length_of_table(State* l, int32_t argument) {
    check_type(l, argument, kTable);
    return get_length(l, argument);
}

// Whether the value at `a` comes before the one at `b`: by the function at 2, or as the language compares (sort_comp).
bool comes_before(State* l, int32_t a, int32_t b) {
    if (type_of(l, 2) == kNil) return less_than(l, a, b) != 0;
    push_value(l, 2);
    push_value(l, a - 1);                                  // the function lies above it now
    push_value(l, b - 2);
    call(l, 2, 1);
    const bool before = to_boolean(l, -1) != 0;
    set_top(l, -2);
    return before;
}
void set_pair(State* l, int32_t first, int32_t second) {   // the two values on top go there (set2)
    raw_set_at(l, 1, first);
    raw_set_at(l, 1, second);
}

// Quicksort of the elements `low` to `high` of the table at 1 (auxsort).
void sort_range(State* l, int32_t low, int32_t high) {
    while (low < high) {
        // a[low], a[middle] and a[high] in order
        raw_get_at(l, 1, low);
        raw_get_at(l, 1, high);
        if (comes_before(l, -1, -2)) set_pair(l, low, high);
        else set_top(l, -3);
        if (high - low == 1) return;
        int32_t i = (low + high) / 2;
        raw_get_at(l, 1, i);
        raw_get_at(l, 1, low);
        if (comes_before(l, -2, -1)) set_pair(l, i, low);
        else {
            set_top(l, -2);
            raw_get_at(l, 1, high);
            if (comes_before(l, -1, -2)) set_pair(l, i, high);
            else set_top(l, -3);
        }
        if (high - low == 2) return;
        raw_get_at(l, 1, i);                               // the pivot, kept on the stack
        push_value(l, -1);
        raw_get_at(l, 1, high - 1);
        set_pair(l, i, high - 1);
        i = low;
        int32_t j = high - 1;
        for (;;) {                                         // a[low..i] <= pivot <= a[j..high]
            while (raw_get_at(l, 1, ++i), comes_before(l, -1, -2)) {
                if (i > high) error_of(l, "invalid order function for sorting", nullptr);
                set_top(l, -2);
            }
            while (raw_get_at(l, 1, --j), comes_before(l, -3, -1)) {
                if (j < low) error_of(l, "invalid order function for sorting", nullptr);
                set_top(l, -2);
            }
            if (j < i) break;
            set_pair(l, i, j);
        }
        set_top(l, -4);
        raw_get_at(l, 1, high - 1);
        raw_get_at(l, 1, i);
        set_pair(l, high - 1, i);
        // the smaller half first, the larger one in this loop
        if (i - low < high - i) {
            sort_range(l, low, i - 1);
            low = i + 1;
        } else {
            sort_range(l, i + 1, high);
            high = i - 1;
        }
    }
}
} // namespace

int32_t table_foreach(State* l) {
    check_type(l, 1, kTable);
    check_type(l, 2, kFunction);
    push_nil(l);
    while (next(l, 1)) {
        push_value(l, 2);
        push_value(l, -3);                                 // key
        push_value(l, -3);                                 // value
        call(l, 2, 1);
        if (type_of(l, -1) != kNil) return 1;
        set_top(l, -3);
    }
    return 0;
}

int32_t table_foreachi(State* l) {
    const int32_t n = length_of_table(l, 1);
    check_type(l, 2, kFunction);
    for (int32_t i = 1; i <= n; ++i) {
        push_value(l, 2);
        push_number(l, Number(i));
        raw_get_at(l, 1, i);
        call(l, 2, 1);
        if (type_of(l, -1) != kNil) return 1;
        set_top(l, -2);
    }
    return 0;
}

int32_t table_set_count(State* l) {                        // table.setn
    check_type(l, 1, kTable);
    set_length(l, 1, check_integer(l, 2));
    return 0;
}

int32_t table_remove(State* l) {
    const int32_t n = length_of_table(l, 1);
    int32_t position = whole(optional_number(l, 2, Number(n)));
    if (n <= 0) return 0;
    set_length(l, 1, n - 1);
    raw_get_at(l, 1, position);                            // the result
    for (; position < n; ++position) {
        raw_get_at(l, 1, position + 1);
        raw_set_at(l, 1, position);
    }
    push_nil(l);
    raw_set_at(l, 1, n);
    return 1;
}

int32_t table_concat(State* l) {
    uint32_t separator_length = 0;
    const char* separator = "";
    if (type_of(l, 2) > kNil) separator = check_lstring(l, 2, &separator_length);
    int32_t i = whole(optional_number(l, 3, 1.0f));
    int32_t last = whole(optional_number(l, 4, 0.0f));
    check_type(l, 1, kTable);
    if (last == 0) last = get_length(l, 1);
    constexpr uint32_t kBytes = (sizeof(Buffer) + 15) & ~15u;
    Buffer& b = *static_cast<Buffer*>(guest::ptr(port::push_stack(kBytes)));
    buffer_start(l, &b);
    for (; i <= last; ++i) {
        raw_get_at(l, 1, i);
        if (!is_string(l, -1)) argument_error(l, 1, "table contains non-strings");
        buffer_add_value(&b);
        if (i != last) buffer_add(&b, separator, separator_length);
    }
    buffer_result(&b);
    port::pop_stack(kBytes);
    return 1;
}

int32_t table_sort(State* l) {
    const int32_t n = length_of_table(l, 1);
    if (!reserve_stack(l, 40)) {                             // more levels than any array can need
        const addr no_text = port::push_stack(16);
        guest::ref<uint8_t>(no_text) = 0;
        const uint32_t arguments[] = {no_text};
        error_of(l, "stack overflow (%s)", arguments);
    }
    if (type_of(l, 2) > kNil) check_type(l, 2, kFunction);
    set_top(l, 2);
    sort_range(l, 1, n);
    return 0;
}

int32_t math_abs(State* l) { return of_argument<zge::absolute>(l); }
int32_t math_sin(State* l) { return of_argument<zge::sine>(l); }
int32_t math_cos(State* l) { return of_argument<zge::cosine>(l); }
int32_t math_tan(State* l) { return of_argument<zge::tangent>(l); }
int32_t math_asin(State* l) { return of_argument<c_library::arc_sine>(l); }
int32_t math_acos(State* l) { return of_argument<c_library::arc_cosine>(l); }
int32_t math_atan(State* l) { return of_argument<arc_tangent_of>(l); }
int32_t math_ceil(State* l) { return of_argument<ceiling>(l); }
int32_t math_sqrt(State* l) { return of_argument<zge::square_root>(l); }
int32_t math_log(State* l) { return of_argument<zge::natural_logarithm>(l); }
int32_t math_log10(State* l) { return of_argument<zge::decimal_logarithm>(l); }
int32_t math_exp(State* l) { return of_argument<zge::exponential>(l); }

// Of two arguments the second is read first: that is the one an error names when both are wrong.
int32_t math_atan2(State* l) {
    const Number x = check_number(l, 2);
    const Number y = check_number(l, 1);
    return result(l, zge::arc_tangent(y, x));
}
int32_t math_mod(State* l) {
    const Number by = check_number(l, 2);
    const Number v = check_number(l, 1);
    return result(l, std::fmod(double(v), double(by)));
}
int32_t math_pow(State* l) {                               // the global __pow, the operator ^
    const Number exponent = check_number(l, 2);
    const Number base = check_number(l, 1);
    return result(l, zge::power_of(base, exponent));
}
int32_t math_ldexp(State* l) {
    const int32_t exponent = whole(Number(check_integer(l, 2))); // to a float and back
    const Number v = check_number(l, 1);
    return result(l, std::ldexp(double(v), exponent));
}
int32_t math_frexp(State* l) {
    int exponent;
    const double part = std::frexp(double(check_number(l, 1)), &exponent);
    push_number(l, float(part));
    push_number(l, Number(exponent));
    return 2;
}

namespace {
const float kDegreesPerRadian = 57.2957802f, kRadiansPerDegree = 0.0174532924f, kRandomUnit = 3.05185094e-05f; // 1/32767
}
int32_t math_deg(State* l) { return result(l, x87(check_number(l, 1)) * kDegreesPerRadian); }
int32_t math_rad(State* l) { return result(l, x87(check_number(l, 1)) * kRadiansPerDegree); }

int32_t math_max(State* l) {
    const int32_t n = get_top(l);
    Number largest = check_number(l, 1);
    for (int32_t i = 2; i <= n; ++i) {
        const Number v = check_number(l, i);
        if (v > largest) largest = v;
    }
    push_number(l, largest);
    return 1;
}

// random(): 0 to below 1; random(u): 1 to u; random(l, u): l to u.
int32_t math_random(State* l) {
    const float part = float(c_library::random_number() % 0x7fff) * kRandomUnit;
    const auto one_of = [part](int32_t count) { return whole(float(__builtin_floor(double(x87(count) * part)))); };
    switch (get_top(l)) {
    case 0: push_number(l, part); break;
    case 1: {
        const int32_t upper = check_integer(l, 1);
        if (upper < 1) argument_error(l, 1, "interval is empty");
        push_number(l, float(one_of(upper)) + 1.0f);
        break;
    }
    case 2: {
        const int32_t lower = check_integer(l, 1);
        const int32_t upper = check_integer(l, 2);
        if (lower > upper) argument_error(l, 2, "interval is empty");
        push_number(l, float(one_of(upper - lower + 1)) + float(lower));
        break;
    }
    default: error_of(l, "wrong number of arguments", nullptr);
    }
    return 1;
}

int32_t math_randomseed(State* l) {
    c_library::seed_random(uint32_t(check_integer(l, 1)));
    return 0;
}
} // namespace xmn::lua::api
