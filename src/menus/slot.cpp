#include "menus/slot.h"
#include "menus/actions.h"
#include "menus/components.h"
#include "menus/original.h"
#include "zge/text.h"
#include <algorithm>
#include <cstring>
#include <span>
#include <string>

namespace xmn::menus {
Application* application() { return original::application().get(); }
Slot* root() { return reinterpret_cast<Slot*>(application()); }
namespace {
bool is_one_of(const Slot* s, std::span<const addr> tables) { return s && std::ranges::contains(tables, s->table); }
}
Component* component(Slot* s) { return is_one_of(s, original::kComponentTables) ? static_cast<Component*>(s) : nullptr; }
Property* property(Slot* s) { return is_one_of(s, original::kPropertyTables) ? static_cast<Property*>(s) : nullptr; }
Action* action(Slot* s) { return is_one_of(s, original::kActionTables) ? static_cast<Action*>(s) : nullptr; }

void Slot::construct(const char* own_name, uint32_t kind) {
    constexpr uint8_t kNotSet = 0x90;                       // these keep what was in the memory
    table = original::kSlotTable;
    index = {};
    indexed = 0;
    first = parent = next = {};
    anchor = TopLeft;
    flags = uint8_t((flags & kNotSet) | (kind & 8 ? ReadOnly : 0) | (kind & 4 ? 0 : Listed) | (kind & (ForeignName | NotDeleted)));
    if (own_name && *own_name == '_') flags |= ReadOnly, ++own_name;
    if (flags & ForeignName) {
        text_of_name = {guest::to_guest(own_name)};
        name = zge::name_hash(0, own_name);
    } else if (own_name) set_text_of_name(own_name);
    else {
        flags |= ForeignName;
        text_of_name = {guest::to_guest(static_cast<const char*>(original::kNoText))};
        name = 0;
    }
    next_found = 0;
    for (uint32_t i = 0; i < 4; ++i) found[i] = {}, names_found[i] = 0;
}
void Slot::set_text_of_name(const char* text) {
    const auto bytes = uint32_t(std::strlen(text)) + 1;
    auto* const copy = static_cast<char*>(take(bytes));
    text_of_name = {guest::to_guest(copy)};
    std::memcpy(copy, text, bytes);
    name = zge::name_hash(0, text);
}
void Slot::destruct() {
    table = original::kSlotTable;
    if (index) release(index.get()), index = {};
    for (Slot* s = first.get(); s;) {
        Slot* const after = s->next.get();
        if (!(s->flags & NotDeleted)) s->remove();
        s = after;
    }
    detach();
    if (!(flags & ForeignName) && text_of_name) release(const_cast<char*>(text_of_name.get())), text_of_name = {};
}
Slot* Slot::destroy(uint32_t with_memory) {
    destruct();
    if (with_memory & 1) release(this);
    return this;
}
void Slot::set_name(uint32_t n) {
    if (!(flags & ForeignName) && text_of_name) release(const_cast<char*>(text_of_name.get()));
    flags |= ForeignName;
    text_of_name = {guest::to_guest(static_cast<const char*>(original::kOnlyHash))};
    name = n;
}
void Slot::set_name(const char* text) {
    if (!(flags & ForeignName) && text_of_name) release(const_cast<char*>(text_of_name.get()));
    set_text_of_name(text);
    flags &= uint8_t(~ForeignName);
}
void Slot::forget_found(const Slot* s) {
    if (Indexed* const all = index.get()) for (int32_t i = 0; i < indexed; ++i) if (all[i].slot.get() == s) { all[i].slot = {}; break; }
    for (uint32_t i = 0; i < 4; ++i) if (found[i].get() == s) found[i] = {}, names_found[i] = 0;
}
void Slot::detach() {
    if (!parent) return;
    parent->forget_found(this);
    if (Slot* s = parent->first.get(); s == this) parent->first = next;
    else {
        while (s->next && s->next.get() != this) s = s->next.get();
        if (!s->next) return;                               // not there: the parent stays
        s->next = next;
    }
    parent = next = {};
}
void Slot::attach_to(Slot* to) {
    if (to->first && (!to->index || flags & Listed)) {
        Slot* last = to->first.get();
        while (last->next) last = last->next.get();
        next = {};
        parent = {guest::to_guest(to)};
        last->next = {guest::to_guest(this)};
    } else {
        parent = {guest::to_guest(to)};
        next = to->first;
        to->first = {guest::to_guest(this)};
    }
}
bool Slot::raise(Slot* child) {
    Slot* before = nullptr;
    for (Slot* s = first.get(); s; before = s, s = s->next.get()) {
        if (s != child || !s->next) continue;
        Slot* const over = child->next.get();
        const Ptr<Slot> rest = over->next;
        // Nothing points to the first child: the one behind it is lost in the original, too.
        (before ? before : child)->next = {guest::to_guest(over)};
        over->next = {guest::to_guest(child)};
        child->next = rest;
        return true;
    }
    return false;
}
void Slot::build_index() {
    constexpr int8_t kFewest = 7;                           // children; with less a walk is quick enough
    if (index) release(index.get()), index = {};
    indexed = 0;
    for (const Slot* s = first.get(); s; s = s->next.get()) ++indexed;
    if (indexed >= kFewest) {
        indexed += 2;
        auto* const all = static_cast<Indexed*>(take(uint32_t(indexed) * uint32_t(sizeof(Indexed))));
        index = {guest::to_guest(all)};
        all[0] = {zge::name_hash(0, "THIS"), {guest::to_guest(this)}};
        all[1] = {zge::name_hash(0, "ROOT"), {guest::to_guest(root())}};
        uint32_t n = 2;
        for (Slot* s = first.get(); s; s = s->next.get()) all[n++] = {s->name, {guest::to_guest(s)}};
        std::ranges::stable_sort(std::span(all, size_t(indexed)), {}, &Indexed::name);
    }
    for (Slot* s = first.get(); s; s = s->next.get()) s->build_index();
}
void Slot::set_anchor(uint32_t wanted) {
    constexpr uint32_t kNames[] = {zge::name_hash(0, "TOPLEFT"), zge::name_hash(0, "TOPRIGHT"), zge::name_hash(0, "TOPCENTER"), zge::name_hash(0, "BOTTOMLEFT"), zge::name_hash(0, "BOTTOMRIGHT"),
        zge::name_hash(0, "BOTTOMCENTER"), zge::name_hash(0, "MIDDLELEFT"), zge::name_hash(0, "MIDDLERIGHT"), zge::name_hash(0, "MIDDLECENTER")};
    const auto* const found_name = std::ranges::find(kNames, wanted);
    anchor = found_name == std::end(kNames) ? uint8_t(TopLeft) : uint8_t(found_name - kNames);
}
Slot* Slot::walk(const uint32_t* names, int32_t count) {
    Slot* s = this;
    for (int32_t i = 0; s && i < count; ++i) s = s->child(names[i]);
    return s;
}
void path_of(const Slot* s, char* to) {                     // without the root
    std::string path;
    for (; s && s != root(); s = s->parent.get()) if (s->text_of_name) path = path.empty() ? s->text_of_name.get() : std::string(s->text_of_name.get()) + '.' + path;
    std::strcpy(to, path.c_str());
}

Slot* Slot::child(uint32_t wanted) {
    for (uint32_t i = 0; i < 4; ++i) if (names_found[i] == wanted) return found[i].get();
    if (wanted == zge::name_hash(0, "PARENT")) return parent.get();
    const auto remember = [&](Slot* s) {
        names_found[next_found] = wanted;
        found[next_found] = {guest::to_guest(s)};
        next_found = (next_found + 1) & 3;
        return s;
    };
    if (const Indexed* const all = index.get()) {
        int32_t low = 0, high = indexed - 1;
        while (low < high) {
            const int32_t rest = high - low;
            if (rest <= 4) {
                for (int32_t i = low; i <= high; ++i) if (all[i].name == wanted) return remember(all[i].slot.get());
                break;
            }
            const int32_t middle = low + rest / 2;
            if (wanted == all[middle].name) return remember(all[middle].slot.get());
            if (wanted < all[middle].name) high = middle - 1;
            else low = middle + 1;
        }
    } else {
        if (wanted == zge::name_hash(0, "THIS")) return this;
        if (wanted == zge::name_hash(0, "ROOT")) return original::root_of_menus().get();
    }
    if (!first) port::virtual_call<void>(this, 1);          // makes the children, if it has some
    for (Slot* s = first.get(); s; s = s->next.get()) if (s->name == wanted) return remember(s);
    return nullptr;
}

Slot* find(Slot* s, const char* path) {
    const auto belongs_to_name = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; };
    while (s) {
        if (!belongs_to_name(*path)) return nullptr;
        uint32_t name = 0;
        for (; belongs_to_name(*path); ++path) name = zge::name_hash(name, (const char[]){*path, 0});
        s = s->child(name);
        if (*path++ != '.') break;
    }
    return s;
}
} // namespace xmn::menus
