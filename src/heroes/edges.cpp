// Edges of the level where Nightcrawler can appear. The files mark them; an octree finds those that are near.
#include "heroes/original.h"
#include "heroes/targets.h"
#include "zge/memory.h"

namespace xmn::heroes {
namespace {
using port::addr;
using namespace original;
const float kNothing = 9.99999975e-06f, kOne = 1, kHalf = 0.5f;
constexpr float kMost = 3.40282347e+38f;
struct EdgeTuning {
    static constexpr Tuning<float> least{0x8c78f4}, reach{0x8c8e50}, angle_weight{0x8c77c8}, least_upwards{0x8c7810}, most_height{0x8c77e0}, most_height_upwards{0x8c77f8};
};
x87 square_of(x87 x, x87 y, x87 z) { return z * z + y * y + x * x; }
x87 square_between(const Vector& a, const Vector& b) { return square_of(x87(a.x) - b.x, x87(a.y) - b.y, x87(a.z) - b.z); }
void set(Vector* to, const Vector& v) {
    to->x = v.x;
    to->y = v.y;
    to->z = v.z;
}
}

// ---- one edge ------------------------------------------------------------------------------------------------------------------------
Edge* Edge::construct(void*, const Vector* from_, const Vector* to_) {
    join_targets(reinterpret_cast<Targetable*>(this));
    table = kEdgeTable;
    set(&from, *from_);
    set(&to, *to_);
    middle.x = float((x87(to.x) - from.x) * kHalf + from.x);
    middle.y = float((x87(to.y) - from.y) * kHalf + from.y);
    middle.z = float((x87(to.z) - from.z) * kHalf + from.z);
    set(&place, middle);
    leave_targets(reinterpret_cast<Targetable*>(this)); // only this list knows it
    return this;
}
Edge* Edge::destroy(uint32_t release) {
    table = kTargetableTable;
    leave_targets(reinterpret_cast<Targetable*>(this));
    if (release & 1) return_to_pool(guest::ref<uint32_t>(kEdgePool), this);
    return this;
}
Vector* Edge::nearest(Vector* out, const Vector* line_from, const Vector* line_to) {
    const port::Temporary<float> along, along_line;
    if (closest_points(&from, &to, line_from, line_to, out, 0, &*along, &*along_line)) return out;
    const StackObject<Vector> back;
    back->x = float(x87(from.x) - to.x);
    back->y = float(x87(from.y) - to.y);
    back->z = float(x87(from.z) - to.z);
    if (zge::absolute(float(zge::square_root(square_of(back->x, back->y, back->z)))) < kNothing) set(out, from);
    else nearest_on_line(&from, &to, back.get(), line_from, out);
    return out;
}
x87 Edge::length() { return zge::square_root(zge::absolute(float(square_between(from, to)))) * kHalf; }

// ---- which of them -----------------------------------------------------------------------------------------------------------------------
// Gives the edge a score and puts it on the place of its direction when it is the best there.
uint32_t judge_edge(Edge* e, BestEdges* b) {
    static const float kScale = 4000, kNegativeNothing = -9.99999975e-06f;
    const EdgeQuery& q = *b->query;
    uint32_t side = 6;
    const auto judge = [&]() -> bool {
        const x87 whole = x87(q.reach) + e->half_length;
        if (whole * whole < square_between(e->middle, q.place)) return false;
        // What he holds on to must be near enough, too.
        auto* const held = port::virtual_call<Entity*>(q.hero.get(), 51);
        const x87 shorter = x87(q.reach) - kOne;
        const float reach = shorter < 0 ? 0 : float(shorter);
        Vector at{};
        if (held) {
            if (const Vector* const p = held->position()) set(&at, *p);
            const x87 r = x87(reach) + e->half_length;
            if (r * r < square_between(e->middle, at)) return false;
        }
        const StackObject<Vector> point;
        port::virtual_call<void>(e, 5, point.get(), &q.near, &q.far);
        const Vector* choice = point.get();
        if (held) {
            const x87 most = x87(reach) * reach;
            if (square_between(*point, at) > most) {
                if (square_between(e->place, at) > most) return false;
                choice = &e->place;
            }
        }
        float x, y, z, square;
        for (;; choice = &e->place) {
            x = float(x87(choice->x) - q.place.x);
            y = float(x87(choice->y) - q.place.y);
            z = float(x87(choice->z) - q.place.z);
            square = float(square_of(x, y, z));
            if (!(square > q.most_distance) && !(square < q.least_distance) && zge::absolute(float(x87(q.place.y) - choice->y)) < q.most_height) break;
            if (choice == &e->place) return false;
        }
        const uint32_t view = skeleton(port::virtual_call<uint32_t>(the_camera(), 6));
        const addr sector = sector_at(choice);
        if (const uint32_t seen = sectors_of(view); sector && seen)
            if (guest::ref<uint32_t>(sector + 4) == guest::ref<uint32_t>(kNoSector) || guest::ref<uint8_t>(sector + 0xc) & 0x10) return false;
        const float distance = float(zge::square_root(zge::absolute(square)));
        if (!(zge::absolute(distance) < kNothing)) {
            const x87 part = kOne / distance;
            x = float(part * x);
            y = float(part * y);
            z = float(part * z);
        }
        const float upwards = float(x87(z) * q.up.z + x87(y) * q.up.y + x87(x) * q.up.x);
        if (upwards < q.least_upwards || zge::absolute(upwards) > q.most_upwards) return false;
        const x87 ahead = x87(z) * q.direction.z + x87(y) * q.direction.y + x87(x) * q.direction.x;
        e->entry.score = float(((kOne - ahead - q.least_angle) * q.angle_weight + x87(distance) / q.reach * (x87(kOne) - q.angle_weight)) * kScale);
        set(&e->place, *point);
        const float ax = float(zge::absolute(x)), ay = float(zge::absolute(y)), az = float(zge::absolute(z));
        // The original mixes up two directions here: the second pair belongs to z, but asks for the sign of y.
        if (ax >= ay && ax >= az) side = !(x > kNothing) && x < kNegativeNothing;
        else if (az >= ay && az >= ax) side = 2 + (!(y > kNothing) && y < kNegativeNothing);
        else side = 4 + (!(z > kNothing) && z < kNegativeNothing);
        return true;
    };
    if (!judge()) e->entry.score = -1;
    if (e->entry.score < 0 || !(e->entry.score < b->limits[side])) return 1;
    b->limits[side] = b->best[side].score;
    if (b->limits[side] > e->entry.score) b->best[side] = e->entry;
    return 1;
}
void choose_edges(EdgeQuery* query, const Ptr<Edge>* edges, uint32_t count, Entries* to) {
    const port::Temporary<BestEdges> b;
    b->query = keep(query);
    for (uint32_t i = 0; i < 6; ++i) b->limits[i] = b->best[i].score = kMost;
    for (uint32_t i = 0; i < count; ++i) judge_edge(edges[i].get(), &*b);
    for (const TargetEntry& best : b->best) {
        if (!(best.score < kMost)) continue;
        if (to->count == int32_t(to->room & 0x3fffffff)) grow_array(to, 4);
        to->data.get()[to->count++] = {guest::to_guest(best.target.get()) + uint32_t(offsetof(Edge, entry))};
    }
}
void TeleportList::prepare() {
    static const float kStraight = 0.98480773f;
    if (locked & 1) return;
    EdgeQuery& q = query;
    chosen = {};
    set(&q.direction, wanted);
    const Vector& up = guest::ref<Vector>(kUp);
    const bool upwards = zge::absolute(float(x87(up.z) * wanted.z + x87(up.y) * wanted.y + x87(up.x) * wanted.x)) > kStraight;
    q.hero = hero;
    set(&q.place, hero->mover->place);
    set(&q.up, up);
    const float least = EdgeTuning::least, reach = EdgeTuning::reach;
    const auto along = [&](Vector* to, float way) {
        to->x = float(x87(way) * q.direction.x);
        to->y = float(x87(way) * q.direction.y);
        to->z = float(x87(way) * q.direction.z);
        to->x = float(x87(to->x) + q.place.x);
        to->y = float(x87(to->y) + q.place.y);
        to->z = float(x87(to->z) + q.place.z);
    };
    along(&q.near, least);
    along(&q.far, reach);
    q.least_angle = -0.5f;
    q.most_upwards = upwards ? kMost : kStraight;
    q.least_upwards = upwards ? float(EdgeTuning::least_upwards) : -kMost;
    q.least_distance = upwards ? 0 : float(x87(least) * least);
    q.most_height = upwards ? EdgeTuning::most_height_upwards : EdgeTuning::most_height;
    q.reach = reach;
    q.most_distance = float(x87(reach) * reach);
    q.angle_weight = EdgeTuning::angle_weight;

    constexpr uint32_t kMostEdges = 0x800;
    struct Room { Ptr<Edge> edges[kMostEdges], work[kMostEdges]; };
    const port::Temporary<Room> room;
    const StackObject<zge::Box> box;
    box->low = {float(x87(q.place.x) - reach), float(x87(q.place.y) - reach), float(x87(q.place.z) - reach), 0};
    box->high = {float(x87(reach) + q.place.x), float(x87(reach) + q.place.y), float(x87(reach) + q.place.z), 0};
    const uint32_t count = tree->find(reinterpret_cast<const zge::OctreeBox*>(box.get()), reinterpret_cast<uint32_t*>(&room->work[0]), reinterpret_cast<uint32_t*>(&room->edges[0]), kMostEdges);
    choose_edges(&q, &room->edges[0], count, &found);
}

// ---- the list -----------------------------------------------------------------------------------------------------------------------------
void TeleportList::choose() {
    Edge* const best = port::virtual_call<Edge*>(this, 13, 0u);
    if (!best) return;
    const Vector& mine = hero->mover->place;
    const StackObject<NearestHit> hit;
    hit->begin(NearestHit::kWall);
    const StackObject<Ray> ray;
    ray->filters[0] = 0;
    ray->filter = 0xf;
    ray->from = {mine.x, float(x87(mine.y) - float(eye_height)), mine.z, 0};
    ray->to = {best->place.x, best->place.y, best->place.z, 0};
    cast_ray(physics(), ray.get(), hit.get());
    if (hit->what || locked & 1) return;
    chosen = keep(best);
    set(&chosen_place, best->place);
    // Meant to be the square of a distance to him; but of his place only the height is set, the other two are what lay on the stack.
    unset_height = port::undefined_number();
    port::garbage(&unset_height, 4);
}
TeleportList* TeleportList::construct_for(Nightcrawler* n) {
    construct(kTeleportListTable);
    locked &= ~1u;
    hero = keep(n);
    chosen = {};
    set_only_b0 = 0;
    guest::ref<uint32_t>(kEdgeListener) = add_level_listener(1, kLevelChanged, this, 0x3f, kTeleportFile, 0x3f);
    auto* const room = static_cast<zge::Octree*>(zge::operator_new(sizeof(zge::Octree)));
    tree = keep(room ? room->construct() : nullptr);
    const float* const level = size_of_level();
    const float larger = level[1] > level[2] ? level[1] : level[2], smaller = level[1] < level[2] ? level[1] : level[2];
    tree->create(smaller > level[4] ? level[4] : smaller, larger < level[4] ? level[4] : larger, 0.3f, 6, 0x800);
    return this;
}
void TeleportList::end() {
    table = kTeleportListTable;
    if (zge::Octree* const t = tree.get()) {
        t->end();
        zge::operator_delete(t);
    }
    tree = {};
    remove_level_listener(guest::ref<uint32_t>(kEdgeListener));
    guest::ref<uint32_t>(kEdgeListener) = 0;
    destroy();
}
TeleportList* TeleportList::delete_list(uint32_t release) {
    end();
    if (release & 1) zge::operator_delete(this);
    return this;
}
void TeleportList::add(const void* box, Edge* e) {
    tree->add(static_cast<const zge::OctreeBox*>(box), 0, guest::to_guest(e));
}

// ---- the level ------------------------------------------------------------------------------------------------------------------------------
void make_edges() {
    const Frame frame = Frame::plain(0);           // the tree keeps padding of the boxes
    frame.next_call(5);
    guest::ref<uint32_t>(kEdgePool) = make_pool(sizeof(Edge), 0x200, 0, 0, kDeleteEdge);
    frame.next_call(8);
    for_all_scenes(kCollectOfLevel, guest::ref<uint32_t>(guest::to_guest(the_hero()) + 0xf74), 0);
}
void end_edges() {
    destroy_pool(guest::ref<uint32_t>(kEdgePool));
    guest::ref<uint32_t>(kEdgePool) = 0;
}
uint32_t delete_edge(void* e) {
    if (e) port::virtual_call<void>(e, 0, 1u);
    return 1;
}
uint32_t collect_edges_of_level(uint32_t scene, TeleportList* list) {
    Frame::plain(0).next_call(3);
    for_all_nodes(scene, kCollect, list);
    return 1;
}
uint32_t collect_edges(uint8_t* node, TeleportList* list) {
    constexpr uint32_t kEdge = 0xd, kLedge = 5, kEdge1 = 0x63, kEdge2 = 0x64;
    const Frame frame = Frame::aligned(0x70);
    const addr at = guest::to_guest(node);
    frame.next_call(1);
    if (!is_mesh_node(node)) return 1;
    if (const addr pose = guest::ref<uint32_t>(at + 0x194); !pose || !guest::ref<uint32_t>(pose + 8)) {
        frame.next_call(1);
        update_node(node);
    }
    const addr shape = guest::ref<uint32_t>(at + 0x18) + 4;
    if (shape == 0 || !(guest::ref<uint8_t>(shape) & 1)) return 1;
    const addr mesh = guest::ref<uint32_t>(shape + 4);
    frame.next_call(2);
    if (!mesh || !mesh_has(mesh, 1)) return 1;
    const uint32_t marks = guest::ref<uint32_t>(mesh + 0x67); // not aligned in the file
    if (!marks) return 1;
    const uint32_t points = guest::ref<uint32_t>(mesh + 0x6b);
    const auto locked = [&] { return guest::ref<uint8_t>(points + 0x54) & 1; };
    if (points && !locked()) {
        frame.next_call(1);
        lock_points(points, 0);
    }
    for (uint32_t i = 0; i < guest::ref<uint16_t>(marks + 0xe); ++i) {
        frame.next_call(2);
        const uint32_t mark = zge::property(marks, i);
        frame.next_call(5);
        const uint32_t line = zge::whole_property(mark, 4, 4);
        const auto marked = [&](uint32_t with) {
            frame.next_call(3);
            return zge::has_property(mark, 1, with);
        };
        frame.next_call(3);
        if (!mark || (zge::flag_property(mark, 2, kEdge) != kLedge && !marked(kEdge1) && !marked(kEdge2))) continue;
        addr* const ends = frame.local<addr>(0x18);
        frame.next_call(3);
        find_line(mesh, line, ends);
        Vector *const from = frame.local<Vector>(0x30), *const to = frame.local<Vector>(0x40);
        frame.next_call(6);
        read_point(mesh, guest::ref<uint16_t>(*ends), from);
        frame.next_call(9);
        read_point(mesh, guest::ref<uint16_t>(*ends + 2), to);
        const Matrix& m = guest::ref<Matrix>(at + 0x60);
        for (Vector* const v : {from, to}) {
            const auto part = [&](float Vector::* a) { return (m.row[0].*a * v->x + m.row[1].*a * v->y) + (m.row[2].*a * v->z + m.row[3].*a); };
            *v = {part(&Vector::x), part(&Vector::y), part(&Vector::z), part(&Vector::w)};
        }
        frame.next_call(1);
        void* const room = take_from_pool(guest::ref<uint32_t>(kEdgePool));
        Edge* e = nullptr;
        frame.inside(3, [&] { e = static_cast<Edge*>(room)->construct(node, from, to); });
        frame.next_call(0);
        e->half_length = float(port::virtual_call<x87>(e, 7));
        auto* const box = frame.local<zge::Box>(0x50);
        e->entry = {{guest::to_guest(e)}, -1};
        frame.next_call(2);
        start_box(box, &e->from);
        frame.next_call(4);
        widen_box(box, &e->to);
        frame.inside(2, [&] { list->add(box, e); });
    }
    if (points && !locked()) {
        frame.next_call(1);
        unlock_points(points, 0);
    }
    return 1;
}
void add_wall_hit(NearestHit* collector, Collidable* c, const RayHit* hit) {
    if (!(hit->distance < collector->hit.distance)) return;
    while (Collidable* const p = c->parent.get()) c = p;
    const uint32_t material = material_of(c);
    if (!material || lets_teleport(material)) return;
    collector->hit = *hit;
    collector->what = guest::to_guest(c);
    collector->least = 0;                          // the first one is enough
}
} // namespace xmn::heroes
