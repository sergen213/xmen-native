#include "havok/boxes.h"
#include "havok/objects.h"
#include "physics/broad_phase.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <format>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

// Where hk3AxisSweep (table 0x7f7694) keeps things, as far as the comparison reads them. A box is known by its handle: {uint32 number of its
// node, int8 kind (1 body, 2 phantom), int8 offset of the collidable that owns it}, at +14 of the collidable.
namespace xmn::havok {
namespace {
using physics::BroadPhase, physics::Box, physics::BoxGrid, physics::Vec3;
using Id = BroadPhase::Id;
using Pair = BroadPhase::Pair;

struct HavokBox { float least[4], most[4]; };
struct HavokPair { addr first, second; };
struct Array { addr data; int32_t size; uint32_t capacity; };
constexpr addr kNoHandle = 0;                              // the first of a pair that a question for a box gives
constexpr uint32_t kPhantomKind = 2;                       // a body is 1
uint32_t kind_of(addr handle) { return ref<uint8_t>(handle + 4); }
addr collidable(addr handle) { return handle + uint32_t(int32_t(ref<int8_t>(handle + 5))); }
Box box(const HavokBox& b) { return {{b.least[0], b.least[1], b.least[2]}, {b.most[0], b.most[1], b.most[2]}}; }
std::vector<HavokPair> pairs_since(addr array, int32_t from) {
    const Array& a = ref<Array>(array);
    std::vector<HavokPair> out;
    for (int32_t i = from; i < a.size; ++i) out.push_back(ref<HavokPair>(a.data + 8 * uint32_t(i)));
    return out;
}

enum Call { kAdd, kAddMany, kRemove, kRemoveMany, kMove, kQuery, kAskAgain, kRay, kCast, kCalls };
constexpr const char* kCallNames[kCalls]{"add one", "add many", "remove one", "remove many", "move", "what touches this box", "ask again", "ray", "box on its way"};
struct Tally { uint64_t calls = 0, boxes = 0, pairs = 0, equal = 0, order = 0, differ = 0; };
struct Lists { uint64_t checks = 0, equal = 0, order = 0, differ = 0, entries = 0; };

Tally g_tally[kCalls];
Lists g_lists;
std::map<std::string, uint64_t> g_causes;
std::vector<std::string> g_examples;
uint64_t g_grids = 0, g_grids_differ = 0, g_cells = 0, g_cells_differ = 0, g_worlds = 0, g_most_boxes = 0;
// Time spent in the broad phase. Havok's is taken around the original, so it has one crossing into the program and back in it.
struct Time { uint64_t havok = 0, ours = 0; };
Time g_time[kCalls];
uint64_t g_steps = 0, g_havok_bytes = 0, g_our_bytes = 0;
template <class F> void timed(uint64_t& nanoseconds, F&& f) {
    const auto before = std::chrono::steady_clock::now();
    f();
    nanoseconds += uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - before).count());
}
void cause(const std::string& what, const std::string& example = {}) {
    if (++g_causes[what] <= 4 && !example.empty()) g_examples.push_back(what + ": " + example);
}

enum class Change : uint8_t { Begins, Ends, Asked };       // what the world tells a phantom about one other thing
struct Event { addr phantom, other; Change change; };

struct Beside {                                            // ours beside one broad phase of Havok
    std::unique_ptr<BroadPhase> ours;
    std::unordered_map<addr, Id> id_of;                    // by handle
    std::vector<addr> handle_of;                           // by id
    std::unordered_map<addr, std::vector<addr>> lists;     // by the handle of a phantom: what our pairs put into its list
    std::vector<Event> events;                             // of the last call, to be compared when its pairs have been told
    uint64_t calls = 0;

    Id id(addr handle) const {
        const auto found = id_of.find(handle);
        return found == id_of.end() ? BroadPhase::kNone : found->second;
    }
    void know(addr handle, Id id) {
        id_of[handle] = id;
        if (handle_of.size() <= id) handle_of.resize(id + 1);
        handle_of[id] = handle;
        g_most_boxes = std::max<uint64_t>(g_most_boxes, id_of.size());
    }
    std::vector<HavokPair> handles(const std::vector<Pair>& pairs) const {
        std::vector<HavokPair> out;
        for (const Pair& p : pairs) out.push_back({handle_of[p.first], handle_of[p.second]});
        return out;
    }
};
std::unordered_map<addr, std::unique_ptr<Beside>> g_beside; // by Havok's broad phase

// ---- the grid and the boxes on it
void compare_grid(addr havok, const BoxGrid& grid) {
    ++g_grids;
    const Vec3 ours[]{grid.lower, grid.upper, grid.scale};
    for (uint32_t i = 0; i < 3; ++i)
        if (std::memcmp(&ours[i], guest::ptr(havok + 0x10 + 16 * i), 12) != 0) {
            ++g_grids_differ;
            const Vec3 theirs = vec(havok + 0x10 + 16 * i);
            cause("grid differs", std::format("field {:x} ours {} {} {} Havok {} {} {}", 0x10 + 16 * i, ours[i].x, ours[i].y, ours[i].z, theirs.x, theirs.y, theirs.z));
            return;
        }
}
void compare_cell(addr havok, const Beside& b, addr handle) {
    const Id id = b.id(handle);
    if (id == BroadPhase::kNone) return;
    const addr node = ref<addr>(havok + 0x40) + 16 * ref<uint32_t>(handle);
    constexpr uint32_t kAxes[3]{0x4c, 0x58, 0x64}, kLower[3]{8, 0, 2}, kUpper[3]{0xa, 4, 6}; // x, y, z
    const BoxGrid::Cell ours = b.ours->cell(id);
    ++g_cells;
    BoxGrid::Cell theirs;
    for (uint32_t k = 0; k < 3; ++k) {
        const addr ends = ref<addr>(havok + kAxes[k]);
        theirs.least[k] = ref<uint16_t>(ends + 4 * ref<uint16_t>(node + kLower[k]));
        theirs.most[k] = ref<uint16_t>(ends + 4 * ref<uint16_t>(node + kUpper[k]));
    }
    if (std::memcmp(&ours, &theirs, sizeof ours) != 0) {
        ++g_cells_differ;
        cause("box on the grid differs", std::format("ours {} {} {} - {} {} {}, Havok {} {} {} - {} {} {}", ours.least[0], ours.least[1], ours.least[2], ours.most[0], ours.most[1], ours.most[2],
            theirs.least[0], theirs.least[1], theirs.least[2], theirs.most[0], theirs.most[1], theirs.most[2]));
    }
}

// ---- pairs
void compare_pairs(Call call, const std::vector<HavokPair>& theirs, const std::vector<HavokPair>& ours, bool& same_set, bool& same_order) {
    g_tally[call].pairs += theirs.size();
    if (std::ranges::equal(theirs, ours, [](const HavokPair& a, const HavokPair& b) { return a.first == b.first && a.second == b.second; })) return;
    const auto sorted = [](const std::vector<HavokPair>& v) {
        std::vector<std::pair<addr, addr>> s;
        for (const HavokPair& p : v) s.emplace_back(std::min(p.first, p.second), std::max(p.first, p.second));
        std::ranges::sort(s);
        return s;
    };
    const auto t = sorted(theirs), o = sorted(ours);
    if (t == o) {
        same_order = false;
        std::string text = std::format("{}: {} pairs", kCallNames[call], theirs.size());
        for (size_t i = 0; i < theirs.size() && i < 6; ++i) text += std::format(" H {:x}-{:x} o {:x}-{:x}", theirs[i].first, theirs[i].second, ours[i].first, ours[i].second);
        cause("same pairs, another order", text);
        return;
    }
    same_set = false;
    std::vector<std::pair<addr, addr>> only_theirs, only_ours;
    std::ranges::set_difference(t, o, std::back_inserter(only_theirs));
    std::ranges::set_difference(o, t, std::back_inserter(only_ours));
    const auto text = [&] {
        std::string s = std::format("{}: Havok {} ours {}", kCallNames[call], t.size(), o.size());
        for (const auto& [x, y] : only_theirs) if (s.size() < 300) s += std::format(" onlyH {:x}-{:x}", x, y);
        for (const auto& [x, y] : only_ours) if (s.size() < 300) s += std::format(" onlyO {:x}-{:x}", x, y);
        return s;
    };
    if (!only_theirs.empty()) g_causes["pairs only Havok names"] += only_theirs.size();
    if (!only_ours.empty()) g_causes["pairs only ours name"] += only_ours.size();
    cause("call with other pairs", text());
}
void finish_call(Call call, size_t boxes, bool same_set, bool same_order) {
    Tally& t = g_tally[call];
    ++t.calls, t.boxes += boxes;
    if (!same_set) ++t.differ;
    else if (!same_order) ++t.order;
    else ++t.equal;
}

// ---- what the world does with the pairs
// 0x774680: what both lists name is taken out of both, before the world tells anybody.
void cancel(std::vector<Pair>& begin, std::vector<Pair>& end) {
    const auto same = [](const Pair& a, const Pair& b) { return (a.first == b.first && a.second == b.second) || (a.first == b.second && a.second == b.first); };
    const auto swap_out = [](std::vector<Pair>& v, size_t i) { v[i] = v.back(), v.pop_back(); };
    if (std::min(begin.size(), end.size()) < 32) {
        for (size_t i = 0; i < end.size(); ++i) {
            const auto found = std::ranges::find_if(begin, [&](const Pair& p) { return same(p, end[i]); });
            if (found == begin.end()) continue;
            swap_out(begin, size_t(found - begin.begin()));
            swap_out(end, i--);
        }
        return;
    }
    const auto key = [](const Pair& p) { return uint64_t(std::min(p.first, p.second)) << 32 | std::max(p.first, p.second); };
    struct Seen { size_t at; uint32_t times; };
    std::unordered_map<uint64_t, Seen> seen;
    std::vector<bool> gone(begin.size());
    for (size_t i = 0; i < begin.size(); ++i) {
        const auto [entry, is_new] = seen.try_emplace(key(begin[i]), Seen{i, 1});
        if (!is_new) ++entry->second.times, gone[i] = true;
    }
    for (size_t i = 0; i < end.size(); ++i) {
        const auto found = seen.find(key(end[i]));
        if (found == seen.end()) continue;
        if (found->second.times < 2) gone[found->second.at] = true, seen.erase(found);
        else --found->second.times;
        swap_out(end, i--);
    }
    size_t kept = 0;
    for (size_t i = 0; i < begin.size(); ++i)
        if (!gone[i]) begin[kept++] = begin[i];
    begin.resize(kept);
}
void tell(Beside& b, const std::vector<HavokPair>& pairs, Change change) {
    for (const HavokPair& p : pairs) {
        if (kind_of(p.first) == kPhantomKind) b.events.push_back({p.first, p.second, change});
        if (kind_of(p.second) == kPhantomKind) b.events.push_back({p.second, p.first, change});
    }
}

// ---- the lists of the phantoms
// Where a phantom keeps its list, by its function that takes somebody out: simple shape phantoms, caching ones, box phantoms.
bool list_of(addr handle, std::vector<addr>& out) {
    const addr phantom = collidable(handle) - 0x14;
    const addr remove = ref<addr>(ref<addr>(phantom) + 0x20);
    const uint32_t at = remove == 0x6fa1c0 || remove == 0x6fdc90 ? 0x120 : remove == 0x6fb410 ? 0x90 : 0;
    if (!at) return false;
    const uint32_t stride = remove == 0x6fdc90 ? 8 : 4;
    const List list = ref<List>(phantom + at);
    out.clear();
    for (int32_t i = 0; i < list.count; ++i) out.push_back(ref<addr>(list.items + stride * uint32_t(i) + stride - 4) + 0x14);
    return true;
}
bool filter_lets(addr a, addr b) {
    const addr world = ref<addr>(kWorld);
    const addr filter = world ? ref<addr>(world + 0x78) : 0;
    if (!filter) return true;
    const port::Temporary<uint32_t> answer;
    const addr said = port::virtual_call<addr>(guest::ptr(filter + 8), 0, &*answer, a, b);
    return ref<uint8_t>(said) != 0;
}
void drop_from(std::vector<addr>& list, addr handle) {
    const auto found = std::ranges::find(list, handle);
    if (found != list.end()) *found = list.back(), list.pop_back();
}
void compare_list(addr phantom, std::vector<addr>& ours, const std::vector<addr>& theirs) {
    ++g_lists.checks, g_lists.entries += theirs.size();
    if (ours == theirs) {
        ++g_lists.equal;
        return;
    }
    std::vector<addr> o = ours, t = theirs;
    std::ranges::sort(o), std::ranges::sort(t);
    const auto text = [&] {
        std::string s = std::format("phantom {:x} (table {:x}) ours", collidable(phantom) - 0x14, ref<addr>(collidable(phantom) - 0x14));
        for (const addr h : ours) if (s.size() < 200) s += std::format(" {:x}", h);
        s += " Havok";
        for (const addr h : theirs) if (s.size() < 400) s += std::format(" {:x}", h);
        return s;
    };
    if (o == t) ++g_lists.order, cause("list in another order", text());
    else ++g_lists.differ, cause(std::ranges::includes(o, t) ? "list of Havok lacks one" : "list of Havok has one that our pairs did not give", text());
    ours = theirs;                                         // one difference is counted once
}
// The pairs of the call before have been told by now. Which of those that begin a phantom takes is its own rule (the class, its listeners).
void compare_lists(Beside& b) {
    std::unordered_map<addr, std::vector<addr>> theirs;
    std::vector<addr> touched;
    for (const Event& e : b.events) {
        if (!b.id_of.contains(e.phantom)) continue;        // taken out in that call
        auto [entry, is_new] = theirs.try_emplace(e.phantom);
        if (is_new) {
            if (!list_of(e.phantom, entry->second)) {
                cause("phantom without a list", std::format("table {:x}", ref<addr>(collidable(e.phantom) - 0x14)));
                theirs.erase(entry);
                continue;
            }
            touched.push_back(e.phantom);
        }
        std::vector<addr>& list = b.lists[e.phantom];
        const std::vector<addr>& h = entry->second;
        const bool has = std::ranges::contains(h, e.other), had = std::ranges::contains(list, e.other);
        if (e.change == Change::Ends || (e.change == Change::Asked && !has)) drop_from(list, e.other);
        else if (has && !had) list.push_back(e.other);
        else if (!has && e.change == Change::Begins) {
            const addr mine = collidable(e.phantom), other = collidable(e.other);
            cause(!filter_lets(mine, other) ? "pair kept out of a list: the filter" : !shape_of(other) ? "pair kept out of a list: no shape"
                : "pair kept out of a list: the class or a listener");
        }
    }
    b.events.clear();
    for (const addr phantom : touched) compare_list(phantom, b.lists[phantom], theirs[phantom]);
}
// Now and then every phantom, so that a list that changed without a pair is noticed.
void compare_all_lists(Beside& b) {
    std::vector<addr> theirs;
    for (const auto& [handle, id] : b.id_of)
        if (kind_of(handle) == kPhantomKind && list_of(handle, theirs)) compare_list(handle, b.lists[handle], theirs);
}

// ---- memory: the object and its arrays of nodes and ends (hkArray: items, count, room)
void measure(addr havok, const Beside& b) {
    const auto room = [&](uint32_t at) { return uint64_t(ref<uint32_t>(havok + at) & 0x3fffffff); };
    g_havok_bytes = std::max(g_havok_bytes, 0x80 + 16 * room(0x48) + 4 * (room(0x54) + room(0x60) + room(0x6c)));
    g_our_bytes = std::max<uint64_t>(g_our_bytes, b.ours->memory() + sizeof(addr) * b.handle_of.capacity());
}

// ---- the calls
Beside* beside(addr havok) {
    const auto found = g_beside.find(havok);
    if (found == g_beside.end()) {
        cause("call to a broad phase that was not seen being made");
        return nullptr;
    }
    Beside& b = *found->second;
    compare_lists(b);
    if (++b.calls % 500 == 0) compare_all_lists(b), measure(havok, b);
    return &b;
}
void made(guest::Call& c) {                                // hk3AxisSweep(least, most, markers)
    const addr havok = c.r.ecx, least = c.args[0], most = c.args[1];
    port::run_original(c);
    ++g_worlds;
    auto b = std::make_unique<Beside>();
    const BoxGrid grid = BoxGrid::around({vec(least), vec(most)});
    compare_grid(havok, grid);
    if (ref<uint32_t>(havok + 0x70) != 0) cause("broad phase with markers", "their order was not looked into");
    b->ours = std::make_unique<BroadPhase>(grid);
    g_beside[havok] = std::move(b);
}
void destroyed(guest::Call& c) {
    const addr havok = c.r.ecx;
    if (Beside* const b = beside(havok)) compare_all_lists(*b), measure(havok, *b);
    g_beside.erase(havok);
    port::run_original(c);
}
void add_one(guest::Call& c) {                             // addObject(handle, box, pairs)
    const addr havok = c.r.ecx, handle = c.args[0], pairs = c.args[2];
    const Box at = box(ref<HavokBox>(c.args[1]));
    Beside* const b = beside(havok);
    const int32_t before = ref<Array>(pairs).size;
    timed(g_time[kAdd].havok, [&] { port::run_original(c); });
    if (!b) return;
    std::vector<Pair> begin;
    Id id = BroadPhase::kNone;
    timed(g_time[kAdd].ours, [&] { id = b->ours->add(at, begin); });
    b->know(handle, id);
    const auto ours = b->handles(begin);
    bool same_set = true, same_order = true;
    compare_pairs(kAdd, pairs_since(pairs, before), ours, same_set, same_order);
    finish_call(kAdd, 1, same_set, same_order);
    compare_cell(havok, *b, handle);
    tell(*b, ours, Change::Begins);
}
void add_many(guest::Call& c) {                            // addObjectBatch(handles, boxes, pairs)
    const addr havok = c.r.ecx, pairs = c.args[2];
    const Array list = ref<Array>(c.args[0]), boxes = ref<Array>(c.args[1]);
    std::vector<addr> handles;
    std::vector<Box> at;
    for (int32_t i = 0; i < list.size && boxes.size > 0; ++i) {
        handles.push_back(ref<addr>(list.data + 4 * uint32_t(i)));
        at.push_back(box(ref<HavokBox>(boxes.data + 32 * uint32_t(i))));
    }
    Beside* const b = beside(havok);
    const int32_t before = ref<Array>(pairs).size;
    timed(g_time[kAddMany].havok, [&] { port::run_original(c); });
    if (!b) return;
    std::vector<Pair> begin;
    std::vector<Id> ids(handles.size());
    timed(g_time[kAddMany].ours, [&] { b->ours->add(at, ids, begin); });
    for (size_t i = 0; i < ids.size(); ++i) b->know(handles[i], ids[i]);
    const auto ours = b->handles(begin);
    bool same_set = true, same_order = true;
    compare_pairs(kAddMany, pairs_since(pairs, before), ours, same_set, same_order);
    finish_call(kAddMany, handles.size(), same_set, same_order);
    for (const addr h : handles) compare_cell(havok, *b, h);
    tell(*b, ours, Change::Begins);
}
void forget(Beside& b, addr handle) {
    b.id_of.erase(handle);
    b.lists.erase(handle);
}
void remove_one(guest::Call& c) {                          // removeObject(handle, pairs)
    const addr havok = c.r.ecx, handle = c.args[0], pairs = c.args[1];
    Beside* const b = beside(havok);
    const int32_t before = ref<Array>(pairs).size;
    timed(g_time[kRemove].havok, [&] { port::run_original(c); });
    if (!b) return;
    const Id id = b->id(handle);
    if (id == BroadPhase::kNone) return cause("a box is taken out that never was put in");
    std::vector<Pair> end;
    timed(g_time[kRemove].ours, [&] { b->ours->remove(id, end); });
    const auto ours = b->handles(end);
    bool same_set = true, same_order = true;
    compare_pairs(kRemove, pairs_since(pairs, before), ours, same_set, same_order);
    finish_call(kRemove, 1, same_set, same_order);
    tell(*b, ours, Change::Ends);
    forget(*b, handle);
}
void remove_many(guest::Call& c) {                         // removeObjectBatch(handles, pairs)
    const addr havok = c.r.ecx, pairs = c.args[1];
    const Array list = ref<Array>(c.args[0]);
    std::vector<addr> handles;
    for (int32_t i = 0; i < list.size; ++i) handles.push_back(ref<addr>(list.data + 4 * uint32_t(i)));
    Beside* const b = beside(havok);
    const int32_t before = ref<Array>(pairs).size;
    timed(g_time[kRemoveMany].havok, [&] { port::run_original(c); });
    if (!b) return;
    std::vector<Id> ids;
    for (const addr h : handles)
        if (const Id id = b->id(h); id != BroadPhase::kNone) ids.push_back(id);
    if (ids.size() != handles.size()) cause("a box is taken out that never was put in");
    std::vector<Pair> end;
    timed(g_time[kRemoveMany].ours, [&] { b->ours->remove(ids, end); });
    const auto ours = b->handles(end);
    bool same_set = true, same_order = true;
    compare_pairs(kRemoveMany, pairs_since(pairs, before), ours, same_set, same_order);
    finish_call(kRemoveMany, handles.size(), same_set, same_order);
    tell(*b, ours, Change::Ends);
    for (const addr h : handles) forget(*b, h);
}
void move(guest::Call& c) {                                // updateAabbs(handles, boxes, count, begin, end)
    const addr havok = c.r.ecx, list = c.args[0], boxes = c.args[1], begin_pairs = c.args[3], end_pairs = c.args[4];
    const auto count = int32_t(c.args[2]);
    std::vector<addr> handles;
    std::vector<Box> at;
    for (int32_t i = 0; i < count; ++i) {
        handles.push_back(ref<addr>(list + 4 * uint32_t(i)));
        at.push_back(box(ref<HavokBox>(boxes + 32 * uint32_t(i))));
    }
    Beside* const b = beside(havok);
    const int32_t begins = ref<Array>(begin_pairs).size, ends = ref<Array>(end_pairs).size;
    timed(g_time[kMove].havok, [&] { port::run_original(c); });
    if (!b) return;
    std::vector<Id> ids;
    std::vector<Box> known;
    for (size_t i = 0; i < handles.size(); ++i)
        if (const Id id = b->id(handles[i]); id != BroadPhase::kNone) ids.push_back(id), known.push_back(at[i]);
    if (ids.size() != handles.size()) cause("a box moves that never was put in");
    std::vector<Pair> begin, end;
    timed(g_time[kMove].ours, [&] { b->ours->move(ids, known, begin, end); });
    bool same_set = true, same_order = true;
    compare_pairs(kMove, pairs_since(begin_pairs, begins), b->handles(begin), same_set, same_order);
    compare_pairs(kMove, pairs_since(end_pairs, ends), b->handles(end), same_set, same_order);
    finish_call(kMove, handles.size(), same_set, same_order);
    for (const addr h : handles) compare_cell(havok, *b, h);
    cancel(begin, end);
    tell(*b, b->handles(end), Change::Ends);
    tell(*b, b->handles(begin), Change::Begins);
}
void what_touches(guest::Call& c) {                        // querySingleAabb(box, pairs)
    const addr havok = c.r.ecx, pairs = c.args[1];
    const Box at = box(ref<HavokBox>(c.args[0]));
    Beside* const b = beside(havok);
    const int32_t before = ref<Array>(pairs).size;
    timed(g_time[kQuery].havok, [&] { port::run_original(c); });
    if (!b) return;
    std::vector<Id> found;
    timed(g_time[kQuery].ours, [&] { b->ours->overlaps(at, found); });
    std::vector<HavokPair> ours;
    for (const Id id : found) ours.push_back({kNoHandle, b->handle_of[id]});
    bool same_set = true, same_order = true;
    compare_pairs(kQuery, pairs_since(pairs, before), ours, same_set, same_order);
    finish_call(kQuery, 1, same_set, same_order);
}
void ask_again(guest::Call& c) {                           // reQuerySingleObject(handle, pairs)
    const addr havok = c.r.ecx, handle = c.args[0], pairs = c.args[1];
    Beside* const b = beside(havok);
    const int32_t before = ref<Array>(pairs).size;
    timed(g_time[kAskAgain].havok, [&] { port::run_original(c); });
    if (!b) return;
    const Id id = b->id(handle);
    if (id == BroadPhase::kNone) return cause("asked again about a box that never was put in");
    std::vector<Pair> found;
    timed(g_time[kAskAgain].ours, [&] { b->ours->overlaps(id, found); });
    const auto ours = b->handles(found);
    bool same_set = true, same_order = true;
    compare_pairs(kAskAgain, pairs_since(pairs, before), ours, same_set, same_order);
    finish_call(kAskAgain, 1, same_set, same_order);
    tell(*b, ours, Change::Asked);
}

// ---- the walks: rays and boxes on their way. A collector of our own stands between Havok's walk and the game's, and writes down whom the walk
// named and what the answer was. Ours then walks and gets the same answers, so both can be compared and nothing is asked twice.
struct Named { addr handle; float answer; };
struct Recording { addr collector; std::vector<Named>* named; uint64_t asking; };
Recording g_recording;
void note(guest::Call& c) {                                // addBroadPhaseHandle(handle, number of the ray)
    const addr handle = c.args[0];
    float answer = 0;
    const Recording mine = g_recording;                    // the collector may ask the world something itself
    uint64_t spent = 0;
    timed(spent, [&] { answer = port::virtual_call<float>(guest::ptr(mine.collector), 1, handle, c.args[1]); });
    g_recording = mine;
    g_recording.asking += spent;
    mine.named->push_back({handle, answer});
    port::detail::push_x87(answer);
}
addr recorder() {
    static const addr object = [] {
        const addr table[]{guest::make_thunk("havok::record_destroy", &note, 4), guest::make_thunk("havok::record", &note, 8)};
        const addr made = guest::alloc(4);
        ref<addr>(made) = guest::make_vtable(table);
        return made;
    }();
    return object;
}
// `ours` walks with a function that replays the answers. collector: the argument that names the game's collector.
template <class F> void walk(guest::Call& c, Call call, F&& ours) {
    const addr havok = c.r.ecx;
    Beside* const b = beside(havok);
    const addr real = c.args[1];
    std::vector<Named> theirs;
    const Recording outer = g_recording;
    g_recording = {real, &theirs, 0};
    c.args[1] = recorder();
    uint64_t whole = 0;
    timed(whole, [&] { port::run_original(c); });
    c.args[1] = real;
    g_time[call].havok += whole - std::min(whole, g_recording.asking);
    g_recording = outer;
    if (!b) return;
    std::vector<addr> met;
    float most = 1;
    const BroadPhase::Met replay = [&](Id id) {
        const size_t at = met.size();
        met.push_back(b->handle_of[id]);
        if (at < theirs.size()) most = theirs[at].answer;
        return most;
    };
    timed(g_time[call].ours, [&] { ours(*b->ours, replay); });
    Tally& t = g_tally[call];
    ++t.calls, ++t.boxes, t.pairs += theirs.size();
    if (std::ranges::equal(theirs, met, {}, &Named::handle)) ++t.equal;
    else {
        std::vector<addr> x, y = met;
        for (const Named& n : theirs) x.push_back(n.handle);
        std::string text = std::format("{}: Havok {} ours {}", kCallNames[call], x.size(), y.size());
        for (size_t i = 0; i < std::max(x.size(), y.size()) && i < 8; ++i) text += std::format(" H {:x} o {:x}", i < x.size() ? x[i] : 0, i < y.size() ? y[i] : 0);
        std::ranges::sort(x), std::ranges::sort(y);
        if (x == y) ++t.order, cause("a walk names the same in another order", text);
        else ++t.differ, cause("a walk names others", text);
    }
}
struct RayInput { float from[4]; int32_t rays; addr to; int32_t to_stride; addr cache; };
struct BoxWay { float from[4], to[4], half_size[4]; addr cache; };
Vec3 vec3(const float (&v)[4]) { return {v[0], v[1], v[2]}; }
void ray(guest::Call& c) {                                 // castRay(input, collectors, their stride)
    const RayInput in = ref<RayInput>(c.args[0]);
    if (in.rays != 1 || in.cache) cause("several rays at once, or lists of the caller's");
    const Vec3 to = vec(in.to);
    walk(c, kRay, [&](const BroadPhase& phase, const BroadPhase::Met& met) { phase.ray(vec3(in.from), to, met); });
}
void box_on_its_way(guest::Call& c) {                      // castAabb(input, collector)
    const BoxWay in = ref<BoxWay>(c.args[0]);
    if (in.cache) cause("a box on its way with lists of the caller's");
    walk(c, kCast, [&](const BroadPhase& phase, const BroadPhase::Met& met) { phase.cast(vec3(in.from), vec3(in.to), vec3(in.half_size), met); });
}

constexpr port::Binding method(addr at, const char* name, guest::Handler run, uint8_t arguments) {
    return {"xmen", at, name, run, port::Convention::Thiscall, port::Result::None, arguments, port::At::None, false};
}
constexpr port::Binding value(addr at, const char* name, guest::Handler run, uint8_t arguments) {
    return {"xmen", at, name, run, port::Convention::Thiscall, port::Result::Dword, arguments, port::At::Eax, false};
}
constexpr port::Binding kTable[] = {
    value(0x759f70, "havok::boxes_made", &made, 3),
    value(0x75c230, "havok::boxes_destroyed", &destroyed, 1),
    method(0x7572f0, "havok::box_added", &add_one, 3),
    method(0x75b780, "havok::boxes_added", &add_many, 3),
    method(0x757870, "havok::box_removed", &remove_one, 2),
    method(0x75bf20, "havok::boxes_removed", &remove_many, 2),
    method(0x7563f0, "havok::boxes_moved", &move, 5),
    method(0x757cc0, "havok::box_asked", &what_touches, 2),
    method(0x757180, "havok::box_asked_again", &ask_again, 2),
    method(0x7584f0, "havok::box_ray", &ray, 3),
    method(0x759020, "havok::box_way", &box_on_its_way, 2),
};
} // namespace

std::span<const port::Binding> box_bindings() { return kTable; }
void count_step() { ++g_steps; }

void report_boxes(std::ostream& out) {
    for (auto& [havok, b] : g_beside) compare_lists(*b), compare_all_lists(*b);
    out << std::format("broad phase: {} made, at most {} boxes in one\n", g_worlds, g_most_boxes);
    for (uint32_t i = 0; i < kCalls; ++i) {
        const Tally& t = g_tally[i];
        out << std::format("{}: {} calls, {} boxes, {} pairs | equal {}, same pairs in another order {}, other pairs {}\n", kCallNames[i], t.calls, t.boxes, t.pairs, t.equal, t.order, t.differ);
    }
    out << std::format("grids: {} compared, {} differ\nboxes on the grid: {} compared, {} differ\n", g_grids, g_grids_differ, g_cells, g_cells_differ);
    for (uint32_t i = 0; i < kCalls; ++i) out << std::format("nanoseconds of {}: Havok {} ours {}\n", kCallNames[i], g_time[i].havok, g_time[i].ours);
    out << std::format("steps of the world: {}\nmost bytes held by one: Havok {} ours {}\n", g_steps, g_havok_bytes, g_our_bytes);
    out << std::format("lists of phantoms: {} compared, {} entries | equal {}, same entries in another order {}, other entries {}\n", g_lists.checks, g_lists.entries, g_lists.equal, g_lists.order, g_lists.differ);
    for (const auto& [what, count] : g_causes) out << std::format("cause: {}: {}\n", what, count);
    for (const std::string& e : g_examples) out << "  " << e << "\n";
}
} // namespace xmn::havok
