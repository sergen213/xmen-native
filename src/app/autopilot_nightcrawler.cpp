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
    int rhythm = 0;
    void attack(const Thing& enemy) override {
        const float reach = 2.0f;
        const float distance = length(enemy.position - w.player.position);
        plan = std::format("fighting {} {:.0f}/{:.0f} at {:.1f} task {}", name_of(enemy.name), enemy.health, enemy.max_health, distance, enemy.task);
        if (distance > reach + 0.6f) { approach(enemy.position, reach); rhythm = 0; return; }
        path.clear();
        walk(enemy.position - w.player.position, distance > 1.2f ? 1.f : 0.5f);
        if (rhythm < 2) press(order.buttons[blow % order.buttons.size()]);
        if (++rhythm == 7) { rhythm = 0; ++blow; }
    }
    void own_order() override { order.verb == "heal" ? heal() : teleport(); }
    void teleport() {
        plan = "aiming a teleport at " + text_of(*order.place);
        while (!(w.can_teleport && length(w.teleport_to - *order.place) < order.within)) { look(*order.place); step(); }
        const Vec to = w.teleport_to, from = w.player.position;
        for (int i = 0; i < 60 && (i < 5 || length(w.player.position - from) < 1); ++i) { if (i < 3) press(RB); step(); }
        for (int i = 0; i < 15; ++i) step();
        log(std::format("teleported to {}, at {}", text_of(to), text_of(w.player.position)));
    }
};
constexpr Verb kVerbs[] = {{"heal", Takes::Nothing}, {"teleport", Takes::Place}};
} // namespace
const Character nightcrawler{2, "Nightcrawler", kVerbs, {}, [](const Session& s) -> std::unique_ptr<Pilot> { return std::make_unique<Nightcrawler>(s); }};
} // namespace xmn::app::autopilot
