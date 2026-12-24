// Wolverine: claws, fury, blocking, healing.
#include "app/autopilot_core.h"
#include <algorithm>
#include <cmath>
#include <format>

namespace xmn::app::autopilot {
namespace {
class Wolverine final : public Pilot {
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
        if (!w.power_on && w.power >= 99.5f) { if (beat % 10 < 2) press(LB); return; } // fury
        if (!w.power_on && w.player.health < w.player.max_health * order.number("guard", 70) / 100 && blows_near()) { press(RB); rhythm = 0; return; }
        walk(enemy.position - w.player.position, distance > 1.2f ? 1.f : 0.5f);
        if (rhythm < 2) press(order.buttons[blow % order.buttons.size()]);
        if (++rhythm == 7) { rhythm = 0; ++blow; }
    }
    void own_order() override { heal(); }
};
constexpr Verb kVerbs[] = {{"heal", Takes::Nothing}};
constexpr std::string_view kNumbers[] = {"guard"}; // blocks below so many percent of health
} // namespace
const Character wolverine{0, "Wolverine", kVerbs, kNumbers, [](const Session& s) -> std::unique_ptr<Pilot> { return std::make_unique<Wolverine>(s); }};
} // namespace xmn::app::autopilot
