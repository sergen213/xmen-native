#include "menus/original_sidecar.h"
#include "menus/sidecar.h"
#include "zge/text.h"
#include <cstring>

namespace xmn::menus::sidecar {
namespace {
enum MemoryFunction : uint32_t { Take = 0, Release = 2 };
constexpr uint32_t kLongestText = 0x200;
void* memory() { return port::virtual_call<void*>(original::service(original::kMemoryService), 0); }
}
void* take(uint32_t bytes, const Place& p) { return port::virtual_call<void*>(memory(), Take, bytes, 0u, static_cast<const char*>(p.file), p.line); }
void release(void* p, const Place& from) { port::virtual_call<void>(memory(), Release, p, static_cast<const char*>(from.file), from.line); }

uint32_t widen(char16_t* to, const char* from) {
    const char* p = from;
    do *to++ = char16_t(int8_t(*p)); while (*p++);
    return uint32_t(p - from - 1);
}
uint32_t narrow(char* to, const char16_t* from) {
    const char16_t* p = from;
    do *to++ = char(*p); while (*p++);
    return uint32_t(p - from - 1);
}
bool is(const char* name, OriginalText other) { return std::strcmp(name, other) == 0; }

bool Listener::set_text(const char* name, const char* t) const {
    const port::Temporary<std::array<char16_t, kLongestText>> wide;
    const uint32_t length = widen(wide->data(), t);
    return tree->call(Tree::SetText, name, wide->data(), length);
}
int32_t Listener::number(const char* name, int32_t otherwise) const {
    const port::Temporary<int32_t> value;
    return tree->call(Tree::Number, name, &*value) ? *value : otherwise;
}
char* Listener::text(const char* name, char* to, const char* otherwise) const {
    const port::Temporary<uint32_t> size;
    const port::Temporary<std::array<char16_t, kLongestText>> wide;
    *size = kLongestText;
    if (tree->call(Tree::Text, name, wide->data(), &*size)) return narrow(to, wide->data()), to;
    return otherwise ? zge::copy_text(to, otherwise) : nullptr;
}
bool Listener::add(const char* path, int32_t kind) const {
    const port::Temporary<std::array<char, 0x100>> parent;
    char* const last = std::strrchr(zge::copy_text(parent->data(), path), '/');
    *last = 0;
    return tree->call(Tree::Add, parent->data(), &last[1], kind);
}
} // namespace xmn::menus::sidecar
