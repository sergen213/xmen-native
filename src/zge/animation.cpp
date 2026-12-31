#include "zge/animation.h"
#include "zge/math.h"
#include "zge/original.h"
#include "zge/text.h"
#include <algorithm>
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
constexpr float kTick = 1.0f / 128;                     // of the time of a key
const float kOne = 1;

float square_root_of(float v) { return float(square_root(__builtin_fabsf(v))); }
// The fourth number of a rotation, which files leave out.
float fourth(float squares) { return squares > 1.0f ? 0.0f : square_root_of(float(x87(kOne) - squares)); }
Quaternion scaled(const Quaternion& q, float squares) { // to the length 1
    const float factor = 1.0f / square_root_of(squares);
    return {q.x * factor, q.y * factor, q.z * factor, q.w * factor};
}
Quaternion unpacked(const PackedKey& k) {
    const auto bits = int32_t(k.value);
    const float x = float(bits << 22 >> 22) * (1.0f / 512), y = float(bits << 11 >> 21) * (1.0f / 1024), z = float(bits >> 21) * (1.0f / 1024);
    return {x, y, z, fourth(z * z + y * y + x * x)};
}
Quaternion unpacked(const Key& k) {
    constexpr float kUnit = 1.0f / 32768;
    const float x = float(k.value[0]) * kUnit, y = float(k.value[1]) * kUnit, z = float(k.value[2]) * kUnit;
    return {x, y, z, fourth(z * z + y * y + x * x)};
}
constexpr float kFine = 1.0f / 1024;
Vector unpacked_vector(const Key& k) { return {float(k.value[0]) * kFine, float(k.value[1]) * kFine, float(k.value[2]) * kFine, 0}; }

float time_of(const Key& k) { return float(k.time) * kTick; }
float time_of(const ExactKey& k) { return k.time; }
// The first key behind `time`, or the last key. Starts where the last search ended, so it rarely moves.
template <class K, class T, class Of> uint32_t search(const K* keys, uint32_t count, uint32_t i, T time, Of of) {
    while (i > 0 && of(keys[i]) > time) --i;
    while (i < count && !(of(keys[i]) > time)) ++i;
    return i == count ? i - 1 : i;
}
template <class K> uint32_t search(const K* keys, uint32_t count, uint32_t i, float time) { return search(keys, count, i, time, [](const K& k) { return time_of(k); }); }

// All three numbers of a vector; the fourth one is not touched.
void put(Vector* to, const Vector& v) { to->x = v.x; to->y = v.y; to->z = v.z; }
Vector towards(const Vector& a, const Vector& b, float f) { return {(b.x - a.x) * f + a.x, (b.y - a.y) * f + a.y, (b.z - a.z) * f + a.z, 0}; }
Vector times(const Vector& v, float f) { return {v.x * f, v.y * f, v.z * f, 0}; }
Vector sum(const Vector& a, const Vector& b) { return {a.x + b.x, a.y + b.y, a.z + b.z, 0}; }
Quaternion blend(const Quaternion& a, float fa, const Quaternion& b, float fb) { return {a.x * fa + b.x * fb, a.y * fa + b.y * fb, a.z * fa + b.z * fb, a.w * fa + b.w * fb}; }
} // namespace

// ---- values at a time ---------------------------------------------------------------------------------------------------
namespace {
uint32_t sample_packed(Quaternion* to, const RotationTrack* track, uint32_t from, int16_t time) {
    const auto* const keys = static_cast<const PackedKey*>(track->keys.get());
    const uint32_t i = search(keys, track->count, from, time, [](const PackedKey& k) { return k.time; });
    const Quaternion next = unpacked(keys[i]);
    if (!i) { *to = next; return i; }
    const Quaternion last = unpacked(keys[i - 1]);
    const int16_t t0 = keys[i - 1].time, t1 = keys[i].time;
    if (t0 == t1) { *to = last; return i; }
    const float f = float(std::min(time, t1) - t0) / float(t1 - t0);
    const float along = next.w * last.w + last.z * next.z + last.y * next.y + last.x * next.x;
    const Quaternion q = blend(last, 1.0f - f, next, 0.0f > along ? 0.0f - f : f);
    *to = scaled(q, q.x * q.x + q.w * q.w + q.z * q.z + q.y * q.y);
    return i;
}
} // namespace
uint32_t sample(Quaternion* to, RotationCache* cache, const RotationTrack* track, uint32_t from, int16_t time) {
    if (!track || !track->count) return 0;
    const uint32_t count = track->count, start = from;
    from = std::min(from, count - 1);
    if (!track->wide) return sample_packed(to, track, from, time);
    const auto* const keys = static_cast<const Key*>(track->keys.get());
    if (cache && cache->used && time >= cache->from_time && time <= cache->to_time) {
        if (cache->from_time == cache->to_time) { *to = cache->to; return from; }
        const float f = float(time - cache->from_time) / cache->span;
        const Quaternion q = blend(cache->from, 1.0f - f, cache->to, f);
        *to = scaled(q, q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
        return from;
    }
    const uint32_t i = search(keys, count, from, time, [](const Key& k) { return k.time; });
    const int16_t t1 = keys[i].time;
    Quaternion next = unpacked(keys[i]);
    if (time > t1 || (!i && count > 2)) { *to = next; return i; } // behind the last key or in front of the first one
    Quaternion last;
    int16_t t0;
    if (cache && cache->used && i == start + 1) { last = cache->to; t0 = cache->to_time; }
    else { last = unpacked(keys[int32_t(i) - 1]); t0 = keys[int32_t(i) - 1].time; } // with one or two keys the original reads in front of the first one
    if (t0 == t1) { *to = next; return i; }
    const float along = last.w * next.w + last.z * next.z + last.y * next.y + last.x * next.x;
    if (0.0f > along) next = {0.0f - next.x, 0.0f - next.y, 0.0f - next.z, 0.0f - next.w};
    const float span = float(t1 - t0), f = float(time - t0) / span;
    const Quaternion q = blend(last, 1.0f - f, next, f);
    *to = scaled(q, q.w * q.w + q.z * q.z + q.y * q.y + q.x * q.x);
    if (cache) *cache = {last, next, 1, t0, t1, span};
    return i;
}
namespace {
template <class K> uint32_t sample_between(Vector* to, const K* keys, uint32_t count, uint32_t i, float time, Vector (*value)(const K&)) {
    i = search(keys, count, i, time);
    const Vector next = value(keys[i]);
    if (!i) { put(to, next); return i; }
    const Vector last = value(keys[i - 1]);
    const float t0 = time_of(keys[i - 1]), t1 = time_of(keys[i]), span = t1 - t0;
    put(to, towards(last, next, span == 0 ? 0.0f : ((time > t1 ? t1 : time) - t0) / span));
    return i;
}
} // namespace
uint32_t sample(Vector* to, const PositionTrack* track, uint32_t from, float time) {
    if (!track || !track->count) return 0;
    from = std::min(from, track->count - 1);
    if (track->packed) return sample_between(to, static_cast<const Key*>(track->keys.get()), track->count, from, time, &unpacked_vector);
    return sample_between<ExactKey>(to, static_cast<const ExactKey*>(track->keys.get()), track->count, from, time, [](const ExactKey& k) { return Vector{k.value[0], k.value[1], k.value[2], 0}; });
}
int sample(float* to, const ChannelTrack* track, uint32_t, float time) {
    const Key* const keys = track->keys.get();
    if (time_of(keys[0]) > time) return 0;
    const bool vector = track->kind == ChannelTrack::kVector;
    const uint32_t last = track->count - 1;
    uint32_t i = 0;
    while (i < last && !(time_of(keys[i]) > time)) ++i;
    if (i == last) {
        const float rest = float(x87(keys[i].time) * kTick - time);
        const bool there = 1e-5f > __builtin_fabsf(rest);
        if (there || time > time_of(keys[i])) {
            for (int n = 0; n < (vector ? 3 : 1); ++n) to[n] = float(keys[i].value[n]) * kFine;
            return there;
        }
    }
    const Key &a = keys[int32_t(i) - 1], &b = keys[i];
    const float f = (time - time_of(a)) / (float(b.time - a.time) * kTick);
    const auto value = [&](int n) { const float v = float(a.value[n]) * kFine; return (float(b.value[n]) * kFine - v) * f + v; };
    to[0] = value(0);
    to[1] = vector ? value(1) : f * 0.0f;
    to[2] = vector ? value(2) : f * 0.0f;
    return 1;
}
float duration(Animation* a) {
    if (a->duration > 0) return a->duration;
    if (const PositionTrack* const t = a->positions.get()) a->duration = t->packed ? time_of(static_cast<const Key*>(t->keys.get())[t->count - 1]) : static_cast<const ExactKey*>(t->keys.get())[t->count - 1].time;
    else if (const RotationTrack* const r = a->rotations.get()) a->duration = float(static_cast<const Key*>(r->keys.get())[r->count - 1].time) * kTick;
    else return 0;
    return a->duration;
}
void find_tracks(const Animation* a, BoneTracks* to, uint32_t bone) {
    const auto search_bone = [bone](auto track) { // in order
        while (track && track->bone < bone) track = track->next;
        return track && track->bone == bone ? track : decltype(track){};
    };
    to->rotation = {};
    to->position = {};
    to->scale = {};
    if ((to->rotation = search_bone(a->rotations))) to->rotation_key = 0;
    if ((to->position = search_bone(a->positions))) to->position_key = 0;
    if ((to->scale = search_bone(a->scales))) to->scale_key = 0;
}
int sample_turn(BoneTracks* t, float time, Quaternion* to) {
    if (!t->rotation) return 0;
    t->rotation_key = sample(to, nullptr, t->rotation.get(), t->rotation_key, int16_t(int32_t(time * 128.0f)));
    return 1;
}
int sample_place(BoneTracks* t, float time, Vector* to) {
    if (!t->position) return 0;
    t->position_key = sample(to, t->position.get(), t->position_key, time);
    return 1;
}

// ---- poses -----------------------------------------------------------------------------------------------------------------
uint32_t bone_count(SceneObject* o) { return o->type && o->type->bone_count ? o->type->bone_count(o) : 0; }
namespace {
const ModelPart* part_of(const SceneObject* o, uint32_t bone) {
    const auto* const model = static_cast<const ModelInstance*>(o->target.get());
    const ModelPart* const parts = model->parts.get();
    for (uint32_t i = 0; i < model->count; ++i) if (parts[i].bone == bone) return &parts[i];
    return nullptr;
}
bool is_model(const SceneObject* o) { return o->kind() == SceneObject::Model; }
void delete_steps(SceneObject* o, Pose* p) {
    for (PoseStep* s = p->steps.get(); s;) {
        PoseStep* const next = s->next.get();
        s->release(o, s);
        s = next;
    }
}
} // namespace
void delete_playing(Pose* pose, Playing* p, Playing* newer) {
    while (PlayingTrack* const t = p->tracks.get()) {
        p->tracks = t->next;
        give_back(ptr<Pool>(ref<addr>(original::kTrackPool)), t);
    }
    (newer ? newer->next : pose->playing) = p->next;
    give_back(ptr<Pool>(ref<addr>(original::kPlayingPool)), p);
}
Pose* create_pose(SceneObject* o) {
    const uint32_t count = bone_count(o), bytes = count * sizeof(BonePose) + sizeof(Pose);
    auto* const pose = static_cast<Pose*>(engine_heap().allocate(16, bytes));
    std::memset(static_cast<void*>(pose), 0, bytes);
    auto* const names = count <= 8 ? ptr<uint32_t>(original::kBoneNames) : static_cast<uint32_t*>(engine_heap().allocate_high(16, count * 4));
    if (o->type && o->type->bone_names) o->type->bone_names(o, names);
    pose->bone_count = count;
    pose->bones = ptr_to(reinterpret_cast<BonePose*>(pose + 1));
    pose->name = Pose::kMain;
    pose->weight = 1;
    std::sort(names, names + count);
    for (uint32_t i = 0; i < count; ++i) {
        BonePose& b = pose->bones.get()[i];
        b.owner = ptr_to(o);
        b.bone = names[i];
        b.weight = 1;
        b.turn = {0, 0, 0, 1};
        b.scale = {1, 1, 1, b.scale.w};
        if (!is_model(o)) continue;
        // Not for bones whose names are in the middle of equal ones.
        if ((i + 1 == count || names[i] == names[i + 1]) && (!i || names[i] == names[i - 1])) continue;
        put(&b.place, part_of(o, b.bone)->place);
    }
    if (count > 8) engine_heap().release(names);
    return pose;
}
Pose* add_pose(SceneObject* o, uint32_t name) {
    Pose* const pose = create_pose(o);
    Ptr<Pose>* end = &o->poses;
    while (*end) end = &end->get()->next;
    *end = ptr_to(pose);
    pose->name = name;
    pose->mode = Pose::Mixed;
    return pose;
}
Pose* restart_poses(SceneObject* o) {
    while (Pose* const p = o->poses.get()) {
        o->poses = p->next;
        delete_steps(o, p);
        engine_heap().release(p);
    }
    Pose* const pose = create_pose(o);
    o->poses = ptr_to(pose);
    if (o->type && o->type->posed) o->type->posed(o, pose);
    return pose;
}
void delete_poses(SceneObject* o) {
    Pose* p = o->poses.get();
    if (!p) return;
    while (p) {
        while (p->playing) delete_playing(p, p->playing.get(), nullptr);
        Pose* const next = p->next.get();
        delete_steps(o, p);
        engine_heap().release(p);
        p = next;
    }
    o->poses = {};
}
void mark_changed(SceneObject* o) {
    Pose* const main = o->poses.get();
    mark_moved(o);
    main->changed |= 7;
}
void reset(SceneObject* o, Pose* pose) {
    pose->changed &= ~7;
    for (uint32_t i = 0; i < pose->bone_count; ++i) {
        BonePose& b = pose->bones.get()[i];
        b.set |= 0xfffb;                                // all but Scaled
        b.scale = {1, 1, 1, 0};
        if (is_model(o)) put(&b.place, part_of(o, b.bone)->place);
        else b.place = {0, 0, 0, 0};
        b.turn = {0, 0, 0, 1};
    }
    mark_changed(o);
}
Pose* find_pose(SceneObject* o, uint32_t name) {
    Pose* p = o->poses.get();
    while (p && p->name != name) p = p->next.get();
    return p;
}
BonePose* find_bone(Pose* pose, uint32_t name) {
    BonePose* const bones = pose->bones.get();
    for (uint32_t i = 0; i < pose->bone_count; ++i) if (bones[i].bone == name) return &bones[i];
    return nullptr;
}
void set_turn(BonePose* b, const Quaternion* q) {
    b->turn = *q;
    b->set |= BonePose::Turned;
    if (b->owner) mark_changed(b->owner.get());
}
void set_place(BonePose* b, const Vector* v) {
    put(&b->place, *v);
    b->set |= BonePose::Placed;
    if (b->owner) mark_changed(b->owner.get());
}
void set_scale(BonePose* b, const Vector* v) {
    b->scale.x = v->x, b->scale.y = v->y, b->scale.z = v->z;
    b->set |= BonePose::Scaled;
    if (b->owner) mark_changed(b->owner.get());
}
BonePose* find_bone(SceneObject* o, uint32_t name) {
    const Pose& pose = *o->poses;
    for (uint32_t i = 0; i < pose.bone_count; ++i) if (pose.bones.get()[i].bone == name) return pose.bones.get() + i;
    return nullptr;
}
void set_bone_weight(SceneObject* o, uint32_t name, uint32_t bone, float weight) {
    Pose* const pose = find_pose(o, name);
    if (BonePose* const b = pose ? find_bone(pose, bone) : nullptr) b->weight = weight;
}
void set_mode(SceneObject* o, uint32_t name, uint16_t mode) { if (Pose* const pose = find_pose(o, name)) pose->mode = mode; }
uint32_t bone_name(SceneObject* o, uint32_t index) {
    const Pose* const pose = o->poses.get();
    return pose && pose->bone_count > index && pose->bones ? pose->bones.get()[index].bone : 0;
}

// ---- running animations ----------------------------------------------------------------------------------------------------------
namespace {
void* take_zeroed(addr pool, uint32_t bytes, uint32_t per_chunk) {
    auto& p = ref<Ptr<Pool>>(pool);
    if (!p) p = ptr_to(create_pool(bytes, per_chunk, 0, 0, 0));
    void* const e = take(p.get());
    std::memset(e, 0, bytes);
    return e;
}
} // namespace
PlayingTrack* new_track() { return static_cast<PlayingTrack*>(take_zeroed(original::kTrackPool, sizeof(PlayingTrack), 0x180)); }
Playing* new_playing(Pose* pose) {
    auto* const p = static_cast<Playing*>(take_zeroed(original::kPlayingPool, sizeof(Playing), 10));
    p->next = pose->playing;
    pose->playing = ptr_to(p);
    return p;
}
namespace {
uint32_t next_run() {
    auto& last = ref<uint32_t>(original::kLastRun);
    if (++last == ref<uint32_t>(original::kNoRun)) ++last;
    return last;
}
void set_events(SceneObject* o, Pose* pose, const Animation* a, float start) {
    Ptr<AnimationEvent> e = a->events;                  // those of this kind of object
    while (e && e->set && e->set != (o->type && o->type->name ? o->type->name(o) : 0)) e = e->next;
    pose->next_event = pose->first_event = e;
    pose->start = start;
    pose->started = 1;
}
float last_time(const RotationTrack& t) { return float(static_cast<const Key*>(t.keys.get())[t.count - 1].time) * kTick; } // the time is at the same place in both kinds
float last_time(const PositionTrack& t) { return t.packed ? time_of(static_cast<const Key*>(t.keys.get())[t.count - 1]) : static_cast<const ExactKey*>(t.keys.get())[t.count - 1].time; }
float last_time(const ScaleTrack& t) { return time_of(t.keys.get()[t.count - 1]); }
float last_time(const ChannelTrack& t) { return time_of(t.keys.get()[t.count - 1]); }

// One PlayingTrack for every bone that the animation moves. 0 if there is none.
Playing* add_playing(Pose* pose, const Animation* a, float start) {
    Playing* p = nullptr;
    Ptr<RotationTrack> rotation = a->rotations;
    Ptr<PositionTrack> position = a->positions;
    Ptr<ScaleTrack> scale = a->scales;
    Ptr<ChannelTrack> channel = a->channels;
    for (uint32_t i = 0; i < pose->bone_count; ++i) {
        const uint32_t bone = pose->bones.get()[i].bone;
        PlayingTrack* track = nullptr;
        const auto use = [&](const auto& found) -> PlayingTrack& { // the first track found decides about the end
            if (!track) {
                if (!p) {
                    p = new_playing(pose);
                    p->start = start;
                    p->end = last_time(*found) + start;
                }
                track = new_track();
                track->next = p->tracks;
                p->tracks = ptr_to(track);
            }
            return *track;
        };
        const auto find_in = [bone](auto& list) { while (list && list->bone < bone) list = list->next; return list && list->bone == bone; };
        if (find_in(rotation)) { use(rotation).bone = i; track->rotation = rotation; }
        if (find_in(position)) { use(position).bone = i; track->position = position; }
        if (find_in(scale)) { use(scale).bone = i; track->scale = scale; }
        if (channel && channel->bone != bone) channel = {}; // only the channels of the first bones count
        if (channel) use(channel).channel = channel;
    }
    if (p) {
        p->remove_at = p->out_from = p->end + 10000.0f;
        p->out_to = p->remove_at + 1.0f;
        p->weight = 1;
        p->blend_from = p->start;
        p->id = ref<uint32_t>(original::kLastRun);
    }
    return p;
}
} // namespace
uint32_t play(SceneObject* o, Pose* pose, Animation* a, float start) {
    const uint32_t id = next_run();
    if (!a) return id;
    ref<uint32_t>(original::kLastRun) = id & 0x7ffffff;
    set_events(o, pose, a, start);
    while (pose->playing) delete_playing(pose, pose->playing.get(), nullptr);
    if (Playing* const p = add_playing(pose, a, start)) p->blend_to = start - 1000.0f;
    return ref<uint32_t>(original::kLastRun);
}
uint32_t play_blended(SceneObject* o, Animation* a, Pose* pose, float start, float blend) {
    const float half = float(x87(duration(a)) * 0.5f);
    const uint32_t id = next_run();
    if (!a) return id;
    ref<uint32_t>(original::kLastRun) = id & 0x7ffffff;
    if (blend > half) blend = half;
    set_events(o, pose, a, start);
    if (Playing* const p = add_playing(pose, a, start)) {
        const float there = start + blend;
        p->blend_to = there;
        if (p->next) p->blend_from = start;
        for (Playing* old = p->next.get(); old; old = old->next.get()) {
            if (old->remove_at > there) old->remove_at = there;
            if (old->blend_to > old->remove_at) old->remove_at = old->blend_to;
        }
    }
    return ref<uint32_t>(original::kLastRun) & 0x7ffffff;
}
void stop_all(Pose* pose) {
    if (!pose) return;
    while (pose->playing) delete_playing(pose, pose->playing.get(), nullptr);
    pose->next_event = pose->first_event = {};
}
void set_listener(uint32_t id, AnimationListener* listener, Pose* pose) {
    if (id == ref<uint32_t>(original::kNoRun)) ref<Ptr<AnimationListener>>(original::kLooseListener) = ptr_to(listener);
    for (Playing* p = pose->playing.get(); p; p = p->next.get()) if (p->id == id) p->listener = ptr_to(listener);
}
void shift_times(SceneObject*, Pose* pose, uint32_t id, float back) {
    for (Playing* p = pose->playing.get(); p; p = p->next.get()) if (p->id == id) { p->start -= back; p->end -= back; }
}
float newest_duration(const Pose* pose) {
    float newest = -100, length = 0;
    for (const Playing* p = pose ? pose->playing.get() : nullptr; p; p = p->next.get()) if (p->start > newest) { length = p->end - p->start; newest = p->start; }
    return length;
}
namespace {
constexpr uint32_t kStepDepth = 0xcc;                   // of the calls in step(), see port::call_at_depth
// Runs the events up to `time`. False if one of them started another animation.
bool run_events(SceneObject* o, Pose* pose, float time) {
    const auto when = [pose](const AnimationEvent& e) { return float(e.time) * kTick + pose->start; };
    while (AnimationEvent* e = pose->next_event.get()) {
        const float t = when(*e);
        if (t > time) {                                 // the time went back
            while (AnimationEvent* const before = e->previous.get()) {
                if (before->set != e->set || !(when(*before) > time)) break;
                pose->next_event = ptr_to(before);
                e = before;
            }
            break;
        }
        if (const Callback<void(SceneObject*, Pose*, float, AnimationEvent*)> handler{ref<addr>(original::kEventHandler)}) handler.at_depth(kStepDepth, o, pose, t, e);
        if (pose->started) return false;
        const Ptr<AnimationEvent> next = pose->next_event->next;
        pose->next_event = next;
        if (next && next->previous->set != next->set) pose->next_event = {};
    }
    return true;
}
float weight_at(const Playing& p, float time) {
    if (time > p.blend_to) return 1;
    if (p.blend_from > time) return 0;
    if (p.blend_from >= p.blend_to) return 1;
    return (time - p.blend_from) / (p.blend_to - p.blend_from);
}
struct Mixed {                                          // the sum of all running animations, one entry for each bone
    Vector *place, *scale;
    Quaternion* turn;
    uint8_t *set, *fresh;                               // fresh: what the current animation has set
    Mixed() : place(ptr<Vector>(ref<addr>(original::kMixedPlaces))), scale(ptr<Vector>(ref<addr>(original::kMixedScales))), turn(ptr<Quaternion>(ref<addr>(original::kMixedTurns))),
              set(ptr<uint8_t>(ref<addr>(original::kMixedSet))), fresh(ptr<uint8_t>(ref<addr>(original::kNewSet))) {}
    void add(uint32_t i, const BonePose& b, float weight) const {
        if (fresh[i] & BonePose::Turned) {
            Quaternion& t = turn[i];
            if (!(set[i] & BonePose::Turned) || weight == 1.0f) t = b.turn;
            else if (weight != 0.0f) {
                const float along = t.z * b.turn.z + b.turn.x * t.x + b.turn.y * t.y + t.w * b.turn.w;
                const Quaternion q = blend(b.turn, 0.0f > along ? 0.0f - weight : weight, t, 1.0f - weight);
                t = scaled(q, q.z * q.z + q.w * q.w + q.x * q.x + q.y * q.y);
            }
        }
        if (fresh[i] & BonePose::Placed) put(&place[i], set[i] & BonePose::Placed ? towards(place[i], b.place, weight) : b.place);
        if (fresh[i] & BonePose::Scaled) put(&scale[i], set[i] & BonePose::Scaled ? towards(scale[i], b.scale, weight) : b.scale);
        set[i] |= fresh[i];
    }
};
} // namespace
void step(SceneObject* o, Pose* pose, float time, StepDone done) {
    BonePose* const bones = pose->bones.get();
    pose->started = 0;
    if (!run_events(o, pose, time)) return;

    pose->changed &= ~7;
    Playing* running[30];                               // as many as the original has room for
    int count = 0;
    Playing* newer = nullptr;
    for (Playing* p = pose->playing.get(); p;) {
        if (time > p->remove_at) {
            if (done) done.at_depth(kStepDepth, o, pose, p->id, -1.0f);
            delete_playing(pose, p, newer);
        } else {
            running[count++] = p;
            newer = p;
        }
        p = (newer ? newer->next : pose->playing).get();
    }
    for (int i = 0; i < count; ++i) {
        Playing& p = *running[i];
        if (count == 1) { p.weight = 1; continue; }
        p.weight = weight_at(p, time);
        if (i > 1) p.weight = (1.0f - running[i - 1]->weight) * p.weight;
    }
    const Mixed mixed;
    const auto bone_count = int32_t(pose->bone_count);
    if (count > 1) for (int32_t i = 0; i < bone_count; ++i) mixed.set[i] = 0;
    uint32_t all = 0;
    for (int n = count - 1; n >= 0; --n) {              // the oldest first
        if (count > 1) for (int32_t i = 0; i < bone_count; ++i) mixed.fresh[i] = 0;
        Playing& p = *running[n];
        const float t = time - p.start;
        const auto ticks = int16_t(int32_t(t * 128.0f));
        for (PlayingTrack* track = p.tracks.get(); track; track = track->next.get()) {
            BonePose& b = bones[track->bone];
            uint32_t set = 0;
            if (track->rotation) { track->rotation_key = sample(&b.turn, &track->cache, track->rotation.get(), track->rotation_key, ticks); set |= BonePose::Turned; }
            if (track->position) { track->position_key = sample(&b.place, track->position.get(), track->position_key, t); set |= BonePose::Placed; }
            if (const ScaleTrack* const s = track->scale.get()) { // without values between the keys
                track->scale_key = search(s->keys.get(), s->count, track->scale_key, t);
                put(&b.scale, unpacked_vector(s->keys.get()[track->scale_key]));
                set |= BonePose::Scaled;
            }
            b.set |= set;
            mixed.fresh[track->bone] |= uint8_t(set);
            all |= set;
            const Callback<void(SceneObject*, Pose*, PlayingTrack*, ChannelTrack*, float)> handler{ref<addr>(original::kChannelHandler)};
            if (!handler) continue;
            for (ChannelTrack* c = track->channel.get(); c; c = c->next.get())
                if (time >= time_of(c->keys.get()[0]) + p.start && last_time(*c) + p.start > time && c->bone == bones[0].bone) handler.at_depth(kStepDepth + 4, o, pose, track, c, t);
        }
        if (done) done.at_depth(kStepDepth, o, pose, p.id, time);
        if (count > 1) {
            const float weight = weight_at(p, time);
            for (int32_t i = 0; i < int32_t(pose->bone_count); ++i) mixed.add(uint32_t(i), bones[i], weight);
        }
    }
    if (count > 1) {
        for (int32_t i = 0; i < int32_t(pose->bone_count); ++i) {
            if (mixed.set[i] & BonePose::Turned) bones[i].turn = mixed.turn[i];
            if (mixed.set[i] & BonePose::Placed) put(&bones[i].place, mixed.place[i]);
            if (mixed.set[i] & BonePose::Scaled) put(&bones[i].scale, mixed.scale[i]);
        }
    }
    pose->changed |= uint16_t(all);
    if (!pose->changed) return;
    mark_moved(o);
}

// ---- several poses of one object ------------------------------------------------------------------------------------------------------
void mix(SceneObject*, Pose* to, const Pose* with, const Pose* from) {
    if (from->mode == Pose::Added) return;
    for (uint32_t i = 0; i < to->bone_count; ++i) {
        const BonePose &a = with->bones.get()[i], &b = from->bones.get()[i];
        BonePose& r = to->bones.get()[i];
        if (!b.set) continue;
        const float weight = b.weight * from->weight;
        if (b.set & BonePose::Placed) put(&r.place, a.set & BonePose::Placed ? towards(a.place, b.place, weight) : b.place);
        if (b.set & BonePose::Turned) {
            if (!(a.set & BonePose::Turned)) r.turn = b.turn;
            else {
                const float along = a.turn.w * b.turn.w + a.turn.x * b.turn.x + a.turn.z * b.turn.z + a.turn.y * b.turn.y;
                const Quaternion q = blend(a.turn, 1.0f - weight, b.turn, 0.0f > along ? 0.0f - weight : weight);
                r.turn = scaled(q, q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
            }
        }
        if (b.set & BonePose::Scaled) put(&r.scale, a.set & BonePose::Scaled ? towards(a.scale, b.scale, weight) : b.scale);
    }
}
void add_to(Pose* to, const Pose* with, const Pose* from) {
    if (from->mode != Pose::Added) return;
    for (uint32_t i = 0; i < to->bone_count; ++i) {
        const BonePose &a = with->bones.get()[i], &b = from->bones.get()[i];
        BonePose& r = to->bones.get()[i];
        if (!b.set) continue;
        const float weight = b.weight * from->weight;
        if (b.set & BonePose::Placed) {
            port::Temporary<Vector> moved;
            *moved = times(b.place, weight);
            if (a.set & BonePose::Turned) rotate(&*moved, a.turn, *moved);
            put(&r.place, a.set & BonePose::Placed ? sum(a.place, *moved) : *moved);
        }
        if (b.set & BonePose::Turned) {
            const auto& none = ref<Quaternion>(original::kIdentity);
            const float along = b.turn.y * none.y + b.turn.z * none.z + none.w * b.turn.w + none.x * b.turn.x;
            const auto squares = [](const Quaternion& q) { return q.w * q.w + q.z * q.z + q.y * q.y + q.x * q.x; };
            Quaternion q = blend(none, 1.0f - weight, b.turn, 0.0f > along ? 0.0f - weight : weight);
            q = scaled(q, squares(q));
            q = scaled(q, squares(q));                  // twice, as the original
            r.turn = a.set & BonePose::Turned ? multiply(a.turn, q) : q;
        }
        if (b.set & BonePose::Scaled) { // the original asks for the place here
            const Vector more = times(b.scale, weight);
            put(&r.scale, a.set & BonePose::Placed ? sum(a.scale, more) : more);
        }
    }
}
void mix_poses(SceneObject* o) {
    Pose* const main = o->poses.get();
    if (main->mode == Pose::BySteps) {
        for (PoseStep* s = main->steps.get(); s; s = s->next.get()) s->run(o, s);
        return;
    }
    for (Pose* p = main->next.get(); p; p = p->next.get()) mix(o, main, main, p);
    for (Pose* p = main->next.get(); p; p = p->next.get()) add_to(main, main, p);
}
void run(SceneObject* o, PoseStep* s) {
    s->first->weight = 1.0f - s->weight;
    s->second->weight = s->weight;
    mix(o, s->to.get(), s->first.get(), s->second.get());
}
void release_step(SceneObject*, PoseStep* s) { engine_heap().release(s); }
PoseStep* add_step(SceneObject* o, uint32_t unknown, Pose* to, Pose* first, Pose* second, float weight) {
    Pose* const main = find_pose(o, Pose::kMain);
    auto* const s = static_cast<PoseStep*>(engine_heap().allocate(16, sizeof(PoseStep)));
    *s = {unknown, ptr_to(first), ptr_to(second), ptr_to(to), main->steps, {original::kRunStep}, {original::kReleaseStep}, weight};
    main->steps = ptr_to(s);
    main->mode = Pose::BySteps;
    return s;
}

// ---- events ----------------------------------------------------------------------------------------------------------------------------
uint32_t event_set(const AnimationEvent* e) { return e->set; }
uint32_t event_name(const AnimationEvent* e) { return e->kind->name; }
namespace {
EventField* find_field(const AnimationEvent* e, uint32_t name) {
    EventField* f = e->kind->fields.get();
    while (f && f->name != name) f = f->next.get();
    return f;
}
} // namespace
void* event_field(const AnimationEvent* e, uint32_t name, EventField** to) {
    EventField* const f = find_field(e, name);
    if (to) *reinterpret_cast<Ptr<EventField>*>(to) = ptr_to(f);
    return f ? e->data.get() + f->offset : nullptr;
}
uint32_t event_number(const AnimationEvent* e, uint32_t name) {
    const EventField* const f = find_field(e, name);
    return f ? *reinterpret_cast<const uint32_t*>(e->data.get() + f->offset) : 0;
}
void toggle_event_handler(uint32_t handler) {
    auto& current = ref<uint32_t>(original::kEventHandler);
    current = current ? 0 : handler;
}

// ---- memory -------------------------------------------------------------------------------------------------------------------------------
void add(LoadHook* h) {
    auto& ring = ref<Link>(original::kLoadHooks);
    h->link = {ring.next, ptr_to(&ring)};
    ring.next->previous = ptr_to(&h->link);
    ring.next = ptr_to(&h->link);
}
void remove(LoadHook* h) {
    Link& l = h->link;
    if (!l.next || !l.previous || l.next.get() == &l || l.previous.get() == &l) return;
    l.next->previous = l.previous;
    l.previous->next = l.next;
    l = {};
}
void tell_hooks(Animation* a) {
    const auto* const ring = ptr<Link>(original::kLoadHooks);
    for (const Link* l = ring->next.get(); l != ring; l = l->next.get()) {
        const auto* const h = reinterpret_cast<const LoadHook*>(reinterpret_cast<const char*>(l) - offsetof(LoadHook, link));
        h->loaded(a, h->context.get());
    }
}
void destroy(Animation* a) {
    const auto pool = [](addr at) { return ptr<Pool>(ref<addr>(at)); };
    for (AnimationEvent* e = a->events.get(); e;) {
        AnimationEvent* const next = e->next.get();
        if (e->kind->bytes) engine_heap().release(e->data.get());
        give_back(pool(original::kEventPool), e);
        e = next;
    }
    for (EventKind* k = a->event_kinds.get(); k;) {
        EventKind* const next = k->next.get();
        for (EventField* f = k->fields.get(); f;) {
            EventField* const following = f->next.get();
            give_back(pool(original::kEventFieldPool), f);
            f = following;
        }
        give_back(pool(original::kEventKindPool), k);
        k = next;
    }
    engine_heap().release(a);
}
void end_loading() {
    for (const addr at : original::kLoaderPools) {
        auto& pool = ref<Ptr<Pool>>(at);
        if (pool) destroy(pool.get());
        pool = {};
    }
}
void mirror_pose(const BonePairs* of) {
    const auto turned = [](const Quaternion& q) {
        Matrix m;                                        // only the rows that set_axes writes are read
        set_axes(&m, q);
        const Angles a = angles_of(m);
        return quaternion_of(Angles{a.x, int16_t(-a.y), int16_t(-a.z)});
    };
    const auto placed = [](const Vector& p) { return Vector{0.0f - p.x, p.y, p.z, 0}; };
    for (uint32_t i = 0; i < of->count; ++i) {
        Pose* const pose = of->model->poses.get();
        BonePose* const a = find_bone(pose, of->pairs.get()[i][0]);
        BonePose* const b = find_bone(pose, of->pairs.get()[i][1]);
        if (!a || !b) continue;
        if (a->set & b->set & BonePose::Turned) {        // both values are taken before one of them is written
            const Quaternion of_a = turned(a->turn), of_b = turned(b->turn);
            set_turn(b, &of_a);
            set_turn(a, &of_b);
        }
        if (a->set & b->set & BonePose::Placed) {
            const Vector of_a = placed(a->place), of_b = placed(b->place);
            set_place(b, &of_a);
            set_place(a, &of_b);
        }
    }
}

BonePairs* create_bone_pairs(SceneObject* model, const Ptr<const char>* names) {
    uint32_t count = 0;
    while (names[count * 2]) ++count;
    const uint32_t bytes = count * 8 + sizeof(BonePairs);
    auto* const to = static_cast<BonePairs*>(engine_heap().allocate(16, bytes));
    *to = {ptr_to(model), 0, ptr_to(reinterpret_cast<uint32_t(*)[2]>(to + 1)), bytes};
    for (; to->count < count; ++to->count) for (int i = 0; i < 2; ++i) to->pairs.get()[to->count][i] = name_hash(0, names[to->count * 2 + uint32_t(i)].get());
    return to;
}
} // namespace xmn::zge
