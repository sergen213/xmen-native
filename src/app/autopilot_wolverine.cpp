// Wolverine: claws, fury, blocking, evading, healing, Storm's lightning.
#include "app/autopilot_core.h"
#include <algorithm>
#include <cmath>
#include <format>

namespace xmn::app::autopilot {
namespace {
constexpr int kStrikes = 1;                       // Thing::task: a blow is on its way
constexpr int kStaggers = 28;                     // he has been hit
constexpr float kClaws = 2.0f;                    // reach

class Wolverine final : public Pilot {
public:
    using Pilot::Pilot;

private:
    size_t blow = 0;
    int rhythm = 0;
    uint64_t called = 0;                          // when Storm was asked last
    float last_health = 0;
    std::string last_state;
    std::map<uint32_t, uint64_t> struck;          // since when somebody strikes
    std::map<uint32_t, bool> spent;               // his blow has been blocked, or has missed
    bool blocked_before = false;                  // the block button was down in the last step
    Vec place_before;
    int age(const Thing& t) const { const auto it = struck.find(t.address); return it == struck.end() ? -1 : int(w.step - it->second); }

    void watch() {
        for (const Thing& t : w.things)
            if (t.task != kStrikes || t.dead) { struck.erase(t.address); spent.erase(t.address); }
            else struck.try_emplace(t.address, w.step);
        // A blow against the block pushes him back; the other one needs a moment then.
        const bool pushed = blocked_before && flat_distance(w.player.position, place_before) > 0.08f;
        for (const Thing& t : w.things) {
            const int a = age(t);
            const bool lance = t.brain.starts_with("Lancer"); // strikes two or three times in a row
            if (a > (lance ? 50 : 22) || (pushed && a > 7 && !lance)) spent[t.address] = true;
        }
        place_before = w.player.position;
        blocked_before = false;
        std::string state = std::format("mission step {}", w.mission_step);
        for (const auto& g : w.goals) if (g.active()) state += " " + name_of(g.name);
        for (const auto& m : w.marks) if (m.objective) state += " mark " + text_of(m.position);
        if (state != last_state) log(last_state = state);
        if (w.player.health < last_health - 8) {
            std::string all;
            for (const Thing& t : w.things)
                if (length(t.position - w.player.position) < 5 && enemy(t))
                    all += std::format(" | {} {:.0f} at {:.1f} task {} age {}", t.brain, t.health, length(t.position - w.player.position), t.task, age(t));
            log(std::format("lost {:.0f} of {:.0f} while {}{}", last_health - w.player.health, last_health, plan, all));
        }
        last_health = w.player.health;
    }
    // Healing needs him to stand still and to hold the button. The game shows a sign when he could heal; it goes out while he does.
    int resting = 0;                              // steps since he began
    float rested = 0;                             // health a second ago
    bool rest(float below) {
        const float health = w.player.health;
        const bool useful = health < w.player.max_health * (resting ? 0.99f : below) && !w.power_on && !nearest_enemy(12);
        if (!useful || (!resting && !w.can_heal)) { resting = 0; return false; }
        if (resting % 30 == 0) {
            if (resting > 30 && health < rested + 2) { resting = 0; return false; }
            rested = health;
        }
        ++resting;
        plan = "healing";
        heal_button();
        return true;
    }
    int leap = 0;                                 // steps since he jumped at somebody
    Vec place_was;
    bool leapt(const Thing& t) const { const int l = int(order.number("leap", 1)); return !w.power_on && t.task != kStaggers && (l > 1 || (l && t.brain.starts_with("Lancer"))); }
    void attack(const Thing& wanted) override {
        watch();
        if (rest(order.number("rest", 85) / 100)) return;
        // Whoever strikes is dangerous. Early enough a blow of his own stops the other one; later he blocks.
        const Thing* target = &wanted;
        int strikers = 0, oldest = -1;
        for (const Thing& t : w.things) {
            const float d = length(t.position - w.player.position);
            if (!enemy(t) || t.task != kStrikes || d > (t.brain.starts_with("Lancer") ? 3.2f : 2.6f)) continue;
            if (!spent[t.address]) oldest = std::max(oldest, age(t));
            if (!strikers++ || d < length(target->position - w.player.position)) target = &t;
        }
        // From the air he reaches over a lance, and the other one staggers.
        if (leap) {
            plan = std::format("leaping at {} {:.0f}/{:.0f}", target->brain, target->health, target->max_health);
            walk(target->position - w.player.position);
            if (leap <= 3) press(A);
            if (leap == int(order.number("air", 8)) || leap == int(order.number("air", 8)) + 1) press('Y');
            const bool stands = std::abs(w.player.position.y - place_was.y) < 0.005f;
            place_was = w.player.position;
            leap = ++leap > 36 || (leap > 13 && stands) ? 0 : leap;
            rhythm = 0;
            return;
        }
        const Vec to = target->position - w.player.position;
        const float distance = length(to);
        plan = std::format("fighting {} {} {:.0f}/{:.0f} at {:.1f} task {}", name_of(target->name), target->brain, target->health, target->max_health, distance, target->task);
        if (distance > kClaws + (leapt(*target) ? 1.4f : 0.6f)) { approach(target->position, kClaws); rhythm = 0; return; }
        path.clear();
        if (leapt(*target) && !target->is("xmenDestructible") && distance > 1.4f && (oldest < 6 || target->brain.starts_with("Lancer"))) {
            leap = 1; place_was = w.player.position; walk(to); press(A); return;
        }
        if (!w.power_on && w.power >= 99.5f) { if (beat % 10 < 2) press(LB); return; } // fury
        if (!w.power_on && oldest >= int(order.number("block", 3))) { plan += " blocking"; press(RB); blocked_before = true; rhythm = 0; return; }
        walk(to, distance > 1.2f ? 1.f : 0.5f);
        // In fury the heavy attack pins one enemy to the floor and wastes the time.
        const char button = strikers > 1 && !w.power_on ? 'B' : w.power_on ? 'X' : order.buttons[blow % order.buttons.size()];
        if (rhythm < 2) press(button);
        if (++rhythm >= int(order.number("beat", 7))) { rhythm = 0; ++blow; }
    }
    // Some objects that a mission wants destroyed have no mark of their own; the objective's mark is on them.
    void play() override {
        watch();
        const auto near = [&](const Thing& t, Vec v) { return t.is("xmenDestructible") && !t.dead && t.health > 1 && flat_distance(t.position, v) < 1; };
        if (playing()) {
            for (const auto& m : w.marks) if (m.objective)
                if (const auto t = std::ranges::find_if(w.things, [&](const Thing& o) { return near(o, m.position); }); t != w.things.end()) return attack(*t);
            if (!nearest_enemy(std::min(order.radius, 25.f)) && rest(0.95f)) return;
        }
        Pilot::play();
    }
    void own_order() override { heal(); }
};
constexpr Verb kVerbs[] = {{"heal", Takes::Nothing}};
constexpr std::string_view kNumbers[] = {"block", "rest", "leap", "air", "beat"}; // blocks blows that began so many steps ago; heals below so many percent of health between fights
} // namespace
const Character wolverine{0, "Wolverine", kVerbs, kNumbers, [](const Session& s) -> std::unique_ptr<Pilot> { return std::make_unique<Wolverine>(s); }};
} // namespace xmn::app::autopilot
