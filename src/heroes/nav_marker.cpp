#include "heroes/nav_marker.h"
#include "heroes/geometry.h"
#include "heroes/original.h"
#include "zge/shapes.h"

namespace xmn::heroes {
using namespace original;
using namespace geometry;
namespace {
constexpr Tuning<float> kNearest{0x8d1128}, kFarthest{0x8d1140}, kScale{0x8d1158};
const float kDegrees = 0.00549316406f, kBinaryDegrees = 182.044449f, kBinaryAngle = 10430.3779f;
constexpr uint32_t kCorners = 3;
x87 half_of_view(GameCamera* view) {                  // degrees; the arrow keeps away from the edge
    static const float kEdge = 10, kNarrowest = 1, kWidest = 179, kHalf = 0.5f;
    const uint32_t angle = angle_of_camera(skeleton(view->model()));
    const x87 whole = x87(int32_t(int16_t(angle))) * kDegrees - kEdge;
    return (whole < kWidest ? whole > kNarrowest ? whole : x87(kNarrowest) : x87(kWidest)) * kHalf;
}
x87 along(const Vector& axis, float x, x87 y, x87 z) { return axis.x * x87(x) + axis.z * z + axis.y * y; }
float limited(float v, float least, float most) {
    const float below = v < most ? v : most;
    return below > least ? below : least;
}
}
NavMarker* NavMarker::create() {
    constexpr uint32_t kLine = 210, kAfterLevel = 0x3f;
    table = kNavMarkerTable;
    target = {};
    shown = 1;
    listener = add_level_listener(1, kDrawMarker, this, kAfterLevel, kNavMarkerSource, kLine);
    return this;
}
void NavMarker::destroy() {
    table = kNavMarkerTable;
    if (listener) remove_level_listener(listener);
}
NavMarker* NavMarker::destroy_with(uint32_t frees) {
    destroy();
    if (frees & 1) zge::operator_delete(this);
    return this;
}
void NavMarker::set_target(const Vector* v) { put(&target, *v); }
uint32_t draw_marker(NavMarker* m) {
    if (m) port::virtual_call<void>(m, 1);
    return 1;
}
void put_on_screen(GameCamera* view, ScreenPoint* to, const Vector* from) {
    static const float kMiddle = 1;
    place_on_screen(skeleton(view->model()), from, &to->place, 0);
    const x87 x = x87(to->place.x) + kMiddle, y = x87(to->place.y) + kMiddle;
    to->place.x = float(x87(int32_t(*screen_width >> 1)) * x);
    to->place.y = float(x87(int32_t(*screen_height >> 1)) * y);
    to->place.z = 0;
}
void NavMarker::draw() {
    static const float kLeast = 1;
    if (!shown) return;
    GameCamera* const view = the_camera();
    const StackObject<Matrix> axes;
    view->read_orientation(axes.get());
    Vector eye{};
    if (const Vector* const v = view->position()) put(&eye, *v);
    const float half = float(half_of_view(view));

    // Seen from the eye.
    const float x = float(x87(target.x) - eye.x);
    const x87 y = x87(target.y) - eye.y, z = x87(target.z) - eye.z;
    Vector place{0, 0, float(along(axes->row[2], x, y, z)), 0};
    place.y = float(along(axes->row[1], x, y, z));
    place.x = float(along(axes->row[0], x, y, z));
    const x87 square = x87(place.z) * place.z + x87(place.x) * place.x + x87(place.y) * place.y;
    if (!(square > kLeast)) return;
    float distance = float(zge::square_root(zge::absolute(float(square))));
    const StackObject<Vector> ahead, way;
    *ahead = {0, 0, 1, 0};
    *way = place;
    scale(way.get(), kLeast / x87(distance));
    const float cosine = float(x87(way->z) * ahead->z + x87(way->y) * ahead->y + x87(way->x) * ahead->x);
    float turn = 0;
    const bool visible = !(x87(int32_t(int16_t(angle_of_cosine(cosine)))) * kDegrees > half);
    if (visible) {
        if (distance < kNearest) return;
        if (distance > kFarthest) {
            const x87 farthest = float(kFarthest);
            place = {float(farthest * way->x), float(farthest * way->y), float(farthest * way->z), 0};
        }
    } else {
        distance = limited(distance, kNearest, kFarthest);
        limit_direction(way.get(), ahead.get(), way.get(), half);
        place = {float(x87(way->x) * distance), float(x87(way->y) * distance), float(x87(way->z) * distance), 0};
        turn = float(x87(int32_t(int16_t(int64_t(zge::arc_tangent(-x87(way->x), way->y) * kBinaryAngle)))) * kDegrees);
    }

    // The arrow hangs under the place.
    const StackObject<Matrix> frame, turned;
    *turned = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    zge::turn_axes_z(turned.get(), turned.get(), int16_t(int64_t(x87(turn) * kBinaryDegrees)));
    const float size = kScale;
    *frame = {{{size, 0, 0, 0}, {0, size, 0, 0}, {0, 0, size, 0}, {0, -1, 0, 1}}};
    const auto move = [&](const Vector& by) {
        Vector& at = frame->row[3];
        put(&at, {float(x87(at.x) + by.x), float(x87(at.y) + by.y), float(x87(at.z) + by.z), 0});
    };
    zge::multiply(frame.get(), *frame, *turned);
    move(place);
    zge::multiply(frame.get(), *frame, *axes);
    move(eye);
    static constexpr Vector kShape[kCorners] = {{0, 0, 0, 0}, {0.25f, -1, 0, 0}, {-0.25f, -1, 0, 0}};
    MarkerTriangle& t = *marker_triangle;
    t.set_only_00 = 0;
    for (uint32_t i = 0; i < kCorners; ++i) {
        ScreenPoint& p = (*marker_corners)[i];
        t.corners[i] = {guest::to_guest(&p)};
        const Vector& s = kShape[i];
        const Vector (&r)[4] = frame->row;
        p.color = visible ? *visible_marker_color : *marker_color;
        const auto moved = [&](float Vector::* n) { return (r[0].*n * s.x + r[1].*n * s.y) + (r[2].*n * s.z + r[3].*n); };
        p.place = {moved(&Vector::x), moved(&Vector::y), moved(&Vector::z), moved(&Vector::w)};
        put_on_screen(view, &p, &p.place);
    }
    constexpr uint32_t kPlain = 0x2000000;
    zge::draw_triangles(nullptr, kPlain, reinterpret_cast<zge::TriangleShape*>(&t), 1);
}
} // namespace xmn::heroes
