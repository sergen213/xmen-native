#include "zge/light.h"
#include "zge/animation.h"
#include "zge/chunk_file.h"
#include "zge/frame.h"
#include "zge/level_grid.h"
#include "zge/memory.h"
#include "zge/model.h"
#include "zge/original.h"
#include "zge/renderer.h"
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
struct FoundLights {                                          // the nearest lights so far
    uint32_t count, room;
    Ptr<Light> lights[10];
    float distances[10];                        // squared
    uint32_t unknown_58[10];
    uint32_t groups, unknown_84[3];
    Vector middle;                                      // w: radius of the box
};
static_assert(sizeof(FoundLights) == 0xa0);
struct LightSearch { FoundLights usual, extra; };

namespace {
constexpr uint32_t kLightEntry = 3;
Pool* pool() { return ptr<Pool>(ref<addr>(original::kLightPool)); }
Ptr<Light>& first_light() { return ref<Ptr<Light>>(original::kFirstLight); }
Ptr<Light>& last_light() { return ref<Ptr<Light>>(original::kLastLight); }
TargetPlace* place_of(const SceneObject* o) { return ptr<TargetPlace>(o->unknown_44); }
void put(Vector* to, const Vector& v) { to->x = v.x; to->y = v.y; to->z = v.z; }
bool has_sectors(const Light* l) { return !(l->flags & Light::NotInSectors); }

struct LightRecord {                                    // of the file
    uint32_t name;
    uint32_t kind : 10, groups : 22;
    uint32_t parent_name, parent_bone;
    float place[3], direction[3], radius;
    uint32_t unknown_2c[3];
    uint8_t colour[4];
    uint32_t number;
    float strength;
    uint32_t unknown_44[6];
};
static_assert(sizeof(LightRecord) == 0x5c);
} // namespace

// ---- lights ------------------------------------------------------------------------------------------------------------
int start_lights() {
    ref<uint32_t>(original::kLightFlags) |= 1;
    ref<Ptr<Pool>>(original::kLightPool) = ptr_to(create_pool(sizeof(Light), 8, 0, 0, 0));
    first_light() = last_light() = {};
    ref<uint32_t>(original::kLightCount) = 0;
    add_chunk_handler(chunk_id("ZLIT"), original::kReadSpotLight);
    add_chunk_handler(chunk_id("LITH"), original::kNothing);
    add_chunk_handler(chunk_id("LITO"), original::kReadLight);
    ref<uint32_t>(original::kUnknownLight) = 0;
    float* const numbers = ptr<float>(original::kLightNumbers);
    numbers[4] = 0.5f;
    numbers[0] = 0;
    numbers[1] = -4;
    numbers[2] = 0;
    return 1;
}
int end_lights() {
    if (!(ref<uint32_t>(original::kLightFlags) & 1)) return 1;
    while (Light* const l = first_light().get()) throw_away(l);
    destroy(pool());
    if (auto& call = ref<Ptr<FrameCall>>(original::kLightCall)) {
        remove_frame_call(call.get());
        call = {};
    }
    ref<uint32_t>(original::kLightFlags) &= ~1u;
    return 1;
}
Light* create_light(uint32_t kind) {
    auto* const l = static_cast<Light*>(take(pool()));
    std::memset(static_cast<void*>(l), 0, sizeof(Light));
    l->kind = kind;
    l->groups = 1;
    const bool everywhere = kind == Light::Everywhere || kind == Light::Everywhere1;
    l->flags = uint16_t(Light::On | (everywhere ? uint32_t(Light::NotInSectors) : 0u));
    l->type = 3;
    l->unknown_90 = 1;
    if (everywhere) {                                   // these come first
        l->next = first_light();
        first_light() = ptr_to(l);
        if (!last_light()) last_light() = ptr_to(l);
        if (l->next) l->next->previous = ptr_to(l);
    } else {
        l->previous = last_light();
        last_light() = ptr_to(l);
        if (!first_light()) first_light() = ptr_to(l);
        if (l->previous) l->previous->next = ptr_to(l);
    }
    ++ref<uint32_t>(original::kLightCount);
    return l;
}
Light* copy_light(const Light* from) {
    Light* const l = create_light(from->kind);
    l->groups = from->groups;
    std::memcpy(l->unknown_80, from->unknown_80, sizeof l->unknown_80);
    put(&l->direction, from->direction);
    l->flags = uint16_t((l->flags & ~(Light::unknown_10 | Light::Negative)) | (from->flags & (Light::unknown_10 | Light::Negative)) | Light::Changed);
    l->unknown_0c = from->unknown_0c;
    l->parent_name = from->parent_name;
    l->parent_bone = from->parent_bone;
    put(&l->place, from->place);
    l->unknown_78 = from->unknown_78;
    l->unknown_7c = from->unknown_7c;
    l->radius = from->radius;
    l->extra_bytes = from->extra_bytes;
    l->unknown_18 = from->unknown_18;
    std::memcpy(l->colour, from->colour, sizeof l->colour);
    l->unknown_90 = from->unknown_90;
    if (l->extra_bytes) {
        l->extra = {guest::to_guest(engine_heap().allocate(16, l->extra_bytes))};
        std::memcpy(l->extra.get(), from->extra.get(), l->extra_bytes);
    }
    return l;
}
int throw_away(Light* l) {
    if (l->flags & Light::ThrownAway) return 1;
    original::visit_graphic_objects(original::kForgetFoundLights, nullptr);
    if (has_sectors(l)) put_into_sectors(l, 0);
    (l->previous ? l->previous->next : first_light()) = l->next;
    (l->next ? l->next->previous : last_light()) = l->previous;
    --ref<uint32_t>(original::kLightCount);
    l->flags = uint16_t((l->flags & ~Light::On) | Light::ThrownAway);
    throw_away(l, Thrown::OldLight);
    return 1;
}
void set_radius(Light* l, float radius) {
    if (has_sectors(l)) put_into_sectors(l, 0);
    l->radius = radius;
    if (has_sectors(l)) put_into_sectors(l, 1);
    l->flags |= Light::Changed;
}
void move_light(Light* l, const Vector* v) {
    if (has_sectors(l)) put_into_sectors(l, 0);
    put(&l->place, *v);
    if (has_sectors(l)) put_into_sectors(l, 1);
    l->flags |= Light::Changed;
}
void light_is_new(Light* l) { if (has_sectors(l)) put_into_sectors(l, 1); }

int read_light(ChunkReader* r, void*) {
    const port::Temporary<LightRecord> record;
    LightRecord& c = *record;
    r->read(&c);
    Light* const l = create_light(c.kind);
    l->name = c.name;
    l->number = ref<uint32_t>(original::kLevelNumber) << 24 | c.number;
    for (int i = 0; i < 4; ++i) l->colour[i] = float(c.colour[i]) * 0.003921569f;
    l->flags = uint16_t((l->flags & ~Light::Negative) | Light::Changed | (0 > c.strength ? uint32_t(Light::Negative) : 0u));
    put(&l->place, {c.place[0], c.place[1], c.place[2], 0});
    put(&l->direction, {c.direction[0], c.direction[1], c.direction[2], 0});
    l->radius = c.radius;
    std::memcpy(l->unknown_80, c.unknown_2c, sizeof c.unknown_2c);
    l->groups = uint16_t(c.groups);
    l->parent_name = c.parent_name;
    l->parent_bone = c.parent_bone;
    l->unknown_78 = c.unknown_44[0];
    if (l->kind == Light::Limited && c.unknown_44[0]) l->kind = Light::LimitedWithExtra;
    l->extra = {};
    const uint32_t bytes = r->level->child_bytes;
    if (bytes != sizeof c) {
        r->read(&l->unknown_18);
        if (const uint32_t extra = bytes - sizeof c - 4) {
            l->extra = {guest::to_guest(engine_heap().allocate(16, extra))};
            l->extra_bytes = uint16_t(extra);
            r->read(l->extra.get(), extra);
        }
    }
    light_is_new(l);

    // Its object, at the bone that it belongs to.
    if (!l->parent_name) {
        create_light_object(l, 1);
        return 1;
    }
    SceneObject* parent = find_scene_object(l->parent_name, 0, nullptr);
    if (!parent) if (GraphicObject* const o = original::find_graphic_object(l->parent_name, 0, 0)) parent = model_object_of(o, 1);
    if (!parent) return 1;
    if (SceneObject* const o = create_light_object(l, 1)) {
        const auto* const m = static_cast<const ModelInstance*>(parent->target.get());
        ModelPart* const part = l->parent_bone ? find_part(m, l->parent_bone) : nullptr;
        attach(o, parent, part ? part : m->parts.get());
    }
    return 1;
}

// ---- search ------------------------------------------------------------------------------------------------------------
int find_light(Light* l, LightSearch* s) {
    FoundLights& f = l->kind == Light::LimitedWithExtra ? s->extra : s->usual;
    const uint32_t number = ref<uint32_t>(original::kLightSearch);
    if (l->last_search == number) return 1;
    l->last_search = number;                            // it is in several sectors
    if (!(l->flags & Light::On) || !(l->groups & f.groups)) return 1;
    const float x = f.middle.x - l->place.x, y = f.middle.y - l->place.y, z = f.middle.z - l->place.z;
    const float distance = (z * z + y * y) + x * x, reach = f.middle.w + l->radius;
    if (!(reach * reach >= distance)) return 1;
    if (f.count < f.room) {
        f.distances[f.count] = distance;
        f.lights[f.count++] = ptr_to(l);
        return 1;
    }
    int32_t farthest = -1;
    float most = 0;
    for (uint32_t i = 0; i < f.room; ++i) if (f.distances[i] > distance && f.distances[i] > most) {
        farthest = int32_t(i);
        most = f.distances[i];
    }
    if (farthest != -1) {
        f.distances[farthest] = distance;
        f.lights[farthest] = ptr_to(l);
    }
    return 1;
}
int find_lights_in(Sector* s, void* search) { return visit_lights(s, search, {original::kFindLight}); }

uint32_t lights_near(const Box* b, Ptr<Light>* to, uint32_t room, uint32_t groups, Ptr<Light>* extra, uint32_t extra_room) {
    const port::Temporary<LightSearch> search;
    FoundLights &usual = search->usual, &more = search->extra;
    for (FoundLights* const f : {&usual, &more}) {
        f->count = 0;
        for (auto& l : f->lights) l = {};
        for (float& d : f->distances) d = 1e6f;
        f->groups = groups;
        const auto middle = [&](float Vector::*c) { return (b->high.*c - b->low.*c) * 0.5f + b->low.*c; };
        f->middle.x = middle(&Vector::x);
        f->middle.y = middle(&Vector::y);
        f->middle.z = middle(&Vector::z);
        const x87 x = b->high.x - f->middle.x, y = b->high.y - f->middle.y, z = b->high.z - f->middle.z;
        f->middle.w = float(square_root(z * z + y * y + x * x));
    }
    usual.room = room;
    more.room = extra_room;
    ++ref<uint32_t>(original::kLightSearch);
    const port::Temporary<SectorRange> range;
    sectors_of(&*range, b);
    visit_sectors_in(&*range, {original::kFindLightsIn}, &*search);
    const auto give = [](const FoundLights& f, Ptr<Light>* where) { for (uint32_t i = 0; i < f.room; ++i) where[i] = i < f.count ? f.lights[i] : Ptr<Light>{}; };
    give(usual, to);
    if (usual.count >= room) usual.count = room;
    if (extra) give(more, extra);
    return usual.count;
}
uint32_t lights_everywhere(Ptr<Light>* to, uint32_t room, uint32_t groups) {
    uint32_t count = 0;
    for (Light* l = first_light().get(); l; l = l->next.get())
        if (l->flags & Light::On && l->flags & Light::NotInSectors && l->groups & groups) {
            if (count < room) to[count] = ptr_to(l);
            ++count;
        }
    for (uint32_t i = count; i < room; ++i) to[i] = {};
    return count < room ? count : room;
}

// ---- their objects --------------------------------------------------------------------------------------------------------
Light* light_of(const SceneObject* o) { return ptr<Light>(o->target.value - offsetof(Light, type)); }
void set_colour(SceneObject* o, const uint8_t* rgba) {
    Light* const l = light_of(o);
    for (int i = 0; i < 4; ++i) l->colour[i] = float(rgba[i]) * 0.003921569f;
    l->flags |= Light::Changed;
}
SceneObject* create_light_object(Light* l, uint32_t listed) {
    SceneObject* const o = create_scene_object(SceneObject::Light);
    if (!o) return nullptr;
    o->type = {original::kLightObjectType};
    o->target = {guest::to_guest(&l->type)};
    ++l->users;
    restart_poses(o);
    if (listed) list_light(o);
    o->name = o->type && o->type->name ? o->type->name(o) : 0;
    auto* const p = static_cast<TargetPlace*>(engine_heap().allocate(16, sizeof(TargetPlace)));
    o->unknown_44 = guest::to_guest(p);
    p->moved = p->turned = 0;
    p->turn = p->pose_turn = {0, 0, 0, 1};
    p->place = p->pose_place = {0, 0, 0, 0};
    return o;
}
void list_light(SceneObject* o) { list_named(o, kLightEntry, light_of(o)->name); }
void unlist_light(SceneObject* o) { unlist_named(o, kLightEntry); }
int light_object_removed(SceneObject* o) {
    if (TargetPlace* const p = place_of(o)) engine_heap().release(p);
    throw_away(light_of(o));
    unlist_light(o);
    return 1;
}
SceneObject* copy_light_object(SceneObject* o, uint32_t) { return create_light_object(copy_light(light_of(o)), 1); }
int light_hidden(SceneObject* o, uint32_t hidden) {     // the wrong way round in the original, too
    Light* const l = light_of(o);
    l->flags = uint16_t((l->flags & ~uint32_t(Light::On)) | (hidden & 1));
    return 1;
}
uint32_t light_name(SceneObject* o) { return light_of(o)->name; }
void light_bone_names(SceneObject* o, uint32_t* to) { *to = light_of(o)->name; }
int light_updated(SceneObject* o) {
    TargetPlace* const p = place_of(o);
    p->take_pose(o);
    Light* const l = light_of(o);
    if (p->turned) {                                    // the light shines along its x axis
        const Quaternion &t = p->turn, &q = p->pose_turn;
        const Quaternion whole = {t.y * q.z + q.x * t.w + q.w * t.x - t.z * q.y, t.w * q.y - t.x * q.z + t.z * q.x + t.y * q.w, t.x * q.y + t.w * q.z - t.y * q.x + t.z * q.w,
            q.w * t.w - t.x * q.x - t.y * q.y - t.z * q.z};
        put(&l->direction, placed_in(whole, {}, {1, 0, 0, 0}));
        // The original adds the fourth row of its matrix as the place, and that row is old stack: nothing in 0x460ed0 writes esp + 0x70 before
        // movaps xmm4, [esp + 0x70]. 0 here, see docs/port-status.md.
        // Unproven for the kinds 0, 3 and 4: their shader constants read the direction, but no light of these kinds turned in missions 1 to 24.
        port::garbage(&l->direction, 12);
        l->flags |= Light::Changed;
        p->turned = 0;
    }
    if (p->moved) {
        const Vector place = p->whole_place();
        if (has_sectors(l)) put_into_sectors(l, 0);
        put(&l->place, place);
        if (has_sectors(l)) put_into_sectors(l, 1);
        l->flags |= Light::Changed;
        p->moved = 0;
    }
    return 1;
}
} // namespace xmn::zge
