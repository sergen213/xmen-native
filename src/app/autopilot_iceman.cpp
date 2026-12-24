// Iceman: he never stands; the stick turns him like an aeroplane.
#include "app/autopilot_core.h"
#include <algorithm>
#include <cmath>
#include <format>
#include <map>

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
    // ---- the order "hunt" ----
    struct Track { Vec position, speed; uint64_t step = 0; };
    std::map<uint32_t, Track> tracks;             // by serial number: how those who fly move, in metres per step
    Vec last_place;
    float speed = 0;                              // his own, metres per step
    uint32_t prey = 0, object = 0;                // serial numbers
    int beaming = 0;
    std::map<uint32_t, float> dbg;
    void observe() {
        speed = last_place.x == 0 && last_place.z == 0 ? 0 : length(w.player.position - last_place);
        last_place = w.player.position;
        for (const Thing& t : w.things) {
            if (!enemy(t)) continue;
            Track& k = tracks[t.serial];
            if (k.step && w.step > k.step) k.speed = (t.position - k.position) * (1 / float(w.step - k.step));
            if (!k.step) log(std::format("EV new {} {} at {} mine {}", t.serial, t.health, text_of(t.position), text_of(w.player.position)));
            k.position = t.position; k.step = w.step;
        }
        for (auto i = tracks.begin(); i != tracks.end();) if (i->second.step < w.step) { log(std::format("EV gone {} at {} mine {} beat {}", i->first, text_of(i->second.position), text_of(w.player.position), beat)); i = tracks.erase(i); } else ++i;
        for (const Thing& t : w.things) if (t.is("xmenTargetableDestructible")) { float& h = dbg[t.name]; if (h != t.health && h) log(std::format("EV {} {} to {}", name_of(t.name), h, t.health)); h = t.health; }
    }
    float off() const { return std::max(std::abs(yaw_error), std::abs(pitch_error)); }
    // Beside a wall he cannot turn towards it, and a half turn on the spot is quicker anyway.
    uint64_t turned = 0;
    void turn_around() {
        if (std::abs(yaw_error) < 2.2f || too_steep) return;
        if (!turned || w.step > turned + 40) turned = w.step;
        if (w.step < turned + 2) pad.z = -32767;
    }
    void chase(const Thing& t) {
        const Vec v = tracks[t.serial].speed;
        const float distance = length(t.position - w.player.position);
        const Vec ahead = t.position + v * std::min(distance / 1.4f, 60.f);
        fly(distance > 30 ? ahead : t.position + v * 10, 1);
        pad.buttons = 0;
        const float steer = off();
        turn_around();
        fly_error(t.position);
        const float aim = off();
        plan = std::format("chasing {}r{} {:.0f} at {:.1f} speed {:.2f} aim {:.2f} mine {:.2f}", t.serial, t.radar, t.health, distance, length(v), aim, speed);
        if (steer > 0.7f || (distance < 25 && speed > length(v))) press(RB);
        else if (steer < 0.3f && (distance > 45 || speed < length(v))) press(A);
        if (distance < 60 && (aim < 0.12f || (beaming && aim < 0.25f)) && ++beaming < 52) press(X);
        else { beaming = 0; if (t.radar != 2 && aim < 0.4f && beat % 30 == 5) press(LB); if (aim < 0.3f && distance < 130 && beat % 11 == 0) press(B); }
    }
    void fly_error(Vec goal) { const auto p = pad; fly(goal, 0); pad = p; }
    void douse(const Thing& t) {
        const float distance = length(t.position - w.player.position);
        fly(t.position, 1);
        pad.buttons = 0;
        plan = std::format("dousing {} {:.0f} at {:.1f} aim {:.2f} mine {:.2f}", name_of(t.name), t.health, distance, off(), speed);
        turn_around();
        if (too_steep) return;
        if (distance > 45 + 40 * speed && off() < 0.3f) press(A); else press(RB);
        // Pipes full of coolant burst under hail once they are frozen.
        if (order.number("hail", 0) > 0 && beat % 60 >= 25) { if (off() < 0.15f && distance < 70 && beat % 11 == 0) press(B); }
        else if (distance < 45 && off() < 0.12f && beat % 60 < 52) press(X);
    }
    void hunt() {
        const Thing* best = nullptr;
        float score = 1e9f;
        const bool objects_first = order.number("objects", 0) > 0 && std::ranges::any_of(w.things, [](const Thing& t) { return t.radar == 3 && !t.dead && t.health > 0; });
        if (!objects_first) for (const Thing& t : w.things) if (enemy(t)) if (const float s = length(t.position - w.player.position) * (t.serial == prey ? 0.7f : 1.f); s < score) { score = s; best = &t; }
        prey = best ? best->serial : 0;
        if (best) return chase(*best);
        for (const Thing& t : w.things) {
            if (t.radar != 3 || t.dead || t.health <= 0) continue;
            const Vec to = t.position - w.player.position;
            const float distance = length(to), angle = std::acos(std::clamp(dot(to, w.player.axes.forward) / std::max(distance, 0.1f), -1.f, 1.f));
            // One that is close but aside, or steeply above, takes longer than another further ahead.
            const float s = (distance + 30 * angle + (distance < 14 && angle > 0.5f ? 60 : 0) + (std::abs(to.y) > 0.9f * std::hypot(to.x, to.z) ? 60 : 0)) * (t.serial == object ? 0.7f : 1.f);
            if (s < score) { score = s; best = &t; }
        }
        object = best ? best->serial : 0;
        if (best) return douse(*best);
        plan = "waiting"; press(RB);
    }
    void own_order() override { while (!finished()) { observe(); if (playing()) hunt(); step(); } }
    // The frost shield lasts 22 steps and comes back after 60; it is for places that hurt.
    uint64_t shielded = 0;
    void shield() {
        if (shielded && w.step < shielded + 85) return;
        const Vec here = w.player.position, ahead = w.player.axes.forward;
        for (const Thing& t : w.things) {
            if (!t.is("xmenTriggerHurt") && !t.is("xmenTrigger")) continue;
            const Vec to = t.position - here;
            const float along = dot(to, ahead), distance = length(to);
            if (along < 0 || along > 9 * std::max(speed, 0.2f) + 3 || std::sqrt(std::max(distance * distance - along * along, 0.f)) > 16) continue;
            // Some electric fences hurt without a place of their own; the trigger of their sound tells where they are.
            if (t.is("xmenTrigger") && !name_of(t.name).starts_with("Trigger_AmbElecTrap")) continue;
            press(Y);
            shielded = w.step;
            log(std::format("shield against {} at {:.0f} m", name_of(t.name), distance));
            return;
        }
    }
    // With "speed M" (metres a second) he keeps that speed on the way, slower in curves; for tunnels.
    bool go(Vec goal, float within) override {
        const float wanted = order.number("speed", 0) / 30;
        if (wanted <= 0) return fly(goal, within);
        const float moved = length(w.player.position - last_place);
        speed = moved > 5 ? 0 : moved;
        last_place = w.player.position;
        const Vec to = goal - w.player.position;
        if (fly(goal, within) || (length(to) < 4 * within && dot(to, w.player.axes.forward) < 0)) return true; // no second try once it is behind him
        pad.buttons = 0;
        const float allowed = off() > 0.9f ? 0.15f : off() > 0.4f ? std::min(wanted, 0.6f) : wanted;
        plan = std::format("flying to {} at {:.0f} m, {:.2f} off, speed {:.2f}", text_of(goal), length(goal - w.player.position), off(), speed);
        if (speed < allowed) press(A); else if (speed > allowed * 1.15f) press(RB);
        turn_around();
        shield();
        return false;
    }
};
} // namespace
constexpr std::string_view kNumbers[] = {"speed", "objects", "hail"};
constexpr Verb kVerbs[] = {{"hunt", Takes::Nothing}};
const Character iceman{7, "Iceman", kVerbs, kNumbers, [](const Session& s) -> std::unique_ptr<Pilot> { return std::make_unique<Iceman>(s); }};
} // namespace xmn::app::autopilot
