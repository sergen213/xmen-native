#include "zge/scene_view.h"
#include "zge/graphic_object.h"
#include "zge/level.h"
#include "zge/math.h"
#include "zge/original.h"
#include "zge/scene_objects.h"
#include <utility>

namespace xmn::zge {
namespace {
using guest::ptr;
using guest::ref;
constexpr addr kDrawSectorInView = 0x4aa7d0;
constexpr uint32_t kFrameBits = 0x7ffffff, kLevelBits = 0xf0000000, kLevelShift = 28;
constexpr uint32_t kOnlyOneKind = 1;                    // Detail::kind() of those that fade out at the end of the last level

Camera* drawing_camera() { return ptr<Camera>(ref<addr>(original::kDrawingCamera)); }
void choose_for_tree(GraphicObject* o, uint32_t level) { visit_tree(o, VisitGraphic{original::kChooseDetailMesh}, ptr(level)); }
} // namespace

ViewOptions& view_options() {
    static ViewOptions options;
    return options;
}

uint32_t sphere_in_view(const Camera* c, const Vector* s) {
    const float radius = s->w, outside = 0.0f - radius;
    float distance[6];
    for (int i = 0; i < 6; ++i) {
        const Vector& p = c->planes[i + 1];
        distance[i] = ((p.z * s->z + p.y * s->y) + p.x * s->x) - p.w;
        if (outside > distance[i]) return i == 1 ? kOutsideView | kBehindSecondPlane : kOutsideView;
    }
    for (const float d : distance) if (radius > d) return kAcrossView;
    return kInsideView;
}

int32_t level_reaching(const Detail* d, float distance, float* beyond) {
    for (uint32_t i = d->first(), end = d->end(); i < end; ++i) {
        const float left = d->uses[i]->distance - distance;
        if (left > 0) {
            if (beyond) *beyond = left;
            return int32_t(i);
        }
    }
    return -1;
}

int32_t detail_for_distance(const Vector* place, const Detail* d, uint8_t* fade, float radius, float* beyond) {
    float left = 0;
    const int32_t level = level_reaching(d, place->z * view_options().detail_scale, &left);
    if (level < 0) return level;
    if (beyond) *beyond = left;
    if (!fade) return level;
    *fade = 0xff;
    if (uint32_t(level) + 1 == d->end() && 1.0f >= left - radius && d->kind() == kOnlyOneKind) {
        const float part = left / (radius + 1.0f);
        const float shown = part > 0 ? part : 0.0f;
        *fade = uint8_t(_mm_cvttss_si32(_mm_set_ss(float(x87(shown) * 255.0f))));
    }
    return level;
}

// ---- the sectors ---------------------------------------------------------------------------------------------------------
void draw_sector(Sector* s, const Zone* from, const Matrix* view, uint32_t previous) {
    // What the objects are handed to finds the stack as deep as in the original, and the level of detail where the original has it.
    const port::AlignedFrame locals(16, 0x30);
    int32_t& level = locals.at<int32_t>(0x28);          // the filter of an object gets its address
    const LevelGrid* const grid = level_grid();
    const uint32_t frame = grid->frame;
    if ((s->zone && from && is_left_out(s->zone.get())) || sphere_in_view(drawing_camera(), &s->middle) & kOutsideView) {
        if (s->drawn[look_index()] == previous && s->unknown_38) original::set_third_kind_seen(s->unknown_38.get(), 0);
        return;
    }
    if (s->drawn[look_index()] != previous) {           // so the third list is drawn in every other picture only, as in the original
        if (s->unknown_38) {
            original::set_third_kind_seen(s->unknown_38.get(), 1);
            original::draw_third_kind(s->unknown_38.get());
        }
        s->drawn[look_index()] = grid->frame;
    }
    if (!s->objects) return;
    for (auto* o = static_cast<GraphicObject*>(first_of(s->objects.get())); o; o = static_cast<GraphicObject*>(next_of(s->objects.get()))) {
        ObjectView& seen = view_of(o);
        if ((seen.drawn & kFrameBits) == frame) continue; // it is in other sectors as well
        seen.drawn = (frame & kFrameBits) | (seen.drawn & kLevelBits);
        const bool only_in_view = o->flags & GraphicObject::OnlyInView;
        if (only_in_view && !(o->flags & GraphicObject::Shown)) continue;
        if (o->zone && from && is_left_out(ptr<const Zone>(o->zone))) continue;
        uint32_t outside = bring_up_to_date_for_camera(o);
        if (only_in_view) {
            if (outside & kOutsideView) continue;
        } else if (!(o->flags & GraphicObject::Shown)) {
            outside = kOutsideView;                     // what is hidden still gets into the lists that care
        }
        seen.place = transform(*view, o->world.row[3]);
        level = detail_for_distance(&seen.place, o->detail.get(), &seen.alpha[2], o->middle.w, nullptr);
        if (level < 0) {
            if (only_in_view) continue;
            outside = kOutsideView;
        } else if (uint32_t(level) != seen.drawn >> kLevelShift) {
            port::call_at_depth(locals.depth(8));
            original::choose_detail_mesh(o, uint8_t(level));
        }
        if (const DrawFilter* const f = o->filter.get(); f && !f->allows.at_depth(locals.depth(12), o, &level, f->context)) continue;
        port::call_at_depth(locals.depth(12));
        original::put_into_lists(o, level, outside);
    }
}

int draw_sector_in_view(Sector* s, const SectorPass* pass) {
    const port::Deeper inner(16);                       // three arguments and the address to return to
    draw_sector(s, pass->from.get(), pass->view.get(), pass->previous);
    return 1;
}

// ---- what is in no sector ------------------------------------------------------------------------------------------------
void draw_everywhere() {
    const port::AlignedFrame locals(16, 0x10);
    Camera* const camera = drawing_camera();
    camera->derived |= 1u << Camera::InWorld;
    camera->derived |= 1u << Camera::View;
    const Zone* const from = camera->zone.get();
    sort_everywhere(camera);
    for (auto* o = static_cast<GraphicObject*>(first_of(objects_everywhere())); o; o = static_cast<GraphicObject*>(next_of(objects_everywhere()))) {
        if (o->flags & GraphicObject::Sky) {            // stays around the camera, at the height 0
            const Vector& at = camera->matrices[Camera::InWorld].row[3];
            Vector& to = o->matrix.row[3];
            to.x = at.x;
            to.y = at.y * 0.0f;
            to.z = at.z;
            set_matrix(o, &o->matrix);
            hand_down(o);
        } else {
            if (o->zone && from && is_left_out(ptr<const Zone>(o->zone))) continue;
            const uint32_t in = sphere_in_view(camera, &o->middle);
            if (in & kOutsideView && !(in & kBehindSecondPlane)) continue;
        }
        const Detail* const detail = o->detail.get();
        if (detail->count() > 1) {
            ObjectView& seen = view_of(o);
            seen.place = transform(camera->matrices[Camera::View], o->world.row[3]);
            const auto level = uint8_t(level_reaching(detail, seen.place.z * view_options().detail_scale, nullptr)); // none: 255
            if (level != seen.drawn >> kLevelShift) choose_for_tree(o, level);
        } else if (view_of(o).drawn & kLevelBits) {
            choose_for_tree(o, 0);
        }
        port::call_at_depth(locals.depth(12));
        original::put_into_lists(o, 0, 0);
    }
}

// ---- the level -----------------------------------------------------------------------------------------------------------
int draw_level() {
    LevelGrid* const grid = level_grid();
    if (!grid) return 1;
    Camera* const camera = drawing_camera();
    const uint32_t frame = ++grid->frame;
    camera->derived |= 1u << Camera::View;
    const uint32_t previous = std::exchange(camera->drawn_frame, frame);
    camera->derived |= 1u << Camera::InWorld;
    Zone* const zone = look_from(camera->zone.get(), &camera->matrices[Camera::InWorld].row[3], look_index());
    camera->zone = ptr_to(zone);
    if (!ref<uint32_t>(original::kWithoutEverywhere)) {
        const port::Deeper inner(32);                   // 12 bytes of locals, four registers, the address to return to
        draw_everywhere();
    }
    const port::Temporary<SectorPass> pass;
    *pass = {ptr_to(static_cast<const Zone*>(zone)), ptr_to(static_cast<const Matrix*>(&camera->matrices[Camera::View])), previous};
    visit_sectors_in_view(VisitItem{kDrawSectorInView}, &*pass);
    return 1;
}
} // namespace xmn::zge
