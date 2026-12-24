// Wolverine: claws, fury, blocking, evading, healing, Storm's lightning.
#include "app/autopilot_core.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <format>

namespace xmn::app::autopilot {
namespace {
constexpr int kStrikes = 1;                       // Thing::task: a blow is on its way
constexpr int kStaggers = 28;                     // he has been hit
constexpr float kClaws = 2.0f;                    // reach

// Somebody's usual blows. Fortitude: how much of it blocks them, which is the damage and twice the severe damage in the game's table of
// attacks; whatever is stronger goes through the block unweakened. Reach in metres. Then the steps between which the blows of his
// combination arrive, counted from the beginning of the task; measured.
struct Style { std::string_view brain; float fortitude, reach; std::array<std::pair<int, int>, 3> blows; };
constexpr Style kStyles[] = {
    {"LabTech", 30, 2.6f, {{{6, 13}, {28, 36}, {45, 52}}}}, // guards with clubs
    {"SlicerEz", 10, 2.6f, {{{9, 20}, {32, 42}}}},
    {"SlicerH", 50, 2.6f, {{{9, 20}, {32, 42}}}},
    {"Slicer", 24, 2.6f, {{{9, 20}, {32, 42}}}},
    {"LancerEZ", 20, 4, {{{7, 50}}}},
    {"LancerH", 50, 4, {{{7, 50}}}},
    {"Lancer", 30, 4, {{{7, 50}}}},
    {"BruiserH", 50, 2.6f, {{{6, 13}, {28, 36}, {45, 52}}}},
    {"SldGrtWO", 10, 2.6f, {{{10, 19}}}},
    {"RLGruntWO", 10, 2.6f, {{{0, 8}}}},
    {"LdyDeath", 20, 2.6f, {{{5, 30}}}},
    {"Wind", 44, 2.6f, {{{5, 30}}}},
    {"", 10, 2.6f, {{{5, 30}}}},
};
float g_fortitude = 20;                           // without an upgrade; "auto fortitude" tells how much he has
const Style& style(const Thing& t) { return *std::ranges::find_if(kStyles, [&](const Style& s) { return t.brain.starts_with(s.brain); }); }
float needed(const Thing& t) { return t.brain == "LabTech" && t.max_health <= 30 ? 20 : style(t).fortitude; }

class Wolverine final : public Pilot {
public:
    using Pilot::Pilot;

private:
    uint32_t struck_at = 0;                       // whom he fights, with how much health, and when that became less
    float its_health = 0;
    uint64_t hit_at = 0;
    size_t blow = 0;
    int rhythm = 0;
    uint64_t called = 0;                          // when Storm was asked last
    float last_health = 0;
    std::string last_state;
    std::map<uint32_t, uint64_t> struck;          // since when somebody strikes
    int age(const Thing& t) const { const auto it = struck.find(t.address); return it == struck.end() ? -1 : int(w.step - it->second); }

    void watch() {
        for (const Thing& t : w.things)
            if (t.task != kStrikes || t.dead) struck.erase(t.address);
            else struck.try_emplace(t.address, w.step);
        std::string state = std::format("mission step {}", w.mission_step);
        for (const auto& g : w.goals) if (g.active()) state += " " + name_of(g.name);
        for (const auto& m : w.marks) if (m.objective) state += " mark " + text_of(m.position);
        if (state != last_state) log(last_state = state);
        if (w.player.health < last_health - 3) {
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
    uint64_t no_rest = 0;                         // until this step
    float rested = 0;                             // health a second ago
    bool rest(float below) {
        const float health = w.player.health;
        // Something hurts him here, for example fire: elsewhere, later.
        if (resting && health < last_health - 2) no_rest = w.step + 150;
        for (const Thing& t : w.things) if (t.is("xmenTriggerHurt") && flat_distance(t.position, w.player.position) < 3.2f && std::abs(t.position.y - w.player.position.y) < 3) no_rest = std::max(no_rest, w.step + 1);
        if (w.step < no_rest) { resting = 0; last_health = health; return false; }
        const bool useful = health < w.player.max_health * (resting ? 0.99f : below) && !w.power_on && !nearest_enemy(12);
        if (!useful || (!resting && !w.can_heal)) { resting = 0; return false; }
        if (resting % 30 == 0) {
            if (resting > 30 && health < rested + 2) { resting = 0; return false; }
            rested = health;
        }
        ++resting;
        last_health = health;
        plan = "healing";
        heal_button();
        return true;
    }
    int evading = 0;
    int leap = 0;                                 // steps since he jumped at somebody
    Vec place_was;
    bool leapt(const Thing& t) const { const int l = int(order.number("leap", 1)); return !w.power_on && t.task != kStaggers && (l > 1 || (l && t.brain.starts_with("Lancer"))); }
    // Somebody behind a closed door cannot be reached; after ten seconds without coming closer he is left alone for a while.
    std::map<uint32_t, uint64_t> left_alone;
    uint32_t chased = 0;
    float closest = 0;
    uint64_t closer_at = 0;
    bool ignored(const Thing& t) {
        const auto it = left_alone.find(t.address);
        if (it != left_alone.end() && w.step < it->second) return true;
        const float d = length(t.position - w.player.position);
        if (t.address != chased || d < closest - 0.5f || d < 4) { chased = t.address; closest = d; closer_at = w.step; }
        if (w.step - closer_at > 240) { left_alone[t.address] = w.step + 900; log("cannot reach " + name_of(t.name)); path.clear(); return true; }
        return false;
    }
    const Thing* reachable(float radius) const {
        const Thing* best = nullptr;
        for (const Thing& t : w.things) {
            const auto it = left_alone.find(t.address);
            if (!enemy(t) || (it != left_alone.end() && w.step < it->second)) continue;
            const float d = length(t.position - w.player.position);
            if (d < radius && (!best || d < length(best->position - w.player.position))) best = &t;
        }
        return best;
    }
    void attack(const Thing& wanted) override { fight(wanted); keep_off_fire(); }
    // Plates in the floor that let flames out under him: slides along them instead of stepping on them.
    void keep_off_fire() {
        if (!pad.x && !pad.y) return;
        const auto flat = [](Vec v) { const float l = std::hypot(v.x, v.z); return l > 1e-4f ? Vec{v.x / l, 0, v.z / l} : Vec{}; };
        Vec d = flat(w.view.right) * (float(pad.x) / 32767) + flat(w.view.forward) * (float(-pad.y) / 32767);
        bool changed = false;
        for (const Thing& t : w.things) {
            if (!t.is("xmenTriggerHurt") || std::abs(t.position.y - w.player.position.y) > 3 || !name_of(t.name).starts_with("TriggerHurt_Flame")) continue;
            const float distance = flat_distance(t.position, w.player.position);
            const Vec out = flat(w.player.position - t.position), aside{out.z, 0, -out.x};
            const float inwards = -dot(d, out);
            if (distance > 2.2f || inwards <= 0) continue;
            d = flat(aside * (dot(d, aside) < 0 ? -1.f : 1.f) + out * (distance < 1.6f ? 0.7f : 0.f));
            changed = true;
        }
        if (changed) { pad.x = pad.y = 0; walk(d, 1); }
    }
    bool go(Vec goal, float within) override { const bool there = approach(goal, within); keep_off_fire(); return there; }
    void fight(const Thing& wanted) {
        watch();
        if (rest(order.number("rest", 85) / 100)) return;
        // Whoever strikes is dangerous. Early enough a blow of his own stops the other one; later he blocks.
        const Thing* target = &wanted;
        if (ignored(wanted)) {
            target = reachable(std::min(order.radius, 25.f));
            if (!target) {
                plan = "leaving " + name_of(wanted.name) + " alone";
                if (order.verb == "goto") { if (order.place) go(*order.place, order.within); else if (const Thing* t = w.find(game::name_hash(order.target))) go(t->position, order.within); }
                else if (const auto m = std::ranges::find_if(w.marks, &game::Mark::objective); m != w.marks.end()) go(m->position, near_mark);
                else approach(wanted.position, kClaws);
                return;
            }
        }
        int strikers = 0;
        bool block = false;
        for (const Thing& t : w.things) {
            const float d = length(t.position - w.player.position);
            const Style& s = style(t);
            if (!enemy(t) || t.task != kStrikes || d > s.reach) continue;
            const int a = age(t), early = int(order.number("block", 0));
            if (order.numbers.contains("from")) { if (a >= order.number("from", 0) && a <= order.number("to", 60)) block = true; }
            else if (needed(t) <= g_fortitude) for (const auto& [from, to] : s.blows) if (to && a >= from - early && a <= to) block = true;
            if (d < 2.6f && (!strikers++ || d < length(target->position - w.player.position))) target = &t;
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
        // Blows that do not reach him keep Wolverine on his place, so after two seconds without a hit he walks up to him first.
        if (target->address != struck_at || target->health < its_health) { struck_at = target->address; its_health = target->health; hit_at = w.step; }
        if (w.step - hit_at > 60) {
            if (distance < 1.1f || w.step - hit_at > 150) hit_at = w.step;
            approach(target->position, 1.0f);
            rhythm = 0;
            return;
        }
        if (distance > kClaws + (leapt(*target) ? 1.4f : 0.6f)) { approach(target->position, kClaws); rhythm = 0; return; }
        path.clear();
        if (evading) {                            // the block first, then the stick: he rolls away
            plan += " evading";
            press(RB);
            if (evading > 2) walk(Vec{} - to);
            evading = ++evading > 7 ? 0 : evading;
            rhythm = 0;
            return;
        }
        if (const int from = int(order.number("evade", 0)); from && !w.power_on && age(*target) == from && distance < 4.5f) { evading = 1; press(RB); return; }
        if (leapt(*target) && !target->is("xmenDestructible") && distance > 1.4f && !block && age(*target) < 3) {
            leap = 1; place_was = w.player.position; walk(to); press(A); return;
        }
        if (!w.power_on && w.power >= 99.5f) { if (beat % 10 < 2) press(LB); return; } // fury
        if (!w.power_on && block) { plan += " blocking"; press(RB); rhythm = 0; return; }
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
    // Fights as "fight" does, but does not wait for somebody whom he cannot reach.
    void clear() {
        for (int quiet = 0; !finished() && quiet < 30; step()) {
            const Thing* e = playing() ? reachable(order.radius) : nullptr;
            if (e) { attack(*e); quiet = 0; }
            else if (playing() && !rest(0.95f)) ++quiet;
        }
    }
    // Against somebody who is too strong for one round: fights him, and goes to the given place to heal whenever that is needed.
    void duel() {
        for (bool away = false; !finished(); step()) {
            watch();
            if (!playing()) { plan = "waiting in state " + std::string(w.state); continue; }
            const float part = 100 * w.player.health / w.player.max_health;
            if (part < order.number("low", 35) && !w.power_on) away = true;
            if (away) {
                const Thing* e = nearest_enemy(1e9f);
                const float distance = e ? length(e->position - w.player.position) : 1e9f;
                if (part > 97) { away = false; continue; }
                // The sign for healing goes out while he heals, so he goes on as long as it helps.
                if (distance > 6 && (w.can_heal || resting)) {
                    if (++resting % 40 == 39 && w.player.health < rested + 1) resting = 0; else if (resting % 40 == 1) rested = w.player.health;
                    plan = std::format("healing, the next one is {:.0f} m away, does {}", distance, e ? e->task : 0);
                    heal_button();
                    continue;
                }
                resting = 0;
                plan = std::format("going away to heal, the next one is {:.0f} m away, does {}", distance, e ? e->task : 0);
                approach(*order.place, 1.5f);
                continue;
            }
            if (const Thing* e = nearest_enemy(1e9f)) attack(*e);
            else plan = "waiting";
        }
    }
    void own_order() override {
        if (order.verb == "duel") return duel();
        if (order.verb == "clear") return clear();
        if (order.verb == "heal") return heal();
        if (std::from_chars(order.target.data(), order.target.data() + order.target.size(), g_fortitude).ec != std::errc{}) throw Stop{"fortitude needs a number"};
    }
};
constexpr Verb kVerbs[] = {{"heal", Takes::Nothing}, {"clear", Takes::Nothing}, {"fortitude", Takes::Name}, {"duel", Takes::Place}};
constexpr std::string_view kNumbers[] = {"low", "evade", "from", "to", "block", "rest", "leap", "air", "beat"}; // blocks blows that began so many steps ago; heals below so many percent of health between fights
} // namespace
const Character wolverine{0, "Wolverine", kVerbs, kNumbers, [](const Session& s) -> std::unique_ptr<Pilot> { return std::make_unique<Wolverine>(s); }};
} // namespace xmn::app::autopilot
