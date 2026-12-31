#include "zge/animation_player.h"
#include "zge/model.h"
#include "zge/node_looks.h"
#include "zge/original.h"
#include "zge/random.h"
#include "zge/text.h"
#include <cstring>
#include <span>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
template <class T> T* take_from(addr pool) {            // zeroed
    void* const e = take(ptr<Pool>(ref<addr>(pool)));
    std::memset(e, 0, sizeof(T));
    return static_cast<T*>(e);
}
void give_to(addr pool, void* e) { give_back(ptr<Pool>(ref<addr>(pool)), e); }
template <class T> T* as(Ptr<Link> l) { return static_cast<T*>(l.get()); }
// Runs through a list. The current element may leave it.
template <class T, class Do> void each(const List& list, Do run) {
    for (T* e = as<T>(list.first); e;) {
        T* const next = as<T>(e->next);
        run(e);
        e = next;
    }
}
AnimationLayer* layer_of(const AnimatedObject* a, uint32_t pose) {
    AnimationLayer* l = as<AnimationLayer>(a->layers.first);
    while (l && l->pose->name != pose) l = as<AnimationLayer>(l->next);
    return l;
}
AnimationLayer* main_layer(const AnimatedObject* a) { return layer_of(a, Pose::kMain); }
// The newest request for a pose.
template <class Is> AnimationRequest* last_request(const AnimatedObject* a, Is is) {
    AnimationRequest* r = as<AnimationRequest>(a->requests.last);
    while (r && !is(*r)) r = as<AnimationRequest>(r->previous);
    return r;
}
bool shows(const AnimationLayer& l, float time) { const Playing* const p = l.pose->playing.get(); return p && p->end >= time; }

AnimationLayer* add_layer(AnimatedObject* a) {
    auto* const l = take_from<AnimationLayer>(original::kLayerPool);
    l->speed = 1;
    push_back(&a->layers, l);
    return l;
}
GraphicObject* seen_part(const SceneObject* o) {        // of a model
    if (o->kind() != SceneObject::Model || !o->target) return nullptr;
    return static_cast<const ModelInstance*>(o->target.get())->root();
}
constexpr StepDone kDone{original::kStepDone};
} // namespace

void drop_requests(AnimatedObject* a, const AnimationLayer* l) {
    each<AnimationRequest>(a->requests, [&](AnimationRequest* r) {
        if (r->pose.value != l->pose.value) return;
        set_listener(r->run, nullptr, l->pose.get());
        remove(&a->requests, r);
        give_to(original::kRequestPool, r);
    });
}
void drop_overlays(AnimatedObject* a) {
    each<AnimationOverlay>(a->overlays, [](AnimationOverlay* o) { give_to(original::kOverlayPool, o); });
    a->overlays = {};
}

Tree& animated_objects() { return ref<Tree>(original::kAnimatedObjects); }
AnimatedObject* find_animated(SceneObject* o) { return find<AnimatedObject>(animated_objects(), guest::to_guest(o)); }
uint32_t newest_run_of(SceneObject* o, uint32_t pose) {
    AnimatedObject* const a = find_animated(o);
    if (!a) return 0;
    for (Link* l = a->requests.last.get(); l; l = l->previous.get())
        if (const auto* const r = static_cast<const AnimationRequest*>(l); r->pose->name == pose) return r->run;
    return 0;
}

int play(SceneObject* o, uint32_t pose, Animation* animation, float blend, uint32_t flags, addr stepped, void* context) {
    AnimatedObject* a = find_animated(o);
    if ((ref<uint8_t>(original::kNeverBlend) & PlayWhenSeen) && !(flags & PlayAlways)) flags |= PlayWhenSeen;
    if (flags & PlayWhenSeen) {
        if (GraphicObject* const part = seen_part(o); part && is_unseen(part)) {
            stop_animations(o);
            a = nullptr;
        }
    }
    if (!a) {
        a = take_from<AnimatedObject>(original::kAnimatedPool);
        a->key = guest::to_guest(o);
        if (!o->poses) restart_poses(o);
        insert(&animated_objects(), a);
        add_layer(a)->pose = o->poses;
    }
    AnimationLayer* layer = as<AnimationLayer>(a->layers.first);
    if (pose != Pose::kMain && !(layer = layer_of(a, pose))) {
        layer = add_layer(a);
        layer->pose = ptr_to(find_pose(o, pose));
    }
    a->always = !(flags & PlayWhenSeen);
    a->keeps_last = flags & PlayKeepsLast;
    a->outside = flags & PlayOutside;
    if (AnimationRequest* const r = as<AnimationRequest>(a->requests.last); (flags & PlayNotAgain) && r && r->animation.get() == animation) {
        r->loop = flags & PlayLoop;
        return 1;
    }
    for (AnimationRequest* r = as<AnimationRequest>(a->requests.last); r; r = as<AnimationRequest>(r->previous)) if (r->pose->name == pose) r->loop = 0;

    auto* const r = take_from<AnimationRequest>(original::kRequestPool);
    r->loop = flags & PlayLoop;
    r->blend = blend;
    r->animation = ptr_to(animation);
    r->pose = layer->pose;
    r->start = layer->time;
    r->listener = {{stepped}, {guest::to_guest(context)}, {guest::to_guest(r)}, {original::kRequestDone}};
    if (blend > 0) {
        if (a->still) if (AnimatedObject* const old = find_animated(o)) remove(old); // and goes on with it: its memory still holds the values
        r->run = play_blended(o, animation, layer->pose.get(), layer->time, blend);
    } else {
        drop_requests(a, layer);
        drop_overlays(a);
        a->still = 0;
        layer->time = 0;
        layer->speed = 1;
        r->start = 0;
        r->run = play(o, layer->pose.get(), animation, layer->time);
    }
    set_listener(r->run, &r->listener, layer->pose.get());
    push_back(&a->requests, r);
    if (o->kind() == SceneObject::Camera) o->flags = (o->flags & ~SceneObject::PoseStill) | SceneObject::PoseMoves;
    return 1;
}
int play_main(SceneObject* o, Animation* animation, float blend, uint32_t flags, addr stepped, void* context) { return play(o, Pose::kMain, animation, blend, flags, stepped, context); }

void remove_requests(AnimatedObject* a) {
    each<AnimationRequest>(a->requests, [](AnimationRequest* r) {
        set_listener(r->run, nullptr, r->pose.get());
        give_to(original::kRequestPool, r);
    });
    a->requests = {};
}
void remove_layers(AnimatedObject* a) {
    each<AnimationLayer>(a->layers, [a](AnimationLayer* l) {
        remove(&a->layers, l);
        give_to(original::kLayerPool, l);
    });
    a->layers = {};
}
void remove(AnimatedObject* a) {
    update(a->object());
    bodies_follow(a->object(), 0, 1);
    for (const AnimationLayer* l = as<AnimationLayer>(a->layers.first); l; l = as<AnimationLayer>(l->next)) stop_all(l->pose.get());
    if (TreeNode* const n = find(&animated_objects(), &a->key)) erase(&animated_objects(), n);
    remove_requests(a);
    drop_overlays(a);
    remove_layers(a);
    give_to(original::kAnimatedPool, a);
}
int stop_animations(SceneObject* o) {
    AnimatedObject* const a = find_animated(o);
    if (a) remove(a);
    return a != nullptr;
}
namespace {
// The time of a layer is behind the end of what it plays.
void end_reached(AnimatedObject* a, AnimationLayer* l) {
    SceneObject* const o = a->object();
    AnimationRequest* const r = last_request(a, [l](const AnimationRequest& r) { return r.pose->name == l->pose->name; });
    if (!r || r->pose.value != l->pose.value) return;
    if (r->loop) {
        const Playing* const p = l->pose->playing.get();
        if (!p) { l->time = 0; r->start = 0; return; }
        step(o, l->pose.get(), p->end, kDone);
        l->time -= p->end;
        r->start = 0;
        stop_all(l->pose.get());
        r->run = play(o, l->pose.get(), r->animation.get(), 0);
        set_listener(r->run, &r->listener, l->pose.get());
        step(o, l->pose.get(), 0, kDone);
    } else if (!a->keeps_last) {
        drop_requests(a, l);
        if (o->kind() == SceneObject::Camera) o->flags &= ~(SceneObject::PoseStill | SceneObject::PoseMoves);
        a->still = 0;
    }
}
} // namespace
int update(AnimatedObject* a, float seconds) {
    if (a->still) return 1;
    SceneObject* const o = a->object();
    if (!a->always) {
        if (GraphicObject* const part = seen_part(o); part && is_unseen(part)) {
            float sum = 0;                              // new animations still show their first picture
            for (const AnimationLayer* l = as<AnimationLayer>(a->layers.first); l; l = as<AnimationLayer>(l->next)) sum = l->time + sum;
            if (!(1e-5f > __builtin_fabsf(sum))) return 1;
        }
    }
    if (a->requests.count <= 0) return 1;
    for (AnimationLayer* l = as<AnimationLayer>(a->layers.first); l; l = as<AnimationLayer>(l->next)) {
        if (!shows(*l, l->time)) end_reached(a, l);
        step(o, l->pose.get(), l->time, kDone);
        l->time = l->speed * seconds + l->time;
    }
    return 1;
}
int update_animations(SceneObject* o, float seconds) {
    AnimatedObject* const a = find_animated(o);
    return a ? update(a, seconds) : 0;
}
void update_all_animations(float seconds) {
    port::Temporary<float> step;
    *step = seconds;
    for_each(&animated_objects(), {original::kUpdateAnimated}, &*step);
    const Pool* const pool = ptr<Pool>(ref<addr>(original::kAnimatedPool));
    if (!pool) return;
    for (Link* l = pool->used.first.get(); l;) {
        auto* const a = reinterpret_cast<AnimatedObject*>(static_cast<PoolLink*>(l) + 1);
        l = l->next.get();
        if (!a->requests.count) remove(a);
    }
}
void remove_all_animations() {
    Tree& all = animated_objects();
    while (all.count) remove(static_cast<AnimatedObject*>(all.root.get()));
    create(&all, original::kKeyLess, 0);
}

// ---- questions -------------------------------------------------------------------------------------------------------------
int is_animated(SceneObject* o) { return find_animated(o) != nullptr; }
int set_still(SceneObject* o, uint32_t still) {
    AnimatedObject* const a = find_animated(o);
    if (a) a->still = still;
    return a != nullptr;
}
namespace {
template <class Is> int over(SceneObject* o, float more, Is is) {
    const AnimatedObject* const a = find_animated(o);
    if (!a) return 1;
    for (const AnimationLayer* l = as<AnimationLayer>(a->layers.first); l; l = as<AnimationLayer>(l->next)) if (is(l->pose.get()) && shows(*l, l->time + more)) return 0;
    return 1;
}
} // namespace
int has_ended(SceneObject* o) { return over(o, 0, [](const Pose* p) { return p->name == Pose::kMain; }); }
int has_ended(SceneObject* o, uint32_t pose) { return over(o, 0, [pose](const Pose* p) { return p && p->name == pose; }); }
int ends_within(SceneObject* o, float seconds) { return over(o, seconds, [](const Pose* p) { return p->name == Pose::kMain; }); }
int set_speed(SceneObject* o, float speed, uint32_t pose) {
    const AnimatedObject* const a = find_animated(o);
    int found = 0;
    for (AnimationLayer* l = a ? as<AnimationLayer>(a->layers.first) : nullptr; l; l = as<AnimationLayer>(l->next)) if (l->pose->name == pose) { l->speed = speed; found = 1; }
    return found;
}
float speed(SceneObject* o) {
    const AnimatedObject* const a = find_animated(o);
    const AnimationLayer* const l = a ? main_layer(a) : nullptr;
    return l ? l->speed : 0;
}
int time_of(SceneObject* o, float* to) {
    const AnimatedObject* const a = find_animated(o);
    if (a) *to = main_layer(a)->time;
    return a != nullptr;
}
int set_time(SceneObject* o, float time) {
    if (const AnimatedObject* const a = find_animated(o)) main_layer(a)->time = time;
    return 1;
}
int start_of_main(SceneObject* o, float* to) { return start_of_last(o, to, Pose::kMain); }
int start_of_last(SceneObject* o, float* to, uint32_t pose) {
    const AnimatedObject* const a = find_animated(o);
    const AnimationRequest* const r = a ? last_request(a, [pose](const AnimationRequest& r) { return r.pose->name == pose; }) : nullptr;
    *to = r ? r->start : 0;
    return r != nullptr;
}
int finish_animation(SceneObject* o) {
    const AnimatedObject* const a = find_animated(o);
    if (!a || a->requests.count != 1) return 0;
    AnimationLayer* const l = as<AnimationLayer>(a->layers.first);
    const AnimationRequest* const r = as<AnimationRequest>(a->requests.first);
    l->time = float(x87(duration(r->animation.get())) + r->start);
    step(o, r->pose.get(), l->time, kDone);
    return 1;
}
namespace {
const AnimationRequest* request_of_first_layer(SceneObject* o) {
    const AnimatedObject* const a = find_animated(o);
    if (!a || !a->requests.last) return nullptr;
    const uint32_t pose = as<AnimationLayer>(a->layers.first)->pose.value;
    return last_request(a, [pose](const AnimationRequest& r) { return r.pose.value == pose; });
}
} // namespace
Animation* last_animation(SceneObject* o) { const AnimationRequest* const r = request_of_first_layer(o); return r ? r->animation.get() : nullptr; }
uint32_t last_run(SceneObject* o) { const AnimationRequest* const r = request_of_first_layer(o); return r ? r->run : 0; }
float time_left(SceneObject* o) {
    const AnimatedObject* const a = find_animated(o);
    const AnimationLayer* const l = a ? as<AnimationLayer>(a->layers.first) : nullptr;
    const AnimationRequest* const r = a ? as<AnimationRequest>(a->requests.last) : nullptr;
    if (!l || !r) return 0;
    const float left = newest_duration(l->pose.get()) - (l->time - r->start);
    return 0.0f > left ? 0.0f : left;
}
float newest_duration(SceneObject* o) {
    const AnimatedObject* const a = find_animated(o);
    return a ? newest_duration(main_layer(a)->pose.get()) : 0;
}
void start_somewhere(SceneObject* o) {
    const float length = newest_duration(o);
    const AnimatedObject* const a = find_animated(o);
    for (const AnimationLayer* l = a ? as<AnimationLayer>(a->layers.first) : nullptr; l; l = as<AnimationLayer>(l->next)) {
        float time = 0;
        time_of(o, &time);
        set_time(o, random_part() * length + time);
    }
}
void nudge(SceneObject* o) {
    const AnimatedObject* const a = find_animated(o);
    for (AnimationLayer* l = a ? as<AnimationLayer>(a->layers.first) : nullptr; l; l = as<AnimationLayer>(l->next)) {
        l->time += 0.001f;
        step(o, l->pose.get(), l->time, kDone);
    }
}

// ---- who hears about it -------------------------------------------------------------------------------------------------------
void step_done(SceneObject* o, Pose* pose, uint32_t run, float time) {
    AnimationListener* l = nullptr;
    if (run == ref<uint32_t>(original::kNoRun)) l = ptr<AnimationListener>(ref<addr>(original::kLooseListener));
    else {
        const Playing* p = pose->playing.get();
        while (p && p->id != run) p = p->next.get();
        if (p) l = p->listener.get();
    }
    if (!l) return;
    constexpr uint32_t kSaved = 16;                     // registers that the original keeps on the stack
    if (l->stepped) l->stepped.at_depth(kSaved + 24, o, pose, run, time, l->context.get());
    if (time == -1.0f && l->finished) {
        l->finished.at_depth(kSaved + 20, o, pose, run, l->own_context.get());
        set_listener(run, nullptr, pose);
    }
}
void request_done(SceneObject* o, Pose* pose, uint32_t, AnimationRequest* r) {
    if (!r->next && !r->previous) return;               // it would be the only one: it stays
    AnimatedObject* const a = find_animated(o);
    if (!a) return;
    set_listener(r->run, nullptr, pose);
    remove(&a->requests, r);
    give_to(original::kRequestPool, r);
}
namespace {
NamedListener* find_listener(addr tree, uint32_t name) { return find<NamedListener>(ref<Tree>(tree), name); }
}
void tell_event(SceneObject* o, Pose* pose, float time, AnimationEvent* e) {
    if (const NamedListener* const l = find_listener(original::kEventListeners, e->kind->name))
        Callback<void(SceneObject*, Pose*, float, AnimationEvent*, void*)>{l->function}.at_depth(28, o, pose, time, e, l->context.get());
}
void tell_channel(SceneObject* o, Pose* pose, PlayingTrack* track, ChannelTrack* channel, float time) {
    if (const NamedListener* const l = find_listener(original::kChannelListeners, channel->name))
        Callback<void(SceneObject*, Pose*, PlayingTrack*, ChannelTrack*, float, void*)>{l->function}.at_depth(32, o, pose, track, channel, time, l->context.get());
}
void add_channel_listener(const char* name, addr function, void* context) {
    const uint32_t hash = name_hash(0, name);
    if (find_listener(original::kChannelListeners, hash)) return;
    auto& pool = ref<Ptr<Pool>>(original::kChannelListenerPool);
    if (!pool) pool = ptr_to(create_pool(sizeof(NamedListener), 0, 0, 0, 0));
    auto* const l = static_cast<NamedListener*>(take(pool.get()));
    l->key = hash;
    copy_text(l->name, name);
    l->function = function;
    l->context = {guest::to_guest(context)};
    insert(&ref<Tree>(original::kChannelListeners), l);
}
void remove_channel_listener(const char* name) {
    NamedListener* const l = find_listener(original::kChannelListeners, name_hash(0, name));
    if (!l) return;
    erase(&ref<Tree>(original::kChannelListeners), l);
    auto& pool = ref<Ptr<Pool>>(original::kChannelListenerPool);
    give_back(pool.get(), l);
    if (pool->used.count) return;
    destroy(pool.get());
    pool = {};
}

// ---- libraries --------------------------------------------------------------------------------------------------------------------
namespace {
std::span<AnimationLibrary, 32> libraries() { return std::span<AnimationLibrary, 32>(ptr<AnimationLibrary>(original::kLibraries), 32); }
}
Animation* find_animation(uint32_t name) {
    if (!name) return nullptr;
    for (const AnimationLibrary& l : libraries()) if (l.pool) if (const auto* const n = find<AnimationName>(l.names, name)) return n->animation.get();
    return nullptr;
}
Animation* find_animation(const char* name) { return find_animation(name_hash(0, name)); }
uint32_t create_library() {
    uint32_t i = 0;
    while (libraries()[i].users) ++i;
    AnimationLibrary& l = libraries()[i];
    l.pool = ptr_to(create_pool(sizeof(AnimationName), 16, 0, 0, 0));
    create(&l.names, original::kKeyLess, 0);
    ++l.users;
    l.name = 0;
    return i + 1;
}
void close_library(uint32_t number) {
    if (!number) return;
    AnimationLibrary& l = libraries()[number - 1];
    if (--l.users) return;
    while (l.names.count) {
        auto* const n = static_cast<AnimationName*>(l.names.root.get());
        if (Animation* const a = n->animation.get(); a && !--a->users) destroy(a);
        erase(&l.names, n);
    }
    create(&l.names, original::kKeyLess, 0);
    destroy(l.pool.get());
    if (auto& unknown = ref<uint32_t>(original::kUnknownLibrary); unknown == number) unknown = 0;
    l.pool = {};
}
void close_libraries() { for (uint32_t i = 0; i < 32; ++i) if (libraries()[i].pool) close_library(i + 1); }
int end_players() {
    close_libraries();
    remove_all_animations();
    const auto end = [](addr at) { if (Pool* const p = ptr<Pool>(ref<addr>(at))) destroy(p); }; // the pointers stay
    end(original::kEventListenerPool);
    create(&ref<Tree>(original::kEventListeners), original::kKeyLess, 0);
    end(original::kChannelListenerPool);
    create(&ref<Tree>(original::kChannelListeners), original::kKeyLess, 0);
    ref<addr>(original::kEventHandler) = 0;
    for (const addr at : {original::kLayerPool, original::kRequestPool, original::kOverlayPool, original::kAnimatedPool}) destroy(ptr<Pool>(ref<addr>(at)));
    return 1;
}
} // namespace xmn::zge
