#include "zge/level.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/text.h"
#include <cmath>
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
struct TakenOut { Ptr<PointerArray> objects, lights, others; }; // while the grid gets its new size
namespace {
constexpr uint32_t kInLevel = 0x20000000, kInAllSectors = 0x40000000, kSky = 0x10; // GraphicObject::unknown_00[0]
void* first_of(PointerArray* a) {
    if (!a->count) { a->current = -1; return nullptr; }
    a->current = 0;
    return a->items.get()[0].get();
}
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
void measure(LevelGrid* g) {
    g->inverse.x = 1 / g->size.x;
    g->inverse.y = 1 / g->size.y;
    g->inverse.z = 1 / g->size.z;
    const float first = (g->high.x - g->low.x) * g->inverse.x;
    g->count[0] = 1 > std::ceil(double(first)) ? 1 : int32_t(float(std::ceil(double((x87(g->high.x) - g->low.x) / g->size.x))));
    g->count[1] = sectors_along(x87(g->high.y) - g->low.y, g->size.y);
    g->count[2] = sectors_along(x87(g->high.z) - g->low.z, g->size.z);
    g->unknown_4c = uint32_t(g->count[0] * g->count[2] * g->count[1]);
}
bool holds(const LevelGrid& g, const Box& b) {
    return b.low.x >= g.low.x && g.high.x >= b.high.x && b.low.y >= g.low.y && g.high.y >= b.high.y && b.low.z >= g.low.z && g.high.z >= b.high.z;
}
template <class Put> void put_back(PointerArray* a, Put put) {
    while (void* const item = first_of(a)) {
        put(item);
        remove_current(a);
    }
}
} // namespace

void measure_grid(LevelGrid* g) { measure(g); }
int take_out_of_sector(Sector* s, TakenOut* to) {
    while (void* const o = s->objects ? first_of(s->objects.get()) : nullptr) {
        append(to->objects.get(), o);
        put_into_sectors(static_cast<GraphicObject*>(o), 0);
    }
    while (void* const o = s->unknown_38 ? first_of(s->unknown_38.get()) : nullptr) {
        append(to->others.get(), o);
        original::put_other_into_sectors(o, 0);
    }
    while (void* const l = s->lights ? first_of(s->lights.get()) : nullptr) {
        append(to->lights.get(), l);
        put_into_sectors(static_cast<Light*>(l), 0);
    }
    return 1;
}
int put_back_into_sectors(TakenOut* from) {
    put_back(from->objects.get(), [](void* o) { put_into_sectors(static_cast<GraphicObject*>(o), 1); });
    put_back(from->others.get(), [](void* o) { original::put_other_into_sectors(o, 1); });
    put_back(from->lights.get(), [](void* l) { put_into_sectors(static_cast<Light*>(l), 1); });
    return 1;
}
LevelGrid* create_level(const Box* box, const Vector* size) {
    if (ref<uint32_t>(original::kLevelMade)) {
        LevelGrid* const g = level_grid();
        enlarge(g, box);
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
    g->unknown_68 = ptr_to(create_array(128));
    g->unknown_60 = ptr_to(create_array(256));
    g->objects = ptr_to(create_array(1024));
    g->unknown_64 = ptr_to(create_array(512));
    g->sector_pool = {guest::to_guest(create_pool(0x60, 1024, 0, 0, 0))};
    ref<Ptr<LevelGrid>>(original::kLevelGrid) = ptr_to(g);
    create_sectors(g);
    ref<float>(original::kUnknownOfLevel) = 1;
    for (uint32_t i = 0; i < 3; ++i) ref<float>(original::kPictureOfLevel + i * 4) = 1;
    original::show_picture();
    ref<uint32_t>(original::kPassesOn) = 1;
    return g;
}
void enlarge(LevelGrid* g, const Box* box) {
    if (holds(*g, *box)) return;
    const port::Temporary<TakenOut> out;
    out->objects = ptr_to(create_array(g->objects->capacity));
    out->lights = ptr_to(create_array(128));
    out->others = ptr_to(create_array(128));
    visit_sectors(&*out, {original::kTakeOutOfSector});
    visit_sectors(g, {original::kDestroySector});
    engine_heap().release(g->sectors.get());
    for (float Vector::*const c : {&Vector::x, &Vector::y, &Vector::z}) {
        g->low.*c = box->low.*c > g->low.*c ? g->low.*c : box->low.*c;
        g->high.*c = g->high.*c > box->high.*c ? g->high.*c : box->high.*c;
    }
    measure(g);
    create_sectors(g);
    put_back_into_sectors(&*out);
    destroy(out->others.get());
    destroy(out->lights.get());
    destroy(out->objects.get());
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

// ---- its things ----------------------------------------------------------------------------------------------------------
int visit_objects(VisitItem visit, void* context) { return level_grid() ? visit_items(level_grid(), &LevelGrid::objects, visit, context, true, 28) : 1; }
int visit_materials(VisitItem visit, void* context) { return level_grid() ? visit_items(level_grid(), &LevelGrid::unknown_60, visit, context, false, 24) : 1; }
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
void* find_material(uint32_t name) {
    PointerArray* const a = level_grid()->unknown_60.get();
    for (int32_t i = 0; i < a->count; ++i) {
        auto* const m = static_cast<uint8_t*>(a->items.get()[i].get());
        if (!m) break;
        if (reinterpret_cast<uint32_t*>(m)[0x15] == name && !(m[2] & 0x10)) return m;
    }
    return nullptr;
}
void remove_material(const void* m) {
    PointerArray* const a = level_grid()->unknown_60.get();
    int32_t i = 0;
    while (i < a->count && a->items.get()[i].get() != m) ++i;
    remove_at(a, i < a->count ? i : -1);
    a->flags |= PointerArray::Unsorted;
}
void add_to_level(GraphicObject* o) {
    uint32_t& flags = o->unknown_00[0];
    flags |= kInLevel;
    append(level_grid()->objects.get(), o);
    if (flags & kSky) level_grid()->unknown_6c = guest::to_guest(o);
    if (flags & kInAllSectors) original::add_everywhere(o);
    else put_into_sectors(o, 1);
    if (ref<uint32_t>(original::kNotesObjects)) append(ptr<PointerArray>(ref<addr>(original::kNotedObjects)), ptr(guest::to_guest(o) | 1));
}
void remove_from_level(GraphicObject* o) {
    uint32_t& flags = o->unknown_00[0];
    if (!(flags & kInLevel)) return;
    flags &= ~kInLevel;
    remove(level_grid()->objects.get(), o);
    if (flags & kInAllSectors) original::remove_everywhere(o);
    else put_into_sectors(o, 0);
}
int find_zone_of_object(GraphicObject* o, void*) {      // the file has the number of the zone where its address belongs
    uint32_t& state = o->unknown_00[1];
    if (!(state & 0x10)) return 1;
    state = (state & ~0x10u) | 0x20;
    const Pool* const zones = ptr<Pool>(ref<addr>(original::kZonePool));
    Zone* found = nullptr;
    for (Link* l = zones ? zones->used.first.get() : nullptr; l && !found; l = l->next.get())
        if (auto* const z = reinterpret_cast<Zone*>(static_cast<PoolLink*>(l) + 1); z->unknown_00 == o->unknown_00[2]) found = z;
    o->unknown_00[2] = guest::to_guest(found);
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
} // namespace xmn::zge
