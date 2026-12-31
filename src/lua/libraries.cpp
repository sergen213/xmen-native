// lauxlib.c, and the functions of ltablib.c, lmathlib.c and lstrlib.c that missions use. The others are in table_library.cpp and
// string_library.cpp. The libraries' tables of names and functions are the program's.
#include "lua/api.h"
#include "lua/debug.h"
#include "lua/errors.h"
#include "lua/lua.h"
#include "lua/original.h"
#include "core/c_library.h"
#include <cstring>
#include <xmmintrin.h>

namespace xmn::lua::api {
namespace {
constexpr int32_t kSizeTableReference = 2;                 // in the registry (RESERVED_REFS)
constexpr int32_t kFreeList = 1;                           // of a table of references
constexpr int32_t kBufferLevels = kMinStack / 2;
constexpr uint32_t kBufferSize = sizeof Buffer::text;
constexpr int32_t kItemSize = 512, kFormSize = 20;

int32_t whole(Number n) { return _mm_cvttss_si32(_mm_set_ss(n)); } // lua_number2int, as the program converts
int32_t absolute_index(State* l, int32_t i) { return i > 0 || i <= kRegistry ? i : get_top(l) + i + 1; }
void pop(State* l, int32_t n) { set_top(l, -n - 1); }

addr type_name(int32_t type) { return type == kNone ? original::kNoValue : guest::ref<addr>(original::kTypeNames + uint32_t(type) * 4); } // lua_typename
[[noreturn]] void wrong_type(State* l, int32_t argument, int32_t wanted) { type_name_error(l, argument, type_name(wanted)); }

int32_t check_integer(State* l, int32_t i) { return whole(check_number(l, i)); }

void concat_buffer(Buffer* b) {                            // adjuststack: keeps the parts on the stack few and growing
    if (b->level <= 1) return;
    State* l = b->l.get();
    int32_t join = 1;
    uint32_t top_length = string_length(l, -1);
    do {
        const uint32_t length = string_length(l, -(join + 1));
        if (b->level - join + 1 < kBufferLevels && top_length <= length) break;
        top_length += length;
        ++join;
    } while (join < b->level);
    concat_top(l, join);
    b->level = b->level - join + 1;
}
int32_t empty_buffer(Buffer* b) {                          // emptybuffer
    const uint32_t length = b->next.value - guest::to_guest(b->text);
    if (length == 0) return 0;
    push_lstring(b->l.get(), b->text, length);
    b->next = {guest::to_guest(b->text)};
    ++b->level;
    return 1;
}
void add_quoted(State* l, Buffer* b, int32_t argument) {   // %q
    uint32_t length;
    const char* s = check_lstring(l, argument, &length);
    buffer_put(b, '"');
    for (; length--; ++s) {
        if (*s == '"' || *s == '\\' || *s == '\n') {
            buffer_put(b, '\\');
            buffer_put(b, *s);
        } else if (*s == '\0') buffer_add(b, "\\000", 4);
        else buffer_put(b, *s);
    }
    buffer_put(b, '"');
}


int32_t check_size(State* l, int32_t top) {                // checkint: the number on top, or -1
    const int32_t n = whole(to_number(l, -1));
    const int32_t result = n == 0 && !is_number(l, -1) ? -1 : n;
    pop(l, top);
    return result;
}
void push_text_literal(State* l, const char* text) { push_lstring(l, text, uint32_t(std::strlen(text))); }
} // namespace

void buffer_put(Buffer* b, char c) {
    if (b->next.value >= guest::to_guest(b->text) + kBufferSize && empty_buffer(b)) concat_buffer(b);
    *guest::ptr<char>(b->next.value++) = c;
}
void buffer_add_value(Buffer* b) {                        // the string on top
    State* l = b->l.get();
    const uint32_t length = string_length(l, -1);
    if (length <= guest::to_guest(b->text) + kBufferSize - b->next.value) {
        std::memcpy(b->next.get(), to_string(l, -1), length);
        b->next.value += length;
        pop(l, 1);
    } else {
        if (empty_buffer(b)) insert(l, -2);
        ++b->level;
        concat_buffer(b);
    }
}
void error_of(State* l, const char* format, const uint32_t* arguments) {
    where(l, 1);
    api::push_formatted_list(l, format, arguments);
    concat_top(l, 2);
    error(l);
}

void argument_error(State* l, int32_t argument, addr text) {
    Info& info = *static_cast<Info*>(guest::ptr(port::push_stack(sizeof(Info))));
    get_stack(l, 0, &info);
    get_info(l, "n", &info);
    if (std::strcmp(guest::ptr<const char>(info.name_what), "method") == 0 && --argument == 0) { // `self` does not count
        const uint32_t arguments[] = {info.name, text};
        error_of(l, "calling `%s' on bad self (%s)", arguments);
    }
    const uint32_t arguments[] = {uint32_t(argument), info.name ? info.name : original::kQuestionMark, text};
    error_of(l, "bad argument #%d to `%s' (%s)", arguments);
}

void argument_error(State* l, int32_t argument, const char* text) {
    const size_t size = std::strlen(text) + 1;
    const addr place = port::push_stack(uint32_t(size + 15) & ~15u);
    std::memcpy(guest::ptr(place), text, size);
    argument_error(l, argument, place);
}

void type_name_error(State* l, int32_t argument, addr wanted) {
    const uint32_t arguments[] = {wanted, type_name(type_of(l, argument))};
    argument_error(l, argument, guest::to_guest(api::push_formatted_list(l, "%s expected, got %s", arguments)));
}

const char* read_chunk(State*, Chunk* chunk, uint32_t* size) {
    if (chunk->size == 0) return nullptr;
    *size = chunk->size;
    chunk->size = 0;
    return guest::ptr<const char>(chunk->text);
}

int32_t load_buffer(State* l, const char* text, uint32_t size, const char* name) {
    Chunk& chunk = *static_cast<Chunk*>(guest::ptr(port::push_stack(16)));
    chunk.text = guest::to_guest(text);
    chunk.size = size;
    static constexpr addr kReadChunk = 0x71fdf0;
    const int32_t status = load(l, kReadChunk, guest::to_guest(&chunk), guest::to_guest(name));
    port::pop_stack(16);
    return status;
}

void where(State* l, int32_t level) {
    const addr place = port::push_stack(128);
    Info& info = *static_cast<Info*>(guest::ptr(place));
    if (get_stack(l, level, &info)) {
        get_info(l, "Sl", &info);
        if (info.current_line > 0) {                       // lua_pushfstring(L, "%s:%d: ", ...)
            const addr arguments = port::push_stack(16);
            guest::ref<uint32_t>(arguments) = guest::to_guest(info.short_source);
            guest::ref<uint32_t>(arguments + 4) = uint32_t(info.current_line);
            api::push_formatted_list(l, "%s:%d: ", guest::ptr<const uint32_t>(arguments));
            port::pop_stack(16 + 128);
            return;
        }
    }
    port::pop_stack(128);
    push_lstring(l, "", 0);
}

void open_library(State* l, const char* name, const addr* functions, int32_t upvalues) {
    if (name) {
        push_string(l, name);
        get_table(l, kGlobals);                            // is there a table of that name?
        if (type_of(l, -1) == kNil) {
            pop(l, 1);
            new_table(l);
            push_string(l, name);
            push_value(l, -2);
            set_table(l, kGlobals);
        }
        insert(l, -(upvalues + 1));
    }
    for (; functions[0]; functions += 2) {                 // pairs of name and function
        push_string(l, guest::ptr<const char>(functions[0]));
        for (int32_t i = 0; i < upvalues; ++i) push_value(l, -(upvalues + 1));
        push_closure(l, functions[1], upvalues);
        set_table(l, -(upvalues + 3));
    }
    pop(l, upvalues);
}

void get_size_table(State* l) {
    raw_get_at(l, kRegistry, kSizeTableReference);
    if (type_of(l, -1) != kNil) return;
    pop(l, 1);
    new_table(l);
    push_value(l, -1);                                     // its own metatable
    set_metatable(l, -2);
    push_text_literal(l, "__mode");
    push_text_literal(l, "k");
    raw_set(l, -3);                                        // weak keys
    push_value(l, -1);
    raw_set_at(l, kRegistry, kSizeTableReference);
}

void set_length(State* l, int32_t t, int32_t length) {
    t = absolute_index(l, t);
    push_text_literal(l, "n");
    raw_get(l, t);
    if (check_size(l, 1) >= 0) {                           // the table has a field "n"
        push_text_literal(l, "n");
        push_number(l, Number(length));
        raw_set(l, t);
    } else {
        get_size_table(l);
        push_value(l, t);
        push_number(l, Number(length));
        raw_set(l, -3);
        pop(l, 1);
    }
}

int32_t get_length(State* l, int32_t t) {
    t = absolute_index(l, t);
    push_text_literal(l, "n");
    raw_get(l, t);
    int32_t n = check_size(l, 1);
    if (n >= 0) return n;
    get_size_table(l);
    push_value(l, t);
    raw_get(l, -2);
    if ((n = check_size(l, 2)) >= 0) return n;
    for (n = 1;; ++n) {                                    // count the entries
        raw_get_at(l, t, n);
        if (type_of(l, -1) == kNil) break;
        pop(l, 1);
    }
    pop(l, 1);
    return n - 1;
}

void buffer_add(Buffer* b, const char* text, uint32_t length) {
    while (length--) buffer_put(b, *text++);
}

void buffer_result(Buffer* b) {
    empty_buffer(b);
    concat_top(b->l.get(), b->level);
    b->level = 1;
}

void buffer_start(State* l, Buffer* b) {
    b->l = ptr_to(l);
    b->next = {guest::to_guest(b->text)};
    b->level = 0;
}

int32_t make_reference(State* l, int32_t t) {
    t = absolute_index(l, t);
    if (type_of(l, -1) == kNil) {
        pop(l, 1);
        return -1;                                         // LUA_REFNIL
    }
    raw_get_at(l, t, kFreeList);
    int32_t reference = whole(to_number(l, -1));
    pop(l, 1);
    if (reference != 0) {                                  // a free one: take it from the list
        raw_get_at(l, t, reference);
        raw_set_at(l, t, kFreeList);
    } else {
        reference = get_length(l, t);
        if (reference < 2) reference = 2;
        set_length(l, t, ++reference);
    }
    raw_set_at(l, t, reference);
    return reference;
}

void drop_reference(State* l, int32_t t, int32_t reference) {
    if (reference < 0) return;
    t = absolute_index(l, t);
    raw_get_at(l, t, kFreeList);
    raw_set_at(l, t, reference);
    push_number(l, Number(reference));
    raw_set_at(l, t, kFreeList);
}

void check_type(State* l, int32_t argument, int32_t type) {
    if (type_of(l, argument) != type) wrong_type(l, argument, type);
}

const char* check_lstring(State* l, int32_t argument, uint32_t* length) {
    const char* s = to_string(l, argument);
    if (!s) wrong_type(l, argument, kString);
    if (length) *length = string_length(l, argument);
    return s;
}

Number check_number(State* l, int32_t argument) {
    const Number n = to_number(l, argument);
    if (n == 0.0f && !is_number(l, argument)) wrong_type(l, argument, kNumber);
    return n;
}

Number optional_number(State* l, int32_t argument, Number otherwise) {
    return type_of(l, argument) <= kNil ? otherwise : check_number(l, argument);
}

int32_t table_count(State* l) {
    check_type(l, 1, kTable);
    push_number(l, Number(get_length(l, 1)));
    return 1;
}

int32_t table_insert(State* l) {
    int32_t value = get_top(l);
    check_type(l, 1, kTable);
    int32_t n = get_length(l, 1) + 1;
    int32_t position;
    if (value == 2) position = n;                          // at the end
    else {
        position = check_integer(l, 2);
        if (position > n) n = position;
        value = 3;
    }
    set_length(l, 1, n);
    while (--n >= position) {                              // move up
        raw_get_at(l, 1, n);
        raw_set_at(l, 1, n + 1);
    }
    push_value(l, value);
    raw_set_at(l, 1, position);
    return 0;
}

int32_t open_table(State* l) {
    open_library(l, "table", guest::ptr<const addr>(original::kTableFunctions), 0);
    return 1;
}

int32_t math_floor(State* l) {
    push_number(l, Number(__builtin_floor(check_number(l, 1))));
    return 1;
}

int32_t math_min(State* l) {
    const int32_t n = get_top(l);
    Number smallest = check_number(l, 1);
    for (int32_t i = 2; i <= n; ++i) {
        const Number v = check_number(l, i);
        if (v < smallest) smallest = v;
    }
    push_number(l, smallest);
    return 1;
}

int32_t open_math(State* l) {
    open_library(l, "math", guest::ptr<const addr>(original::kMathFunctions), 0);
    push_text_literal(l, "pi");
    push_number(l, 3.14159274f);
    set_table(l, -3);
    push_text_literal(l, "__pow");
    push_closure(l, original::kPowFunction, 0);
    set_table(l, kGlobals);
    return 1;
}

int32_t string_length_function(State* l) {
    uint32_t length;
    check_lstring(l, 1, &length);
    push_number(l, Number(length));
    return 1;
}

int32_t string_byte(State* l) {
    uint32_t length;
    const char* s = check_lstring(l, 1, &length);
    int32_t at = whole(optional_number(l, 2, 1.0f));
    if (at < 0) at += int32_t(length) + 1;                 // counted from the end
    if (at <= 0 || uint32_t(at) > length) return 0;
    push_number(l, Number(uint8_t(s[at - 1])));
    return 1;
}

const char* scan_format(const char* format, State* l, char* form, int32_t* has_precision) {
    const char* p = format;
    while (std::strchr("-+ #0", *p)) ++p;                  // flags; the zero at the end matches, too
    if (c_library::is_digit(uint8_t(*p))) ++p;              // a width of up to two digits
    if (c_library::is_digit(uint8_t(*p))) ++p;
    if (*p == '.') {
        ++p;
        *has_precision = 1;
        if (c_library::is_digit(uint8_t(*p))) ++p;
        if (c_library::is_digit(uint8_t(*p))) ++p;
    }
    if (c_library::is_digit(uint8_t(*p))) error_of(l, "invalid format (width or precision too long)", nullptr);
    if (p - format + 2 > kFormSize) error_of(l, "invalid format (too long)", nullptr);
    form[0] = '%';
    std::strncpy(form + 1, format, size_t(p - format + 1));
    form[p - format + 2] = '\0';
    return p;
}

int32_t string_format(State* l) {
    struct Frame {                                         // what the program's function keeps on its stack
        Buffer buffer;
        char item[kItemSize];
        char form[kFormSize];
        int32_t has_precision;
    };
    constexpr uint32_t kBytes = (sizeof(Frame) + 15) & ~15u;
    Frame& frame = *static_cast<Frame*>(guest::ptr(port::push_stack(kBytes)));
    Buffer& b = frame.buffer;
    int32_t argument = 1;
    uint32_t length;
    const char* format = check_lstring(l, argument, &length);
    const char* end = format + length;
    buffer_start(l, &b);
    while (format < end) {
        if (*format != '%' || *++format == '%') buffer_put(&b, *format++); // plain text, or %%
        else {
            frame.has_precision = 0;
            if (c_library::is_digit(uint8_t(*format)) && format[1] == '$') error_of(l, "obsolete option (d$) to `format'", nullptr);
            ++argument;
            format = scan_format(format, l, frame.form, &frame.has_precision);
            switch (*format++) {
            case 'c': case 'd': case 'i':
            case 'o': case 'u': case 'x': case 'X':
                c_library::format_word(frame.item, frame.form, uint32_t(check_integer(l, argument)));
                break;
            case 'e': case 'E': case 'f': case 'g': case 'G':
                c_library::format_number(frame.item, frame.form, double(check_number(l, argument)));
                break;
            case 'q': add_quoted(l, &b, argument); continue;
            case 's': {
                uint32_t text_length;
                const char* s = check_lstring(l, argument, &text_length);
                if (!frame.has_precision && text_length >= 100) { // too long for the item: the string itself
                    push_value(l, argument);
                    buffer_add_value(&b);
                    continue;
                }
                c_library::format_word(frame.item, frame.form, guest::to_guest(s));
                break;
            }
            default: error_of(l, "invalid option to `format'", nullptr); break;
            }
            buffer_add(&b, frame.item, uint32_t(std::strlen(frame.item)));
        }
    }
    buffer_result(&b);
    port::pop_stack(kBytes);
    return 1;
}

int32_t open_string(State* l) {
    open_library(l, "string", guest::ptr<const addr>(original::kStringFunctions), 0);
    return 1;
}
}
