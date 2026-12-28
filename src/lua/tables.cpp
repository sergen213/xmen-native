// ltable.c. The order of the entries, which pairs() shows, follows from the sizes, the hashes and, for objects, their addresses.
#include "lua/lua.h"
#include "lua/original.h"
#include <cstring>
#include <xmmintrin.h>

namespace xmn::lua {
namespace {
constexpr int32_t kMaxBits = 24;                           // no array part or hash part above 2^24
using original::nil_value;

// The whole number that the key is exactly, as the program converts (cvttss2si: -2^31 for what does not fit).
bool whole_number(Number n, int32_t* k) {
    *k = _mm_cvttss_si32(_mm_set_ss(n));
    return Number(*k) == n;
}
// The key that may lie in an array part, or -1 (arrayindex).
int32_t array_index(const Value* key) {
    int32_t k;
    if (key->type == kNumber && whole_number(key->number, &k) && k >= 1 && !(uint32_t(k - 1) & 0xff000000u)) return k;
    return -1;
}
uint32_t odd_mask(const Table* t) { return uint32_t(t->node_count() - 1) | 1; }
Node* node_at(const Table* t, uint32_t i) { return t->nodes.get() + i; }
} // namespace

Node* number_position(Table* t, Number n) {
    n += 1.0f;                                             // so that -0 hashes as 0 does
    uint32_t bits;
    std::memcpy(&bits, &n, 4);
    return node_at(t, bits % odd_mask(t));
}

Node* main_position(Table* t, const Value* key) {
    switch (key->type) {
    case kNumber: return number_position(t, key->number);
    case kString: return node_at(t, key->string()->hash & uint32_t(t->node_count() - 1));
    case kBoolean: return node_at(t, key->boolean & uint32_t(t->node_count() - 1));
    default: return node_at(t, key->object % odd_mask(t)); // pointers and objects: the address
    }
}

Value* find_any(const Value* key, Table* t) {
    if (key->is_nil()) return nil_value();
    Node* n = main_position(t, key);
    do {
        if (raw_equal(&n->key, key)) return &n->value;
        n = n->next.get();
    } while (n);
    return nil_value();
}

Value* find_number(Table* t, int32_t key) {
    if (key >= 1 && key <= t->array_size) return t->array.get() + (key - 1);
    const Number wanted = Number(key);
    Node* n = number_position(t, wanted);
    do {
        if (n->key.type == kNumber && n->key.number == wanted) return &n->value;
        n = n->next.get();
    } while (n);
    return nil_value();
}

Value* find_string(Table* t, const String* key) {
    const addr wanted = guest::to_guest(key);
    Node* n = node_at(t, key->hash & uint32_t(t->node_count() - 1));
    do {
        if (n->key.type == kString && n->key.object == wanted) return &n->value;
        n = n->next.get();
    } while (n);
    return nil_value();
}

Value* find_in_table(Table* t, const Value* key) {
    if (key->type == kString) return find_string(t, key->string());
    if (int32_t k; key->type == kNumber && whole_number(key->number, &k)) return find_number(t, k);
    return find_any(key, t);
}

Value* table_slot(State* l, Table* t, const Value* key) {
    Value* found = find_in_table(t, key);
    t->flags = 0;
    if (found != nil_value()) return found;
    if (key->is_nil()) original::run_error(l, original::kIndexIsNil);
    else if (key->type == kNumber && key->number != key->number) original::run_error(l, original::kIndexIsNan);
    return new_key(l, t, key);
}

Value* number_slot(State* l, Table* t, int32_t key) {
    Value* found = find_number(t, key);
    if (found != nil_value()) return found;
    Value k;
    k.set_number(Number(key));
    return new_key(l, t, &k);
}

void best_array_size(const int32_t* counts, int32_t total, int32_t* array, int32_t* hashed) {
    int32_t a = counts[0];                                 // keys below 2^i
    int32_t in_array = a;
    int32_t best = a == 0 ? -1 : 0;                        // log2 of the best size
    for (int32_t i = 1; a < *array && *array >= (1 << ((i - 1) & 31)); ++i) {
        if (counts[i] > 0) {
            a += counts[i];
            if (a >= (1 << ((i - 1) & 31))) {              // more than half of the places would be in use
                best = i;
                in_array = a;
            }
        }
    }
    *hashed = total - in_array;
    *array = best == -1 ? 0 : 1 << (best & 31);
}

void count_entries(const Table* t, int32_t* array, int32_t* hashed) {
    int32_t counts[kMaxBits + 1];                          // counts[n]: keys from 2^(n-1) to 2^n
    int32_t total = 0;
    int32_t i = 0, lg = 0;
    for (; lg <= kMaxBits; ++lg) {
        int32_t end = 1 << lg;
        if (end > t->array_size) {
            end = t->array_size;
            if (i >= end) break;
        }
        counts[lg] = 0;
        for (; i < end; ++i) {
            if (!t->array.get()[i].is_nil()) {
                ++counts[lg];
                ++total;
            }
        }
    }
    for (; lg <= kMaxBits; ++lg) counts[lg] = 0;
    *array = total;
    for (int32_t j = t->node_count(); j--;) {
        const Node* n = node_at(t, uint32_t(j));
        if (n->value.is_nil()) continue;
        if (const int32_t k = array_index(&n->key); k >= 0) {
            ++counts[log2_floor(uint32_t(k - 1)) + 1];
            ++*array;
        }
        ++total;
    }
    best_array_size(counts, total, array, hashed);
}

void set_array_size(Table* t, int32_t size, State* l) {
    t->array = ptr_to(static_cast<Value*>(reallocate(l, t->array.get(), uint32_t(t->array_size) * 8, uint32_t(size) * 8)));
    for (int32_t i = t->array_size; i < size; ++i) t->array.get()[i].set_nil();
    t->array_size = size;
}

void set_node_count(Table* t, State* l, int32_t log_size) {
    const int32_t size = int32_t(1u << (log_size & 31));
    if (log_size > kMaxBits) original::run_error(l, original::kTableOverflow);
    if (log_size == 0) t->nodes = ptr_to(&l->global->empty_node);
    else {
        t->nodes = ptr_to(new_array<Node>(l, uint32_t(size)));
        for (int32_t i = 0; i < size; ++i) {
            Node& n = t->nodes.get()[i];
            n.next = {};
            n.key.set_nil();
            n.value.set_nil();
        }
    }
    t->log_size = uint8_t(log_size);
    t->first_free = {t->nodes.value + uint32_t(size - 1) * uint32_t(sizeof(Node))};
}

void resize_table(Table* t, int32_t array_size, State* l, int32_t log_size) {
    const int32_t old_array = t->array_size;
    const int32_t old_log = t->log_size;
    Node copy;                                             // of the shared empty node
    Node* old_nodes = t->nodes.get();
    if (!old_log) {
        copy = *old_nodes;
        old_nodes = &copy;
        l->global->empty_node.key.set_nil();
        l->global->empty_node.value.set_nil();
    }
    if (array_size > old_array) set_array_size(t, array_size, l);
    set_node_count(t, l, log_size);
    if (array_size < old_array) {
        t->array_size = array_size;
        for (int32_t i = array_size; i < old_array; ++i) {
            if (!t->array.get()[i].is_nil()) {
                Value* to = number_slot(l, t, i + 1);
                *to = t->array.get()[i];
            }
        }
        t->array = ptr_to(static_cast<Value*>(reallocate(l, t->array.get(), uint32_t(old_array) * 8, uint32_t(array_size) * 8)));
    }
    for (int32_t i = int32_t(1u << (old_log & 31)) - 1; i >= 0; --i) {
        const Node* old = old_nodes + i;
        if (!old->value.is_nil()) {
            Value* to = table_slot(l, t, &old->key);
            *to = old->value;
        }
    }
    if (old_log) free_block(l, old_nodes, (1u << (old_log & 31)) * uint32_t(sizeof(Node)));
}

Value* new_key(State* l, Table* t, const Value* key) {
    Node* mp = main_position(t, key);
    if (!mp->value.is_nil()) {                             // the main position is taken
        Node* other = main_position(t, &mp->key);          // where the one that sits there belongs
        Node* free = t->first_free.get();
        if (other != mp) {                                 // it is out of its place: move it to the free one
            while (other->next.get() != mp) other = other->next.get();
            other->next = ptr_to(free);
            *free = *mp;
            mp->next = {};
            mp->value.set_nil();
        } else {
            free->next = mp->next;
            mp->next = ptr_to(free);
            mp = free;
        }
    }
    mp->key = *key;
    while (t->first_free->key.type != kNil) {
        if (t->first_free.value == t->nodes.value) {       // no free place: rehash
            mp->value.type = kBoolean;
            mp->value.boolean = 0;
            int32_t array, hashed;
            count_entries(t, &array, &hashed);
            resize_table(t, array, l, log2_floor(uint32_t(hashed)) + 1);
            Value* v = find_in_table(t, key);
            v->set_nil();
            return v;
        }
        t->first_free.value -= uint32_t(sizeof(Node));
    }
    return &mp->value;
}

Table* new_table(State* l, int32_t array, int32_t log_size) {
    Table* t = static_cast<Table*>(reallocate(l, nullptr, 0, sizeof(Table)));
    link_object(l, reinterpret_cast<Object*>(t), kTable);
    t->metatable = {l->global->default_metatable.object};
    t->flags = 0xff;
    t->array = {};
    t->array_size = 0;
    t->log_size = 0;
    t->nodes = {};
    set_array_size(t, array, l);
    set_node_count(t, l, log_size);
    return t;
}

void free_table(State* l, Table* t) {
    if (t->log_size) free_block(l, t->nodes.get(), uint32_t(t->node_count()) * uint32_t(sizeof(Node)));
    free_block(l, t->array.get(), uint32_t(t->array_size) * 8);
    free_block(l, t, sizeof(Table));
}

bool has_place(const Value* key, Table* t) {
    if (key->is_nil()) return true;
    const int32_t k = array_index(key);
    return (k >= 0 && k <= t->array_size) || find_in_table(t, key) != nil_value();
}

int32_t entry_index(const Value* key, Table* t, State* l) {
    if (key->is_nil()) return -1;                          // before the first
    const int32_t k = array_index(key);
    if (k >= 0 && k <= t->array_size) return k - 1;
    const Value* v = find_in_table(t, key);
    if (v == nil_value()) original::run_error(l, original::kInvalidNextKey);
    // The number of the node; the program divides the distance of the values as an unsigned number.
    const uint32_t distance = guest::to_guest(v) - (t->nodes.value + uint32_t(offsetof(Node, value)));
    return int32_t(distance / uint32_t(sizeof(Node))) + t->array_size;
}

int32_t next_entry(State* l, Table* t, Value* key) {
    int32_t i = entry_index(key, t, l) + 1;
    for (; i < t->array_size; ++i) {
        if (!t->array.get()[i].is_nil()) {
            key[0].set_number(Number(i + 1));
            key[1] = t->array.get()[i];
            return 1;
        }
    }
    for (i -= t->array_size; i < t->node_count(); ++i) {
        const Node* n = node_at(t, uint32_t(i));
        if (!n->value.is_nil()) {
            key[0] = n->key;
            key[1] = n->value;
            return 1;
        }
    }
    return 0;
}
}
