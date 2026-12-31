#include "zge/scene_view.h"
#include "effects/containers.h"
#include "effects/effect.h"
#include "effects/parts.h"
#include "effects/definitions.h"
#include "effects/original.h"
#include "heroes/hero.h"

namespace xmn::effects {
namespace old = original;
namespace {
template <class T> T* give_back(T* part, uint32_t how, zge::ClassPool& pool) {
    xmn::effects::destruct_part(part);
    if (how & 1) {
        *reinterpret_cast<zge::AnyPtr*>(part) = pool.unused;
        pool.unused = {guest::to_guest(part)};
    }
    return part;
}
constexpr uint32_t kGetMatrix = 12, kPlaceNow = 16, kLetGo = 18, kPlaceGiver = 20; // slots of an element
}
TransformPart* TransformPart::release(TransformPart* p, uint32_t how) { return give_back(p, how, *old::transform_parts); }
uint32_t GroupPart::argument(const GroupPart* p) { return p->unknown_34; }
GroupPart* GroupPart::release(GroupPart* p, uint32_t how) { return give_back(p, how, *old::group_parts); }
TargetPart* TargetPart::release(TargetPart* p, uint32_t how) {
    xmn::effects::destruct_part(p);
    if (how & 1) xmn::effects::release_part_memory(p);
    return p;
}

void TransformPart::join(TransformPart* p, PlaceGiver* parent) {
    if (parent->first_child) parent->first_child->previous = heroes::keep<Part>(p);
    p->next = parent->first_child;
    parent->first_child = heroes::keep<Part>(p);
    port::virtual_call<void>(p, 2, parent);
    old::make_element_of(p);
}
void TransformPart::draw(TransformPart* p, uint32_t with) {
    if (auto* const e = static_cast<heroes::TransformElement*>(p->element.get())) port::virtual_call<void>(e, kPlaceNow, &e->now, 0u);
    p->is_out_of_view = 1;
    port::virtual_call<void>(p, 7);
    old::draw_part(p, with);
}
void TransformPart::look_for_view(TransformPart* p) {
    const zge::Camera* const camera = zge::find_camera(0);
    bool outside = true;
    if (p->element) {
        const heroes::StackObject<Vector> ball;
        p->element->get_place(ball.get());
        ball->w = p->definition->reach;
        outside = xmn::zge::sphere_in_view(camera, ball.get()) == 1;
    }
    p->is_out_of_view = outside;
}

uint32_t TransformPlace::is_in_view(TransformPlace* p) { return !static_cast<TransformPart*>(p->part())->is_out_of_view; }
void TransformPlace::get_matrix(TransformPlace* p, Matrix* to, uint32_t a) {
    if (EffectElement* const e = p->part()->element.get()) port::virtual_call<void>(e, kGetMatrix, to);
    else port::virtual_call<void>(p->part()->giver.get(), 2, to, a);
}
void TransformPlace::get_place(TransformPlace* p, Vector* to, uint32_t a) {
    if (EffectElement* const e = p->part()->element.get()) e->get_place(to);
    else port::virtual_call<void>(p->part()->giver.get(), 3, to, a);
}
addr TransformPlace::matrix(TransformPlace* p, uint32_t a) {
    if (EffectElement* const e = p->part()->element.get()) return guest::to_guest(e->matrix());
    return port::virtual_call<addr>(p->part()->giver.get(), 4, a);
}
addr TransformPlace::where(TransformPlace* p, uint32_t a) {
    if (EffectElement* const e = p->part()->element.get()) return guest::to_guest(e->where());
    return port::virtual_call<addr>(p->part()->giver.get(), 5, a);
}
void TransformPlace::let_go(TransformPlace* p) {
    if (EffectElement* const e = p->part()->element.get()) port::virtual_call<void>(e, kLetGo);
}
addr TransformPlace::model(TransformPlace* p) {
    EffectElement* const e = p->part()->element.get();
    void* const giver = e ? port::virtual_call<void*>(e, kPlaceGiver) : nullptr;
    return giver ? port::virtual_call<addr>(giver, 11) : 0;
}
} // namespace xmn::effects
