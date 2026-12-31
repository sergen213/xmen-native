// Making shapes and their end, the tables of our classes, points and children. Bounds: shape_bounds.cpp, Jolt: shape_jolt.cpp.
#include "bodies/shape.h"
#include "core/log.h"
#include "port/port.h"
#include "zge/physics_memory.h"
#include "zge/physics_original.h"
#include "zge/rotations.h"
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace xmn::bodies {
using guest::ref;
using zge::x87;
namespace {
// The classes: the original's table, the game's mirrored one (0: there is none) and what slot 2 of them answers.
struct Class { addr table, mirrored_table; uint32_t type; const char* name; };
constexpr Class kClasses[kKinds] = {
    {0x7f0fc4, 0x7fe7b4, 4, "sphere"},       {0x7f1194, 0x7fe77c, 7, "box"},              {0x7f1230, 0x7fe744, 8, "capsule"},
    {0x7f13d8, 0x7fe70c, 5, "cylinder"},     {0x7f0ef8, 0x7fe6d4, 9, "convex points"},   {0x7f130c, 0x7fe69c, 14, "shifted"},
    {0x7f129c, 0x7fe664, 15, "placed"},      {0x7f1034, 0, 25, "transform"},              {0x7f1480, 0x800348, 12, "list"},
    {0x7f14dc, 0x800310, 16, "mesh"},        {0x7f1594, 0x80037c, 24, "tree"},            {0x7f1368, 0x7fe7ec, 6, "triangle"},
    {0x7b9c30, 0, 22, "trigger"},
};
constexpr uint32_t kSlots = 13, kShapeMemory = 0x24, kArrayMemory = 0x14;

Heap g_heap{[](uint32_t bytes, uint32_t kind) { return guest::to_guest(zge::take_block(bytes, kind)); },
            [](addr block, uint32_t bytes, uint32_t kind) { zge::free_block(guest::ptr(block), bytes, kind); }};

// ---- arrays as the original keeps them -------------------------------------------------------------------------------------------------
template <class T> void set_room(zge::PhysicsArray<T>& a, int32_t most) {
    if (int32_t(a.size()) >= most) return;
    most = std::max(most, 2 * int32_t(a.size()));
    const addr block = g_heap.take(uint32_t(most) * sizeof(T), kArrayMemory);
    if (a.count) std::memcpy(guest::ptr(block), a.items.get(), uint32_t(a.count) * sizeof(T));
    if (!(a.room & a.kForeign)) g_heap.give(a.items.value, a.size() * sizeof(T), kArrayMemory);
    a.items = {block};
    a.room = (a.room & 0x40000000) | uint32_t(most);
}
template <class T> void release(zge::PhysicsArray<T>& a) {
    if (!(a.room & a.kForeign)) g_heap.give(a.items.value, a.size() * sizeof(T), kArrayMemory);
}
template <class T> void empty_array(zge::PhysicsArray<T>& a) { a = {{}, 0, zge::PhysicsArray<T>::kForeign}; }

template <class T> T& as(Shape* s) { return *static_cast<T*>(s); }
template <class T> const T& as(const Shape* s) { return *static_cast<const T*>(s); }
template <class T> T& start(addr memory, Kind kind) {
    T& s = *guest::ptr<T>(memory);
    s.users = 1;
    s.data = 0;
    s.table = table_of(kind);
    return s;
}
void take_child(guest::Ptr<Shape>& to, Shape* child) {
    to = {guest::to_guest(child)};
    add_user(child);
}

// ---- tables ----------------------------------------------------------------------------------------------------------------------------
struct Tables {
    addr ours[kKinds] = {};
    struct Derived { addr game, table; };
    std::vector<Derived> derived;
    std::mutex lock;
};
Tables& tables() {
    static Tables t;
    return t;
}
[[noreturn]] void unknown_slot(guest::Call& c) {
    log::error(log::Cat::App, "{} of a shape was called, which nobody was known to call", c.name);
    std::abort();
}
Shape* self(const guest::Call& c) { return guest::ptr<Shape>(c.r.ecx); }
void slot_destroy(guest::Call& c) {
    destroy(self(c), c.args[0] & 1);
    c.r.eax = c.r.ecx;
}
void slot_type(guest::Call& c) { c.r.eax = type_of(kind_of(self(c))); }
void slot_bounds(guest::Call& c) { bounds(self(c), guest::ptr<Matrix>(c.args[0]), std::bit_cast<float>(c.args[1]), guest::ptr<Box>(c.args[2])); }
struct RayInput { Vector from, to; uint32_t filter; addr shape_filter; };
struct RayOutput { Vector normal; uint32_t key; float fraction; };
void slot_cast(guest::Call& c) {
    const auto& ray = *guest::ptr<RayInput>(c.args[1]);
    auto& out = *guest::ptr<RayOutput>(c.args[2]);
    const auto hit = cast_ray(self(c), ray.from, ray.to);
    const bool nearer = hit && hit->fraction < out.fraction;
    if (nearer) out = {hit->normal, hit->part == physics::kNoPart ? ~0u : hit->part, hit->fraction};
    ref<uint8_t>(c.args[0]) = nearer;
    c.r.eax = c.args[0];
}
// castRayWithCollector: (ray, body, collector). A shape without parts casts by its own castRay, which a mirrored class turns round, and the
// collector hears of it with the body's number (0x6d6110). A list, mesh or tree lets every part that the ray may meet cast and tell, each with a body
// of its own below the one asked (0x6dc9b0 and the like); the collector's early out says how near a part has to be.
struct RayBody { addr shape; uint32_t key; addr transform, parent; };
void cast_parts(guest::Call& c, Shape* s) {
    const addr ray = c.args[0], body = c.args[1], collector = c.args[2];
    const Kind kind = kind_of(s);
    Shape* const parts = kind == Kind::Tree ? as<TreeShape>(s).inner.get() : s;
    const port::Temporary<std::array<uint32_t, 256>> room;
    const port::Temporary<zge::PhysicsArray<uint32_t>> keys;
    *keys = {{guest::to_guest(&*room)}, 0, 0x80000000u | 256};
    if (kind == Kind::Tree) {                              // those whose box meets the box of the way
        const RayInput& way = *guest::ptr<RayInput>(ray);
        const float grow = margin(parts);
        const zge::AlignedTemporary<Box> box;
        for (int k = 0; k < 3; ++k) {
            const float a = (&way.from.x)[k], b = (&way.to.x)[k];
            (&box->low.x)[k] = std::min(a, b) - grow, (&box->high.x)[k] = std::max(a, b) + grow;
        }
        keys_in(s, &*box, &*keys);
    } else
        for (uint32_t key = first_key(parts); key != kNoKey; key = next_key(parts, key)) {
            if (keys->count == int32_t(keys->size())) set_room(*keys, 2 * keys->count);
            (*keys)[keys->count++] = key;
        }
    const zge::AlignedTemporary<std::array<uint8_t, sizeof(TriangleShape)>> buffer;
    const port::Temporary<RayBody> piece;
    for (int32_t i = 0; i < keys->count; ++i) {
        const uint32_t key = (*keys)[i];
        const addr part = port::virtual_call<addr>(parts, 10, key, guest::to_guest(&*buffer)); // a mirrored class turns its parts
        if (!part) continue;
        *piece = {part, key, guest::ref<RayBody>(body).transform, body};
        port::virtual_call<void>(guest::ptr(part), 6, ray, guest::to_guest(&*piece), collector);
    }
    release(*keys);
}
void slot_cast_collect(guest::Call& c) {
    Shape* const s = self(c);
    const Kind kind = kind_of(s);
    if (kind == Kind::Trigger) return;                     // nothing hits it
    if (kind == Kind::List || kind == Kind::Mesh || kind == Kind::Tree) return cast_parts(c, s);
    const addr ray = c.args[0], body = c.args[1], collector = c.args[2];
    const zge::AlignedTemporary<RayOutput> out;            // the game's collectors copy the normal with SSE
    *out = {{}, ~0u, ref<float>(collector + 4)};
    const port::Temporary<uint8_t> hit;
    port::virtual_call<void>(s, 5, &*hit, guest::ptr(ray), &*out);
    if (!*hit) return;
    if (const addr at = guest::ref<RayBody>(body).transform) {
        const Matrix& m = *guest::ptr<Matrix>(at);
        const Vector n = out->normal;
        out->normal = {m.row[0].x * n.x + m.row[1].x * n.y + m.row[2].x * n.z, m.row[0].y * n.x + m.row[1].y * n.y + m.row[2].y * n.z,
                       m.row[0].z * n.x + m.row[1].z * n.y + m.row[2].z * n.z, 0};
    }
    out->key = guest::ref<RayBody>(body).key;
    port::virtual_call<void>(guest::ptr(collector), 0, body, guest::to_guest(&*out));
}
// The collision filter word of a mesh's triangle (0x6dc1b0): of its material.
void slot_filter(guest::Call& c) {
    const auto& m = as<MeshShape>(self(c));
    const uint32_t key = c.args[0], shift = (32 - m.material_bits) & 31;
    const MeshPart& part = m.parts[int32_t(key >> shift)];
    const uint32_t triangle = 0xffffffffu >> (m.material_bits & 31) & key;
    const addr at = part.materials_indices + part.material_index_bytes * triangle;
    const uint32_t index = part.material_kind == 1 ? ref<uint8_t>(at) : ref<uint16_t>(at);
    c.r.eax = ref<uint32_t>(part.materials + part.material_bytes * index);
}
// The destructor proper, which a mirrored tree's deleting destructor calls (0x6dc760).
void slot_end(guest::Call& c) { destroy(self(c), false); }

void slot_count(guest::Call& c) {                          // containers: the children; convex points: one sphere for each
    const Shape* const s = self(c);
    if (kind_of(s) != Kind::Points) { c.r.eax = uint32_t(child_count(s)); return; }
    struct Spheres { uint32_t count; uint8_t use_buffer; };
    auto& to = *guest::ptr<Spheres>(c.args[0]);
    to.count = as<PointsShape>(s).count;
    to.use_buffer = 1;
}
void slot_first(guest::Call& c) { c.r.eax = first_key(self(c)); }
void slot_next(guest::Call& c) { c.r.eax = next_key(self(c), c.args[0]); }
void slot_query(guest::Call& c) { keys_in(self(c), guest::ptr<Box>(c.args[0]), guest::ptr<zge::PhysicsArray<uint32_t>>(c.args[1])); }
void slot_child(guest::Call& c) { c.r.eax = guest::to_guest(child(self(c), c.args[0], guest::ptr(c.args[1]))); }
void slot_add_part(guest::Call& c) { add_part(self(c), guest::ptr<MeshPart>(c.args[0])); }

addr make_table(Kind kind) {
    const bool container = kind == Kind::List || kind == Kind::Mesh, tree = kind == Kind::Tree;
    struct Slot { guest::Handler run; uint32_t arguments; };
    Slot slots[kSlots] = {};
    slots[0] = {&slot_destroy, 1};
    slots[2] = {&slot_type, 0};
    slots[3] = {&slot_bounds, 3};
    slots[5] = {&slot_cast, 3};
    slots[6] = {&slot_cast_collect, 3};
    if (kind == Kind::Points) slots[7] = {&slot_count, 1};
    if (container) slots[7] = {&slot_count, 0}, slots[8] = {&slot_first, 0}, slots[9] = {&slot_next, 1}, slots[10] = {&slot_child, 2};
    if (kind == Kind::Mesh) slots[11] = {&slot_filter, 1}, slots[12] = {&slot_add_part, 1};
    if (tree) slots[9] = {&slot_query, 2};
    std::array<addr, kSlots> methods;
    static std::vector<std::unique_ptr<std::string>> names; // the thunks keep them
    for (uint32_t i = 0; i < kSlots; ++i) {
        names.push_back(std::make_unique<std::string>("bodies::" + std::string(name_of(kind)) + " shape, slot " + std::to_string(i)));
        const Slot& s = slots[i];
        methods[i] = guest::make_thunk(names.back()->c_str(), s.run ? s.run : &unknown_slot, 4 * s.arguments);
    }
    return guest::make_vtable(methods);
}
bool game_table(addr table, Kind& kind, bool& turned) {
    for (uint32_t i = 0; i < kKinds; ++i) {
        if (table == kClasses[i].table) { kind = Kind(i), turned = false; return true; }
        if (table == kClasses[i].mirrored_table && table) { kind = Kind(i), turned = true; return true; }
    }
    return false;
}
void classify(const Shape* s, Kind& kind, bool& turned) {
    if (game_table(s->table, kind, turned)) return;
    Tables& t = tables();
    const std::lock_guard guard(t.lock);
    for (uint32_t i = 0; i < kKinds; ++i)
        if (s->table == t.ours[i] && s->table) { kind = Kind(i), turned = false; return; }
    for (const auto& d : t.derived)
        if (d.table == s->table) { game_table(d.game, kind, turned); return; }
    kind = Kind::Unknown, turned = false;
}
} // namespace

std::span<const OriginalSlot> original_slots() {
    static constexpr OriginalSlot kSlots[]{
        {0x6e8020, "bodies::delete_shape", &slot_destroy, 1},        {0x6d9ca0, "bodies::triangle_bounds", &slot_bounds, 3},
        {0x6dc680, "bodies::child_bounds", &slot_bounds, 3},        {0x6d9f60, "bodies::triangle_ray", &slot_cast, 3},
        {0x6d7740, "bodies::box_ray", &slot_cast, 3},               {0x6d9710, "bodies::shifted_ray", &slot_cast, 3},
        {0x6d91a0, "bodies::placed_ray", &slot_cast, 3},            {0x6d6110, "bodies::cast_by_cast", &slot_cast_collect, 3},
        {0x6d7de0, "bodies::trigger_cast", &slot_cast_collect, 3},  {0x6dc9b0, "bodies::tree_cast", &slot_cast_collect, 3},
        {0x6dbf40, "bodies::mesh_first_key", &slot_first, 0},       {0x6dbfa0, "bodies::mesh_next_key", &slot_next, 1},
        {0x6dc070, "bodies::mesh_child", &slot_child, 2},           {0x6dc1b0, "bodies::mesh_filter", &slot_filter, 1},
        {0x6dc760, "bodies::end_tree", &slot_end, 0},           {0x6dc7b0, "bodies::tree_query", &slot_query, 2},
    };
    return kSlots;
}

const char* name_of(Kind k) { return k == Kind::Unknown ? "unknown" : kClasses[uint32_t(k)].name; }
uint32_t type_of(Kind k) { return k == Kind::Unknown ? 0 : kClasses[uint32_t(k)].type; }
void use_heap(Heap heap) { g_heap = heap; }
addr allocate(uint32_t bytes) {
    const addr memory = g_heap.take(bytes, kShapeMemory);
    ref<uint16_t>(memory + 4) = uint16_t(bytes);
    return memory;
}
addr table_of(Kind kind) {
    Tables& t = tables();
    const std::lock_guard guard(t.lock);
    addr& table = t.ours[uint32_t(kind)];
    if (!table) table = make_table(kind);
    return table;
}
addr derived_table(addr game) {
    Kind kind;
    bool turned;
    if (!game_table(game, kind, turned) || !turned) return 0;
    const addr base = kClasses[uint32_t(kind)].table, ours = table_of(kind);
    Tables& t = tables();
    const std::lock_guard guard(t.lock);
    for (const auto& d : t.derived)
        if (d.game == game) return d.table;
    std::array<addr, kSlots> methods;
    const uint32_t count = kind == Kind::Tree ? 10 : kSlots; // past its end a table holds what comes next in the program
    for (uint32_t i = 0; i < kSlots; ++i) {
        const addr theirs = i < count ? ref<addr>(game + 4 * i) : 0;
        methods[i] = !theirs || theirs == ref<addr>(base + 4 * i) ? ref<addr>(ours + 4 * i) : theirs;
    }
    t.derived.push_back({game, guest::make_vtable(methods)});
    return t.derived.back().table;
}
Kind kind_of(const Shape* s) {
    Kind kind;
    bool turned;
    classify(s, kind, turned);
    return kind;
}
bool mirrored(const Shape* s) {
    Kind kind;
    bool turned;
    classify(s, kind, turned);
    return turned;
}
void add_user(Shape* s) {
    if (s->bytes) ++s->users;
}
void remove_user(Shape* s) {
    if (!s->bytes || --s->users) return;
    Kind kind;
    bool turned;
    classify(s, kind, turned);
    if (kind != Kind::Unknown && !turned && s->table == tables().ours[uint32_t(kind)]) destroy(s, true);
    else port::virtual_call<void>(s, 0, 1u);
}
void destroy(Shape* s, bool give_back) {
    switch (kind_of(s)) {
    case Kind::Points:
        release(as<PointsShape>(s).blocks);
        release(as<PointsShape>(s).planes);
        break;
    case Kind::Shifted: remove_user(as<ShiftedShape>(s).inner.get()); break;
    case Kind::Placed: remove_user(as<PlacedShape>(s).inner.get()); break;
    case Kind::Transform: remove_user(as<TransformShape>(s).inner.get()); break;
    case Kind::List:
        for (const ListItem& item : as<ListShape>(s).items) remove_user(item.shape.get());
        release(as<ListShape>(s).items);
        break;
    case Kind::Mesh: release(as<MeshShape>(s).parts); break;
    case Kind::Tree: {
        // The code is the original's object: it counts its users as shapes do.
        if (const addr code = as<TreeShape>(s).code) remove_user(guest::ptr<Shape>(code));
        remove_user(as<TreeShape>(s).inner.get());
        break;
    }
    case Kind::Trigger:
        if (const addr callback = as<TriggerShape>(s).callback) remove_user(guest::ptr<Shape>(callback));
        remove_user(as<TriggerShape>(s).inner.get());
        break;
    default: break;
    }
    forget_counterpart(s);
    if (give_back) g_heap.give(guest::to_guest(s), s->bytes, kShapeMemory);
}

// ---- constructors ----------------------------------------------------------------------------------------------------------------------
Shape* make_sphere(addr memory, float radius) {
    auto& s = start<SphereShape>(memory, Kind::Sphere);
    s.radius = radius;
    return &s;
}
Shape* make_box(addr memory, const Vector* half, float radius) {
    auto& s = start<BoxShape>(memory, Kind::Box);
    s.radius = radius;
    s.half = *half;
    // The fourth number is the smallest of the three.
    float least = s.half.x < s.half.y ? s.half.x : s.half.y;
    if (least > s.half.z) least = s.half.z;
    s.half.w = least;
    return &s;
}
Shape* make_capsule(addr memory, const Vector* from, const Vector* to, float radius) {
    auto& s = start<CapsuleShape>(memory, Kind::Capsule);
    s.radius = radius;
    s.from = *from;
    s.to = *to;
    s.from.w = s.to.w = radius;
    return &s;
}
Shape* make_cylinder(addr memory, const Vector* from, const Vector* to, float width, float radius) {
    auto& s = start<CylinderShape>(memory, Kind::Cylinder);
    s.radius = radius;
    s.from = *from;
    s.to = *to;
    s.width = width;
    s.from.w = float(x87(width) + radius);
    s.to.w = float(x87(width) + radius);
    // Two directions across the axis (0x6da530): the smallest number of the axis leaves out, the two others change places.
    const float dy = float(x87(s.to.y) - s.from.y), dz = float(x87(s.to.z) - s.from.z);
    const x87 dx = x87(s.to.x) - s.from.x, dw = x87(s.to.w) - s.from.w;
    const x87 square = x87(dz) * dz + x87(dy) * dy + dx * dx;
    const x87 by = square != 0 ? 1.0f / zge::square_root(square) : x87(0.0f);
    const float n[4] = {float(dx * by), float(dy * by), float(dz * by), float(by * dw)};
    const float ax = float(zge::absolute(n[0])), ay = float(zge::absolute(n[1])), az = float(zge::absolute(n[2]));
    uint32_t least = 0, other = 1, third = 2;
    float smallest = ax;
    if (ay < ax) least = 1, other = 0, smallest = ay;
    if (az < smallest) third = least, least = 2;
    float side[3];
    side[least] = 0;
    side[other] = n[third];
    side[third] = -n[other];
    const x87 length = x87(side[0]) * side[0] + x87(side[1]) * side[1] + x87(side[2]) * side[2];
    const x87 unit = length != 0 ? 1.0f / zge::square_root(length) : x87(0.0f);
    s.side = {float(unit * side[0]), float(unit * side[1]), float(unit * side[2]), float(unit * 0.0f)};
    s.across = {float(x87(n[1]) * s.side.z - x87(n[2]) * s.side.y), float(x87(n[2]) * s.side.x - x87(n[0]) * s.side.z),
                float(x87(n[0]) * s.side.y - x87(n[1]) * s.side.x), 0};
    return &s;
}
Shape* make_points(addr memory, addr points, int32_t count, int32_t stride, const zge::PhysicsArray<Vector>* planes, float radius) {
    auto& s = start<PointsShape>(memory, Kind::Points);
    s.radius = radius;
    empty_array(s.blocks);
    empty_array(s.planes);
    if (planes->count > 0) {
        const addr block = g_heap.take(uint32_t(planes->count) * sizeof(Vector), kArrayMemory);
        s.planes.items = {block};
        s.planes.room = (s.planes.room & 0x40000000) | uint32_t(planes->count);
    }
    s.planes.count = planes->count;
    if (planes->count > 0) std::memcpy(s.planes.items.get(), planes->items.get(), uint32_t(planes->count) * sizeof(Vector));
    // The corners in blocks of four numbers each of x, y and z (0x6d5bb0); the last corner fills up the last block.
    const uint32_t filled = uint32_t(count + 3) & ~3u;
    s.count = uint32_t(count);
    set_room(s.blocks, int32_t(filled / 4));
    s.blocks.count = int32_t(filled / 4);
    const auto at = [&](uint32_t i) { return guest::ptr<float>(points + i * uint32_t(stride)); };
    for (uint32_t i = 0; i < filled; ++i) {
        const float* const p = at(std::min(i, uint32_t(count) - 1));
        PointBlock& b = s.blocks[int32_t(i / 4)];
        b.x[i % 4] = p[0], b.y[i % 4] = p[1], b.z[i % 4] = p[2];
    }
    // The box around them (0x6dd070): its middle and half its size.
    float low[3] = {at(0)[0], at(0)[1], at(0)[2]}, high[3] = {low[0], low[1], low[2]};
    for (int32_t i = 0; i < count; ++i) {
        const float* const p = at(uint32_t(i));
        for (int k = 0; k < 3; ++k) high[k] = high[k] > p[k] ? high[k] : p[k];
        for (int k = 0; k < 3; ++k) low[k] = low[k] < p[k] ? low[k] : p[k];
    }
    float* const half = &s.half.x;
    float* const centre = &s.centre.x;
    for (int k = 0; k < 4; ++k) {
        const float a = k < 3 ? high[k] : 0, b = k < 3 ? low[k] : 0;
        centre[k] = float(x87(a) + b);
        centre[k] = float(x87(centre[k]) * 0.5f);
        half[k] = float(x87(a) - b);
        half[k] = float(x87(half[k]) * 0.5f);
    }
    return &s;
}
Shape* make_shifted(addr memory, Shape* inner, const Vector* by) {
    auto& s = start<ShiftedShape>(memory, Kind::Shifted);
    s.radius = as<SphereShape>(inner).radius;              // every convex shape keeps it there
    s.by = *by;
    s.by.w = 0;
    take_child(s.inner, inner);
    return &s;
}
Shape* make_placed(addr memory, Shape* inner, const Matrix* place) {
    auto& s = start<PlacedShape>(memory, Kind::Placed);
    s.radius = as<SphereShape>(inner).radius;
    s.place = *place;
    take_child(s.inner, inner);
    return &s;
}
Shape* make_transform(addr memory, Shape* inner, const Matrix* place) {
    auto& s = start<TransformShape>(memory, Kind::Transform);
    s.place = *place;
    zge::rotations::turn_of(&s.turn, &s.place);
    take_child(s.inner, inner);
    return &s;
}
Shape* make_list(addr memory, const guest::Ptr<Shape>* children, int32_t count) {
    auto& s = start<ListShape>(memory, Kind::List);
    s.disabled = 0;
    empty_array(s.items);
    set_room(s.items, count);
    s.items.count = count;
    for (int32_t i = 0; i < count; ++i) {
        if (!children[i]) continue;                        // the item keeps what the memory held
        s.items[i] = {children[i], 0};
        add_user(children[i].get());
    }
    return &s;
}
Shape* make_mesh(addr memory, float radius, uint32_t material_bits) {
    auto& s = start<MeshShape>(memory, Kind::Mesh);
    s.disabled = 0;
    empty_array(s.parts);
    s.scale = {1, 1, 1, 1};
    s.radius = radius;
    s.material_bits = material_bits;
    return &s;
}
void add_part(Shape* mesh, const MeshPart* part) {
    auto& s = as<MeshShape>(mesh);
    if (s.parts.count == int32_t(s.parts.size())) set_room(s.parts, s.parts.count ? 2 * s.parts.count : 1);
    MeshPart& p = s.parts[s.parts.count++];
    p = *part;
    if (!p.materials) {                                    // one material for all: the word that nothing moves (0x9b1710)
        p.material_count = 1;
        p.materials = p.materials_indices = 0x9b1710;
    }
}
Shape* make_tree(addr memory, Shape* mesh, addr code) {
    auto& s = start<TreeShape>(memory, Kind::Tree);
    take_child(s.inner, mesh);
    s.code = code;
    if (code) add_user(guest::ptr<Shape>(code));
    return &s;
}
Shape* make_trigger(addr memory, Shape* inner, addr callback) {
    auto& s = start<TriggerShape>(memory, Kind::Trigger);
    s.callback = callback;
    if (callback) add_user(guest::ptr<Shape>(callback));
    take_child(s.inner, inner);
    return &s;
}

// ---- points and children -----------------------------------------------------------------------------------------------------------------
void points_of(const Shape* s, zge::PhysicsArray<Vector>* to) {
    const auto& p = as<PointsShape>(s);
    set_room(*to, int32_t(p.count));
    to->count = int32_t(p.count);
    for (uint32_t i = 0; i < p.count; ++i) {
        const PointBlock& b = p.blocks[int32_t(i / 4)];
        (*to)[int32_t(i)] = {b.x[i % 4], b.y[i % 4], b.z[i % 4], 0};
    }
}
zge::PhysicsArray<Vector>* planes_of(Shape* s) { return &as<PointsShape>(s).planes; }

namespace {
// The three corners of a triangle, times the size of the mesh.
void corners_of(const MeshShape& m, const MeshPart& p, uint32_t triangle, Vector (&to)[3]) {
    const addr at = p.triangles + triangle * p.triangle_bytes;
    for (uint32_t k = 0; k < 3; ++k) {
        const uint32_t n = p.index_kind == 1 ? ref<uint16_t>(at + 2 * k) : ref<uint32_t>(at + 4 * k);
        const float* const v = guest::ptr<float>(p.points + n * p.point_bytes);
        to[k] = {float(x87(v[0]) * m.scale.x), float(x87(v[1]) * m.scale.y), float(x87(v[2]) * m.scale.z), 0};
    }
}
// 0x6f2d80: the sides of two of the corners span almost nothing.
bool flat(const Vector (&c)[3]) {
    constexpr float kLeast = 1.0e-07f;
    const auto area = [&](const Vector& a, const Vector& b, const Vector& d) {
        const x87 abx = x87(a.x) - b.x, aby = x87(a.y) - b.y, abz = x87(a.z) - b.z;
        const float adx = float(x87(a.x) - d.x), ady = float(x87(a.y) - d.y), adz = float(x87(a.z) - d.z);
        const float cx = float(abz * ady - x87(adz) * aby), cy = float(x87(adz) * abx - x87(adx) * abz);
        const x87 cz = x87(adx) * aby - abx * ady;
        return cz * cz + x87(cy) * cy + x87(cx) * cx;
    };
    return !(area(c[0], c[1], c[2]) >= kLeast && area(c[1], c[0], c[2]) >= kLeast);
}
uint32_t shift_of(const MeshShape& m) { return (32 - m.material_bits) & 31; }
uint32_t triangle_of(const MeshShape& m, uint32_t key) { return 0xffffffffu >> (m.material_bits & 31) & key; }
bool flat_at(const MeshShape& m, uint32_t part, uint32_t triangle) {
    Vector c[3];
    corners_of(m, m.parts[int32_t(part)], triangle, c);
    return flat(c);
}
} // namespace

int32_t child_count(const Shape* s) {
    if (kind_of(s) == Kind::List) return as<ListShape>(s).items.count;
    int32_t n = 0;
    for (uint32_t key = first_key(s); key != kNoKey; key = next_key(s, key)) ++n;
    return n;
}
uint32_t first_key(const Shape* s) {
    if (kind_of(s) == Kind::List) return 0;
    const auto& m = as<MeshShape>(s);
    return flat_at(m, 0, 0) ? next_key(s, 0) : 0;
}
uint32_t next_key(const Shape* s, uint32_t key) {
    if (kind_of(s) == Kind::List) return int32_t(key) + 1 < as<ListShape>(s).items.count ? key + 1 : kNoKey;
    const auto& m = as<MeshShape>(s);
    uint32_t part = key >> shift_of(m), triangle = triangle_of(m, key);
    for (;;) {
        if (++triangle >= m.parts[int32_t(part)].triangle_count) {
            if (++part >= uint32_t(m.parts.count)) return kNoKey;
            triangle = 0;
        }
        if (!flat_at(m, part, triangle)) return part << shift_of(m) | triangle;
    }
}
Shape* child(const Shape* s, uint32_t key, void* room) {
    if (kind_of(s) == Kind::List) return as<ListShape>(s).items[int32_t(key)].shape.get();
    const auto& m = as<MeshShape>(s);
    Vector c[3];
    corners_of(m, m.parts[int32_t(key >> shift_of(m))], triangle_of(m, key), c);
    if (!room) return nullptr;
    auto& t = *static_cast<TriangleShape*>(room);
    t.users = 1;
    t.data = 0;
    t.table = table_of(Kind::Triangle);
    t.radius = m.radius;
    std::memcpy(t.corners, c, sizeof c);
    return &t;
}
namespace {
// Whether a triangle meets a box: no axis parts them, of the box's three, the triangle's plane and the nine across their edges.
bool meets(const Vector (&corners)[3], const Box& box, float grow) {
    float half[3], c[3][3];
    for (int k = 0; k < 3; ++k) {
        const float low = (&box.low.x)[k], high = (&box.high.x)[k], middle = 0.5f * (low + high);
        half[k] = 0.5f * (high - low) + grow;
        for (int i = 0; i < 3; ++i) c[i][k] = (&corners[i].x)[k] - middle;
    }
    const auto parts = [&](float x, float y, float z) {
        float least = c[0][0] * x + c[0][1] * y + c[0][2] * z, most = least;
        for (int i = 1; i < 3; ++i) {
            const float at = c[i][0] * x + c[i][1] * y + c[i][2] * z;
            least = std::min(least, at), most = std::max(most, at);
        }
        const float reach = half[0] * std::abs(x) + half[1] * std::abs(y) + half[2] * std::abs(z);
        return least > reach || most < -reach;
    };
    float edge[3][3];
    for (int i = 0; i < 3; ++i)
        for (int k = 0; k < 3; ++k) edge[i][k] = c[(i + 1) % 3][k] - c[i][k];
    if (parts(1, 0, 0) || parts(0, 1, 0) || parts(0, 0, 1)) return false;
    for (const auto& e : edge)
        if (parts(0, -e[2], e[1]) || parts(e[2], 0, -e[0]) || parts(-e[1], e[0], 0)) return false;
    const float* const a = edge[0];
    const float* const b = edge[1];
    return !parts(a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]);
}
} // namespace

uint32_t solid_triangles(const Shape* mesh) {
    // The game draws the same mesh. Its last triangles can be for the eye only and have no entry in the table of materials: one address for each
    // solid triangle, the size in bytes in front (made by 0x450530).
    const auto& m = as<MeshShape>(mesh);
    return m.data && m.parts.count == 1 ? ref<uint32_t>(m.data - 4) / 4 - 1 : ~0u;
}
void keys_in(const Shape* tree, const Box* box, zge::PhysicsArray<uint32_t>* to) {
    const Shape* const inner = as<TreeShape>(tree).inner.get();
    const auto name = [&](uint32_t key) {
        if (to->count == int32_t(to->size())) set_room(*to, to->count ? 2 * to->count : 1);
        (*to)[to->count++] = key;
    };
    if (kind_of(inner) == Kind::List) {                    // the children whose own boxes meet it
        const Matrix here{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 0}}};
        for (uint32_t key = 0; key < uint32_t(child_count(inner)); ++key) {
            Box own;
            bounds(child(inner, key, nullptr), &here, 0, &own);
            bool met = true;
            for (int k = 0; k < 3; ++k) met &= (&own.low.x)[k] <= (&box->high.x)[k] && (&own.high.x)[k] >= (&box->low.x)[k];
            if (met) name(key);
        }
        return;
    }
    const auto& m = as<MeshShape>(inner);
    const uint32_t solid = solid_triangles(inner);
    for (uint32_t key = first_key(inner); key != kNoKey; key = next_key(inner, key)) {
        if (triangle_of(m, key) >= solid) continue;
        Vector c[3];
        corners_of(m, m.parts[int32_t(key >> shift_of(m))], triangle_of(m, key), c);
        if (meets(c, *box, 0)) name(key);
    }
}
} // namespace xmn::bodies
