#pragma once
// std::map of Visual C++ 2003, in its layout: a red-black tree whose head node is root's parent, stands for "no node" and knows both ends.
// Keys are unsigned numbers.
#include "zge/original.h"
#include <cstddef>
#include <cstring>

namespace xmn::zge {
template <class Key, class Value> struct OrderedMap {
    struct Item { Key key; Value value; };
    struct Node {
        Ptr<Node> left, parent, right;
        Item item;
        uint8_t black, end;                              // end: only the head
    };
    uint32_t allocator;
    Ptr<Node> head;                                      // its links: smallest, root, largest
    uint32_t size;

    void create() {
        head = to(new_head());
        head->end = 1;
        head->left = head->parent = head->right = head;
        size = 0;
    }
    void destroy() {
        clear();
        original::c_free(head.get());
        head = {};
        size = 0;
    }
    void clear() {
        release(head->parent);
        head->left = head->parent = head->right = head;
        size = 0;
    }
    Node* first_not_less(const Key* key) const {
        Node* found = head.get();
        for (Node* n = head->parent.get(); !n->end;) {
            if (n->item.key < *key) n = n->right.get();
            else { found = n; n = n->left.get(); }
        }
        return found;
    }
    Node* find(const Key* key) const {                   // head if there is none
        Node* const n = first_not_less(key);
        return n == head.get() || *key < n->item.key ? head.get() : n;
    }
    Value* value_of(const Key* key) {                    // a new one is 0
        Node* const n = first_not_less(key);
        if (n != head.get() && !(*key < n->item.key)) return &n->item.value;
        const Item item{*key, {}};
        return &insert_near(n, &item)->item.value;
    }
    // before: the first node that is not less.
    Node* insert_near(Node* before, const Item* item) {
        if (!size) return insert_at(head.get(), true, item);
        if (before == head->left.get()) return insert_at(before, true, item);
        if (before == head.get()) return insert_at(head->right.get(), false, item);
        Node* const n = previous(before);
        return n->right->end ? insert_at(n, false, item) : insert_at(before, true, item);
    }
    Node* insert_at(Node* parent, bool left, const Item* item) {
        Node* const n = new_node(head.get(), parent, head.get(), item, 0);
        ++size;
        if (parent == head.get()) head->parent = head->left = head->right = to(n);
        else if (left) {
            parent->left = to(n);
            if (parent == head->left.get()) head->left = to(n);
        } else {
            parent->right = to(n);
            if (parent == head->right.get()) head->right = to(n);
        }
        for (Node* at = n; !at->parent->black;) {        // two red ones in a row
            Node* up = at->parent.get();
            Node* const top = up->parent.get();
            const bool on_left = up == top->left.get();
            Node* const uncle = on_left ? top->right.get() : top->left.get();
            if (!uncle->black) {
                up->black = uncle->black = 1;
                top->black = 0;
                at = top;
                continue;
            }
            if (at == (on_left ? up->right : up->left).get()) {
                at = up;
                on_left ? rotate_left(at) : rotate_right(at);
                up = at->parent.get();
            }
            up->black = 1;
            up->parent->black = 0;
            on_left ? rotate_right(up->parent.get()) : rotate_left(up->parent.get());
        }
        head->parent->black = 1;
        return n;
    }
    void rotate_left(Node* down) {                       // its right neighbour comes up
        Node* const up = down->right.get();
        down->right = up->left;
        if (!up->left->end) up->left->parent = to(down);
        replace(down, up);
        up->left = to(down);
        down->parent = to(up);
    }
    void rotate_right(Node* down) {
        Node* const up = down->left.get();
        down->left = up->right;
        if (!up->right->end) up->right->parent = to(down);
        replace(down, up);
        up->right = to(down);
        down->parent = to(up);
    }
    static Node* next(Node* n) {
        if (n->end) return n;
        if (!n->right->end) {
            n = n->right.get();
            while (!n->left->end) n = n->left.get();
            return n;
        }
        Node* up = n->parent.get();
        while (!up->end && n == up->right.get()) { n = up; up = up->parent.get(); }
        return up;
    }
    static Node* previous(Node* n) {
        if (n->end) return n->right.get();
        if (!n->left->end) {
            n = n->left.get();
            while (!n->right->end) n = n->right.get();
            return n;
        }
        Node* up = n->parent.get();
        while (!up->end && n == up->left.get()) { n = up; up = up->parent.get(); }
        return up->end ? n : up;
    }
    static void step_back(Ptr<Node>* at) { *at = to(previous(at->get())); } // operator-- of an iterator
    static uint32_t key_less(const Key* a, const Key* b) { return *a < *b; }
    static Node* new_head() {
        auto* const n = static_cast<Node*>(original::c_malloc(sizeof(Node)));
        n->left = n->parent = n->right = {};
        n->black = 1;
        n->end = 0;
        return n;
    }
    static Node* new_node(Node* left, Node* parent, Node* right, const Item* item, uint8_t black) {
        auto* const n = static_cast<Node*>(original::c_malloc(sizeof(Node)));
        n->left = to(left);
        n->parent = to(parent);
        n->right = to(right);
        n->item = *item;
        if constexpr (constexpr size_t kUsed = offsetof(Item, value) + sizeof(Value); kUsed < sizeof(Item)) { // the original copies padding from its stack
            uint8_t* const padding = reinterpret_cast<uint8_t*>(&n->item) + kUsed;
            std::memset(padding, 0, sizeof(Item) - kUsed);
            port::garbage(padding, sizeof(Item) - kUsed);
        }
        n->black = black;
        n->end = 0;
        return n;
    }
    static void release(Node* n) {                       // and everything below it
        while (!n->end) {
            release(n->right);
            Node* const left = n->left.get();
            original::c_free(n);
            n = left;
        }
    }
    static void release(Ptr<Node> n) { release(n.get()); }
private:
    static Ptr<Node> to(Node* n) { return {guest::to_guest(n)}; }
    void replace(Node* down, Node* up) {
        up->parent = down->parent;
        if (down == head->parent.get()) head->parent = to(up);
        else if (down == down->parent->left.get()) down->parent->left = to(up);
        else down->parent->right = to(up);
    }
};
} // namespace xmn::zge
