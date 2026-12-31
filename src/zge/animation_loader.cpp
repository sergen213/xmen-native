// Animations out of files. While an animation is read, its tracks come from pools; then it is copied into one block, sorted by bone.
#include "zge/animation_player.h"
#include "zge/chunk_file.h"
#include "zge/original.h"
#include "zge/text.h"
#include <algorithm>
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
enum LoaderPool { RotationPool, PositionPool, ScalePool, ChannelPool, AnimationPool };
Animation& loaded() { return *ptr<Animation>(ref<addr>(original::kLoadedAnimation)); }
template <class T> T* take_from(LoaderPool which, uint32_t per_chunk) {
    auto& pool = ref<Ptr<Pool>>(original::kLoaderPools[which]);
    if (!pool) pool = ptr_to(create_pool_high(sizeof(T), per_chunk, 0, 0, 0));
    void* const e = take(pool.get());
    std::memset(e, 0, sizeof(T));
    return static_cast<T*>(e);
}
void give_to(LoaderPool which, void* e) { give_back(ptr<Pool>(ref<addr>(original::kLoaderPools[which])), e); }
template <class T> T* take_kept(addr at, uint32_t per_chunk) { // from pools that stay
    auto& pool = ref<Ptr<Pool>>(at);
    if (!pool) pool = ptr_to(create_pool(sizeof(T), per_chunk, 0, 0, 0));
    void* const e = take(pool.get());
    std::memset(e, 0, sizeof(T));
    return static_cast<T*>(e);
}
template <class T> T* work_memory(uint32_t count) { return static_cast<T*>(count ? engine_heap().allocate_high(16, count * sizeof(T)) : nullptr); }
template <class T> T read_value(ChunkReader* r, T start = {}) { // at the end of a chunk `start` stays
    const port::Temporary<T> v;
    *v = start;
    r->read(&*v);
    return *v;
}
uint32_t read_bone(ChunkReader* r) { const auto index = read_value<uint32_t>(r); return loaded().bones->names.get()[index].hash; }
int16_t whole(float v, float unit) { return int16_t(int32_t(v * unit)); }
constexpr float kTicks = 128, kFine = 1024, kTurns = 32768;
template <class T> T* add_track(Ptr<T>& list, T* track) { track->next = list; list = ptr_to(track); return track; }
} // namespace

int read_animation(ChunkReader* r) {
    ref<uint32_t>(original::kEventSet) = 0;
    load(r);
    return 1;
}
int read_bone_names(ChunkReader* r) {
    auto* const b = static_cast<BoneNames*>(engine_heap().allocate_high(16, sizeof(BoneNames)));
    *b = {0, {}, loaded().bones};
    loaded().bones = ptr_to(b);
    r->read(&loaded().name);
    b->count = (r->level->child_bytes - 4) / sizeof(BoneName);
    if (!b->count) return 1;
    b->names = ptr_to(work_memory<BoneName>(b->count));
    r->read(b->names.get(), r->level->child_bytes - 4);
    for (uint32_t i = 0; i < b->count; ++i) b->names.get()[i].hash = name_hash(0, b->names.get()[i].text);
    return 1;
}
int use_wide_rotations(ChunkReader*) { ref<uint32_t>(original::kWideRotations) = 1; return 1; }
int read_rotations(ChunkReader* r) {
    const bool wide = ref<uint32_t>(original::kWideRotations) == 1;
    RotationTrack* const t = add_track(loaded().rotations, take_from<RotationTrack>(RotationPool, 0x400));
    t->bone = read_bone(r);
    t->wide = wide;
    t->count = (r->level->child_bytes - 4) / 20;
    void* const keys = work_memory<Key>(t->count);
    t->keys = {guest::to_guest(keys)};
    float v = 0;
    const auto next = [&] { return v = read_value(r, v); };
    const auto part = [&](float unit) { next(); return int32_t((0.99999f > v ? v > -0.99999f ? v : -0.99999f : 0.99999f) * unit); };
    for (uint32_t i = 0; i < t->count; ++i) {
        const int16_t time = whole(next(), kTicks);
        if (wide) {
            Key& k = static_cast<Key*>(keys)[i];
            k.time = time;
            for (int16_t& p : k.value) p = int16_t(part(kTurns));
            if (0.0f > next()) for (int16_t& p : k.value) p = int16_t(-p);
        } else {
            PackedKey& k = static_cast<PackedKey*>(keys)[i];
            k.time = time;
            int32_t x = part(512), y = part(1024), z = part(1024);
            if (0.0f > next()) { x = -(x << 22 >> 22); y = -(y << 21 >> 21); z = -(z << 21 >> 21); }
            k.value = (uint32_t(x) & 0x3ff) | (uint32_t(y) & 0x7ff) << 10 | uint32_t(z) << 21;
        }
    }
    return 1;
}
int read_positions(ChunkReader* r) {                    // as Key if all numbers are small enough
    PositionTrack* const t = add_track(loaded().positions, take_from<PositionTrack>(PositionPool, 0x200));
    t->bone = read_bone(r);
    t->count = (r->level->child_bytes - 4) / sizeof(ExactKey);
    auto* const keys = work_memory<ExactKey>(t->count);
    float largest = 0, v = 0;
    for (uint32_t i = 0; i < t->count; ++i) {
        keys[i].time = v = read_value(r, v);
        for (float& p : keys[i].value) {
            p = v = read_value(r, v);
            if (__builtin_fabsf(v) > largest) largest = __builtin_fabsf(v);
        }
    }
    t->packed = 31.9990234f > largest;
    if (t->packed) {
        auto* const packed = reinterpret_cast<Key*>(keys); // in the same memory
        for (uint32_t i = 0; i < t->count; ++i) {
            const ExactKey k = keys[i];
            packed[i] = {whole(k.time, kTicks), {whole(k.value[0], kFine), whole(k.value[1], kFine), whole(k.value[2], kFine)}};
        }
    }
    t->keys = {guest::to_guest(keys)};
    return 1;
}
int read_exact_positions(ChunkReader* r) {
    PositionTrack* const t = add_track(loaded().positions, take_from<PositionTrack>(PositionPool, 0x200));
    t->bone = read_bone(r);
    t->count = (r->level->child_bytes - 4) / sizeof(ExactKey);
    auto* const keys = work_memory<ExactKey>(t->count);
    t->keys = {guest::to_guest(keys)};
    float v = 0;
    for (uint32_t i = 0; i < t->count; ++i) {
        keys[i].time = v = read_value(r, v);
        for (float& p : keys[i].value) p = v = read_value(r, v);
    }
    return 1;
}
namespace {
void read_keys(ChunkReader* r, Key* keys, uint32_t count, int numbers) {
    float v = 0;
    for (uint32_t i = 0; i < count; ++i) {
        keys[i].time = whole(v = read_value(r, v), kTicks);
        for (int n = 0; n < numbers; ++n) keys[i].value[n] = whole(v = read_value(r, v), kFine);
    }
}
} // namespace
int read_scales(ChunkReader* r) {
    ScaleTrack* const t = add_track(loaded().scales, take_from<ScaleTrack>(ScalePool, 0x40));
    t->bone = read_bone(r);
    t->count = (r->level->child_bytes - 4) / sizeof(ExactKey);
    t->keys = ptr_to(work_memory<Key>(t->count));
    read_keys(r, t->keys.get(), t->count, 3);
    return 1;
}
int read_channel(ChunkReader* r) {
    ChannelTrack* const t = add_track(loaded().channels, take_from<ChannelTrack>(ChannelPool, 0x40));
    t->bone = read_bone(r);
    t->name = read_value<uint32_t>(r);
    t->kind = read_value<uint32_t>(r) & 15;
    const bool vector = t->kind == ChannelTrack::kVector;
    t->count = (r->level->child_bytes - 8) / (vector ? 16 : 8);
    t->keys = ptr_to(work_memory<Key>(t->count));
    read_keys(r, t->keys.get(), t->count, vector ? 3 : 1); // the other two numbers are not set
    return 1;
}
int read_event_kinds(ChunkReader* r) {
    uint32_t word = read_value<uint32_t>(r);
    while (word) {
        auto* const k = take_kept<EventKind>(original::kEventKindPool, 0x100);
        k->set = ref<uint32_t>(original::kEventSet);
        k->name = word;
        add_track(loaded().event_kinds, k);
        r->read(&k->bytes);
        word = read_value(r, word);
        while (word) {
            auto* const f = take_kept<EventField>(original::kEventFieldPool, 0x100);
            f->name = word;
            add_track(k->fields, f);
            r->read(&f->unknown_4);
            r->read(&f->offset);
            word = read_value(r, word);
        }
        word = read_value(r, word);
    }
    return 1;
}
int read_event_set(ChunkReader* r) { r->read(&ref<uint32_t>(original::kEventSet)); return 1; }
int read_events(ChunkReader* r) {
    uint32_t word = read_value<uint32_t>(r);
    float time = 0;
    while (word) {
        auto* const e = take_kept<AnimationEvent>(original::kEventPool, 750);
        const uint32_t set = ref<uint32_t>(original::kEventSet);
        EventKind* k = loaded().event_kinds.get();
        while (k && (k->set != set || k->name != word)) k = k->next.get();
        if (!k) return 0;
        e->set = set;
        e->kind = ptr_to(k);
        e->time = whole(time = read_value(r, time), kTicks);
        if (k->bytes) {
            e->data = ptr_to(static_cast<uint8_t*>(engine_heap().allocate(16, k->bytes)));
            r->read(e->data.get(), k->bytes);
        }
        e->next = loaded().events;
        if (e->next) e->next->previous = ptr_to(e);
        loaded().events = ptr_to(e);
        word = read_value(r, word);
    }
    return 1;
}

// ---- the block that stays --------------------------------------------------------------------------------------------------------------
namespace {
uint32_t bytes_of(const RotationTrack& t) { return t.count * sizeof(Key); }
uint32_t bytes_of(const PositionTrack& t) { return t.count * (t.packed ? sizeof(Key) : sizeof(ExactKey)); }
uint32_t bytes_of(const ScaleTrack& t) { return t.count * sizeof(Key); }
uint32_t bytes_of(const ChannelTrack& t) { return t.count * sizeof(Key); }
void* keys_of(const auto& t) { return t.keys.get(); }

template <class T> void sort_by_bone(T* first) {        // the contents move, the places stay
    for (bool moved = first != nullptr; moved;) {
        moved = false;
        for (T* t = first; t; t = t->next.get()) {
            T* const n = t->next.get();
            if (!n || n->bone >= t->bone) continue;
            const Ptr<T> behind = n->next;
            std::swap(*t, *n);
            n->next = behind;
            t->next = ptr_to(n);
            moved = true;
        }
    }
}
} // namespace
// Memory for the length of a level, if the game has set some aside.
void* level_memory(uint32_t bytes) {
    auto& largest = ref<uint32_t>(original::kLargestAnimation);
    largest = std::max(largest, bytes);
    auto& memory = ref<addr>(original::kLevelMemory);
    auto& left = ref<uint32_t>(original::kLevelMemoryLeft);
    if (!memory || bytes > left) return engine_heap().allocate(16, bytes);
    const uint32_t whole = (bytes + 3) & ~3u;
    void* const p = ptr(memory);
    memory += whole;
    left -= whole;
    return p;
}
namespace {
struct Block {                                          // the copy that is being filled
    char* at;
    template <class T> void copy_tracks(const T* from, Ptr<T>& to) {
        Ptr<T>* link = &to;
        for (; from; from = from->next.get()) {
            T* const t = reinterpret_cast<T*>(at);
            at += sizeof(T);
            *t = *from;
            *link = ptr_to(t);
            link = &t->next;
        }
    }
    template <class T> void copy_keys(const T* from, T* to) {
        for (; from; from = from->next.get(), to = to->next.get()) {
            to->keys = {guest::to_guest(at)};
            std::memcpy(at, keys_of(*from), bytes_of(*from));
            at += bytes_of(*from);
        }
    }
};
template <class T> void release_tracks(T* t, LoaderPool pool) {
    while (t) {
        T* const next = t->next.get();
        engine_heap().release(keys_of(*t));
        give_to(pool, t);
        t = next;
    }
}
} // namespace
void release_work_animation(Animation* a) {
    release_tracks(a->positions.get(), PositionPool);
    release_tracks(a->rotations.get(), RotationPool);
    release_tracks(a->scales.get(), ScalePool);
    release_tracks(a->channels.get(), ChannelPool);
    give_to(AnimationPool, a);
}
Animation* new_animation() { return take_from<Animation>(AnimationPool, 0x180); }
Animation* load(ChunkReader* r) {
    auto& wide = ref<uint32_t>(original::kWideRotations);
    const uint32_t was_wide = wide;
    const auto restore = [&] { if (was_wide <= 1) wide = was_wide; };
    if (!enter_chunk(r)) { restore(); return nullptr; }
    Animation* const a = new_animation();
    ref<Ptr<Animation>>(original::kLoadedAnimation) = ptr_to(a);
    read_chunks(r, nullptr);
    leave_chunk(r);
    sort_by_bone(a->rotations.get());
    sort_by_bone(a->positions.get());
    sort_by_bone(a->scales.get());
    sort_by_bone(a->channels.get());
    for (BoneNames* b = a->bones.get(); b;) {
        BoneNames* const next = b->next.get();
        engine_heap().release(b->names.get());
        engine_heap().release(b);
        b = next;
    }
    a->bones = {};

    uint32_t bytes = sizeof(Animation);
    const auto count = [&bytes](const auto* t) { for (; t; t = t->next.get()) bytes += uint32_t(sizeof *t) + bytes_of(*t); };
    count(a->scales.get());
    count(a->channels.get());
    count(a->positions.get());
    count(a->rotations.get());
    auto* const kept = static_cast<Animation*>(level_memory(bytes));
    std::memset(static_cast<void*>(kept), 0, bytes);
    *kept = *a;
    Block block{reinterpret_cast<char*>(kept + 1)};
    block.copy_tracks(a->scales.get(), kept->scales);
    block.copy_tracks(a->channels.get(), kept->channels);
    block.copy_tracks(a->positions.get(), kept->positions);
    block.copy_tracks(a->rotations.get(), kept->rotations);
    block.copy_keys(a->scales.get(), kept->scales.get());
    block.copy_keys(a->channels.get(), kept->channels.get());
    block.copy_keys(a->positions.get(), kept->positions.get());
    block.copy_keys(a->rotations.get(), kept->rotations.get());

    release_work_animation(a);
    ref<Ptr<Animation>>(original::kLoadedAnimation) = ptr_to(kept);
    tell_hooks(kept);
    restore();
    return ptr<Animation>(ref<addr>(original::kLoadedAnimation));
}
int start_animations() {
    ref<uint32_t>(original::kAnimationsReady) = 1;
    for (const auto& [id, read] : original::kAnimationReaders) add_chunk_handler(chunk_id(id), read);
    auto& hooks = ref<Link>(original::kLoadHooks);
    hooks = {ptr_to(&hooks), ptr_to(&hooks)};
    const auto prepare = [](addr pool, void* element) { give_back(ptr<Pool>(ref<addr>(pool)), element); }; // so that the first chunk is there
    prepare(original::kEventFieldPool, take_kept<EventField>(original::kEventFieldPool, 0x100));
    prepare(original::kEventPool, take_kept<AnimationEvent>(original::kEventPool, 750));
    prepare(original::kEventKindPool, take_kept<EventKind>(original::kEventKindPool, 0x100));
    prepare(original::kTrackPool, take_kept<PlayingTrack>(original::kTrackPool, 0x180));
    if (auto& playing = ref<Ptr<Pool>>(original::kPlayingPool); !playing) playing = ptr_to(create_pool(sizeof(Playing), 10, 0, 0, 0));
    return 1;
}

// ---- libraries ---------------------------------------------------------------------------------------------------------------------------
int keep_loaded(Animation* a, Ptr<Animation>* to) { *to = ptr_to(a); ++a->users; return 1; }
namespace {
AnimationLibrary* library(uint32_t number) { return ptr<AnimationLibrary>(original::kLibraries) + (number - 1); }
AnimationName* new_name(uint32_t number, uint32_t key, const AnimationLibrary* in) {
    auto* const n = static_cast<AnimationName*>(take(in->pool.get()));
    n->key = key;
    n->library = number;
    return n;
}
// Reads the animation in a block of memory. The name gets it by a hook, because the reader of chunks has no result.
void read_into(AnimationName* n, const void* data, uint32_t bytes) {
    File* const f = open_memory(data, bytes);
    ChunkReader* const r = open_chunks(f, chunk_id("FORM"), 0);
    remove(ptr<LoadHook>(original::kLibraryHook));
    const port::Temporary<LoadHook> hook;
    *hook = {{original::kKeepAnimation}, {guest::to_guest(&n->animation)}, {}};
    add(&*hook);
    read_chunks(r, nullptr);
    close(r);
    close(f);
    remove(&*hook);
}
} // namespace
void add_from_pack(Pack* pack, uint32_t name, uint32_t bytes, LibraryPlace* place) {
    void* const data = work_memory<char>(bytes);
    read_selected(pack, data, 0);
    AnimationName* const n = new_name(place->number, name, place->library.get());
    read_into(n, data, bytes);
    engine_heap().release(data);
    insert(&place->library->names, n);
    n->animation->name = name;
}
uint32_t open_library(const char* path) {
    const uint32_t name = name_hash(0, path);
    auto* const all = ptr<AnimationLibrary>(original::kLibraries);
    for (uint32_t i = 0; i < 32; ++i) if (all[i].users && all[i].name == name) { ++all[i].users; return i + 1; }
    Pack* const pack = open_pack(path);
    if (!pack) return 0;
    uint32_t i = 0;
    while (i < 32 && all[i].pool) ++i;
    AnimationLibrary& l = all[i];
    ++l.users;
    l.name = name;
    l.pool = ptr_to(create_pool(sizeof(AnimationName), uint32_t(pack->count) | Pool::kExact, 0, 0, 0));
    create(&l.names, original::kKeyLess, 0);
    const port::Temporary<LibraryPlace> place;
    *place = {ptr_to(&l), i + 1};
    for_each(pack, {original::kAddFromPack}, &*place);
    end_loading();
    close(pack);
    return i + 1;
}
int is_named(const AnimationName* n, NamedSearch* s) {
    if (n->name != s->name) return 1;
    s->found = ptr_to(n);
    return 0;
}
Animation* load_animation(uint32_t number, const char* path, uint32_t name) {
    const uint32_t hash = name_hash(0, path);
    AnimationLibrary* const l = library(number);
    const port::Temporary<NamedSearch> search;
    *search = {hash, {}};
    for_each(&l->names, {original::kIsNamed}, &*search);
    if (Animation* const known = search->found ? search->found->animation.get() : nullptr) {
        AnimationName* const n = new_name(number, name ? name : hash, l);
        n->name = hash;
        n->animation = ptr_to(known);
        ++known->users;
        insert(&l->names, n);
        return known;
    }
    const port::Temporary<uint32_t> bytes;
    void* const data = load_file(path, &*bytes);
    if (!data) return nullptr;
    AnimationName* const n = new_name(number, hash, l);
    n->name = hash;
    read_into(n, data, *bytes);
    engine_heap().release(data);
    if (name) n->animation->name = n->key = name;
    insert(&l->names, n);
    return n->animation.get();
}
int read_library_name(ChunkReader* r) {                 // of the animation that follows in the file
    struct Name { char text[64]; };
    const port::Temporary<Name> name;
    r->read(&*name);
    auto& number = ref<uint32_t>(original::kUnknownLibrary);
    if (!number) number = create_library();
    AnimationLibrary* const l = library(number);
    const uint32_t hash = name_hash(0, name->text);
    if (find<AnimationName>(l->names, hash)) return 1;
    AnimationName* const n = new_name(0, hash, l);
    n->animation = {};
    auto* const hook = ptr<LoadHook>(original::kLibraryHook);
    hook->context = {guest::to_guest(&n->animation)};
    const Link& link = hook->link;
    if (!link.next || !link.previous || link.next.get() == &link || link.previous.get() == &link) add(hook);
    insert(&l->names, n);
    return 1;
}
int start_players() {
    add_chunk_handler(chunk_id("ZAFE"), original::kReadLibraryName);
    const auto start = [](addr at, uint32_t bytes, uint32_t per_chunk) { ref<Ptr<Pool>>(at) = ptr_to(create_pool(bytes, per_chunk, 0, 0, 0)); };
    start(original::kRequestPool, sizeof(AnimationRequest), 25);
    start(original::kOverlayPool, sizeof(AnimationOverlay), 3);
    start(original::kAnimatedPool, sizeof(AnimatedObject), 20);
    start(original::kLayerPool, sizeof(AnimationLayer), 20);
    std::memset(ptr(original::kLibraries), 0, 32 * sizeof(AnimationLibrary));
    for (const addr tree : {original::kAnimatedObjects, original::kEventListeners, original::kChannelListeners}) create(&ref<Tree>(tree), original::kKeyLess, 0);
    const auto toggle = [](addr at, addr handler) { ref<addr>(at) = ref<addr>(at) ? 0 : handler; };
    toggle(original::kEventHandler, original::kTellEvent);
    toggle(original::kChannelHandler, original::kTellChannel);
    ref<uint32_t>(original::kUnknownLibrary) = 0;
    return 1;
}
} // namespace xmn::zge
