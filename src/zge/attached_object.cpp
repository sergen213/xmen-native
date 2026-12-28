// Objects of the scene that only know the names of a model and of one of its bones, and join it when it is there.
#include "zge/animation.h"
#include "zge/chunk_file.h"
#include "zge/light.h"
#include "zge/memory.h"
#include "zge/model.h"
#include "zge/original.h"
#include "zge/ragdoll.h"
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
constexpr uint32_t kAttachedEntry = 7;
struct Attached {                                       // SceneObject::unknown_44
    enum Change : uint32_t { Moved = 1, Turned = 2 };
    Vector place;
    Quaternion turn;
    uint32_t name, parent_name, parent_bone, unknown_2c;
    Vector pose_place;
    Quaternion pose_turn;
    uint32_t extra_name;
    uint32_t changed : 2, extra_bytes : 30;
    AnyPtr extra;
    uint32_t unknown_5c;
};
static_assert(sizeof(Attached) == 0x60);
struct AttachedRecord { uint32_t bytes, name, parent_name, parent_bone; float place[3]; Quaternion turn; };
static_assert(sizeof(AttachedRecord) == 0x2c);

Attached* data_of(const SceneObject* o) { return ptr<Attached>(o->own_data); }
void put(Vector* to, const Vector& v) { to->x = v.x; to->y = v.y; to->z = v.z; }
SceneObject* create_object(Attached** data) {
    SceneObject* const o = create_scene_object(kAttachedEntry);
    *data = static_cast<Attached*>(engine_heap().allocate(16, sizeof(Attached)));
    o->type = {original::kAttachedType};
    o->own_data = guest::to_guest(*data);
    return o;
}
AnyPtr take_extra(uint32_t bytes) { return {guest::to_guest(bytes ? engine_heap().allocate(16, bytes) : nullptr)}; }
} // namespace

uint32_t extra_name_of(const SceneObject* o) { return data_of(o)->extra_name; }
addr extra_of(const SceneObject* o) { return data_of(o)->extra.value; }
bool may_attach() { return ref<uint8_t>(original::kMayAttach) != 0; }
void list_attached(SceneObject* o) { list_named(o, kAttachedEntry, data_of(o)->name); }
void unlist_attached(SceneObject* o) { unlist_named(o, kAttachedEntry); }
SceneObject* create_attached_object() {
    Attached* a;
    SceneObject* const o = create_object(&a);
    std::memset(static_cast<void*>(a), 0, sizeof *a);
    list_attached(o);
    return o;
}
int read_attached_object(ChunkReader* r, void*) {
    Attached* a;
    SceneObject* const o = create_object(&a);
    std::memset(static_cast<void*>(a), 0, sizeof *a);
    const port::Temporary<AttachedRecord> record;
    AttachedRecord& c = *record;
    r->read(&c);
    a->name = c.name;
    a->parent_name = c.parent_name;
    a->parent_bone = c.parent_bone;
    a->place = {c.place[0], c.place[1], c.place[2], 0};
    a->turn = c.turn;
    put(&o->place, a->place);
    o->turn = a->turn;
    list_attached(o);
    o->name = c.name;
    const uint32_t bytes = r->level->child_bytes;
    if (bytes != c.bytes) {
        r->read(&a->extra_name);
        if (const uint32_t extra = bytes - c.bytes - 4) {
            a->extra = take_extra(extra);
            a->extra_bytes = extra & 0x3fffffff;
            r->read(a->extra.get(), extra);
        }
    }
    return 1;
}
int attached_removed(SceneObject* o) {
    if (Attached* const a = data_of(o)) {
        if (a->extra) engine_heap().release(a->extra.get());
        engine_heap().release(a);
    }
    unlist_attached(o);
    return 1;
}
SceneObject* copy_attached(SceneObject* from, uint32_t) {
    Attached* a;
    SceneObject* const o = create_object(&a);
    const Attached* const old = data_of(from);
    std::memcpy(static_cast<void*>(a), old, sizeof *a);
    if (old->extra) {
        a->extra = take_extra(old->extra_bytes);
        std::memcpy(a->extra.get(), old->extra.get(), old->extra_bytes);
    }
    if (from->flags & SceneObject::Listed) list_attached(o);
    return o;
}
int attached_moved(SceneObject* o, const Vector* v) {
    put(&data_of(o)->place, *v);
    return 1;
}
int attached_turned(SceneObject* o, const Quaternion* q) {
    data_of(o)->turn = *q;
    return 1;
}
uint32_t attached_name(SceneObject* o) { return data_of(o)->name; }
int attached_updated(SceneObject* o) {
    Attached* const a = data_of(o);
    if (const Pose* const pose = main_pose(o)) {
        if (pose->changed & BonePose::Turned) {
            a->pose_turn = pose->bones->turn;
            a->changed |= Attached::Turned;
        }
        if (pose->changed & BonePose::Placed) {
            put(&a->pose_place, pose->bones->place);
            a->changed |= Attached::Moved;
        }
    }
    if (a->changed & Attached::Turned) {
        const Quaternion &t = a->turn, &q = a->pose_turn;
        o->turn = {q.x * t.w + q.z * t.y + t.x * q.w - q.y * t.z, q.y * t.w - q.z * t.x + t.y * q.w + t.z * q.x, q.y * t.x + q.z * t.w - t.y * q.x + t.z * q.w,
            q.w * t.w - t.x * q.x - q.y * t.y - q.z * t.z};
        a->changed &= ~uint32_t(Attached::Turned);
    }
    if (a->changed & Attached::Moved) {
        a->pose_place.w = 0;
        put(&o->place, placed_in(a->turn, a->place, a->pose_place));
        a->changed &= ~uint32_t(Attached::Moved);
    }
    return 1;
}

int attach_if_there(SceneObject* o, const AttachRequest* request) {
    const Attached* const a = data_of(o);
    if ((o->family && o->family->parent) || !a->parent_name) return 1;
    if (request && a->parent_name != request->name) return 1;
    SceneObject* parent = request ? request->object.get() : nullptr;
    if (!parent) parent = find_scene_object(a->parent_name, 0, nullptr);
    if (!parent) if (GraphicObject* const g = original::find_graphic_object(a->parent_name, 0, 0)) parent = model_object_of(g, 1);
    if (!parent) return 1;
    auto* const m = static_cast<ModelInstance*>(parent->target.get());
    ModelPart* part = a->parent_bone ? find_part(m, a->parent_bone) : nullptr;
    if (!part) part = m->parts.get();
    attach(o, parent, part);

    // From the world into the bone.
    const TemporaryMatrix bone, inverse, inside;
    const TemporaryMatrix world;
    set_axes(&*world, a->turn);
    put(&(*world).row[3], a->place);
    bone_matrix(m, part, &*bone, 0);
    invert_rigid(&*inverse, &*bone);
    multiply(&*inside, *world, *inverse);
    move(o, &(*inside).row[3]);
    const port::Temporary<Quaternion> q;
    *q = quaternion_of(*inside);
    turn(o, &*q);
    return 1;
}
} // namespace xmn::zge
