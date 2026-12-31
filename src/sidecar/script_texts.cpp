// The texts that scripts keep, narrow and wide, and the allocator of the scripts.
#include "sidecar/original_script.h"
#include "sidecar/script.h"
#include <cstring>

namespace xmn::sidecar {
namespace {
void* script_memory() { return guest::ptr(guest::ref<addr>(original::kScriptMemory)); }
void* take_block(void* memory, uint32_t bytes, uint32_t line) {
    return port::virtual_call<void*>(memory, MemoryManager::Take, bytes, 0u, guest::ptr<const char>(original::kScriptFile), line);
}
constexpr uint32_t kTextLine = 0x3e, kOldTextLine = 0x42;
uint32_t length_of(const char* text) { return uint32_t(std::strlen(text)); }
uint32_t units_of(const char16_t* text) {
    uint32_t n = 0;
    while (text[n]) ++n;
    return n;
}
}
void* script_take(uint32_t bytes, uint32_t line) { return take_block(script_memory(), bytes, line); }
void script_release(void* block, uint32_t line) {
    port::virtual_call<void>(script_memory(), MemoryManager::Release, block, guest::ptr<const char>(original::kScriptFile), line);
}
void* script_resize(void* block, uint32_t bytes) {
    return port::virtual_call<void*>(script_memory(), MemoryManager::Resize, block, bytes, 0u, guest::ptr<const char>(original::kScriptFile), 0x67au);
}
void script_free(void* block) { script_release(block, 0x67f); }

// ---- narrow texts -------------------------------------------------------------------------------------------------------------------
void ScriptText::assign(const char* from) {
    const uint32_t bytes = length_of(from) + 1;             // before the old one goes: `from` may be in it
    if (text) script_release(text.get(), kOldTextLine);
    text = zge::ptr_to(static_cast<char*>(script_take(bytes, kTextLine)));
    for (uint32_t i = 0; i < bytes; ++i) text.get()[i] = from[i];
}
ScriptText* ScriptText::construct(const char* from) {
    unused = 0;
    text = {};
    assign(from);
    return this;
}
ScriptText* ScriptText::construct_copy(const ScriptText* from) { return construct(from->c_str()); }
void ScriptText::reserve(uint32_t length) {
    char* const old = text.get();
    uint32_t used = 0;
    if (old) {
        used = length_of(old);
        if (length < used) return;
    }
    if (!length) return;
    text = zge::ptr_to(static_cast<char*>(script_take(length + 1, kTextLine)));
    if (!old) {
        text.get()[0] = 0;
        return;
    }
    for (uint32_t i = 0; i < used + 1; ++i) text.get()[i] = old[i];
    script_release(old, kOldTextLine);
}
void ScriptText::release() {
    if (text) script_release(text.get(), kOldTextLine);
}

// ---- wide texts ---------------------------------------------------------------------------------------------------------------------
uint32_t ScriptWideText::length() const { return text ? units_of(text.get()) : 0; }
void ScriptWideText::assign(const char16_t* from) {
    const uint32_t bytes = units_of(from) * 2 + 2;
    if (text) script_release(text.get(), kOldTextLine);
    text = zge::ptr_to(static_cast<char16_t*>(script_take(bytes, kTextLine)));
    std::memcpy(text.get(), from, bytes);
}
ScriptWideText* ScriptWideText::construct(const char16_t* from) {
    unused = 0;
    text = {};
    assign(from);
    return this;
}
ScriptWideText* ScriptWideText::construct_wide(const ScriptText* from) {
    unused = 0;
    text = {};
    const uint32_t length = from->text ? length_of(from->text.get()) : 0;
    if (!length) return this;
    text = zge::ptr_to(static_cast<char16_t*>(script_take(length * 2 + 2, kTextLine)));
    const auto* const bytes = reinterpret_cast<const uint8_t*>(from->c_str());
    for (uint32_t i = 0; i < length; ++i) text.get()[i] = bytes[i];
    text.get()[length] = 0;
    return this;
}
void ScriptWideText::reserve(uint32_t length) {
    char16_t* const old = text.get();
    uint32_t used = 0;
    if (old) {
        used = units_of(old);
        if (length < used) return;
    }
    if (!length) return;
    text = zge::ptr_to(static_cast<char16_t*>(script_take(length * 2 + 2, kTextLine)));
    if (!old) {
        text.get()[0] = 0;
        return;
    }
    std::memcpy(text.get(), old, used * 2 + 2);
    script_release(old, kOldTextLine);
}
void ScriptWideText::release() {
    if (text) script_release(text.get(), kOldTextLine);
}
ScriptText* ScriptWideText::narrow(ScriptText* made) const {
    const uint32_t length = text ? units_of(text.get()) : 0;
    if (!length) {
        made->unused = 0;
        made->text = {};
        return made;
    }
    port::Temporary<ScriptText> copy;                        // the original makes it in a text of its own first
    copy->reserve(length + 1);
    char* const bytes = const_cast<char*>(copy->c_str());
    for (uint32_t i = 0; i < length; ++i) bytes[i] = char(text.get()[i]);
    bytes[length] = 0;
    made->construct(copy->c_str());
    copy->release();
    return made;
}

// ---- the lists of texts -------------------------------------------------------------------------------------------------------------
template <class Text> typename TextList<Text>::Node* TextList<Text>::Node::construct(const Text* from) {
    text = {};
    text.assign(from->c_str());
    previous = next = {};
    return this;
}
template <class Text> void TextList<Text>::push_back(Ptr<Node>* made, const Text* from) {
    auto* n = static_cast<Node*>(script_take(sizeof(Node), kTextLine));
    n->construct(from);                                      // as the program, which cannot go on without
    n->previous = last;
    if (last) last->next = zge::ptr_to(n);
    else first = zge::ptr_to(n);
    last = zge::ptr_to(n);
    *made = zge::ptr_to(n);
}
template <class Text> void TextList<Text>::remove(const Ptr<Node>* which) {
    Node* const n = which->get();
    (n->next ? n->next->previous : last) = n->previous;
    (n->previous ? n->previous->next : first) = n->next;
    n->text.release();
    script_release(n, kOldTextLine);
}
template <class Text> void TextList<Text>::clear() {
    for (Node* n = first.get(); n;) {
        Node* const gone = n;
        n = n->next.get();
        gone->text.release();
        script_release(gone, kOldTextLine);
    }
    first = last = {};
}
template struct TextList<ScriptText>;
template struct TextList<ScriptWideText>;

namespace {
template <class Text> Text* new_entry(TextList<Text>& list) {
    constexpr uint32_t kKept = 20;
    uint32_t count = 0;
    for (const auto* n = list.first.get(); n; n = n->next.get()) ++count;
    if (count > kKept) {
        const port::Temporary<Ptr<typename TextList<Text>::Node>> gone;
        *gone = list.last;                                   // sic: the newest one goes
        list.remove(&*gone);
    }
    const port::Temporary<Ptr<typename TextList<Text>::Node>> made;
    const port::Temporary<Text> empty;
    list.push_back(&*made, &*empty);
    empty->release();
    return &list.last->text;
}
}
ScriptText* ScriptManager::new_text() { return new_entry(texts); }
ScriptWideText* ScriptManager::new_wide_text() { return new_entry(wide_texts); }
} // namespace xmn::sidecar
