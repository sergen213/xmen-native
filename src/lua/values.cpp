// lobject.c, and the two conversions of lvm.c. Numbers become texts with "%.5g" of the program's C library.
#include "lua/lua.h"
#include "lua/original.h"
#include <bit>
#include <cstring>

namespace xmn::lua {
int32_t log2_floor(uint32_t x) { return int32_t(std::bit_width(x)) - 1; }

int32_t raw_equal(const Value* a, const Value* b) {
    if (a->type != b->type) return 0;
    switch (a->type) {
    case kNil: return 1;
    case kNumber: return a->number == b->number;
    default: return a->object == b->object;                // booleans, pointers and objects alike
    }
}

int32_t text_to_number(const char* text, Number* result) {
    Ptr<char>& end = *static_cast<Ptr<char>*>(guest::ptr(port::push_stack(16)));
    const Number number = Number(original::read_number(text, &end));
    const char* rest = end.get();
    port::pop_stack(16);
    if (rest == text) return 0;                            // no number
    while (original::is_space(uint8_t(*rest))) ++rest;
    if (*rest != '\0') return 0;                           // something behind it
    *result = number;
    return 1;
}

void push_text(const char* text, State* l) {
    Value* top = l->top.get();
    top->type = kString;
    top->object = guest::to_guest(new_string(l, text));
    check_stack(l, 1);
    l->top.value += sizeof(Value);
}

namespace {
void push_part(State* l, const char* text, uint32_t length) {
    Value* top = l->top.get();
    top->type = kString;
    top->object = guest::to_guest(new_string(l, text, length));
    check_stack(l, 1);
    l->top.value += sizeof(Value);
}
void push_number(State* l, Number n) {
    l->top->set_number(n);
    check_stack(l, 1);
    l->top.value += sizeof(Value);
}
} // namespace

const char* push_formatted_list(State* l, const char* format, const uint32_t* arguments) {
    int32_t count = 1;                                     // of the formats, to name the arguments of concat
    int32_t parts = 1;                                     // values on the stack
    push_part(l, "", 0);
    for (const char* mark = std::strchr(format, '%'); mark; mark = std::strchr(format, '%')) {
        push_part(l, format, uint32_t(mark - format));
        switch (mark[1]) {
        case 's': push_text(guest::ptr<const char>(*arguments++), l); break;
        case 'c': {
            char text[2] = {char(*arguments++), '\0'};
            push_text(text, l);
            break;
        }
        case 'd': push_number(l, Number(int32_t(*arguments++))); break;
        case 'f': {
            double v;
            std::memcpy(&v, arguments, 8);
            arguments += 2;
            push_number(l, Number(v));
            break;
        }
        case '%': push_part(l, "%", 1); break;
        default: break;                                    // the letter is dropped
        }
        parts += 2;
        count += 2;
        format = mark + 2;
    }
    push_text(format, l);
    const int32_t last = int32_t(l->top.value - l->base.value) / int32_t(sizeof(Value)) - 1;
    original::concatenate(l, parts + 1, last);
    l->top.value -= uint32_t(count) * uint32_t(sizeof(Value));
    return l->top.get()[-1].string()->text();
}

void chunk_name(char* out, const char* source, int32_t size) {
    if (*source == '=') {                                  // a name that is shown as it is
        std::strncpy(out, source + 1, size_t(size));
        out[size - 1] = '\0';
    } else if (*source == '@') {                           // a file name
        ++source;
        size -= 8;                                         // sizeof(" `...' ")
        const int32_t length = int32_t(std::strlen(source));
        out[0] = '\0';
        if (length > size) {
            source += length - size;                       // the last part
            std::strcat(out, "...");
        }
        std::strcat(out, source);
    } else {                                               // the text itself: its first line
        int32_t length = int32_t(std::strcspn(source, "\n"));
        size -= 17;                                        // sizeof(" [string \"...\"] ")
        if (length > size) length = size;
        std::strcpy(out, "[string \"");
        if (source[length] != '\0') {
            std::strncat(out, source, size_t(length));
            std::strcat(out, "...");
        } else std::strcat(out, source);
        std::strcat(out, "\"]");
    }
}

const Value* to_number(const Value* v, Value* converted) {
    if (v->type == kNumber) return v;
    if (v->type != kString) return nullptr;
    Number n;
    if (!text_to_number(v->string()->text(), &n)) return nullptr;
    converted->set_number(n);
    return converted;
}

int32_t to_text(State* l, Value* v) {
    if (v->type != kNumber) return 0;
    char* text = static_cast<char*>(guest::ptr(port::push_stack(32)));
    original::print_number(text, original::kNumberFormat, double(v->number));
    v->type = kString;
    v->object = guest::to_guest(new_string(l, text));
    port::pop_stack(32);
    return 1;
}
}
