#include "zge/text_table.h"
#include "zge/files.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/text.h"
#include "core/c_library.h"
#include <cstring>
#include <string>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
Ptr<TextTable>& table() { return ref<Ptr<TextTable>>(original::kTexts); }
bool in_name(char c) { return c_library::is_letter_or_digit(c) || c == '_' || c == '-'; } // the first use on a thread takes memory for it
} // namespace
TextTable* build_texts(TextTable* t, const TextFile* f) {
    constexpr uint32_t kHeader = 16;
    const uint32_t bytes = f->bytes - kHeader;
    if (!t) t = static_cast<TextTable*>(engine_heap().allocate(16, bytes + sizeof(TextTable)));
    auto* const entries = reinterpret_cast<TextTable::Entry*>(t + 1);
    std::memcpy(static_cast<void*>(entries), f->entries, bytes);
    *t = {f->count, ptr_to(entries), ptr_to(reinterpret_cast<Ptr<const char>*>(entries + f->count))};
    for (uint32_t i = 0; i < t->count; ++i) t->texts.get()[i].value += guest::to_guest(entries) - kHeader;
    return t;
}
TextTable* load_texts(TextTable* where, const char* path) {
    const port::Temporary<uint32_t> bytes;
    auto* const f = static_cast<TextFile*>(load_file(path, &*bytes));
    if (!f) return nullptr;
    TextTable* const t = build_texts(where, f);
    engine_heap().release(f);
    return t;
}
void release_texts(TextTable* t) {
    engine_heap().release(t);
    if (table().get() == t) table() = {};
}
void use_texts(TextTable* t) { table() = ptr_to(t); }
const char* text_by_number(uint32_t number) {
    const auto of_platform = [](addr name) { return original::platform_text(ref<addr>(original::kPlatformTexts), name); };
    switch (number) {
    case 985: return of_platform(original::kSaveDamaged);
    case 992: return of_platform(original::kUnableToSave);
    case 981: return of_platform(original::kNoSpace);
    case 14: if (ref<uint32_t>(original::kPlatform) == 1) return of_platform(original::kAlkaliObjective); break;
    default: break;
    }
    return table()->texts.get()[number].get();
}
const char* text(uint32_t name) {
    if (const TextTable* const t = table().get()) {
        const TextTable::Entry* const e = t->entries.get();
        for (uint32_t i = 0; i < t->count && e[i].name <= name; ++i) if (e[i].name == name) return text_by_number(e[i].number);
    }
    return ptr<char>(original::kMissingText);
}
void insert_texts(char* to, const char* from) {
    if (!to) return;
    *to = 0;
    if (!from) return;
    for (const char* p = from; *p;) {
        if (*p != '$') {
            if (p != from || *p != '~') *to++ = *p;
            ++p;
            continue;
        }
        const char* const start = ++p;
        while (in_name(*p)) ++p;
        const std::string name(start, p);
        const char* const found = text(name_hash(0, name.c_str()));
        if (*found == '~') insert_texts(to, found + 1);
        else copy_text(to, *found ? found : ("$" + name).c_str());
        to += std::strlen(to);
    }
    *to = 0;
}
} // namespace xmn::zge
