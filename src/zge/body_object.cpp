// Scene objects that move a body of the physics.
#include "zge/animation.h"
#include "zge/entity.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/scene.h"

namespace xmn::zge {
using guest::ptr;
using guest::ref;
struct BodyPlace {                                      // SceneObject::unknown_44: the object, and its first bone within it
    Vector place;
    Quaternion turn;
    Vector pose_place;
    Quaternion pose_turn;
    uint32_t moved, turned;                             // what the body does not know yet
    uint32_t unknown_48[2];
};
struct NamedEntry { uint32_t unknown_00, name, kind; AnyPtr what; }; // all things that can be found by their name
namespace {
constexpr uint32_t kBodyKind = 6;
Pool* places() { return ptr<Pool>(ref<addr>(original::kBodyPlacePool)); }
Pool* named() { return ptr<Pool>(ref<addr>(original::kNamedEntries)); }
Body* body_of(const SceneObject* o) { return static_cast<Body*>(o->target.get()); }
BodyPlace* place_of(const SceneObject* o) { return ptr<BodyPlace>(o->unknown_44); }
void put(Vector* to, const Vector& v) { to->x = v.x; to->y = v.y; to->z = v.z; }
// pose * object, in the order in which the original adds.
Quaternion turned_by(const Quaternion& t, const Quaternion& p) {
    return {t.y * p.z + p.w * t.x + p.x * t.w - t.z * p.y, t.w * p.y - p.z * t.x + t.y * p.w + t.z * p.x, t.w * p.z + p.y * t.x - t.y * p.x + t.z * p.w, p.w * t.w - p.x * t.x - t.y * p.y - t.z * p.z};
}
} // namespace
// The room of the level that holds the place: by its box, then by its six planes.
Zone* zone_at(const Vector* v) {
    struct Planes { uint32_t unknown_00[3]; uint32_t flags; uint32_t unknown_10[4]; Quaternion plane[6]; };
    const auto* const boxes = ptr<float[6]>(original::kZoneBoxes);
    const auto* const zones = ptr<Ptr<Zone>>(original::kZones);
    for (int32_t i = ref<int32_t>(original::kFirstZone); i < 128; ++i) {
        const float* const b = boxes[i];
        if (!(v->x >= b[0] && b[3] >= v->x && v->y >= b[1] && b[4] >= v->y && v->z >= b[2] && b[5] >= v->z)) continue;
        const auto& p = *ptr<Planes>(zones[i].value);
        if (!(p.flags & 8)) return zones[i].get();
        bool inside = true;
        for (const Quaternion& n : p.plane) if (0 > n.z * v->z + n.y * v->y + n.x * v->x + n.w) { inside = false; break; }
        if (inside) return zones[i].get();
    }
    return nullptr;
}
void move_body(Body* b, const Matrix* m) {
    b->matrix = *m;
    put(&b->unknown_80, m->row[3]);
    b->zone = ptr_to(zone_at(&m->row[3]));
    if (b->flags & 2) put(&b->unknown_60, b->matrix.row[3]);
}

int body_moved(SceneObject* o, const Vector* v) {
    BodyPlace* const p = place_of(o);
    put(&p->place, *v);
    p->moved = 1;
    return 1;
}
int body_turned(SceneObject* o, const Quaternion* q) {
    BodyPlace* const p = place_of(o);
    p->turn = *q;
    p->turned = 1;
    return 1;
}
int body_updated(SceneObject* o) {
    BodyPlace* const p = place_of(o);
    const Pose* pose = o->poses.get();
    while (pose && pose->name != Pose::kMain) pose = pose->next.get();
    if (pose && pose->changed & BonePose::Turned) {
        p->pose_turn = pose->bones->turn;
        p->turned = 1;
    }
    if (pose && pose->changed & BonePose::Placed) {
        put(&p->pose_place, pose->bones->place);
        p->moved = 1;
    }
    Body* const b = body_of(o);
    if (p->turned) {
        Matrix m = b->matrix;
        set_axes(&m, turned_by(p->turn, p->pose_turn));
        move_body(b, &m);
        // The original leaves the fourth column to its stack: its matrix is at esp + 0x40, and nothing writes 0x4c, 0x5c, 0x6c and 0x7c before
        // the call at 0x462fcd.
        for (const Vector& row : b->matrix.row) port::garbage(&row.w, 4);
        p->turned = 0;
    }
    if (p->moved) {
        Matrix m{};
        set_axes(&m, p->turn);
        const Vector* const r = m.row;
        p->pose_place.w = 0;
        const Vector v = p->pose_place;
        const auto one = [&](float Vector::*c) { return (v.x * r[0].*c + v.y * r[1].*c) + (v.z * r[2].*c + 0.0f); };
        Matrix to = b->matrix;
        to.row[3].x = p->place.x + one(&Vector::x);
        to.row[3].y = p->place.y + one(&Vector::y);
        to.row[3].z = p->place.z + one(&Vector::z);
        move_body(b, &to);
        p->moved = 0;
    }
    return 1;
}
int body_hidden(SceneObject* o, uint32_t hidden) {
    Body* const b = body_of(o);
    b->flags = uint8_t((b->flags & ~1u) | (hidden != 0));
    return 1;
}
uint32_t body_name(SceneObject* o) { return body_of(o)->name; }
void body_bone_names(SceneObject* o, uint32_t* to) { *to = body_of(o)->name; }

void list_body(SceneObject* o) {
    if (o->flags & SceneObject::Listed) return;
    if (ref<uint32_t>(original::kNamesReady)) {
        auto* const e = static_cast<NamedEntry*>(take(named()));
        *e = {0, body_of(o)->name, (e->kind & 0xffff0000) | 0x10000 | kBodyKind, {guest::to_guest(o)}};
    }
    o->flags |= SceneObject::Listed;
}
void unlist_body(SceneObject* o) {
    if (!(o->flags & SceneObject::Listed)) return;
    const Pool* const pool = named();
    for (Link* l = pool ? pool->used.first.get() : nullptr; l; l = l->next.get()) {
        auto* const e = reinterpret_cast<NamedEntry*>(static_cast<PoolLink*>(l) + 1);
        if ((e->kind & 0xff) != kBodyKind || e->what.value != guest::to_guest(o)) continue;
        give_back(named(), e);
        break;
    }
    o->flags &= ~uint32_t(SceneObject::Listed);
}
int body_object_removed(SceneObject* o) {
    if (BodyPlace* const p = place_of(o)) give_back(places(), p);
    original::release_body(body_of(o));
    unlist_body(o);
    return 1;
}
SceneObject* copy_body_object(SceneObject* o, uint32_t flags) {
    Body* const b = original::copy_body(body_of(o), flags >> 1 & 1);
    SceneObject* const to = create_body_object(b, 1);
    original::release_body(b);                          // the object has one of its own
    return to;
}
SceneObject* create_body_object(Body* b, uint32_t listed) {
    SceneObject* const o = create_scene_object(SceneObject::Body);
    if (!o) return nullptr;
    o->type = {original::kBodyObjectType};
    o->target = {guest::to_guest(b)};
    ++b->users;
    restart_poses(o);
    if (ref<uint32_t>(b->unknown_90.value + 0x1bc) >> 2 & 1) o->flags |= SceneObject::KeepsTurn;
    if (listed) list_body(o);
    o->name = o->type && o->type->name ? o->type->name(o) : 0;
    auto* const p = static_cast<BodyPlace*>(take(places()));
    o->unknown_44 = guest::to_guest(p);
    p->moved = p->turned = 0;
    p->turn = p->pose_turn = {0, 0, 0, 1};
    p->place = p->pose_place = {0, 0, 0, 0};
    return o;
}
} // namespace xmn::zge
