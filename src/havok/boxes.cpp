#include "havok/boxes.h"
#include "havok/objects.h"
#include "physics/broad_phase.h"
#include <algorithm>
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

enum Call { kAdd, kAddMany, kRemove, kRemoveMany, kMove, kQuery, kAskAgain, kCalls };
constexpr const char* kCallNames[kCalls]{"add one", "add many", "remove one", "remove many", "move", "what touches this box", "ask again"};
struct Tally { uint64_t calls = 0, boxes = 0, pairs = 0, equal = 0, order = 0, differ = 0; };
struct Lists { uint64_t checks = 0, equal = 0, order = 0, differ = 0, entries = 0; };

Tally g_tally[kCalls];
Lists g_lists;
std::map<std::string, uint64_t> g_causes;
std::vector<std::string> g_examples;
uint64_t g_grids = 0, g_grids_differ = 0, g_cells = 0, g_cells_differ = 0, g_worlds = 0, g_most_boxes = 0;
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

// ---- the calls
Beside* beside(addr havok) {
    const auto found = g_beside.find(havok);
    if (found == g_beside.end()) {
        cause("call to a broad phase that was not seen being made");
        return nullptr;
    }
    Beside& b = *found->second;
    compare_lists(b);
    if (++b.calls % 500 == 0) compare_all_lists(b);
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
    if (Beside* const b = beside(havok)) compare_all_lists(*b);
    g_beside.erase(havok);
    port::run_original(c);
}
void add_one(guest::Call& c) {                             // addObject(handle, box, pairs)
    const addr havok = c.r.ecx, handle = c.args[0], pairs = c.args[2];
    const Box at = box(ref<HavokBox>(c.args[1]));
    Beside* const b = beside(havok);
    const int32_t before = ref<Array>(pairs).size;
    port::run_original(c);
    if (!b) return;
    std::vector<Pair> begin;
    b->know(handle, b->ours->add(at, begin));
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
    port::run_original(c);
    if (!b) return;
    std::vector<Pair> begin;
    std::vector<Id> ids(handles.size());
    b->ours->add(at, ids, begin);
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
    port::run_original(c);
    if (!b) return;
    const Id id = b->id(handle);
    if (id == BroadPhase::kNone) return cause("a box is taken out that never was put in");
    std::vector<Pair> end;
    b->ours->remove(id, end);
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
    port::run_original(c);
    if (!b) return;
    std::vector<Id> ids;
    for (const addr h : handles)
        if (const Id id = b->id(h); id != BroadPhase::kNone) ids.push_back(id);
    if (ids.size() != handles.size()) cause("a box is taken out that never was put in");
    std::vector<Pair> end;
    b->ours->remove(ids, end);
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
    port::run_original(c);
    if (!b) return;
    std::vector<Id> ids;
    std::vector<Box> known;
    for (size_t i = 0; i < handles.size(); ++i)
        if (const Id id = b->id(handles[i]); id != BroadPhase::kNone) ids.push_back(id), known.push_back(at[i]);
    if (ids.size() != handles.size()) cause("a box moves that never was put in");
    std::vector<Pair> begin, end;
    b->ours->move(ids, known, begin, end);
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
    port::run_original(c);
    if (!b) return;
    std::vector<Id> found;
    b->ours->overlaps(at, found);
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
    port::run_original(c);
    if (!b) return;
    const Id id = b->id(handle);
    if (id == BroadPhase::kNone) return cause("asked again about a box that never was put in");
    std::vector<Pair> found;
    b->ours->overlaps(id, found);
    const auto ours = b->handles(found);
    bool same_set = true, same_order = true;
    compare_pairs(kAskAgain, pairs_since(pairs, before), ours, same_set, same_order);
    finish_call(kAskAgain, 1, same_set, same_order);
    tell(*b, ours, Change::Asked);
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
};
} // namespace

std::span<const port::Binding> box_bindings() { return kTable; }

void report_boxes(std::ostream& out) {
    for (auto& [havok, b] : g_beside) compare_lists(*b), compare_all_lists(*b);
    out << std::format("broad phase: {} made, at most {} boxes in one\n", g_worlds, g_most_boxes);
    for (uint32_t i = 0; i < kCalls; ++i) {
        const Tally& t = g_tally[i];
        out << std::format("{}: {} calls, {} boxes, {} pairs | equal {}, same pairs in another order {}, other pairs {}\n", kCallNames[i], t.calls, t.boxes, t.pairs, t.equal, t.order, t.differ);
    }
    out << std::format("grids: {} compared, {} differ\nboxes on the grid: {} compared, {} differ\n", g_grids, g_grids_differ, g_cells, g_cells_differ);
    out << std::format("lists of phantoms: {} compared, {} entries | equal {}, same entries in another order {}, other entries {}\n", g_lists.checks, g_lists.entries, g_lists.equal, g_lists.order, g_lists.differ);
    for (const auto& [what, count] : g_causes) out << std::format("cause: {}: {}\n", what, count);
    for (const std::string& e : g_examples) out << "  " << e << "\n";
}
} // namespace xmn::havok
