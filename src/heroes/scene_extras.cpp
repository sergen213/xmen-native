#include "heroes/scene_extras.h"
#include "heroes/hero.h"
#include "heroes/original.h"
#include "world/aiming.h"
#include "world/geometry.h"
#include "world/original_sound.h"
#include "world/physics_original.h"
#include "zge/cloth.h"
#include "zge/drawable.h"
#include "zge/geometry.h"
#include "zge/graphic_object.h"
#include "zge/material.h"
#include "zge/math.h"
#include "zge/memory.h"
#include "zge/properties.h"
#include "zge/runtime_types.h"
#include "zge/scene.h"
#include "zge/text_table.h"

namespace xmn::heroes {
namespace {
using namespace original;
constexpr addr kShaderCopyTable = 0x7cde0c, kShaderCopyPool = 0x8d8368, kOpacityTable = 0x7cde1c, kOpacityPool = 0x8d838c, kVibrateTable = 0x7cf93c,
    kVibratePool = 0x8d887c, kRespawnTable = 0x7ce080, kRespawnPool = 0x8d84ac, kCutPointTable = 0x7ce04c, kCutPointPool = 0x8d8488,
    kCutLinkTable = 0x7ce00c, kCutLinkPool = 0x8d8464, kFollowSplineTable = 0x7cddb0, kFollowSplinePool = 0x8d8320, kFollowerTable = 0x7cdda4,
    kEndedFollowerTable = 0x7cdd98, kFollowerPool = 0x8d8344;

// What every one of these events has first.
struct Start { uint32_t name; float frame; };
Start start_of(const Attributes& a) {
    const uint32_t name = a.name("event");
    return {name, a.number("frame")};
}
template <class E> E* make(addr pool, addr table, const SceneTrack* t, const Start& s) {
    E* const e = static_cast<E*>(take_from_scene_pool(pool));
    e->start(table, t, s.frame, s.name);
    return e;
}
uint32_t node_of(const SceneInstance* s, const SceneEvent* e) { return s->objects ? s->objects.get()[e->track->object] : 0; }
zge::GraphicObject* graphic_of(uint32_t node) { return guest::ptr<zge::GraphicObject>(world::mesh_of_model(guest::ptr<zge::SceneObject>(node))); }
// The material with this name among those of the model's first detail.
const void* material_named(const zge::GraphicObject* model, uint32_t name) {
    const zge::Detail* const detail = zge::detail_of(model->geometry.get(), 0);
    const zge::Mesh* const mesh = guest::ptr<zge::Mesh>(zge::mesh_of(detail->uses[0].get()));
    return zge::find_material(static_cast<const zge::MaterialSet*>(zge::material_set(mesh, 0)), name);
}
}

ShaderCopyEvent* make_shader_copy(const SceneTrack* t, uint32_t node) {
    const Attributes a(node);
    const Start s = start_of(a);
    const uint32_t object_from = a.name("objectFrom"), from = a.name("materialFrom"), to = a.name("materialTo", from);
    ShaderCopyEvent* const e = make<ShaderCopyEvent>(kShaderCopyPool, kShaderCopyTable, t, s);
    e->object_from = object_from, e->material_from = from, e->material_to = to;
    return e;
}
void ShaderCopyEvent::fire(SceneInstance* s) {
    const port::Temporary<uint32_t> node;
    *node = 0;
    port::virtual_call<void>(s, 16, object_from, &*node, 0u);
    const zge::GraphicObject* const source = graphic_of(*node);
    const void* const from = source ? material_named(source, material_from) : nullptr;
    zge::GraphicObject* const target = graphic_of(s->objects.get()[track->object]);
    const void* const to = target ? material_named(target, material_to) : nullptr;
    if (from && to) target->fade = source->fade;
}
OpacityEvent* make_opacity(const SceneTrack* t, uint32_t node) {
    const Attributes a(node);
    const Start s = start_of(a);
    float opacity = a.number("opacity");
    opacity = opacity > 1 ? 1 : opacity < 0 ? 0 : opacity;
    OpacityEvent* const e = make<OpacityEvent>(kOpacityPool, kOpacityTable, t, s);
    e->opacity = opacity;
    return e;
}
void OpacityEvent::fire(SceneInstance* s) {
    const uint32_t node = node_of(s, this);
    if (!node) return;
    if (zge::GraphicObject* const model = graphic_of(node)) {
        zge::show(model, 1, 1);
        model->fade = opacity;
    }
}
void fade_opacity(world::IceShaderEvent* e, SceneInstance* s) {
    const uint32_t node = s->objects ? s->objects.get()[guest::ref<SceneTrack>(e->track).object] : 0;
    if (!node) return;
    zge::GraphicObject* const model = graphic_of(node);
    if (!model) return;
    zge::show(model, 1, 1);
    const port::Temporary<PictureFadeOrder> order;
    *order = {keep(reinterpret_cast<uint8_t*>(model)), e->seconds, e->from, e->to};
    add_picture_fade(&*order);
}

VibrateEvent* make_vibrate(const SceneTrack* t, uint32_t node) {
    const Attributes a(node);
    const Start s = start_of(a);
    const float left = a.number("leftSpeed"), right = a.number("rightSpeed"), seconds = a.number("length");
    VibrateEvent* const e = make<VibrateEvent>(kVibratePool, kVibrateTable, t, s);
    e->left = left, e->right = right, e->seconds = seconds;
    return e;
}
void VibrateEvent::fire(SceneInstance*) {
    constexpr uint8_t kVibrates = 0x20;
    static const float kLeft = 32000, kRight = 50000, kMilliseconds = 1000;
    const PadSettings& pad = pads()[0];
    if (!(pad.flags & kVibrates)) return;
    const auto whole = [](float v, float by) { return uint32_t(zge::whole_towards_zero(x87(v) * by)); };
    const uint32_t milliseconds = whole(seconds, kMilliseconds), strong = whole(right, kRight), weak = whole(left, kLeft);
    vibrate(pad.device, weak, strong, milliseconds, 0);
}

RespawnEvent* make_respawn(const SceneTrack* t, uint32_t node) {
    const Attributes a(node);
    const Start s = start_of(a);
    const uint32_t point = a.name("spawnpoint"), text = a.name("text"), heals = a.flag("resethealth");
    RespawnEvent* const e = make<RespawnEvent>(kRespawnPool, kRespawnTable, t, s);
    e->point = point, e->text = text, e->heals = heals;
    return e;
}
void RespawnEvent::fire(SceneInstance* s) {
    constexpr uint32_t kSpawnPoint = 0x5846be, kHeroKind = 0x8fc405c;
    const uint32_t node = node_of(s, this);
    if (!node) return;
    auto* const entity = guest::ptr<Entity>(entity_of_model(node));
    const zge::ScenePoint* const at = zge::find_place(kSpawnPoint, point, 0);
    if (port::virtual_call<uint32_t>(entity, 8, kHeroKind, 0u)) {
        auto* const hero = static_cast<Hero*>(entity);
        hero->respawn_with(&at->place, &at->turn, guest::to_guest(zge::text(text)));
        if (heals) hero->set_health(float(hero->health.maximum()));
        return;
    }
    port::virtual_call<void>(entity, 2, &at->place);
    port::virtual_call<void>(entity, 4, &at->turn);
}

CutPointEvent* make_cut_point(const SceneTrack* t, uint32_t node) {
    const Attributes a(node);
    const Start s = start_of(a);
    const uint32_t point = a.name("point");
    CutPointEvent* const e = make<CutPointEvent>(kCutPointPool, kCutPointTable, t, s);
    e->point = point;
    return e;
}
namespace {
constexpr uint32_t kCloth = 0x88;                  // of a curtain
zge::Cloth* cloth_of(uint32_t node) {
    void* const curtain = zge::dynamic_cast_to(guest::ptr(entity_of_model(node)), kEntityType, world::original::kCurtainType);
    return curtain ? guest::ptr<zge::Cloth>(guest::ref<uint32_t>(guest::to_guest(curtain) + kCloth)) : nullptr;
}
}
void CutPointEvent::fire(SceneInstance* s) {
    const uint32_t node = node_of(s, this);
    if (!node) return;
    zge::Cloth* const cloth = cloth_of(node);
    if (!cloth) return;
    zge::ClothConstraint* previous_constraint = nullptr;
    for (zge::ClothConstraint* c = cloth->constraints.get(); c;) {
        bool holds = false;
        if (c->kind == zge::ClothConstraint::Distance || c->kind == zge::ClothConstraint::Offset) holds = c->a->id == point || c->b->id == point;
        else if (c->kind == zge::ClothConstraint::Fixed || c->kind == zge::ClothConstraint::ToBone) holds = c->a->id == point;
        if (holds) {
            zge::remove_constraint(cloth, c);
            c = previous_constraint ? previous_constraint->next.get() : cloth->constraints.get();
        } else {
            previous_constraint = c;
            c = c->next.get();
        }
    }
    zge::ClothBone* previous = nullptr;
    for (zge::ClothBone* bone = cloth->bones.get(); bone;) {
        if (bone->from->id != point && bone->to->id != point) {
            previous = bone;
            bone = bone->next.get();
            continue;
        }
        zge::ClothBone* const next = bone->next.get();
        if (!previous) cloth->bones = bone->next;
        zge::engine_heap().release(bone);
        if (previous) previous->next = keep(next);
        bone = next;
    }
    zge::ClothPoint* const found = zge::find_point(cloth, point);
    if (!found) return;
    if (const addr body = found->body) {
        // Out of the world, without the link back to its owner, and our hold on it is given up.
        const port::Temporary<std::array<uint32_t, 2>> old;
        world::original::remove_body(zge::physics_world(), old->data(), body);
        world::original::take_body_property(body, old->data(), 1);
        world::original::remove_user(body);
    }
    found->body = 0;
    zge::remove_point(cloth, found);
}
CutLinkEvent* make_cut_link(const SceneTrack* t, uint32_t node) {
    const Attributes a(node);
    const Start s = start_of(a);
    const uint32_t point = a.name("point1"), other = a.name("point2");
    CutLinkEvent* const e = make<CutLinkEvent>(kCutLinkPool, kCutLinkTable, t, s);
    e->point = point, e->other = other;
    return e;
}
void CutLinkEvent::fire(SceneInstance* s) {
    const uint32_t node = node_of(s, this);
    if (!node) return;
    zge::Cloth* const cloth = cloth_of(node);
    if (!cloth) return;
    for (zge::ClothConstraint* c = cloth->constraints.get(); c; c = c->next.get()) {
        if (c->kind == zge::ClothConstraint::Distance && (c->a->id == point || c->b->id == point) && c->b->id == other) {
            zge::remove_constraint(cloth, c);
            return;
        }
    }
}

FollowSplineEvent* make_follow_spline(const SceneTrack* t, uint32_t node) {
    const Attributes a(node);
    const Start s = start_of(a);
    const float speed = a.number("speed"), offset = a.number("offsetdistance");
    FollowSplineEvent* const e = make<FollowSplineEvent>(kFollowSplinePool, kFollowSplineTable, t, s);
    e->speed = speed, e->offset = offset;
    return e;
}
void FollowSplineEvent::fire(SceneInstance* s) {
    const uint32_t node = node_of(s, this);
    if (!node) return;
    auto* const f = static_cast<SplineFollower*>(take_from_scene_pool(kFollowerPool));
    f->curve = s->extra;
    f->start = frame;
    f->speed = speed;
    f->table = kFollowerTable;
    f->offset = offset;
    f->node = node;
    zge::push_back(&s->procedures, &f->link);
}
SplineFollower* SplineFollower::destroy(SplineFollower* f, uint32_t with_memory) {
    f->table = kEndedFollowerTable;
    if (with_memory & 1) return_to_scene_pool(kFollowerPool, f);
    return f;
}
int SplineFollower::update(SplineFollower* f, uint32_t, float frame) {
    if (!f->node) return 0;
    void* const curve = guest::ptr(f->curve);
    const float moved = float((x87(frame) - f->start) * f->speed + f->offset);
    const x87 part = moved / port::virtual_call<x87>(curve, 6);
    const float along = part > 1 ? 1.0f : float(part);
    const port::Temporary<world::Vec> place, ahead;
    port::virtual_call<void>(curve, 5, along, &*place, &*ahead);
    const port::Temporary<world::Matrix> axes;
    world::basis_along(&*axes, &*ahead);
    // The curve leads upwards: forward becomes what was up.
    const world::Vec up = axes->up;
    axes->up.x = -axes->forward.x, axes->up.y = -axes->forward.y, axes->up.z = -axes->forward.z;
    axes->forward.x = up.x, axes->forward.y = up.y, axes->forward.z = up.z;
    const port::Temporary<zge::Quaternion> turn;
    *turn = zge::quaternion_of(reinterpret_cast<const zge::Matrix&>(*axes));
    auto* const object = guest::ptr<zge::SceneObject>(f->node);
    zge::move(object, reinterpret_cast<const zge::Vector*>(&*place));
    zge::turn(object, &*turn);
    return 1;
}
} // namespace xmn::heroes
