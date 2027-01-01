// Iceman: he never stands; the stick turns him like an aeroplane.
#include "app/autopilot_core.h"
#include <algorithm>
#include <cmath>
#include <format>
#include <map>

namespace xmn::app::autopilot {
namespace {
struct Track { Vec position, speed; uint64_t step = 0; };
// What has to outlive an order; every order gets a pilot of its own.
struct Kept { Vec place; uint64_t step = 0, shielded = 0; float speed = 0; std::map<uint32_t, Track> mines; } kept;

class Iceman final : public Pilot {
public:
    explicit Iceman(const Session& s) : Pilot(s) { near_mark = 3; }

private:
    float yaw_error = 0, pitch_error = 0;
    bool too_steep = false;                       // he climbs and dives at 45 degrees at most: gain distance first
    // The stick, for the way to a place.
    void steer(Vec goal) {
        const Vec to = goal - w.player.position, ahead = w.player.axes.forward, right{ahead.z, 0, -ahead.x};
        const float flat = std::hypot(to.x, to.z);
        yaw_error = std::atan2(to.x * right.x + to.z * right.z, to.x * ahead.x + to.z * ahead.z);
        const float climb = std::atan2(-to.y, flat), climbing = std::asin(std::clamp(-ahead.y, -1.f, 1.f));
        pitch_error = std::abs(yaw_error) > 1.2f ? -climbing : climb - climbing;
        const auto stick = [](float error, float full) { return std::abs(error) < 0.01f ? 0.f : std::copysign(0.27f + 0.73f * std::min(std::abs(error) / full, 1.f), error); };
        pad.x = int32_t(std::lround(stick(yaw_error, 0.4f) * 32767));
        pad.y = int32_t(std::lround(stick(pitch_error, 0.4f) * 32767)); // pulling lifts
    }
    // One step towards a place. Returns true when it is reached.
    bool fly(Vec goal, float within) {
        const Vec to = goal - w.player.position;
        const float distance = length(to), flat = std::hypot(to.x, to.z);
        if (distance < within) return true;
        steer(goal);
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
    std::map<uint32_t, Track> tracks;             // by serial number: how those who fly move, in metres per step
    float speed = 0;                              // his own, metres per step
    uint32_t prey = 0, object = 0;                // serial numbers
    int beaming = 0, shooting = 0;                // steps
    uint32_t aimed_at = 0;
    void observe() {
        measure();
        for (const Thing& t : w.things) {
            if (!enemy(t)) continue;
            Track& k = tracks[t.serial];
            if (k.step && w.step > k.step) k.speed = (t.position - k.position) * (1 / float(w.step - k.step));
            k.position = t.position; k.step = w.step;
        }
        std::erase_if(tracks, [&](const auto& t) { return t.second.step != w.step; });
    }
    float off() const { return std::max(std::abs(yaw_error), std::abs(pitch_error)); }
    // Beside a wall he cannot turn towards it, and a half turn on the spot is quicker anyway.
    uint64_t turned = 0;
    void turn_around() {
        if (std::abs(yaw_error) < 2.2f) return;
        if (!turned || w.step > turned + 40) turned = w.step;
        if (w.step < turned + 2) pad.z = -32767;
    }
    void chase(const Thing& t) {
        const Vec v = tracks[t.serial].speed;
        const float distance = length(t.position - w.player.position);
        const Vec ahead = t.position + v * std::min(distance / 1.4f, 60.f);
        steer(distance > 30 ? ahead : t.position + v * 10);
        const float steer = off();
        turn_around();
        fly_error(t.position);
        const float aim = off();
        plan = std::format("chasing {}r{} {:.0f} at {:.1f} speed {:.2f} aim {:.2f} mine {:.2f}", t.serial, t.radar, t.health, distance, length(v), aim, speed);
        if (steer > 0.7f || (distance < 25 && speed > length(v))) press(RB);
        else if (steer < 0.3f && (distance > 45 || speed < length(v))) press(A);
        if (order.number("hail", 0) <= 0 && distance < 60 && (aim < 0.12f || (beaming && aim < 0.25f)) && ++beaming < 52) press(X);
        else { beaming = 0; if (t.radar != 2 && aim < 0.4f && beat % (order.number("hail", 0) > 0 ? 14 : 30) == 5) press(LB); if (aim < 0.3f && distance < 130 && beat % 11 == 0) press(B); }
    }
    void fly_error(Vec goal) { const auto p = pad; steer(goal); pad = p; }
    // Too steep or too close to aim: back to the middle of all such objects first.
    bool retreating = false;
    bool retreat(const Thing& t) {
        const Vec to = t.position - w.player.position;
        const float distance = length(to), flat = std::hypot(to.x, to.z);
        Vec middle;
        float n = 0;
        for (const Thing& o : w.things) if (o.kind == t.kind && o.max_health == t.max_health && length(o.position - t.position) < 250) { middle = middle + o.position; ++n; }
        middle = n > 2 ? middle * (1 / n) : t.position - to * (60 / std::max(distance, 1.f));
        const float left = length(middle - w.player.position);
        if (t.serial != retreat_from) { retreating = false; retreat_from = t.serial; }
        if (std::abs(to.y) > flat || (distance < 14 && std::abs(yaw_error) > 0.6f)) retreating = true;
        if ((distance > 32 && std::abs(to.y) < 0.75f * flat) || left < 8) retreating = false;
        if (!retreating) return false;
        steer(middle);
        plan = std::format("getting away from {} at {:.1f}, {:.0f} m to go", name_of(t.name), distance, left);
        if (off() > 0.6f || speed > 0.8f) press(RB); else press(A);
        turn_around();
        return true;
    }
    uint32_t retreat_from = 0;
    void douse(const Thing& t) {
        const float distance = length(t.position - w.player.position);
        if (order.number("room", 0) > 0 && retreat(t)) return;
        steer(t.position);
        plan = std::format("dousing {}r{} {:.0f} at {:.1f} aim {:.2f} mine {:.2f}", name_of(t.name), t.radar, t.health, distance, off(), speed);
        turn_around();
        if (distance > 45 + 40 * speed && off() < 0.3f) press(A); else press(RB);
        // Pipes full of coolant burst under hail once they are frozen.
        if (order.number("hail", 0) > 0 && !mending) {
            if (t.serial != aimed_at) { aimed_at = t.serial; shooting = 0; }
            if (distance > 50 || off() > 0.15f) { if (shooting < 45) shooting = 0; return; }
            const int phase = shooting++ % 85;
            if (phase < 50) press(X);
            else if (phase > 54 && phase % 11 == 0) press(B);
        }
        else if (distance < 45 && off() < 0.12f && beat % 60 < 52) press(X);
    }
    bool mending = false;
    void hunt() {
        // "mend P": the ice beam repairs the door that raptors fly into.
        if (const float below = order.number("mend", 0); below > 0)
            if (const Thing* door = w.find(game::name_hash("TDestructible_HeatDoor01")); door && door->health > 0) {
                const float percent = 100 * door->health / door->max_health;
                mending = percent < (mending ? 90 : below);
                if (mending) return douse(*door);
            }
        const Thing* best = nullptr;
        float score = 1e9f;
        const bool objects_first = order.number("objects", 0) > 0 && std::ranges::any_of(w.things, [](const Thing& t) { return t.radar == 3 && !t.dead && t.health > 0; });
        if (!objects_first) for (const Thing& t : w.things) if (enemy(t)) if (const float s = length(t.position - w.player.position) * (t.serial == prey ? 0.7f : 1.f); s < score) { score = s; best = &t; }
        prey = best ? best->serial : 0;
        const auto boss = std::ranges::find_if(w.things, [](const Thing& t) { return t.is("xmenAIFSerpent"); });
        if (boss != w.things.end() && !boss->dead && boss->health > 0 && (!best || length(best->position - w.player.position) > order.number("near", 60))) return shell(*boss);
        if (best) return chase(*best);
        for (const Thing& t : w.things) {
            if ((t.radar != 3 && (t.serial != object || t.radar != 2)) || t.dead || t.health <= 0) continue;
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
    // Hail at something big from afar, turning away before he gets to it.
    bool leaving = false;
    void shell(const Thing& t) {
        const Vec aim_at = t.position + Vec{0, -order.number("height", 0), 0};
        const float distance = length(aim_at - w.player.position);
        if (distance < 50) leaving = true;
        if (distance > 105) leaving = false;
        steer(leaving ? w.player.position + (w.player.position - aim_at) : aim_at);
        turn_around();
        plan = std::format("{} {}r{} {:.0f} at {:.1f} aim {:.2f} mine {:.2f}", leaving ? "leaving" : "shelling", name_of(t.name), t.radar, t.health, distance, off(), speed);
        if (leaving || distance > 110) { if (off() < 0.4f) press(A); else press(RB); }
        else press(RB);
        if (leaving || distance > 130 || off() > 0.35f) return;
        if (t.radar != 2 && beat % 45 == 5) press(LB);
        if (beat % 11 == 0) press(B);
    }
    // ---- the order "giants": robots as high as houses that walk towards what he protects ----
    // Each has six power nodes, three at the back and three at the chest, which hail breaks. Their places are known only relative to
    // the bones, so the game's own aim has to find them; they were made right after their owner.
    struct Nodes { int front = 0, back = 0; float health = 0; bool top = false; }; // top: at the back only the highest is left
    Nodes nodes_of(const Thing& giant) const {
        uint32_t next = ~0u;
        for (const Thing& t : w.things) if (t.is("xmenAIGiantSentinel") && t.serial > giant.serial) next = std::min(next, t.serial);
        Nodes n;
        for (const Thing& t : w.things) {
            if (!t.is("xmenTargetableDestructible") || length(t.position) > 10 || t.serial < giant.serial || t.serial > next || t.dead || t.health <= 0) continue;
            ++(t.position.z < 0 ? n.back : n.front);
            if (t.position.z < 0) n.top = t.position.y < -5;
            n.health += t.health;
        }
        n.top = n.top && n.back == 1;
        return n;
    }
    bool to_station = true;
    float nodes_health = 0, own_health = 0;
    int nodes_left = 0;
    bool behind = true;
    uint64_t aimed = 0;                           // step of the last hit or of the last look for a target
    std::map<uint32_t, uint64_t> aiming;          // giants by serial number that aim at him with the laser, and since when
    // The beam comes 74 to 83 steps after a giant has begun to aim (task 1). The shield lasts 22.
    void lasers_ahead() {
        if (own_health > w.player.health + 12) log(std::format("hit by a laser, health {:.0f}", w.player.health));
        own_health = w.player.health;
        for (const Thing& t : w.things) {
            if (!t.is("xmenAIGiantSentinel")) continue;
            if (t.dead || t.health <= 0 || t.task != 1) { aiming.erase(t.serial); continue; }
            const uint64_t since = w.step - aiming.try_emplace(t.serial, w.step).first->second;
            if (since >= 69 && since < 84 && shield_ready()) { press(Y); kept.shielded = w.step; }
        }
    }
    void giants() {
        const Vec here = w.player.position;
        // Another giant in the line of fire draws the game's aim to its own nodes, which the nearer one covers with his body.
        const auto disturbed = [&](const Thing& giant, float side) {
            const Vec view = giant.axes.forward * -side;
            for (const Thing& t : w.things) {
                if (!t.is("xmenAIGiantSentinel") || t.dead || t.health <= 0 || t.serial == giant.serial) continue;
                const Vec to = t.position - giant.position;
                const Nodes n = nodes_of(t);
                if (dot(to, view) > 0.7f * length(to) && length(to) < 200 && (dot(t.axes.forward, view) < 0 ? n.front : n.back)) return true;
            }
            return false;
        };
        const Thing* giant = nullptr;
        for (const Thing& t : w.things) if (t.is("xmenAIGiantSentinel") && !t.dead && t.health > 0 && t.serial == prey) giant = &t;
        Nodes n;
        if (giant) n = nodes_of(*giant);
        const bool run_over = giant && !to_station && length(giant->position - here) < order.number("near", 45);
        if (!giant || !(behind ? n.back : n.front) || run_over) {
            float least = 1e9f;
            giant = nullptr;
            for (const Thing& t : w.things) {
                if (!t.is("xmenAIGiantSentinel") || t.dead || t.health <= 0) continue;
                const Nodes m = nodes_of(t);
                for (const float side : {-1.f, 1.f}) {
                    if (!(side < 0 ? m.back : m.front)) continue;
                    const float cost = length(t.position + t.axes.forward * (side * 80) - here) + (disturbed(t, side) ? 150 : 0);
                    if (cost < least) { least = cost; giant = &t; behind = side < 0; n = m; }
                }
            }
            to_station = true;
        }
        if (!giant) { plan = "waiting for a giant"; prey = 0; press(RB); return; }
        prey = giant->serial;
        const Vec facing = giant->axes.forward;
        const Vec body = giant->position + Vec{0, behind && n.top ? -26.f : -order.number("height", 15), 0};
        const float side = behind ? -1.f : 1.f, far = order.number("far", 110), near = order.number("near", 45);
        const float distance = length(body - here), aside = dot(here - body, facing) * side / std::max(distance, 1.f); // 1: exactly on the right side
        if (aside < 0.75f || distance < near) to_station = true;
        const Vec station = body + facing * (side * far);
        if (to_station && length(station - here) < 12) to_station = false;
        if (to_station) {
            // Around him, not through him.
            Vec way = station;
            if (dot(here - body, facing) * side < 0 || aside < 0.3f) {
                const Vec across{-facing.z, 0, facing.x};
                way = body + across * (dot(here - body, across) > 0 ? 40.f : -40.f) + facing * (side * 15);
                if (length(way - here) < 15) way = station;
            }
            steer(way);
            if (off() > 0.6f) press(RB); else if (speed < 1.2f) press(A);
            plan = std::format("around giant {} [{}] at {:.0f}, side {:.2f}, nodes {}+{}", giant->serial, text_of(giant->position), distance, aside, n.front, n.back);
            turn_around();
            return;
        }
        steer(body);
        turn_around();
        plan = std::format("hail at giant {} task {} r{} at {:.0f}, side {:.2f}, aim {:.2f}, nodes {}+{} {:.0f} speed {:.2f}", giant->serial, giant->task, giant->radar, distance, aside, off(), n.front, n.back, n.health, speed);
        const float wanted = side < 0 && distance > 45 ? 0.4f : 0.1f;
        if (speed < wanted && off() < 0.5f) press(A); else if (speed > wanted * 1.2f) press(RB);
        // The game's aim is on a node as long as nodes lose health.
        if (n.health < nodes_health) aimed = n.front + n.back < nodes_left ? 0 : w.step;
        nodes_health = n.health;
        nodes_left = n.front + n.back;
        if (off() > 0.3f) return;
        if (w.step > aimed + 30) { press(LB); aimed = w.step; }
        if (beat % 11 == 0) press(B);
    }
    // "freeze NAME": one object, with the ice beam, from where he is; he waits until it shows on the radar. He cannot hover, so
    // when he gets too close he flies back to where he began.
    void freeze() {
        const uint32_t name = game::name_hash(order.target);
        const Vec base = w.player.position;
        bool back = false;
        for (bool seen = false; !finished();) {
            observe();
            const Thing* t = w.find(name);
            if (!t && !seen) throw Stop{"there is no " + order.target};
            if (playing()) {
                const float distance = t ? length(t->position - w.player.position) : 0;
                if (distance < 17) back = true;
                if (length(base - w.player.position) < 6 || distance > 0.95f * length(base - (t ? t->position : base))) back = false;
                if (!t || t->dead || t->health <= 0) { if (seen) return; }
                else if (back) {
                    steer(base);
                    plan = std::format("back to {}, {:.0f} m", text_of(base), length(base - w.player.position));
                    if (off() > 0.6f || speed > 0.8f) press(RB); else press(A);
                    turn_around();
                }
                else if (seen = seen || t->radar == 3; seen) douse(*t);
                else { steer(t->position); press(RB); plan = "waiting for " + order.target; }
            }
            step();
        }
    }
    void own_order() override {
        if (order.verb == "freeze") return freeze();
        while (!finished()) { observe(); if (playing()) { if (order.verb == "giants") { giants(); lasers_ahead(); } else { hunt(); progress(); } } step(); }
    }
    // Once in ten seconds of a hunt: what is left, for finding out why one run takes longer than another.
    void progress() {
        if (beat % 300) return;
        int objects = 0, enemies = 0;
        float health = 0;
        for (const Thing& t : w.things) {
            if (t.dead || t.health <= 0) continue;
            if (enemy(t)) ++enemies;
            else if (t.radar == 3) { ++objects; health += t.health; }
        }
        log(std::format("{} objects left ({:.0f}), {} enemies, own health {:.0f}; {}", objects, health, enemies, w.player.health, plan));
    }
    // The frost shield lasts 22 steps and comes back 60 later; it is for places that hurt.
    void measure() {                              // his own speed, also from one order to the next
        const uint64_t passed = w.step - kept.step;
        speed = passed == 0 ? kept.speed : passed > 20 ? 0 : length(w.player.position - kept.place) / float(passed);
        velocity = passed && passed <= 20 ? (w.player.position - kept.place) * (1 / float(passed)) : Vec{};
        kept.place = w.player.position; kept.step = w.step; kept.speed = speed;
    }
    Vec velocity;
    // "dodge M": away from mines that would pass closer than M metres; they explode from about 14 m on.
    Vec dodge() {
        const float berth = order.number("dodge", 0);
        Vec push;
        if (berth <= 0) return push;
        for (const Thing& t : w.things) {
            if (!t.is("xmenMobile")) continue;
            Track& k = kept.mines[t.serial];
            if (k.step && w.step > k.step) k.speed = (t.position - k.position) * (1 / float(w.step - k.step));
            k.position = t.position; k.step = w.step;
            const Vec off = t.position - w.player.position, closing = k.speed - velocity;
            const float rate = dot(closing, closing), when = rate > 0.01f ? -dot(off, closing) / rate : 0;
            if (when < 0 || when > 55) continue;
            const Vec miss = off + closing * when;
            const float distance = length(miss);
            if (distance >= berth) continue;
            if (when < 7 && shield_ready()) { press(Y); kept.shielded = w.step; }
            const Vec ahead = w.player.axes.forward;
            push = push + (distance > 1 ? miss * (-1 / distance) : Vec{ahead.z, 0, -ahead.x}) * (berth - distance);
        }
        std::erase_if(kept.mines, [&](const auto& m) { return m.second.step != w.step; });
        const float much = length(push);
        return much > berth ? push * (berth / much) : push;
    }
    bool shield_ready() const { return !kept.shielded || w.step < kept.shielded || w.step > kept.shielded + 84; }
    // Steps until the next place that hurts, up to 40; "it" gets its name.
    float hurts_in(std::string& it) const {
        const Vec here = w.player.position, ahead = w.player.axes.forward;
        float soonest = 40;
        // "harmless N": the electric trap N does not hurt; the shield is kept for the one behind it.
        const std::string harmless = order.numbers.contains("harmless") ? std::format("Trigger_AmbElecTrap{:.0f}", order.number("harmless", 0)) : "";
        for (const Thing& t : w.things) {
            const bool turret = t.is("xmenTurret") && !t.dead && t.health > 0 && order.numbers.contains("dodge");
            if (!t.is("xmenTriggerHurt") && !t.is("xmenTrigger") && !turret) continue;
            const Vec to = t.position - here;
            const float along = dot(to, ahead), distance = length(to), steps = std::max(along - 4, 0.f) / std::max(speed, 0.1f);
            if (along < 0 || steps > soonest || std::sqrt(std::max(distance * distance - along * along, 0.f)) > (turret ? 32 : t.is("xmenTriggerHurt") ? order.number("fence", 16) : 16)) continue;
            // Some electric fences hurt without a place of their own; the trigger of their sound tells where they are.
            if (t.is("xmenTrigger")) if (const std::string n = name_of(t.name); (!n.starts_with("Trigger_AmbElecTrap") && !n.starts_with("Trigger_AmbLaser")) || n == harmless) continue;
            soonest = steps; it = name_of(t.name);
        }
        return soonest;
    }
    void shield() {
        std::string it;
        const float steps = hurts_in(it);
        if (it.empty()) return;
        if (shield_ready()) {
            if (steps > 7) return;
            press(Y);
            kept.shielded = w.step;
            log(std::format("shield against {} in {:.0f} steps", it, steps));
        } else if (w.player.health < order.number("careful", 1000) && float(kept.shielded + 84 - w.step) > steps - 5 && w.step > kept.shielded + 15) {
            pad.buttons = 0; press(RB);           // slower, until the shield is back
        }
    }
    // With "speed M" (metres a second) he keeps that speed on the way, slower in curves; for tunnels. "nx, ny, nz" is the place after
    // this one: he cuts the corner towards it.
    bool go(Vec goal, float within) override {
        const float wanted = order.number("speed", 0) / 30;
        if (wanted <= 0) return fly(goal, within);
        const Vec here = w.player.position, to = goal - here;
        const float left = length(to);
        measure();
        Vec aim = goal;
        const float look_ahead = 10 + 12 * speed;
        bool passed = left < 4 * within && dot(to, w.player.axes.forward) < 0; // no second try once it is behind him
        if (order.numbers.contains("nx")) {
            const Vec next{order.number("nx", 0), order.number("ny", 0), order.number("nz", 0)}, on = next - goal;
            const float leg = length(on);
            if (left < look_ahead) aim = goal + on * (std::min(look_ahead - left, leg) / std::max(leg, 0.1f));
            passed = passed || (left < 25 && dot(to, on) < 0) || left < 0.35f * look_ahead;
        }
        if (passed || left < within) return true;
        aim = aim + dodge();
        steer(aim);
        float cruise = wanted;                    // "follow M": as fast as it takes to stay M metres behind him
        if (const float behind = order.number("follow", 0); behind > 0)
            for (const Thing& t : w.things) if (hunted(t)) cruise = std::clamp(wanted * (0.6f + 0.02f * (length(t.position - here) - behind)), 0.2f, 1.3f * wanted);
        const float reach = std::max(length(aim - here), 5.f), allowed = std::clamp(0.03f * reach / std::max(off(), 0.05f), 0.12f, cruise);
        plan = std::format("flying to {} at {:.0f} m, {:.2f} off, speed {:.2f}", text_of(goal), left, off(), speed);
        if (speed < allowed) press(A); else if (speed > allowed * (wanted > 1.2f ? 1.03f : 1.15f)) press(RB); // walls hurt from 47 m/s on
        turn_around();
        shield();
        if (order.number("hail", 0) > 0) hail_ahead();
        return false;
    }
    // The one that flees with something and has to be shot down on the way: a mission object with a mind of its own.
    static bool hunted(const Thing& t) { return t.brain == "FlySentRabbit" && !t.dead && t.health > 0; }
    // On the way: hail at whoever is in front of him. The game leads the shots by itself once somebody is aimed at.
    void hail_ahead() {
        const Vec here = w.player.position, ahead = w.player.axes.forward;
        const Thing* best = nullptr;
        float score = 1e9f;
        for (const Thing& t : w.things) {
            const bool wanted = hunted(t);
            const bool device = order.number("hail", 0) > 1 && (t.is("xmenTurret") || t.is("xmenMobile")) && !t.dead && t.health > 0;
            if (!enemy(t) && !wanted && !device) continue;
            const Vec to = t.position - here;
            const float distance = length(to), angle = std::acos(std::clamp(dot(to, ahead) / std::max(distance, 0.1f), -1.f, 1.f));
            if (distance > 125 || angle > 0.35f) continue;
            if (const float s = distance + 100 * angle - (t.radar == 2 ? 40 : 0) - (wanted ? 200 : 0); s < score) { score = s; best = &t; }
        }
        if (!best) return;
        plan += std::format(", hail at {} {:.0f} r{} {:.0f} m", name_of(best->name), best->health, best->radar, length(best->position - here));
        if (best->radar != 2 && w.step % 20 == 5) press(LB);
        if (w.step % 11 == 0) press(B);
    }
};
} // namespace
constexpr std::string_view kNumbers[] = {"speed", "nx", "ny", "nz", "careful", "objects", "hail", "mend", "room", "height", "near", "far", "follow", "fence", "dodge", "harmless"};
constexpr Verb kVerbs[] = {{"hunt", Takes::Nothing}, {"giants", Takes::Nothing}, {"freeze", Takes::Name}};
const Character iceman{7, "Iceman", kVerbs, kNumbers, [](const Session& s) -> std::unique_ptr<Pilot> { return std::make_unique<Iceman>(s); }};
} // namespace xmn::app::autopilot
