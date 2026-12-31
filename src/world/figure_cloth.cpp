#include "world/figure_cloth.h"
#include "zge/text.h"
#include "zge/cloth.h"
#include "zge/model.h"
#include <cstdio>

namespace xmn::world {
namespace {
namespace old = original;
}
Cloth* Cloth::construct(Cloth* c) {
    *c = {};
    return c;
}
void Cloth::destruct(Cloth* c) { if (c->figure) zge::destroy_cloth(c->figure.get()); }
void Cloth::open(Cloth* c, const char* name, addr model, addr asset) {
    zge::Cloth* const figure = zge::make_cloth(guest::ptr<zge::SceneObject>(model), asset, zge::name_hash(0, name));
    c->figure = to_ptr(figure);
    if (!figure) return;
    c->state = Made;
    zge::prepare_cloth(figure);
    zge::ClothPoint* const points = figure->points.get();
    zge::settle_cloth(figure);
    for (zge::ClothPoint* point = points; point; point = point->next.get()) {
        if (point->fixed == 1) continue;
        point->force.y = point->mass * x87(10);            // its weight
        for (zge::ClothHull* h = figure->hulls.get(); h; h = h->next.get())
            for (zge::ClothPlane* p = h->planes.get(); p; p = p->next.get()) {
                zge::place_cloth_plane(figure, p);
                // A point that is behind a side from the start is not pushed out through it.
                if (x87(point->place.z) * p->normal.z + x87(point->place.y) * p->normal.y + x87(point->place.x) * p->normal.x - p->distance < 0)
                    p->exempt[p->exempt_count++] = to_ptr(point);
            }
    }
    zge::settle_cloth(figure);
    zge::set_cloth_iterations(figure, 2);
}
void Cloth::update(Cloth* c, float dt) {
    zge::Cloth* const figure = c->figure.get();
    if (!figure) return;
    if (c->state == Made) {
        old::update_model(guest::to_guest(figure->object.get()));
        zge::settle_cloth(figure);
        c->state = Moves;
    }
    if (c->state == Moves) zge::simulate_cloth(figure, dt, 0, 0);
}
uint32_t count_cloths(addr, addr asset) {
    for (uint32_t count = 0;; ++count) {
        char name[0x20];
        std::snprintf(name, sizeof name, "PMFigure_AutoCloth%u", count);
        if (!zge::cloth_by_name(asset, zge::name_hash(0, name))) return count;
    }
}
void Cloth::reset(Cloth* c) {
    if (c->state == Moves) c->state = Made;
    if (c->state != Made) return;
    zge::update_model_of(guest::ptr<zge::SceneObject>(guest::ref<addr>(guest::to_guest(c->figure.get()) + 0x30)));
    zge::settle_cloth(c->figure.get());
    c->state = Moves;
}
} // namespace xmn::world
