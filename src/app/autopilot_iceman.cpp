// Iceman: he never stands; the stick turns him like an aeroplane.
#include "app/autopilot_core.h"
#include <algorithm>
#include <cmath>
#include <format>

namespace xmn::app::autopilot {
namespace {
class Iceman final : public Pilot {
public:
    explicit Iceman(const Session& s) : Pilot(s) { near_mark = 3; }

private:
    float yaw_error = 0, pitch_error = 0;
    bool too_steep = false;                       // he climbs and dives at 45 degrees at most: gain distance first
    // One step towards a place. Returns true when it is reached.
    bool fly(Vec goal, float within) {
        const Vec here = w.player.position, to = goal - here, ahead = w.player.axes.forward;
        const float distance = length(to), flat = std::hypot(to.x, to.z);
        if (distance < within) return true;
        const Vec right{ahead.z, 0, -ahead.x};
        yaw_error = std::atan2(to.x * right.x + to.z * right.z, to.x * ahead.x + to.z * ahead.z);
        const float climb = std::atan2(-to.y, flat), climbing = std::asin(std::clamp(-ahead.y, -1.f, 1.f));
        pitch_error = std::abs(yaw_error) > 1.2f ? -climbing : climb - climbing;
        const auto stick = [](float error, float full) { return std::abs(error) < 0.01f ? 0.f : std::copysign(0.27f + 0.73f * std::min(std::abs(error) / full, 1.f), error); };
        pad.x = int32_t(std::lround(stick(yaw_error, 0.4f) * 32767));
        pad.y = int32_t(std::lround(stick(pitch_error, 0.4f) * 32767)); // pulling lifts
        const float height = std::abs(to.y);
        if (height > 8 && flat < height) too_steep = true;
        if (flat > 1.6f * height) too_steep = false;
        if (too_steep) { pad.x = 0; return false; }
        const float off = std::max(std::abs(yaw_error), std::abs(pitch_error));
        if (off > 0.25f && distance < 50) press(RB);  // the brake makes the curve narrow
        else if (off < 0.12f && distance > 60) press(A);
        return false;
    }
    // An attack from the air: come closer with the brake on, use the ice beam, turn away before the collision and come back.
    bool turning_away = false, recovering = false;
    void attack(const Thing& t) override {
        const Vec to = t.position - w.player.position;
        const float distance = length(to);
        plan = std::format("strafing {} {:.0f}/{:.0f} at {:.1f}", name_of(t.name), t.health, t.max_health, distance);
        const bool flies = t.radar != 3 && order.verb != "destroy";
        // He recovers when nobody hits him for a while.
        if (w.player.health < 0.35f * w.player.max_health) recovering = true;
        if (w.player.health > 0.8f * w.player.max_health) recovering = false;
        const Vec ahead = w.player.axes.forward;
        if (recovering && flies) {
            plan = "getting away from " + name_of(t.name);
            fly(w.player.position - to * (60 / std::max(distance, 1.f)), 1);
            pad.buttons = 1u << A;
            return;
        }
        if (distance < 12) turning_away = true;
        if (turning_away) {
            if (distance > 45) turning_away = false;
            // Past it and up: ahead, away from the target.
            const Vec side = dot(to, Vec{ahead.z, 0, -ahead.x}) > 0 ? Vec{-ahead.z, 0, ahead.x} : Vec{ahead.z, 0, -ahead.x};
            fly(w.player.position + ahead * 40 + side * (distance < 25 ? 30.f : 0.f) + Vec{0, -12, 0}, 1);
            pad.buttons &= uint16_t(~(1u << RB));
            return;
        }
        fly(t.position, 1);
        if (too_steep) return;
        const float off = std::max(std::abs(yaw_error), std::abs(pitch_error));
        if (distance < (flies ? 30 : 70)) { pad.buttons &= uint16_t(~(1u << A)); press(RB); }
        // The beam reaches about 25 m and runs dry after a few seconds, so it is not wasted from afar. Hail flies on its own.
        if (flies && distance > 25 && distance < 100 && off < 0.3f && beat % 24 < 3) press(B);
        else if (distance < 26 && off < 0.25f) press(X);
    }
    bool go(Vec goal, float within) override { return fly(goal, within); }
};
} // namespace
const Character iceman{7, "Iceman", {}, {}, [](const Session& s) -> std::unique_ptr<Pilot> { return std::make_unique<Iceman>(s); }};
} // namespace xmn::app::autopilot
