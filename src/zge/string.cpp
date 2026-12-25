#include "zge/string.h"
#include "zge/memory.h"
#include "zge/original.h"
#include <algorithm>
#include <cstring>

namespace xmn::zge {
namespace {
bool is_space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
Ptr<char> to(char* p) { return {guest::to_guest(p)}; }
}
void String::reserve(uint32_t length) {
    if (length < kLocal - 1) {
        capacity = kLocal - 1;
        text = to(local);
    } else {
        capacity = length;
        text = to(static_cast<char*>(operator_new(length + 1)));
    }
}
String* String::create(const char* from) {
    table = original::kStringTable;
    if (!from) from = "";
    length = uint32_t(std::strlen(from));
    reserve(length);
    std::strcpy(text.get(), from);
    return this;
}
String* String::create(const String& from) {
    table = original::kStringTable;
    length = from.length;
    reserve(length);
    std::strcpy(text.get(), from.text.get());
    return this;
}
void String::destroy() {
    table = original::kStringTable;
    if (text && text.get() != local) operator_delete(text.get());
}
String* String::assign(const String& from) {
    if (this == &from) return this;
    if (from.length > length) {
        if (text.get() != local) operator_delete(text.get());
        reserve(from.length);
    }
    length = from.length;
    std::strcpy(text.get(), from.text.get());
    return this;
}
String* String::append(const String& more) {
    length += more.length;
    if (length > capacity) {
        char* const old = text.get();
        reserve(length);
        std::strcpy(text.get(), old);
        if (old != local) operator_delete(old);
    }
    std::strcat(text.get(), more.text.get());
    return this;
}
void String::push_back(char c) {
    if (length == capacity) {
        char* const old = text.get();
        reserve(capacity * 2 + 2);
        std::strcpy(text.get(), old);
        if (old != local) operator_delete(old);
    }
    text.get()[length] = c;
    text.get()[++length] = 0;
}
int32_t String::find(uint32_t from, const char* what) const {
    const auto count = uint32_t(std::strlen(what));
    for (int32_t left = int32_t(length - count - from); left >= 0; --left, ++from)
        if (std::strncmp(text.get() + from, what, count) == 0) return int32_t(from);
    return -1;
}
String* part(String* result, String& of, uint32_t from, uint32_t until) {
    if (from > until) std::swap(from, until);
    char* const end = of.text.get() + until;
    const char behind = *end;
    *end = 0;
    TemporaryString piece(of.text.get() + from);
    of.text.get()[until] = behind;
    return result->create(*piece);
}
String* lower_case(String* result, const String& of) {
    TemporaryString copy(of.text.get());
    for (uint32_t i = 0; i < of.length; ++i) {
        char& c = copy->text.get()[i];
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    }
    return result->create(*copy);
}
String* trimmed(String* result, const String& of) {
    TemporaryString copy(of.text.get());
    const char* const text = of.text.get();
    uint32_t from = 0, until = copy->length;
    while (from < of.length && is_space(text[from])) ++from;
    while (until > from + 1 && is_space(text[until - 1])) --until;
    return part(result, *copy, from, until);
}
} // namespace xmn::zge
