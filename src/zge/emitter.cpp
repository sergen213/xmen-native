#include "zge/geometry_file.h"
#include "zge/textures.h"
#include "zge/emitter.h"
#include "zge/particle.h"
#include "zge/chunk_file.h"
#include "zge/graphic_object.h"
#include "zge/frame.h"
#include "zge/level.h"
#include "zge/level_grid.h"
#include "zge/material.h"
#include "zge/math.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/random.h"
#include "zge/renderer.h"
#include "zge/text.h"
#include <cstring>
#include <iterator>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
struct DepthTable { Ptr<Ptr<Emitter>> items; int32_t count; float scale; uint32_t used; float range; }; // range: how far behind the camera it reaches
namespace {
constexpr addr kReady = 0x49cf080, kEmitters = 0x49cf084, kKinds = 0x49cf088, kForces = 0x49cf08c, kCalls = 0x49cf090, kTimed = 0x49cf094, kUpdateCall = 0x49cf098, kDrawCall = 0x49cf09c;
constexpr addr kEmitterRead = 0x49cf0a0, kFrame = 0x49cf0a4, kWanted = 0x49cf0a8, kIndex = 0x49cf0ac, kFoundEmitter = 0x49cf0b0, kFoundKind = 0x49cf0b4, kSpeed = 0x49cf058, kSteps = 0x49cf07c, kSeconds = 0x4aaf4b0;
constexpr addr kSizes = 0x49cf048, kSpare = 0x49cf05c, kParticleBytes = 0x49cf044, kCopies = 0x4ab6b40, kNamedForces = 0x49ce210, kMaterialRead = 0x4a56890, kNamesWanted = 0x8bb404, kTypeNames = 0x4abfec8;
constexpr addr kUpdateList = 0x49c5674, kDrawList = 0x49c55f4, kView = 0x4bdf408, kUnitMatrix = 0x85cee0, kSource = 0x7fa9e0;
constexpr uint32_t kParticle = 0x34, kSizeCount = 4, kSizeStep = 0x400, kFixed = 0xffffffff, kMostParticles = 1001;
constexpr float kLeastLife = 0.05f, kStepsPerSecond = 60;
enum EmitterFlag : uint8_t { Shown = 1, Placed = 2, Timed = 4, Drawn = 8 }; // Emitter::flags
struct Force { uint32_t name, kind; uint32_t unknown_08[2]; Vector a; Vector unknown_20[4]; Vector b; }; // WSMO
static_assert(sizeof(Force) == 0x70);

Pool* pool(addr at) { return ptr<Pool>(ref<addr>(at)); }
PointerArray* timed() { return ref<Ptr<PointerArray>>(kTimed).get(); }
template <class T> T* element(Link* l) { return reinterpret_cast<T*>(static_cast<PoolLink*>(l) + 1); }
Link* first(addr at) { return pool(at) ? pool(at)->used.first.get() : nullptr; }
template <class T> T& at(Emitter* e, uint32_t offset) { return ref<T>(guest::to_guest(e) + offset); }
uint16_t& users_of_material(const void* m) { return ref<uint16_t>(guest::to_guest(m) + 6); }
void release_material(void* m) { if (!--users_of_material(m)) throw_away(m, Thrown::Material); }
void set_values(Ptr<Buffer>* to, Buffer* b) {
    if (*to) release(to->get());
    *to = ptr_to(b);
    if (b) ++b->users;
}
void tell_material(void* m) {                            // that particles use it
    enum : uint32_t { WritesDepth = 5, Wrap = 13, WrapDown = 14 };
    for (const auto& [state, value] : {std::pair{WritesDepth, 0u}, std::pair{Wrap, 1u}, std::pair{WrapDown, 1u}}) set_material_state(static_cast<Material*>(m), state, value, 0);
}
int32_t index_of_size(uint32_t bytes) {
    for (uint32_t i = 0; i < kSizeCount; ++i) if (bytes <= ref<uint32_t>(kSizes + i * 4)) return int32_t(i);
    return -1;
}
PointerArray* spare(int32_t i) { return ref<Ptr<PointerArray>>(kSpare + uint32_t(i) * 8).get(); }
PointerArray* lent(int32_t i) { return ref<Ptr<PointerArray>>(kSpare + 4 + uint32_t(i) * 8).get(); }
template <class T> T* first_of(PointerArray* a) { return static_cast<T*>(zge::first_of(a)); } // which becomes the current one
template <class T, class F> T* find_by(addr list, uint32_t name, addr found, F fits) {
    ref<uint32_t>(kWanted) = name;
    int32_t& index = ref<int32_t>(kIndex);
    index = 0;
    ref<addr>(found) = 0;
    for (Link* l = first(list); l; l = l->next.get()) {
        T* const t = element<T>(l);
        if (!fits(t) || index--) continue;
        ref<addr>(found) = guest::to_guest(t);
        return t;
    }
    return nullptr;
}
} // namespace

// ---- memory of the particles: spare pieces of four sizes ---------------------------------------------------------------------------------
void start_particle_memory() {
    for (uint32_t i = 0; i < kSizeCount; ++i) {
        ref<Ptr<PointerArray>>(kSpare + i * 8) = ptr_to(create_array(400));
        ref<Ptr<PointerArray>>(kSpare + 4 + i * 8) = ptr_to(create_array(400));
        ref<uint32_t>(kSizes + i * 4) = (i + 1) * kSizeStep;
    }
    ref<uint32_t>(kParticleBytes) = 0;
}
void* take_particles(uint32_t bytes) {
    const int32_t i = level_grid() && level_grid()->frame > 10 ? index_of_size(bytes) : -1;
    if (i < 0) return bytes ? engine_heap().allocate(16, bytes) : nullptr;
    void* p = first_of<void>(spare(i));
    if (p) remove_current(spare(i));
    else {
        const uint32_t size = ref<uint32_t>(kSizes + uint32_t(i) * 4);
        p = engine_heap().allocate(16, size);
        ref<uint32_t>(kParticleBytes) += size;
    }
    append(lent(i), p);
    return p;
}
void release_particles(void* p, uint32_t bytes) {
    const int32_t i = index_of_size(bytes);
    PointerArray* const a = i < 0 ? nullptr : lent(i);
    int32_t k = 0;
    while (a && k < a->count && a->items.get()[k].get() != p) ++k;
    if (!a || k == a->count) { engine_heap().release(p); return; }
    remove_at(a, k);
    append(spare(i), p);
}
void release_spare_particles() {
    for (uint32_t i = 0; i < kSizeCount; ++i) {
        PointerArray* const a = spare(int32_t(i));
        while (void* const p = first_of<void>(a)) {
            engine_heap().release(p);
            ref<uint32_t>(kParticleBytes) -= ref<uint32_t>(kSizes + i * 4);
            remove_current(a);
        }
    }
}

// ---- calls that belong to a kind ---------------------------------------------------------------------------------------------------------
ParticleCall* add_call(EmitterKind* k, uint32_t phase, addr run, void* context) {
    auto* const c = static_cast<ParticleCall*>(take(pool(kCalls)));
    if (!c) return nullptr;
    *c = {phase, {run}, {guest::to_guest(context)}};
    if (!k->calls) k->calls = ptr_to(create_array(4));
    append(k->calls.get(), c);
    return c;
}
void run_calls(EmitterKind* k, uint32_t phase) {
    if (!k->calls) return;
    auto* c = first_of<ParticleCall>(k->calls.get());
    while (c) {
        if (c->phase == phase) c->run.at_depth(12, k, c->context.get());
        PointerArray* const a = k->calls.get();
        if (a->current < 0 || ++a->current >= a->count) { a->current = -1; return; }
        c = static_cast<ParticleCall*>(a->items.get()[a->current].get());
    }
}
void release_calls(EmitterKind* k) {
    if (!k->calls) return;
    while (auto* const c = first_of<ParticleCall>(k->calls.get())) {
        remove(k->calls.get(), c);
        give_back(pool(kCalls), c);
    }
    destroy(k->calls.get());
    k->calls = {};
}
void apply_forces(EmitterKind* k) {
    for (float& f : k->force) f = 0;
    for (uint32_t i = 0; i < k->settings.force_count; ++i) {
        Link* l = first(kForces);
        while (l && element<Force>(l)->name != k->settings.forces[i]) l = l->next.get();
        if (!l) continue;
        auto* const f = element<Force>(l);
        switch (f->kind) {
        case 0: {                                        // named by something in the level
            const port::Temporary<uint32_t> name;
            *name = ref<uint32_t>(guest::to_guest(&f->a));
            const TreeNode* const n = find(ptr<const Tree>(kNamedForces), &*name);
            const addr found = n ? ref<addr>(guest::to_guest(n) + 0x14) : 0;
            ref<addr>(guest::to_guest(&f->a) + 4) = found;
            if (!found) break;
            add_call(k, 0, 0x4460b0, ptr(found));
            k->named_force = found;
            break;
        }
        case 1:
            k->force[0] = k->force[0] + f->a.x;
            k->force[1] = k->force[1] + f->a.y;
            k->force[2] = k->force[2] + f->a.z;
            break;
        case 2:
            k->planes[k->plane_count].plane = f->a;
            k->planes[k->plane_count].numbers = f->b;
            if (!k->plane_count) add_call(k, 0, 0x445910, nullptr);
            ++k->plane_count;
            break;
        }
    }
}
void add_start_call(EmitterKind* k) {
    if (k->flags & EmitterKind::HasStart && k->settings.start_kind <= 3) add_call(k, 0, k->settings.start_kind & 1 ? 0x445f60 : 0x445ea0, nullptr);
}

// ---- kinds -------------------------------------------------------------------------------------------------------------------------------
EmitterKind* find_kind(uint32_t name) { return find_by<EmitterKind>(kKinds, name, kFoundKind, [name](EmitterKind* k) { return k->settings.name == name && k->users() > 0; }); }
void set_kind_values(EmitterKind* k, Buffer* b) { set_values(&k->values, b); }
EmitterKind* create_kind(EmitterReading* r) {
    EmitterSettings& s = r->settings;
    Emitter* const what = s.emitter ? find_emitter(s.emitter) : nullptr;
    Geometry* geometry = nullptr;
    if (r->type == OfGeometry || r->type == FixedGeometry) {
        geometry = static_cast<Geometry*>(find_geometry(s.geometry));
        if (!geometry) return nullptr;
    }
    if (r->type == OfEmitters && !what) return nullptr;
    auto* const k = static_cast<EmitterKind*>(take(pool(kKinds)));
    std::memset(static_cast<void*>(k), 0, sizeof(EmitterKind));
    if (s.life == 0) {
        k->flags |= EmitterKind::BeginsAgain;
        s.life = s.speed * (1 / 30.0f);
        if (!(s.life > kLeastLife)) s.life = kLeastLife;
        s.speed = 0;
    }
    const float life = s.time > 0 && s.life > s.time ? s.time : s.life;
    s.most = uint32_t(int32_t(float(x87(life) * s.births + 1.0f)));
    if (s.most > kMostParticles) s.most = kMostParticles;
    k->users() = 1;
    k->clock = 0;
    k->birth_rest = 0;
    k->birth_factor = 1.0f;
    k->elements = 0;
    k->speed = 1.0f;
    const auto put = [k](uint32_t flag, bool on) { k->flags = on ? k->flags | flag : k->flags & ~flag; };
    put(EmitterKind::Fresh, !(s.flags & 0x10));
    put(EmitterKind::WarmsUp, s.flags & 8);
    put(EmitterKind::HasStart, s.flags & 0x20);
    put(EmitterKind::RunsUnseen, s.flags & 0x80);
    k->flags = (k->flags & ~0x3c0000u) | (r->type << 18 & 0x3c0000);
    k->geometry = ptr_to(geometry);
    k->what = ptr_to(what);
    put(EmitterKind::Visible, k->type() != 4 && k->type() != 5 && s.flags & 0x100);
    std::memcpy(static_cast<void*>(&k->settings), &s, sizeof s);
    if (Buffer* const b = r->values.get()) {
        set_kind_values(k, b);
        --b->users;
    }
    set_programs(k);
    set_up_fading(k);
    apply_forces(k);
    k->force[3] = k->settings.flags & 2 ? 1.0f : 0;
    add_start_call(k);
    return k;
}
EmitterKind* copy_kind(const EmitterKind* from) {
    const port::Temporary<EmitterReading> r;
    r->type = uint32_t(from->type());
    if (from->values) r->values = ptr_to(copy(from->values.get()));
    std::memcpy(static_cast<void*>(&r->settings), &from->settings, sizeof r->settings);
    EmitterKind* const k = create_kind(&*r);
    if (!k) { release(r->values.get()); return nullptr; }
    if (from->material) {
        k->material = from->material;
        ++users_of_material(k->material.get());
    }
    return k;
}
uint32_t release_kind(EmitterKind* k) {
    if (k->end_particle == kFixed) return 0;
    if (--k->users() > 0) return 1;
    throw_away(k, Thrown::EmitterKind);
    if (k->material) release_material(k->material.get());
    k->material = {};
    return 1;
}
void delete_kind(EmitterKind* k) {
    while (k->alive && k->oldest) Callback<void(EmitterKind*, addr)>{k->end_particle}.at_depth(20, k, k->oldest);
    free_corners(k);
    if (k->particles) release_particles(ptr(k->particles), k->element_words * kParticle);
    release_calls(k);
    if (k->values) release(k->values.get());
    k->values = {};
    give_back(pool(kKinds), k);
}
uint32_t material_moves(const EmitterKind* k) {          // 1 also if there is nothing that could stop it
    const Emitter* const e = k->emitter.get();
    const addr material = e ? ref<addr>(guest::to_guest(e) + 0x14) : 0, changes = material ? ref<addr>(material + 0x18) : 0, change = changes ? ref<addr>(changes + 0x24) : 0;
    return !change || ref<uint8_t>(change) != 5 ? 1 : ref<uint32_t>(change + 0x10) & 1;
}
void* material_of_kind(const EmitterKind* k) { return k->material.get(); }
Buffer* values_of_kind(const EmitterKind* k) { return k->values.get(); }
uint32_t elements_of_kind(const EmitterKind* k) { return k->elements; }
float lifetime_of_kind(const EmitterKind* k) { return k->lifetime; }
void show_kind(EmitterKind* k, uint32_t visible) { k->flags = (k->flags & ~uint32_t(EmitterKind::Visible)) | (visible << 9 & EmitterKind::Visible); }
uint32_t kind_is_visible(const EmitterKind* k) { return k->flags >> 9 & 1; }
uint32_t kind_is_fresh(const EmitterKind* k) { return k->flags >> 10 & 1; }
uint32_t name_of_kind(const EmitterKind* k) { return k->settings.name; }
void set_name_of_kind(EmitterKind* k, uint32_t name) { k->settings.name = name; }
float time_of_kind(const EmitterKind* k) { return k->settings.time; }
void set_kind_number(EmitterKind* k, uint32_t which, uint32_t v) {
    constexpr uint16_t kNumbers[] = {0x240, 0x244, 0x20, 0x24, 0x234, 0x238, 0x38, 0x250, 0x214, 0x214, 0x218, 0x21c, 0x270, 0x274, 0x288, 0x28c, 0x2b4};
    const addr at = guest::to_guest(k);
    if (which < std::size(kNumbers)) ref<uint32_t>(at + kNumbers[which]) = v;
    else if (which <= 0x18) ref<uint32_t>(at + 0x29c + which * 4) = v;
    else if (which == 0x19) ref<uint16_t>(at + 0x22e) = uint16_t(v);
    else if (which == 0x1a) k->flags = (k->flags & ~0x8000u) | (v << 15 & 0x8000);
}

// ---- emitters ----------------------------------------------------------------------------------------------------------------------------
Emitter* find_emitter(uint32_t name) { return find_by<Emitter>(kEmitters, name, kFoundEmitter, [name](const Emitter* e) { return e->name == name; }); }
void set_emitter_values(Emitter* e, Buffer* b) { set_values(reinterpret_cast<Ptr<Buffer>*>(&e->extra), b); }
void set_emitter_material(Emitter* e, void* m) {
    addr& mine = at<addr>(e, 0x14);
    if (mine != guest::to_guest(m)) {
        if (mine) release_material(ptr(mine));
        mine = guest::to_guest(m);
        if (m) ++users_of_material(m);
    }
    if (mine) tell_material(ptr(mine));
}
void set_emitter_kind(Emitter* e, EmitterKind* k) {
    if (auto* const old = static_cast<EmitterKind*>(e->settings.get())) {
        old->emitter = {};
        release_kind(old);
    }
    e->settings.value = guest::to_guest(k);
    if (k) {
        ++k->users();
        if (k->emitter) k->flags &= ~uint32_t(EmitterKind::Fresh);
        k->emitter = ptr_to(e);
        k->last_frame = ref<uint32_t>(kFrame);
    }
    set_emitter_material(e, ptr(at<addr>(e, 0x14)));
}
Emitter* create_emitter(EmitterKind* k, void* material) {
    constexpr uint32_t kBytes = 0xc0;
    auto* const e = static_cast<Emitter*>(take(pool(kEmitters)));
    std::memset(static_cast<void*>(e), 0, kBytes);
    const uint32_t flags = k->settings.flags;
    at<uint8_t>(e, 0) = 4;
    e->users = 1;
    e->name = k->settings.name;
    e->flags = uint8_t(Drawn | (flags & Shown) | (flags & 0x40));
    move_emitter(e, ptr<const Matrix>(kUnitMatrix));
    at<uint32_t>(e, 0xb8) = 0xffffffff;
    std::memcpy(&e->place_before, &e->matrix.row[3], 12);
    set_emitter_kind(e, k);
    at<uint32_t>(e, 0x8c) = k->settings.unknown_b0;
    at<uint32_t>(e, 8) = k->settings.unknown_b4;
    set_emitter_material(e, material);
    drop_spark_picture(e, k);
    if (k->settings.time != 0) {
        if (!(e->flags & Timed)) {
            append(timed(), e);
            e->flags |= Timed;
        }
        at<float>(e, 0x9c) = k->settings.time;
    }
    if (k->values) set_emitter_values(e, k->values.get());
    e->flags |= Placed;
    at<uint32_t>(e, 0xc) = 0;
    return e;
}
void take_kind_time(Emitter* e) {
    at<uint32_t>(e, 0x9c) = ref<uint32_t>(guest::to_guest(e->settings.get()) + offsetof(EmitterKind, settings) + offsetof(EmitterSettings, time));
    if (e->flags & Timed) return;
    append(timed(), e);
    e->flags |= Timed;
}
void restart_emitter_time(Emitter* e, uint32_t wake) {
    EmitterKind* const k = static_cast<EmitterKind*>(e->settings.get());
    at<float>(e, 0x9c) = k->settings.time;
    if (k->settings.time != 0 && !(e->flags & Timed)) {
        append(timed(), e);
        e->flags |= Timed;
    }
    if (wake) k->flags |= EmitterKind::Visible | 0x2000;
}
int give_back_force(void* force) {
    give_back(pool(kForces), force);
    return 1;
}
int read_emitter_group(ChunkReader* r) { return read_inner(r, nullptr) != 0; }
void forget_time(Emitter* e) {
    if (!(e->flags & Timed)) return;
    remove(timed(), e);
    e->flags &= uint8_t(~Timed);
}
int release_emitter(Emitter* e) {
    if (--e->users) return 1;
    set_emitter_values(e, nullptr);
    forget_time(e);
    throw_away(e, Thrown::Emitter);
    addr& material = at<addr>(e, 0x14);
    if (material) release_material(ptr(material));
    material = 0;
    if (auto* const k = static_cast<EmitterKind*>(e->settings.get())) {
        k->emitter = {};
        release_kind(k);
    }
    e->settings = {};
    return 1;
}
Emitter* copy_emitter(const Emitter* from, uint32_t own_kind) {
    if (!from) return nullptr;
    const addr shown = ref<addr>(guest::to_guest(from) + 0x14);
    void* const material = shown ? copy(ptr<const Material>(shown)) : nullptr;
    auto* k = static_cast<EmitterKind*>(from->settings.get());
    if (own_kind) k = copy_kind(k);
    Emitter* const e = create_emitter(k, material);
    if (own_kind) release_kind(k);
    if (material) release_material(material);
    uint32_t name;
    do {
        const uint32_t number = ref<uint32_t>(kCopies)++;
        const char* const text = port::Original<const char*(const char*, const char*, uint32_t)>{"xmen", 0x407610, port::Convention::Cdecl}(ptr<const char>(0x7fa9d8), ptr<const char>(0x8bb3f4), number); // "%s%x", "EmitInstClone:"
        name = name_hash(0, text);
    } while (find_emitter(name));
    e->name = name;
    return e;
}
void use_emitter(Emitter* e) { ++e->users; }

// ---- every frame -------------------------------------------------------------------------------------------------------------------------
void set_emitter_seconds(float seconds) { ref<float>(kSeconds) = seconds; }
void set_emitter_speed(float speed) { ref<float>(kSpeed) = speed; }
int update_emitters(void*) {
    constexpr uint32_t kMoreUsers = 1;
    const float seconds = ref<float>(kSeconds) * ref<float>(kSpeed);
    ref<float>(kSteps) = seconds * kStepsPerSecond;
    for (Link *l = first(kKinds), *next; l; l = next) {
        next = l->next.get();
        auto* const k = element<EmitterKind>(l);
        if (!k->update) continue;
        if (k->users() <= int(kMoreUsers) && !k->emitter) { // nobody shows it: the second time its memory goes
            if (!k->particles) continue;
            if (k->flags & EmitterKind::MemoryIsOld) {
                release_particles(ptr(k->particles), k->room);
                k->particles = 0;
                k->flags &= ~uint32_t(EmitterKind::MemoryIsOld);
            } else k->flags |= EmitterKind::MemoryIsOld;
            continue;
        }
        if (!k->particles) make_room(k);
        Callback<void(EmitterKind*)>{k->update}.at_depth(28, k);
    }
    ++ref<uint32_t>(kFrame);
    const auto back = [] {                               // from the last to the first
        PointerArray* const a = timed();
        if (a->current >= 0 && --a->current >= 0) return static_cast<Emitter*>(a->items.get()[a->current].get());
        a->current = -1;
        return static_cast<Emitter*>(nullptr);
    };
    timed()->current = timed()->count ? timed()->count : -1;
    for (Emitter *e = back(), *next; e; e = next) {
        next = back();
        float& left = at<float>(e, 0x9c);
        left = left - seconds;
        if (left > 0) continue;
        auto* const k = static_cast<EmitterKind*>(e->settings.get());
        if (k->flags & EmitterKind::EndsWhenEmpty) {
            if (k->alive) continue;
            release_emitter(e);
            release_kind(static_cast<EmitterKind*>(e->settings.get()));
            continue;
        }
        forget_time(e);
        if (const Callback<void(Emitter*, uint32_t)> ended{at<addr>(e, 0xa4)}) ended.at_depth(28, e, at<uint32_t>(e, 0xa8));
        static_cast<EmitterKind*>(e->settings.get())->flags &= ~uint32_t(EmitterKind::Visible);
    }
    return 1;
}
int draw_emitters(void*) {
    if (!(ref<uint8_t>(ref<addr>(kView) + 0xc) & 8)) return 1;
    for (Link* l = first(kEmitters); l; l = l->next.get()) {
        auto* const e = element<Emitter>(l);
        if (!e->users) continue;
        const auto* const k = static_cast<const EmitterKind*>(e->settings.get());
        if (k->draw && e->flags & Drawn && k->particles && !(k->flags & EmitterKind::MemoryIsOld)) Callback<void(Emitter*)>{k->draw}.at_depth(16, e);
    }
    return 1;
}
// Emitters by their distance, for drawing from behind.
DepthTable* create_depth_table(uint32_t count, float range) {
    auto* const t = static_cast<DepthTable*>(engine_heap().allocate(16, sizeof(DepthTable)));
    *t = {};
    t->items.value = count ? guest::to_guest(engine_heap().allocate(16, count * 4)) : 0;
    t->count = int32_t(count);
    t->range = range;
    return t;
}
void reset_depth_sort() {
    constexpr addr kFromBehind = 0x4aa9a10;
    DepthTable* const t = ptr<DepthTable>(ref<addr>(kFromBehind));
    const float far = ref<float>(ref<addr>(kView) + 0x44), range = t->range > far ? far : t->range;
    t->scale = 1.0f / (range / float(t->count - 1));
    // Each slot is empty: it points to the next one, the last to nothing.
    addr slot = t->items.value;
    for (int32_t i = 0; i < t->count - 1; ++i, slot += 4) ref<addr>(slot) = slot + 4;
    ref<addr>(slot) = 0;
    t->used = 0;
}
void set_up_fading(EmitterKind* k) {
    constexpr addr kShaderModel = 0x8a6f48;
    constexpr float kOpaque = 255, kOfByte = 0.00392156886f;
    constexpr uint32_t kBytesOfOne = 0x34;
    const EmitterSettings& s = k->settings;
    k->size_from = s.size_from;
    k->size_to = s.size_to;
    k->lifetime = s.life;
    k->fade_in = s.fade_in;
    k->fade_out = s.life - s.fade_out;
    k->element_words = s.most;
    const bool billboard = k->type() == Billboard || k->type() == FixedBillboard || k->type() == Poly;
    const uint32_t by_shader = ref<uint32_t>(kShaderModel) == 2 && billboard ? 1 : 0;
    set_colours(&k->colours, s.colour_count, s.colours, s.sizes, by_shader);
    if (by_shader) {
        // The shader reads how strong a picture is at each age from the alpha of the colours.
        const float last = float(int32_t(k->colours.count - 1));
        for (int32_t i = 0; i < int32_t(k->colours.count); ++i) {
            const float t = float(i) / last * k->lifetime;
            float strength = kOpaque;
            if (k->fade_in > t && k->fade_in != 0) strength = t / k->fade_in * kOpaque;
            else if (t > k->fade_out) strength = (1.0f - (t - k->fade_out) / (k->lifetime - k->fade_out)) * kOpaque;
            float& alpha = k->colours.colours[i].w;
            const float shown = strength * kOfByte * alpha;
            alpha = shown > 0.5f ? 1.0f : shown * 2.0f;
        }
    }
    std::memset(k->force, 0, sizeof k->force);
    k->per_life = 1.0f / k->lifetime;
    k->minus_per_life = k->per_life * -1.0f;
    k->unknown_48 = 1.0f;
    k->clock_before = 0;
    k->room = k->element_words * kBytesOfOne;
    k->particles = 0;
}
void drop_spark_picture(Emitter* e, const EmitterKind* k) {
    if (k->type() != Spark) return;
    auto* const m = static_cast<Material*>(e->material.get());
    Texture* const picture = m->layers[0].texture.get();
    if (!picture) return;
    drop_texture(picture);
    m->layers[0].texture = {};
    m->look |= Material::ChooseKind;
}
void build_corners_of_seen_kinds() {
    constexpr addr kTurn = 0x49cf208, kEvery = 0x8a6f4c;
    uint32_t turn = ref<uint32_t>(kTurn);
    for (Link* l = first(kKinds); l; l = l->next.get()) {
        auto* const k = element<EmitterKind>(l);
        if (k->last_frame < ref<uint32_t>(kFrame) - 1) continue;
        if (const uint32_t every = ref<uint32_t>(kEvery); every != 1 && turn++ % every) continue;
        if (k->type() < 0 || (k->type() > int32_t(Poly) && k->type() != int32_t(FixedBillboard))) continue;
        original::build_corners(k);
    }
}
void put_by_depth(DepthTable* t, Emitter* e) {
    const int32_t layer = at<int32_t>(e, 0xc);
    const float nearer = layer > 0 ? float(1 << (layer & 31)) : layer < 0 ? 0 - float(1 << (-layer & 31)) : 0;
    const int32_t last = t->count - 1, i = t->count - int32_t((at<float>(e, 0x78) - nearer) * t->scale);
    auto& slot = t->items.get()[i <= 0 || last <= 0 ? 0 : i < last ? i : last];
    at<addr>(e, 0xbc) = slot.value;
    slot = ptr_to(e);
    ++t->used;
}
void visit_by_depth(const DepthTable* t, Callback<void(addr)> visit) { // a list ends at the address of the next slot
    addr slot = t->items.value;
    for (addr e = ref<addr>(slot); e; e = ref<addr>(slot)) {
        for (slot += 4; e != slot;) {
            visit.at_depth(16, e);
            e = ref<addr>(e + 0xbc);
            if (!e) return;
        }
    }
}

// ---- files -------------------------------------------------------------------------------------------------------------------------------
int keep_material(void* m, EmitterReading* r) { r->material.value = guest::to_guest(m); return 1; }
uint32_t type_named(uint32_t name) {
    constexpr struct { addr text; uint32_t type; } kTypes[] = {{0x7faa54, Billboard}, {0x7faa4c, Poly}, {0x7faa44, Spark}, {0x7faa38, OfGeometry}, {0x7faa30, OfEmitters}, {0x7faa1c, FixedBillboard}, {0x7faa0c, FixedGeometry}};
    constexpr uint32_t kLast = uint32_t(std::size(kTypes)) - 1;
    if (ref<uint32_t>(kNamesWanted)) for (uint32_t i = 0; i <= kLast; ++i) ref<uint32_t>(kTypeNames + (kLast - i) * 4) = name_hash(0, ptr<const char>(kTypes[i].text));
    for (uint32_t i = 0; i <= kLast; ++i) if (ref<uint32_t>(kTypeNames + (kLast - i) * 4) == name) return kTypes[i].type;
    return Billboard;
}
int read_settings(ChunkReader* c, EmitterReading* r) {
    constexpr float kSteep = 0.7071f;
    EmitterSettings& s = r->settings;
    c->read(&s);
    s.turn_spread = 1.0f;
    s.turn = 0;
    if (s.axis == 0) s.axis = (next_random() & 1) + 3;
    else if (s.axis == 2) {
        const uint32_t i = absolute(x87(s.direction[0])) >= kSteep ? 0 : absolute(x87(s.direction[1])) >= kSteep ? 1 : 2;
        s.axis = 3 + i;
        if (0 > s.direction[i]) s.angle = 0 - s.angle;
    }
    s.inherited = 0;
    r->type = type_named(s.type);
    return 1;
}
int read_place(ChunkReader* c, EmitterReading* r) { c->read(&r->unknown_198, 0x50); return 1; }
int read_emitter_values(ChunkReader* c, EmitterReading* r) {
    if (Buffer* const b = read_buffer(c)) r->values = ptr_to(b);
    return 1;
}
namespace {
void read_with_material(ChunkReader* c, EmitterReading* r) {
    addr& read = ref<addr>(kMaterialRead);
    const addr before = read;
    read = 0x43fd60;                                     // keep_material()
    if (enter_chunk(c)) {
        read_chunks(c, r);
        leave_chunk(c);
    }
    read = before;
}
void drop(EmitterReading* r) {
    if (r->material) { release_material(r->material.get()); r->material = {}; }
    if (r->values) release(r->values.get());
}
} // namespace
int read_kind(ChunkReader* c, void*) {
    const port::Temporary<EmitterReading> r;
    read_with_material(c, &*r);
    if (EmitterKind* const k = create_kind(&*r)) k->material = r->material;
    else drop(&*r);
    return 1;
}
int read_emitter(ChunkReader* c, void*) {
    const port::Temporary<EmitterReading> r;
    read_with_material(c, &*r);
    EmitterKind* const k = find_kind(r->kind);
    if (!k) { drop(&*r); return 1; }
    Emitter* const e = create_emitter(k, r->material ? r->material.get() : k->material.get());
    if (r->material) --users_of_material(ptr(at<addr>(e, 0x14)));
    if (r->values) {
        set_emitter_values(e, r->values.get());
        --r->values->users;
    }
    Matrix m{};
    set_axes(&m, r->turn);
    m.row[3] = {r->place[0], r->place[1], r->place[2], 0};
    move_emitter(e, &m);
    // Its matrix is at esp + 0x20, and nothing writes the fourth column before the call at 0x440247.
    for (const Vector& row : e->matrix.row) port::garbage(&row.w, 4);
    e->model = r->model;
    e->model_part = r->model_part;
    e->name = r->name;
    if (const Callback<void(Emitter*, uint32_t)> read{ref<addr>(kEmitterRead)}) read(e, 0u);
    return 1;
}
int read_force(ChunkReader* c, void*) {
    struct Record { uint32_t name, kind; float v[21]; };
    const port::Temporary<Record> r;
    c->read(&*r);
    auto* const f = static_cast<Force*>(take(pool(kForces)));
    std::memset(static_cast<void*>(f), 0, sizeof(Force));
    f->name = r->name;
    f->kind = r->kind;
    const float* const v = r->v;
    float* const to = &f->a.x;
    if (r->kind == 0) to[0] = v[0];
    else if (r->kind == 1) f->a = {v[0] * 1000.0f, v[1] * 1000.0f, v[2] * 1000.0f, 1.0f};
    else if (r->kind == 2) {
        f->a = {v[0], v[1], v[2], v[3]};
        for (uint32_t i = 0; i < 4; ++i) f->unknown_20[i] = {v[4 + i * 3], v[5 + i * 3], v[6 + i * 3], 1.0f};
        f->b = {v[20], v[16], v[20], 0};
    }
    return 1;
}

// ---- start and end -----------------------------------------------------------------------------------------------------------------------
int start_emitters() {
    ref<uint32_t>(kReady) |= 1;
    ref<Ptr<Pool>>(kKinds) = ptr_to(create_pool(sizeof(EmitterKind), 0x40, 0, 0, 0));
    ref<Ptr<Pool>>(kEmitters) = ptr_to(create_pool(0xc0, 0x40, 0, 0, 0));
    ref<Ptr<Pool>>(kForces) = ptr_to(create_pool(sizeof(Force), 8, 0, 0, 0x43f7e0));
    ref<Ptr<PointerArray>>(kTimed) = ptr_to(create_array(0x100));
    ref<Ptr<Pool>>(kCalls) = ptr_to(create_pool(sizeof(ParticleCall), 0x20, 0, 0, 0));
    constexpr struct { uint32_t id; addr read; } kReaders[] = {{chunk_id("ZPEC"), 0x43fd80}, {chunk_id("ZPEO"), 0x594ff0}, {chunk_id("ZPED"), 0x43fda0}, {chunk_id("ZPET"), 0x440300}, {chunk_id("ZPEF"), 0x43ff10}, {chunk_id("ZPEI"), 0x43ffe0}, {chunk_id("ZPID"), 0x4402a0}, {chunk_id("WSMC"), 0x4b6ae0}, {chunk_id("WSMO"), 0x43f800}};
    for (const auto& [id, read] : kReaders) add_chunk_handler(id, read);
    ref<Ptr<FrameCall>>(kUpdateCall) = ptr_to(add_to(ptr<FrameList>(kUpdateList), 0x17, 0x440330, nullptr, ptr<const char>(kSource), 0x5a1)); // update_emitters()
    ref<Ptr<FrameCall>>(kDrawCall) = ptr_to(add_to(ptr<FrameList>(kDrawList), 0x3f, 0x4405d0, nullptr, ptr<const char>(kSource), 0x5a2)); // draw_emitters()
    start_particle_memory();
    ref<float>(kSpeed) = 1.0f;
    return 1;
}
int end_emitters() {
    if (!(ref<uint8_t>(kReady) & 1)) return 1;
    remove_frame_call(ref<Ptr<FrameCall>>(kUpdateCall).get());
    remove_frame_call(ref<Ptr<FrameCall>>(kDrawCall).get());
    destroy(timed());
    for (const addr p : {kForces, kEmitters, kKinds}) destroy(pool(p));
    ref<uint32_t>(kReady) &= ~1u;
    return 1;
}
int clear_emitters() {
    for (Link *l = first(kEmitters), *next; l; l = next) {
        next = l->next.get();
        if (auto* const e = element<Emitter>(l); e->users) release_emitter(e);
    }
    for (Link *l = first(kKinds), *next; l; l = next) {
        next = l->next.get();
        if (auto* const k = element<EmitterKind>(l); k->users() > 0) release_kind(k);
    }
    give_back_all(pool(kForces));
    return 1;
}

// ---- what a level holds, at its end ------------------------------------------------------------------------------------------------------
void release_texture(void* texture) {
    remove(level_grid()->textures.get(), texture);
    drop_texture(static_cast<Texture*>(texture));
}
namespace {
template <class F> void release_list(Ptr<PointerArray>* list, F release_one) { // each one leaves the list by itself
    while (void* const item = first_of<void>(list->get())) release_one(item);
    destroy(list->get());
    *list = {};
}
} // namespace
void release_objects(LevelGrid* l) { release_list(&l->objects, [](void* o) { release(static_cast<GraphicObject*>(o), 1); }); }
void release_geometries(LevelGrid* l) { release_list(&l->geometries, [](void* g) { release(static_cast<Geometry*>(g)); }); }
void release_textures(LevelGrid* l) { release_list(&l->textures, release_texture); }
void release_models(LevelGrid* l) { release_list(&l->models, [](void* m) { port::Original<void(void*)>{"xmen", 0x45ac20, port::Convention::Cdecl}(m); }); }
} // namespace xmn::zge
