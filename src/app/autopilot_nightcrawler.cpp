// Nightcrawler: blows, teleports, healing in the shadow.
#include "app/autopilot_core.h"
#include <algorithm>
#include <cmath>
#include <format>

namespace xmn::app::autopilot {
namespace {
class Nightcrawler final : public Pilot {
public:
    using Pilot::Pilot;

private:
    size_t blow = 0;
    int rhythm = 0, since_leap = 0;
    void attack(const Thing& enemy) override {
        const float reach = 2.0f;
        const float distance = length(enemy.position - w.player.position);
        plan = std::format("fighting {} {:.0f}/{:.0f} at {:.1f} task {}", name_of(enemy.name), enemy.health, enemy.max_health, distance, enemy.task);
        if (distance > reach + 0.6f) {
            rhythm = 0;
            // Straight to somebody who shoots, instead of through his fire; with "hunt" also to those who are too far away for that.
            const float leap = order.number("leap", 0);
            const bool beside = distance < 8 && std::abs(enemy.position.y - w.player.position.y) < 2;
            if (distance < order.number("hunt", 0) && (hop_rest > 0 || (!beside && (distance > leap || since_leap > 60)))) {
                seek(enemy.position);
                if (hop_rest > 0) since_leap = 0;  // from the new place the attack may work again
                return;
            }
            approach(enemy.position, reach);
            if (distance > leap) return;
            if (since_leap++ % 16 < 2) press(B);
            return;
        }
        since_leap = 0;
        path.clear();
        walk(enemy.position - w.player.position, distance > 1.2f ? 1.f : 0.5f);
        if (rhythm < 2) press(order.buttons[blow % order.buttons.size()]);
        if (++rhythm == 7) { rhythm = 0; ++blow; }
    }
    void own_order() override {
        if (order.verb == "heal") hide();
        else if (order.verb == "survey") survey();
        else if (order.verb == "hop") travel();
        else teleport();
    }
    // Heals until somebody hits him: the shadow is gone then and comes back only after a while.
    void hide() {
        plan = "healing";
        const float full = w.player.max_health - 0.5f;
        for (float best = w.player.health, last = 0; !finished() && w.player.health < full;) {
            // Held down; when nothing happens he lets go and tries again.
            if (playing() && beat % 60 > 3) heal_button();
            else if (w.player.health > last + 2) { last = w.player.health; beat = 4; heal_button(); }
            step();
            best = std::max(best, w.player.health);
            if (w.player.health < best - 1) { log("somebody broke the healing off"); break; }
        }
    }
    // For writing scripts: looks around and logs the places that the game offers for a teleport from here.
    void survey() {
        plan = "looking for places to teleport to";
        std::vector<Vec> seen;
        for (const float pitch : {0.9f, 0.6f, 0.35f, 0.1f, -0.15f, -0.4f, -0.7f}) for (int i = 0; i < 36; ++i) {
            const float yaw = float(i) * 0.1745f;
            for (int patience = 0; patience < 40; ++patience) {
                const bool there = look(w.camera + Vec{std::sin(yaw) * std::cos(pitch), -std::sin(pitch), std::cos(yaw) * std::cos(pitch)} * 10);
                step();
                if (w.can_teleport && std::ranges::none_of(seen, [&](Vec v) { return length(v - w.teleport_to) < 1.5f; })) seen.push_back(w.teleport_to);
                if (there) break;
            }
        }
        std::ranges::sort(seen, {}, &Vec::y);
        for (const Vec v : seen) log(std::format("a teleport goes to {}, {:.1f} m away", text_of(v), length(v - w.player.position)));
    }
    // One step of getting closer by teleports: looks around in the direction of the goal and takes a place that brings him clearly
    // nearer; the longer he looks, the less he asks for. True while a teleport is under way.
    int hop_search = 0, hop_rest = 0;
    std::vector<Vec> hopped;                      // the last places
    bool start_hop() {
        if (hopped.size() > 5) hopped.erase(hopped.begin());
        hopped.push_back(w.teleport_to);
        hop_rest = 26; hop_search = 0;
        return true;
    }
    bool hop(Vec goal) {
        plan = "hopping to " + text_of(goal);
        if (hop_rest > 0) { if (hop_rest-- > 24) press(RB); return true; }
        const float distance = length(goal - w.player.position), gain = distance - length(goal - w.teleport_to);
        if (w.can_teleport && gain > std::max(1.5f, std::min(9.f, distance * 0.6f) - 0.08f * float(hop_search))) {
            log(std::format("hops to {}, {:.1f} m nearer to {}", text_of(w.teleport_to), gain, text_of(goal)));
            return start_hop();
        }
        if (hop_search > 200) {                   // nothing leads nearer from here: any other place, and try again from there
            const bool been = std::ranges::any_of(hopped, [&](Vec v) { return length(v - w.teleport_to) < 3; });
            if (w.can_teleport && !been && length(w.teleport_to - w.player.position) > 5) { log("hops away to " + text_of(w.teleport_to)); return start_hop(); }
            const float yaw = float(hop_search++ - 200) * 0.05f, pitch = 0.5f * std::sin(yaw * 0.37f);
            look(w.camera + Vec{std::sin(yaw) * std::cos(pitch), -std::sin(pitch), std::cos(yaw) * std::cos(pitch)} * 10);
            if (hop_search > 600) { hopped.clear(); hop_search = 0; }
            return false;
        }
        constexpr float kAround[][2] = {{0, 0}, {0, 0.15f}, {0.2f, 0}, {-0.2f, 0}, {0, -0.2f}, {0.35f, 0.2f}, {-0.35f, 0.2f}, {0, 0.4f}, {0.5f, 0}, {-0.5f, 0}, {0.3f, -0.3f}, {-0.3f, -0.3f}, {0, -0.5f}};
        const auto& around = kAround[size_t(hop_search++ / 10) % std::size(kAround)];
        const Vec to = goal - w.camera;
        const float yaw = std::atan2(to.x, to.z) + around[0], pitch = std::atan2(-to.y, std::hypot(to.x, to.z)) + around[1];
        look(w.camera + Vec{std::sin(yaw) * std::cos(pitch), -std::sin(pitch), std::cos(yaw) * std::cos(pitch)} * 10);
        return false;
    }
    // Down from a perch: a jump well away from it, or he would catch hold of it again. Another direction each time, over floor that
    // is connected with the goal.
    int falling = 0, falls = 0;
    Vec away{};
    void fall(Vec goal) {
        if (falling == 0) {
            for (int i = 0; i < 8; ++i) {
                const float angle = float(falls++ * 3 % 8) * 0.7854f;
                away = {std::sin(angle), 0, std::cos(angle)};
                Vec landing = w.player.position + away * 7;
                landing.y = goal.y;
                if (!grid.path(landing, goal).empty()) break;
            }
        }
        walk(away);
        if (falling > 1 && falling < 14) press(A);
        if (++falling > 45) { falling = 0; hop_search = 0; }
    }
    // Hops; when no place is nearer, he goes on foot for a while or jumps down, and then hops anywhere else.
    int on_foot = 0;
    bool walked = false;
    void seek(Vec goal) {
        const float below = goal.y - w.player.position.y;
        const int patience = below > 3 && flat_distance(goal, w.player.position) < 10 ? 30 : 200; // right above it only a jump helps
        if (hop_rest > 0 || (hop_search <= patience && falling == 0) || walked || below < -3) { if (hop(goal)) walked = false; }
        else if (below > 3 || falling > 0) { fall(goal); walked = falling == 0 && falls % 3 == 0; }
        else {
            approach(goal, 1);
            if (++on_foot > 60) { on_foot = 0; hop_search = 0; walked = true; }
        }
    }
    // To a place at any height.
    void travel() {
        const Vec goal = *order.place;
        for (int close = 0; !finished();) {
            const Vec here = w.player.position;
            if (hop_rest == 0 && flat_distance(here, goal) < order.within && std::abs(here.y - goal.y) < 2) break;
            const Thing* e = order.fight && playing() && hop_rest == 0 ? nearest_enemy(std::min(order.radius, 25.f)) : nullptr;
            const bool near = std::abs(here.y - goal.y) < 2 && flat_distance(here, goal) < 6;
            if (e) attack(*e);
            else if (playing() && near && hop_rest == 0) {
                // From a railing beside it he has to jump.
                if (++close % 120 < 80) approach(goal, order.within);
                else { walk(goal - here); if (close % 120 < 92) press(A); }
            }
            else if (playing()) seek(goal);
            step();
        }
    }
    // Until the game offers the place. When it does not while he looks straight at it, he looks around it, further off each time.
    void aim(Vec place) {
        const auto offered = [&] { return w.can_teleport && length(w.teleport_to - place) < order.within; };
        for (int i = 0; i < 40; ++i) { if (offered()) return; look(place); step(); }
        for (int ring = 1;; ring = ring % 5 + 1) for (int corner = 0; corner < 8; ++corner) {
            const float angle = float(corner) * 0.7854f, off = float(ring) * 0.09f;
            for (int patience = 0; patience < 25; ++patience) {
                if (offered()) return;
                const Vec to = place - w.camera;
                const float yaw = std::atan2(to.x, to.z) + off * std::cos(angle), pitch = std::atan2(-to.y, std::hypot(to.x, to.z)) + off * std::sin(angle);
                const bool there = look(w.camera + Vec{std::sin(yaw) * std::cos(pitch), -std::sin(pitch), std::cos(yaw) * std::cos(pitch)} * 10);
                step();
                if (there) break;
            }
        }
    }
    void teleport() {
        plan = "aiming a teleport at " + text_of(*order.place);
        aim(*order.place);
        const Vec to = w.teleport_to, from = w.player.position;
        for (int i = 0; i < 60 && (i < 5 || length(w.player.position - from) < 1); ++i) { if (i < 3) press(RB); step(); }
        for (int i = 0; i < 15; ++i) step();
        log(std::format("teleported to {}, at {}", text_of(to), text_of(w.player.position)));
    }
};
constexpr Verb kVerbs[] = {{"heal", Takes::Nothing}, {"teleport", Takes::Place}, {"survey", Takes::Nothing}, {"hop", Takes::Place}};
constexpr std::string_view kNumbers[] = {"leap", "hunt"}; // how far away enemies may be for the teleport attack; for hopping after them
} // namespace
const Character nightcrawler{2, "Nightcrawler", kVerbs, kNumbers, [](const Session& s) -> std::unique_ptr<Pilot> { return std::make_unique<Nightcrawler>(s); }};
} // namespace xmn::app::autopilot
