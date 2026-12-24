#include "editor/viewport.h"

#include <numbers>

namespace xmn::editor {
int new_view_slot() {
    static int last = 0;
    return ++last;
}

void Viewport::show(App& app, const std::function<void(Picture3D&)>& fill, std::optional<Vec3> pivot, bool always_orbit) {
    ImGuiIO& io = ImGui::GetIO();
    origin_ = ImGui::GetCursorScreenPos();
    size_ = ImGui::GetContentRegionAvail();
    size_ = {std::max(16.f, std::floor(size_.x)), std::max(16.f, std::floor(size_.y))};
    aspect = size_.x / size_.y;
    ImGui::InvisibleButton("view", size_, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    hovered = ImGui::IsItemHovered();
    const bool active = ImGui::IsItemActive();
    const bool right = active && ImGui::IsMouseDown(ImGuiMouseButton_Right), middle = active && ImGui::IsMouseDown(ImGuiMouseButton_Middle);
    const bool orbit = active && ImGui::IsMouseDown(ImGuiMouseButton_Left) && (io.KeyAlt || always_orbit);
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) pressed_here_ = !io.KeyAlt;
    clicked_ = hovered && pressed_here_ && ImGui::IsMouseReleased(ImGuiMouseButton_Left) && io.MouseDragMaxDistanceSqr[0] < io.MouseDragThreshold * io.MouseDragThreshold;
    if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) pressed_here_ = false;

    flying = right && !always_orbit;
    if (flying) {
        const float k = camera.field / size_.y; // the point under the mouse stays under it
        camera.yaw += io.MouseDelta.x * k;
        camera.pitch = std::clamp(camera.pitch - io.MouseDelta.y * k, -1.55f, 1.55f);
        Vec3 move;
        if (ImGui::IsKeyDown(ImGuiKey_W)) move = move + camera.forward();
        if (ImGui::IsKeyDown(ImGuiKey_S)) move = move - camera.forward();
        if (ImGui::IsKeyDown(ImGuiKey_D)) move = move + camera.right();
        if (ImGui::IsKeyDown(ImGuiKey_A)) move = move - camera.right();
        if (ImGui::IsKeyDown(ImGuiKey_E)) move = move + Vec3{0, -1, 0};
        if (ImGui::IsKeyDown(ImGuiKey_Q)) move = move + Vec3{0, 1, 0};
        camera.position = camera.position + unit(move) * (speed * io.DeltaTime * (io.KeyShift ? 4.f : 1.f));
        if (io.MouseWheel != 0) speed = std::clamp(speed * std::pow(1.25f, io.MouseWheel), 0.2f, 400.f);
    } else if (orbit || (right && always_orbit)) {
        const Vec3 centre = pivot.value_or(camera.pivot());
        const float away = std::max(0.05f, length(centre - camera.position));
        const float k = 0.008f;
        camera.yaw += io.MouseDelta.x * k;
        camera.pitch = std::clamp(camera.pitch - io.MouseDelta.y * k, -1.55f, 1.55f);
        camera.distance = away;
        camera.position = centre - camera.forward() * away;
    } else if (middle) {
        const float k = 2 * std::tan(camera.field / 2) * camera.distance / size_.y;
        camera.position = camera.position - camera.right() * (io.MouseDelta.x * k) + camera.up() * (io.MouseDelta.y * k);
    } else if (hovered && io.MouseWheel != 0) {
        const float step = camera.distance * (1 - std::pow(0.85f, io.MouseWheel));
        camera.position = camera.position + camera.forward() * step;
        camera.distance = std::max(0.05f, camera.distance - step);
        if (!always_orbit) camera.distance = std::max(camera.distance, 1.f);
    }

    Picture3D picture;
    picture.camera = camera;
    fill(picture);
    if (gpu::Texture* t = app.renderer().render(slot_, std::uint32_t(size_.x), std::uint32_t(size_.y), picture))
        ImGui::GetWindowDrawList()->AddImage(image_of(t), origin_, {origin_.x + size_.x, origin_.y + size_.y});
    else
        ImGui::GetWindowDrawList()->AddText(origin_, IM_COL32(255, 145, 125, 255), app.renderer().error().c_str());
}

Ray Viewport::mouse_ray() const {
    const ImVec2 m = ImGui::GetMousePos();
    return camera.ray((m.x - origin_.x) / size_.x, (m.y - origin_.y) / size_.y, aspect);
}
bool Viewport::project(const Vec3& p, ImVec2& out) const {
    float x = 0, y = 0, depth = 0;
    if (!camera.project(p, aspect, x, y, depth)) return false;
    out = {origin_.x + x * size_.x, origin_.y + y * size_.y};
    return true;
}

// ---- handles ---------------------------------------------------------------------------------------------------------
namespace {
constexpr std::array<Vec3, 3> axes{Vec3{1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, 0, 1}};
constexpr ImU32 colors[] = {IM_COL32(235, 85, 85, 255), IM_COL32(110, 210, 90, 255), IM_COL32(85, 145, 250, 255)};
constexpr ImU32 bright = IM_COL32(255, 220, 90, 255);

float to_segment(ImVec2 p, ImVec2 a, ImVec2 b) {
    const float x = b.x - a.x, y = b.y - a.y, l = x * x + y * y;
    const float t = l > 0 ? std::clamp(((p.x - a.x) * x + (p.y - a.y) * y) / l, 0.f, 1.f) : 0;
    return std::hypot(p.x - a.x - x * t, p.y - a.y - y * t);
}
// Where the ray meets the plane; false when it runs along it.
bool on_plane(const Ray& ray, const Vec3& at, const Vec3& normal, Vec3& out) {
    const float d = dot(ray.direction, normal);
    if (std::abs(d) < 1e-4f) return false;
    const float t = dot(at - ray.origin, normal) / d;
    if (t < 0) return false;
    out = ray.origin + ray.direction * t;
    return true;
}
// The point of the line that is nearest to the ray.
float along_axis(const Ray& ray, const Vec3& at, const Vec3& axis) {
    const float b = dot(axis, ray.direction), d = 1 - b * b;
    const Vec3 w = at - ray.origin;
    return d < 1e-5f ? 0 : (b * dot(w, ray.direction) - dot(w, axis)) / d;
}
float snapped(float v, float step) { return step > 0 ? std::round(v / step) * step : v; }
} // namespace

bool Gizmo::update(const Viewport& view, Vec3& position, Quat& rotation, bool can_rotate, bool& released) {
    released = false;
    ImVec2 centre;
    if (!view.project(position, centre)) {
        hot_ = -1;
        return false;
    }
    ImDrawList* list = ImGui::GetWindowDrawList();
    list->PushClipRect(view.origin(), {view.origin().x + view.size().x, view.origin().y + view.size().y}, true);
    const float reach = ImGui::GetFontSize() * 5.5f, width = std::max(2.f, ImGui::GetFontSize() / 7);
    const float metres = length(position - view.camera.position) * 2 * std::tan(view.camera.field / 2) / view.size().y * reach;
    const ImVec2 mouse = ImGui::GetMousePos();
    const Ray ray = view.mouse_ray();
    const bool turning = rotate && can_rotate;
    const bool free = active_ < 0 && view.hovered && !view.flying && !ImGui::GetIO().KeyAlt;
    if (active_ < 0) hot_ = -1;
    float nearest = ImGui::GetFontSize() * 0.6f;
    if (!turning) {
        for (int i = 0; i < 3; ++i) {
            ImVec2 end;
            if (!view.project(position + axes[std::size_t(i)] * metres, end)) continue;
            if (free)
                if (const float d = to_segment(mouse, centre, end); d < nearest) nearest = d, hot_ = i;
            const ImU32 color = hot_ == i || active_ == i ? bright : colors[i];
            list->AddLine(centre, end, color, width);
            list->AddCircleFilled(end, width * 2.2f, color);
        }
        for (int i = 0; i < 3; ++i) { // small squares that move along two axes
            const Vec3 u = axes[std::size_t((i + 1) % 3)] * (metres * 0.3f), v = axes[std::size_t((i + 2) % 3)] * (metres * 0.3f);
            std::array<ImVec2, 4> q;
            if (!view.project(position + u, q[0]) || !view.project(position + u + v, q[1]) || !view.project(position + v, q[2])) continue;
            q[3] = {q[0].x + q[2].x - q[1].x, q[0].y + q[2].y - q[1].y};
            const ImVec2 middle{(q[0].x + q[2].x) / 2, (q[0].y + q[2].y) / 2};
            if (free && std::hypot(mouse.x - middle.x, mouse.y - middle.y) < ImGui::GetFontSize() * 0.55f) hot_ = 3 + i;
            const bool lit = hot_ == 3 + i || active_ == 3 + i;
            list->AddQuadFilled(centre, q[0], q[1], q[2], ((lit ? bright : colors[i]) & 0x00ffffff) | 0x60000000);
        }
    } else {
        constexpr int steps = 48;
        for (int i = 0; i < 3; ++i) {
            const Vec3 u = axes[std::size_t((i + 1) % 3)] * metres, v = axes[std::size_t((i + 2) % 3)] * metres;
            std::array<ImVec2, steps + 1> ring;
            bool whole = true;
            float d = 1e9f;
            for (int k = 0; k <= steps; ++k) {
                const float a = float(k) * 2 * std::numbers::pi_v<float> / steps;
                whole &= view.project(position + u * std::cos(a) + v * std::sin(a), ring[std::size_t(k)]);
                if (k && whole) d = std::min(d, to_segment(mouse, ring[std::size_t(k - 1)], ring[std::size_t(k)]));
            }
            if (!whole) continue;
            if (free && d < nearest) nearest = d, hot_ = i;
            list->AddPolyline(ring.data(), steps + 1, hot_ == i || active_ == i ? bright : colors[i], width);
        }
    }
    list->PopClipRect();

    if (active_ < 0) {
        if (hot_ < 0 || !ImGui::IsMouseClicked(ImGuiMouseButton_Left)) return false;
        active_ = hot_;
        start_position_ = position, start_rotation_ = rotation;
        Vec3 hit;
        if (turning) {
            const Vec3 axis = axes[std::size_t(active_)];
            if (!on_plane(ray, position, axis, hit)) hit = position + axes[std::size_t((active_ + 1) % 3)];
            start_angle_ = std::atan2(dot(hit - position, axes[std::size_t((active_ + 2) % 3)]), dot(hit - position, axes[std::size_t((active_ + 1) % 3)]));
        } else if (active_ < 3) {
            grabbed_ = position + axes[std::size_t(active_)] * along_axis(ray, position, axes[std::size_t(active_)]);
        } else if (!on_plane(ray, position, axes[std::size_t(active_ - 3)], grabbed_)) {
            grabbed_ = position;
        }
    }
    position = start_position_, rotation = start_rotation_;
    Vec3 hit;
    if (turning) {
        if (on_plane(ray, position, axes[std::size_t(active_)], hit)) {
            const float a = std::atan2(dot(hit - position, axes[std::size_t((active_ + 2) % 3)]), dot(hit - position, axes[std::size_t((active_ + 1) % 3)])) - start_angle_;
            rotation = normalized(multiply(turn(axes[std::size_t(active_)], snapped(a, snap_angle)), start_rotation_));
        }
    } else if (active_ < 3) {
        const Vec3 axis = axes[std::size_t(active_)];
        position = start_position_ + axis * snapped(along_axis(ray, start_position_, axis) - dot(grabbed_ - start_position_, axis), snap);
    } else if (on_plane(ray, start_position_, axes[std::size_t(active_ - 3)], hit)) {
        const Vec3 d = hit - grabbed_;
        position = start_position_ + Vec3{snapped(d.x, snap), snapped(d.y, snap), snapped(d.z, snap)};
    }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        released = true;
        active_ = -1;
    }
    return true;
}
} // namespace xmn::editor
