#pragma once
// What the library keeps as functions of their own for its maps and lists: one set for each of the three kinds of map of "Kerning.cpp",
// which holds distances by letter, pairs by first letter and pairs by font.
#include "menus/original_sidecar.h"
#include "menus/sidecar_text.h"
#include "port/port.h"
#include <type_traits>

namespace xmn::menus::sidecar {
inline constexpr Place kNewElement{original::kListSource, 0x57}, kOldElement{original::kListSource, 0x5d};
inline addr table_for(const Distances*) { return original::kDistancesTable; }
inline addr table_for(const Pairs*) { return original::kPairsTable; }

// Frees a node with all below it.
template <class K, class V> void destroy_nodes(Map<K, V>* m, typename Map<K, V>::Node* n) {
    if (n->less) destroy_nodes(m, n->less.get());
    if (n->more) destroy_nodes(m, n->more.get());
    if constexpr (!std::is_arithmetic_v<V>) clear(&n->value);
    release(n, kOldElement);
}
// Hangs a node below `at`; a second node with the same key is freed instead.
template <class K, class V> void insert_node(Map<K, V>*, typename Map<K, V>::Node* made, typename Map<K, V>::Node* at) {
    while (made->key != at->key) {
        auto& next = made->key < at->key ? at->less : at->more;
        if (!next) {
            next = {guest::to_guest(made)};
            made->parent = {guest::to_guest(at)};
            return;
        }
        at = next.get();
    }
    if constexpr (!std::is_arithmetic_v<V>) clear(&made->value);
    release(made, kOldElement);
}
// Makes a node and hangs it into the map. `to` gets the node, also if it was freed as a second one.
template <class K, class V> Ptr<typename Map<K, V>::Node>* insert_new(Map<K, V>* m, Ptr<typename Map<K, V>::Node>* to, const K* key, const V* value) {
    using Node = typename Map<K, V>::Node;
    auto* const made = static_cast<Node*>(take(sizeof(Node), kNewElement));
    made->key = *key;
    made->parent = made->less = made->more = {};
    if constexpr (std::is_arithmetic_v<V>) {
        made->value = *value;
    } else {
        // The library copies the value, shares its nodes with the copy and destroys that at once. All values that it gets are empty.
        V copy{};
        copy.table = table_for(value);
        copy.root = value->root;
        made->value.table = copy.table;
        made->value.root = copy.root;
        clear(&copy);
    }
    if (!m->root) m->root = {guest::to_guest(made)};
    else insert_node(m, made, m->root.get());
    *to = {guest::to_guest(made)};
    return to;
}
// The value of a key; an empty one is made if there is none. (The library gives a new number no particular value.)
template <class K, class V> V* entry(Map<K, V>* m, const K* key) {
    if (auto* const n = m->find(*key)) return &n->value;
    V empty{};
    if constexpr (!std::is_arithmetic_v<V>) empty.table = table_for(&empty);
    Ptr<typename Map<K, V>::Node> made{};
    insert_new(m, &made, key, &empty);
    V* const value = &m->find(*key)->value;
    if constexpr (std::is_arithmetic_v<V>) port::garbage(value, sizeof *value);
    return value;
}
// Puts a copy of a line at the end of the list.
Ptr<Line>* add_line(List<Line>*, Ptr<Line>* to, const Line* value);
} // namespace xmn::menus::sidecar
