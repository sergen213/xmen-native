#include "world/spline_camera.h"
#include "zge/runtime_types.h"

namespace xmn::world {
namespace {
namespace old = original;
void* as_spline_camera(addr behavior) { return zge::dynamic_cast_to(guest::ptr(behavior), old::kCameraBehaviorType, old::kSplineCameraType); }
}
void end_spline_cameras(addr camera) {
    for (addr behavior = old::camera_behavior(camera); behavior;) {
        const addr below = old::camera_below(camera, behavior);
        if (void* const spline = as_spline_camera(behavior)) {
            old::remove_camera_behavior(camera, spline);
            port::virtual_call<void>(spline, 0, 1);
        }
        behavior = below;
    }
}
void* follow_path_with_camera(addr camera, addr path, addr look_path) {
    constexpr uint32_t kBytes = 0xe0, kPath = 0x18;
    if (!path) return nullptr;
    if (void* const now = as_spline_camera(old::camera_behavior(camera)); now && guest::ref<addr>(guest::to_guest(now) + kPath) == path) return nullptr;
    end_spline_cameras(camera);
    void* const behavior = old::construct_spline_camera(guest::ptr(old::allocate(kBytes)), camera, path, look_path);
    old::add_camera_behavior(camera, behavior);
    return behavior;
}
} // namespace xmn::world
