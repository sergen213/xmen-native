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
constexpr int kGlows = 18;                        // the Silver Samurai charges his sword
constexpr float kClaws = 2.0f;                    // reach

// Somebody's usual blows. Fortitude: how much of it blocks them, which is the damage and twice the severe damage in the game's table of
// attacks; whatever is stronger goes through the block unweakened. Reach in metres. Then the steps between which the blows of his
// combination arrive, counted from the beginning of the task; measured.
struct Style {
    std::string_view brain; float fortitude, reach; std::array<std::pair<int, int>, 3> blows;
    // Patient: against him Wolverine does not strike while a combination runs, and takes quick attacks for the pause behind it. Fury: saves
    // his own fury until so many percent of health are left. Rages: he heals and strikes through a block for some time, see run_from().
    bool patient = false; float fury = 100; bool rages = false;
};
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
    {"LdyDeath", 20, 2.6f, {{{0, 24}}}},
    {"SilvSam", 35, 3.5f, {{{6, 62}}}, true, 100, true},
    {"SbrBoss", 50, 2.6f, {{{14, 62}}}, true, 14, true},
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
    float last_health = 0;
    std::string last_state;
    std::map<uint32_t, uint64_t> struck;          // since when somebody strikes
    int age(const Thing& t) const { const auto it = struck.find(t.serial); return it == struck.end() ? -1 : int(w.step - it->second); }

    void watch() {
        for (const Thing& t : w.things)
            if (t.task != kStrikes || t.dead) struck.erase(t.serial);
            else struck.try_emplace(t.serial, w.step);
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
    uint32_t raging = 0;                          // whose fury, his health a step ago, and until when it lasts
    float raged = 0;
    int rising = 0;
    uint64_t rage_until = 0;
    bool last_rage = false, running = false, was_furious = false;
    uint64_t run_at = 0, no_run = 0;
    float recovered = 0;                          // health a while ago
    Vec middle;
    int leap = 0;                                 // steps since he jumped at somebody
    Vec place_was;
    bool leapt(const Thing& t) const { const int l = int(order.number("leap", 1)); return !w.power_on && t.task != kStaggers && (l > 1 || (l && t.brain.starts_with("Lancer"))); }
    // Somebody behind a closed door cannot be reached; after ten seconds without coming closer he is left alone for a while.
    std::map<uint32_t, uint64_t> left_alone;
    uint32_t chased = 0;
    float closest = 0;
    uint64_t closer_at = 0, fought_at = 0;
    bool ignored(const Thing& t) {
        const auto it = left_alone.find(t.serial);
        if (it != left_alone.end() && w.step < it->second) return true;
        const float d = length(t.position - w.player.position);
        if (t.serial != chased || d < closest - 0.5f || d < 4) { chased = t.serial; closest = d; closer_at = w.step; }
        if (w.step - closer_at > 240) {
            left_alone[t.serial] = w.step + 900;
            log(std::format("cannot reach {} at {} task {} from {}", name_of(t.name), text_of(t.position), t.task, text_of(w.player.position)));
            path.clear();
            return true;
        }
        return false;
    }
    const Thing* reachable(float radius) const {
        const Thing* best = nullptr;
        for (const Thing& t : w.things) {
            const auto it = left_alone.find(t.serial);
            if (!enemy(t) || (it != left_alone.end() && w.step < it->second)) continue;
            const float d = length(t.position - w.player.position);
            if (d < radius && (!best || d < length(best->position - w.player.position))) best = &t;
        }
        return best;
    }
    void attack(const Thing& wanted) override { if (!retreat()) fight(wanted); keep_off_fire(); }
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
    // The Silver Samurai's sword glows for eleven seconds and goes through a block. Sabretooth's fury lasts ten: he heals faster than
    // anybody can hurt him, and strikes through a block. Wolverine keeps away meanwhile. Towards the end that fury does not stop any more. Only Wolverine's own fury impresses him then; in between Wolverine
    // recovers by running, as long as that helps.
    bool run_from(const Thing& t) {
        if (t.serial != raging) { raging = t.serial; middle = w.player.position; rising = 0; }
        else if (t.health > raged + 1.2f && t.health < raged + 4) {
            if (++rising == 5 && w.step >= rage_until) { rage_until = w.step + 300; last_rage = t.health < t.max_health / 6; log("he is furious"); }
        } else rising = 0;
        if (t.brain == "SilvSam" && t.task == kGlows && w.step >= rage_until) { rage_until = w.step + 335; log("his sword glows"); }
        raged = t.health;
        const float part = w.player.health / w.player.max_health;
        const bool worn = w.power_on ? part < 0.1f : part < 0.25f || was_furious;
        was_furious = w.power_on;
        if (!running && worn && w.step >= no_run) { running = true; recovered = 0; run_at = w.step; }
        else if (running && (w.step - run_at) % 60 == 59) {
            if (w.player.health < recovered + 2) { running = false; no_run = w.step + 200; }
            recovered = w.player.health;
        }
        if (!(last_rage && running) && (w.power_on || w.step >= rage_until)) return false;
        const auto flat = [](Vec v) { const float l = std::hypot(v.x, v.z); return l > 1e-3f ? Vec{v.x / l, 0, v.z / l} : Vec{}; };
        const Vec away = flat(w.player.position - t.position), out = flat(w.player.position - middle), aside{out.z, 0, -out.x};
        const float far = flat_distance(w.player.position, middle) / 8;
        plan = std::format("keeping away from {} at {:.1f} task {}", t.brain, length(t.position - w.player.position), t.task);
        walk(away + aside * ((dot(away, aside) < 0 ? -1.f : 1.f) * std::min(far, 1.f)) + out * -(far * far), 1);
        rhythm = 0;
        closer_at = hit_at = w.step;
        path.clear();
        return true;
    }
    void fight(const Thing& wanted) {
        watch();
        // After a while without a fight, for example behind a cutscene, everybody may stand somewhere else.
        if (w.step > fought_at + 30) { left_alone.clear(); chased = 0; }
        fought_at = w.step;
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
        bool block = false, still = false;
        for (const Thing& t : w.things) {
            const float d = length(t.position - w.player.position);
            const Style& s = style(t);
            if (!enemy(t) || t.task != kStrikes || d > s.reach) continue;
            const int a = age(t), early = int(order.number("block", 0));
            if (order.numbers.contains("from")) { if (a >= order.number("from", 0) && a <= order.number("to", 60)) block = true; }
            else if (needed(t) <= g_fortitude) for (const auto& [from, to] : s.blows) if (to && a >= from - early && a <= to) block = true;
            if (s.patient && a < s.blows[0].first) still = true;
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
        const Style& his = style(*target);
        if (his.rages && run_from(*target)) return;
        plan = std::format("fighting {} {} {:.0f}/{:.0f} at {:.1f} task {}", name_of(target->name), target->brain, target->health, target->max_health, distance, target->task);
        // Blows that do not reach him keep Wolverine on his place, so after two seconds without a hit he walks up to him first.
        if (target->serial != struck_at || target->health < its_health) { struck_at = target->serial; its_health = target->health; hit_at = w.step; }
        if (!w.power_on && w.power >= 99.5f && w.step >= rage_until && (last_rage || target->health <= target->max_health * his.fury / 100)) { if (beat % 10 < 2) press(LB); return; } // fury
        if (block && !evading && !w.power_on) { plan += " blocking"; press(RB); rhythm = 0; path.clear(); return; }
        if (still && !evading) { plan += " still"; rhythm = 0; return; }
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
        walk(to, distance > 1.2f ? 1.f : 0.5f);
        // In fury the heavy attack pins one enemy to the floor and wastes the time.
        const char button = strikers > 1 && !w.power_on ? 'B' : w.power_on || his.patient ? 'X' : order.buttons[blow % order.buttons.size()];
        if (rhythm < 2) press(button);
        if (++rhythm >= int(order.number("beat", his.patient ? 4 : 7))) { rhythm = 0; ++blow; }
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
        const bool somebody = nearest_enemy(order.radius) || std::ranges::any_of(w.marks, &game::Mark::objective);
        // Some waves appear only when nobody stands at their places: after three seconds of peace he walks about.
        idle = playing() && !somebody ? idle + 1 : 0;
        if (idle > 90) {
            const int leg = (idle - 91) / 50;     // another direction every 50 steps
            const float angle = float(leg) * 2.4f;
            plan = "walking about";
            return walk({std::cos(angle), 0, std::sin(angle)});
        }
        Pilot::play();
    }
    int idle = 0;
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
                approach(order.given_place(), 1.5f);
                continue;
            }
            if (const Thing* e = nearest_enemy(1e9f)) attack(*e);
            else plan = "waiting";
        }
    }
    // A machine of several parts with a common beginning of their names. After each part that breaks it is under current for a while
    // and hurts who stands at it: then he keeps away and fights who comes.
    void dismantle() {
        const auto part = [&](const Thing& t) { return t.is("xmenDestructible") && !t.dead && t.health > 0 && name_of(t.name).starts_with(order.target) && length(t.position - w.player.position) < std::min(order.radius, 25.f); };
        int parts = int(std::ranges::count_if(w.things, part));
        const int all = parts;
        Vec middle;
        for (const Thing& t : w.things) if (part(t)) middle = middle + t.position * (1.f / float(std::max(all, 1)));
        uint64_t cool = 0;                        // until then it is under current
        for (float health = w.player.health; !finished(); step()) {
            watch();
            if (!playing()) continue;
            const int now = int(std::ranges::count_if(w.things, part));
            if (now < parts) { log(std::format("{} parts left", now)); parts = now; cool = w.step + uint64_t(60 + 20 * (all - now)); }
            if (!now) return;
            const Thing* nearest = nullptr;
            for (const Thing& t : w.things) if (part(t) && (!nearest || length(t.position - w.player.position) < length(nearest->position - w.player.position))) nearest = &t;
            const float distance = flat_distance(nearest->position, w.player.position);
            const Thing* foe = nearest_enemy(w.player.health < w.player.max_health / 2 ? 14 : 5);
            const bool striker = foe != nullptr;
            if (health - w.player.health > 5 && distance < 3 && !blows_near()) { cool = w.step + 60; log("it is under current"); }
            health = w.player.health;
            if (w.step >= cool && !striker) {
                plan = std::format("dismantling {} at {:.1f}", name_of(nearest->name), distance);
                if (distance > 1.7f) approach(nearest->position, 1.6f);
                else { walk(nearest->position - w.player.position, 0.5f); if (rhythm < 2) press(X); if (++rhythm >= 7) rhythm = 0; }
                continue;
            }
            const float off = flat_distance(w.player.position, middle);
            if (w.step < cool && off < 5.2f && !blows_near()) { plan = "keeping off the current"; walk(w.player.position - middle); continue; }
            if (const Thing* e = foe ? foe : nearest_enemy(12)) attack(*e);
            else rest(0.95f);
        }
    }
    // "retreat": below so many percent of his health he gets away and heals before the order goes on. He goes back to the place
    // where he has stood that is farthest from everybody; after ten seconds without getting healthier he fights on for a while.
    std::vector<Vec> stood;
    bool retreating = false;
    float healed = 0;
    int unhealed = 0;
    uint64_t not_before = 0;
    bool retreat() {
        if (stood.empty() || length(stood.back() - w.player.position) > 3) stood.push_back(w.player.position);
        if (stood.size() > 64) stood.erase(stood.begin());
        const float health = w.player.health, most = w.player.max_health;
        if (health >= 0.95f * most || w.power_on) retreating = false;
        else if (!retreating && health < order.number("retreat", 0) / 100 * most && w.step >= not_before) {
            retreating = true;
            unhealed = resting = 0;
            healed = health;
            log(std::format("retreats at {:.0f} health", health));
        }
        if (!retreating) return false;
        if (health > healed) unhealed = 0, healed = health;
        if (++unhealed > 300) {
            log(std::format("cannot heal now, goes on at {:.0f} health", health));
            retreating = false;
            not_before = w.step + 600;
            return false;
        }
        const auto room = [&](Vec place) {
            float least = 30;
            for (const Thing& t : w.things) if (enemy(t)) least = std::min(least, length(t.position - place));
            return least;
        };
        rhythm = 0;
        // Somebody strikes within his reach: blocks, or he would be beaten down on the way.
        if (std::ranges::any_of(w.things, [&](const Thing& t) { return enemy(t) && t.task == kStrikes && length(t.position - w.player.position) < style(t).reach; })) {
            resting = 0;
            plan = "getting away to heal: blocks";
            press(RB);
            path.clear();
            return true;
        }
        if (room(w.player.position) > 8 && (w.can_heal || resting)) {
            if (++resting % 60 == 59) resting = 0;    // let go now and then, or it may not begin
            plan = "getting away to heal: heals";
            heal_button();
            return true;
        }
        resting = 0;
        Vec best = stood.front();
        for (const Vec& place : stood)
            if (room(place) - 0.1f * length(place - w.player.position) > room(best) - 0.1f * length(best - w.player.position)) best = place;
        plan = "getting away to heal";
        approach(best, 1.5f);
        return true;
    }
    void own_order() override {
        if (order.verb == "dismantle") return dismantle();
        if (order.verb == "duel") return duel();
        if (order.verb == "clear") return clear();
        if (order.verb == "heal") return heal();
        if (std::from_chars(order.target.data(), order.target.data() + order.target.size(), g_fortitude).ec != std::errc{}) throw Stop{"fortitude needs a number"};
    }
};
constexpr Verb kVerbs[] = {{"heal", Takes::Nothing}, {"clear", Takes::Nothing}, {"fortitude", Takes::Name}, {"duel", Takes::Place}, {"dismantle", Takes::Name}};
constexpr std::string_view kNumbers[] = {"low", "evade", "from", "to", "block", "rest", "leap", "air", "beat", "retreat"}; // blocks blows that began so many steps ago; heals below so many percent of health between fights; below so many percent in a fight he gets away and heals
} // namespace
const Character wolverine{0, "Wolverine", kVerbs, kNumbers, [](const Session& s) -> std::unique_ptr<Pilot> { return std::make_unique<Wolverine>(s); }};
} // namespace xmn::app::autopilot
