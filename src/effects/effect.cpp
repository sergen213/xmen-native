#include "zge/scene_view.h"
#include "effects/containers.h"
#include "effects/effect.h"
#include "zge/frame.h"
#include "zge/memory.h"
#include "zge/text.h"
#include <cstring>

namespace xmn::effects {
namespace old = original;
namespace {
enum HolderSlot : uint32_t { Linked = 2, HolderMatrix = 2, Listen = 10, Model = 11 };
bool is_held_back(const Effect& e) { return e.link.holder && e.link.holder->unknown_04 & 1; } // what it hangs on is out of use
void link_to(HolderLink* l, PlaceGiver* holder) {          // the same as join_part(), a part is such a link
    auto& first = guest::ref<Ptr<HolderLink>>(guest::to_guest(&holder->first_child));
    if (first) first->previous = heroes::keep(l);
    l->next = first;
    first = heroes::keep(l);
    port::virtual_call<void>(l, Linked, holder);
}
void delete_modifiers(Effect* e) {
    for (zge::Link* l = e->modifiers.first.get(); l;) {
        zge::Link* const next = l->next.get();
        zge::remove(&e->modifiers, l);
        port::virtual_call<void>(Modifier::of(l), 0, 1u);
        l = next;
    }
}
template <class T> T* new_modifier(Effect* e, uint32_t kind, void* memory, addr table) {
    T* const m = static_cast<T*>(memory);
    m->table = table;
    m->kind = kind;
    e->add(m);
    return m;
}
template <class T> T* give_back(T* m, uint32_t how, zge::ClassPool& pool) {
    if (how & 1) old::give_back(m, pool);
    return m;
}
}
void Order::copy(const Order* from) {
    std::memcpy(&entry, &from->entry, sizeof(entry));
    std::memcpy(&place, &from->place, sizeof(place));
    part = from->part;
    unknown_84 = from->unknown_84;
    holder = from->holder;
    definition = from->definition;
    flags = from->flags;
    unknown_92 = from->unknown_92;
}
Effect* Effect::construct(Order* order) {
    table = old::kOrderTable;
    copy(order);
    link.table = old::kBaseTables.part;
    link.holder = {};
    link.next = link.previous = {};
    if (order->holder) link_to(&link, order->holder.get());
    giver.table = old::kBaseTables.place;
    reinterpret_cast<uint8_t&>(giver.unknown_04) = 0;
    giver.first_child = {};
    unknown_bc = 1;
    table = old::kEffectTable;
    link.table = old::kEffectTables.part;
    giver.table = old::kEffectTables.place;
    functions = {};
    order->holder = holder = {};
    ++definition->users;
    root = {};
    reference = {};
    if (!entry.key) {
        const char* of_model = "";
        entry.key = definition->entry.key;
        if (link.holder) {
            struct ModelClass { uint32_t unknown_00[9]; addr name_of; };
            struct AnyModel { uint32_t unknown_00[13]; Ptr<const ModelClass> type; };
            const auto* const model = guest::ptr<const AnyModel>(port::virtual_call<addr>(link.holder.get(), Model));
            if (model->type && model->type->name_of) if (const char* const text = port::Original<const char*(const void*)>::call(model->type->name_of, port::Convention::Cdecl, model)) of_model = text;
            entry.key = zge::name_hash(zge::name_hash(entry.key, guest::ptr<const char>(old::kNameBetween)), of_model);
        }
    }
    modifiers = {};
    is_on = 1;
    users = 1;
    time = 0;
    entry.next = {};
    zge::insert(&*old::effects, &entry);
    if (flags & StartsLater) return this;
    start();
    constexpr float kFirstStep = 0.0166666675f;
    if (old::effects_start_at_once()) advance(this, kFirstStep);
    return this;
}
void Effect::destruct() {
    table = old::kEffectTable;
    link.table = old::kEffectTables.part;
    giver.table = old::kEffectTables.place;
    if (reference) {
        *reference = {};
        reference = {};
    }
    if (link.holder) port::virtual_call<void>(link.holder.get(), Listen, 0u, 0u);
    delete_modifiers(this);
    if (root) {
        port::virtual_call<void>(root.get(), 0, 1u);
        root = {};
        zge::remove_frame_call(frame_call.get());
        flags |= IsForgotten;
        part = {};
    }
    zge::remove(&*old::effects, &entry);
    if (link.holder) port::virtual_call<void>(link.holder.get(), 0, 1u);
    if (functions) {
        zge::HashTable& t = *functions;
        if (t.buckets) {
            zge::engine_heap().release(t.buckets.get());
            t.buckets = {};
        }
        t.size = 0;
        old::effect_heap->release(functions.get());
    }
    if (!--definition->users) port::virtual_call<void>(definition.get(), 0, 1u);
    xmn::effects::destruct_place_giver(&giver);
    xmn::effects::destruct_link(&link);
    table = old::kOrderTable;
    if (holder) {
        port::virtual_call<void>(holder.get(), 0, 1u);
        holder = {};
    }
}
Effect* Effect::release(Effect* e, uint32_t how) {
    e->destruct();
    return give_back(e, how, *old::effect_pool);
}
void Effect::start() {
    enum DefinitionSlot : uint32_t { MakePart = 5, Begin };
    flags &= ~IsForgotten;
    if (is_held_back(*this) || users <= 0 || root) return;
    root = {port::virtual_call<addr>(definition.get(), MakePart, this, 0u)};
    port::virtual_call<void>(root.get(), MakePart, &giver); // the part joins the tree
    if (!root) return;
    port::virtual_call<void>(definition.get(), Begin, root.get());
    constexpr uint8_t kOrder = 0x3f;
    constexpr uint32_t kLine = 0x135;
    flags |= PlaceIsOld;
    part = root;
    frame_call = heroes::keep(zge::add_to(&*old::frame_list, kOrder, old::kDrawEffect, this, guest::ptr<const char>(old::kEffectFile), kLine));
    if (link.holder) port::virtual_call<void>(link.holder.get(), Listen, old::kHolderIsGone, this);
    if (!root || root->flags & StaysWithPart) return;
    root->flags &= ~(HasEnded | NeverAgain);
    visit_children(&root->place, old::kBeginChild, nullptr);
}

// ---- places
void Effect::find_world(Matrix* to) {
    if (!link.holder) { *to = place; return; }
    const port::Temporary<Matrix> of_holder;
    port::virtual_call<void>(link.holder.get(), HolderMatrix, &*of_holder, 0u);
    if (flags & TurnsWithHolder) {
        zge::multiply(to, place, *of_holder);
        if (!(flags & MovesWithHolder)) std::memcpy(&to->row[3], &place.row[3], 12);
        return;
    }
    if (!(flags & MovesWithHolder)) { *to = place; return; }
    const Vector &own = place.row[3], &there = of_holder->row[3];
    to->row[3].x = own.x + there.x;
    to->row[3].y = own.y + there.y;
    to->row[3].z = own.z + there.z;
    std::memcpy(to, &place, 3 * sizeof(Vector));
}
const Matrix& Effect::up_to_date() {
    if (flags & PlaceIsOld) {
        find_world(&world);
        flags &= ~PlaceIsOld;
    }
    return world;
}
void Effect::get_matrix(Effect* e, Matrix* to) { *to = e->up_to_date(); }
const Matrix* Effect::matrix(Effect* e) { return &e->up_to_date(); }
void Effect::get_place(Effect* e, Vector* to) { std::memcpy(to, &e->up_to_date().row[3], 12); }
const Vector* Effect::where(Effect* e) { return &e->up_to_date().row[3]; }
void Effect::look_for_view(Effect* e) {
    const zge::Camera* const camera = zge::find_camera(0);
    const heroes::StackObject<Vector> ball;
    port::virtual_call<void>(e, 4, ball.get());
    ball->w = e->definition->reach;
    const uint32_t outside = xmn::zge::sphere_in_view(camera, ball.get());
    e->flags = uint16_t((e->flags & ~(ViewIsOld | IsOutOfView)) | (outside == 1 ? IsOutOfView : 0));
}
uint32_t EffectGiver::is_in_view(EffectGiver* g) {
    Effect* const e = g->effect();
    if (e->flags & Effect::ViewIsOld) port::virtual_call<void>(e, 1);
    return !(e->flags & Effect::IsOutOfView);
}
void EffectGiver::get_matrix(EffectGiver* g, Matrix* to, uint32_t) { port::virtual_call<void>(g->effect(), 2, to); }
void EffectGiver::get_place(EffectGiver* g, Vector* to, uint32_t) { port::virtual_call<void>(g->effect(), 4, to); }
const Matrix* EffectGiver::matrix(EffectGiver* g, uint32_t) { return port::virtual_call<const Matrix*>(g->effect(), 3); }
const Vector* EffectGiver::where(EffectGiver* g, uint32_t) { return port::virtual_call<const Vector*>(g->effect(), 5); }
addr EffectGiver::model(EffectGiver* g) {
    PlaceGiver* const holder = g->effect()->link.holder.get();
    return holder ? port::virtual_call<addr>(holder, Model) : 0;
}
void EffectGiver::let_go(EffectGiver* g) {
    if (Part* const root = g->effect()->root.get()) port::virtual_call<void>(&root->place, 12);
    if (PlaceGiver* const holder = g->effect()->link.holder.get()) port::virtual_call<void>(holder, 12);
}

// ---- its course
void Effect::advance(Effect* e, float seconds) {
    const float step = old::effect_speed() * seconds;
    e->flags |= PlaceIsOld | ViewIsOld | IsOutOfView;
    if (step == 0 || !e->root || e->users <= 0) return;
    for (zge::Link* l = e->modifiers.first.get(); l; l = l->next.get()) port::virtual_call<void>(Modifier::of(l), 2, step);
    Part* const root = e->root.get();
    if ((e->flags & HasStopped && part_is_done(root)) || (e->root->flags & ChildrenAreOver && !(e->flags & Lasts))) {
        root->flags |= NeverAgain;
        if (root->element) port::virtual_call<void>(root->element.get(), 0, 1u);
        root->element = {};
        visit_children(&root->place, old::kFinishChild, nullptr);
        --e->users;
    }
    port::virtual_call<void>(e->root.get(), 6, step);
    if (e->root && e->flags & IsForgotten) {
        port::virtual_call<void>(e->root.get(), 0, 1u);
        e->root = e->part = {};
        zge::remove_frame_call(e->frame_call.get());
    }
    e->time = step + e->time;
}
int draw_effect(Effect* e) {
    if (e->flags & Effect::IsForgotten || e->users <= 0) return 1;
    draw_part_and_children(e->root.get());
    return 1;
}
void Effect::turn(Effect* e, uint32_t on) {
    if (is_held_back(*e) || e->users <= 0) return;
    if (on) e->start();
    else if (e->root) e->flags |= IsForgotten;
    if (e->root) {
        if (on) e->root->flags |= IsOn;
        else e->root->flags &= ~IsOn;
    }
    e->is_on = on;
}
void stop_effect_of_moved_holder(void*, Effect* e) { Effect::stop(e); }
Order* delete_order(Order* o, uint32_t release) {
    o->table = old::kOrderTable;
    if (o->holder) {
        port::virtual_call<void>(o->holder.get(), 0, 1u);
        o->holder = {};
    }
    if (release & 1) old::effect_heap->release(o);
    return o;
}
void let_go_of_all_effects() {
    zge::HashTable* const all = &*old::effects;
    for (zge::HashEntry* entry = zge::first(all); entry;) {
        zge::HashEntry* const next = zge::following(all, entry);
        Effect* const e = guest::ptr<Effect>(guest::to_guest(entry) - offsetof(Effect, entry));
        entry = next;
        Part* const root = e->root.get();
        if (!root) continue;
        if (root->flags & StaysWithPart) {
            forget_part_effects(root, 1);
            continue;
        }
        if (e->reference) {
            *e->reference = {};
            e->reference = {};
        }
        e->users = 0;
    }
}
void Effect::stop(Effect* e) {
    if (e->reference) {
        *e->reference = {};
        e->reference = {};
    }
    Part* const root = e->root.get();
    e->flags = uint16_t((e->flags & ~Lasts) | HasStopped);
    if (root) {
        if (!(root->flags & HasEnded)) {
            root->flags |= HasEnded;
            if (root->element) port::virtual_call<void>(root->element.get(), 6);
            else root->flags |= IsOver;
        }
        visit_children(&root->place, old::kStopChild, nullptr);
    }
    port::virtual_call<void>(&e->giver, 12);
}
void Effect::restart(Effect* e, float seconds) {
    e->flags &= ~HasStopped;
    Part* const root = e->root.get();
    if (!root) return;
    const port::Temporary<float> step;
    root->flags &= ~(HasEnded | 8 | IsOver | ChildrenAreOver);
    *step = seconds;
    if (root->element) port::virtual_call<void>(root->element.get(), 9, seconds);
    visit_children(&root->place, old::kRestartChild, &*step);
}
void tell_effect_that_holder_is_gone(void*, Effect* e) {
    if (e->users <= 0 || e->flags & Effect::HasStopped) return;
    if (e->flags & Effect::GoesWithHolder) port::virtual_call<void>(&e->giver, 12);
    else Effect::stop(e);
}
Effect* find_effect(uint32_t name) {
    for (const zge::HashEntry* n = zge::find(&*old::effects, name); n; n = zge::find_next(n)) {
        Effect* const e = guest::ptr<Effect>(guest::to_guest(n) - offsetof(Effect, entry));
        if (e->users > 0) return e;
    }
    return nullptr;
}
void forget_reference(Ptr<Effect>* r) {
    if (!*r) return;
    (*r)->reference = {};
    *r = {};
}
void set_reference(Ptr<Effect>* r, Effect* e) {
    if (!e) return;
    forget_reference(r);
    e->reference = heroes::keep(r);
    *r = heroes::keep(e);
}

// ---- what is attached to it
void Effect::add_function(FunctionInstance* f) {
    if (!functions) {
        functions = {guest::to_guest(old::effect_heap->allocate(16, sizeof(zge::HashTable)))};
        zge::create(functions.get(), 10);
    }
    f->entry.next = {};
    zge::insert(functions.get(), &f->entry);
}
FunctionInstance* Effect::function_named(Effect* e, uint32_t name) {
    const zge::HashEntry* const n = e->functions ? zge::find(e->functions.get(), name) : nullptr;
    return n ? guest::ptr<FunctionInstance>(guest::to_guest(n) - offsetof(FunctionInstance, entry)) : nullptr;
}
Modifier* Effect::find(uint32_t kind) const {
    for (zge::Link* l = modifiers.first.get(); l; l = l->next.get()) if (Modifier::of(l)->kind == kind) return Modifier::of(l);
    return nullptr;
}
void Effect::add(Modifier* m) {
    zge::Link* const l = &m->link;
    l->next = modifiers.first;
    l->previous = {};
    if (!modifiers.last) modifiers.last = heroes::keep(l);
    modifiers.first = heroes::keep(l);
    if (l->next) l->next->previous = heroes::keep(l);
    ++modifiers.count;
}
uint32_t Effect::add_target(Effect* e, Effect* target) {
    auto* m = static_cast<TargetsModifier*>(e->find(Modifier::Targets));
    if (!m) {
        void* const memory = old::targets->take();
        static_cast<TargetsModifier*>(memory)->first = {};
        m = new_modifier<TargetsModifier>(e, Modifier::Targets, memory, old::kTargetsTable);
    }
    m->add(target);
    return 1;
}
void Effect::set_tag(Effect* e, uint32_t value) {
    auto* m = static_cast<NumberModifier*>(e->find(Modifier::Tag));
    if (!m) m = new_modifier<NumberModifier>(e, Modifier::Tag, old::tags->take(), old::kTagTable);
    m->value = value;
}
NumberModifier* mask_of(Effect* e) {
    auto* m = static_cast<NumberModifier*>(e->find(Modifier::Mask));
    if (m) return m;
    m = new_modifier<NumberModifier>(e, Modifier::Mask, old::effect_heap->allocate(16, sizeof(NumberModifier)), old::kMaskTable);
    m->value = 0;
    return m;
}
void Effect::clear_mask(Effect* e) { mask_of(e)->value = 0; }
void Effect::turn_on(Effect* e, uint32_t name) { if (name != old::no_name()) port::virtual_call<void>(e->definition.get(), 3, e, name); }
void Effect::set_vector(Effect* e, uint32_t name, const Vector* v) {
    auto* m = static_cast<VectorsModifier*>(e->find(Modifier::Vectors));
    if (!m) {
        m = static_cast<VectorsModifier*>(old::vector_sets->take());
        zge::create(&m->values, 10);
        new_modifier<VectorsModifier>(e, Modifier::Vectors, m, old::kVectorsTable);
    }
    VectorValue* const value = m->set(name, v);
    Part* const root = e->root.get();
    if (!value || !root) return;
    if (root->element) port::virtual_call<void>(root->element.get(), 24, value);
    visit_children(&root->place, old::kVectorChanged, value);
}
void TargetsModifier::add(Effect* e) {
    auto* const l = static_cast<TargetLink*>(old::effect_heap->allocate(16, sizeof(TargetLink)));
    l->effect = heroes::keep(e);
    l->previous = {};
    if (first) first->previous = heroes::keep(l);
    l->next = first;
    first = heroes::keep(l);
    ++e->users;
}
namespace {
void forget_target(TargetsModifier* m, TargetLink* l) {
    if (l->previous) l->previous->next = l->next;
    if (l->next) l->next->previous = l->previous;
    if (m->first.get() == l) m->first = l->next;
    l->next = l->previous = {};
    old::effect_heap->release(l);
}
}
void TargetsModifier::destruct(TargetsModifier* m) {
    m->table = old::kTargetsTable;
    for (TargetLink* l = m->first.get(); l;) {
        TargetLink* const next = l->next.get();
        --l->effect->users;
        forget_target(m, l);
        l = next;
    }
    m->table = old::kModifierTable;
}
TargetsModifier* TargetsModifier::release(TargetsModifier* m, uint32_t how) {
    destruct(m);
    return give_back(m, how, *old::targets);
}
void TargetsModifier::update(TargetsModifier* m, float) {
    for (TargetLink* l = m->first.get(); l;) {
        TargetLink* const next = l->next.get();
        if (l->effect->users <= 0) forget_target(m, l);
        l = next;
    }
}
NumberModifier* NumberModifier::release_tag(NumberModifier* m, uint32_t how) {
    m->table = old::kModifierTable;
    return give_back(m, how, *old::tags);
}
NumberModifier* NumberModifier::release_mask(NumberModifier* m, uint32_t how) {
    m->table = old::kModifierTable;
    if (how & 1) old::effect_heap->release(m);
    return m;
}
VectorValue* VectorValue::release(VectorValue* v, uint32_t how) {
    v->table = old::kValueTable;
    return give_back(v, how, *old::vector_values);
}
VectorValue* VectorsModifier::set(uint32_t name, const Vector* place) {
    const auto write = [&](VectorValue* v) { v->x = place->x; v->y = place->y; v->z = place->z; return v; };
    constexpr uint32_t kMost = 10;
    if (const zge::HashEntry* const n = zge::find(&values, name)) return write(guest::ptr<VectorValue>(guest::to_guest(n) - offsetof(VectorValue, entry)));
    uint32_t count = 0;
    for (uint32_t i = 0; i < values.size; ++i) count += values.buckets.get()[i].count;
    if (count >= kMost) return nullptr;
    auto* const v = static_cast<VectorValue*>(old::vector_values->take());
    v->entry = {};
    v->entry.key = name;
    v->table = old::kVectorValueTable;
    write(v);
    zge::insert(&values, &v->entry);
    return v;
}
void VectorsModifier::destruct(VectorsModifier* m) {
    m->table = old::kVectorsTable;
    for (zge::HashEntry* n = zge::first(&m->values); n;) {
        zge::HashEntry* const next = zge::following(&m->values, n);
        port::virtual_call<void>(guest::ptr<VectorValue>(guest::to_guest(n) - offsetof(VectorValue, entry)), 0, 1u);
        n = next;
    }
    if (m->values.buckets) {
        zge::engine_heap().release(m->values.buckets.get());
        m->values.buckets = {};
    }
    m->values.size = 0;
    m->table = old::kModifierTable;
}
VectorsModifier* VectorsModifier::release(VectorsModifier* m, uint32_t how) {
    destruct(m);
    return give_back(m, how, *old::vector_sets);
}

// ---- functions
FunctionInstance* FunctionInstance::construct(FunctionInstance* f, FunctionDefinition* d, void* element, const NumberKind* kind) {
    constexpr uint32_t kPlaceOfNumber = 25;
    f->table = old::kFunctionInstanceTable;
    f->definition = heroes::keep(d);
    f->kind = heroes::keep(kind);
    f->element = {guest::to_guest(element)};
    f->value = {port::virtual_call<addr>(element, kPlaceOfNumber, kind->name)};
    f->phase = f->time = 0;
    f->half_range = (d->high - d->low) * 0.5f;
    f->entry = {};
    f->entry.key = d->entry.key;
    if (d->flags & FunctionDefinition::Public) reinterpret_cast<Effect*>(static_cast<EffectElement*>(element)->effect())->add_function(f);
    return f;
}
void FunctionInstance::destruct(FunctionInstance* f) {
    f->table = old::kFunctionInstanceTable;
    if (!(f->definition->flags & FunctionDefinition::Public)) return;
    const auto* const e = reinterpret_cast<const Effect*>(static_cast<EffectElement*>(f->element.get())->effect());
    if (e->functions) zge::remove(e->functions.get(), &f->entry);
}
uint32_t FunctionInstance::step(FunctionInstance* f, float seconds) {
    constexpr float kNoLifetime = 9.99999975e-05f;
    const FunctionDefinition& d = *f->definition;
    if (d.flags & FunctionDefinition::Idle) return 1;
    if (d.lifetime > kNoLifetime && f->time > d.lifetime) return 0;
    f->time = seconds + f->time;
    f->phase += seconds;
    if (f->phase >= d.period) f->phase = 0;
    return 1;
}
void FunctionInstance::write(FunctionInstance* f, float v) {
    if (f->kind->reader == old::kReadsByte) *static_cast<uint8_t*>(f->value.get()) = uint8_t(int32_t(v));
    else *static_cast<float*>(f->value.get()) = v;
}
} // namespace xmn::effects
