#pragma once
// A 3D picture in a window with its camera, and the handles that move and turn things.
#include "editor/app.h"
#include "editor/views.h"

namespace xmn::editor {
class Viewport {
public:
    explicit Viewport(int slot) : slot_(slot) {}
    Camera camera;
    float speed = 6;               // metres a second while flying
    bool hovered = false, flying = false;
    float aspect = 1.5f;

    // Draws the picture that `fill` describes into the rest of the window and moves the camera. `pivot`: what Alt + left turns around.
    void show(App&, const std::function<void(Picture3D&)>& fill, std::optional<Vec3> pivot, bool always_orbit = false);
    Ray mouse_ray() const;         // through the mouse
    bool project(const Vec3&, ImVec2& out) const;
    bool clicked() const { return clicked_; } // left button, without moving
    ImVec2 origin() const { return origin_; }
    ImVec2 size() const { return size_; }

private:
    int slot_;
    ImVec2 origin_{}, size_{};
    bool clicked_ = false, pressed_here_ = false;
};
int new_view_slot();

// Handles at one place. begin() before the click is looked at: while the mouse is on a handle, nothing is selected.
class Gizmo {
public:
    bool rotate = false;
    float snap = 0, snap_angle = 0; // 0: none
    // True while a handle is dragged; then position and rotation are the new ones. `released` is true once at the end.
    bool update(const Viewport&, Vec3& position, Quat& rotation, bool can_rotate, bool& released);
    bool busy() const { return hot_ >= 0 || active_ >= 0; }
    void cancel() { active_ = hot_ = -1; }

private:
    int hot_ = -1, active_ = -1;   // axes 0 to 2, planes 3 to 5
    Vec3 start_position_, grabbed_;
    Quat start_rotation_;
    float start_angle_ = 0;
};
} // namespace xmn::editor
