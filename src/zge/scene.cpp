#include "zge/scene.h"
#include "zge/animation.h"
#include "zge/entity.h"
#include "zge/memory.h"
#include "zge/original.h"
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
Pool* objects() { return ptr<Pool>(ref<addr>(original::kSceneObjects)); }
Pool* families() { return ptr<Pool>(ref<addr>(original::kSceneFamilies)); }
PointerArray* sorted_objects() { return ptr<PointerArray>(ref<addr>(original::kSortedObjects)); }   // by name
PointerArray* new_objects() { return ptr<PointerArray>(ref<addr>(original::kNewObjects)); }         // wait to be sorted
SceneObject* object_of(Link* l) { return reinterpret_cast<SceneObject*>(static_cast<PoolLink*>(l) + 1); }

void create_family(SceneObject* o) {
    if (o->family) return;
    auto* const f = static_cast<SceneFamily*>(take(families()));
    o->family = ptr_to(f);
    *f = {};
}
// The children. `run` may delete the one it gets.
template <class Do> void each_child(const SceneObject* o, Do run) {
    for (SceneObject* c = o->family ? o->family->child.get() : nullptr; c;) {
        SceneObject* const next = c->family ? c->family->sibling.get() : nullptr;
        run(c);
        c = next;
    }
}
void put(Vector* to, const Vector& v) { to->x = v.x; to->y = v.y; to->z = v.z; }
// The original computes without the fourth column and leaves it as it is.
void set_matrix(Matrix* to, const SceneObject& o) {
    set_axes(to, o.turn);
    put(&to->row[3], o.place);
}
void multiply(Matrix* to, const Matrix& m, const Matrix& by) {
    const Vector *const r = by.row;
    const auto combine = [r](const Vector& v, float Vector::*c) { return v.x * r[0].*c + v.y * r[1].*c + v.z * r[2].*c; };
    for (int i = 0; i < 3; ++i) { const Vector v = m.row[i]; put(&to->row[i], {combine(v, &Vector::x), combine(v, &Vector::y), combine(v, &Vector::z), 0}); }
    const Vector v = m.row[3];
    const auto carry = [&](float Vector::*c) { return r[3].*c + v.x * r[0].*c + v.y * r[1].*c + v.z * r[2].*c; };
    put(&to->row[3], {carry(&Vector::x), carry(&Vector::y), carry(&Vector::z), 0});
}
void forget_fourth_column(Matrix& m) { for (Vector& r : m.row) r.w = port::undefined_number(); }
struct alignas(4) MatrixRoom { char bytes[sizeof(Matrix) + 16]; };
class TemporaryMatrix {                                 // on a boundary of 16 bytes
    port::Temporary<MatrixRoom> room_;
public:
    TemporaryMatrix() { forget_fourth_column(**this); }
    Matrix& operator*() const { return ref<Matrix>((guest::to_guest(&*room_) + 15) & ~15u); }
};
} // namespace

// ---- life ----------------------------------------------------------------------------------------------------------------
SceneObject* create_scene_object(uint32_t kind) {
    auto* const o = static_cast<SceneObject*>(take(objects()));
    if (!o) return nullptr;
    std::memset(static_cast<void*>(o), 0, sizeof(SceneObject));
    o->flags = SceneObject::Hidden | SceneObject::Changed | (kind & SceneObject::KindMask);
    o->turn = {0, 0, 0, 1};
    append(new_objects(), o);
    return o;
}
SceneObject* create_empty_object() {
    SceneObject* const o = create_scene_object(SceneObject::Empty);
    o->name = name_of(o);
    o->type = {original::kEmptyObjectType};
    return o;
}
int destroy(SceneObject* o) {
    if (o->flags & SceneObject::unknown_40000) original::forget_shadow(o);
    if (o->ends && o->flags & SceneObject::TellsEnd) o->ends(o, 1);
    if (o->family) {
        detach(o, 1);
        if (o->family && o->family->child) detach(o->family->child.get(), 1);
        if (o->family) {
            give_back(families(), o->family.get());
            o->family = {};
        }
    }
    delete_poses(o);
    if (o->type && o->type->removed && !o->type->removed(o)) return 1;
    give_back(objects(), o);
    const auto drop = [o](PointerArray* a, auto from) {
        for (int32_t i = 0; i < a->count; ++i) if (a->items.get()[i].get() == o) { from(a, o); return; }
    };
    drop(sorted_objects(), [](PointerArray* a, void* e) { remove_in_order(a, e); });
    drop(new_objects(), [](PointerArray* a, void* e) { remove(a, e); });
    return 1;
}
int destroy_tree(SceneObject* o, uint32_t kinds) {
    each_child(o, [kinds](SceneObject* c) { destroy_tree(c, kinds); });
    if (kinds) destroy(o);                              // which kinds does not matter
    return 1;
}
namespace {
SceneObject* copy_one(SceneObject* o, uint32_t flags) {
    SceneObject* const to = o->type && o->type->copy ? o->type->copy(o, flags) : nullptr;
    move(to, &o->place);
    turn(to, &o->turn);
    to->name = o->name;
    return to;
}
} // namespace
int copy_into(SceneObject* o, const CopyPlace* place) { // for a child of an object that was copied
    const uint32_t flags = place->flags;
    SceneObject* const parent = place->parent.get();
    SceneObject* const to = copy_one(o, flags);
    ModelPart* part = nullptr;
    if (o->family && o->family->parent && o->family->part) { // the same bone of the new parent
        const auto* const model = static_cast<const ModelInstance*>(parent->target.get());
        for (uint32_t i = 0; i < model->count && !part; ++i) if (model->parts.get()[i].bone == o->family->part->bone) part = &model->parts.get()[i];
    }
    attach(to, parent, part);
    const CopyPlace inner{ptr_to(to), flags};
    each_child(o, [&inner](SceneObject* c) { copy_into(c, &inner); });
    return 1;
}
SceneObject* copy(SceneObject* o, uint32_t flags) {
    SceneObject* const to = copy_one(o, flags);
    const CopyPlace place{ptr_to(to), flags};
    if (flags & 1) each_child(o, [&place](SceneObject* c) { copy_into(c, &place); });
    return to;
}

// ---- place ------------------------------------------------------------------------------------------------------------------
void mark_moved(SceneObject* o) {
    while (o->family && o->family->parent) o = o->family->parent.get();
    o->flags |= SceneObject::Changed;
}
void move(SceneObject* o, const Vector* v) {
    put(&o->place, *v);
    if (!(o->flags & SceneObject::Attached) && o->type && o->type->moved) o->type->moved(o, v);
    mark_moved(o);
}
void turn(SceneObject* o, const Quaternion* q) {
    o->turn = *q;
    if (!(o->flags & SceneObject::Attached) && o->type && o->type->turned) o->type->turned(o, q);
    mark_moved(o);
}
void turn(SceneObject* o, const Matrix* m) {
    const port::Temporary<Quaternion> q;
    *q = quaternion_of(*m);
    turn(o, &*q);
}
void scale(SceneObject* o, const Vector* v) {
    if (o->type && o->type->scaled) o->type->scaled(o, v);
    mark_moved(o);
}
int hide_child(SceneObject* o, const uint32_t* hidden) {
    o->flags = *hidden ? o->flags | SceneObject::Hidden : o->flags & ~SceneObject::Hidden;
    if (o->type && o->type->hidden) o->type->hidden(o, *hidden);
    each_child(o, [hidden](SceneObject* c) { hide_child(c, hidden); });
    return 1;
}
void hide(SceneObject* o, uint32_t hidden) { hide_child(o, &hidden); }

namespace {
// The functions of the renderer that hear about new places read what earlier calls left on the stack. So the calls below lie at the same
// depths as in the original: see port::call_at_depth. This one is of visit_children(), which hands the matrix on.
constexpr uint32_t kVisitFrame = 12 + 24;

// Tells the object where it is in the world.
void place_in_world(SceneObject* o, Matrix* parent) {
    const port::AlignedFrame frame(32, 0xe0);
    const SceneFamily& f = *o->family;
    port::call_at_depth(frame.depth(16));
    if (f.part) original::bone_matrix(static_cast<ModelInstance*>(f.parent->target.get()), f.part.get(), parent, 0);
    const Vector* const r = parent->row;
    const Vector p = o->place;
    Vector& place = frame.at<Vector>(0x70);
    const auto carry = [&](float Vector::*c) { return p.x * r[0].*c + p.y * r[1].*c + (p.z * r[2].*c + r[3].*c); };
    place = {carry(&Vector::x), carry(&Vector::y), carry(&Vector::z), carry(&Vector::w)};
    if (o->type && o->type->moved) o->type->moved.at_depth(frame.depth(8), o, &place);
    if (o->flags & SceneObject::KeepsTurn) return;
    Matrix &own = frame.at<Matrix>(0x20), &world = frame.at<Matrix>(0x80);
    set_matrix(&own, *o);
    own.row[3] = {0, 0, 0, 1};
    multiply(&world, own, *parent);
    Quaternion& q = frame.at<Quaternion>(0xd0);
    q = quaternion_of(world);
    if (o->type && o->type->turned) o->type->turned.at_depth(frame.depth(8), o, &q);
}
} // namespace
int update_child(SceneObject* o, Matrix* parent) {
    const port::AlignedFrame frame(32, 0x60);
    {
        const port::Deeper inner(frame.depth(0));
        place_in_world(o, parent);
    }
    if (o->type && o->type->updated) o->type->updated.at_depth(frame.depth(4), o);
    if (!o->family->child) return 1;
    Matrix& world = frame.at<Matrix>(0x20);
    forget_fourth_column(world);
    set_matrix(&world, *o);
    multiply(&world, world, *parent);
    const port::Deeper inner(frame.depth(kVisitFrame));
    each_child(o, [&world](SceneObject* c) { update_child(c, &world); });
    return 1;
}
void update(SceneObject* o) {
    const port::AlignedFrame frame(32, 0x60);
    o->flags &= ~SceneObject::Changed;
    if (o->type && o->type->updated) o->type->updated.at_depth(frame.depth(4), o);
    if (!o->family) return;
    Matrix& world = frame.at<Matrix>(0x20);
    forget_fourth_column(world);
    set_matrix(&world, *o);
    const port::Deeper inner(frame.depth(kVisitFrame));
    each_child(o, [&world](SceneObject* c) { update_child(c, &world); });
}
int update_scene_objects() {
    const Pool* const pool = objects();
    const port::Deeper inner(12);
    for (Link* l = pool ? pool->used.first.get() : nullptr; l; l = l->next.get()) {
        SceneObject* const o = object_of(l);
        if (!(o->flags & SceneObject::Attached) && o->flags & SceneObject::Changed) update(o);
    }
    return 1;
}
Matrix* world_matrix(SceneObject* o) {
    auto* const world = ptr<Matrix>(original::kWorldMatrix);
    set_matrix(world, *o);
    while (o->family && o->family->parent) {
        const SceneFamily& f = *o->family;
        o = f.parent.get();
        if (o->kind() == SceneObject::Model) {          // the matrix of a bone holds the parents already
            auto* const model = static_cast<ModelInstance*>(o->target.get());
            const TemporaryMatrix bone;
            original::bone_matrix(model, f.part ? f.part.get() : model->parts.get(), &*bone, 0);
            multiply(world, *world, *bone);
            break;
        }
        Matrix parent;
        set_matrix(&parent, *o);
        multiply(world, *world, parent);
    }
    return world;
}

// ---- family ----------------------------------------------------------------------------------------------------------------------
void attach(SceneObject* o, SceneObject* parent, ModelPart* part) {
    if (o->family && o->family->parent) detach(o, 0);
    create_family(o);
    create_family(parent);
    o->flags |= SceneObject::Attached;
    SceneFamily &f = *o->family, &above = *parent->family;
    f.parent = ptr_to(parent);
    f.part = ptr_to(part);
    f.sibling = above.child;
    above.child = ptr_to(o);
    mark_moved(parent);
}
void detach(SceneObject* o, uint32_t children_too) {
    if (!o->family) return;
    if (const SceneObject* const parent = o->family->parent.get()) {
        Ptr<SceneObject>* link = &parent->family->child;
        while (*link && link->get() != o) link = &link->get()->family->sibling;
        if (*link) {
            *link = o->family->sibling;
            o->flags &= ~SceneObject::Attached;
            o->family->parent = {};
            o->family->part = {};
            o->family->sibling = {};
            if (o->type && o->type->moved) o->type->moved(o, &o->place);
            if (o->type && o->type->turned) o->type->turned(o, &o->turn);
        }
    }
    if (!children_too || !o->family || !o->family->child) return;
    each_child(o, [](SceneObject* c) {
        c->family->parent = {};
        c->family->part = {};
        c->family->sibling = {};
    });
    o->family->child = {};
    give_back(families(), o->family.get());
    o->family = {};
}
int visit_children(SceneObject* o, VisitObject visit, void* context) {
    each_child(o, [&](SceneObject* c) { visit.at_depth(24, c, context); });
    return 1;
}

// ---- finding ------------------------------------------------------------------------------------------------------------------------
uint32_t name_of(SceneObject* o) { return o->type && o->type->name ? o->type->name(o) : 0; }
const char* text_of(SceneObject* o) {
    const char* const text = o->type && o->type->text ? o->type->text(o) : nullptr;
    return text ? text : ptr<const char>(original::kNoText);
}
int visit_kind(VisitObject visit, int32_t kind, void* context) {
    const Pool* const pool = objects();
    for (Link* l = pool ? pool->used.first.get() : nullptr; l; l = l->next.get()) {
        SceneObject* const o = object_of(l);
        if (int32_t(o->flags << 27) >> 27 == kind) visit(o, context);
    }
    return 1;
}
int find_visited(SceneObject* o, uint32_t name) {
    if (o->name == name) ref<Ptr<SceneObject>>(original::kFoundChild) = ptr_to(o);
    each_child(o, [name](SceneObject* c) { find_visited(c, name); });
    return 1;
}
SceneObject* find_child(SceneObject* o, uint32_t name) {
    auto& found = ref<Ptr<SceneObject>>(original::kFoundChild);
    found = {};
    each_child(o, [name](SceneObject* c) { find_visited(c, name); });
    return found.get();
}
void sort_new_objects() {
    PointerArray* const waiting = new_objects();
    while (waiting->count) {
        waiting->current = 0;
        void* const o = waiting->items.get()[0].get();
        if (!o) return;
        insert_sorted(sorted_objects(), o, {original::kObjectName});
        remove(waiting, o);
    }
    waiting->current = -1;
}
namespace {
// The one behind the current element, which becomes the current one.
SceneObject* next_object(PointerArray* a) {
    if (a->current >= 0 && ++a->current < a->count) return static_cast<SceneObject*>(a->items.get()[a->current].get());
    a->current = -1;
    return nullptr;
}
} // namespace
SceneObject* find_scene_object(uint32_t name, uint32_t, SceneObject* after) {
    if (new_objects()->count) sort_new_objects();
    PointerArray* const a = sorted_objects();
    auto* o = static_cast<SceneObject*>(find_sorted(a, original::kCompareObjects, name, {original::kObjectName}));
    if (!o) return nullptr;
    while (o && name_of(o) == name) {                   // back to the one in front of the first with this name
        if (a->current >= 0) --a->current;
        o = a->current >= 0 ? static_cast<SceneObject*>(a->items.get()[a->current].get()) : nullptr;
    }
    if (a->current < 0) a->current = -1;
    o = next_object(a);
    if (!after) return o;
    while (o && o != after) o = next_object(a);
    if (!o) return nullptr;
    o = next_object(a);
    return o && name_of(o) == name ? o : nullptr;
}
} // namespace xmn::zge
