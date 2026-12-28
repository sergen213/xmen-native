// Scene objects that show an emitter: a place that particles and pieces come out of.
#include "zge/animation.h"
#include "zge/emitter.h"
#include "zge/entity.h"
#include "zge/level.h"
#include "zge/model.h"
#include "zge/level_grid.h"
#include "zge/light.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/scene.h"

namespace xmn::zge {
using guest::ptr;
using guest::ref;
struct NamedEntry { uint32_t unknown_00, name, kind; AnyPtr what; }; // all things that can be found by their name
namespace {
constexpr uint32_t kEmitterKind = 6;
Pool* places() { return ptr<Pool>(ref<addr>(original::kEmitterPlacePool)); }
Pool* named() { return ptr<Pool>(ref<addr>(original::kNamedEntries)); }
Emitter* emitter_of(const SceneObject* o) { return static_cast<Emitter*>(o->target.get()); }
TargetPlace* place_of(const SceneObject* o) { return ptr<TargetPlace>(o->own_data); }
void put(Vector* to, const Vector& v) { to->x = v.x; to->y = v.y; to->z = v.z; }
// pose * object, in the order in which the original adds.
Quaternion turned_by(const Quaternion& t, const Quaternion& p) {
    return {t.y * p.z + p.w * t.x + p.x * t.w - t.z * p.y, t.w * p.y - p.z * t.x + t.y * p.w + t.z * p.x, t.w * p.z + p.y * t.x - t.y * p.x + t.z * p.w, p.w * t.w - p.x * t.x - t.y * p.y - t.z * p.z};
}
} // namespace
// The room of the level that holds the place: by its box, then by its six planes.
Zone* zone_at(const Vector* v) {
    const auto* const boxes = ptr<float[6]>(original::kZoneBoxes);
    const auto* const zones = ptr<Ptr<Zone>>(original::kZones);
    for (int32_t i = ref<int32_t>(original::kFirstZone); i < 128; ++i) {
        const float* const b = boxes[i];
        if (!(v->x >= b[0] && b[3] >= v->x && v->y >= b[1] && b[4] >= v->y && v->z >= b[2] && b[5] >= v->z)) continue;
        const Zone& z = *zones[i];
        if (!(z.flags & Zone::WithPlanes)) return zones[i].get();
        bool inside = true;
        for (const Quaternion& n : z.planes) if (0 > n.z * v->z + n.y * v->y + n.x * v->x + n.w) { inside = false; break; }
        if (inside) return zones[i].get();
    }
    return nullptr;
}
void move_emitter(Emitter* b, const Matrix* m) {
    b->matrix = *m;
    put(&b->place, m->row[3]);
    b->zone = ptr_to(zone_at(&m->row[3]));
    if (b->flags & 2) put(&b->place_before, b->matrix.row[3]);
}

const Pose* main_pose(const SceneObject* o) {
    const Pose* pose = o->poses.get();
    while (pose && pose->name != Pose::kMain) pose = pose->next.get();
    return pose;
}
Vector placed_in(const Quaternion& q, const Vector& place, const Vector& v) {
    Matrix m;
    set_axes(&m, q);
    const Vector* const r = m.row;
    const auto one = [&](float Vector::*c) { return place.*c + ((v.x * r[0].*c + v.y * r[1].*c) + (v.z * r[2].*c + 0.0f)); };
    return {one(&Vector::x), one(&Vector::y), one(&Vector::z), 0};
}
void TargetPlace::take_pose(const SceneObject* o) {
    const Pose* const pose = main_pose(o);
    if (pose && pose->changed & BonePose::Turned) {
        pose_turn = pose->bones->turn;
        turned = 1;
    }
    if (pose && pose->changed & BonePose::Placed) {
        put(&pose_place, pose->bones->place);
        moved = 1;
    }
}
Vector TargetPlace::whole_place() {
    pose_place.w = 0;
    return placed_in(turn, place, pose_place);
}
int body_moved(SceneObject* o, const Vector* v) {
    TargetPlace* const p = place_of(o);
    put(&p->place, *v);
    p->moved = 1;
    return 1;
}
int body_turned(SceneObject* o, const Quaternion* q) {
    TargetPlace* const p = place_of(o);
    p->turn = *q;
    p->turned = 1;
    return 1;
}
int body_updated(SceneObject* o) {
    TargetPlace* const p = place_of(o);
    p->take_pose(o);
    Emitter* const b = emitter_of(o);
    if (p->turned) {
        Matrix m = b->matrix;
        set_axes(&m, turned_by(p->turn, p->pose_turn));
        move_emitter(b, &m);
        // The original leaves the fourth column to its stack: its matrix is at esp + 0x40, and nothing writes 0x4c, 0x5c, 0x6c and 0x7c before
        // the call at 0x462fcd.
        for (const Vector& row : b->matrix.row) port::garbage(&row.w, 4);
        p->turned = 0;
    }
    if (p->moved) {
        const Vector place = p->whole_place();
        Matrix to = b->matrix;
        to.row[3].x = place.x;
        to.row[3].y = place.y;
        to.row[3].z = place.z;
        move_emitter(b, &to);
        p->moved = 0;
    }
    return 1;
}
int body_hidden(SceneObject* o, uint32_t hidden) {     // the wrong way round in the original, as for lights: the flag means shown
    Emitter* const b = emitter_of(o);
    b->flags = uint8_t((b->flags & ~1u) | (hidden != 0));
    return 1;
}
uint32_t body_name(SceneObject* o) { return emitter_of(o)->name; }
void body_bone_names(SceneObject* o, uint32_t* to) { *to = emitter_of(o)->name; }

void list_named(SceneObject* o, uint32_t kind, uint32_t name) {
    if (o->flags & SceneObject::Listed) return;
    if (ref<uint32_t>(original::kNamesReady)) {
        auto* const e = static_cast<NamedEntry*>(take(named()));
        *e = {0, name, (e->kind & 0xffff0000) | 0x10000 | kind, {guest::to_guest(o)}};
    }
    o->flags |= SceneObject::Listed;
}
void unlist_named(SceneObject* o, uint32_t kind) {
    if (!(o->flags & SceneObject::Listed)) return;
    const Pool* const pool = named();
    for (Link* l = pool ? pool->used.first.get() : nullptr; l; l = l->next.get()) {
        auto* const e = reinterpret_cast<NamedEntry*>(static_cast<PoolLink*>(l) + 1);
        if ((e->kind & 0xff) != kind || e->what.value != guest::to_guest(o)) continue;
        give_back(named(), e);
        break;
    }
    o->flags &= ~uint32_t(SceneObject::Listed);
}
void list_body(SceneObject* o) { list_named(o, kEmitterKind, emitter_of(o)->name); }
void unlist_body(SceneObject* o) { unlist_named(o, kEmitterKind); }
int body_object_removed(SceneObject* o) {
    if (TargetPlace* const p = place_of(o)) give_back(places(), p);
    release_emitter(emitter_of(o));
    unlist_body(o);
    return 1;
}
SceneObject* copy_body_object(SceneObject* o, uint32_t flags) {
    Emitter* const b = copy_emitter(emitter_of(o), flags >> 1 & 1);
    SceneObject* const to = create_emitter_object(b, 1);
    release_emitter(b);                          // the object has one of its own
    return to;
}
SceneObject* create_emitter_object(Emitter* b, uint32_t listed) {
    SceneObject* const o = create_scene_object(SceneObject::Emitter);
    if (!o) return nullptr;
    o->type = {original::kBodyObjectType};
    o->target = {guest::to_guest(b)};
    ++b->users;
    restart_poses(o);
    if (ref<uint32_t>(b->settings.value + 0x1bc) >> 2 & 1) o->flags |= SceneObject::KeepsTurn;
    if (listed) list_body(o);
    o->name = o->type && o->type->name ? o->type->name(o) : 0;
    auto* const p = static_cast<TargetPlace*>(take(places()));
    o->own_data = guest::to_guest(p);
    p->moved = p->turned = 0;
    p->turn = p->pose_turn = {0, 0, 0, 1};
    p->place = p->pose_place = {0, 0, 0, 0};
    return o;
}

namespace {
void each_emitter(const ModelLoaded* only) {
    const Pool* const all = ref<Ptr<Pool>>(original::kEmitters).get();
    if (!all) return;
    for (Link* at = all->used.first.get(); at;) {
        Link* const node = at;
        at = at->next.get();                             // the header of an element of the pool is 16 bytes
        if (!attach_emitter_to_model(reinterpret_cast<Emitter*>(reinterpret_cast<uint8_t*>(node) + 0x10), only)) return;
    }
}
} // namespace
int attach_emitter_to_model(Emitter* e, const ModelLoaded* only) {
    const uint32_t number = e->model_part, model = e->model;
    if (!model) {
        if (!only) create_emitter_object(e, 1);
        return 1;
    }
    if (only && model != only->name) return 1;
    SceneObject* on = only ? only->object.get() : nullptr;
    if (!on) on = find_scene_object(model, 0, nullptr);
    if (!on) {
        GraphicObject* const found = find_graphic_object(model, 0, 0);
        if (!found) return 1;
        on = model_object_of(found, 1);
        if (!on) return 1;
    }
    SceneObject* const o = create_emitter_object(e, 1);
    if (!o) return 1;
    ModelPart* part = nullptr;
    const auto* const instance = guest::ptr<ModelInstance>(on->target.value);
    if (number)
        for (uint32_t i = 0; i < instance->count && !part; ++i)
            if (instance->parts.get()[i].number == number) part = &instance->parts.get()[i];
    if (!part) part = instance->parts.get();
    attach(o, on, part);
    move(o, reinterpret_cast<const Vector*>(&e->matrix.row[3]));
    o->turn = quaternion_of(e->matrix);
    return 1;
}
void attach_emitters() { each_emitter(nullptr); }
void attach_emitters_of_model(SceneObject* object, uint32_t name) {
    const ModelLoaded only{ptr_to(object), name};
    each_emitter(&only);
}
} // namespace xmn::zge
