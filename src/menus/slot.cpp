#include "menus/slot.h"
#include "menus/original.h"
#include "zge/text.h"

namespace xmn::menus {
Application* application() { return original::application().get(); }
Slot* root() { return reinterpret_cast<Slot*>(application()); }
Component* component(Slot* s) { return static_cast<Component*>(world::original::dynamic_cast_to(s, 0, original::kSlotType, original::kComponentType, 0)); }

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
