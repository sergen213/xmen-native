#include "zge/model.h"
#include "zge/animation.h"
#include "zge/chunk_file.h"
#include "zge/level.h"
#include "zge/level_grid.h"
#include "zge/light.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/ragdoll.h"
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
constexpr addr kModelFlags = 0x4a47498, kModels = 0x4a4749c, kMadeModel = 0x4a474a0, kNextPart = 0x4a474a4, kInsideOfModel = 0x4a474a8, kNoMatrix = 0x85cee0;
constexpr addr kModelType = 0x85cf74, kDrawnModels = 0x49cf0cc, kListDrawnModels = 0x49cf0c8;
constexpr uint32_t kModelEntry = 1, kUsers = 0x10000000, kUsersMask = 0xf0000000;
constexpr float kSmall = 1e-05f, kBoxMargin = 0.01f;
// Flags of a graphic object, and those in its second word.
constexpr uint32_t kWithParts = 4, kSkinned = 8, kPlaceIsOld = 0x8000000, kInModel = 0x10000000, kInLevel = 0x20000000;
constexpr uint32_t kMirrored = 8, kPoseIsNew = 0x40, kBoxFollows = 0x400000;
Pool* models() { return ptr<Pool>(ref<addr>(kModels)); }
ModelInstance* element(Link* l) { return reinterpret_cast<ModelInstance*>(static_cast<PoolLink*>(l) + 1); }
template <class F> ModelInstance* first_model(F wanted) {
    if (models()) for (Link* l = models()->used.first.get(); l; l = l->next.get()) if (wanted(*element(l))) return element(l);
    return nullptr;
}
void put(Vector* to, const Vector& v) { to->x = v.x; to->y = v.y; to->z = v.z; }
Matrix unit() { return {{{1.0f, 0, 0, 0}, {0, 1.0f, 0, 0}, {0, 0, 1.0f, 0}, {0, 0, 0, 1.0f}}}; }
void scale_axes(Matrix* m, const Vector& by) {
    const float f[] = {by.x, by.y, by.z};
    for (int i = 0; i < 3; ++i) { Vector& v = m->row[i]; v.x = v.x * f[i]; v.y = v.y * f[i]; v.z = v.z * f[i]; }
}
GraphicObject* topmost(GraphicObject* o) {
    while (o->links && o->links->parent) o = o->links->parent.get();
    return o;
}
using VisitGraphic = Callback<int(GraphicObject*, void*)>;
int visit_children(GraphicObject* o, addr visit, void* context) { return port::Original<int(GraphicObject*, addr, void*)>{"xmen", 0x42e740, port::Convention::Cdecl}(o, visit, context); }
void find_world(GraphicObject* o, const PartPose* parent) { port::OriginalAt<void(const PartPose*, GraphicObject*), port::At::None, port::At::Eax, port::At::Ecx>{0x42eb60}(parent, o); }
void delete_object(GraphicObject* o, uint32_t with_children) { port::Original<int(GraphicObject*, uint32_t)>{"xmen", 0x42de60, port::Convention::Cdecl}(o, with_children); }
GraphicObject* copy_object(GraphicObject* o, uint32_t flags) { return port::Original<GraphicObject*(GraphicObject*, uint32_t)>{"xmen", 0x42dfa0, port::Convention::Cdecl}(o, flags); }
void hand_down(GraphicObject* o) {                       // the matrix reaches the children
    if (!(o->flags & kPlaceIsOld)) return;
    o->flags &= ~kPlaceIsOld;
    find_world(o, nullptr);
    visit_children(o, 0x42ee40, &o->matrix);
}
void add_child(ModelPart* parent, ModelPart* c) {
    c->parent = ptr_to(parent);
    if (!parent) return;
    c->sibling = parent->child;
    parent->child = ptr_to(c);
}
// How the original adds up differs from function to function.
Vector transformed(const Matrix& m, const Vector& v) {
    const Vector *const r = m.row;
    return {r[0].x * v.x + r[1].x * v.y + r[2].x * v.z + r[3].x, r[2].y * v.z + r[1].y * v.y + r[0].y * v.x + r[3].y, r[2].z * v.z + r[1].z * v.y + r[0].z * v.x + r[3].z, 0};
}
} // namespace

// ---- making and releasing ----------------------------------------------------------------------------------------------------------------
int start_models() {
    ref<uint32_t>(kModelFlags) |= 1;
    ref<addr>(kModels) = guest::to_guest(create_pool(sizeof(ModelInstance), 0x240, 0, 0, 0x45ac20)); // release()
    add_chunk_handler(0x4f424f4d, 0x4589f0);             // MOBO: read_skeleton()
    add_chunk_handler(0x324c444d, 0x458d50);             // MDL2: read_model()
    add_chunk_handler(0x444c444d, 0x594ff0);             // MDLD
    add_chunk_handler(0x424c444d, 0x458eb0);             // MDLB: read_bones()
    return 1;
}
ModelInstance* create_model(uint32_t single) {
    auto* const m = static_cast<ModelInstance*>(take(models()));
    *m = {};
    m->type = 1;
    m->turn.w = 1.0f;
    m->size = {1.0f, 1.0f, 1.0f, 0};
    if (single == 1) m->flags |= ModelInstance::Single;
    return m;
}
void create_parts(ModelInstance* m, uint32_t count, uint32_t room) {
    const auto zeroed = [](uint32_t bytes) { return bytes ? guest::to_guest(allocate_zeroed(&engine_heap(), 1, bytes)) : 0; };
    m->count = count;
    m->room = room;
    m->parts.value = zeroed(room * sizeof(ModelPart));
    if (!(m->flags & ModelInstance::Single)) return;
    m->poses.value = zeroed(room * sizeof(PartPose));
    m->names.value = zeroed(room * 32);
}
void join_parts(ModelPart* parts, uint32_t count, PartPose* poses, char (*names)[32]) {
    for (uint32_t i = 0; i < count; ++i) {
        parts[i].pose = ptr_to(&poses[i]);
        poses[i].in_parent = poses[i].matrix = unit();
        parts[i].name = ptr_to<const char>(names[i]);
    }
}
void copy_parts(ModelPart* to, uint32_t count, const ModelPart* from) {
    const auto same = [&](Ptr<ModelPart> p) { return p ? ptr_to(to + (p.get() - from)) : Ptr<ModelPart>{}; };
    for (uint32_t i = 0; i < count; ++i) {
        const ModelPart& f = from[i];
        ModelPart& t = to[i];
        t.object = f.object;
        t.number = f.number;
        t.bone = f.bone;
        t.name = f.name;
        t.bone_pose = {};
        t.pose = {};
        put(&t.place, f.place);
        t.child = same(f.child);
        t.sibling = same(f.sibling);
        t.parent = same(f.parent);
    }
}
ModelInstance* copy_model(const ModelInstance* from) {
    ModelInstance* const m = create_model(1);
    create_parts(m, from->count, from->room);
    m->scene_object = {};
    m->flags = from->flags & ~ModelInstance::InLevel;
    m->count = from->count;
    m->room = from->room;
    copy_parts(m->parts.get(), from->count, from->parts.get());
    join_parts(m->parts.get(), m->room, m->poses.get(), m->names.get());
    m->name = from->name;
    m->text = from->text;
    m->can_pose = from->can_pose;
    std::memcpy(m->names.get(), from->names.get(), m->count * 32);
    m->single = from->single;
    return m;
}
void free_model(ModelInstance* m) {
    engine_heap().release(m->parts.get());
    m->parts = {};
    if (m->names) { engine_heap().release(m->names.get()); m->names = {}; }
    if (m->poses) { engine_heap().release(m->poses.get()); m->poses = {}; }
    m->type = ~0u;
    give_back(models(), m);
}
int release(ModelInstance* m) {
    if (m->flags & ModelInstance::IsCopy) delete_object(m->root(), 1);
    else if (m->flags & ModelInstance::Single) delete_object(m->single.get(), 0);
    else for (uint32_t i = 0; i < m->count; ++i) delete_object(m->parts.get()[i].object.get(), 0);
    if (m->flags & ModelInstance::InLevel) {
        PointerArray* const all = level_grid()->unknown_68.get();
        int32_t i = -1;
        for (int32_t k = 0; k < all->count; ++k) if (all->items.get()[k].value == guest::to_guest(m)) { i = k; break; }
        remove_at(all, i);
        all->flags |= PointerArray::Unsorted;
    }
    free_model(m);
    return 1;
}
ModelInstance* find_model(uint32_t name, uint32_t index) { return first_model([&](const ModelInstance& m) { return m.name == name && !index--; }); }
ModelInstance* model_of(const GraphicObject* o) { return first_model([&](const ModelInstance& m) { return m.root() == o; }); }

// ---- a model out of the objects of the level ---------------------------------------------------------------------------------------------
int count_parts(GraphicObject* o, uint32_t* count) {
    if (!(o->flags & kWithParts)) return 1;
    ++*count;
    return visit_children(o, 0x459ad0, count) != 0;
}
int add_parts(GraphicObject* o, ModelPart* parent) {
    if (!(o->flags & kWithParts)) return 1;
    auto& next = ref<Ptr<ModelPart>>(kNextPart);
    ModelPart* const p = next.get();
    next = ptr_to(p + 1);
    uint32_t& users = o->unknown_1c;
    if (ref<uint32_t>(kInsideOfModel)) users = ((users & kUsersMask) + kUsers) | (users & ~kUsersMask);
    p->number = o->name;
    p->bone = ref<uint32_t>(o->unknown_0c.value + 0x58);
    p->pose = ptr_to(reinterpret_cast<PartPose*>(&o->matrix));
    p->bone_pose = {};
    p->object = ptr_to(o);
    p->name = ptr_to<const char>(o->text);
    put(&p->place, o->matrix.row[3]);
    add_child(parent, p);
    return visit_children(o, 0x459b00, p) != 0;
}
int make_model(ModelInstance* pattern, GraphicObject* o, uint32_t how) {
    auto& made = ref<Ptr<ModelInstance>>(kMadeModel);
    made = {};
    if (how & AlsoWithoutParts) { if (!(o->flags & kSkinned)) o->flags |= kWithParts; }
    else if (!(o->flags & (kWithParts | kSkinned))) return 1;
    if (ModelInstance* const m = model_of(o)) { made = ptr_to(m); return 1; }
    const auto start = [&](ModelInstance* m) {
        m->name = o->name;
        m->text = ptr_to<const char>(o->text);
        m->can_pose = 1;
        made = ptr_to(m);
    };
    if (o->flags & kSkinned) {
        if (!(how & UsePattern)) pattern = find_model(o->name, 0);
        if (!pattern) return 1;
        ModelInstance* const m = pattern->single ? copy_model(pattern) : pattern;
        made = ptr_to(m);
        m->single = ptr_to(o);
        o->bones = m->poses;
        start(m);
        o->flags |= kInModel;
        return 1;
    }
    if (!(o->flags & kWithParts)) return 1;
    const port::Temporary<uint32_t> count;
    if (!count_parts(o, &*count)) return 0;
    ModelInstance* const m = create_model(0);
    create_parts(m, *count, *count);
    start(m);
    ref<Ptr<ModelPart>>(kNextPart) = m->parts;
    ref<uint32_t>(kInsideOfModel) = 0;
    return add_parts(o, nullptr);
}
int make_model_for(GraphicObject* o, void*) { make_model(nullptr, o, 0); return 1; }
int copy_state(ModelInstance* to, const ModelInstance* from) {
    put(&to->place, from->place);
    put(&to->size, from->size);
    to->turn = from->turn;
    for (uint32_t i = 0; i < to->count; ++i) to->parts.get()[i].pose->in_parent = from->parts.get()[i].pose->in_parent;
    place(to, to->flags & ModelInstance::Single ? &from->single->matrix : nullptr);
    to->flags |= ModelInstance::Placed;
    return 1;
}
ModelInstance* copy(const ModelInstance* m, uint32_t flags) {
    flags |= 0x400000;
    if (m->root()->flags & kSkinned) flags |= 0x20;
    GraphicObject* const o = copy_object(topmost(m->root()), flags);
    if (!o) return nullptr;
    make_model(const_cast<ModelInstance*>(m), o, UsePattern);
    ModelInstance* const made = ref<Ptr<ModelInstance>>(kMadeModel).get();
    made->flags |= ModelInstance::IsCopy;
    copy_state(made, m);
    return made;
}

// ---- files -------------------------------------------------------------------------------------------------------------------------------
namespace {
struct BoneRecord {
    uint16_t number, parent;                             // from 1; parent 0: none
    float place[3];
    uint32_t id;
    char name[32];
    uint32_t parent_id, bone;
};
static_assert(sizeof(BoneRecord) == 0x3c);
struct SkeletonRecord { uint16_t bones, unknown_02; uint32_t unknown_04, name; };
void read_parts(ChunkReader* r, ModelInstance* m, uint32_t count, uint32_t bytes) {
    auto* const records = static_cast<BoneRecord*>(count ? engine_heap().allocate_high(16, count * sizeof(BoneRecord)) : nullptr);
    r->read(records, bytes);
    m->count = count;
    ModelPart* const parts = m->parts.get();
    join_parts(parts, m->room, m->poses.get(), m->names.get());
    for (uint32_t i = 0; i < count; ++i) {
        const BoneRecord& f = records[i];
        ModelPart& p = parts[i];
        const Vector at{f.place[0], f.place[1], f.place[2], 1.0f};
        p.object = {};
        p.number = f.id;
        p.bone = f.bone;
        p.bone_pose = {};
        p.pose->in_parent.row[3] = at;
        std::strncpy(const_cast<char*>(p.name.get()), f.name, 31);
        p.place = at;
        uint32_t parent = 0;
        if (f.parent) while (parent < i && parts[parent].number != f.parent_id) ++parent;
        add_child(f.parent ? &parts[parent] : nullptr, &p); // one that is not there: the part itself, as in the original
    }
    place_parts(m);
    engine_heap().release(records);
}
}
int read_skeleton(ChunkReader* r, void*) {                // a model without an object
    const port::Temporary<SkeletonRecord> f;
    r->read(&*f);
    const uint32_t bytes = r->level->child_bytes - sizeof(SkeletonRecord);
    ModelInstance* const m = create_model(1);
    create_parts(m, f->bones, f->bones);
    m->name = f->name;
    read_parts(r, m, f->bones, bytes);
    return 1;
}
int read_bones(ChunkReader* r, ModelInstance* m) {
    const port::Temporary<SkeletonRecord> f;
    r->read(&*f);
    const uint32_t bytes = r->level->child_bytes - sizeof(SkeletonRecord);
    m->name = f->name;
    create_parts(m, f->bones, f->bones);
    read_parts(r, m, f->bones, bytes);
    return 1;
}
int read_model(ChunkReader* r, void*) {                   // for an object that is in the level already
    ModelInstance* const m = create_model(1);
    enter_chunk(r);
    read_chunks(r, m);
    leave_chunk(r);
    GraphicObject* const o = find_graphic_object(m->name, 0, 0);
    if (!o) return 1;
    m->single = ptr_to(o);
    o->bones = m->poses;
    m->name = o->name;
    m->can_pose = 1;
    m->text = ptr_to<const char>(o->text);
    put(&m->place, o->world.row[3]);
    m->turn = quaternion_of(o->world);
    o->flags |= kInModel;
    if (LevelGrid* const g = level_grid()) append(g->unknown_68.get(), m);
    if (ref<uint32_t>(kListDrawnModels)) append(ref<Ptr<PointerArray>>(kDrawnModels).get(), m);
    m->flags |= ModelInstance::InLevel;
    return 1;
}

// ---- pose, place and box -----------------------------------------------------------------------------------------------------------------
void place_parts(ModelInstance* m) {
    ModelPart* waiting[64];
    ModelPart** last = waiting;
    *last++ = m->parts.get();
    while (last != waiting) {
        const ModelPart* const p = *--last;
        PartPose& pose = *p->pose;
        if (p->parent) multiply(&pose.matrix, pose.in_parent, p->parent->pose->matrix);
        else pose.matrix = pose.in_parent;
        if (p->child) *last++ = p->child.get();
        if (p->sibling) *last++ = p->sibling.get();
    }
}
void take_pose(ModelInstance* m) {
    if (!m->pose) return;
    const uint32_t changed = m->pose->changed & 7;
    ref<uint8_t>(guest::to_guest(&m->pose->changed)) &= 0xf8;
    if (!changed) return;
    for (uint32_t i = 0; i < m->count; ++i) {
        const ModelPart& p = m->parts.get()[i];
        BonePose* const b = p.bone_pose.get();
        if (!b || !b->set) continue;
        Matrix& to = p.pose->in_parent;
        set_axes(&to, b->turn);
        if (b->set & BonePose::Scaled) scale_axes(&to, b->scale);
        if (b->set & BonePose::Placed) put(&to.row[3], b->place);
        b->set = 0;
    }
    if (m->root()->flags & kSkinned) m->root()->unknown_04[0] |= kPoseIsNew;
}
void place(ModelInstance* m, const Matrix* at) {
    const ModelPart& first = *m->parts;
    if (m->flags & ModelInstance::Single) {
        GraphicObject* const o = m->single.get();
        original::set_object_matrix(o, at);
        if (!m->box_interval) {
            const Vector& now = first.pose->in_parent.row[3];
            const Vector v{now.x - first.place.x, now.y - first.place.y, now.z - first.place.z, 0};
            const Vector *const r = at->row;
            o->origin[0] = r[2].x * v.z + r[1].x * v.y + r[0].x * v.x;
            o->origin[1] = r[2].y * v.z + r[1].y * v.y + r[0].y * v.x;
            o->origin[2] = r[2].z * v.z + r[1].z * v.y + r[0].z * v.x;
        }
        hand_down(o);
        place_parts(m);
        m->root()->flags |= kInModel;
    } else if (at) {
        GraphicObject* const root = first.object.get();
        GraphicObject* const top = topmost(root);
        if (root == top) {
            if (const BonePose* const b = first.bone_pose.get()) {
                set_axes(&top->matrix, b->turn);
                scale_axes(&top->matrix, b->scale);
                put(&top->matrix.row[3], {b->place.x + first.place.x, first.place.y + b->place.y, first.place.z + b->place.z, 0});
            } else if (!(m->flags & ModelInstance::Placed)) {
                Matrix& own = top->matrix;
                const float w = own.row[3].w;
                own = unit();
                own.row[3] = {first.place.x, first.place.y, first.place.z, w};
            }
            const port::Temporary<Matrix> to;
            *to = unit();
            multiply(&*to, top->matrix, *at);
            original::set_object_matrix(top, &*to);
        } else original::set_object_matrix(root, at);
        hand_down(top);
    }
    m->flags &= ~ModelInstance::Placed;
}
int update(ModelInstance* m) {
    const port::Temporary<Matrix> to;
    set_axes(&*to, m->turn);
    put(&to->row[3], m->place);
    if (m->flags & ModelInstance::Scaled) {
        Matrix size = unit();
        scale_axes(&size, m->size);
        const Matrix given = *to;
        multiply(&*to, size, given);
    }
    if (m->flags & ModelInstance::NewPose) take_pose(m);
    place(m, &*to);
    if (!m->box_interval) return 1;
    if (m->box_age + 1 < m->box_interval) ++m->box_age;
    else update_box(m);
    return 1;
}
int set_scale(ModelInstance* m, const Vector* v) {
    put(&m->size, *v);
    const auto differs = [](float f) { return !(kSmall > __builtin_fabsf(f - 1.0f)); };
    if (differs(m->size.x) || differs(m->size.y) || differs(m->size.z)) m->flags |= ModelInstance::Scaled;
    else m->flags &= ~ModelInstance::Scaled;
    return 1;
}
void set_pose(ModelInstance* m, Pose* pose) {
    m->pose = ptr_to(pose);
    if (m->can_pose) for (uint32_t i = 0; i < m->count; ++i) {
        ModelPart& p = m->parts.get()[i];
        p.bone_pose = {};
        BonePose* b = pose->bones.get();
        BonePose* const end = b + pose->bone_count;
        while (b != end && b->bone != p.bone) ++b;
        if (b == end) continue;
        p.bone_pose = ptr_to(b);
        if (!p.object) continue;
        put(&b->place, p.place);
        b->set |= BonePose::Placed;
        if (b->owner) mark_changed(b->owner.get());
    }
    m->flags |= ModelInstance::NewPose;
}
int add_bone_to_box(ModelInstance* m, ModelPart* p, Box* box) {
    Matrix at;
    const Vector v = bone_matrix(m, p, &at, 1)->row[3];
    if (!p->parent) { put(&box->low, v); put(&box->high, v); return 1; }
    for (float Vector::*c : {&Vector::x, &Vector::y, &Vector::z}) {
        if (box->low.*c > v.*c) box->low.*c = v.*c;
        if (v.*c > box->high.*c) box->high.*c = v.*c;
    }
    return 1;
}
void set_box(GraphicObject* o, const Box* within) {
    box_around(&o->box, &o->world, within);
    for (float Vector::*c : {&Vector::x, &Vector::y, &Vector::z}) {
        o->box.low.*c = o->box.low.*c - kBoxMargin;
        o->box.high.*c = o->box.high.*c + kBoxMargin;
    }
}
void update_box(ModelInstance* m) {
    GraphicObject* const o = m->root();
    if (o->flags & kInLevel) put_into_sectors(o, 0);
    visit_parts(m, VisitPart{0x45a630}, &m->box);        // add_bone_to_box()
    for (float Vector::*c : {&Vector::x, &Vector::y, &Vector::z}) {
        m->box.low.*c = m->box.low.*c - m->margin.*c;
        m->box.high.*c = m->margin.*c + m->box.high.*c;
    }
    set_box(o, &m->box);
    port::Original<void(GraphicObject*, uint32_t)>{"xmen", 0x42d2f0, port::Convention::Cdecl}(o, 0);
    if (o->flags & kInLevel) put_into_sectors(o, 1);
    ref<uint8_t>(guest::to_guest(o) + 0x199) = 0;
}
void follow_with_box(ModelInstance* m, const Vector* margin, uint32_t interval) {
    GraphicObject* const o = m->root();
    if (!o || !(m->flags & ModelInstance::Single)) return;
    m->box_interval = uint8_t(interval);
    m->margin = margin ? *margin : Vector{};
    if (m->box_interval) {
        o->unknown_04[0] |= kBoxFollows;
        update_box(m);
        return;
    }
    m->box_age = 0;
    m->box = ref<Box>(o->unknown_0c.value + 0x10);       // of the geometry
    o->unknown_04[0] &= ~kBoxFollows;
}

// ---- parts -------------------------------------------------------------------------------------------------------------------------------
int visit_parts(ModelInstance* m, VisitPart visit, void* context) {
    ModelPart* waiting[64];
    ModelPart** last = waiting;
    *last++ = m->parts.get();
    while (last != waiting) {
        ModelPart* const p = *--last;
        if (!p) break;
        if (!visit.at_depth(112, m, p, context)) return 0;
        if (p->sibling) *last++ = p->sibling.get();
        if (p->child) *last++ = p->child.get();
    }
    return 1;
}
Vector* point_of_bone(const ModelInstance* m, const ModelPart* p, const Vector* v, Vector* to, uint32_t space) {
    Matrix at;
    const Vector *const r = bone_matrix(m, p, &at, space)->row;
    put(to, {r[2].x * v->z + r[0].x * v->x + r[1].x * v->y + r[3].x, r[2].y * v->z + r[1].y * v->y + r[0].y * v->x + r[3].y, r[2].z * v->z + r[1].z * v->y + r[0].z * v->x + r[3].z, 0});
    return to;
}
Vector* place_of_bone(const ModelInstance* m, const ModelPart* p, Vector* to, uint32_t space) {
    if (space & 2) put(to, p->place);
    else {
        Matrix at;
        put(to, transformed(*bone_matrix(m, p, &at, space), ref<Vector>(0x4aaf480))); // the zero vector
    }
    return to;
}
void bone_names(const ModelInstance* m, uint32_t* to) { for (uint32_t i = 0; i < m->count; ++i) to[i] = m->parts.get()[i].bone; }
uint32_t bone_name(const ModelInstance* m, const ModelPart* p) { return p ? p->bone : m->name; }
void set_bone_name(ModelInstance* m, ModelPart* p, uint32_t name) { (p ? p->bone : m->name) = name; }

// ---- scene objects that show a model -----------------------------------------------------------------------------------------------------
namespace { ModelInstance* model(const SceneObject* o) { return static_cast<ModelInstance*>(o->target.get()); } }
SceneObject* create_model_object(ModelInstance* m) {
    if (!m) return nullptr;
    SceneObject* const o = create_scene_object(SceneObject::Model);
    if (!o) return nullptr;
    o->target.value = guest::to_guest(m);
    o->type.value = kModelType;
    restart_poses(o);
    m->scene_object = ptr_to(o);
    put(&o->place, m->place);
    o->turn = m->turn;
    o->name = o->type && o->type->name ? o->type->name(o) : 0;
    return o;
}
void list_model(SceneObject* o) { list_named(o, kModelEntry, model(o)->name); }
SceneObject* model_object_of(GraphicObject* o, uint32_t listed) {
    for (SceneObject* s = find_scene_object(o->name, 0, nullptr); s; s = find_scene_object(o->name, 0, s)) if (model(s)->root() == o) return s;
    uint32_t index = 0;
    for (ModelInstance* m = find_model(o->name, 0); m; m = find_model(o->name, ++index)) if (m->root() == o) {
        SceneObject* const s = m->scene_object ? m->scene_object.get() : create_model_object(m);
        if (listed) list_model(s);
        return s;
    }
    if (o->links && o->links->parent) return nullptr;
    hand_down(o);
    Matrix at = o->world;
    original::set_object_matrix(o, ptr<Matrix>(kNoMatrix)); // the model takes over the place
    make_model(nullptr, o, AlsoWithoutParts);
    ModelInstance* const m = ref<Ptr<ModelInstance>>(kMadeModel).get();
    if (!m) return nullptr;
    SceneObject* const s = create_model_object(m);
    if (!s) { release(m); return nullptr; }
    if (o->unknown_04[0] & kMirrored) mirror_x_axis(&at, &at);
    const port::Temporary<Matrix> to;
    *to = at;
    turn(s, &*to);
    move(s, &to->row[3]);
    update(s);
    if (SingleBody* const b = single_body(o)) b->follow(0, 1);
    if (listed) list_model(s);
    return s;
}
SceneObject* model_object_named(uint32_t name, uint32_t listed) {
    GraphicObject* const o = find_graphic_object(name, 0, 0);
    return o ? model_object_of(o, listed) : nullptr;
}
SceneObject* copy_model_object(SceneObject* o, uint32_t flags) {
    const port::Temporary<Vector> place;
    const port::Temporary<Quaternion> turned;
    const port::Temporary<Vector> origin;
    const port::Temporary<Quaternion> none;
    put(&*place, o->place);
    *turned = o->turn;
    none->w = 1.0f;
    move(o, &*origin);                                   // the copy must not take over the place
    turn(o, &*none);
    update(model(o));
    SceneObject* const made = create_model_object(copy(model(o), (model(o)->root()->flags & kSkinned ? 0x104000 : 0x100000) | (flags & 2) << 12));
    move(o, &*place);
    turn(o, &*turned);
    update(model(o));
    update(model(made));
    if (o->flags & SceneObject::Listed) list_model(made);
    return made;
}
int model_object_removed(SceneObject* o) {
    if (o->flags & SceneObject::Listed) unlist_named(o, kModelEntry);
    ModelInstance* const m = model(o);
    if (m && ref<uint16_t>(guest::to_guest(m) + 6) != 0xffff) release(m);
    return 1;
}
int model_updated(SceneObject* o) {
    update(model(o));
    o->flags &= ~SceneObject::Changed;
    return 1;
}
void update_model_of(SceneObject* o) { model_updated(o); }
int model_moved(SceneObject* o, const Vector* v) {
    if (!model(o)) return 0;
    put(&model(o)->place, *v);
    return 1;
}
int model_turned(SceneObject* o, const Quaternion* q) {
    if (!model(o)) return 0;
    model(o)->turn = *q;
    return 1;
}
int model_scaled(SceneObject* o, const Vector* v) { return set_scale(model(o), v); }
void model_posed(SceneObject* o, Pose* p) { set_pose(model(o), p); }
int model_shown(GraphicObject* o) {
    original::visit_objects(topmost(o), 0x42f160, ptr(1));
    return 1;
}
uint32_t model_name(SceneObject* o) { return model(o)->name; }
uint32_t bone_count_of(SceneObject* o) { return model(o)->count; }
void bone_names_of(SceneObject* o, uint32_t* to) { bone_names(model(o), to); }
ModelPart* parts_of(SceneObject* o) { return model(o)->parts.get(); }
void point_of_bone_of(SceneObject* o, const ModelPart* p, const Vector* v, Vector* to, uint32_t space) {
    Matrix at;
    put(to, transformed(*bone_matrix(model(o), p, &at, space), *v));
}
Vector* place_of_bone_of(SceneObject* o, const ModelPart* p, Vector* to, uint32_t space) { return place_of_bone(model(o), p, to, space); }
Matrix* bone_matrix_of(SceneObject* o, const ModelPart* p, Matrix* to, uint32_t space) { return bone_matrix(model(o), p, to, space); }
} // namespace xmn::zge
