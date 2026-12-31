#include "bodies/body.h"
#include "bodies/shape.h"
#include "core/log.h"
#include "port/port.h"
#include <array>
#include <bit>
#include <cfloat>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace xmn::bodies {
namespace {
using zge::x87;
constexpr uint32_t kSlots = 32, kKindCount = 6;
constexpr float kShareOfSize = 0.2f, kMostPenetration = 0.1f, kSmall = 0.5f;

void call_listener(addr listener, uint32_t slot, addr about) { port::virtual_call<void>(guest::ptr(listener), slot, about); }
Tell g_tell = &call_listener;
bool g_foreign;                                            // objects of the original beside ours
MotionChanged g_changed = [](addr) {};

// ---- tables ----------------------------------------------------------------------------------------------------------------------------
[[noreturn]] void unknown_slot(guest::Call& c) {
    log::error(log::Cat::App, "{} was called, which nobody was known to call", c.name);
    std::abort();
}
addr self(const guest::Call& c) { return c.r.ecx; }
Motion& motion(const guest::Call& c) { return *guest::ptr<Motion>(c.r.ecx); }
MotionKind kind(const guest::Call& c) { return kind_of_motion(motion(c).table); }
float number(uint32_t v) { return std::bit_cast<float>(v); }
template <class T> T* at(uint32_t a) { return guest::ptr<T>(a); }
void changed(const guest::Call& c) { g_changed(self(c)); }

void drop(Motion* m) {
    if (--m->users == 0) give_memory(guest::to_guest(m), m->bytes, kMotionMemory);
}
void body_destroy(guest::Call& c) {
    destroy(at<Body>(c.r.ecx), c.args[0] & 1);
    c.r.eax = c.r.ecx;
}
void motion_destroy(guest::Call& c) {
    if (c.args[0] & 1) give_memory(self(c), motion(c).bytes, kMotionMemory);
    c.r.eax = c.r.ecx;
}
struct Slot { guest::Handler run; uint32_t arguments; };
void motion_slots(MotionKind k, Slot (&s)[kSlots]) {
    s[0] = {&motion_destroy, 1};
    s[2] = {[](guest::Call& c) { c.r.eax = uint32_t(kind(c)); }, 0};
    s[8] = {[](guest::Call& c) { set_mass(motion(c), kind(c), number(c.args[0])); changed(c); }, 1};
    s[9] = {[](guest::Call& c) { set_mass_inverse(motion(c), kind(c), number(c.args[0])); changed(c); }, 1};
    s[10] = {[](guest::Call& c) { get_inertia_local(motion(c), kind(c), at<Matrix>(c.args[0])); }, 1};
    if (!has_box_inertia(k)) s[11] = s[10];                // only spheres and unmoving ones are the same in the world
    s[12] = {[](guest::Call& c) { set_inertia_local(motion(c), kind(c), at<Matrix>(c.args[0])->row); changed(c); }, 1};
    s[13] = {[](guest::Call& c) { set_inertia_inverse(motion(c), kind(c), at<Matrix>(c.args[0])->row); changed(c); }, 1};
    s[15] = {[](guest::Call& c) { get_inertia_inverse_world(motion(c), kind(c), at<Matrix>(c.args[0])); }, 1};
    s[14] = s[15];
    if (has_box_inertia(k))                                // of a box in its own axes: the diagonal that it keeps (0x708930)
        s[14] = {[](guest::Call& c) {
            const Vector& own = motion(c).box_inverse;
            Matrix* const to = at<Matrix>(c.args[0]);
            to->row[0] = {own.x, 0, 0, 0}, to->row[1] = {0, own.y, 0, 0}, to->row[2] = {0, 0, own.z, 0};
        }, 1};
    s[16] = {[](guest::Call& c) { set_centre_of_mass(motion(c), at<Vector>(c.args[0])); changed(c); }, 1};
    s[17] = {[](guest::Call& c) { set_position(motion(c), at<Vector>(c.args[0])); changed(c); }, 1};
    s[18] = {[](guest::Call& c) { set_turn(motion(c), at<Quaternion>(c.args[0])); changed(c); }, 1};
    s[19] = {[](guest::Call& c) { set_position_and_turn(motion(c), at<Vector>(c.args[0]), at<Quaternion>(c.args[1])); changed(c); }, 2};
    s[20] = {[](guest::Call& c) { set_transform(motion(c), at<Matrix>(c.args[0])); changed(c); }, 1};
    s[21] = {[](guest::Call& c) { set_speed(motion(c), at<Vector>(c.args[0])); changed(c); }, 1};
    s[22] = {[](guest::Call& c) { set_spin(motion(c), at<Vector>(c.args[0])); changed(c); }, 1};
    s[23] = {[](guest::Call& c) { push(motion(c), kind(c), at<Vector>(c.args[0])); changed(c); }, 1};
    s[24] = {[](guest::Call& c) { push_at(motion(c), kind(c), at<Vector>(c.args[0]), at<Vector>(c.args[1])); changed(c); }, 2};
    // applyForce(seconds, force, place): an impulse of so long a force (0x708b10).
    s[26] = {[](guest::Call& c) {
        const Vector& force = *at<Vector>(c.args[1]);
        const x87 seconds = number(c.args[0]);
        const Vector impulse{float(seconds * force.x), float(seconds * force.y), float(seconds * force.z), float(seconds * force.w)};
        push_at(motion(c), kind(c), &impulse, at<Vector>(c.args[2])), changed(c);
    }, 3};
    s[29] = {[](guest::Call& c) { copy_state(motion(c), *at<Motion>(c.args[0])); }, 1};
}
addr make_table(const std::string& of, const Slot (&slots)[kSlots]) {
    static std::vector<std::unique_ptr<std::string>> names; // the thunks keep them
    std::array<addr, kSlots> methods;
    for (uint32_t i = 0; i < kSlots; ++i) {
        names.push_back(std::make_unique<std::string>("bodies::" + of + ", slot " + std::to_string(i)));
        methods[i] = guest::make_thunk(names.back()->c_str(), slots[i].run ? slots[i].run : &unknown_slot, 4 * slots[i].arguments);
    }
    return guest::make_vtable(methods);
}

// ---- motions ----------------------------------------------------------------------------------------------------------------------------
Motion* new_motion(MotionKind k, const Vector* place, const Quaternion* turn) {
    const addr memory = take_memory(bytes_of(k), kMotionMemory);
    Motion& m = *guest::ptr<Motion>(memory);
    m.bytes = uint16_t(bytes_of(k));
    start_motion(m, k, motion_table(k), place, turn);
    return &m;
}
Motion* create_motion(uint32_t type, const MotionInfo& info) { // 0x6fa630
    const MotionKind k = kind_for(type, info.inertia);
    Motion* const m = new_motion(k, info.place, info.turn);
    set_up_motion(*m, k, info);
    return m;
}

// ---- the size of a shape ------------------------------------------------------------------------------------------------------------------
void box_of(addr shape, Box* to) {                         // as the shape stands, without a tolerance
    constexpr Matrix kHere{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    bounds(guest::ptr<Shape>(shape), &kHere, 0, to);
}
// The radius of the body around its centre of mass (0x6fa930); size: of the shape's box.
void measure(addr shape, Motion& m, float (&size)[3]) {
    Box box;
    box_of(shape, &box);
    const x87 w = x87(box.high.x) - box.low.x, h = x87(box.high.y) - box.low.y, d = x87(box.high.z) - box.low.z;
    size[0] = float(w), size[1] = float(h), size[2] = float(d);
    const x87 sum_x = x87(box.low.x) + box.high.x, sum_y = x87(box.low.y) + box.high.y;
    const float sum_z = float(x87(box.low.z) + box.high.z), half_x = float(sum_x * kSmall);
    const x87 half_y = sum_y * kSmall, half_z = x87(sum_z) * kSmall;
    const Vector& own = m.sweep.own_centre;
    const float cx = float(x87(half_x) - own.x), cy = float(half_y - own.y), cz = float(half_z - own.z);
    const x87 across = zge::square_root(d * d + h * h + w * w) * kSmall;
    const x87 off = zge::square_root(x87(cz) * cz + x87(cy) * cy + x87(cx) * cx);
    m.sweep.radius = float(across + off);
}
float penetration_for(const float (&size)[3]) {            // 0x6faa20
    float least = size[0] < size[1] ? size[0] : size[1];
    if (!(least < size[2])) least = size[2];
    return least < kSmall ? float(x87(least) * kShareOfSize) : kMostPenetration;
}
} // namespace

void use_tell(Tell tell) { g_tell = tell; }
Tell teller() { return g_tell; }
void use_foreign_objects(bool foreign) { g_foreign = foreign; }
bool foreign_objects() { return g_foreign; }
void on_motion_changed(MotionChanged changed) { g_changed = changed; }

addr motion_table(MotionKind k) {
    static const auto tables = [] {
        std::array<addr, kKindCount> all;
        for (uint32_t i = 0; i < kKindCount; ++i) {
            Slot slots[kSlots] = {};
            motion_slots(MotionKind(i + uint32_t(MotionKind::Sphere)), slots);
            all[i] = make_table("motion " + std::to_string(i + 2), slots);
        }
        return all;
    }();
    return tables[uint32_t(k) - uint32_t(MotionKind::Sphere)];
}
MotionKind kind_of_motion(addr table) {
    for (uint32_t k = uint32_t(MotionKind::Sphere); k < uint32_t(MotionKind::Fixed); ++k)
        if (motion_table(MotionKind(k)) == table) return MotionKind(k);
    return MotionKind::Fixed;
}
addr body_table() {
    static const addr table = [] {
        Slot slots[kSlots] = {};
        slots[0] = {&body_destroy, 1};
        return make_table("body", slots);
    }();
    return table;
}

void start_body_info(BodyInfo* info) {
    info->filter = 0, info->shape = 0, info->material = 1, info->unknown_0a = 0xffff;
    info->place = {0, 0, 0, 0}, info->turn = {0, 0, 0, 1};
    info->speed = info->spin = info->centre = {0, 0, 0, 0};
    info->inertia[0] = {1, 0, 0, 0}, info->inertia[1] = {0, 1, 0, 0}, info->inertia[2] = {0, 0, 1, 0};
    info->mass = 1, info->damping = 0, info->spin_damping = 0.05f, info->friction = 0.5f, info->bounce = 0.4f;
    info->most_speed = info->most_spin = 200;
    info->penetration = -1;
    info->motion = uint8_t(kDynamic), info->deactivator = 2, info->quality = 2, info->quality_type = 0, info->unknown_b4 = 0;
}

Body* make_body(addr memory, const BodyInfo* info) {       // 0x6fae20
    Body& b = *guest::ptr<Body>(memory);
    const uint16_t bytes = b.bytes;
    b = {};
    b.table = body_table(), b.bytes = bytes, b.users = 1;
    b.shape = info->shape, b.key = ~0u, b.to_owner = -int32_t(offsetof(Body, shape));
    b.handle_kind = 1, b.to_collidable = int8_t(b.to_owner);
    b.agents = b.properties = b.constraints = b.constraints_of_others = b.unknown_80 = b.collision_listeners = b.activation_listeners = b.entity_listeners =
        b.actions = kEmptyArray;
    b.friction = 0.5f, b.bounce = 0.4f, b.storage = 0xffff;
    if (b.shape && !g_foreign) add_user(guest::ptr<Shape>(b.shape));

    b.material = info->material, b.unknown_8e = info->unknown_0a, b.filter = info->filter;
    b.fixed = info->motion == kUnmoving;
    Motion* m;
    if (b.fixed) {
        m = new_motion(MotionKind::Fixed, &info->place, &info->turn);
        m->sweep.most_speed = info->most_speed, m->sweep.most_spin = info->most_spin;
        m->sweep.quality = 1;
        b.penetration = info->penetration <= 0 ? FLT_MAX : info->penetration;
    } else {
        m = create_motion(uint32_t(int32_t(int8_t(info->motion))),
            {&info->place, &info->turn, info->mass, info->inertia, &info->centre, info->most_speed, info->most_spin});
        m->sweep.quality = uint16_t(int16_t(int8_t(info->quality)));
        set_speed(*m, &info->speed);
        set_spin(*m, &info->spin);
        b.penetration = info->penetration;
    }
    b.motion = guest::to_guest(m), b.transform = b.motion + uint32_t(offsetof(Motion, sweep));
    m->damping = info->damping, m->spin_damping = info->spin_damping;
    if (b.shape) {
        float size[3];
        measure(b.shape, *m, size);
        if (b.penetration <= 0) b.penetration = penetration_for(size);
    }
    b.quality = info->quality_type ? uint16_t(int16_t(int8_t(info->quality_type))) : b.fixed ? 1 : uint16_t((info->motion != kLed) + 2);
    b.unknown_90 = info->unknown_b4;
    b.friction = info->friction, b.bounce = info->bounce;
    b.moved = b.fixed || kind_of_motion(m->table) == MotionKind::Keyframed;
    return &b;
}
void destroy(Body* b, bool release_memory) {
    tell_listeners(b->entity_listeners, kDeleted, guest::to_guest(b), g_tell);
    for (Array* a : {&b->agents, &b->constraints, &b->constraints_of_others, &b->unknown_80, &b->collision_listeners, &b->activation_listeners,
             &b->entity_listeners, &b->actions})
        release(*a, 4);
    release(b->properties, sizeof(Property));
    if (b->motion) drop(&motion_of(*b));
    if (b->shape && !g_foreign) remove_user(guest::ptr<Shape>(b->shape));
    if (release_memory && b->bytes) give_memory(guest::to_guest(b), b->bytes, kBodyMemory);
}
void add_user(Body* b) {
    if (b->bytes) ++b->users;
}
void remove_user(Body* b) {
    if (b->bytes && !--b->users) destroy(b, true);
}

void set_shape(Body* b, addr shape) {
    const bool had = b->shape != 0;
    if (had && !g_foreign) remove_user(guest::ptr<Shape>(b->shape));
    b->shape = shape;
    if (!g_foreign) add_user(guest::ptr<Shape>(shape));
    float size[3];
    measure(shape, motion_of(*b), size);
    if (had && b->penetration != FLT_MAX) b->penetration = -1;
    if (b->penetration <= 0) b->penetration = penetration_for(size);
}

void set_centre(Body* b, const Vector* own) {
    set_centre_of_mass(motion_of(*b), own);
    float size[3];
    measure(b->shape, motion_of(*b), size);
}

const Property* property_of(const Body* b, uint32_t key) {
    for (int32_t i = 0; i < b->properties.count; ++i)
        if (const Property* const p = guest::ptr<Property>(b->properties.items) + i; p->key == key) return p;
    return nullptr;
}
void set_property(Body* b, uint32_t key, uint32_t low, uint32_t high) {
    if (property_of(b, key)) return;
    *guest::ptr<Property>(append(b->properties, sizeof(Property))) = {key, 0, {low, high}};
}
void take_property(Body* b, uint32_t (&value)[2], uint32_t key) {
    const Property* const p = property_of(b, key);
    if (!p) {
        value[0] = value[1] = 0;
        return;
    }
    value[0] = p->value[0], value[1] = p->value[1];
    Property* const all = guest::ptr<Property>(b->properties.items);
    const auto i = uint32_t(p - all);
    --b->properties.count;
    std::memmove(all + i, all + i + 1, (uint32_t(b->properties.count) - i) * sizeof(Property));
}

void change_motion(Body* b, uint32_t type, bool falls_now, bool fell, const float* time) {
    if (falls_now) {
        if (!fell) {                                       // what it was when it fell comes back
            Motion* const led = &motion_of(*b);
            Motion* const kept = guest::ptr<Motion>(led->held.saved);
            b->motion = led->held.saved;
            b->quality = uint16_t(led->held.saved_quality);
            copy_state(*led, *kept);
            led->held.saved = 0;
            drop(led);
        }
        Motion* const old = &motion_of(*b);
        if (kind_of_motion(old->table) != MotionKind(type) && type != kDynamic) {
            Matrix inertia;
            get_inertia_local(*old, kind_of_motion(old->table), &inertia);
            Motion* const m = create_motion(type, {&old->sweep.now.row[3], &old->sweep.turn[1], mass_of(*old), inertia.row, &old->sweep.own_centre,
                old->sweep.most_speed, old->sweep.most_spin});
            copy_state(*old, *m);
            m->damping = old->damping, m->spin_damping = old->spin_damping;
            b->motion = guest::to_guest(m);
            drop(old);
        }
    } else {
        Motion* const old = &motion_of(*b);
        const MotionKind k = type == kUnmoving ? MotionKind::Fixed : MotionKind::Keyframed;
        Motion* const m = new_motion(k, &old->sweep.now.row[3], &old->sweep.turn[1]);
        if (k == MotionKind::Fixed) {
            copy_sweep(*m, *old);
            if (const float per_second = m->sweep.centre[1].w; per_second != 0)
                step_to(*m, time ? *time : float(x87(1.0f) / per_second + m->sweep.centre[0].w));
        } else copy_state(*old, *m);
        if (fell) {
            m->held.saved = b->motion, m->held.saved_quality = b->quality;
            b->motion = guest::to_guest(m);
        } else {
            m->held.saved = old->held.saved, m->held.saved_quality = old->held.saved_quality;
            b->motion = guest::to_guest(m);
            drop(old);
        }
        b->quality = uint16_t((type != kUnmoving) + 1);
    }
    b->transform = b->motion + uint32_t(offsetof(Motion, sweep));
    b->fixed = type == kUnmoving;
    b->moved = type == kUnmoving || type == kLed;
}
} // namespace xmn::bodies
