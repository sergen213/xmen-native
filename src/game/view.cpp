// Cameras, field of view, culling and detail; docs/camera-analysis.md.
#include "d3d9/frame.h"
#include "game/internal.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace xmn::game {
namespace {
guest::addr g_shake = 0;

guest::addr view_of(guest::addr camera) {
    const guest::addr node = camera ? global<guest::addr>(camera + 0x20) : 0;
    return node ? global<guest::addr>(node + 0x38) : 0;
}

// Table of virtual functions of the active behaviour, which names its class.
guest::addr behaviour_of(guest::addr camera) {
    const uint8_t depth = global<uint8_t>(camera + 0xf4);
    const guest::addr behaviour = depth ? global<guest::addr>(camera + 0xd0 + 4 * depth) : 0;
    return behaviour ? global<guest::addr>(behaviour) : 0;
}

double fov_factor(guest::addr camera) {
    const Settings::Fov& f = options().fov;
    if (in_state("cutscene")) return f.cinematic;
    switch (behaviour_of(camera)) {
    case 0x7ac33c: return f.cinematic;            // xmenAnimCamBehavior
    case 0x7ca914: return f.wolverine;
    case 0x7c89d0: case 0x7c8a48: case 0x7c8ad8: case 0x7c8c08: return f.iceman;
    default: break;
    }
    switch (global<uint32_t>(at::character)) {
    case 0: return f.wolverine;
    case 2: return f.nightcrawler;
    case 7: return f.iceman;
    default: return 1;
    }
}

// ---- camera distance ----
using Point = std::array<float, 3>;
bool follows_player(guest::addr camera) {
    if (const uint32_t sub = sub_state(); sub != 1 && sub != 3) return false;
    switch (behaviour_of(camera)) {
    case 0x7c7384: case 0x7c8d40: case 0x7ca914:  // xmenFollowCamBehavior, xmenSplineCamBehavior, xmenWolverineCamBehavior
    case 0x7c89d0: case 0x7c8a48: case 0x7c8ad8: case 0x7c8c08: return true; // Iceman, Fly180, Fly, FlyReverse
    default: return false;
    }
}
// How far one can go from one point towards another, 0 to 1, before something is in the way that also stops the game's own camera.
float free_way(const Point& from, const Point& to) {
    struct Ray { std::array<float, 4> from, to; uint32_t shape_filter, filter, unused[2]; }; // hkWorldRayCastInput
    const guest::addr world = guest::call(0x41d7e0);
    if (!world) return 0;
    static const guest::addr ray = guest::alloc(sizeof(Ray)), hits = guest::alloc(0x1a0);
    global<Ray>(ray) = {{from[0], from[1], from[2], 0}, {to[0], to[1], to[2], 0}, 0, 6, {}}; // 6: collision filter of the camera (0x5c3011)
    guest::thiscall(0x52c180, hits);              // hkAllRayHitCollector
    guest::thiscall(0x6f5f20, world, {ray, hits}); // hkWorld::castRay
    const guest::addr first = global<guest::addr>(hits + 0x10);
    float way = 1;
    for (uint32_t i = 0; i < global<uint32_t>(hits + 0x14); ++i) way = std::min(way, global<float>(first + 0x30 * i + 0x14));
    guest::thiscall(0x52c1f0, hits);
    return way;
}
Point place_of(guest::addr view) { return {global<float>(view + 0xf0), global<float>(view + 0xf4), global<float>(view + 0xf8)}; }
// What 0x40ee10 does for a new place with the same direction.
void set_place(guest::addr view, const Point& p) {
    for (int axis = 0; axis < 3; ++axis) {
        global<float>(view + 0xf0 + 4 * axis) = p[axis];
        const float* direction = guest::ptr<float>(view + 0xc0 + 16 * axis);
        global<float>(view + 0xb0 + 4 * axis) = -(p[0] * direction[0] + p[1] * direction[1] + p[2] * direction[2]);
    }
    global<uint32_t>(view + 0xc) |= 0x80;
    global<uint32_t>(view + 0x180) = 0;           // inverse and others are computed again when needed
}
// The factor in use follows the wanted one, so other cameras take over without a jump.
float g_distance = 1;
bool move_away(guest::addr camera, guest::addr view, double elapsed_ms) {
    const bool follows = follows_player(camera);
    const float wanted = follows ? float(options().camera_distance) : 1;
    g_distance = std::abs(wanted - g_distance) < 0.002f ? wanted : std::lerp(wanted, g_distance, float(std::exp(-std::min(elapsed_ms, 200.0) / 150)));
    const guest::addr player = follows && g_distance != 1 ? guest::call(0x5cd600, {0}) : 0;
    const guest::addr feet = player ? guest::thiscall(global<guest::addr>(global<guest::addr>(player) + 0x34), player) : 0;
    if (!feet) return false;
    const Point eye = place_of(view), centre{global<float>(feet), global<float>(feet + 4) + 1, global<float>(feet + 8)};
    Point back{eye[0] - centre[0], eye[1] - centre[1], eye[2] - centre[2]};
    const float length = std::hypot(back[0], back[1], back[2]);
    if (length < 0.5f || length > 40) return false; // a camera far away shows a place, not the player
    float further = length * (g_distance - 1);
    for (float& b : back) b /= length;
    const auto along = [&](float way) { return Point{eye[0] + back[0] * way, eye[1] + back[1] * way, eye[2] + back[2] * way}; };
    if (constexpr float kSpace = 0.4f; further > 0) {
        further = std::max(free_way(eye, along(further + kSpace)) * (further + kSpace) - kSpace, 0.f);
        g_distance = 1 + further / length;        // from a wall it grows again slowly
    }
    set_place(view, along(further));
    return true;
}

// xmenShakeCamBehaviorModifier: camera, behaviour, dt, position*, matrix*, fov*
void shake(guest::Call& c) {
    const auto call = [&] { c.r.eax = guest::thiscall(g_shake, c.r.ecx, {c.args[0], c.args[1], c.args[2], c.args[3], c.args[4], c.args[5]}); };
    const float part = float(options().screen_shake) / 100;
    if (part == 1) return call();
    std::array<float, 3> position;
    std::array<float, 16> matrix;
    float *p = guest::ptr<float>(c.args[3]), *m = guest::ptr<float>(c.args[4]);
    std::copy_n(p, 3, position.begin());
    std::copy_n(m, 16, matrix.begin());
    call();
    for (int i = 0; i < 3; ++i) p[i] = std::lerp(position[i], p[i], part);
    for (int row = 0; row < 3; ++row) {
        float length = 0;
        for (int i = 4 * row; i < 4 * row + 3; ++i) { m[i] = std::lerp(matrix[i], m[i], part); length += m[i] * m[i]; }
        if (length > 0) for (int i = 4 * row; i < 4 * row + 3; ++i) m[i] /= std::sqrt(length);
    }
}

void describe_frame(d3d9::Frame& frame) {
    frame.step = step();
    place_menu_draws(frame);
    const guest::addr view = global<uint32_t>(at::state) == 0 && !in_state("loading") ? view_of(global<guest::addr>(at::camera)) : 0;
    if (!view) return;
    frame.has_camera = true;
    std::copy_n(guest::ptr<float>(view + 0x80), 16, frame.view.begin());
    for (size_t n = 0; n < 16; ++n) if (n % 4 == 1 || n % 4 == 2) frame.view[n] = -frame.view[n]; // the engine's y points down and z forward; Direct3D gets both turned round
    std::copy_n(guest::ptr<float>(view + 0x3a0), 16, frame.projection.begin());
}
} // namespace

// The game computes with its own angle and distance; only the picture gets the changed ones, so the simulation stays the same.
ViewForPicture::ViewForPicture(double elapsed_ms) {
    const guest::addr camera = global<uint32_t>(at::state) == 0 ? global<guest::addr>(at::camera) : 0;
    view = view_of(camera);
    if (!view) return;
    fov = global<uint16_t>(view + 0x48);
    far_plane = global<float>(view + 0x44);
    global<uint16_t>(view + 0x48) = scaled = scaled_fov(fov, fov_factor(camera));
    global<float>(view + 0x44) = std::min(far_plane * float(std::max(options().draw_distance, 1.0)), std::max(far_plane, 10000.f));
    place = place_of(view);
    moved = move_away(camera, view, elapsed_ms);
}
ViewForPicture::~ViewForPicture() {
    if (!view) return;
    global<uint16_t>(view + 0x48) = fov;
    global<float>(view + 0x44) = far_plane;
    if (moved) set_place(view, place);
}
void frame_hook_install() { d3d9::set_frame_hook(&describe_frame); }

void plan_view(Plan& plan) {
    // 0x45bb00 multiplies the half sizes of the culling volume by aspect * 0.75, which is 1 only at 4:3.
    plan.operand(0x45bb62, "d905accd8500", at::one);
    plan.operand(0x45bb6b, "d80d90098000", at::one);
    plan.instead(0x5c76a0, "558bec83e4f0", "camera shake", &shake, 24, &g_shake);

    // Two places compare the distance of an object with those of its levels of detail: movss xmm1, [eax + 8].
    const auto scaled_distance = [](guest::addr back, std::string_view rest) {
        const guest::addr code = place_code(std::string("f30f104808 f30f590d00000000") + std::string(rest) + " e900000000");
        const auto end = guest::addr(code + 13 + rest.size() / 2 + 5);
        global<uint32_t>(code + 9) = address(cells().detail_scale);
        global<uint32_t>(end - 4) = back - end;
        return code;
    };
    plan.jump(0x44fbb0, "f30f1048080fb64201", scaled_distance(0x44fbb9, "0fb64201"));
    plan.jump(0x4aa152, "f30f104808", scaled_distance(0x4aa157, ""));
}
} // namespace xmn::game
