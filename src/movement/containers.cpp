#include "movement/containers.h"
#include "movement/original.h"
#include <cstring>

namespace xmn::movement {
namespace {
constexpr uint32_t kArrays = 0x14;                 // kind of memory
constexpr int32_t kFirstRoom = 16;
void move_items(void* array, int32_t most, uint32_t bytes) {
    auto& a = *static_cast<Array<uint8_t>*>(array);
    void* const now = take_block(uint32_t(most) * bytes, kArrays);
    std::memcpy(now, a.data.get(), uint32_t(a.count) * bytes);
    if (!(a.room & a.kBorrowed)) free_block(a.data.get(), uint32_t(a.most()) * bytes, kArrays);
    a.data = {guest::to_guest(now)};
    a.room = (a.room & 0x40000000) | uint32_t(most);
}
uint32_t number_of(const char* name) {
    uint32_t n = 0;
    while (*name) n = n * 31 + uint32_t(int32_t(int8_t(*name++)));
    return n & 0x7fffffff;
}
uint32_t number_of(addr object) { return (object >> 4) * 0x9e3779b1; }

// Entry i goes away. Entries behind it that are not at the place where their search begins may have to move up, or they would no longer
// be found. home(k): where the search for entry k begins.
template <class Free, class Home, class Move> void close_gap(uint32_t i, uint32_t mask, Free is_free, Home home, Move move) {
    uint32_t start = (i + mask) & mask;            // of this row of entries without a gap
    while (!is_free(start)) start = (start + mask) & mask;
    start = (start + 1) & mask;
    for (uint32_t k = (i + 1) & mask; !is_free(k); k = (k + 1) & mask) {
        const uint32_t h = home(k);
        if ((k >= start && h > i) || (k < i && (h > i || h <= k)) || (h > i && h < start)) continue;
        move(k, i);
        i = k;
    }
}
}
void grow_array(void* array, uint32_t bytes) {
    const int32_t count = static_cast<Array<uint8_t>*>(array)->count;
    move_items(array, count ? count * 2 : 1, bytes);
}
void reserve_array(void* array, int32_t most, uint32_t bytes) { move_items(array, most, bytes); }

// ---- by name -------------------------------------------------------------------------------------------------------------------------------
namespace {
void start(NameMap* m, int32_t room) {
    m->all = {guest::to_guest(take_block(uint32_t(room) * 12, kArrays))};
    std::memset(m->all.get(), 0xff, uint32_t(room) * 4);
    m->count = 0;
    m->mask = room - 1;
}
void start(ObjectMap* m, int32_t room) {
    m->all = {guest::to_guest(take_block(uint32_t(room) * 8, kArrays))};
    std::memset(m->all.get(), 0, uint32_t(room) * 4);
    m->count = 0;
    m->mask = room - 1;
}
// Where it is, or the free place where it would be.
uint32_t search(const NameMap& m, const char* name, uint32_t number) {
    const uint32_t* const all = m.all.get();
    uint32_t i = number & uint32_t(m.mask);
    for (; all[i] != m.kFree; i = (i + 1) & uint32_t(m.mask))
        if (all[i] == number && std::strcmp(name, guest::ptr<char>(all[uint32_t(m.mask) + 1 + i])) == 0) break;
    return i;
}
uint32_t search(const ObjectMap& m, addr object) {
    const addr* const all = m.all.get();
    uint32_t i = number_of(object) & uint32_t(m.mask);
    while (all[i] && all[i] != object) i = (i + 1) & uint32_t(m.mask);
    return i;
}
}
NameMap* NameMap::construct() {
    start(this, kFirstRoom);
    return this;
}
void NameMap::free() { free_block(all.get(), uint32_t(mask + 1) * 12, kArrays); }
void NameMap::set(const char* name, uint32_t value) {
    const uint32_t number = number_of(name);
    if (count * 2 > mask) resize(mask * 2 + 2);
    const uint32_t i = search(*this, name, number), room = uint32_t(mask) + 1;
    uint32_t* const to = all.get();
    if (to[i] == kFree) ++count;
    to[i] = number;
    to[room + i] = guest::to_guest(name);
    to[room * 2 + i] = value;
}
int32_t NameMap::find(const char* name) const {
    const uint32_t i = search(*this, name, number_of(name));
    return all.get()[i] == kFree ? mask + 1 : int32_t(i);
}
void NameMap::remove(int32_t gone) {
    uint32_t* const at = all.get();
    const uint32_t most = uint32_t(mask), room = most + 1;
    --count;
    at[gone] = kFree;
    close_gap(uint32_t(gone), most, [&](uint32_t i) { return at[i] == kFree; }, [&](uint32_t i) { return at[i] & most; }, [&](uint32_t from, uint32_t to) {
        for (const uint32_t part : {0u, room, room * 2}) at[part + to] = at[part + from];
        at[from] = kFree;
    });
}
int32_t NameMap::first() const {
    int32_t i = 0;
    while (i <= mask && all.get()[i] == kFree) ++i;
    return i;
}
void NameMap::resize(int32_t room) {
    const NameMap old = *this;
    start(this, room);
    const uint32_t* const from = old.all.get();
    const int32_t before = old.mask + 1;
    for (int32_t i = 0; i < before; ++i)
        if (from[i] != kFree) set(guest::ptr<char>(from[before + i]), from[before * 2 + i]);
    free_block(old.all.get(), uint32_t(before) * 12, kArrays);
}

// ---- by object -----------------------------------------------------------------------------------------------------------------------------
ObjectMap* ObjectMap::construct() {
    start(this, kFirstRoom);
    std::memset(all.get() + kFirstRoom, 0, kFirstRoom * 4);
    return this;
}
void ObjectMap::free() { free_block(all.get(), uint32_t(mask + 1) * 8, kArrays); }
void ObjectMap::set(addr object, uint32_t value) {
    if (count * 2 > mask) resize(mask * 2 + 2);
    const uint32_t i = search(*this, object);
    if (all.get()[i] != object) ++count;
    all.get()[i] = object;
    all.get()[uint32_t(mask) + 1 + i] = value;
}
int32_t ObjectMap::find(addr object) const {
    const uint32_t i = search(*this, object);
    return all.get()[i] ? int32_t(i) : mask + 1;
}
uint32_t ObjectMap::get(addr object, uint32_t* to) const {
    const int32_t i = find(object);
    if (i > mask) return 1;
    *to = value(i);
    return 0;
}
void ObjectMap::remove(int32_t gone) {
    addr* const at = all.get();
    const uint32_t most = uint32_t(mask), room = most + 1;
    --count;
    at[gone] = 0;
    close_gap(uint32_t(gone), most, [&](uint32_t i) { return at[i] == 0; }, [&](uint32_t i) { return number_of(at[i]) & most; }, [&](uint32_t from, uint32_t to) {
        at[to] = at[from];
        at[room + to] = at[room + from];
        at[from] = 0;
    });
}
int32_t ObjectMap::next(int32_t i) const {
    do ++i;
    while (i <= mask && all.get()[i] == 0);
    return i;
}
bool* ObjectMap::has(bool* result, int32_t i) const {
    *result = i <= mask;
    return result;
}
void ObjectMap::resize(int32_t room) {
    const ObjectMap old = *this;
    start(this, room);
    const uint32_t* const from = old.all.get();
    const int32_t before = old.mask + 1;
    for (int32_t i = 0; i < before; ++i)
        if (from[i]) set(from[i], from[before + i]);
    free_block(old.all.get(), uint32_t(before) * 8, kArrays);
}

void* take_block(uint32_t bytes, uint32_t kind) { return port::virtual_call<void*>(original::heap->get(), 4, bytes, kind); }
void free_block(void* block, uint32_t bytes, uint32_t kind) { port::virtual_call<void>(original::heap->get(), 5, block, bytes, kind); }
void* take_scratch(uint32_t bytes) {
    Memory* const m = original::heap->get();
    if (m->pile + bytes > m->pile_end) return port::virtual_call<void*>(m, 12, bytes);
    void* const block = guest::ptr(m->pile);
    m->pile += bytes;
    return block;
}
void return_scratch(void* block) {
    Memory* const m = original::heap->get();
    m->pile = guest::to_guest(block);
    if (m->pile_start == 0 || m->pile == m->pile_start) port::virtual_call<void>(m, 13, block);
}

// ---- memory --------------------------------------------------------------------------------------------------------------------------------
Memory* Memory::construct() {
    table = original::kMemoryTable;
    users = 1;
    pile = unknown_24 = pile_end = 0;
    pile_start = 0xffffffff;
    for (uint32_t& u : unknown_30) u = 0;
    unknown_10 = 0;
    unknown_14 = 0x7fffffff;
    return this;
}
void Memory::set_pile(addr start, uint32_t bytes) {
    pile_start = 0xffffffff;
    const uint32_t beside = start & 15;
    pile = beside ? start - beside + 16 : start;
    pile_end = pile - beside + bytes;              // right only for 0 and 8
}

// ---- layers --------------------------------------------------------------------------------------------------------------------------------
LayerFilter* LayerFilter::construct() {
    users = 1;
    table = original::kFilterTable;
    for (uint32_t i = 0; i < 4; ++i) tables[i] = original::kFilterRoles[i];
    for (uint32_t& t : touched) t = 0xffffffff;
    last_group = 0;
    return this;
}
bool* LayerFilter::touch(bool* result, uint32_t a, uint32_t b) const {
    constexpr uint32_t kPart = 0x1f << 5;
    if (const uint32_t group = a >> 16; group && group == b >> 16)
        *result = ((b >> 5 ^ a) & kPart) && ((a >> 5 ^ b) & kPart); // both of one ragdoll: not with the part that it ignores
    else *result = touched[a & 31] >> (b & 31) & 1;
    return result;
}
void LayerFilter::allow(uint32_t layers, uint32_t others) {
    for (uint32_t i = 0; i < 32; ++i) {
        if (layers >> i & 1) touched[i] |= others;
        if (others >> i & 1) touched[i] |= layers;
    }
}
void LayerFilter::forbid(uint32_t layers, uint32_t others) {
    for (uint32_t i = 0; i < 32; ++i) {
        if (layers >> i & 1) touched[i] &= ~others;
        if (others >> i & 1) touched[i] &= ~layers;
    }
}
struct ShapeRay { uint8_t unknown_00[0x20]; uint32_t filter; };
bool* ray_touches(void* role, bool* result, const ShapeRay* ray, void* parts, uint32_t part) {
    const uint32_t filter = port::virtual_call<uint32_t>(parts, 11, part);
    return guest::ptr<LayerFilter>(guest::to_guest(role) - 0x10)->touch(result, ray->filter, filter);
}
} // namespace xmn::movement
