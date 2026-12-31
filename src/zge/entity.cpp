#include "zge/emitter.h"
#include "zge/graphic_object.h"
#include "zge/entity.h"
#include "zge/libraries.h"
#include "zge/bodies.h"
#include "zge/light.h"
#include "zge/animation_player.h"
#include "zge/memory.h"
#include "zge/model.h"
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
template <class Shows> SceneObject* find_shown(uint32_t name, Shows shows) {
    SceneObject *before = nullptr, *o = zge::find_scene_object(name, 0, nullptr);
    while (o && !shows(o)) {
        SceneObject* const next = zge::find_scene_object(name, 0, before);
        before = o;
        o = next;
    }
    return o;
}
bool is_kind(const SceneObject* o, uint32_t kind) { return (o->flags & SceneObject::KindMask) == kind; }
SceneObject* scene_object_with(const GraphicObject* root) {
    return find_shown(root->name, [&](const SceneObject* o) {
        const auto* const model = is_kind(o, SceneObject::Model) ? ptr<ModelInstance>(o->target.value) : nullptr;
        return (model ? model->root() : nullptr) == root;
    });
}
SceneObject* scene_object_with(const Light* l) {
    return find_shown(l->name, [&](const SceneObject* o) { return (is_kind(o, SceneObject::Light) ? guest::to_guest(light_of(o)) : 0) == to_guest(l); });
}
SceneObject* scene_object_with(const Emitter* b) {
    return find_shown(b->name, [&](const SceneObject* o) { return (is_kind(o, SceneObject::Emitter) ? o->target.value : 0) == to_guest(b); });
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
    else if (from.emitter) set_emitter(from.emitter.get());
    return this;
}
void Entity::destroy() {
    table = original::kEntityTable;
    remove_components();
    if (GraphicObject* const o = target ? object() : nullptr) {
        visit_tree(o, VisitGraphic{original::kSetOwner}, nullptr);
        target = 0;
    }
    if (SceneObject* const o = scene_object.get()) {
        if (o->target) forget_loaded(nullptr, LoadedObject::ModelObject, guest::to_guest(o), 0);
        take_out(o);
        visit_children(o, {original::kRemoveSceneObject}, nullptr);
        zge::destroy(o);
        scene_object = {};
    }
    if (kind == WithEmitter && target) {
        release_emitter(emitter());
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
        forget_loaded(nullptr, LoadedObject::ModelObject, guest::to_guest(o), 0);
        visit_children(o, {original::kRemoveSceneObject}, nullptr);
    }
    take_out(o);
    zge::destroy(o);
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
    visit_tree(root, VisitGraphic{original::kSetOwner}, this);
    if (virtual_call<int>(this, HasSceneObject)) return;
    if (SceneObject* const o = scene_object_with(root)) attach(o);
}
void Entity::set_object(GraphicObject* o) {
    if (o) {
        if (kind != Nothing && kind != WithObject) return;
        kind = WithObject;
        if (ModelInstance* const model = find_model(o->name, 0)) {
            kind = WithModel;
            set_model(model);
            return;
        }
        visit_tree(o, VisitGraphic{original::kSetOwner}, this);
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
void Entity::set_emitter(Emitter* b) {
    if (kind != Nothing && kind != WithEmitter) return;
    kind = WithEmitter;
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
SceneObject* Entity::scene_object_for_target() const { return model_object_of(object(), 0); }
SceneObject* Entity::get_scene_object() {
    if (scene_object) return scene_object.get();
    switch (kind) {
    case Nothing:
        attach(create_empty_object());
        if (const Placement* const p = placement.get()) {
            port::Temporary<Quaternion> t;
            port::Temporary<Vector> v;
            *t = p->turn;
            v->x = p->place.x; v->y = p->place.y; v->z = p->place.z;
            zge::turn(scene_object.get(), &*t);
            zge::move(scene_object.get(), &*v);
        }
        break;
    case WithModel:
    case WithObject: attach(scene_object_for_target()); break;
    case WithEmitter: {
        SceneObject* const o = create_emitter_object(emitter(), 0);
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
        zge::move(virtual_call<SceneObject*>(this, GetSceneObject), v);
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
        object_moved(o);
        return 1;
    }
    case WithEmitter: {
        port::Temporary<Matrix> m;
        copy_axes(&*m, emitter()->matrix);
        put(m->row[3]);
        m->row[3].w = emitter()->matrix.row[3].w;
        move_emitter(emitter(), &*m);
        return 1;
    }
    case WithLight: move_light(light(), v); return 1;
    }
    return 0;
}
int Entity::set_turn(const Quaternion* q) {
    if (virtual_call<int>(this, HasSceneObject)) {
        zge::turn(virtual_call<SceneObject*>(this, GetSceneObject), q);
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
    zge::set_matrix(object(), &*m);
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
    case WithEmitter: {
        port::Temporary<Matrix> m;
        copy_axes(&*m, *axes);
        if (kind == WithEmitter) {
            zge::set_row(&*m, emitter()->matrix.row[3]);
            move_emitter(emitter(), &*m);
        } else {
            zge::set_row(&*m, object()->matrix.row[3]);
            zge::set_matrix(object(), &*m);
        }
        return 1;
    }
    case WithLight:
        light()->direction.x = axes->row[2].x;
        light()->direction.y = axes->row[2].y;
        light()->direction.z = axes->row[2].z;
        light()->flags |= Light::Changed;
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
    case WithEmitter: return &ptr<Emitter>(target)->matrix.row[3];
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
    case WithEmitter: copy_axes(to, emitter()->matrix); return 1;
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
    return o ? body_of(o) : nullptr;
}
void* Entity::unknown_11() const {
    if (placement) return placement->unknown_38.get();
    switch (kind) {
    case WithModel:
    case WithObject: return word_14(object()->values);
    case WithEmitter: return word_14(emitter()->extra);
    case WithLight: return light()->extra.get();
    default: return nullptr;
    }
}
void* Entity::unknown_12() const {
    switch (kind) {
    case WithModel:
    case WithObject: { Geometry* const p = object()->geometry.get(); return p ? word_14(field<AnyPtr>(p, 7)) : nullptr; }
    case WithEmitter: { void* const p = emitter()->settings.get(); return p ? word_14(field<AnyPtr>(p, 0x1a0)) : nullptr; }
    default: return nullptr;
    }
}
uint32_t entity_type() { return ref<uint32_t>(original::kEntityType); }
const char* entity_type_name() { return guest::ptr<const char>(ref<addr>(original::kEntityTypeName)); }
} // namespace xmn::zge
