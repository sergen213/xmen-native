// Instances of scripts.
#include "zge/level.h"
#include "zge/director.h"
#include "zge/bodies.h"
#include "zge/graphic_object.h"
#include "zge/memory.h"
#include "zge/model.h"
#include "zge/original.h"
#include "zge/ragdoll.h"
#include "zge/random.h"
#include "zge/scene.h"
#include "zge/entity.h"
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
using port::virtual_call;
struct Watch : TreeNode {                               // "zccDirectorInstObjMonitor"; key: address of an object that a script uses
    int32_t users;
    uint32_t name, unknown_1c;
    uint32_t flags;                                     // 1: spawned, 2: attached, 4: persistent
};
static_assert(sizeof(Watch) == 0x24);
void start_watch(Watch* w, uint32_t object, const ScriptObject& d) {
    w->key = object;
    w->users = 1;
    w->name = d.node.key;
    w->unknown_1c = d.unknown_30;
    w->flags = (w->flags & ~7u) | (d.kind() == ScriptObject::Spawned ? 1u : 0u) | (d.flags & ScriptObject::Attached ? 2u : 0u) | (d.flags & ScriptObject::Persistent ? 4u : 0u);
}
namespace {

List& active() { return ref<List>(original::kActiveDirectors); }
List& waiting() { return ref<List>(original::kWaitingDirectors); }
Tree& watches() { return ref<Tree>(original::kWatches); }
ClassPool& watch_pool() { return ref<ClassPool>(original::kWatchPool); }
Director* director_of(Link* l) { return l ? ptr<Director>(guest::to_guest(l) - offsetof(Director, link)) : nullptr; }
EffectObject* effect_of(SceneObject* o) { return ptr<EffectObject>(guest::to_guest(o) - 16); }
ScriptObject* object_of(TreeNode* n) { return ptr<ScriptObject>(guest::to_guest(n) - offsetof(ScriptObject, node)); }
DirectorAction* action_of(TreeNode* n) { return ptr<DirectorAction>(guest::to_guest(n) - offsetof(DirectorAction, node)); }
uint32_t key_of(const void* p) { return guest::to_guest(p); }
template <class T> void put_back(ClassPool& pool, T* element) {
    *reinterpret_cast<AnyPtr*>(element) = pool.unused;
    pool.unused = {guest::to_guest(element)};
}
void release(void* p) { if (p) engine_heap().release(p); }

// Whoever ends an object that a script uses has to tell the directors: SceneObject::ends does it.
void set_ends(SceneObject* o, addr function) {
    o->ends = {function};
    o->flags = (o->flags & ~0x1c000u) | SceneObject::TellsEnd;
}
void watch(SceneObject* o, const ScriptObject& d) {
    if (auto* const w = find<Watch>(watches(), key_of(o))) { ++w->users; return; }
    auto* const w = static_cast<Watch*>(watch_pool().take());
    start_watch(w, key_of(o), d);
    insert(&watches(), w);
    set_ends(o, original::kObjectEnds);
}
void unwatch(Director* d, SceneObject* o, uint32_t release) {
    auto* const w = find<Watch>(watches(), key_of(o));
    if (!w || --w->users) return;
    set_ends(o, 0);
    if (!(w->flags & 4) && release) virtual_call<void>(d, Director::Release, o, w->unknown_1c, w->flags & 1);
    const port::Temporary<uint32_t> key;
    *key = key_of(o);
    extract(&watches(), &*key);
    put_back(watch_pool(), w);
}
// Everything that was activated by hand and has no object of its own gets one, if the subclass knows any.
void release_missing(Director* d) {
    if (d->unknown_1c != 1) return;
    for (uint32_t i = 0; i < d->object_count; ++i) if (!d->objects.get()[i] && !find(watches(), 0)) virtual_call<void>(d, Director::Release, d->objects.get()[i].get(), 0u, 0u);
}
void activate(Director* d) {
    remove(&waiting(), &d->link);
    push_back(&active(), &d->link);
    d->active = 1;
}
void deactivate(Director* d) {
    d->active = 0;
    remove(&active(), &d->link);
    push_back(&waiting(), &d->link);
}
void visit_objects(Director* d, addr visit, uint32_t depth = 0) { // depth: of the call, see port::call_at_depth
    const port::Deeper inner(depth);
    for_each(&d->script->objects, {visit}, d);
}

// ---- places ----------------------------------------------------------------------------------------------------------------------
float spread(float range) {                             // from -range to nearly +range
    static const float kPart = 1.0f / 256;
    return float(int32_t(next_random() & 511) - 256) * kPart * range;
}
struct Jitter { Vector place; Quaternion turn; };
Jitter jitter(const ScriptObject& o) {
    static const float kDegree = 65536.0f / 360;
    Jitter j{};
    j.place.x = spread(o.place_spread.x);
    j.place.y = spread(o.place_spread.y);
    j.place.z = spread(o.place_spread.z);
    const float x = spread(o.angle_spread.x), y = spread(o.angle_spread.y), z = spread(o.angle_spread.z);
    j.turn = quaternion_of(Angles{int16_t(int32_t(x * kDegree)), int16_t(int32_t(y * kDegree)), int16_t(int32_t(z * kDegree))});
    return j;
}
Vector sum(const Vector& a, const Vector& b) { return {a.x + b.x, a.y + b.y, a.z + b.z, 0}; }
constexpr Matrix kIdentity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
constexpr Quaternion kNoTurn = {0, 0, 0, 1};
SceneObject* relative_of(const Director* d, const ScriptObject& o) { return d->objects.get()[o.relative->index].get(); }
ModelPart* part_of(SceneObject* o, uint32_t name) {     // name 0: the first one. 0: not a model, or no such part
    if (o->kind() != SceneObject::Model) return nullptr;
    const auto* const m = static_cast<const ModelInstance*>(o->target.get());
    return name ? find_part(m, name) : m->parts.get();
}
struct Base { Matrix* place; Quaternion turn; SceneObject* object; }; // what the place of a script object is relative to
Base base_of(const Director* d, const ScriptObject& o, Matrix* room) {
    *room = kIdentity;
    if (o.relative->kind() == ScriptObject::World) {
        set_axes(room, d->turn);
        room->row[3] = {d->place.x, d->place.y, d->place.z, 1};
        return {room, d->turn, nullptr};
    }
    SceneObject* const p = relative_of(d, o);
    if (!p) return {room, kNoTurn, nullptr};
    zge::update(p);
    if (ModelPart* const part = part_of(p, o.relative_part)) {
        bone_matrix(static_cast<ModelInstance*>(p->target.get()), part, room, 0);
        if (!is_right_handed(room)) mirror_x(room, room);
    } else *room = *world_matrix(p);
    return {room, quaternion_of(*room), p};
}
} // namespace

// An object that the script made: puts it to its place, or ties it to another one.
void Director::place_object(ScriptObject* o) {
    if (!o->node.key || o->kind() != ScriptObject::Spawned) return;
    SceneObject* const target = objects.get()[o->index].get();
    if (!target) return;
    const Jitter j = jitter(*o);
    const port::Temporary<Vector> at;
    const port::Temporary<Quaternion> q;
    if (o->flags & ScriptObject::Attached) {
        if (!o->relative) return;
        SceneObject* const p = relative_of(this, *o);
        if (!p) return;
        zge::update(p);
        ModelPart* const part = part_of(p, o->relative_part);
        *at = sum(o->place, j.place);
        *q = multiply(o->turn, j.turn);
        move(target, &*at);
        zge::turn(target, &*q);
        if (!initialized) attach(target, p, part);
        zge::update(p);
        bodies_follow(target, 0, 1);
        return;
    }
    const TemporaryMatrix room;
    const Base base = base_of(this, *o, &*room);
    *at = transform(*base.place, sum(o->place, j.place));
    *q = multiply(multiply(o->flags & ScriptObject::OwnTurn ? kNoTurn : base.turn, j.turn), o->turn);
    move(target, &*at);
    zge::turn(target, &*q);
    zge::update(target);
    bodies_follow(target, 0, 1);
    // It takes over the speed of what it comes from.
    RigidBody* const own = rigid_body(target);
    if (!own || original::fields(own).fixed) return;
    RigidBody* const other = rigid_body(base.object);
    if (!other || original::fields(other).fixed) return;
    const addr from = original::fields(other).motion.value;
    original::set_speed(own, &ref<Vector>(from + 0xd0));
    original::set_spin(own, &ref<Vector>(from + 0xe0));
}
void Director::place_effect(ScriptObject* o) {
    const port::AlignedFrame frame(32, 0xc0);
    if (!o->node.key) return;
    SceneObject* const in_list = objects.get()[o->index].get();
    if (!in_list) return;
    Effect* const effect = effect_of(in_list)->effect.get();
    if (!effect) return;
    const Jitter j = jitter(*o);
    Matrix& m = frame.at<Matrix>(0x40);                 // the effect gets the fourth column, which only some of the ways set
    const auto place = [&](const Quaternion& turn, const Vector& at) {
        set_axes(&m, turn);
        m.row[3].x = at.x;
        m.row[3].y = at.y;
        m.row[3].z = at.z;
        effect->place = m;
        effect->changed |= 2;
    };
    if (!(o->flags & ScriptObject::Attached)) {
        const TemporaryMatrix room;
        const Base base = base_of(this, *o, &*room);
        const Matrix world = *base.place;
        m = world;
        place(multiply(multiply(o->flags & ScriptObject::OwnTurn ? kNoTurn : base.turn, j.turn), o->turn), transform(world, sum(o->place, j.place)));
        original::effect_moved(effect);
        return;
    }
    place(multiply(o->turn, j.turn), sum(o->place, j.place));
    if (SceneObject* const p = o->relative ? relative_of(this, *o) : nullptr) {
        zge::update(p);
        ModelPart* const part = part_of(p, o->relative_part);
        if (!initialized) {                              // without memory for a holder the original fails, too
            void* container;
            if (part && o->relative_part) {
                container = take_part_container();
                original::construct_holder(container, guest::to_guest(p), original::kContainerMoved, effect);
                ref<addr>(guest::to_guest(container)) = original::kPartContainerTable;
                ref<Ptr<ModelPart>>(guest::to_guest(container) + 0x28) = ptr_to(part);
                ref<Ptr<SceneObject>>(guest::to_guest(container) + 0x1c) = ptr_to(p);
            } else {
                SceneObject* const child = o->relative_part ? find_child(p, o->relative_part) : nullptr;
                container = original::take_container();
                static_cast<ObjectHolder*>(container)->construct(guest::to_guest(child ? child : p), original::kContainerMoved, effect);
            }
            static_cast<ObjectHolder*>(container)->hang(&effect->held);
        }
    }
    original::effect_moved(effect);
}

// ---- objects of an instance ----------------------------------------------------------------------------------------------------
namespace {
bool delayed(const Director* d, const ScriptObject& o) { return o.delay > 0 && o.delay > d->time; }
uint32_t copy_flags(const ScriptObject& o) { return (o.flags & ScriptObject::Mirrored ? 1u : 0u) | (o.flags & ScriptObject::Copied ? 2u : 0u); }
SceneObject* source_of(const Director* d, const ScriptObject& o) { return o.source ? d->objects.get()[o.source->index].get() : nullptr; }
void set(Director* d, ScriptObject* o, SceneObject* object, ScriptObject* definition) {
    d->objects.get()[o->index] = ptr_to(object);
    d->definitions.get()[o->index] = ptr_to(definition);
}
} // namespace
SceneObject* create_effect_object(EffectObject* e, Effect* effect) {
    e->table = original::kEffectObjectTable;
    e->effect = {};
    SceneObject* const o = e->object();
    o->flags = (o->flags & 0xffffffe8) | EffectObject::Kind;
    if (effect) {
        effect->holder = ptr_to(&e->effect);
        e->effect = ptr_to(effect);
    }
    return o;
}
EffectObject* destroy_effect_object(EffectObject* e, uint32_t with_memory) {
    e->table = original::kEffectObjectTable;
    if (e->effect) original::end_effect(e->effect.get());
    if (e->effect) {                                    // still there
        e->effect->holder = {};
        e->effect = {};
    }
    if (with_memory & 1) put_back(ref<ClassPool>(original::kEffectObjectPool), e);
    return e;
}
void Director::spawn(ScriptObject* o) {
    if (delayed(this, *o)) return;
    port::call_at_depth(32);
    auto* const made = virtual_call<SceneObject*>(this, Spawn, source_of(this, *o), o->instance, copy_flags(*o), o->entity.get());
    set(this, o, made, o);
    if (made && o->flags & ScriptObject::Watched) watch(made, *o);
}
void Director::spawn_effect(ScriptObject* o) {
    if (delayed(this, *o)) return;
    SceneObject* const source = source_of(this, *o);
    port::call_at_depth(36);
    auto* const effect = virtual_call<Effect*>(this, SpawnEffect, o->node.key, source, o->instance, copy_flags(*o), o->entity.get());
    SceneObject* made = nullptr;
    if (effect) {
        auto* const e = static_cast<EffectObject*>(ref<ClassPool>(original::kEffectObjectPool).take());
        made = create_effect_object(e, effect);
    }
    set(this, o, made, o);
    if (source && o->flags & ScriptObject::Watched) watch(source, *o); // the original watches the wrong one
}
void Director::drop_object(SceneObject* o, uint32_t release) {
    if (!o || !objects) return;
    for (uint32_t i = 0; i < object_count; ++i) {
        if (objects.get()[i].get() != o) continue;
        const ScriptObject* const d = definitions.get()[i].get();
        if (!d) continue;
        if (d->flags & ScriptObject::Watched) unwatch(this, o, release);
        objects.get()[i] = {};
        definitions.get()[i] = {};
    }
}
void Director::drop_objects() {
    if (objects) {
        for (uint32_t i = 0; i < object_count; ++i) {
            SceneObject* const o = objects.get()[i].get();
            if (!o) continue;
            const ScriptObject* const d = definitions.get()[i].get();
            if (o->kind() == EffectObject::Kind) {
                EffectObject* const e = effect_of(o);
                if (Effect* const effect = e->effect.get(); d && d->flags & ScriptObject::Persistent && effect && effect->holder) { // it lives on by itself
                    *effect->holder = {};
                    effect->holder = {};
                }
                virtual_call<void>(e, 0, 1u);
            } else if (d && d->flags & ScriptObject::Watched) unwatch(this, o, 1);
        }
        release(objects.get());
        release(definitions.get());
        objects = {};
        definitions = {};
    }
    while (Link* const l = running.first.get()) {
        zge::remove(&running, l);
        virtual_call<void>(ptr<RunningAction>(guest::to_guest(l) - 4), 0, 1u);
    }
}
void Director::replace(uint32_t name, SceneObject* o) {
    if (objects) {
        for (uint32_t i = 0; i < object_count; ++i) {
            const Ptr<ScriptObject> d = definitions.get()[i];
            if (!d || d->node.key != name) continue;
            drop_object(objects.get()[i].get(), 1);
            definitions.get()[i] = d;
            objects.get()[i] = ptr_to(o);
            if (o && d->flags & ScriptObject::Watched) watch(o, *d);
            break;
        }
    }
    visit_objects(this, original::kPlaceScriptObject);
}
bool Director::find(uint32_t name, Ptr<SceneObject>* object, Ptr<ScriptObject>* definition) const {
    if (!definitions || !objects) return false;
    for (uint32_t i = 0; i < object_count; ++i) {
        const Ptr<ScriptObject> d = definitions.get()[i];
        if (!d || d->node.key != name) continue;
        if (definition) *definition = d;
        if (object) *object = objects.get()[i];
        return true;
    }
    return false;
}

// ---- visitors: of the objects and actions of a script, of all instances ----------------------------------------------------------
int run_action(TreeNode* n, Director* d) {
    DirectorAction* const a = action_of(n);
    port::call_at_depth(16);
    virtual_call<void>(a, DirectorAction::Run, d);
    if (a->time > d->last_time) d->last_time = a->time;
    return 1;
}
int undo_action(TreeNode* n, Director* d) { virtual_call<void>(action_of(n), DirectorAction::Undo, d); return 1; }
int find_script_object(TreeNode* n, Director* d) {      // the ones that are there already
    ScriptObject* const o = object_of(n);
    set(d, o, nullptr, nullptr);
    if (!o->node.key || o->kind() == ScriptObject::World) { set(d, o, nullptr, o); return 1; }
    if (o->kind() > ScriptObject::Named) return 1;
    port::call_at_depth(28);
    auto* const found = virtual_call<SceneObject*>(d, Director::FindObject, o->node.key, &o->unknown_30, &o->unknown_32, o->kind());
    set(d, o, found, o);
    if (found && o->flags & ScriptObject::Watched) watch(found, *o);
    return 1;
}
int spawn_script_object(TreeNode* n, Director* d) {
    ScriptObject* const o = object_of(n);
    const port::Deeper inner(8);
    if (!o->node.key) set(d, o, nullptr, o);
    else if (o->kind() == ScriptObject::Spawned) d->spawn(o);
    else if (o->kind() == ScriptObject::Effect) d->spawn_effect(o);
    return 1;
}
int place_script_object(TreeNode* n, Director* d) {
    ScriptObject* const o = object_of(n);
    if (o->kind() == ScriptObject::Spawned) virtual_call<void>(d, Director::Place, o);
    else if (o->kind() == ScriptObject::Effect) d->place_effect(o);
    return 1;
}
int spawn_delayed(TreeNode* n, Director* d) {
    ScriptObject* const o = object_of(n);
    if (!(o->delay > 0) || (o->kind() != ScriptObject::Spawned && o->kind() != ScriptObject::Effect) || d->objects.get()[o->index]) return 1;
    const port::Deeper inner(12);
    if (o->kind() == ScriptObject::Spawned) {
        d->spawn(o);
        virtual_call<void>(d, Director::Place, o);
    } else {
        d->spawn_effect(o);
        d->place_effect(o);
    }
    return 1;
}
int call_script(TreeNode* n, Director* d) {
    const ScriptObject* const o = object_of(n);
    if (!o->node.key || o->kind() != ScriptObject::Call) return 1;
    const auto* const library = o->library ? find<ScriptLibrary>(ref<Tree>(original::kScriptLibraries), o->library) : d->script->library.get();
    if (!library) return 1;
    TreeNode* const s = find(library->scripts, o->node.key);
    if (!s) return 1;
    if (auto* const child = virtual_call<Director*>(d, Director::CallScript, s, 1u)) virtual_call<void>(child, Director::Start, 0u);
    return 1;
}
int drop_from_director(TreeNode* tracker, SceneObject* o) { ptr<Director>(tracker->key)->drop_object(o, 0); return 1; }
int object_ends(SceneObject* o) {                       // SceneObject::ends of what a script uses
    for (SceneObject* c = o->family ? o->family->child.get() : nullptr; c;) {
        SceneObject* const next = c->family ? c->family->sibling.get() : nullptr;
        detach(c, 0);
        c = next;
    }
    for_each(&ref<Tree>(original::kTrackers), {original::kDropFromDirector}, o);
    return 1;
}

Director* Director::destroy_and_give_back(Director* d, uint32_t release) {
    d->destroy();
    if (release & 1) ref<ClassPool>(original::kDirectorClassPool).give_back(d);
    return d;
}
SceneObject* Director::find_named(Director*, uint32_t name, uint16_t* of_level, uint16_t*, uint32_t) {
    *of_level = 0;
    if (SceneObject* const o = find_scene_object(name, 0, nullptr)) return o;
    *of_level = 1;                                      // one of the level's graphic objects, then
    GraphicObject* const part = find_graphic_object(name, 0, 0);
    return part ? model_object_of(part, 1) : nullptr;
}
SceneObject* Director::copy_of(Director*, SceneObject* source, uint32_t, uint32_t, const char*) { return source ? copy(source, 1) : nullptr; }
Director* Director::child_of(Director*, Script* s, uint32_t) {
    auto* const child = static_cast<Director*>(ref<ClassPool>(original::kDirectorClassPool).take());
    return child->create(s, 1);
}
void Director::let_go(Director*, SceneObject* object, uint32_t, uint32_t own) {
    if (!own || !object) return;
    if ((object->flags & 0x1f) != EffectObject::Kind) {
        zge::destroy(object);
        return;
    }
    auto& effect = reinterpret_cast<EffectObject*>(reinterpret_cast<uint8_t*>(object) - offsetof(EffectObject, unknown_10))->effect;
    if (effect) {
        --ref<int32_t>(guest::to_guest(effect.get()) + 0x10c);
        ref<uint32_t>(guest::to_guest(effect.get()) + 0x124) = 0;
        effect = {};
    }
}

// ---- life ------------------------------------------------------------------------------------------------------------------------
Director* Director::create(Script* s, uint32_t unknown) {
    unknown_20 = unknown;
    table = original::kDirectorTable;
    unknown_1c = 1;
    script = ptr_to(s);
    if (s) ++s->users;
    last_time = -1;
    objects = {};
    definitions = {};
    object_count = 0;
    time = 0;
    stays = paused = active = unknown_48 = loops = initialized = 0;
    clear(&running);
    place = {0, 0, 0, 0};
    turn = kNoTurn;
    ++ref<int32_t>(original::kDirectorCount);
    auto* const t = static_cast<Tracker*>(engine_heap().allocate(16, sizeof(Tracker)));
    if (t) t->key = key_of(this);
    tracker = ptr_to(t);
    insert(&ref<Tree>(original::kTrackers), t);
    push_back(&waiting(), &link);
    return this;
}
void Director::destroy() {
    table = original::kDirectorTable;
    Tree& trackers = ref<Tree>(original::kTrackers);
    if (TreeNode* const t = zge::find(trackers, key_of(this))) {
        erase(&trackers, t);
        engine_heap().release(t);
    } else if (tracker) {
        engine_heap().release(tracker.get());
        tracker = {};
    }
    if (Script* const s = script.get()) {
        leave_script(s);
        script = {};
    }
    release(objects.get());
    release(definitions.get());
    objects = {};
    definitions = {};
    --ref<int32_t>(original::kDirectorCount);
}
void Director::initialize() {
    time = 0;
    ended = 0;
    objects = {};
    definitions = {};
    object_count = script->objects.count;
    if (object_count) {
        const uint32_t bytes = object_count * 4;
        objects = ptr_to(static_cast<Ptr<SceneObject>*>(engine_heap().allocate(16, bytes)));
        definitions = ptr_to(static_cast<Ptr<ScriptObject>*>(engine_heap().allocate(16, bytes)));
        std::memset(static_cast<void*>(objects.get()), 0xff, bytes);
        std::memset(static_cast<void*>(definitions.get()), 0xff, bytes);
    }
    loops = script->loops;
    visit_objects(this, original::kFindScriptObject, 16);
    visit_objects(this, original::kSpawnScriptObject, 28);
    visit_objects(this, original::kPlaceScriptObject, 40);
    initialized = 1;
}
void Director::run_until(float seconds) {
    static const float kStep = 1e-05f;
    float &low = ref<float>(original::kActionsFrom), &high = ref<float>(original::kActionsTo);
    low = last_time + kStep;
    high = seconds + time;
    {
        const port::Deeper inner(24);
        for_each_between(&script->actions, {original::kRunAction}, reinterpret_cast<uint32_t*>(&low), reinterpret_cast<uint32_t*>(&high), this);
    }
    for (Link* l = running.first.get(); l;) {
        auto* const a = ptr<RunningAction>(guest::to_guest(l) - 4);
        port::call_at_depth(20);
        if (virtual_call<int>(a, 1, this, time)) { l = l->next.get(); continue; }
        Link* const next = l->next.get();
        zge::remove(&running, l);
        virtual_call<void>(a, 0, 1u);
        l = next;
    }
}
bool Director::update(float seconds) {
    constexpr uint32_t kAtEnd = 0x4a24;                 // the event of the end
    visit_objects(this, original::kSpawnDelayed, 20);
    {
        const port::Deeper inner(12);
        run_until(seconds);
    }
    time = seconds + time;
    if (!(time > script->duration)) return true;
    if (!ended) {
        const port::Temporary<uint32_t> event;
        *event = kAtEnd;
        for_each_between(&script->late_actions, {original::kRunAction}, &*event, &*event, this);
        ended = 1;
    }
    return script->persistent || !virtual_call<uint32_t>(this, Goes);
}
void Director::start(uint32_t pause) {
    ended = 0;
    if (!script) return;
    if (!initialized) {
        const port::Deeper inner(12);
        initialize();
    }
    if (active) virtual_call<void>(this, Rewind);
    else {
        activate(this);
        release_missing(this);
        visit_objects(this, original::kCallScript, 28);
    }
    paused = pause;
    if (pause) virtual_call<int>(this, Update, 1000000.0f); // to its end
}
void Director::restart() {                              // of a script that loops
    ended = 0;
    if (paused) return;
    const float past = script->duration > time ? script->duration : time;
    if (!(past >= script->duration)) return;
    last_time = -1;
    time = past - script->duration;
    initialize();
    active = 1;
    release_missing(this);
}
void Director::rewind() {
    if (!initialized) return;
    if (!active) activate(this);
    time = 0;
    last_time = -1;
    visit_objects(this, original::kPlaceScriptObject);
}
void Director::end() {
    if (!initialized) return;
    time = 100000;
    run_until(0);
}
void Director::finish() {
    paused = 1;
    virtual_call<int>(this, Update, 10000.0f);
    const int count = virtual_call<int>(this, ChildCount);
    for_each(&script->actions, {original::kUndoAction}, this);
    for (int i = 0; i < count; ++i) if (auto* const child = virtual_call<Director*>(this, Child, i)) child->finish();
}

// ---- all of them -------------------------------------------------------------------------------------------------------------------
Director* delete_director(Director* d) {
    d->drop_objects();
    Director* next = nullptr;
    if (d->active) {
        d->active = 0;
        next = director_of(d->link.next.get());
        remove(&active(), &d->link);
    } else remove(&waiting(), &d->link);
    virtual_call<void>(d, Director::SlotDestroy, 1u);
    return next;
}
void delete_directors() {
    for (List* const list : {&active(), &waiting()}) while (Link* const l = list->first.get()) delete_director(director_of(l));
}
void update_directors(float seconds) {
    for (Director* d = director_of(active().first.get()); d;) {
        port::call_at_depth(20);                        // a script that is made in there copies old stack
        if (!virtual_call<int>(d, Director::Update, seconds)) {
            if (d->loops) {
                d->drop_objects();
                d->restart();
            } else if (!d->stays) {
                d = delete_director(d);
                continue;
            } else {
                Director* const next = director_of(d->link.next.get());
                deactivate(d);
                d = next;
                continue;
            }
        }
        d = director_of(d->link.next.get());
    }
}
void drop_directors_of(const Director* except, SceneObject* o, uint32_t script, uint32_t all) {
    for (Director* d = director_of(active().first.get()); d;) {
        if (d == except || !o || (script && d->script->key != script)) { d = director_of(d->link.next.get()); continue; }
        uint32_t i = 0;
        while (i < d->object_count && d->objects.get()[i].get() != o && !all) ++i;
        if (i < d->object_count) {
            if (!d->stays) d = delete_director(d);
            else {
                Director* const next = director_of(d->link.next.get());
                deactivate(d);
                d = next;
            }
            if (!d) return;
        }
        if (i == d->object_count) d = director_of(d->link.next.get()); // the original compares with the count of the next one here
    }
}
int reset_directors() {
    clear(&active());
    clear(&waiting());
    create(&watches(), original::kKeyLess, 1);
    create(&ref<Tree>(original::kTrackers), original::kKeyLess, 0);
    return 1;
}
Script* find_script_in(const ScriptLibrary* library, uint32_t name) { return find<Script>(library->scripts, name); }
TreeNode* find_library_script(uint32_t library, uint32_t name) {
    if (!library) return nullptr;
    const port::Temporary<uint32_t> key;
    *key = library;
    auto* const found = static_cast<ScriptLibrary*>(find(&ref<Tree>(original::kScriptLibraries), &*key));
    if (!found) return nullptr;
    *key = name;
    return find(&found->scripts, &*key);
}
Effect* Director::find_effect(uint32_t name) {
    for (uint32_t i = 0; i < object_count; ++i) {
        SceneObject* const o = objects.get()[i].get();
        if (!o || o->kind() != EffectObject::Kind) continue;
        // The object is a part of an EffectObject; its effect stands behind it.
        const addr effect = guest::ref<addr>(guest::to_guest(o) + 0x70);
        if (effect && guest::ref<uint32_t>(effect + 0x28) == name) return guest::ptr<Effect>(effect);
    }
    return nullptr;
}
void* take_part_container() { return ref<ClassPool>(0x4ab1170).take(); }
void* take_scene_sound_room() { return ref<ClassPool>(0x4ab114c).take(); }
} // namespace xmn::zge
