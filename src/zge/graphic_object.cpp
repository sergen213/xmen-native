#include "zge/graphic_object.h"
#include "zge/bodies.h"
#include "zge/frame.h"
#include "zge/level.h"
#include "zge/level_grid.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/renderer.h"
#include "zge/text.h"
#include <cstring>
#include <utility>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
struct Created { Callback<void(GraphicObject*, void* geometry, void* context)> run; AnyPtr context; };
namespace {
constexpr addr kObjectsReady = 0x49cdd20, kObjects = 0x49cdd24, kLinks = 0x49cdd28, kSmallParts = 0x49cdd2c, kMoved = 0x49cdd30, kDefaultMode = 0x49cdd34, kSearch = 0x49cdd38;
constexpr addr kFrameCall = 0x49cdd44, kDetailFactor = 0x49cdd48, kInverses = 0x49cd920, kNextInverse = 0x49cd910, kCreated = 0x4aaf458, kNumber = 0x4aaf460, kUpdateList = 0x49c5674;
constexpr uint32_t kObjectBytes = 0x1c0, kPasses = 2, kNothing = 0xf0000000;
constexpr float kMargin = 0.01f, kThin = 0.01f, kThickness = 0.005f, kSmallest = 0.001f, kCell = 0.5f;
// GraphicObject::flags
constexpr uint32_t kVisible = 1, kIsOld = 0x4000000, kMatrixIsOld = 0x8000000, kInLevel = 0x20000000, kNeverListed = 0x80000000;
// its second word
constexpr uint32_t kFixedToParent = 2, kMirrored = 8, kNoZone = 0x20, kBoxFollows = 0x400000;
// GraphicObject::unknown_1c
constexpr uint32_t kDetail = 0xf, kUsersMask = 0xf0000000, kOneUser = 0x10000000;

struct GeometryFile {                                    // TGEO; what objects have at +0c
    uint16_t users;
    uint8_t unknown_02;
    addr details;                                        // PointerArray
    uint8_t unknown_07[9];
    float box[8];
    uint32_t unknown_30;
    char name[32];
} __attribute__((packed));
struct Search { uint32_t name; int32_t index; Ptr<GraphicObject> found; };

Pool* pool(addr at) { return ptr<Pool>(ref<addr>(at)); }
PointerArray* moved() { return ref<Ptr<PointerArray>>(kMoved).get(); }
GraphicObject* element(Link* l) { return reinterpret_cast<GraphicObject*>(static_cast<PoolLink*>(l) + 1); }
GeometryFile* geometry_of(const GraphicObject* o) { return reinterpret_cast<GeometryFile*>(o->unknown_0c.get()); }
const Box& own_box(const GraphicObject* o) { return ref<Box>(o->unknown_0c.value + 0x10); }
uint32_t& number_19a(GraphicObject* o) { return ref<uint32_t>(guest::to_guest(o) + 0x19a); }
Matrix unit() { return {{{1.0f, 0, 0, 0}, {0, 1.0f, 0, 0}, {0, 0, 1.0f, 0}, {0, 0, 0, 1.0f}}}; }
GraphicLinks& links_of(GraphicObject* o) {
    if (!o->links) {
        auto* const l = static_cast<GraphicLinks*>(take(pool(kLinks)));
        o->links = ptr_to(l);
        *l = {};
    }
    return *o->links;
}
void release_geometry(GeometryFile* g) { port::Original<int(void*)>{"xmen", 0x44fdd0, port::Convention::Cdecl}(g); }
GeometryFile* copy_geometry(GeometryFile* g, uint32_t flags) { return port::OriginalAt<GeometryFile*(GeometryFile*, uint32_t), port::At::Eax, port::At::Eax>{0x44fe80}(g, flags); }
bool needs_own_geometry(const GeometryFile* g) { return port::Original<uint32_t(const void*)>{"xmen", 0x42d5b0, port::Convention::Cdecl}(g); }
uint16_t& extra_users(const void* extra) { return ref<uint16_t>(guest::to_guest(extra) + 6); }
void release_extra(void* extra) { if (!--extra_users(extra)) engine_heap().release(extra); }
float radius_of(const Vector& corner, const Vector& middle) {
    const float x = corner.x - middle.x, y = corner.y - middle.y, z = corner.z - middle.z;
    return float(square_root(x87(z) * z + x87(y) * y + x87(x) * x));
}
Vector middle_of(const Vector& low, const Vector& high) { return {(high.x - low.x) * 0.5f + low.x, (high.y - low.y) * 0.5f + low.y, (high.z - low.z) * 0.5f + low.z, 0}; }
void use(GraphicObject* o, GeometryFile* g) {
    o->unknown_0c.value = guest::to_guest(g);
    number_19a(o) = g ? g->unknown_30 : 0;
    if (!g) return;
    ++g->users;
    find_box(o);
}
void change_geometry(GraphicObject* o, GeometryFile* g) {
    const bool own = needs_own_geometry(g);              // some materials belong to one object
    if (own) g = copy_geometry(g, 0x6000);
    if (o->unknown_0c) release_geometry(geometry_of(o));
    use(o, g);
    if (own) release_geometry(g);
}
void set_mode(GraphicObject* o, uint32_t mode) {
    const uint32_t old = o->unknown_1c;
    o->unknown_1c = (((mode & 3) << 14) | (old & 0x10000)) << 2 | (old & 0xfff8ffff);
}
} // namespace

// ---- making and releasing ----------------------------------------------------------------------------------------------------------------
int start_objects() {
    ref<uint32_t>(kObjectsReady) |= 1;
    ref<addr>(kObjects) = guest::to_guest(create_pool(kObjectBytes, 0x400, 0, 0, 0x42de60)); // release()
    ref<addr>(kLinks) = guest::to_guest(create_pool(sizeof(GraphicLinks), 0x80, 0, 0, 0));
    ref<addr>(kSmallParts) = guest::to_guest(create_pool(0x30, 0x40, 0, 0, 0));
    ref<addr>(kMoved) = guest::to_guest(create_array(0x400));
    ref<uint32_t>(kDefaultMode) = 1;
    ref<addr>(kFrameCall) = guest::to_guest(add_to(ptr<FrameList>(kUpdateList), 0x17, 0x42eb50, nullptr, ptr<const char>(0x7fa744), 0x1ca)); // update_moved_objects()
    ref<float>(kDetailFactor) = 1.0f;
    return 1;
}
int end_objects() {
    if (!(ref<uint8_t>(kObjectsReady) & 1)) return 1;
    remove_frame_call(ptr<FrameCall>(ref<addr>(kFrameCall)));
    for (const addr p : {kSmallParts, kLinks, kObjects}) {
        destroy(pool(p));
        ref<addr>(p) = 0;
    }
    destroy(moved());
    ref<addr>(kMoved) = 0;
    ref<uint32_t>(kObjectsReady) &= ~1u;
    return 1;
}
void set_creation_call(const Created* c) { ref<Created>(kCreated) = c ? *c : Created{}; }
int has_name(GraphicObject* o, void* wanted) {
    auto* const s = static_cast<Search*>(wanted);
    if (!(o->unknown_1c & kUsersMask) || o->name != s->name) return 1;
    if (--s->index > 0) return 1;
    s->found = ptr_to(o);
    return 0;
}
GraphicObject* find_any_object(uint32_t name) {
    auto& s = ref<Search>(kSearch);
    s = {name, 0, {}};
    visit_all_objects(VisitGraphic{0x42d540}, &s);       // has_name()
    return s.found.get();
}
GraphicObject* create_object(void* made_from, uint32_t flags) {
    auto* const g = static_cast<GeometryFile*>(made_from);
    const port::Temporary<std::array<char, 64>> text;
    uint32_t name;
    do {
        uint32_t& number = ref<uint32_t>(kNumber);
        const uint32_t n = number++;
        port::Original<int(char*, const char*, uint32_t, const char*)>{"xmen", 0x4075f0, port::Convention::Cdecl}(text->data(), ptr<const char>(0x7fa734), n, g ? g->name : ptr<const char>(0x7fa73c)); // "%x_%s", "Unknown"
        (*text)[31] = 0;
        name = name_hash(0, text->data());
    } while (!(flags & NameMayRepeat) && find_any_object(name));
    auto* const o = static_cast<GraphicObject*>(take(pool(kObjects)));
    if (!o) return nullptr;
    std::memset(static_cast<void*>(o), 0, kObjectBytes);
    o->matrix = o->world = unit();
    o->flags = 0x603;
    o->unknown_04[0] = (flags & 8) | 1;
    o->unknown_1c = kOneUser | 0xff00000;
    o->unknown_14 = 0x80018001;
    for (uint32_t i = 0; i < kPasses; ++i) {
        const addr p = guest::to_guest(o) + 0x140 + i * 0x20;
        ref<uint32_t>(p + 8) = kNothing;
        std::memset(ptr<uint8_t>(p + 0xc), 0xff, 3);
    }
    set_mode(o, ref<uint32_t>(kDefaultMode));
    set_mode(o, ref<uint32_t>(kDefaultMode));
    o->name = name;
    std::strcpy(o->text, text->data());
    if (flags & InTheLevel) add_to_level(o);
    o->unknown_1c |= 0xff00000;
    if (const Created& c = ref<Created>(kCreated); c.run) c.run.at_depth(96, o, g, c.context.get());
    if (g) change_geometry(o, g);
    set_detail(o, 0);
    if (g && !(flags & NoBody)) create_body(o);
    return o;
}
void set_geometry(GraphicObject* o, void* geometry, uint32_t flags) {
    change_geometry(o, static_cast<GeometryFile*>(geometry));
    set_detail(o, uint8_t(o->unknown_1c & kDetail));
    const bool listed = o->flags & kInLevel;
    if (listed) put_into_sectors(o, 0);
    find_box(o);
    if (listed) put_into_sectors(o, 1);
    if (!(flags & NoBody)) create_body(o);
}
void set_extra(GraphicObject* o, void* extra) {
    if (void* const old = o->unknown_180.get()) release_extra(old);
    o->unknown_180.value = guest::to_guest(extra);
    ++extra_users(extra);
}
GraphicObject* copy_object(GraphicObject* from, uint32_t flags) {
    const bool on_its_own = !from->links || !from->links->parent;
    const uint32_t how = (flags & CopyNameMayRepeat ? uint32_t(NameMayRepeat) : 0u) | NoBody;
    GraphicObject* o;
    if (flags & CopyGeometry) {
        GeometryFile* const g = copy_geometry(geometry_of(from), flags | CopyWithoutBody);
        o = create_object(g, how);
        release_geometry(g);
    } else o = create_object(geometry_of(from), how);
    const auto take_over = [](uint32_t& to, uint32_t v, uint32_t bits) { to = (to & ~bits) | (v & bits); };
    take_over(o->flags, from->flags, 0x403fffff);
    take_over(o->unknown_04[0], from->unknown_04[0], 0x3fdc6);
    take_over(o->unknown_1c, from->unknown_1c, 0x30000);
    o->box = from->box;
    o->middle = from->middle;
    o->matrix = from->matrix;
    o->world = from->world;
    if (on_its_own) add_to_level(o);
    if (flags & CopyName) {
        o->name = from->name;
        std::strcpy(o->text, from->text);
    }
    number_19a(o) = number_19a(from);
    set_detail(o, uint8_t(from->unknown_1c & kDetail));
    if (void* extra = from->unknown_180.get()) {
        if (flags & CopyExtra) {
            extra = port::OriginalAt<void*(void*), port::At::Eax, port::At::Ebx>{0x4348c0}(extra);
            set_extra(o, extra);
            release_extra(extra);
        } else set_extra(o, extra);
    }
    if (!(flags & CopyWithoutBody)) create_body(o);
    if (!(flags & CopyChildren) || !from->links) return o;
    if (from->links->child) {
        GraphicObject* c = copy_object(from->links->child.get(), flags); // and its siblings
        links_of(o).child = ptr_to(c);
        while (c) {
            GraphicLinks& l = links_of(c);
            l.parent = ptr_to(o);
            c = l.sibling.get();
        }
    }
    if (from->links->sibling) links_of(o).sibling = ptr_to(copy_object(from->links->sibling.get(), flags));
    return o;
}
int release(GraphicObject* o, uint32_t with_children) {
    if (with_children) {
        if (o->links && o->links->child) release(o->links->child.get(), with_children);
        if (o->links && o->links->sibling) release(o->links->sibling.get(), with_children);
    }
    o->unknown_1c = ((o->unknown_1c >> 28) - 1) << 28 | (o->unknown_1c & ~kUsersMask);
    if (o->unknown_1c & kUsersMask) return 1;
    o->flags &= ~kVisible;
    if (!o->links || !o->links->parent) remove_from_level(o);
    PointerArray* const list = moved();
    for (int32_t i = 0; i < list->count;) {
        if (list->items.get()[i].value == guest::to_guest(o)) { remove_at(list, i); i = 0; }
        else ++i;
    }
    while (o->links && o->links->child) detach(o->links->child.get());
    throw_away(o, Thrown::Object);
    return 1;
}
int delete_object(GraphicObject* o) {
    if (o->body) port::virtual_call<void>(o->body.get(), BodyLink::Destroy, 1u);
    o->body = {};
    release_geometry(geometry_of(o));
    if (void* const extra = o->unknown_180.get()) release_extra(extra);
    if (o->unknown_18c) { give_back(pool(kSmallParts), ptr(o->unknown_18c)); o->unknown_18c = 0; }
    addr& memory = ref<addr>(guest::to_guest(o) + 0x170);
    if (memory) { engine_heap().release(ptr(memory)); memory = 0; }
    if (o->links) { give_back(pool(kLinks), o->links.get()); o->links = {}; }
    if (o->lights) operator_delete(o->lights.get());
    o->lights = {};
    give_back(pool(kObjects), o);
    return 1;
}

// ---- the tree ----------------------------------------------------------------------------------------------------------------------------
GraphicObject* topmost(GraphicObject* o) {
    while (o->links && o->links->parent) o = o->links->parent.get();
    return o;
}
void set_child(GraphicObject* o, GraphicObject* c) { links_of(o).child = ptr_to(c); }
void set_sibling(GraphicObject* o, GraphicObject* s) { links_of(o).sibling = ptr_to(s); }
void set_parent(GraphicObject* o, GraphicObject* p) { links_of(o).parent = ptr_to(p); }
void attach(GraphicObject* parent, GraphicObject* o) {
    set_sibling(o, parent->links ? parent->links->child.get() : nullptr);
    set_child(parent, o);
    set_parent(o, parent);
    if (o->flags & kIsOld) {
        PointerArray* const list = moved();
        for (int32_t i = 0; i < list->count; ++i) if (list->items.get()[i].value == guest::to_guest(o)) { remove_current(list); break; } // not the one that was found, as in the original
    }
    object_moved(topmost(parent));
}
void detach(GraphicObject* o) {
    if (!o->links || !o->links->parent) return;
    GraphicObject* const parent = o->links->parent.get();
    GraphicObject* const next = o->links->sibling.get();
    GraphicObject* before = parent->links ? parent->links->child.get() : nullptr;
    if (before == o) set_child(parent, next);
    else {
        while (before && !(before->links && before->links->sibling.get() == o)) before = before->links ? before->links->sibling.get() : nullptr;
        if (!before) return;
        set_sibling(before, next);
    }
    set_parent(o, nullptr);
    set_sibling(o, nullptr);
}
int visit_children(GraphicObject* o, VisitGraphic visit, void* context) {
    if (o->links) for (GraphicObject* c = o->links->child.get(); c; c = c->links ? c->links->sibling.get() : nullptr) if (!visit.at_depth(24, c, context)) return 0;
    return 1;
}
int visit_tree(GraphicObject* o, VisitGraphic visit, void* context) {
    if (!visit.at_depth(104, o, context)) return 0;
    if (!o->links || !o->links->child) return 1;
    GraphicObject* waiting[64];
    GraphicObject** last = waiting;
    *last++ = o->links->child.get();
    while (last != waiting) {
        GraphicObject* const c = *--last;
        if (!visit.at_depth(108, c, context)) return 0;
        if (!c->links) continue;
        if (c->links->sibling) *last++ = c->links->sibling.get();
        if (c->links->child) *last++ = c->links->child.get();
    }
    return 1;
}
int visit_all_objects(VisitGraphic visit, void* context) {
    if (!pool(kObjects)) return 1;
    for (Link* l = pool(kObjects)->used.first.get(); l;) {
        Link* const next = l->next.get();
        if (!visit.at_depth(24, element(l), context)) return 0;
        l = next;
    }
    return 1;
}

// ---- matrices ----------------------------------------------------------------------------------------------------------------------------
void find_world(GraphicObject* o, const PartPose* parent) {
    if (!parent) o->world = o->matrix;
    else if (o->unknown_04[0] & kFixedToParent) o->world = parent->matrix;
    else multiply(&o->world, o->matrix, parent->matrix);
    if (o->unknown_04[0] & kMirrored) mirror_x_axis(&o->world, &o->world);
    SingleBody* const s = single_body(o);
    if (!s || !s->body || port::virtual_call<uint32_t>(original::motion_of(s->body.get()), 2) != uint32_t(Motion::Keyframed)) return;
    if (s->unknown_04) s->follow(1, 0);
}
int find_world_of_child(GraphicObject* o, const PartPose* parent) {
    find_world(o, parent);
    visit_children(o, VisitGraphic{0x42ee40}, &o->matrix); // the function itself
    return 1;
}
void hand_down(GraphicObject* o) {
    if (!(o->flags & kMatrixIsOld)) return;
    o->flags &= ~kMatrixIsOld;
    find_world(o, nullptr);
    visit_children(o, VisitGraphic{0x42ee40}, &o->matrix); // find_world_of_child()
}
void set_matrix(GraphicObject* o, const Matrix* m) {
    o->matrix = *m;
    object_moved(topmost(o));
}
Matrix* world_to_object(const GraphicObject* o) {
    uint32_t& next = ref<uint32_t>(kNextInverse);
    Matrix* const to = &ref<Matrix>(kInverses + next * sizeof(Matrix));
    next = (next + 1) & 15;
    return invert_rigid(to, &o->world);
}
void object_moved(GraphicObject* o) {
    if (!(o->unknown_1c & kUsersMask)) return;
    if (!(o->flags & kNeverListed)) {
        bool listed = false;
        if (o->flags & kIsOld) for (int32_t i = 0; i < moved()->count && !listed; ++i) listed = moved()->items.get()[i].value == guest::to_guest(o);
        if (!listed) append(moved(), o);
    }
    o->flags = (o->flags & 0x73ffffff) | kIsOld | kMatrixIsOld;
}
void bring_up_to_date(GraphicObject* o) {
    if (!(o->flags & kIsOld)) return;
    hand_down(o);
    find_place_in_level(o);
    o->flags &= ~kIsOld;
}
void update_moved_objects() {
    while (moved()->count) {
        moved()->current = 0;
        auto* const o = static_cast<GraphicObject*>(moved()->items.get()[0].get());
        if (!o) return;
        bring_up_to_date(o);
        remove_current(moved());
    }
    moved()->current = -1;
}
int update_moved(void*) { update_moved_objects(); return 1; }
void* bring_up_to_date_for_camera(GraphicObject* o) {
    bring_up_to_date(o);
    return port::Original<void*(void*, const Vector*)>{"xmen", 0x45c850, port::Convention::Cdecl}(ptr(ref<addr>(original::kDrawingCamera)), &o->middle);
}

// ---- boxes and places in the level -------------------------------------------------------------------------------------------------------
void find_box_at(GraphicObject* o, const Matrix* world) {
    if (o->unknown_04[0] & kBoxFollows) return;          // the bones have made it
    box_around(&o->box, world, &own_box(o));
    for (float Vector::*c : {&Vector::x, &Vector::y, &Vector::z}) {
        o->box.low.*c = o->box.low.*c - kMargin;
        o->box.high.*c = o->box.high.*c + kMargin;
    }
}
int find_whole_box(GraphicObject* o, void*) {
    const AlignedTemporary<Matrix> place;
    *place = o->world;
    Vector& at = place->row[3];
    at.x = o->origin[0] + at.x;
    at.y = o->origin[1] + at.y;
    at.z = o->origin[2] + at.z;
    find_box_at(o, &*place);
    const Vector m = middle_of(o->box.low, o->box.high);
    o->middle.x = m.x; o->middle.y = m.y; o->middle.z = m.z;
    o->middle.w = radius_of(o->box.high, m);
    if (o->links && o->links->child) visit_children(o, VisitGraphic{0x42d2f0}, nullptr); // the function itself
    return 1;
}
void thicken(Box* b) {                                   // what is flat
    for (float Vector::*c : {&Vector::x, &Vector::y, &Vector::z}) {
        const float size = float(x87(b->high.*c) - b->low.*c);
        if (!(kThin >= __builtin_fabsf(size))) continue;
        b->low.*c = b->low.*c - kThickness;
        b->high.*c = b->high.*c + kThickness;
    }
}
void find_box(GraphicObject* o) {
    if (!o->unknown_0c) return;
    find_box_at(o, &o->world);
    const Box& own = own_box(o);
    const Vector m = middle_of(own.low, own.high);       // within the object, until it moves
    o->middle.x = m.x; o->middle.y = m.y; o->middle.z = m.z;
    o->middle.w = radius_of(own.high, m);
    thicken(&o->box);
    if (!(o->middle.w > kSmallest)) o->middle.w = kSmallest;
}
void find_place_in_level(GraphicObject* o) {
    const port::Temporary<SectorRange> before, after;
    sectors_of(&*before, &o->box);
    find_whole_box(o, nullptr);
    sectors_of(&*after, &o->box);
    if (std::memcmp(&*before, &*after, sizeof(SectorRange)) != 0) {
        put_into_sectors(o, 0, &*before);
        put_into_sectors(o, 1, &*after);
    }
    if (o->unknown_04[0] & kNoZone) return;
    const Vector& at = o->world.row[3];
    const uint32_t cell = uint16_t(int32_t(at.x * kCell)) | uint32_t(uint16_t(int32_t(at.z * kCell))) << 16;
    if (cell == o->unknown_14) return;
    o->unknown_14 = cell;
    o->unknown_04[1] = guest::to_guest(zone_of(&o->box, ptr<const Zone>(o->unknown_04[1])));
}

// ---- how it looks ------------------------------------------------------------------------------------------------------------------------
void set_detail(GraphicObject* o, uint8_t detail) {
    o->unknown_1c = (o->unknown_1c & ~kDetail) | (detail & kDetail);
    for (uint32_t i = 0; i < kPasses; ++i) {
        ref<uint32_t>(guest::to_guest(o) + 0x140 + i * 0x20) = 0;
        ref<uint32_t>(guest::to_guest(o) + 0x148 + i * 0x20) = kNothing;
    }
    const GeometryFile* const g = geometry_of(o);
    const PointerArray* const all = g ? ptr<PointerArray>(g->details) : nullptr;
    o->geometry.value = all && detail < all->count ? all->items.get()[detail].value : 0;
}
int set_visible(GraphicObject* o, uint32_t visible) {
    o->flags = (o->flags & ~kVisible) | (visible & kVisible);
    return 1;
}
uint32_t show(GraphicObject* o, uint32_t visible, uint32_t with_children) {
    const uint32_t before = o->flags & kVisible;
    if (with_children) visit_tree(o, VisitGraphic{0x42f160}, ptr(visible)); // set_visible()
    else set_visible(o, visible);
    return before;
}
uint32_t is_visible(const GraphicObject* o) { return o->flags & kVisible; }
const char* text_of(const GraphicObject* o) { return o->text; }
uint32_t exchange_default_mode(uint32_t mode) { return std::exchange(ref<uint32_t>(kDefaultMode), mode); }
void set_mode_of(GraphicObject* o, uint32_t mode) { set_mode(o, mode); }
void set_bit_18(GraphicObject* o, uint32_t on) { o->unknown_04[0] = (o->unknown_04[0] & ~0x40000u) | (on & 1) << 18; }
void set_kind_15(GraphicObject* o, uint32_t all) {
    uint32_t& v = o->unknown_04[0];
    v = (v & ~0x38000u) | (all ? 0x18080 : 0);
}
void set_kind_15_to(GraphicObject* o, uint32_t kind) {
    uint32_t& v = o->unknown_04[0];
    v = kind == 3 ? (v & 0xfffdffff) | 0x18080 : (v & ~0x38000u) | (kind << 15 & 0x38000);
}
void mirror_x(Matrix* to, const Matrix* from) {           // the x of every row
    if (to != from) *to = *from;
    for (int i = 0; i < 3; ++i) to->row[i].x = to->row[i].x * -1.0f;
}
} // namespace xmn::zge
