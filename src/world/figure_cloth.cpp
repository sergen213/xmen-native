#include "world/figure_cloth.h"
#include "zge/text.h"
#include <cstdio>

namespace xmn::world {
namespace {
namespace old = original;
// What a cloth may not go through, and the points of its strips.
struct Wall { uint32_t unknown_00[4], kind, unknown_14; float distance, unknown_1c; Vec normal; uint32_t unknown_30[9]; float reach; uint32_t unknown_58[26]; Ptr<Wall> next; };
struct Point { uint32_t unknown_00[16]; Vec place; float wall_distance; Ptr<Wall> walls[15]; uint32_t wall_count; Ptr<Point> next; };
struct Strip { uint32_t unknown_00; Ptr<Point> points; Ptr<Strip> next; };
struct Figure { uint32_t unknown_00[2]; Ptr<Wall> walls; uint32_t unknown_0c[5]; Ptr<Strip> strips; uint32_t unknown_24[3]; addr model; };
static_assert(offsetof(Wall, reach) == 0x54 && offsetof(Wall, next) == 0xc0 && offsetof(Point, wall_count) == 0x90 && offsetof(Point, next) == 0x94 && offsetof(Figure, strips) == 0x20 && offsetof(Figure, model) == 0x30);
Figure& parts(ClothFigure* f) { return *reinterpret_cast<Figure*>(f); }
}
Cloth* Cloth::construct(Cloth* c) {
    *c = {};
    return c;
}
void Cloth::destruct(Cloth* c) { if (c->figure) old::destroy_cloth(c->figure.get()); }
void Cloth::open(Cloth* c, const char* name, addr model, addr asset) {
    constexpr uint32_t kIgnored = 1;                       // kind of wall
    ClothFigure* const figure = old::create_figure_cloth(model, asset, zge::name_hash(0, name));
    c->figure = to_ptr(figure);
    if (!figure) return;
    c->state = Made;
    old::prepare_cloth(figure);
    Wall* const walls = parts(figure).walls.get();
    old::settle_cloth(figure);
    for (Wall* w = walls; w; w = w->next.get()) {
        if (w->kind == kIgnored) continue;
        w->reach = w->distance * x87(10);
        for (Strip* s = parts(figure).strips.get(); s; s = s->next.get())
            for (Point* p = s->points.get(); p; p = p->next.get()) {
                old::place_cloth_point(figure, guest::to_guest(p));
                if (x87(p->place.z) * w->normal.z + x87(p->place.y) * w->normal.y + x87(p->place.x) * w->normal.x - p->wall_distance < 0) p->walls[p->wall_count++] = to_ptr(w);
            }
    }
    old::settle_cloth(figure);
    old::set_cloth_stiffness(figure, 2);
}
void Cloth::update(Cloth* c, float dt) {
    ClothFigure* const figure = c->figure.get();
    if (!figure) return;
    if (c->state == Made) {
        old::update_model(parts(figure).model);
        old::settle_cloth(figure);
        c->state = Moves;
    }
    if (c->state == Moves) old::simulate_cloth(figure, dt, 0, 0);
}
uint32_t count_cloths(addr, addr asset) {
    for (uint32_t count = 0;; ++count) {
        char name[0x20];
        std::snprintf(name, sizeof name, "PMFigure_AutoCloth%u", count);
        if (!old::cloth_by_name(asset, zge::name_hash(0, name))) return count;
    }
}
} // namespace xmn::world
