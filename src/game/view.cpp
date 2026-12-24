// Cameras, field of view, culling and detail; docs/camera-analysis.md.
#include "d3d9/frame.h"
#include "game/internal.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace xmn::game {
namespace {
guest::addr g_shake = 0;

// ---- camera distance: tuning values of the cameras that follow a character ----
struct Tuning { guest::addr where; float original = 0, written = 0; };
std::array g_distances{
    Tuning{0x8d735c}, Tuning{0x8d7344}, Tuning{0x8d732c},                   // Wolverine: Distance, OffsetY, OffsetZ
    Tuning{0x8d7554}, Tuning{0x8d75b4}, Tuning{0x8d75cc},                   // Gimbal: Radius, OffsetY, OffsetZ
    Tuning{0x8d66f0},                                                       // Nightcrawler: Camera.Follow.Preset 2.Distance
    Tuning{0x8d70d4}, Tuning{0x8d70ec}, Tuning{0x8d711c}, Tuning{0x8d7134}, // Iceman: Fly.LowSpeed and HighSpeed.FollowY, FollowZ
    Tuning{0x8d70a4}, Tuning{0x8d717c},                                     // Fly180.MovementZ, FlyReverse.FollowZ
};

guest::addr view_of(guest::addr camera) {
    const guest::addr node = camera ? global<guest::addr>(camera + 0x20) : 0;
    return node ? global<guest::addr>(node + 0x38) : 0;
}

double fov_factor(guest::addr camera) {
    const Settings::Fov& f = options().fov;
    if (in_state("cutscene")) return f.cinematic;
    const uint8_t depth = global<uint8_t>(camera + 0xf4);
    const guest::addr behaviour = depth ? global<guest::addr>(camera + 0xd0 + 4 * depth) : 0;
    switch (behaviour ? global<guest::addr>(behaviour) : 0) {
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
    const guest::addr view = global<uint32_t>(at::state) == 0 && !in_state("loading") ? view_of(global<guest::addr>(at::camera)) : 0;
    if (!view) return;
    frame.has_camera = true;
    std::copy_n(guest::ptr<float>(view + 0x80), 16, frame.view.begin());
    std::copy_n(guest::ptr<float>(view + 0x3a0), 16, frame.projection.begin());
}
} // namespace

void view_step() {
    const auto factor = float(options().camera_distance);
    for (Tuning& t : g_distances) {
        float& value = global<float>(t.where);
        if (value != t.written) t.original = value; // the game has (re)loaded Tuning.xml
        value = t.written = t.original * factor;
    }
}

// The game computes with its own angle and distance; only the picture gets the changed ones, so the simulation stays the same.
ViewForPicture::ViewForPicture() {
    const guest::addr camera = global<uint32_t>(at::state) == 0 ? global<guest::addr>(at::camera) : 0;
    view = view_of(camera);
    if (!view) return;
    fov = global<uint16_t>(view + 0x48);
    far_plane = global<float>(view + 0x44);
    global<uint16_t>(view + 0x48) = scaled = scaled_fov(fov, fov_factor(camera));
    global<float>(view + 0x44) = std::min(far_plane * float(std::max(options().draw_distance, 1.0)), std::max(far_plane, 10000.f));
}
ViewForPicture::~ViewForPicture() {
    if (!view) return;
    global<uint16_t>(view + 0x48) = fov;
    global<float>(view + 0x44) = far_plane;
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
