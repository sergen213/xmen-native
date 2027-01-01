#pragma once
// The containers of the menu library "Sidecar" (its "sl::" templates, which the menu code of the game uses as well) and its memory.
// Trees are sorted and never balanced. Every node and text comes from the memory manager, which is told the file and line of the caller.
#include "image/start.h"
#include "port/port.h"
#include "zge/callback.h"

namespace xmn::sidecar {
using guest::addr;
using port::Ptr;

struct Place {                                              // in the source of the library
    addr file;
    uint32_t line;
    constexpr Place(addr in_file, uint32_t at_line) : file(in_file), line(at_line) {}
    template <class Text> requires requires(const Text& text) { text.at; } constexpr Place(const Text& in_file, uint32_t at_line) : file(in_file.at), line(at_line) {}
};
inline const image::Text kMemoryHeader{0x7f6070, "c:\\ports\\xmen3\\sidecar source\\runtime\\sidecarsdk\\IMemoryManager.h"};             // "IMemoryManager.h", where the templates of the library take their memory
inline const Place kNewObject{kMemoryHeader, 0x57}, kOldObject{kMemoryHeader, 0x5d};

struct MemoryManager {                                      // "IAllocator": what "IMemoryManager" hands out
    enum Function : uint32_t { Take = 0, Resize = 1, Release = 2, End = 3 };
    addr table;
};
inline MemoryManager* memory() { return port::virtual_call<MemoryManager*>(guest::ref<Ptr<void*>>(0x9b17b8).get(), 0); } // "IMemoryManager", slot 0
inline void* take(uint32_t bytes, const Place& p, uint32_t alignment = 0) {
    return port::virtual_call<void*>(memory(), MemoryManager::Take, bytes, alignment, guest::ptr<const char>(p.file), p.line);
}
inline void release(void* block, const Place& from) { port::virtual_call<void>(memory(), MemoryManager::Release, block, guest::ptr<const char>(from.file), from.line); }
// A text of the library. Its first word is never read or written by any function of the class.
struct String {
    uint32_t unused;
    Ptr<char> text;

    const char* c_str() const { return text ? text.get() : reinterpret_cast<const char*>(this); } // as in the original
    void assign(const char* from);                          // a copy of its own; the old one is released first
    void destroy();                                         // releases the copy, the pointer stays
    // -1, 0 or 1 by signed bytes, with one twist: of two texts where one begins with the other, the longer one comes first.
    int32_t compare(const char* other) const;
    void append(const String& other);
};
static_assert(sizeof(String) == 8);

// Whether a new key belongs in front of the key of a node. (Node keys are compared with the new one, not the other way round.)
template <class K> bool belongs_before(const K& made, const K& node) { return made < node; }
inline bool belongs_before(const String& made, const String& node) { return made.compare(node.text.get()) < 0; }
template <class K> void destroy_key(K&) {}
inline void destroy_key(String& key) { key.destroy(); }

// Lists ("sl::list") that own their elements. T has the members next and previous.
template <class T> struct List {
    Ptr<T> first, last;
    void add(T* e) {
        e->previous = last;
        if (last) last->next = zge::ptr_to(e);
        else first = zge::ptr_to(e);
        last = zge::ptr_to(e);
    }
    void unlink(T* e) {
        (e->next ? e->next->previous : last) = e->previous;
        (e->previous ? e->previous->next : first) = e->next;
    }
};

// Lists of values: push_back makes the node.
template <class V> struct ValueList {
    struct Node { V value; Ptr<Node> next, previous; };
    Ptr<Node> first, last;

    void push_back(Ptr<Node>* made, const V* value) {
        auto* const n = static_cast<Node*>(take(sizeof(Node), kNewObject));
        n->value = *value;
        n->previous = {};
        n->next = {};
        n->previous = last;
        if (last) last->next = zge::ptr_to(n);
        else first = zge::ptr_to(n);
        last = zge::ptr_to(n);
        *made = zge::ptr_to(n);
    }
    void destroy() {
        for (Node* n = first.get(); n;) {
            Node* const next = n->next.get();
            release(n, kOldObject);
            n = next;
        }
        first = last = {};
    }
};

// Maps ("sl::map") and sets ("sl::set"): binary trees. `less` leads to the keys in front.
template <class Node> Node* leftmost(Node* n) {
    while (n && n->less) n = n->less.get();
    return n;
}
// Steps to the node that follows in order.
template <class Node> void step(Ptr<Node>* at) {
    if (!*at) return;
    if ((*at)->more) {
        *at = (*at)->more;
        while ((*at)->less) *at = (*at)->less;
        return;
    }
    if (!(*at)->parent) {
        *at = {};
        return;
    }
    while ((*at)->parent && at->value == (*at)->parent->more.value) *at = (*at)->parent;
    *at = (*at)->parent;
}
template <class Node> void release_subtree(Node* n) {
    if (n->less) release_subtree(n->less.get());
    if (n->more) release_subtree(n->more.get());
    if constexpr (requires { n->key.destroy(); }) n->key.destroy();
    release(n, kOldObject);
}
template <class Node> uint32_t subtree_size(const Node* n) {
    uint32_t count = 1;
    if (n->less) count += subtree_size(n->less.get());
    if (n->more) count += subtree_size(n->more.get());
    return count;
}
// Takes the node out of the tree at `root` and releases it.
template <class Node> void erase_node(Ptr<Node>* root, const Ptr<Node>* which) {
    Node* const n = which->get();
    if (!n) return;
    Node* heir = nullptr;                                   // takes the place of the node
    if (n->less) {
        heir = n->less.get();
        while (heir->more) heir = heir->more.get();
        if (heir != n->less.get()) {
            heir->parent->more = heir->less;
            if (heir->less) heir->less->parent = heir->parent;
            heir->less = (*which)->less;
            if ((*which)->less) (*which)->less->parent = zge::ptr_to(heir);
        }
        heir->more = (*which)->more;
        if (heir->more) heir->more->parent = zge::ptr_to(heir);
        heir->parent = (*which)->parent;
    } else if (n->more) {
        heir = n->more.get();
        while (heir->less) heir = heir->less.get();
        if (heir != n->more.get()) {
            heir->parent->less = heir->more;
            if (heir->more) heir->more->parent = heir->parent;
            heir->more = (*which)->more;
            if ((*which)->more) (*which)->more->parent = zge::ptr_to(heir);
        }
        heir->less = (*which)->less;
        if (heir->less) heir->less->parent = zge::ptr_to(heir);
        heir->parent = (*which)->parent;
    }
    Node* const old = which->get();
    if (Node* const parent = old->parent.get()) (parent->less.get() == old ? parent->less : parent->more) = zge::ptr_to(heir);
    if (root->get() == which->get()) *root = zge::ptr_to(heir);
    Node* const gone = which->get();
    if constexpr (requires { gone->key.destroy(); }) gone->key.destroy();
    release(gone, kOldObject);
}
// Hangs a node below `at`; a second node with the same key is released instead (its value stays as it is).
template <class Node> void hang_node(Node* made, Node* at) {
    while (true) {
        if constexpr (requires { made->key.compare(""); }) {
            if (at->key.compare(made->key.text.get()) == 0) break;
        } else if (made->key == at->key) break;
        auto& next = belongs_before(made->key, at->key) ? at->less : at->more;
        if (!next) {
            next = zge::ptr_to(made);
            made->parent = zge::ptr_to(at);
            return;
        }
        at = next.get();
    }
    destroy_key(made->key);
    release(made, kOldObject);
}
// The node with this key, or nothing.
template <class Node, class K> Node* search(Node* n, const K& key) {
    while (n && n->key != key) n = (n->key < key ? n->more : n->less).get();
    return n;
}
template <class Node> Node* search_name(Node* n, const char* name) {
    while (n && n->key.compare(name) != 0) n = (n->key.compare(name) > 0 ? n->less : n->more).get();
    return n;
}

template <class K, class V> struct Map {
    struct Node { K key; V value; Ptr<Node> parent, less, more; };
    using Key = K;
    using Value = V;
    addr table;
    Ptr<Node> root;

    Node* find(const K& key) const { return search(root.get(), key); }
};

template <class K> struct Set {
    struct Node { K key; Ptr<Node> parent, less, more; };
    addr table;
    Ptr<Node> root;

    Node* find(const K& key) const { return search(root.get(), key); }
};

// Puts a node that is made into the tree.
template <class Tree> void hang(Tree* tree, typename Tree::Node* made) {
    if (!tree->root) tree->root = zge::ptr_to(made);
    else hang_node(made, tree->root.get());
}
template <class K> void insert_key(Set<K>* set, const K* key) {
    auto* const n = static_cast<typename Set<K>::Node*>(take(sizeof(typename Set<K>::Node), kNewObject));
    n->key = *key;
    n->parent = n->less = n->more = {};
    hang(set, n);
}

// What a new node of a map by name is made of.
template <class V> struct Named { String key; V value; };
template <class V> typename Map<String, V>::Node* construct_named(typename Map<String, V>::Node* n, const Named<V>* from) {
    n->key = {};
    n->key.assign(from->key.c_str());
    n->value = from->value;
    n->parent = n->less = n->more = {};
    return n;
}
// Makes a node and hangs it in. `made` gets the node, also if it was released as a second one with its key.
template <class K, class V> void insert_pair(Map<K, V>* map, Ptr<typename Map<K, V>::Node>* made, const K* key, const V* value) {
    using Node = typename Map<K, V>::Node;
    auto* const n = static_cast<Node*>(take(sizeof(Node), kNewObject));
    if constexpr (std::is_same_v<K, String>) {
        Named<V> pair{};
        pair.key.assign(key->c_str());
        pair.value = *value;
        construct_named<V>(n, &pair);
        pair.key.destroy();
    } else {
        n->key = *key;
        n->value = *value;
        n->parent = n->less = n->more = {};
        // The original writes the whole word of a short key, the upper half with what was on its stack.
        if constexpr (sizeof(K) < 4) port::garbage(reinterpret_cast<uint8_t*>(&n->key) + sizeof(K), 4 - sizeof(K));
    }
    hang(map, n);
    *made = zge::ptr_to(n);
}
// The value of a key; the node is made if there is none, and the caller then writes the value.
template <class K, class V> V* entry_of(Map<K, V>* map, const K& key) {
    if (auto* const n = map->find(key)) return &n->value;
    const V value{};
    Ptr<typename Map<K, V>::Node> made{};
    insert_pair(map, &made, &key, &value);
    V* const found = &map->find(key)->value;
    // The original hands in a value that it never sets; only values of two words start as 0.
    if constexpr (sizeof(V) == 4) port::garbage(found, sizeof(V));
    return found;
}
template <class V> V* entry_of(Map<String, V>* map, const String& key) {
    if (auto* const n = search_name(map->root.get(), key.text.get())) return &n->value;
    String copy{};
    copy.assign(key.c_str());
    const V value{};
    Ptr<typename Map<String, V>::Node> made{};
    insert_pair(map, &made, &copy, &value);
    V* const found = &search_name(map->root.get(), key.text.get())->value;
    port::garbage(found, sizeof(V));                        // never set by the original, the caller writes it
    copy.destroy();
    return found;
}

template <class T> struct Vector {                          // grows by 16 places
    Ptr<T> items;
    uint32_t count, capacity;

    T* begin() const { return items.get(); }
    void reserve(uint32_t places) {
        capacity = places;
        auto* const grown = static_cast<uint8_t*>(take(places * uint32_t(sizeof(T)), kNewObject));
        if (count)
            for (uint32_t i = 0; i < count * uint32_t(sizeof(T)); ++i) grown[i] = reinterpret_cast<const uint8_t*>(items.get())[i];
        if (items) release(items.get(), kOldObject);
        items = {guest::to_guest(grown)};
    }
    void push_back(const T& item) {
        if (count + 1 > capacity) reserve(capacity + 16);
        items.get()[count] = item;
        ++count;
    }
    // `at` points at the item that goes; those behind it move up.
    void erase(const Ptr<T>* at) {
        if (count > 1) {
            const addr end = items.value + count * uint32_t(sizeof(T));
            if (end - uint32_t(sizeof(T)) != at->value) {
                const uint32_t bytes = (end - at->value - uint32_t(sizeof(T))) / 4 * 4;
                for (uint32_t i = 0; i < bytes; ++i) guest::ref<uint8_t>(at->value + i) = guest::ref<uint8_t>(at->value + i + 4);
            }
        }
        --count;
    }
};
} // namespace xmn::sidecar
