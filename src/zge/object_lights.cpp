#include "zge/object_lights.h"
#include "zge/level_grid.h"
#include "zge/light.h"
#include "zge/memory.h"
#include <cmath>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
constexpr addr kDirection = 0x4a91280;                  // the direction from one light, computed last
constexpr float kNearly = 0.01f, kPerFrame = 0.15f;
constexpr uint32_t kMoves = 8;                          // GraphicObject::flags: half of its size counts as distance
bool has_place(const Light* l) { return !std::isnan(l->place.x) && !std::isnan(l->place.y) && !std::isnan(l->place.z) && !std::isnan(l->place.w); }
bool shines_everywhere(const Light* l) { return l->kind == Light::Everywhere || l->kind == Light::Everywhere1; }
uint32_t groups_of(const GraphicObject* o) { return o->flags >> 10 & 0xffff; }
} // namespace

void create_lights(GraphicObject* o) {
    if (o->lights) return;
    auto* const l = static_cast<ObjectLights*>(operator_new(sizeof(ObjectLights)));
    *l = {};
    l->colour = {1.0f, 1.0f, 1.0f, 1.0f};
    o->lights = ptr_to(l);
}
ObjectLights* lights_of(GraphicObject* o) {
    create_lights(o);
    ObjectLights* const l = o->lights.get();
    const uint32_t frame = level_grid()->unknown_58;
    if (l->frame == frame) return l;
    l->frame = frame;
    l->count = lights_everywhere(l->lights, l->kMost, groups_of(o));
    l->count += lights_near(&o->box, l->lights + l->count, l->kMost - l->count, groups_of(o), nullptr, 0);
    return l;
}
void set_light_colour(GraphicObject* o, const Vector* v) {
    create_lights(o);
    Vector& to = o->lights->colour;
    to.x = v->x; to.y = v->y; to.z = v->z;
}
int forget_lights(GraphicObject* o, void*) {
    if (o->lights) o->lights->frame = 0;
    return 1;
}
void find_strength(uint32_t i, const Light* light, const Vector* place, const GraphicObject* o, ObjectLights* l) {
    if (shines_everywhere(light)) { l->strengths[i] = 1.0f; return; }
    if (!has_place(light)) return;
    const float x = float(x87(place->x) - light->place.x), y = float(x87(place->y) - light->place.y);
    const x87 far = x87(place->z) - light->place.z;
    const float z = float(far);
    float distance = float(square_root(far * z + x87(y) * y + x87(x) * x));
    if (distance <= 0) distance = float(square_root(x87(3)));  // the original gives a zero vector the direction (1, 1, 1), and takes its length
    if (o->flags & kMoves) {
        distance = distance - o->middle.w * 0.5f;
        if (!(distance > 0)) distance = 0;
    }
    l->strengths[i] = 1.0f - distance / light->radius;
}
void find_strengths(GraphicObject* o) {
    ObjectLights* const l = o->lights.get();
    if (l) for (uint32_t i = 0; i < l->kMost; ++i) if (l->lights[i]) find_strength(i, l->lights[i].get(), &o->middle, o, l);
}
// From the light to the object, in memory of its own; it becomes the main light. 0: the light has no place, or stands in it.
Vector* direction_from(const Vector* middle, const Light* light, ObjectLights* l, uint32_t i) {
    if (!has_place(light)) return nullptr;
    auto& v = ref<Vector>(kDirection);
    v.x = light->place.x - middle->x;
    v.y = light->place.y - middle->y;
    v.z = light->place.z - middle->z;
    const float square = v.z * v.z + v.y * v.y + v.x * v.x;
    if (square == 0) return nullptr;
    const float factor = 1.0f / float(square_root(square)); // of the rounded sum, unlike normalize()
    v.x = v.x * factor; v.y = v.y * factor; v.z = v.z * factor;
    v.w = l->strengths[i];
    l->main.value = guest::to_guest(light);
    return &v;
}
Vector* light_direction(GraphicObject* o) {
    ObjectLights* const l = o->lights.get();
    if (!l) return nullptr;
    const Vector* const middle = &o->world.row[3];
    const Vector* from = nullptr;
    if (l->main) {
        for (uint32_t i = 0; i < l->kMost && !from; ++i) if (l->lights[i] && l->lights[i].value == l->main.value) from = direction_from(middle, l->lights[i].get(), l, i);
        l->main = {};
    }
    for (uint32_t i = 0; i < l->kMost && !from; ++i) if (l->lights[i] && !shines_everywhere(l->lights[i].get())) from = direction_from(middle, l->lights[i].get(), l, i);
    if (!from) return &l->direction;
    Vector& d = l->direction;
    if (d.x != from->x || d.y != from->y || d.z != from->z) {
        d.x = d.x + from->x * 0.5f;
        d.y = d.y + from->y * 0.5f;
        d.z = d.z + from->z * 0.5f;
        normalize(&d, &d);
    }
    if (!(d.w >= from->w - kNearly) || !(from->w + kNearly >= d.w)) d.w = (from->w - d.w) * kPerFrame + d.w;
    return &d;
}
void shadow_direction(Vector* to, GraphicObject* o) {
    if (o->lights && !o->lights->frame) lights_of(o);
    find_strengths(o);
    *to = {};
    if (const Vector* const d = light_direction(o)) {
        to->x = d->x * d->w * 3.0f + to->x;
        to->z = d->z * d->w * 3.0f + to->z;
    }
    to->y = to->y - 5.0f;
}
} // namespace xmn::zge
