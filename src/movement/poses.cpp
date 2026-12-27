#include "movement/poses.h"
#include "movement/original.h"

namespace xmn::movement {
namespace {
constexpr BonePlace kOrigin{{0, 0, 0, 0}, {0, 0, 0, 1}, {1, 1, 1, 0}};
constexpr int32_t kNone = -1, kWithinChain = -2;
template <class T> struct Owned : Array<T> {       // for one function call
    Owned() : Array<T>{{}, 0, Array<T>::kBorrowed} {}
    ~Owned() { this->free(); }
    Owned(const Owned&) = delete;
    Owned& operator=(const Owned&) = delete;
};
template <class T> T& append(Array<T>* a) {        // its unknown fields keep what the memory held
    if (a->count == a->most()) grow_array(a, sizeof(T));
    return (*a)[a->count++];
}
template <class T> void make_room(Array<T>* a, int32_t count) { // the old items are lost
    if (a->most() < count) {
        constexpr uint32_t kArrays = 0x14;
        a->free();
        a->data = {guest::to_guest(take_block(uint32_t(count) * sizeof(T), kArrays))};
        a->room = (a->room & 0x40000000) | uint32_t(count);
    }
    a->count = count;
}
int32_t lower(char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; }
bool same_letters(const char* a, const char* b) {
    for (; lower(*a) == lower(*b); ++a, ++b)
        if (!*a) return true;
    return false;
}
bool same_name(const char* a, const char* b, addr compare) {
    return compare ? port::Original<int(const char*, const char*)>::call(compare, port::Convention::Cdecl, a, b) == 0 : same_letters(a, b);
}
}
void ChainPair::set(const ChainPair* c) {
    from_start = c->from_start;
    from_end = c->from_end;
    to_start = c->to_start;
    to_end = c->to_end;
    start = c->start;
    end = c->end;
}
SkeletonPairs* SkeletonPairs::set(const SkeletonPairs* p) {
    from = p->from;
    to = p->to;
    make_room(&single, p->single.count);
    for (int32_t i = 0; i < single.count; ++i) {
        single[i].from = p->single[i].from;
        single[i].to = p->single[i].to;
        single[i].place = p->single[i].place;
    }
    make_room(&chains, p->chains.count);
    for (int32_t i = 0; i < chains.count; ++i) chains[i].set(&p->chains[i]);
    make_room(&unpaired, p->unpaired.count);
    for (int32_t i = 0; i < unpaired.count; ++i) unpaired[i] = p->unpaired[i];
    keep_unpaired = p->keep_unpaired;
    return this;
}
void SkeletonPairs::free() {
    unpaired.free();
    chains.free();
    single.free();
}
Mapper* Mapper::construct(const SkeletonPairs* p) {
    users = 1;
    table = original::kMapperTable;
    pairs.single = {{}, 0, pairs.single.kBorrowed};
    pairs.chains = {{}, 0, pairs.chains.kBorrowed};
    pairs.unpaired = {{}, 0, pairs.unpaired.kBorrowed};
    pairs.set(p);
    return this;
}
Mapper* Mapper::destroy(uint32_t free_it) {
    constexpr uint32_t kSkeletons = 0x37;
    table = original::kMapperTable;
    pairs.free();
    table = original::kCountedTable;
    if (free_it & 1) free_block(this, bytes, kSkeletons);
    return this;
}

// ---- which bones belong together --------------------------------------------------------------------------------------------------------------
const BonePair* find_pair(int16_t from, const SkeletonPairs* p) {
    for (const BonePair& b : p->single)
        if (b.from == from) return &b;
    return nullptr;
}
int16_t find_bone(const Skeleton* s, const char* name, addr compare) {
    for (int32_t i = 0; i < s->count; ++i)
        if (same_name(name, s->bones.get()[i]->name.get(), compare)) return int16_t(i);
    return kNone;
}
void find_chain(bool* result, const Skeleton* s, int16_t first, int16_t last, Array<int16_t>* to) {
    const auto add_first = [&](int16_t i) {
        to->reserve(to->count + 1);
        for (int32_t k = to->count++; k > 0; --k) (*to)[k] = (*to)[k - 1];
        (*to)[0] = i;
    };
    int16_t i = last;
    for (; i > 0 && i != first; i = int16_t(s->parent(i))) add_first(i);
    add_first(first);
    *result = i > 0;                               // so a chain never begins at bone 0
}
namespace {
// The original writes a message for every pair and every chain, and the game turns these messages off. What remains is that free blocks
// change places in their lists, and so the addresses of everything that is made later. They stay the same as long as the original
// physics uses this memory too; with it this goes away.
void swap_blocks_as_messages_did(bool with_text) {
    constexpr uint32_t kText = 0x13, kStream = 0x17, kTextBytes = 0x40, kStreamBytes = 0x1c;
    void* const text = with_text ? take_block(kTextBytes, kText) : nullptr;
    void* const longer = with_text ? take_block(kTextBytes, kText) : nullptr;
    if (with_text) free_block(text, kTextBytes, kText);
    free_block(take_block(kStreamBytes, kStream), kStreamBytes, kStream);
    if (with_text) free_block(longer, kTextBytes, kText);
}
class Finder {
    const PairSearch& search_;
    const Skeleton &a_, &b_;
    SkeletonPairs &there_, &back_;
    Scratch<BonePlace> rest_a_, rest_b_;           // in the model
    Scratch<int16_t> of_a_, of_b_;                 // the bone on the other side
    Finder(const Finder&) = delete;

    void add_there(int32_t a, int32_t b) {
        BonePair& p = append(&there_.single);
        p.from = int16_t(a);
        p.to = int16_t(b);
        p.place.multiply_back(&rest_a_[a], &rest_b_[b]);
        of_b_[b] = int16_t(a);
    }
    void add_back(int32_t b, int32_t a) {
        BonePair& p = append(&back_.single);
        p.from = int16_t(b);
        p.to = int16_t(a);
        p.place.multiply_back(&rest_b_[b], &rest_a_[a]);
        of_a_[a] = int16_t(b);
    }
    // The bones between the ends count as taken.
    void add_chain(int16_t start_a, int16_t end_a, int16_t start_b, int16_t end_b, bool also_without_middle) {
        Owned<int16_t> a, b;
        bool fits_a, fits_b;
        find_chain(&fits_a, &a_, start_a, end_a, &a);
        find_chain(&fits_b, &b_, start_b, end_b, &b);
        if (!fits_a || !fits_b) return;
        if (also_without_middle ? a.count < 2 || b.count < 2 : a.count == 2 && b.count == 2) return;
        swap_blocks_as_messages_did(false);
        ChainPair& there = append(&there_.chains);
        there.from_start = start_a;
        there.from_end = end_a;
        there.to_start = start_b;
        there.to_end = end_b;
        there.end.multiply_back(&rest_a_[end_a], &rest_b_[end_b]);
        there.start.multiply_back(&rest_a_[start_a], &rest_b_[start_b]);
        ChainPair& back = append(&back_.chains);
        back.from_start = start_b;
        back.from_end = end_b;
        back.to_start = start_a;
        back.to_end = end_a;
        back.end.multiply_back(&rest_b_[end_b], &rest_a_[end_a]);
        back.start.multiply_back(&rest_b_[start_b], &rest_a_[start_a]);
        for (int32_t i = 1; i < a.count - 1; ++i) of_a_[a[i]] = kWithinChain;
        for (int32_t i = 1; i < b.count - 1; ++i) of_b_[b[i]] = kWithinChain;
    }
    const char* name(const Skeleton& s, int32_t i) const { return s.bones.get()[i]->name.get(); }
public:
    Finder(const PairSearch* search, SkeletonPairs* there, SkeletonPairs* back)
        : search_(*search), a_(*search->from), b_(*search->to), there_(*there), back_(*back), rest_a_(a_.count, a_.count),
          rest_b_((leave_parents_at_origin(a_.count, a_.parents.get(), a_.rest.get(), &rest_a_[0]), b_.count), b_.count), of_a_(a_.count, a_.count), of_b_(b_.count, b_.count) {
        leave_parents_at_origin(b_.count, b_.parents.get(), b_.rest.get(), &rest_b_[0]);
        for (int16_t& i : *of_a_.get()) i = kNone;
        for (int16_t& i : *of_b_.get()) i = kNone;
    }
    void given_by_hand() {
        const addr compare = search_.same_name;
        for (const NamePair& n : search_.only_there) {
            const int16_t a = find_bone(&a_, n.from.get(), compare), b = find_bone(&b_, n.to.get(), compare);
            if (a != kNone && b != kNone) add_there(a, b);
        }
        for (const NamePair& n : search_.only_back) {
            const int16_t b = find_bone(&b_, n.from.get(), compare), a = find_bone(&a_, n.to.get(), compare);
            if (a != kNone && b != kNone) add_back(b, a);
        }
        for (const NamePair& n : search_.chains) {
            const int16_t start_a = find_bone(&a_, n.from.get(), compare), end_a = find_bone(&a_, n.to.get(), compare);
            if (start_a < 0 || end_a < 0) continue;
            int16_t start_b = find_bone(&b_, n.from.get(), compare), end_b = find_bone(&b_, n.to.get(), compare);
            if (start_b < 0) start_b = of_a_[start_a];
            if (end_b < 0) end_b = of_a_[end_a];
            if (start_b >= 0 && end_b >= 0) add_chain(start_a, end_a, start_b, end_b, true);
        }
    }
    void same_names() {
        struct Both { int32_t a, b; };
        Owned<Both> all;
        for (int32_t a = 0; a < a_.count; ++a)
            for (int32_t b = 0; b < b_.count; ++b)
                if (same_name(name(a_, a), name(b_, b), search_.same_name)) append(&all) = {a, b};
        for (const Both& p : all) {
            if (of_a_[p.a] != kNone || of_b_[p.b] != kNone) continue;
            add_there(p.a, p.b);
            add_back(p.b, p.a);
            swap_blocks_as_messages_did(true);
        }
    }
    // From each bone with a partner up to the next one that has a partner too.
    void chains_between() {
        for (int32_t end = 0; end < a_.count; ++end) {
            const int16_t end_b = of_a_[end];
            if (end_b < 0) continue;
            int32_t start = a_.parent(end);
            while (start != kNone && of_a_[start] == kNone) start = a_.parent(start);
            if (start == kNone || of_a_[start] == kWithinChain) continue;
            add_chain(int16_t(start), int16_t(end), of_a_[start], end_b, false);
        }
    }
    void unpaired() {
        for (int32_t b = 0; b < b_.count; ++b)
            if (of_b_[b] == kNone) append(&there_.unpaired) = int16_t(b);
        for (int32_t a = 0; a < a_.count; ++a)
            if (of_a_[a] == kNone) append(&back_.unpaired) = int16_t(a);
        there_.keep_unpaired = back_.keep_unpaired = true;
    }
};
}
void find_pairs(const PairSearch* search, SkeletonPairs* there, SkeletonPairs* back) {
    Finder f(search, there, back);
    there->from = back->to = search->from;
    there->to = back->from = search->to;
    f.given_by_hand();
    if (search->find_single) f.same_names();
    if (search->find_chains) f.chains_between();
    f.unpaired();
}

// ---- poses ---------------------------------------------------------------------------------------------------------------------------------------
void leave_parents(int32_t count, const int16_t* parents, const BonePlace* root, const BonePlace* within, BonePlace* to) {
    for (int32_t i = 0; i < count; ++i) to[i].multiply(parents[i] == kNone ? root : &to[parents[i]], &within[i]);
}
void leave_parents_at_origin(int32_t count, const int16_t* parents, const BonePlace* within, BonePlace* to) { leave_parents(count, parents, &kOrigin, within, to); }
void enter_parents(int32_t count, const int16_t* parents, const BonePlace* root, const BonePlace* from, BonePlace* within) {
    for (int32_t i = 0; i < count; ++i) within[i].multiply_back(parents[i] == kNone ? root : &from[parents[i]], &from[i]);
}
void enter_parents_at_origin(int32_t count, const int16_t* parents, const BonePlace* from, BonePlace* within) { enter_parents(count, parents, &kOrigin, from, within); }
void enter_all(int32_t count, const BonePlace* into, const BonePlace* from, BonePlace* to) {
    for (int32_t i = 0; i < count; ++i) to[i].multiply_back(into, &from[i]);
}
void fix_places(Skeleton* s, bool not_the_first) {
    for (int32_t i = 0; i < s->count; ++i)
        if (s->parent(i) > 0 || !not_the_first) s->bones.get()[i]->keeps_place = 1; // so the children of bone 0 may move too
}
namespace {
Vector direction(const Vector& from, const Vector& to) {
    static const float kOne = 1;
    const float x = to.x - from.x, y = to.y - from.y;
    const x87 z = x87(to.z) - from.z, square = x87(x) * x + z * z + x87(y) * y, scale = square == 0 ? x87(0) : kOne / zge::square_root(square);
    return {float(scale * x), float(scale * y), float(z * scale), 0};
}
// The shortest turn from one unit vector to another.
Quaternion turn_from(const Vector& a, const Vector& b, float cosine) {
    static const float kOne = 1, kHalfTurn = 3.14159274f, kShortest = 1e-14f;
    const x87 x = x87(b.z) * a.y - x87(b.y) * a.z;
    const float y = float(x87(a.z) * b.x - x87(b.z) * a.x), z = float(x87(b.y) * a.x - x87(a.y) * b.x);
    const x87 length = zge::square_root(x * x + x87(z) * z + x87(y) * y);
    if (!(length > kShortest)) return {0, 0, 0, 1}; // also for opposite ones
    const x87 scale = kOne / length;
    const Vector axis{float(x * scale), float(scale * y), float(scale * z), 0};
    const float angle = zge::absolute(cosine) >= kOne ? (cosine > 0 ? 0 : kHalfTurn) : float(original::arc_cosine(cosine));
    Quaternion q;
    turn_around(&q, &axis, angle);
    return q;
}
// The first bone follows its partner. Then it turns until the last bone, with its partner's bones between them as they are now, lies in the
// direction where the partner has it. The bones between keep their places in their parents.
void map_chain(const ChainPair& c, const Skeleton& skeleton, const BonePlace* from, const BonePlace* within, BonePlace* to) {
    static const float kSame = -1.1920929e-07f, kOne = 1;
    BonePlace& start = to[c.to_start];
    start.multiply(&from[c.from_start], &c.start);
    const Scratch<int16_t> chain(0, c.to_end - c.to_start + 1);
    bool fits;
    find_chain(&fits, &skeleton, c.to_start, c.to_end, chain.get());
    Vector end = within[c.to_end].place;
    for (int32_t i = chain->count - 2; i >= 1; --i) place(&end, &within[chain[i]], &end);
    place(&end, &start, &end);
    BonePlace wanted;
    wanted.multiply(&from[c.from_end], &c.end);
    const Vector now = direction(start.place, end), then = direction(start.place, wanted.place);
    const x87 cosine = x87(then.x) * now.x + x87(then.z) * now.z + x87(then.y) * now.y;
    if (cosine - kOne < kSame) {
        const Quaternion before = start.turn, turn = turn_from(now, then, float(cosine));
        multiply(&start.turn, &turn, &before);
    }
    for (int32_t i = 1; i < chain->count - 1; ++i) to[chain[i]].multiply(&to[chain[i - 1]], &within[chain[i]]);
}
}
void map_pose(const Mapper* mapper, const BonePlace* from, const BonePlace* within, BonePlace* to) {
    const SkeletonPairs& p = mapper->pairs;
    const Skeleton& skeleton = *p.to;
    for (const BonePair& b : p.single) to[b.to].multiply(&from[b.from], &b.place);
    for (const ChainPair& c : p.chains) map_chain(c, skeleton, from, within, to);
    if (p.keep_unpaired)
        for (const int16_t i : p.unpaired) {
            if (const int32_t parent = skeleton.parent(i); parent == kNone) to[i] = within[i];
            else to[i].multiply(&to[parent], &within[i]);
        }
    keep_places(&skeleton, to);
}
// Every fixed bone goes back to its place in the parent, only its turn stays.
void keep_places(const Skeleton* s, BonePlace* all) {
    static const float kOne = 1, kZero = 0;
    for (int32_t i = 0; i < s->count; ++i) {
        if (!s->bones.get()[i]->keeps_place) continue;
        const Vector& v = s->rest.get()[i].place;
        if (s->parent(i) == kNone) {
            all[i].place = v;
            continue;
        }
        // The same as `place` without scale, but rounded more often.
        const BonePlace& parent = all[s->parent(i)];
        const Quaternion& q = parent.turn;
        const x87 straight = x87(q.w) * q.w + x87(q.w) * q.w - kOne, half = x87(v.z) * q.z + x87(v.y) * q.y + x87(v.x) * q.x, around = half + half;
        const float beside = float(x87(q.w) + q.w);
        const Vector side = cross({q.x, q.y, q.z, q.w}, v);
        Vector sum{float(straight * v.x), float(straight * v.y), float(straight * v.z), float(straight * v.w)};
        sum = {float(around * q.x + sum.x), float(around * q.y + sum.y), float(around * q.z + sum.z), float(around * q.w + sum.w)};
        sum = {float(x87(side.x) * beside + sum.x), float(x87(side.y) * beside + sum.y), float(x87(side.z) * beside + sum.z), float(x87(beside) * kZero + sum.w)};
        all[i].place = {float(x87(sum.x) + parent.place.x), float(x87(sum.y) + parent.place.y), float(x87(sum.z) + parent.place.z), float(x87(sum.w) + parent.place.w)};
    }
}
} // namespace xmn::movement
