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
            approach(enemy.position, reach);
            rhythm = 0;
            // Straight to somebody who shoots, instead of through his fire.
            const float leap = order.number("leap", 0);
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
        else teleport();
    }
    // Heals until somebody hits him: the shadow is gone then and comes back only after a while.
    void hide() {
        plan = "healing";
        const float full = w.player.max_health - 0.5f;
        for (float best = w.player.health; !finished() && w.player.health < full;) {
            if (playing() && beat % 60 > 3) heal_button();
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
    void teleport() {
        plan = "aiming a teleport at " + text_of(*order.place);
        while (!(w.can_teleport && length(w.teleport_to - *order.place) < order.within)) { look(*order.place); step(); }
        const Vec to = w.teleport_to, from = w.player.position;
        for (int i = 0; i < 60 && (i < 5 || length(w.player.position - from) < 1); ++i) { if (i < 3) press(RB); step(); }
        for (int i = 0; i < 15; ++i) step();
        log(std::format("teleported to {}, at {}", text_of(to), text_of(w.player.position)));
    }
};
constexpr Verb kVerbs[] = {{"heal", Takes::Nothing}, {"teleport", Takes::Place}, {"survey", Takes::Nothing}};
constexpr std::string_view kNumbers[] = {"leap"}; // teleports to enemies up to so many metres away
} // namespace
const Character nightcrawler{2, "Nightcrawler", kVerbs, kNumbers, [](const Session& s) -> std::unique_ptr<Pilot> { return std::make_unique<Nightcrawler>(s); }};
} // namespace xmn::app::autopilot
