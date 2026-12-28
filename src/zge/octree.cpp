#include "zge/octree.h"
#include "zge/math.h"
#include "zge/memory.h"
#include <cstring>

namespace xmn::zge {
namespace {
// As the original picks the smaller and the larger one: with a NaN the second number of a minimum wins, too.
float lower(float a, float b) { return a > b ? b : a; }
float higher(float a, float b) { return a > b ? a : b; }
void widen(OctreeBox* to, const OctreeBox& b) {
    for (int i = 0; i < 3; ++i) {
        to->low[i] = lower(b.low[i], to->low[i]);
        to->high[i] = higher(to->high[i], b.high[i]);
    }
}
void empty(OctreeBox* b, const Octree& t) {
    for (int i = 0; i < 3; ++i) b->low[i] = t.high;
    for (int i = 0; i < 3; ++i) b->high[i] = t.low;
}
float size(const OctreeBox& b, int i) { return b.high[i] - b.low[i]; }
float volume_zyx(const OctreeBox& b) { return size(b, 2) * size(b, 1) * size(b, 0); }
OctreeNode* take_node(Octree* t) { return t->pool ? static_cast<OctreeNode*>(take(t->pool.get())) : nullptr; }
OctreeNode* new_node(Octree* t) {
    OctreeNode* const n = take_node(t);
    empty(n, *t);
    n->first_child = n->next = {};
    n->data = n->extra = 0;
    return n;
}
uint32_t children(const OctreeNode& n) {
    uint32_t count = 0;
    for (OctreeNode* c = n.first_child.get(); c; c = c->next.get()) ++count;
    return count;
}
void push(Octree* t, OctreeNode* n) { t->stack[t->depth] = ptr_to(n); ++t->depth; }
OctreeNode* pop(Octree* t) {
    OctreeNode* const top = t->depth ? t->stack[t->depth - 1].get() : nullptr;
    if (t->depth) t->stack[--t->depth] = {};
    return top;
}
void append_child(OctreeNode* parent, OctreeNode* child) {
    if (OctreeNode* last = parent->first_child.get()) {
        while (last->next) last = last->next.get();
        last->next = ptr_to(child);
    } else parent->first_child = ptr_to(child);
}
OctreeBox joined(const OctreeBox& a, const OctreeBox& b) { // a: the box that stays on a tie
    OctreeBox u{};
    for (int i = 0; i < 3; ++i) u.low[i] = lower(b.low[i], a.low[i]), u.high[i] = higher(a.high[i], b.high[i]);
    return u;
}
}

Octree* Octree::construct() {
    low = 0.0f;
    high = 1.0f;
    least_share = 0.3f;
    max_children = 6;
    least_children = 0;
    volume = 0.0f;
    root = {};
    pool = {};
    depth = 0;
    return this;
}
void Octree::end() {
    if (pool) destroy(pool.get());
    pool = {};
    root = {};
}
OctreeNode* Octree::create(float from, float to, float share, uint32_t most, uint32_t nodes_in_a_chunk) {
    low = from;
    high = to;
    least_share = share;
    max_children = most;
    least_children = uint32_t(int32_t(float(unsigned_number(most) * share)));
    const float side = to - from;
    volume = side * side * side;
    pool = ptr_to(create_pool(sizeof(OctreeNode), nodes_in_a_chunk, 0, 0, 0));
    OctreeNode* const n = take_node(this);
    root = ptr_to(n);
    empty(n, *this);
    n->first_child = n->next = {};
    n->data = n->extra = 0;
    for (int i = 0; i < 3; ++i) n->low[i] = from;
    for (int i = 0; i < 3; ++i) n->high[i] = to;
    return n;
}
void clear_stack(Octree* t) {
    while (t->depth) t->stack[--t->depth] = {};
}
void find_box_of_children(OctreeNode* n, const Octree* t) {
    empty(n, *t);
    for (const OctreeNode* c = n->first_child.get(); c; c = c->next.get()) widen(n, *c);
}
OctreeNode* add_leaf(Octree* t, OctreeNode* parent, const OctreeBox* box, uint32_t data, uint32_t extra) {
    OctreeNode* const n = new_node(t);
    n->data = data;
    n->extra = extra;
    std::memcpy(static_cast<OctreeBox*>(n), box, sizeof(OctreeBox));
    append_child(parent, n);
    widen(parent, *n);
    return n;
}
uint32_t remove_child(OctreeNode* n, OctreeNode* child) {
    OctreeNode* c = n->first_child.get();
    if (c == child) {
        n->first_child = child->next;
        child->next = {};
        return 1;
    }
    for (; c; c = c->next.get()) {
        if (c->next.get() != child) continue;
        c->next = child->next;
        child->next = {};
        return 1;
    }
    return 0;
}
OctreeNode* choose_child(Octree* t, OctreeNode* node, const OctreeBox* box) {
    float least = t->volume;
    OctreeNode* best = nullptr;
    for (OctreeNode* c = node->first_child.get(); c; c = c->next.get()) {
        float own_low[3], own_high[3];
        for (int i = 0; i < 3; ++i) own_low[i] = lower(c->low[i], box->low[i]), own_high[i] = higher(box->high[i], c->high[i]);
        const float volume = size(*c, 1) * size(*c, 0) * size(*c, 2);
        const float growth = (own_high[2] - own_low[2]) * (own_high[1] - own_low[1]) * (own_high[0] - own_low[0]) - volume;
        if (least > growth) {
            least = growth;
            best = c;
        } else if (best && growth == least && volume_zyx(*best) > volume) best = c;
    }
    return best;
}
OctreeNode* Octree::descend(OctreeNode* node, const OctreeBox* box) {
    if (node == root.get() && !node->first_child) return node;
    if (!node->first_child->first_child) return node;
    push(this, node);
    return descend(choose_child(this, node, box), box);
}
void grow_way(OctreeNode* node, OctreeNode* grown, Octree* t) {
    while (node) {
        bool holds = true;
        for (int i = 0; i < 3 && holds; ++i) holds = grown->low[i] >= node->low[i] && node->high[i] >= grown->high[i];
        if (!holds) find_box_of_children(node, t);
        grown = node;
        node = pop(t);
    }
}
void Octree::add(const OctreeBox* box, uint32_t data, uint32_t extra) {
    clear_stack(this);
    OctreeNode* node = root.get();
    if (node->first_child && node->first_child->first_child) {
        push(this, node);
        node = descend(choose_child(this, node, box), box);
    }
    OctreeNode* const leaf = add_leaf(this, node, box, data, extra);
    if (children(*node) <= max_children) return grow_way(node, leaf, this);
    OctreeNode* const parent = pop(this);
    add_sibling(node, parent, this, split(this, node));
}
void add_sibling(OctreeNode* node, OctreeNode* parent, Octree* t, OctreeNode* sibling) {
    while (parent) {
        append_child(parent, sibling);
        find_box_of_children(parent, t);
        if (children(*parent) <= t->max_children) return grow_way(pop(t), parent, t);
        sibling = split(t, parent);
        OctreeNode* const above = pop(t);
        node = parent;
        parent = above;
    }
    // The root was split: a new one over both, with the box of the whole space.
    OctreeNode* const top = new_node(t);
    for (int i = 0; i < 3; ++i) top->low[i] = t->low;
    for (int i = 0; i < 3; ++i) top->high[i] = t->high;
    top->first_child = ptr_to(node);
    top->next = {};
    node->next = ptr_to(sibling);
    t->root = ptr_to(top);
}
void pick_seeds(Octree* t, const OctreeNode* node, Ptr<OctreeNode>* first, Ptr<OctreeNode>* second) {
    float worst = 0.0f - t->volume;
    *first = {};
    *second = {};
    const uint32_t count = children(*node);
    const auto at = [&](uint32_t i) {
        OctreeNode* c = node->first_child.get();
        while (c && i--) c = c->next.get();
        return c;
    };
    for (uint32_t i = 0; i < count; ++i)
        for (uint32_t j = 0; j < i; ++j) {
            OctreeNode *const a = at(i), *const b = at(j);
            const OctreeBox u = joined(*a, *b);
            const float waste = volume_zyx(u) - volume_zyx(*a) - size(*b, 2) * size(*b, 0) * size(*b, 1);
            if (waste >= worst) {
                *first = ptr_to(a);
                worst = waste;
                *second = ptr_to(b);
            }
        }
}
OctreeNode* pick_next(Octree* t, const OctreeBox* second, const OctreeBox* first, const OctreeNode* node) {
    float most = 0.0f - t->volume;
    OctreeNode* best = nullptr;
    if (!node->first_child) return best;
    const float first_volume = size(*first, 1) * size(*first, 2) * size(*first, 0), second_volume = size(*second, 1) * size(*second, 2) * size(*second, 0);
    for (OctreeNode* c = node->first_child.get(); c; c = c->next.get()) {
        const float into_first = volume_zyx(joined(*first, *c)) - first_volume, into_second = volume_zyx(joined(*second, *c)) - second_volume;
        const float difference = into_first > into_second ? into_first - into_second : into_second - into_first;
        if (difference > most) {
            most = difference;
            best = c;
        }
    }
    return best;
}
OctreeNode* split(Octree* t, OctreeNode* node) {
    OctreeNode* const other = new_node(t);
    empty(node, *t);
    int32_t left = int32_t(children(*node));
    Ptr<OctreeNode> seed_first, seed_second;
    pick_seeds(t, node, &seed_first, &seed_second);
    OctreeNode *first = seed_first.get(), *second = seed_second.get(); // the newest of each group
    remove_child(node, first);
    remove_child(node, second);
    left -= 2;
    OctreeBox first_box, second_box;
    std::memcpy(&first_box, static_cast<OctreeBox*>(first), sizeof first_box);
    std::memcpy(&second_box, static_cast<OctreeBox*>(second), sizeof second_box);
    uint32_t in_first = 0;                               // without the seed
    while (node->first_child) {
        if (in_first + uint32_t(left) == t->least_children) { // the first group needs all that are left
            while (OctreeNode* const c = node->first_child.get()) {
                node->first_child = c->next;
                c->next = ptr_to(first);
                first = c;
                ++in_first;
                --left;
            }
            break;
        }
        OctreeNode* const c = pick_next(t, &second_box, &first_box, node);
        remove_child(node, c);
        const float first_volume = volume_zyx(first_box), second_volume = volume_zyx(second_box);
        --left;
        const float into_first = volume_zyx(joined(first_box, *c)) - first_volume, into_second = volume_zyx(joined(second_box, *c)) - second_volume;
        const bool to_first = into_second > into_first || (!(into_first > into_second) && second_volume >= first_volume);
        if (to_first) {
            widen(&first_box, *c);
            ++in_first;
            c->next = ptr_to(first);
            first = c;
        } else {
            widen(&second_box, *c);
            c->next = ptr_to(second);
            second = c;
        }
    }
    node->first_child = ptr_to(first);
    find_box_of_children(node, t);
    other->first_child = ptr_to(second);
    find_box_of_children(other, t);
    return other;
}
uint32_t find_in(Octree* t, uint32_t* extra, const OctreeBox* box, uint32_t only_inside, uint32_t* data, uint32_t room) {
    clear_stack(t);
    uint32_t found = 0;
    OctreeNode* const top = t->root.get();
    if (top->first_child) push(t, top);
    const auto matches = [&](const OctreeNode& n) {
        if (!only_inside)
            return !(box->low[0] > n.high[0]) && !(n.low[0] > box->high[0]) && !(box->low[1] > n.high[1]) && !(n.low[1] > box->high[1]) && !(box->low[2] > n.high[2]) && box->high[2] >= n.low[2];
        for (int i = 0; i < 3; ++i)
            if (!(n.low[i] >= box->low[i]) || !(box->high[i] >= n.high[i])) return false;
        return true;
    };
    while (t->depth) {
        OctreeNode* const node = pop(t);
        if (OctreeNode* c = node->first_child.get()) {
            for (; c; c = c->next.get())
                if (matches(*c)) t->stack[t->depth] = ptr_to(c), ++t->depth;
        } else if (matches(*node)) {
            data[found] = node->data;
            extra[found] = node->extra;
            if (++found >= room) break;
        }
    }
    return found;
}
uint32_t Octree::find(const OctreeBox* box, uint32_t* data, uint32_t* extra, uint32_t room) { return find_in(this, extra, box, 0, data, room); }
} // namespace xmn::zge
