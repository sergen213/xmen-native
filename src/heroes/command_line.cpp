#include "heroes/command_line.h"
#include "heroes/original.h"

namespace xmn::heroes {
void CommandLine::create(Option* options_, int32_t count_) {
    options = keep(options_);
    count = count_;
}
int32_t CommandLine::find(const char* name) const {
    for (int32_t i = 0; i < count; ++i)
        if (!original::compare_text(options.get()[i].name.get(), name)) return i;
    return -1;
}
void split_option(const char* text, char* name, char* value) {
    const auto is_space = [](char c) { return c == ' ' || c == '\t'; };
    const int32_t length = int32_t(std::strlen(text));
    int32_t i = 1;                                 // behind the sign
    for (; i < length && text[i] != '='; ++i) if (!is_space(text[i])) *name++ = text[i];
    *name = 0;
    for (++i; i < length; ++i) if (!is_space(text[i])) *value++ = text[i];
    *value = 0;
}
void CommandLine::run(int32_t arguments, const Ptr<char>* values) const {
    struct Words { char name[0x80], value[0x78]; };
    if (!options) return;
    const int32_t any = find(guest::ptr<const char>(original::kAnyOptionText));
    const port::addr other = any >= 0 ? options.get()[any].handler : 0;
    for (int32_t i = 0; i < arguments; ++i) {
        const char* const text = values[i].get();
        if (text[0] != '/' && text[0] != '-') continue;
        if (const char letter = text[1] | 0x20; letter < 'a' || letter > 'z') continue;
        const StackObject<Words> w;
        split_option(text, w->name, w->value);
        const int32_t which = find(w->name);
        if (const port::addr handler = which >= 0 ? options.get()[which].handler : other)
            port::Original<void(const char*, const char*)>::call(handler, port::Convention::Cdecl, w->name, w->value);
    }
}
} // namespace xmn::heroes
