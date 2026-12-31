#pragma once
// Containers of the engine. Lists, trees and hash tables do not own their elements: an element begins with the links.
#include "zge/callback.h"

namespace xmn::zge {
// qsort with a comparison of the game, which takes two pointers to elements
void sort_elements(void* first, uint32_t count, uint32_t size, guest::addr compare);
// ---- list -------------------------------------------------------------------------------------------------
struct Link { Ptr<Link> next, previous; };
struct List { Ptr<Link> first, last; int32_t count; };
static_assert(sizeof(List) == 12);

void clear(List*);
void push_front(List*, Link*);
void push_back(List*, Link*);
void insert_after(List*, Link*, Link* place);          // place 0: at the front
void remove(List*, Link*);                              // the links of the removed element keep their values

// ---- ring: elements that hold one pointer, allocated by the list ----------------------------------------------
struct RingLink { Ptr<RingLink> next, previous; AnyPtr value; };
struct Ring { Ptr<RingLink> next, previous; Callback<RingLink*()> allocate; Callback<void(RingLink*)> release; };
void create(Ring*, addr allocate, addr release);        // 0: the usual functions
void clear(Ring*);
int append(Ring*, void* value);                         // 0 without memory

// ---- array of pointers that grows -----------------------------------------------------------------------------
struct PointerArray {                                   // "zheapList"
    enum Flag : uint16_t { Used = 1, OwnBlocks = 0x1000, FromPool = 0x2000, ForeignMemory = 0x4000, Unsorted = 0x8000, Kind = 0x7000 };
    Ptr<AnyPtr> items;
    int32_t current;                                    // the element that was found or taken last, or -1
    uint16_t count, capacity;
    uint16_t bytes;                                     // of the first block; not kept up to date by all functions
    uint16_t flags;
};
static_assert(sizeof(PointerArray) == 16);
using KeyOf = Callback<uint32_t(void*)>;

PointerArray* create_array_in(uint32_t capacity, PointerArray* where, void* items); // where, items 0: allocated
PointerArray* create_array(uint32_t capacity);
PointerArray* create_array_of_blocks(uint32_t capacity);        // grows by copying
PointerArray* create_pooled_array(uint32_t capacity);
void destroy(PointerArray*);
void append(PointerArray*, void* item);
void insert_sorted(PointerArray*, void* item, KeyOf);
void* at(const PointerArray*, int32_t index);           // 0 behind the end
// Walking an array with its own `current`, so that what is done with an item may change the array. 0: at the end, or an empty place.
void* first_of(PointerArray*);
void* next_of(PointerArray*);
void* last(PointerArray*);
int32_t index_of(const PointerArray*, const void* item); // -1: not there
void* remove_at(PointerArray*, int32_t index);          // the last element takes the place
void* remove(PointerArray*, void* item);                // the same
void* remove_current(PointerArray*);                    // the last one if there is no current element
void remove_in_order(PointerArray*, void* item);
void* find_sorted(PointerArray*, addr compare, uint32_t key, KeyOf); // sorts first if needed
void for_each(const PointerArray*, Callback<int(void*, void*)> visit, void* context); // until visit returns 0
void clear(PointerArray*, Callback<int(void*, void*)> visit, void* context);

// ---- red-black tree -------------------------------------------------------------------------------------------
struct TreeNode {
    Ptr<TreeNode> parent, left, right;
    uint32_t red;
    uint32_t key;                                       // usually; the comparison of the tree gets its address
};
using Less = Callback<int(const uint32_t*, const uint32_t*)>;
struct Tree {
    Ptr<TreeNode> root;
    Less less;
    uint32_t count : 31, repeats : 1;                   // repeats: equal keys are allowed
};
static_assert(sizeof(Tree) == 12);

TreeNode* tree_end();                                   // stands for "no node"; its links are written to
void create(Tree*, addr less, uint32_t repeats);
int key_less(const uint32_t* a, const uint32_t* b);
TreeNode* find(const Tree*, const uint32_t* key);       // 0 if there is none
TreeNode* lower_bound(const Tree*, const uint32_t* key); // first node that is not less, or 0
int insert(Tree*, TreeNode*);                           // 0 if the key exists and may not repeat
int erase(Tree*, TreeNode*);                            // always 1
TreeNode* extract(Tree*, const uint32_t* key);          // erases and returns the node, or 0
TreeNode* following(TreeNode*);                         // tree_end() behind the last
using Visit = Callback<int(TreeNode*, void*)>;
void for_each(const Tree*, Visit, void* context);       // in order, until visit returns 0; the visited node may be erased
void for_each_between(const Tree*, Visit, const uint32_t* low, const uint32_t* high, void* context); // both ends included
void clear(Tree*, Visit destroy, void* context);        // destroy may be 0
void visit_leaves_first(Tree*, TreeNode* from, Visit, void* context);
void rotate_left(TreeNode* down, Tree*);                // its right neighbour comes up
void rotate_right(TreeNode* down, Tree*);
template <class T = TreeNode> T* find(const Tree& t, uint32_t key) { return reinterpret_cast<T*>(find(&t, &key)); }

// ---- hash table -------------------------------------------------------------------------------------------------
struct HashTable { Ptr<List> buckets; uint32_t size; };
struct HashEntry : Link { uint32_t key; Ptr<HashTable> table; };
static_assert(sizeof(HashEntry) == 16);

int create(HashTable*, uint32_t size);                  // always 1
void* allocate_ring_link();                             // the usual `allocate` of a ring
void* allocate_cleared(uint32_t count, uint32_t bytes); // from the engine's heap; 0 if there is nothing to give
void destroy(HashTable*);
void create(HashEntry*);
void insert(HashTable*, HashEntry*);                    // behind entries with the same place
void remove(HashTable*, HashEntry*);
HashEntry* find(const HashTable*, uint32_t key);
HashEntry* find_next(const HashEntry*);                 // with the same key
HashEntry* first(const HashTable*);
HashEntry* following(const HashTable*, const HashEntry*);
} // namespace xmn::zge
