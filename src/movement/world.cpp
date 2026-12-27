#include "movement/world.h"
#include "movement/original.h"

namespace xmn::movement {
using namespace original;
namespace {
addr at(const void* object, uint32_t offset) { return guest::to_guest(object) + offset; }
template <class T> T& field(const void* object, uint32_t offset) { return guest::ref<T>(at(object, offset)); }
void* motion(const Body* b) { return field<Ptr<void*>>(b, 0x50).get(); }
struct Property { uint32_t key, unknown_04; Ptr<void*> value; uint32_t unknown_0c; };
constexpr uint32_t kWalker = 0x1300;               // key of a property
const Property* walker_property(const void* owner) {
    const auto* const all = field<Ptr<Property>>(owner, 0x44).get();
    const int32_t count = field<int32_t>(owner, 0x48);
    for (int32_t i = 0; i < count; ++i)
        if (all[i].key == kWalker) return all + i;
    return nullptr;
}
}
void Contacts::begin() {
    table = kContactsTable;
    farthest = kFarthest;
    found = {{at(this, offsetof(Contacts, own))}, 0, kOwnRoom | Array<Contact>::kBorrowed};
}
void Contacts::clear() {
    found.count = 0;
    farthest = kFarthest;
}
void Contacts::sort() { sort_contacts(this); }

namespace world {
void cast(Phantom* p, const Vector* from, const Way* way, Contacts* on_way, Contacts* at_start) { port::virtual_call<void>(p, 12, from, way, on_way, at_start); }
void touch(Phantom* p, float near, float keep, Contacts* to) {
    float& tolerance = field<float>(field<Ptr<uint8_t*>>(field<Ptr<uint8_t*>>(p, 8).get(), 0x74).get(), 8);
    const float before = tolerance;
    tolerance = float(x87(near) + keep + before);
    port::virtual_call<void>(p, 13, to);
    tolerance = before;
}
const Vector& place(const Phantom* p) { return field<Vector>(field<Ptr<uint8_t*>>(p, 0x1c).get(), 0x30); }
void set_place(Phantom* p, const Vector* v, float distance) { set_phantom_place(p, v, distance); }
bool is_in_world(const Phantom* p) { return field<uint32_t>(p, 8) != 0; }

bool is_unmovable(const Body* b) { return field<uint8_t>(b, 0x92) != 0; }
bool is_fixed(const Body* b) { return port::virtual_call<uint32_t>(motion(b), 2) == 7; }
bool is_keyframed(const Body* b) { return port::virtual_call<uint32_t>(motion(b), 2) == 6; }
const Vector& centre_before(const Body* b) { return field<Vector>(motion(b), 0x50); }
const Vector& centre(const Body* b) { return field<Vector>(motion(b), 0x60); }
const Quaternion& turn(const Body* b) { return field<Quaternion>(motion(b), 0x80); }
const Vector& own_centre(const Body* b) { return field<Vector>(motion(b), 0x90); }
const Vector& turned_in_step(const Body* b) { return field<Vector>(motion(b), 0xa0); }
x87 steps_per_second(const Body* b) { return centre(b).w; }
void speed_at(const Body* b, const Vector* where, Vector* to) {
    const Vector &c = centre(b), &linear = field<Vector>(motion(b), 0xd0), &turn = field<Vector>(motion(b), 0xe0);
    const Vector v{where->x - c.x, where->y - c.y, where->z - c.z, where->w - c.w};
    *to = {turn.y * v.z - turn.z * v.y + linear.x, turn.z * v.x - turn.x * v.z + linear.y, turn.x * v.y - turn.y * v.x + linear.z, turn.w * v.w - turn.w * v.w + linear.w};
}
float inverse_mass(const Body* b) { return field<float>(motion(b), 0xc0); }
void read_inverse_inertia(const Body* b, Matrix* to) { port::virtual_call<void>(motion(b), 15, to); }
void wake(Body* b) { wake_body(b); }
void set_linear_speed(Body* b, const Vector* v) { port::virtual_call<void>(motion(b), 21, v); }
void set_angular_speed(Body* b, const Vector* v) { port::virtual_call<void>(motion(b), 22, v); }
void push(Body* b, const Vector* impulse, const Vector* where) { port::virtual_call<void>(motion(b), 24, impulse, where); }

void listen(Body* b, void* listener) { add_body_listener(b, listener); }
void ignore(Body* b, void* listener) { remove_body_listener(b, listener); }
void listen(Phantom* p, void* listener) { add_phantom_listener(p, listener); }
void ignore(Phantom* p, void* listener) { remove_phantom_listener(p, listener); }
void* walker_of(const Collidable* c) {
    const Property* const p = walker_property(guest::ptr(guest::to_guest(c) + uint32_t(c->owner_offset)));
    return p ? p->value.get() : nullptr;
}
void set_walker(Phantom* p, void* walker) {
    if (!walker_property(p)) set_property(p, kWalker, walker, 0);
}
void forget_walker(Phantom* p) {
    const port::Temporary<Property> old;
    remove_property(p, &*old, kWalker);
}
Counted* counted(Phantom* p) { return reinterpret_cast<Counted*>(p); }
} // namespace world

// ---- memory ------------------------------------------------------------------------------------------------------------------------------
namespace {
struct Heap {
    uint32_t table;
    uint8_t unknown_04[0x1c];
    addr next, unknown_24, bottom, end;            // 20: of the pile
};
}
void free_block(void* block, uint32_t bytes, uint32_t kind) { port::virtual_call<void>(heap->get(), 5, block, bytes, kind); }
void* take_scratch(uint32_t bytes) {
    auto* const h = static_cast<Heap*>(static_cast<void*>(heap->get()));
    if (h->next + bytes > h->end) return port::virtual_call<void*>(h, 12, bytes);
    void* const block = guest::ptr(h->next);
    h->next += bytes;
    return block;
}
void return_scratch(void* block) {
    auto* const h = static_cast<Heap*>(static_cast<void*>(heap->get()));
    h->next = guest::to_guest(block);
    if (h->bottom == 0 || h->next == h->bottom) port::virtual_call<void>(h, 13, block);
}
void grow_array(void* array, uint32_t bytes) { original::grow_array(array, bytes); }
void reserve_array(void* array, int32_t most, uint32_t bytes) { original::reserve_array(array, most, bytes); }
} // namespace xmn::movement
