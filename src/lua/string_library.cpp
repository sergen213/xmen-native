// lstrlib.c, the functions of scripts that missions do not use, with its patterns; and ldump.c, which string.dump needs.
#include "lua/api.h"
#include "lua/lua.h"
#include "lua/original.h"
#include "core/c_library.h"
#include "zge/math.h"
#include <cstring>

namespace xmn::lua::api {
namespace {
constexpr uint32_t kBufferBytes = (sizeof(Buffer) + 15) & ~15u;

// A luaL_Buffer on the stack of the program, which its strings are collected in.
struct Built {
    Buffer& b = *static_cast<Buffer*>(guest::ptr(port::push_stack(kBufferBytes)));
    explicit Built(State* l) { buffer_start(l, &b); }
    void put(char c) { buffer_put(&b, c); }
    void add(const char* text, uint32_t length) { buffer_add(&b, text, length); }
    void finish() {
        buffer_result(&b);
        port::pop_stack(kBufferBytes);
    }
};

int32_t whole(Number n) { return int32_t(zge::whole_towards_zero(n)); }
int32_t check_integer(State* l, int32_t i) { return whole(check_number(l, i)); }
int32_t from_end(int32_t position, uint32_t length) { return position < 0 ? position + int32_t(length) + 1 : position; }

// ---- characters in the "C" locale --------------------------------------------------------------------------------------------------------
bool is_control(int c) { return (c >= 0 && c < ' ') || c == 127; }
bool is_lower(int c) { return c >= 'a' && c <= 'z'; }
bool is_upper(int c) { return c >= 'A' && c <= 'Z'; }
bool is_punctuation(int c) { return c > ' ' && c < 127 && !c_library::is_letter_or_digit(c); }
bool is_hex_digit(int c) { return c_library::is_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
int to_lower(int c) { return is_upper(c) ? c + 'a' - 'A' : c; }
int to_upper(int c) { return is_lower(c) ? c - ('a' - 'A') : c; }
uint8_t byte(const char* p) { return uint8_t(*p); }

// ---- patterns ----------------------------------------------------------------------------------------------------------------------------
constexpr char kEscape = '%';
constexpr int32_t kMostCaptures = 32, kUnfinished = -1, kPosition = -2;

struct Matching {                                          // MatchState
    const char* source;
    const char* end;
    State* l;
    int32_t level;                                         // captures begun
    struct Capture {
        const char* begin;
        int32_t length;
    } captures[kMostCaptures];
};

const char* match(Matching& m, const char* s, const char* p);

int32_t capture_number(Matching& m, int digit) {           // check_capture
    const int32_t i = digit - '1';
    if (i < 0 || i >= m.level || m.captures[i].length == kUnfinished) error_of(m.l, "invalid capture index", nullptr);
    return i;
}

const char* end_of_class(Matching& m, const char* p) {     // luaI_classEnd
    switch (*p++) {
    case kEscape:
        if (*p == '\0') error_of(m.l, "malformed pattern (ends with `%')", nullptr);
        return p + 1;
    case '[':
        if (*p == '^') ++p;
        do {                                               // the first character may be a ]
            if (*p == '\0') error_of(m.l, "malformed pattern (missing `]')", nullptr);
            if (*p++ == kEscape && *p != '\0') ++p;
        } while (*p != ']');
        return p + 1;
    default: return p;
    }
}

// `c` in the class of the letter `kind`, or equal to it. An upper case letter is the opposite class.
bool in_class(int c, int kind) {
    bool is;
    switch (to_lower(kind)) {
    case 'a': is = is_lower(c) || is_upper(c); break;
    case 'c': is = is_control(c); break;
    case 'd': is = c_library::is_digit(c); break;
    case 'l': is = is_lower(c); break;
    case 'p': is = is_punctuation(c); break;
    case 's': is = c_library::is_space(c); break;
    case 'u': is = is_upper(c); break;
    case 'w': is = c_library::is_letter_or_digit(c); break;
    case 'x': is = is_hex_digit(c); break;
    case 'z': is = c == 0; break;
    default: return kind == c;
    }
    return is_lower(kind) ? is : !is;
}

bool in_set(int c, const char* p, const char* close) {     // matchbracketclass
    bool wanted = true;
    if (p[1] == '^') {
        wanted = false;
        ++p;
    }
    while (++p < close) {
        if (*p == kEscape) {
            ++p;
            if (in_class(c, *p)) return wanted;
        } else if (p[1] == '-' && p + 2 < close) {
            p += 2;
            if (byte(p - 2) <= c && c <= byte(p)) return wanted;
        } else if (byte(p) == c) return wanted;
    }
    return !wanted;
}

bool single(int c, const char* p, const char* after) {     // singlematch
    switch (*p) {
    case '.': return true;
    case kEscape: return in_class(c, p[1]);
    case '[': return in_set(c, p, after - 1);
    default: return byte(p) == c;
    }
}

const char* match_balance(Matching& m, const char* s, const char* p) {
    if (p[0] == '\0' || p[1] == '\0') error_of(m.l, "unbalanced pattern", nullptr);
    if (*s != p[0]) return nullptr;
    int32_t open = 1;
    while (++s < m.end) {
        if (*s == p[1]) {
            if (--open == 0) return s + 1;
        } else if (*s == p[0]) ++open;
    }
    return nullptr;
}

const char* match_most(Matching& m, const char* s, const char* p, const char* after) { // max_expand
    int32_t i = 0;
    while (s + i < m.end && single(byte(s + i), p, after)) ++i;
    for (; i >= 0; --i)
        if (const char* const found = match(m, s + i, after + 1)) return found;
    return nullptr;
}

const char* match_least(Matching& m, const char* s, const char* p, const char* after) { // min_expand
    for (;;) {
        if (const char* const found = match(m, s, after + 1)) return found;
        if (s < m.end && single(byte(s), p, after)) ++s;
        else return nullptr;
    }
}

const char* start_capture(Matching& m, const char* s, const char* p, int32_t what) {
    const int32_t level = m.level;
    if (level >= kMostCaptures) error_of(m.l, "too many captures", nullptr);
    m.captures[level] = {s, what};
    m.level = level + 1;
    const char* const found = match(m, s, p);
    if (!found) --m.level;
    return found;
}

const char* end_capture(Matching& m, const char* s, const char* p) {
    int32_t i = m.level - 1;
    while (i >= 0 && m.captures[i].length != kUnfinished) --i;
    if (i < 0) error_of(m.l, "invalid pattern capture", nullptr);
    m.captures[i].length = int32_t(s - m.captures[i].begin);
    const char* const found = match(m, s, p);
    if (!found) m.captures[i].length = kUnfinished;
    return found;
}

const char* match_again(Matching& m, const char* s, int digit) { // match_capture
    const int32_t i = capture_number(m, digit);
    const size_t length = uint32_t(m.captures[i].length);
    if (size_t(m.end - s) >= length && std::memcmp(m.captures[i].begin, s, length) == 0) return s + length;
    return nullptr;
}

// Where the match of `p` at `s` ends, nullptr without one.
const char* match(Matching& m, const char* s, const char* p) {
    for (;;) {
        switch (*p) {
        case '(': return p[1] == ')' ? start_capture(m, s, p + 2, kPosition) : start_capture(m, s, p + 1, kUnfinished);
        case ')': return end_capture(m, s, p + 1);
        case '\0': return s;
        case '$':
            if (p[1] == '\0') return s == m.end ? s : nullptr;
            break;
        case kEscape:
            if (p[1] == 'b') {
                s = match_balance(m, s, p + 2);
                if (!s) return nullptr;
                p += 4;
                continue;
            }
            if (p[1] == 'f') {                             // where the set begins to hold
                p += 2;
                if (*p != '[') error_of(m.l, "missing `[' after `%%f' in pattern", nullptr);
                const char* const after = end_of_class(m, p);
                const uint8_t before = s == m.source ? uint8_t(0) : byte(s - 1);
                if (in_set(before, p, after - 1) || !in_set(byte(s), p, after - 1)) return nullptr;
                p = after;
                continue;
            }
            if (c_library::is_digit(byte(p + 1))) {
                s = match_again(m, s, p[1]);
                if (!s) return nullptr;
                p += 2;
                continue;
            }
            break;
        default: break;
        }
        const char* const after = end_of_class(m, p);
        const bool here = s < m.end && single(byte(s), p, after);
        switch (*after) {
        case '?':
            if (here)
                if (const char* const found = match(m, s + 1, after + 1)) return found;
            p = after + 1;
            continue;
        case '*': return match_most(m, s, p, after);
        case '+': return here ? match_most(m, s + 1, p, after) : nullptr;
        case '-': return match_least(m, s, p, after);
        default:
            if (!here) return nullptr;
            ++s;
            p = after;
            continue;
        }
    }
}

void push_capture(Matching& m, int32_t i) {                // push_onecapture
    const int32_t length = m.captures[i].length;
    if (length == kUnfinished) error_of(m.l, "unfinished capture", nullptr);
    if (length == kPosition) push_number(m.l, Number(int32_t(m.captures[i].begin - m.source) + 1));
    else push_lstring(m.l, m.captures[i].begin, uint32_t(length));
}

// All captures, or the whole match [s, found) without any. The number of values.
int32_t push_captures(Matching& m, const char* s, const char* found) {
    if (!reserve_stack(m.l, m.level)) {
        const addr text = port::push_stack(32);
        std::memcpy(guest::ptr(text), "too many captures", sizeof "too many captures");
        const uint32_t arguments[] = {text};
        error_of(m.l, "stack overflow (%s)", arguments);
    }
    if (m.level == 0 && s) {
        push_lstring(m.l, s, uint32_t(found - s));
        return 1;
    }
    for (int32_t i = 0; i < m.level; ++i) push_capture(m, i);
    return m.level;
}

const char* find_text(const char* s, uint32_t length, const char* wanted, uint32_t wanted_length) { // lmemfind
    if (wanted_length == 0) return s;
    if (wanted_length > length) return nullptr;
    const uint32_t rest = wanted_length - 1;
    uint32_t left = length - rest;
    while (left > 0) {
        const char* found = static_cast<const char*>(std::memchr(s, *wanted, left));
        if (!found) break;
        ++found;
        if (std::memcmp(found, wanted + 1, rest) == 0) return found - 1;
        left -= uint32_t(found - s);
        s = found;
    }
    return nullptr;
}

// What string.gsub puts in place of the match [s, found): the string at 3 with its %1 to %9, or what the function at 3 gives (add_s).
void add_replacement(Matching& m, Built& to, const char* s, const char* found) {
    State* const l = m.l;
    if (is_string(l, 3)) {
        const char* const with = to_string(l, 3);
        const uint32_t length = string_length(l, 3);
        for (uint32_t i = 0; i < length; ++i) {
            char c = with[i];
            if (c == kEscape) {
                c = with[++i];
                if (c_library::is_digit(uint8_t(c))) {
                    push_capture(m, capture_number(m, c));
                    buffer_add_value(&to.b);
                    continue;
                }
            }
            to.put(c);
        }
    } else {
        push_value(l, 3);
        call(l, push_captures(m, s, found), 1);
        if (is_string(l, -1)) buffer_add_value(&to.b);
        else set_top(l, -2);
    }
}

// ---- the writer of compiled code (ldump.c) -----------------------------------------------------------------------------------------------
struct Dumper {
    Buffer& to;
    void block(const void* data, uint32_t size) { buffer_add(&to, static_cast<const char*>(data), size); }
    void byte_of(uint32_t v) {
        const uint8_t b = uint8_t(v);
        block(&b, 1);
    }
    void integer(int32_t v) { block(&v, sizeof v); }
    void string(const String* s) {                         // the length with the zero, 0 for none
        if (!s) return integer(0);
        integer(int32_t(s->length) + 1);
        block(s->text(), s->length + 1);
    }
    void function(const Proto* f, const String* parent_source) {
        string(f->source.get() == parent_source ? nullptr : f->source.get());
        integer(f->line_defined);
        byte_of(f->upvalue_count);
        byte_of(f->parameter_count);
        byte_of(f->is_vararg);
        byte_of(f->max_stack);
        integer(f->line_count);
        block(f->lines.get(), uint32_t(f->line_count) * 4);
        integer(f->local_count);
        for (int32_t i = 0; i < f->local_count; ++i) {
            const LocalName& local = f->locals.get()[i];
            string(local.name.get());
            integer(local.start);
            integer(local.end);
        }
        integer(f->upvalue_name_count);
        for (int32_t i = 0; i < f->upvalue_name_count; ++i) string(f->upvalue_names.get()[i].get());
        const int32_t constants = f->constant_count;
        integer(constants);
        for (int32_t i = 0; i < constants; ++i) {
            const Value& k = f->constants.get()[i];
            byte_of(uint32_t(k.type));
            if (k.type == kNumber) block(&k.number, sizeof k.number);
            else if (k.type == kString) string(k.string());
        }
        integer(f->proto_count);
        for (int32_t i = 0; i < f->proto_count; ++i) function(f->protos.get()[i].get(), f->source.get());
        integer(f->code_count);
        block(f->code.get(), uint32_t(f->code_count) * 4);
    }
    void header() {
        block("\x1bLua", 4);
        byte_of(0x50);                                     // version
        byte_of(1);                                        // little endian
        for (const uint32_t size : {4, 4, 4, 6, 8, 9, 9, 4}) byte_of(size); // int, size_t, instruction and its parts, number
        const Number check = 31415926.0f;                  // how numbers look (TEST_NUMBER)
        block(&check, sizeof check);
    }
};
} // namespace

int32_t string_sub(State* l) {
    uint32_t length;
    const char* const s = check_lstring(l, 1, &length);
    int32_t start = from_end(check_integer(l, 2), length);
    int32_t end = from_end(whole(optional_number(l, 3, -1.0f)), length);
    if (start < 1) start = 1;
    if (end > int32_t(length)) end = int32_t(length);
    if (start <= end) push_lstring(l, s + start - 1, uint32_t(end - start + 1));
    else push_lstring(l, "", 0);
    return 1;
}

namespace {
template <int (*Of)(int)> int32_t converted(State* l) {
    uint32_t length;
    const char* const s = check_lstring(l, 1, &length);
    Built to(l);
    for (uint32_t i = 0; i < length; ++i) to.put(char(Of(byte(s + i))));
    to.finish();
    return 1;
}
}
int32_t string_lower(State* l) { return converted<to_lower>(l); }
int32_t string_upper(State* l) { return converted<to_upper>(l); }

int32_t string_char(State* l) {
    const int32_t n = get_top(l);
    Built to(l);
    for (int32_t i = 1; i <= n; ++i) {
        const int32_t c = check_integer(l, i);
        if (uint8_t(c) != c) argument_error(l, i, "invalid value");
        to.put(char(c));
    }
    to.finish();
    return 1;
}

int32_t string_repeat(State* l) {
    uint32_t length;
    const char* const s = check_lstring(l, 1, &length);
    int32_t times = check_integer(l, 2);
    Built to(l);
    for (; times > 0; --times) to.add(s, length);
    to.finish();
    return 1;
}

int32_t string_dump(State* l) {
    check_type(l, 1, kFunction);
    Built to(l);
    const Value& f = l->top.get()[-1];                     // lua_dump: a function of the language without upvalues
    const auto* const closure = f.type == kFunction ? guest::ptr<LClosure>(f.object) : nullptr;
    if (!closure || closure->is_c || closure->upvalue_count != 0) error_of(l, "unable to dump given function", nullptr);
    Dumper dump{to.b};
    dump.header();
    dump.function(closure->proto.get(), nullptr);
    to.finish();
    return 1;
}

int32_t string_find(State* l) {
    uint32_t length, wanted_length;
    const char* const s = check_lstring(l, 1, &length);
    const char* p = check_lstring(l, 2, &wanted_length);
    int32_t first = from_end(whole(optional_number(l, 3, 1.0f)), length) - 1;
    if (first < 0) first = 0;
    else if (uint32_t(first) > length) first = int32_t(length);
    if (to_boolean(l, 4) || !std::strpbrk(p, "^$*+?.([%-")) { // a plain search
        if (const char* const found = find_text(s + first, length - uint32_t(first), p, wanted_length)) {
            push_number(l, Number(int32_t(found - s) + 1));
            push_number(l, Number(uint32_t(found - s) + wanted_length));
            return 2;
        }
    } else {
        const bool anchored = *p == '^';
        if (anchored) ++p;
        Matching m{s, s + length, l, 0, {}};
        const char* at = s + first;
        do {
            m.level = 0;
            if (const char* const found = match(m, at, p)) {
                push_number(l, Number(int32_t(at - s) + 1));
                push_number(l, Number(int32_t(found - s)));
                return push_captures(m, nullptr, nullptr) + 2;
            }
        } while (at++ < m.end && !anchored);
    }
    push_nil(l);
    return 1;
}

int32_t string_gfind_next(State* l) {
    constexpr int32_t kText = kGlobals - 1, kPattern = kGlobals - 2, kAt = kGlobals - 3; // the upvalues
    const char* const s = to_string(l, kText);
    const uint32_t length = string_length(l, kText);
    const char* const p = to_string(l, kPattern);
    Matching m{s, s + length, l, 0, {}};
    for (const char* at = s + uint32_t(whole(to_number(l, kAt))); at <= m.end; ++at) {
        m.level = 0;
        if (const char* const found = match(m, at, p)) {
            int32_t next_at = int32_t(found - s);
            if (found == at) ++next_at;                    // an empty match: at least one further
            push_number(l, Number(next_at));
            replace(l, kAt);
            return push_captures(m, at, found);
        }
    }
    return 0;
}

int32_t string_gfind(State* l) {
    check_lstring(l, 1, nullptr);
    check_lstring(l, 2, nullptr);
    set_top(l, 2);
    push_number(l, 0.0f);
    push_closure(l, original::kGfindNext, 3);
    return 1;
}

int32_t string_gsub(State* l) {
    uint32_t length;
    const char* s = check_lstring(l, 1, &length);
    const char* p = check_lstring(l, 2, nullptr);
    const int32_t most = whole(optional_number(l, 4, Number(length + 1)));
    const bool anchored = *p == '^';
    if (anchored) ++p;
    if (get_top(l) < 3 || !(is_string(l, 3) || type_of(l, 3) == kFunction)) argument_error(l, 3, "string or function expected");
    Built to(l);
    Matching m{s, s + length, l, 0, {}};
    int32_t count = 0;
    while (count < most) {
        m.level = 0;
        const char* const found = match(m, s, p);
        if (found) {
            ++count;
            add_replacement(m, to, s, found);
        }
        if (found && found > s) s = found;
        else if (s < m.end) to.put(*s++);
        else break;
        if (anchored) break;
    }
    to.add(s, uint32_t(m.end - s));
    to.finish();
    push_number(l, Number(count));
    return 2;
}
} // namespace xmn::lua::api
