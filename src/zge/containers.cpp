#include "zge/containers.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "core/c_library.h"
#include <algorithm>
#include <cstring>

namespace xmn::zge {
void sort_elements(void* first, uint32_t count, uint32_t size, guest::addr compare) {
    c_library::sort(first, count, size, [compare](const char* a, const char* b) {
        return port::Original<int(const void*, const void*)>::call(compare, port::Convention::Cdecl, a, b);
    });
}
using guest::to_guest;
namespace {
template <class T> Ptr<T> to(T* p) { return {to_guest(p)}; }
AnyPtr to(void* p) { return {to_guest(p)}; }
}

// ---- list -------------------------------------------------------------------------------------------------
void clear(List* list) { *list = {}; }
void push_front(List* list, Link* link) {
    link->next = list->first;
    link->previous = {};
    if (!list->last) list->last = to(link);
    list->first = to(link);
    if (link->next) link->next->previous = to(link);
    ++list->count;
}
void push_back(List* list, Link* link) {
    link->next = {};
    link->previous = list->last;
    if (!list->first) list->first = to(link);
    list->last = to(link);
    if (link->previous) link->previous->next = to(link);
    ++list->count;
}
void insert_after(List* list, Link* link, Link* place) {
    if (!place) { push_front(list, link); return; }
    link->previous = to(place);
    link->next = place->next;
    (place->next ? place->next->previous : list->last) = to(link);
    place->next = to(link);
    ++list->count;
}
void remove(List* list, Link* link) {
    (link->previous ? link->previous->next : list->first) = link->next;
    (link->next ? link->next->previous : list->last) = link->previous;
    --list->count;
}

// ---- ring --------------------------------------------------------------------------------------------------
void* allocate_ring_link() { return engine_heap().allocate(16, sizeof(RingLink)); }
void* allocate_cleared(uint32_t count, uint32_t bytes) { return count * bytes != 0 ? allocate_zeroed(&engine_heap(), count, bytes) : nullptr; }
void create(Ring* ring, addr allocate, addr release) {
    ring->next = ring->previous = {to_guest(ring)};
    ring->allocate = {allocate ? allocate : original::kAllocateRingLink};
    ring->release = {release ? release : original::kRelease};
}
void clear(Ring* ring) {
    RingLink* const end = reinterpret_cast<RingLink*>(ring);
    while (ring->next.get() != end) {
        RingLink* const link = ring->next.get();
        link->next->previous = link->previous;
        link->previous->next = link->next;
        link->next = link->previous = {};
        ring->release(link);
    }
}
int append(Ring* ring, void* value) {
    RingLink* const link = ring->allocate();
    if (!link) return 0;
    link->value = to(value);
    link->next = {to_guest(ring)};
    link->previous = ring->previous;
    ring->previous->next = to(link);
    ring->previous = to(link);
    return 1;
}

// ---- array of pointers ---------------------------------------------------------------------------------------
namespace {
constexpr uint32_t kSmallest = 0x40;                      // bytes of a grown array
Ptr<AnyPtr> allocate_items(uint32_t bytes) { return to(bytes ? static_cast<AnyPtr*>(engine_heap().allocate(16, bytes)) : nullptr); }
PointerArray* start(PointerArray* a, uint32_t capacity) {
    a->capacity = uint16_t(capacity);
    a->count = 0;
    a->current = -1;
    return a;
}
PointerArray* finish(PointerArray* a, uint32_t capacity) {
    a->bytes = uint16_t(capacity * 4);
    if (capacity) std::memset(static_cast<void*>(a->items.get()), 0, capacity * 4);
    return a;
}
PointerArray* allocate_header() {
    if (Pool* const pool = guest::ref<Ptr<Pool>>(original::kArrayPool).get()) {
        auto* const a = static_cast<PointerArray*>(take(pool));
        a->flags |= PointerArray::FromPool;
        return a;
    }
    auto* const a = static_cast<PointerArray*>(engine_heap().allocate(16, sizeof(PointerArray)));
    a->flags &= uint16_t(~PointerArray::FromPool);
    return a;
}
// Room for one more. The size is doubled, so an array that was made for 0 elements never grows behind its first 16.
void make_room(PointerArray* a) {
    if (a->count != a->capacity) return;
    const uint32_t old_bytes = a->capacity * 4u, bytes = std::max(old_bytes * 2, kSmallest);
    if (a->flags & PointerArray::OwnBlocks) {
        void* const items = engine_heap().allocate(16, bytes);
        std::memset(items, 0, bytes);
        std::memcpy(items, a->items.get(), old_bytes);
        engine_heap().release(a->items.get());
        a->items = to(static_cast<AnyPtr*>(items));
        a->bytes = uint16_t(bytes);
    } else {
        a->items = to(static_cast<AnyPtr*>(engine_heap().resize(a->items.get(), bytes)));
        std::memset(static_cast<void*>(a->items.get() + a->capacity), 0, bytes - old_bytes);
    }
    a->capacity = uint16_t(a->capacity * 2);
}
void* take_out(PointerArray* a, int32_t index) {
    auto* const items = a->items.get();
    void* const item = items[index].get();
    --a->count;
    items[index] = items[a->count];
    items[a->count] = {};
    if (a->current >= a->count) a->current = a->count - 1;
    return item;
}
} // namespace

PointerArray* create_array_in(uint32_t capacity, PointerArray* where, void* items) {
    PointerArray* const a = where ? where : allocate_header();
    const uint16_t from_pool = where ? 0 : uint16_t(a->flags & PointerArray::FromPool);
    *a = {};
    a->flags = from_pool | PointerArray::Used | (items ? PointerArray::ForeignMemory : 0);
    start(a, capacity);
    a->items = items ? to(static_cast<AnyPtr*>(items)) : allocate_items(capacity * 4);
    return finish(a, capacity);
}
PointerArray* create_array(uint32_t capacity) {
    PointerArray* const a = start(allocate_header(), capacity);
    a->flags = uint16_t(a->flags & PointerArray::FromPool) | PointerArray::Used;
    a->items = allocate_items(capacity * 4);
    return finish(a, capacity);
}
PointerArray* create_array_of_blocks(uint32_t capacity) {
    PointerArray* const a = start(allocate_header(), capacity);
    a->flags = uint16_t(a->flags & PointerArray::FromPool) | PointerArray::Used | PointerArray::OwnBlocks;
    a->items = allocate_items(capacity * 4);
    return finish(a, capacity);
}
PointerArray* create_pooled_array(uint32_t capacity) {
    PointerArray* const a = start(static_cast<PointerArray*>(take(guest::ref<Ptr<Pool>>(original::kArrayPool).get())), capacity);
    a->flags = PointerArray::FromPool | PointerArray::Used | PointerArray::OwnBlocks | PointerArray::ForeignMemory;
    a->items = allocate_items(capacity * 4);
    return finish(a, capacity);
}
void destroy(PointerArray* a) {
    engine_heap().release(a->items.get());
    if (a->flags & PointerArray::FromPool) give_back(guest::ref<Ptr<Pool>>(original::kArrayPool).get(), a);
    else engine_heap().release(a);
}
void append(PointerArray* a, void* item) {
    make_room(a);
    a->items.get()[a->count++] = to(item);
    a->flags |= PointerArray::Unsorted;
}
void insert_sorted(PointerArray* a, void* item, KeyOf key_of) {
    const uint32_t key = key_of(item);
    if (a->count == 0 || a->flags & PointerArray::Unsorted) {
        const bool first = a->count == 0;
        append(a, item);
        if (first) a->flags &= uint16_t(~PointerArray::Unsorted);
        return;
    }
    uint16_t low = 0, high = uint16_t(a->count - 1), place = 0;
    for (;;) {
        const auto middle = uint16_t((high + low) / 2);
        const uint32_t there = key_of(a->items.get()[middle].get());
        if (there == key) { place = middle; break; }
        if (there > key) {
            if (middle == 0) { place = 0; break; }
            high = uint16_t(middle - 1);
        } else low = uint16_t(middle + 1);
        if (low > high) { place = low; break; }
    }
    make_room(a);
    auto* const items = a->items.get();
    for (uint32_t i = a->count; i > place; --i) items[i] = items[i - 1];
    items[place] = to(item);
    ++a->count;
}
void* at(const PointerArray* a, int32_t index) { return index < a->count ? a->items.get()[index].get() : nullptr; }
int32_t index_of(const PointerArray* a, const void* item) {
    const auto* const items = a->items.get();
    for (int32_t i = 0; i < a->count; ++i) if (items[i].get() == item) return i;
    return -1;
}
void* first_of(PointerArray* a) {
    if (!a->count) { a->current = -1; return nullptr; }
    a->current = 0;
    return a->items.get()[0].get();
}
void* next_of(PointerArray* a) {
    if (a->current < 0 || ++a->current >= a->count) { a->current = -1; return nullptr; }
    return a->items.get()[a->current].get();
}
void* last(PointerArray* a) {
    a->current = a->count - 1;
    return a->count ? a->items.get()[a->current].get() : nullptr;
}
void* remove_at(PointerArray* a, int32_t index) {
    void* const item = index < a->count ? take_out(a, index) : nullptr;
    a->flags |= PointerArray::Unsorted;
    return item;
}
// An element that is not in the array still shortens it: index -1 exchanges the word in front of the array.
void* remove(PointerArray* a, void* item) { return remove_at(a, index_of(a, item)); }
void* remove_current(PointerArray* a) {
    void* item;
    if (a->current == -1) {
        --a->count;
        item = a->items.get()[a->count].get();
        a->items.get()[a->count] = {};
    } else item = take_out(a, a->current);
    a->flags |= PointerArray::Unsorted;
    return item;
}
void remove_in_order(PointerArray* a, void* item) {
    if (a->flags & PointerArray::Unsorted) { remove(a, item); return; }
    auto* const items = a->items.get();
    for (int32_t i = index_of(a, item) + 1; i < a->count; ++i) items[i - 1] = items[i]; // the same with an element that is missing
    --a->count;
}
void* find_sorted(PointerArray* a, addr compare, uint32_t key, KeyOf key_of) {
    if (a->count == 0) return nullptr;
    if (a->flags & PointerArray::Unsorted) {
        sort_elements(a->items.get(), a->count, 4, compare);
        a->flags &= uint16_t(~PointerArray::Unsorted);
    }
    uint16_t low = 0, high = uint16_t(a->count - 1);
    do {
        const auto middle = uint16_t((high + low) / 2);
        const uint32_t there = key_of(a->items.get()[middle].get());
        if (there == key) {
            a->current = middle;
            return a->items.get()[middle].get();
        }
        if (there > key) {
            if (middle == 0) break;
            high = uint16_t(middle - 1);
        } else low = uint16_t(middle + 1);
    } while (low <= high);
    return nullptr;
}
namespace {
void for_each(const PointerArray* a, Callback<int(void*, void*)> visit, void* context, uint32_t depth) {
    if (!visit) return;
    const int32_t count = a->count;
    for (int32_t i = 0; i < count && visit.at_depth(depth, a->items.get()[i].get(), context); ++i) {}
}
}
void for_each(const PointerArray* a, Callback<int(void*, void*)> visit, void* context) { for_each(a, visit, context, 0x1c); }
void clear(PointerArray* a, Callback<int(void*, void*)> visit, void* context) {
    for_each(a, visit, context, 0x30);
    a->items.get()[0] = {};
    a->flags &= uint16_t(~PointerArray::Unsorted);
    a->current = -1;
    a->count = 0;
}

// ---- red-black tree -------------------------------------------------------------------------------------------
TreeNode* tree_end() { return guest::ptr<TreeNode>(original::kTreeEnd); }
namespace {
constexpr Ptr<TreeNode> kEnd{original::kTreeEnd};
bool is_end(Ptr<TreeNode> n) { return n.value == original::kTreeEnd; }
bool same(Ptr<TreeNode> a, const TreeNode* b) { return a.get() == b; }

bool is_less(const Tree* t, const uint32_t* a, const uint32_t* b) { return t->less.at == original::kKeyLess ? *a < *b : t->less(a, b) != 0; }
// `up` takes the place of `down` under its parent.
void replace(Tree* t, TreeNode* down, TreeNode* up) {
    if (is_end(down->parent)) t->root = to(up);
    else if (same(down->parent->left, down)) down->parent->left = to(up);
    else down->parent->right = to(up);
}
} // namespace
void rotate_left(TreeNode* down, Tree* t) {
    TreeNode* const up = down->right.get();
    down->right = up->left;
    if (!is_end(up->left)) up->left->parent = to(down);
    up->parent = down->parent;
    replace(t, down, up);
    up->left = to(down);
    down->parent = to(up);
}
void rotate_right(TreeNode* down, Tree* t) {
    TreeNode* const up = down->left.get();
    down->left = up->right;
    if (!is_end(up->right)) up->right->parent = to(down);
    up->parent = down->parent;
    replace(t, down, up);
    up->right = to(down);
    down->parent = to(up);
}

void create(Tree* t, addr less, uint32_t repeats) {
    t->root = kEnd;
    t->less = {less};
    t->count = 0;
    t->repeats = repeats;
}
int key_less(const uint32_t* a, const uint32_t* b) { return *a < *b; }
TreeNode* lower_bound(const Tree* t, const uint32_t* key) {
    TreeNode* found = nullptr;
    for (Ptr<TreeNode> n = t->root; !is_end(n);) {
        if (is_less(t, &n->key, key)) n = n->right;
        else { found = n.get(); n = n->left; }
    }
    return found;
}
TreeNode* find(const Tree* t, const uint32_t* key) {
    TreeNode* const n = lower_bound(t, key);
    return n && !is_less(t, key, &n->key) ? n : nullptr;
}
int insert(Tree* t, TreeNode* node) {
    Ptr<TreeNode> parent = kEnd;
    for (Ptr<TreeNode> n = t->root; !is_end(n);) {
        parent = n;
        if (is_less(t, &node->key, &n->key)) n = n->left;
        else if (!t->repeats && !is_less(t, &n->key, &node->key)) return 0;
        else n = n->right;
    }
    node->parent = parent;
    node->left = node->right = kEnd;
    node->red = 1;
    ++t->count;
    if (is_end(parent)) t->root = to(node);
    else (is_less(t, &node->key, &parent->key) ? parent->left : parent->right) = to(node);

    TreeNode* n = node;
    while (!same(t->root, n) && n->parent->red) {
        TreeNode* grandparent = n->parent->parent.get();
        const bool on_left = same(grandparent->left, n->parent.get());
        TreeNode* const uncle = (on_left ? grandparent->right : grandparent->left).get();
        if (uncle->red) {
            n->parent->red = 0;
            uncle->red = 0;
            grandparent->red = 1;
            n = grandparent;
            continue;
        }
        if (same(on_left ? n->parent->right : n->parent->left, n)) {
            n = n->parent.get();
            on_left ? rotate_left(n, t) : rotate_right(n, t);
        }
        n->parent->red = 0;
        grandparent = n->parent->parent.get();
        grandparent->red = 1;
        on_left ? rotate_right(grandparent, t) : rotate_left(grandparent, t);
    }
    t->root->red = 0;
    return 1;
}
TreeNode* following(TreeNode* node) {
    if (!is_end(node->right)) {
        Ptr<TreeNode> n = node->right;
        while (!is_end(n->left)) n = n->left;
        return n.get();
    }
    Ptr<TreeNode> up = node->parent;
    while (!is_end(up) && same(up->right, node)) {
        node = up.get();
        up = node->parent;
    }
    return up.get();
}
int erase(Tree* t, TreeNode* node) {
    if (is_end(t->root)) return 1;
    Ptr<TreeNode> n;                                      // takes the place of the node that leaves; may be the end
    if (!is_end(node->left) && !is_end(node->right)) {     // the next one leaves its place and takes that of the node
        TreeNode* const next = following(node);
        n = next->right;
        const uint32_t red = next->red;
        n->parent = next->parent;
        (same(next->parent->left, next) ? next->parent->left : next->parent->right) = n;
        next->parent = node->parent;
        next->left = node->left;
        next->right = node->right;
        next->left->parent = to(next);
        next->right->parent = to(next);
        next->red = node->red;
        node->red = red;
        if (same(t->root, node)) t->root = to(next);
        else (same(node->parent->left, node) ? node->parent->left : node->parent->right) = to(next);
    } else {
        n = is_end(node->left) ? node->right : node->left;
        if (same(t->root, node)) {
            t->root = n;
            n->parent = kEnd;
        } else {
            n->parent = node->parent;
            (same(node->parent->left, node) ? node->parent->left : node->parent->right) = n;
        }
    }
    --t->count;
    if (t->count == 0) t->root = kEnd;
    node->parent = node->left = node->right = kEnd;
    if (node->red || is_end(t->root)) return 1;

    t->root->red = 1;                                     // so that the loop ends there
    while (!n->red) {
        TreeNode* const parent = n->parent.get();
        const bool on_left = parent->left.value == n.value;
        const auto near = on_left ? &TreeNode::left : &TreeNode::right, far = on_left ? &TreeNode::right : &TreeNode::left;
        const auto rotate_near = on_left ? rotate_left : rotate_right, rotate_far = on_left ? rotate_right : rotate_left;
        TreeNode* sibling = (parent->*far).get();
        if (sibling->red) {
            sibling->red = 0;
            parent->red = 1;
            rotate_near(parent, t);
            sibling = (parent->*far).get();
        }
        if (!sibling->left->red && !sibling->right->red) {
            sibling->red = 1;
            n = to(parent);
            continue;
        }
        if (!(sibling->*far)->red) {
            (sibling->*near)->red = 0;
            sibling->red = 1;
            rotate_far(sibling, t);
            sibling = (parent->*far).get();
        }
        sibling->red = parent->red;
        (sibling->*far)->red = 0;
        parent->red = 0;
        rotate_near(parent, t);
        break;
    }
    n->red = 0;
    t->root->red = 0;
    return 1;
}
TreeNode* extract(Tree* t, const uint32_t* key) {
    TreeNode* const node = find(t, key);
    if (node) erase(t, node);
    return node;
}
namespace {
Ptr<TreeNode> first_node(const Tree* t) {
    Ptr<TreeNode> n = t->root;
    if (!is_end(n)) while (!is_end(n->left)) n = n->left;
    return n;
}
}
void for_each(const Tree* t, Visit visit, void* context) {
    for (Ptr<TreeNode> n = first_node(t); !is_end(n);) {
        const Ptr<TreeNode> next = to(following(n.get()));
        if (!visit.at_depth(0x18, n.get(), context)) return;
        n = next;
    }
}
void for_each_between(const Tree* t, Visit visit, const uint32_t* low, const uint32_t* high, void* context) {
    if (is_end(t->root)) return;
    Ptr<TreeNode> n = to(lower_bound(t, low));
    if (!n) return;
    while (!is_end(n)) {
        const Ptr<TreeNode> next = to(following(n.get()));
        if (is_less(t, &n->key, low) || is_less(t, high, &n->key)) return;
        if (!visit.at_depth(0x1c, n.get(), context)) return;
        n = next;
    }
}
namespace {
void visit_leaves_first(TreeNode* from, Visit visit, void* context, uint32_t depth) {
    if (from == tree_end()) return;
    if (!is_end(from->left)) visit_leaves_first(from->left.get(), visit, context, depth + 0x24);
    if (!is_end(from->right)) visit_leaves_first(from->right.get(), visit, context, depth + 0x24);
    visit.at_depth(depth, from, context);
}
}
void visit_leaves_first(Tree*, TreeNode* from, Visit visit, void* context) { visit_leaves_first(from, visit, context, 0x1c); }
void clear(Tree* t, Visit destroy, void* context) {
    if (is_end(t->root)) return;
    if (destroy) visit_leaves_first(t->root.get(), destroy, context, 0x34);
    t->root = kEnd;
    t->count = 0;
    t->repeats = 0;                                       // the original forgets it, too
}

// ---- hash table -------------------------------------------------------------------------------------------------
namespace {
List& bucket(const HashTable* t, uint32_t key) { return t->buckets.get()[key % t->size]; }
HashEntry* entry(Ptr<Link> l) { return static_cast<HashEntry*>(l.get()); }
HashEntry* first_from(const HashTable* t, uint32_t place) {
    for (; place < t->size; ++place) if (t->buckets.get()[place].count > 0) return entry(t->buckets.get()[place].first);
    return nullptr;
}
HashEntry* with_key(HashEntry* e, uint32_t key) {
    while (e && e->key != key) e = entry(e->next);
    return e;
}
}
int create(HashTable* t, uint32_t size) {
    t->size = 0;
    const uint32_t bytes = size * sizeof(List);
    t->buckets = to(bytes ? static_cast<List*>(engine_heap().allocate(16, bytes)) : nullptr);
    if (bytes) std::memset(static_cast<void*>(t->buckets.get()), 0, bytes);
    t->size = size;
    return 1;
}
void destroy(HashTable* t) {
    if (t->buckets) {
        engine_heap().release(t->buckets.get());
        t->buckets = {};
    }
    t->size = 0;
}
void create(HashEntry* e) { *e = {}; }
void insert(HashTable* t, HashEntry* e) {
    push_back(&bucket(t, e->key), e);
    e->table = to(t);
}
void remove(HashTable* t, HashEntry* e) {
    remove(&bucket(t, e->key), static_cast<Link*>(e));
    e->table = {};
}
HashEntry* find(const HashTable* t, uint32_t key) { return with_key(entry(bucket(t, key).first), key); }
HashEntry* find_next(const HashEntry* e) { return with_key(entry(e->next), e->key); }
HashEntry* first(const HashTable* t) { return first_from(t, 0); }
HashEntry* following(const HashTable* t, const HashEntry* e) { return e->next ? entry(e->next) : first_from(t, e->key % t->size + 1); }
} // namespace xmn::zge
