#include "zge/level.h"
#include "zge/geometry.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/renderer.h"
#include "zge/text.h"
#include "zge/camera.h"
#include "zge/emitter.h"
#include "zge/frame.h"
#include "zge/graphic_object.h"
#include "zge/light.h"
#include "zge/zones.h"
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
int start_details();
int end_details();
int start_geometries();
int end_geometries();
int start_meshes();
int end_meshes();
int start_mesh_uses();
int end_mesh_uses();
int start_level_files();
void give_geometries();
void release_objects(LevelGrid*);
void release_geometries(LevelGrid*);
void release_textures(LevelGrid*);
void release_models(LevelGrid*);
int start_everywhere();
int end_everywhere();
void sort_everywhere(Camera*);
void enlarge_level(LevelGrid*, const Box*);
namespace {
constexpr addr kDrawnBefore = 0x4aa2d0, kFindZoneOfObject = 0x442390, kSortedCount = 0x4aaf528, kSortedKindsCount = 0x4aaf52c, kSectorsReady = 0x4a91270, kSceneReady = 0x49cf0c0;
constexpr addr kZonesReady = 0x4a912a0, kLevelFilesReady = 0x49cf0f0, kEverywhereState = 0x4aa9a14, kSeenObjects = 0x4aa9a1c;
constexpr uint32_t kLinkPlace = 0x19a;                  // in a GraphicObject; the number of its geometry before
constexpr uint32_t kInLevel = 0x20000000, kInAllSectors = 0x40000000; // GraphicObject::flags
int visit_items(const LevelGrid* g, Ptr<PointerArray> LevelGrid::*list, VisitItem visit, void* context, bool keep_current, uint32_t depth) { // depth: see port::call_at_depth
    void* item = first_of((g->*list).get());
    while (item) {
        PointerArray* a = (g->*list).get();
        const int32_t current = a->current;
        if (!visit.at_depth(depth, item, context)) return 0;
        a = (g->*list).get();                           // a visit may change the list
        if (keep_current) a->current = current;
        if (a->current < 0 || ++a->current >= a->count) { a->current = -1; break; }
        item = a->items.get()[a->current].get();
    }
    return 1;
}
int32_t sectors_along(x87 length, x87 size) { // at least one
    const double n = double(length / size);
    const float whole = float(std::ceil(n));
    return int32_t(1 > std::ceil(n) ? 1.0f : whole);
}
constexpr addr kDestroySector = 0x476170, kTakeOutOfSector = 0x4427f0, kViewPlace = 0x4aa9a28;
} // namespace
void measure(LevelGrid* g) {                            // the number of its sectors

    g->inverse.x = 1 / g->size.x;
    g->inverse.y = 1 / g->size.y;
    g->inverse.z = 1 / g->size.z;
    const float first = (g->high.x - g->low.x) * g->inverse.x;
    g->count[0] = 1 > std::ceil(double(first)) ? 1 : int32_t(float(std::ceil(double((x87(g->high.x) - g->low.x) / g->size.x))));
    g->count[1] = sectors_along(x87(g->high.y) - g->low.y, g->size.y);
    g->count[2] = sectors_along(x87(g->high.z) - g->low.z, g->size.z);
    g->cell_count = uint32_t(g->count[0] * g->count[2] * g->count[1]);
}

// ---- a level that grows gets a new grid ----
struct SectorContents { Ptr<PointerArray> objects, lights, unknown_08; }; // what the sectors have, each thing once
int take_out_of_sector(Sector* s, SectorContents* all) {
    const auto each = [](Ptr<PointerArray> Sector::*list, Sector* sector, PointerArray* to, auto take_out) {
        while ((sector->*list)) {
            void* const item = first_of((sector->*list).get());
            if (!item) return;
            append(to, item);
            take_out(item);                              // of all its sectors, and so of this list
        }
    };
    each(&Sector::objects, s, all->objects.get(), [](void* o) { put_into_sectors(static_cast<GraphicObject*>(o), 0); });
    each(&Sector::unknown_38, s, all->unknown_08.get(), [](void* o) { original::put_third_kind_into_sectors(o, 0); });
    each(&Sector::lights, s, all->lights.get(), [](void* l) { put_into_sectors(static_cast<Light*>(l), 0); });
    return 1;
}
int put_back_into_sectors(SectorContents* all) {
    const auto each = [](PointerArray* from, auto put) {
        while (void* const item = first_of(from)) {
            put(item);
            remove_current(from);
            from->flags |= PointerArray::Unsorted;
        }
    };
    each(all->objects.get(), [](void* o) { put_into_sectors(static_cast<GraphicObject*>(o), 1); });
    each(all->unknown_08.get(), [](void* o) { original::put_third_kind_into_sectors(o, 1); });
    each(all->lights.get(), [](void* l) { put_into_sectors(static_cast<Light*>(l), 1); });
    return 1;
}
void release_sectors(LevelGrid* g) {
    visit_sectors(g, VisitItem{kDestroySector});
    engine_heap().release(g->sectors.get());
}
int end_sectors() {
    uint32_t& ready = ref<uint32_t>(kSectorsReady);
    if (ready) {
        if (LevelGrid* const g = level_grid()) release_sectors(g);
        ready = 0;
    }
    return 1;
}
void enlarge_level(LevelGrid* g, const Box* box) {
    if (box->low.x >= g->low.x && g->high.x >= box->high.x && box->low.y >= g->low.y && g->high.y >= box->high.y && box->low.z >= g->low.z && g->high.z >= box->high.z) return;
    const port::Temporary<SectorContents> all;
    all->objects = ptr_to(create_array(g->objects->capacity));
    all->lights = ptr_to(create_array(128));
    all->unknown_08 = ptr_to(create_array(128));
    visit_sectors(&*all, VisitItem{kTakeOutOfSector});
    release_sectors(g);
    const auto lower = [](float& mine, float other) { if (!(other > mine)) mine = other; };
    const auto higher = [](float& mine, float other) { if (!(mine > other)) mine = other; };
    lower(g->low.x, box->low.x);
    higher(g->high.x, box->high.x);
    lower(g->low.y, box->low.y);
    higher(g->high.y, box->high.y);
    lower(g->low.z, box->low.z);
    higher(g->high.z, box->high.z);
    measure(g);
    create_sectors(g);
    put_back_into_sectors(&*all);
    destroy(all->unknown_08.get());
    destroy(all->lights.get());
    destroy(all->objects.get());
}

LevelGrid* create_level(const Box* box, const Vector* size) {
    if (ref<uint32_t>(original::kLevelMade)) {
        LevelGrid* const g = level_grid();
        enlarge_level(g, box);
        return g;
    }
    auto* const g = static_cast<LevelGrid*>(engine_heap().allocate(16, sizeof(LevelGrid)));
    if (!g) return nullptr;
    std::memset(static_cast<void*>(g), 0, sizeof *g);
    if (auto& wanted = ref<uint32_t>(original::kSectorSizeWanted)) {
        size = ptr<Vector>(original::kSectorSize);
        wanted = 0;
    }
    std::memcpy(&g->size, size, sizeof g->size);
    std::memcpy(&g->low, box, sizeof *box);
    measure(g);
    g->models = ptr_to(create_array(128));
    g->geometries = ptr_to(create_array(256));
    g->objects = ptr_to(create_array(1024));
    g->textures = ptr_to(create_array(512));
    g->sector_pool = {guest::to_guest(create_pool(0x60, 1024, 0, 0, 0))};
    ref<Ptr<LevelGrid>>(original::kLevelGrid) = ptr_to(g);
    create_sectors(g);
    ref<float>(original::kSortBiasScale) = 1;
    for (uint32_t i = 0; i < 3; ++i) ref<float>(original::kPictureOfLevel + i * 4) = 1;
    send_brightness();
    ref<uint32_t>(original::kPassesOn) = 1;
    return g;
}
void set_sector_size(const Vector* v) {
    if (!v) return;
    ref<uint32_t>(original::kSectorSizeWanted) = 1;
    auto& size = ref<Vector>(original::kSectorSize);
    size.x = v->x;
    size.y = v->y;
    size.z = v->z;
}
const Vector* level_box() { return level_grid() ? &level_grid()->low : nullptr; }

int finish_level() {                                    // when its files have been read
    give_geometries();
    find_unseen_zones();
    sort_everywhere(nullptr);
    find_zones_of_sectors();
    visit_objects(VisitItem{kFindZoneOfObject}, nullptr);
    for (Link* l = meshes() ? meshes()->used.first.get() : nullptr; l;) {
        auto* const m = reinterpret_cast<Mesh*>(static_cast<PoolLink*>(l) + 1);
        l = l->next.get();
        if (!m->users) release(m);                       // no object wanted it
    }
    visit_objects(VisitItem{original::kObjectNew}, nullptr);
    return 1;
}
int remove_level(LevelGrid* g) {
    while (release_thrown()) {}
    ref<uint32_t>(kSortedKindsCount) = 0;
    ref<uint32_t>(kSortedCount) = 0;
    original::forget_sections_of_world_cameras();
    auto* const tuning = ptr<float>(original::kPictureTuning);
    tuning[0] = 0.9f;
    tuning[1] = 1;
    tuning[2] = 0.95f;
    send_brightness();
    remove_zones();
    clear_emitters();
    original::forget_sdrd_entries();
    release_models(level_grid());
    release_objects(level_grid());
    release_geometries(level_grid());
    release_textures(level_grid());
    while (Light* const l = ref<Ptr<Light>>(original::kFirstLight).get()) throw_away(l);
    if (g) release_sectors(g);
    level_grid()->models = {};
    destroy(static_cast<Pool*>(g->sector_pool.get()));
    engine_heap().release(g);
    ref<addr>(original::kLevelGrid) = 0;
    while (release_thrown()) {}
    for (uint32_t i = 0; i < 3; ++i) ref<float>(original::kPictureOfLevel + i * 4) = 1;
    send_brightness();
    return 1;
}
int start_level_parts() {
    if (!original::start_sdrd_entries() || !start_everywhere()) return 0;
    ref<uint32_t>(kSectorsReady) = 1;
    for (int (*const start)() : {start_geometries, start_objects, start_details, start_mesh_uses, start_meshes, start_level_files, start_zones}) if (!start()) return 0;
    auto& noted = ref<addr>(original::kNotedObjects);
    if (!noted) noted = guest::to_guest(create_array(64));
    ref<uint32_t>(kSceneReady) = 1;
    return 1;
}
int end_level_parts() {
    if (!ref<uint32_t>(kSceneReady)) return 1;
    if (level_grid()) remove_level(level_grid());
    if (ref<uint32_t>(kZonesReady)) {
        destroy(ptr<Pool>(ref<addr>(original::kZonePool)));
        ref<addr>(original::kZonePool) = 0;
        ref<uint32_t>(kZonesReady) = 0;
    }
    ref<uint32_t>(kLevelFilesReady) = 0;
    for (int (*const end)() : {end_everywhere, end_objects, end_sectors, end_geometries, end_details, end_mesh_uses, end_meshes}) if (!end()) return 0;
    original::forget_sdrd_entries();
    ref<uint32_t>(kSceneReady) = 0;
    return 1;
}
// The sectors that a box around the view touches.
int visit_sectors_in_view(VisitItem visit, void* context) {
    const port::Temporary<std::array<Vector, 8>> corners;
    const port::Temporary<Box> box;
    const port::Temporary<SectorRange> range;
    std::memcpy(static_cast<void*>(corners->data()), ptr<Camera>(ref<addr>(original::kDrawnCamera))->corners, sizeof *corners);
    bounds(&*box, corners->data());
    sectors_of(&*range, &*box);
    return visit_sectors_in(&*range, visit, context);
}

// ---- objects that are drawn wherever the view is: the sky, and what the file says ---------------------------------------------------------
// For qsort: the sky first, then from far to near.
int drawn_before(const Ptr<GraphicObject>* a, const Ptr<GraphicObject>* b) {
    const GraphicObject &x = **a, &y = **b;
    const Vector* const from = ptr<Vector>(ref<addr>(kViewPlace));
    const auto distance = [&](const Vector& place) {     // the order of the sums is the original's
        if (!from) return place.x * place.x + place.y * place.y + place.z * place.z;
        const float dx = place.x - from->x, dy = place.y - from->y, dz = place.z - from->z;
        return dz * dz + dy * dy + dx * dx;
    };
    const float first = distance(x.matrix.row[3]), second = distance(y.matrix.row[3]);
    if ((x.flags ^ y.flags) & GraphicObject::Sky) return x.flags & GraphicObject::Sky ? -1 : 1;
    return first > second ? -1 : first == second ? 0 : 1;
}
void sort_everywhere(Camera* c) {                       // 0: seen from the middle of the level
    if (c) c->derived |= 1u << Camera::InWorld;
    ref<addr>(kViewPlace) = c ? guest::to_guest(&c->matrices[Camera::InWorld].row[3]) : 0;
    PointerArray* const a = objects_everywhere();
    if (!(a->flags & PointerArray::Unsorted)) return;
    original::c_qsort(a->items.get(), a->count, 4, kDrawnBefore);
    a->flags &= uint16_t(~PointerArray::Unsorted);
}
int start_everywhere() {
    fill_bytes(ptr(kEverywhereState), 0, 24);
    ref<uint32_t>(kEverywhereState) = 1;
    ref<addr>(kSeenObjects) = guest::to_guest(create_array(512));
    ref<addr>(original::kEverywhere) = guest::to_guest(create_array(256));
    return 1;
}
int end_everywhere() {
    if (!ref<uint32_t>(kEverywhereState)) return 1;
    addr& call = ref<addr>(kEverywhereState + 4);
    if (call) remove_frame_call(ptr<FrameCall>(call));
    destroy(objects_everywhere());
    destroy(ptr<PointerArray>(ref<addr>(kSeenObjects)));
    call = 0;
    ref<uint32_t>(kEverywhereState) = 0;
    return 1;
}
void add_everywhere(GraphicObject* o) {                 // with a number out of its geometry's name, in hundredths: "..._Link_50"
    if (o->links && o->links->parent) return;
    static constexpr char kLink[] = "_Link_";
    const char* const link = std::strstr(o->geometry->name, kLink);
    ref<float>(guest::to_guest(o) + kLinkPlace) = link ? float(uint8_t(std::strtol(link + sizeof kLink - 1, nullptr, 10))) * 0.01f : 0.0f;
    append(objects_everywhere(), o);
}
PointerArray* objects_everywhere() { return ptr<PointerArray>(ref<addr>(original::kEverywhere)); }
void remove_everywhere(GraphicObject* o) {
    PointerArray* const a = objects_everywhere();
    int32_t i = 0;
    while (i < a->count && a->items.get()[i].get() != o) ++i;
    remove_at(a, i < a->count ? i : -1);
    a->flags |= PointerArray::Unsorted;
}

// ---- its things ----------------------------------------------------------------------------------------------------------
int visit_objects(VisitItem visit, void* context) { return level_grid() ? visit_items(level_grid(), &LevelGrid::objects, visit, context, true, 28) : 1; }
int visit_geometries(VisitItem visit, void* context) { return level_grid() ? visit_items(level_grid(), &LevelGrid::geometries, visit, context, false, 24) : 1; }
struct ObjectSearch { uint32_t name; int32_t left; Ptr<GraphicObject> found; };
int count_object(GraphicObject* o, ObjectSearch* s) {
    if (o->name != s->name || --s->left > 0) return 1;
    s->found = ptr_to(o);
    return 0;
}
GraphicObject* find_graphic_object(uint32_t name, uint32_t index, uint32_t with_children) {
    LevelGrid* const g = level_grid();
    const int32_t before = g->objects->current;
    const port::Temporary<ObjectSearch> s;
    *s = {name, int32_t(index), {}};
    GraphicObject* found = nullptr;
    for (auto* o = static_cast<GraphicObject*>(first_of(g->objects.get())); o;) {
        if (with_children) {
            if (!original::cdecl_call<int>(original::kVisitObject, o, original::kCountObject, &*s)) { found = s->found.get(); break; }
        } else if (!count_object(o, &*s)) { found = o; break; }
        PointerArray* const a = g->objects.get();
        if (a->current < 0 || ++a->current >= a->count) { a->current = -1; break; }
        o = static_cast<GraphicObject*>(a->items.get()[a->current].get());
    }
    g->objects->current = before;
    return found;
}
void* find_geometry(uint32_t name) {
    PointerArray* const a = level_grid()->geometries.get();
    for (int32_t i = 0; i < a->count; ++i) {
        auto* const g = static_cast<Geometry*>(a->items.get()[i].get());
        if (!g) break;
        if (g->id_54 == name && !(g->flags & 0x10)) return g;
    }
    return nullptr;
}
void remove_geometry(const void* m) {
    PointerArray* const a = level_grid()->geometries.get();
    int32_t i = 0;
    while (i < a->count && a->items.get()[i].get() != m) ++i;
    remove_at(a, i < a->count ? i : -1);
    a->flags |= PointerArray::Unsorted;
}
void add_to_level(GraphicObject* o) {
    uint32_t& flags = o->flags;
    flags |= kInLevel;
    append(level_grid()->objects.get(), o);
    if (flags & GraphicObject::Sky) level_grid()->sky = guest::to_guest(o);
    if (flags & kInAllSectors) add_everywhere(o);
    else put_into_sectors(o, 1);
    if (ref<uint32_t>(original::kNotesObjects)) append(ptr<PointerArray>(ref<addr>(original::kNotedObjects)), ptr(guest::to_guest(o) | 1));
}
void remove_from_level(GraphicObject* o) {
    uint32_t& flags = o->flags;
    if (!(flags & kInLevel)) return;
    flags &= ~kInLevel;
    remove(level_grid()->objects.get(), o);
    if (flags & kInAllSectors) remove_everywhere(o);
    else put_into_sectors(o, 0);
}
int find_zone_of_object(GraphicObject* o, void*) {      // the file has the number of the zone where its address belongs
    uint32_t& state = o->draw_flags;
    if (!(state & 0x10)) return 1;
    state = (state & ~0x10u) | 0x20;
    const Pool* const zones = ptr<Pool>(ref<addr>(original::kZonePool));
    Zone* found = nullptr;
    for (Link* l = zones ? zones->used.first.get() : nullptr; l && !found; l = l->next.get())
        if (auto* const z = reinterpret_cast<Zone*>(static_cast<PoolLink*>(l) + 1); z->name == o->zone) found = z;
    o->zone = guest::to_guest(found);
    return 1;
}

// ---- tasks -------------------------------------------------------------------------------------------------------------------
struct Task : TreeNode { addr run; char name[64]; };
static_assert(sizeof(Task) == 0x58);
namespace {
uint32_t& task_lists() { return ref<uint32_t>(original::kTaskLists); }
Ptr<Pool>& tasks() { return ref<Ptr<Pool>>(original::kTaskPool); }
void set_empty(Tree* t) { *t = {{original::kTreeEnd}, {original::kKeyLess}, 0, 0}; }
}
TaskList* TaskList::create() {
    if (task_lists() < 1) tasks() = ptr_to(create_pool(sizeof(Task), 64, 0, 0, 0));
    ++task_lists();
    set_empty(this);
    unknown_0c = 0;
    return this;
}
void TaskList::destroy() {
    --task_lists();
    set_empty(this);
    if (task_lists() >= 1) return;
    zge::destroy(tasks().get());
    tasks() = {};
}
int TaskList::add(const char* name, addr function) {
    auto* const t = static_cast<Task*>(take(tasks().get()));
    t->key = name_hash(0, name);
    t->run = function;
    std::strncpy(t->name, name, sizeof t->name);
    t->name[sizeof t->name - 1] = 0;
    return insert(this, t);
}
bool TaskList::remove(const char* name) {
    auto* const t = find<Task>(*this, name_hash(0, name));
    if (!t) return false;
    erase(this, t);
    give_back(tasks().get(), t);
    return true;
}
uint32_t TaskList::run(uint32_t name_hash, const char*) {
    auto* const t = find<Task>(*this, name_hash);
    return t ? original::cdecl_call<uint32_t>(t->run) : 0; // the original makes a message here that nobody reads
}
void set_level_color(uint32_t, const uint32_t* color) { ref<uint32_t>(original::kLevelColour) = *color; }
void set_level_mode(uint32_t, uint32_t mode) { ref<uint32_t>(original::kLevelMode) = mode; }
uint32_t level_mode(uint32_t) { return ref<uint32_t>(original::kLevelMode); }
} // namespace xmn::zge
