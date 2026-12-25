#include "zge/entity.h"
#include "zge/animation_player.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/text.h"

namespace xmn::zge {
using guest::ptr;
using guest::ref;
using guest::to_guest;
namespace {
template <class T> Ptr<T> to(T* p) { return {to_guest(p)}; }
template <class R, class... A> R virtual_call(Entity* e, Entity::Slot slot, A... args) { return port::virtual_call<R>(e, slot, args...); }

// The object of the scene with this name that shows the target. The original asks twice for the first one with that name.
template <class Shows> SceneObject* find_scene_object(uint32_t name, Shows shows) {
    SceneObject *before = nullptr, *o = original::find_scene_object(name, 0, nullptr);
    while (o && !shows(o)) {
        SceneObject* const next = original::find_scene_object(name, 0, before);
        before = o;
        o = next;
    }
    return o;
}
bool is_kind(const SceneObject* o, uint32_t kind) { return (o->flags & SceneObject::KindMask) == kind; }
SceneObject* scene_object_with(const GraphicObject* root) {
    return find_scene_object(root->name, [&](const SceneObject* o) {
        const auto* const model = is_kind(o, SceneObject::Model) ? ptr<ModelInstance>(o->target.value) : nullptr;
        return (model ? model->root() : nullptr) == root;
    });
}
SceneObject* scene_object_with(const Light* l) {
    return find_scene_object(l->name, [&](const SceneObject* o) { return (is_kind(o, SceneObject::Light) ? o->target.value - 8 : 0) == to_guest(l); });
}
SceneObject* scene_object_with(const Body* b) {
    return find_scene_object(b->name, [&](const SceneObject* o) { return (is_kind(o, SceneObject::Body) ? o->target.value : 0) == to_guest(b); });
}
void take_out(SceneObject* o) {
    stop_animations(o);
}
void set_row(Matrix* m, const Vector& p) { m->row[3].x = p.x; m->row[3].y = p.y; m->row[3].z = p.z; }
void copy_axes(Matrix* to, const Matrix& from) { for (int i = 0; i < 3; ++i) to->row[i] = from.row[i]; }
} // namespace

// ---- life ---------------------------------------------------------------------------------------------------------
Entity* Entity::create() {
    *this = {};
    table = original::kEntityTable;
    number = ref<uint32_t>(original::kNextEntity)++;
    ring_next = ring_previous = {to_guest(&ring_next)};
    return this;
}
Entity* Entity::create(const char* text) {
    create();
    set_name(text);
    return this;
}
Entity* Entity::create(const char* text, const EntitySource& from) {
    create(text);
    if (from.model) set_model(from.model.get());
    else if (from.object) set_object(from.object.get());
    else if (from.placement) set_placement(from.placement.get());
    else if (from.light) set_light(from.light.get());
    else if (from.body) set_body(from.body.get());
    return this;
}
void Entity::destroy() {
    table = original::kEntityTable;
    remove_components();
    if (GraphicObject* const o = target ? object() : nullptr) {
        original::visit_objects(o, original::kSetOwner, nullptr);
        target = 0;
    }
    if (SceneObject* const o = scene_object.get()) {
        if (o->target) original::forget_target(0, 1, o, 0);
        take_out(o);
        original::visit_children(o, original::kRemoveSceneObject, nullptr);
        original::delete_scene_object(o);
        scene_object = {};
    }
    if (kind == WithBody && target) {
        original::release_body(body());
        target = 0;
    }
}
Entity* Entity::destroy_and_free(uint32_t with_memory) {
    destroy();
    if (with_memory & 1) operator_delete(this);
    return this;
}
void Entity::set_name(const char* text) { name = name_hash(0, text); }
int remove_scene_object(SceneObject* o, void*) {
    if (Entity* const e = o->entity.get()) {
        virtual_call<void>(e, Entity::SceneObjectGone);
        return 1;
    }
    if (o->target) {
        original::forget_target(0, 1, o, 0);
        original::visit_children(o, original::kRemoveSceneObject, nullptr);
    }
    take_out(o);
    original::delete_scene_object(o);
    return 1;
}

// ---- what it shows ---------------------------------------------------------------------------------------------------
int set_owner(GraphicObject* o, Entity* e) {
    if (o) o->entity = to(e);
    return 1;
}
Entity* owner(const GraphicObject* o) { return o->entity.get(); }
Entity* entity_of(const SceneObject* o) { return o->entity.get(); }

GraphicObject* Entity::object() const {
    if (kind == WithModel) return ptr<ModelInstance>(target)->root();
    return kind == WithObject ? ptr<GraphicObject>(target) : nullptr;
}
void Entity::set_model(ModelInstance* model) {
    if (kind != Nothing && kind != WithModel) return;
    kind = WithModel;
    target = to_guest(model);
    GraphicObject* const root = model->root();
    original::visit_objects(root, original::kSetOwner, this);
    if (virtual_call<int>(this, HasSceneObject)) return;
    if (SceneObject* const o = scene_object_with(root)) attach(o);
}
void Entity::set_object(GraphicObject* o) {
    if (o) {
        if (kind != Nothing && kind != WithObject) return;
        kind = WithObject;
        if (ModelInstance* const model = original::find_model(o->name, 0)) {
            kind = WithModel;
            set_model(model);
            return;
        }
        original::visit_objects(o, original::kSetOwner, this);
    }
    target = to_guest(o);
    if (virtual_call<int>(this, HasSceneObject) || !o || !o->name) return;
    if (SceneObject* const s = scene_object_with(o)) attach(s);
}
void Entity::set_placement(Placement* p) {
    if (kind != Nothing) return;
    placement = to(p);
    virtual_call<void>(this, Placed);
}
void Entity::set_body(Body* b) {
    if (kind != Nothing && kind != WithBody) return;
    kind = WithBody;
    target = to_guest(b);
    if (virtual_call<int>(this, HasSceneObject)) return;
    if (SceneObject* const o = scene_object_with(b)) attach(o);
}
void Entity::set_light(Light* l) {
    if (kind != Nothing && kind != WithLight) return;
    kind = WithLight;
    target = to_guest(l);
    if (virtual_call<int>(this, HasSceneObject)) return;
    if (SceneObject* const o = scene_object_with(l)) attach(o);
}
void Entity::attach(SceneObject* o) {
    if ((!o || kind == Nothing) && scene_object) scene_object->entity = {};
    scene_object = to(o);
    if (o) o->entity = to(this);
    else kind = Nothing;
}
SceneObject* Entity::scene_object_for_target() const { return original::scene_object_for(object(), 0); }
SceneObject* Entity::get_scene_object() {
    if (scene_object) return scene_object.get();
    switch (kind) {
    case Nothing:
        attach(original::new_scene_object());
        if (const Placement* const p = placement.get()) {
            port::Temporary<Quaternion> t;
            port::Temporary<Vector> v;
            *t = p->turn;
            v->x = p->place.x; v->y = p->place.y; v->z = p->place.z;
            original::turn_scene_object(scene_object.get(), &*t);
            original::move_scene_object(scene_object.get(), &*v);
        }
        break;
    case WithModel:
    case WithObject: attach(scene_object_for_target()); break;
    case WithBody: {
        SceneObject* const o = original::scene_object_for_body(body(), 0);
        scene_object = to(o);
        attach(o);
        break;
    }
    case WithLight: attach(scene_object_with(light())); break;
    default: return nullptr;
    }
    return scene_object.get();
}

// ---- components ---------------------------------------------------------------------------------------------------------
void Entity::remove_component(void* c) {
    PointerArray* const all = components.get();
    for (int32_t i = 0; all && i < all->count; ++i) if (all->items.get()[i].get() == c) { remove_at(all, i); return; }
}
void Entity::add_component(void* c) {
    if (!components) components = to(create_array(8));
    PointerArray* const all = components.get();
    for (int32_t i = 0; i < all->count; ++i) if (all->items.get()[i].get() == c) return;
    append(all, c);
}
void Entity::remove_components() {
    if (!components) return;
    while (components->count) {
        void* const c = remove_at(components.get(), 0);
        port::virtual_call<void>(c, 1, this);
    }
    zge::destroy(components.get());
    components = {};
}

// ---- place and turn --------------------------------------------------------------------------------------------------------
int Entity::set_place(const Vector* v) {
    const auto put = [&](Vector& p) { p.x = v->x; p.y = v->y; p.z = v->z; };
    if (virtual_call<int>(this, HasSceneObject)) {
        original::move_scene_object(virtual_call<SceneObject*>(this, GetSceneObject), v);
        return 1;
    }
    switch (kind) {
    case Nothing:
        if (!placement) return 0;
        put(placement->place);
        return 1;
    case WithModel: put(ptr<ModelInstance>(target)->place); [[fallthrough]];
    case WithObject: {
        GraphicObject* o = object();
        put(o->matrix.row[3]);
        while (o->links && o->links->parent) o = o->links->parent.get();
        original::object_moved(o);
        return 1;
    }
    case WithBody: {
        port::Temporary<Matrix> m;
        copy_axes(&*m, body()->matrix);
        put(m->row[3]);
        m->row[3].w = body()->matrix.row[3].w;
        original::move_body(body(), &*m);
        return 1;
    }
    case WithLight: original::move_light(light(), v); return 1;
    }
    return 0;
}
int Entity::set_turn(const Quaternion* q) {
    if (virtual_call<int>(this, HasSceneObject)) {
        original::turn_scene_object(virtual_call<SceneObject*>(this, GetSceneObject), q);
        return 1;
    }
    if (kind == Nothing) {
        if (!placement) return 0;
        placement->turn = *q;
        return 1;
    }
    if (kind > WithLight) return 0;
    port::Temporary<Matrix> m;
    if (kind != WithModel) {
        set_axes(&*m, *q);
        return virtual_call<int>(this, SetMatrix, &*m);
    }
    ptr<ModelInstance>(target)->turn = *q;
    set_axes(&*m, *q);
    zge::set_row(&*m, object()->matrix.row[3]);
    original::set_object_matrix(object(), &*m);
    return 1;
}
int Entity::set_matrix(const Matrix* axes) {
    const auto as_turn = [&] {
        port::Temporary<Quaternion> q;
        *q = quaternion_of(*axes);
        return virtual_call<int>(this, SetTurn, &*q);
    };
    if (virtual_call<int>(this, HasSceneObject)) return as_turn();
    switch (kind) {
    case Nothing: return placement ? as_turn() : 0;
    case WithModel: return as_turn();
    case WithObject:
    case WithBody: {
        port::Temporary<Matrix> m;
        copy_axes(&*m, *axes);
        if (kind == WithBody) {
            zge::set_row(&*m, body()->matrix.row[3]);
            original::move_body(body(), &*m);
        } else {
            zge::set_row(&*m, object()->matrix.row[3]);
            original::set_object_matrix(object(), &*m);
        }
        return 1;
    }
    case WithLight:
        light()->direction.x = axes->row[2].x;
        light()->direction.y = axes->row[2].y;
        light()->direction.z = axes->row[2].z;
        reinterpret_cast<uint32_t&>(reinterpret_cast<uint8_t*>(light())[0x32]) |= 4;
        return 1;
    }
    return 0;
}
const Vector* Entity::place() {
    if (virtual_call<int>(this, HasSceneObject)) return &virtual_call<SceneObject*>(this, GetSceneObject)->place;
    switch (kind) {
    case Nothing: return &placement->place;             // 0 without one
    case WithModel: return &ptr<ModelInstance>(target)->place;
    case WithObject: return &object()->matrix.row[3];
    case WithBody: return &ptr<Body>(target)->matrix.row[3];
    case WithLight: return &ptr<Light>(target)->place;
    }
    return nullptr;
}
int Entity::matrix(Matrix* to) {
    to->row[3] = {0, 0, 0, 1};
    const bool in_scene = virtual_call<int>(this, HasSceneObject);
    if (in_scene || kind == Nothing || kind == WithModel) {
        if (!in_scene && kind == Nothing && !placement) return 0;
        port::Temporary<Quaternion> q;
        if (!virtual_call<int>(this, GetTurn, &*q)) return 0;
        set_axes(to, *q);
        return 1;
    }
    switch (kind) {
    case WithObject: copy_axes(to, object()->matrix); return 1;
    case WithBody: copy_axes(to, body()->matrix); return 1;
    case WithLight: set_axes_towards(to, light()->direction); return 1;
    default: return 0;
    }
}
int Entity::turn(Quaternion* q) {
    if (virtual_call<int>(this, HasSceneObject)) {
        *q = virtual_call<SceneObject*>(this, GetSceneObject)->turn;
        return 1;
    }
    if (kind == Nothing) {
        if (!placement) return 0;
        *q = placement->turn;
        return 1;
    }
    if (kind == WithModel) {
        *q = ptr<ModelInstance>(target)->turn;
        return 1;
    }
    if (kind > WithLight) return 0;
    port::Temporary<Matrix> m;
    if (!virtual_call<int>(this, GetMatrix, &*m)) return 0;
    *q = quaternion_of(*m);
    return 1;
}

// ---- to be understood with the classes behind them --------------------------------------------------------------------------
namespace {
template <class T> T& field(void* object, uint32_t offset) { return *reinterpret_cast<T*>(static_cast<char*>(object) + offset); }
void* word_14(AnyPtr p) { return p ? field<AnyPtr>(p.get(), 0x14).get() : nullptr; }
}
void* brain_of(const Entity* e) {
    GraphicObject* const o = e && e->target ? e->object() : nullptr;
    if (!o || !o->unknown_190) return nullptr;
    void* const thing = o->unknown_190.get();
    return port::virtual_call<int>(thing, 4) ? nullptr : field<AnyPtr>(thing, 0xa0).get();
}
void* Entity::unknown_11() const {
    if (placement) return placement->unknown_38.get();
    switch (kind) {
    case WithModel:
    case WithObject: return word_14(object()->unknown_180);
    case WithBody: return word_14(body()->unknown_a0);
    case WithLight: return light()->unknown_20.get();
    default: return nullptr;
    }
}
void* Entity::unknown_12() const {
    switch (kind) {
    case WithModel:
    case WithObject: { uint8_t* const p = object()->unknown_0c.get(); return p ? word_14(field<AnyPtr>(p, 7)) : nullptr; }
    case WithBody: { void* const p = body()->unknown_90.get(); return p ? word_14(field<AnyPtr>(p, 0x1a0)) : nullptr; }
    default: return nullptr;
    }
}
uint32_t entity_type() { return ref<uint32_t>(original::kEntityType); }
} // namespace xmn::zge
