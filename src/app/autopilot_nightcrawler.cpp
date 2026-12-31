// Nightcrawler: blows, teleports, healing in the shadow.
#include "app/autopilot_core.h"
#include <algorithm>
#include <cmath>
#include <format>
#include <map>
#include <numeric>

namespace xmn::app::autopilot {
namespace {
class Nightcrawler final : public Pilot {
public:
    using Pilot::Pilot;

private:
    size_t blow = 0;
    int rhythm = 0, since_leap = 0;
    int dodging = 0;
    void attack(const Thing& enemy) override {
        if (retreat()) return;
        // The team mate strikes everybody around him, when his sign is full.
        const float crowd = order.number("storm", 0);
        if (crowd > 0 && beat % 40 < 3 && std::ranges::count_if(w.things, [&](const Thing& t) { return this->enemy(t) && length(t.position - w.player.position) < 9; }) >= long(crowd)) { pad.z = 32767; return; }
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
        // Somebody close begins to strike: gone before it lands. At most once in so many steps, or he would do nothing else.
        const int dodge = int(order.number("dodge", 0));
        if (dodging > 0) --dodging;
        if (dodge > 0 && dodging == 0 && blows_near()) { dodging = dodge; rhythm = 0; blow = 1; }
        if (dodge > 0 && dodging > dodge - 2) { press(B); return; }
        walk(enemy.position - w.player.position, distance > 1.2f ? 1.f : 0.5f);
        if (rhythm < 2) press(order.buttons[blow % order.buttons.size()]);
        if (++rhythm == 7) { rhythm = 0; ++blow; }
    }
    void own_order() override {
        if (order.verb == "heal") hide();
        else if (order.verb == "survey") {
            std::vector<std::string> views;
            const auto places = survey(36, &views);
            std::vector<size_t> order_of(places.size());
            std::ranges::iota(order_of, size_t{0});
            std::ranges::sort(order_of, {}, [&](size_t i) { return places[i].y; });
            for (const size_t i : order_of) log(std::format("a teleport goes to {}, {:.1f} m away; aim {}", text_of(places[i]), length(places[i] - w.player.position), views[i]));
        }
        else if (order.verb == "explore") explore(order.given_place());
        else if (order.verb == "lure" || order.verb == "blast") lure();
        else if (order.verb == "defuse") defuse();
        else if (order.verb == "hop") travel();
        else teleport(order.given_place(), order.within, false);
    }
    // "retreat": below so many percent of his health he gets away from everybody and heals until he is well; then the order goes
    // on. It also goes on when his health has not risen for a while: he disappears only when the button is pressed anew, and not
    // for half a minute after the last time.
    static constexpr int kPatience = 300, kNotBefore = 600;
    bool retreating = false;
    int leaving = 0, unhealed = 0;                // steps since his health rose
    float healed = 0;
    uint64_t not_before = 0;
    void begin_retreat() {
        retreating = true;
        falling = unhealed = 0;
        healed = w.player.health;
        log(std::format("retreats at {:.0f} health", w.player.health));
    }
    bool retreat() {
        const float below = order.number("retreat", 0) / 100 * w.player.max_health;
        if (w.player.health >= w.player.max_health - 0.5f) retreating = false;
        else if (!retreating && w.player.health < below && w.step >= not_before) begin_retreat();
        if (retreating) recover();
        return retreating;
    }
    // One step of it: heals while nobody is at him, else gets away: on foot, and by teleport to a place with nobody near. The
    // longer it looks for one, the nearer somebody may be there. The button stays down while his health rises, and else he lets
    // go of it now and then.
    void recover() {
        plan = "getting away to heal";
        if (w.player.health > healed) unhealed = 0;
        healed = w.player.health;
        if (++unhealed > kPatience) {
            log(std::format("cannot heal now, goes on at {:.0f} health", w.player.health));
            retreating = false;
            not_before = w.step + kNotBefore;
        }
        if (hop_rest > 0) { hop(w.player.position); return; }
        const Thing* e = nearest_enemy(4);
        if (!e) {
            leaving = 0;
            if (unhealed < 4 || unhealed % 100 > 4) heal_button();
            return;
        }
        const float near = std::max(2.f, 10 - 0.1f * float(leaving));
        if (w.can_teleport && length(w.teleport_to - w.player.position) > 5
            && std::ranges::none_of(w.things, [&](const Thing& t) { return enemy(t) && length(t.position - w.teleport_to) < near; })) {
            leaving = 0;
            start_hop();
            return;
        }
        constexpr float kPitches[] = {0.1f, -0.2f, 0.4f, -0.5f, 0.7f};
        const float yaw = float(leaving) * 0.12f, pitch = kPitches[leaving / 53 % std::size(kPitches)];
        ++leaving;
        look(w.camera + Vec{std::sin(yaw) * std::cos(pitch), -std::sin(pitch), std::cos(yaw) * std::cos(pitch)} * 10);
        walk(w.player.position - e->position);
    }
    // Heals until somebody hits him: the shadow is gone then and comes back only after a while. With "retreat" he gets away
    // instead, and goes on until he is well.
    void hide() {
        plan = "healing";
        const float full = w.player.max_health - 0.5f;
        if (order.number("retreat", 0) > 0) {
            if (w.player.health < full) begin_retreat();
            while (retreating && !finished() && w.player.health < full) {
                if (playing()) recover();
                step();
            }
            return;
        }
        for (float best = w.player.health, last = 0; !finished() && w.player.health < full;) {
            // Held down; when nothing happens he lets go and tries again.
            if (playing() && beat % 60 > 3) heal_button();
            else if (w.player.health > last + 2) { last = w.player.health; beat = 4; heal_button(); }
            step();
            best = std::max(best, w.player.health);
            if (w.player.health < best - 1) { log("somebody broke the healing off"); break; }
        }
    }
    // Looks around: the places that the game offers for a teleport from here. "seen": the view in which each was offered first.
    std::vector<Vec> survey(int directions, std::vector<std::string>* views = nullptr) {
        plan = "looking for places to teleport to";
        std::vector<Vec> seen;
        for (const float pitch : {0.9f, 0.6f, 0.35f, 0.1f, -0.15f, -0.4f, -0.7f}) for (int i = 0; i < directions; ++i) {
            const float yaw = float(i) * 6.2832f / float(directions);
            for (int patience = 0; patience < 40; ++patience) {
                const bool there = look(w.camera + Vec{std::sin(yaw) * std::cos(pitch), -std::sin(pitch), std::cos(yaw) * std::cos(pitch)} * 10);
                step();
                if (w.can_teleport && std::ranges::none_of(seen, [&](Vec v) { return length(v - w.teleport_to) < 1.5f; })) {
                    seen.push_back(w.teleport_to);
                    if (views) views->push_back(offset(w.teleport_to));
                }
                if (there) break;
            }
        }
        return seen;
    }
    // For writing scripts: searches a way to a place by teleports alone, back from dead ends, and logs it.
    void explore(Vec goal) {
        std::vector<Vec> way{w.player.position}, been{w.player.position};
        while (length(w.player.position - goal) > order.within) {
            auto places = survey(18);
            std::erase_if(places, [&](Vec v) { return std::ranges::any_of(been, [&](Vec b) { return length(b - v) < 3; }); });
            const auto best = std::ranges::min_element(places, {}, [&](Vec v) { return length(v - goal); });
            Vec to;
            if (best != places.end()) { to = *best; been.push_back(to); way.push_back(to); }
            else {
                way.pop_back();
                if (way.empty()) throw Stop{"no way by teleports to " + text_of(goal)};
                to = way.back();
                log("back from a dead end to " + text_of(to));
            }
            if (!teleport(to, 2.5f)) { log("cannot get to " + text_of(to)); if (best != places.end()) way.pop_back(); }
        }
        for (const Vec v : way) log("way: " + text_of(v));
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
            log(std::format("hops to {}, {:.1f} m nearer to {}; aim {}", text_of(w.teleport_to), gain, text_of(goal), offset(w.teleport_to)));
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
    // is connected with the goal. With "retreat" the place where he lands must be floor too, and where none is, he does not jump: he
    // would fall out of the level. (Without it the courses that were found so far stay as they are.)
    int falling = 0, falls = 0;
    Vec away{};
    void fall(Vec goal) {
        if (falling == 0) {
            const bool careful = order.number("retreat", 0) > 0;
            bool found = false;
            for (int i = 0; i < 8 && !found; ++i) {
                const float angle = float(falls++ * 3 % 8) * 0.7854f;
                away = {std::sin(angle), 0, std::cos(angle)};
                Vec landing = w.player.position + away * 7;
                landing.y = goal.y;
                found = (!careful || grid.floor(landing)) && !grid.path(landing, goal).empty();
            }
            if (careful && !found) { hop_search = 0; return; }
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
        const Vec goal = order.given_place();
        for (int close = 0; !finished();) {
            const Vec here = w.player.position;
            if (hop_rest == 0 && flat_distance(here, goal) < order.within && std::abs(here.y - goal.y) < 2) break;
            const Thing* e = order.fight && playing() && hop_rest == 0 ? nearest_enemy(std::min(order.radius, 25.f)) : nullptr;
            const bool near = std::abs(here.y - goal.y) < 2 && flat_distance(here, goal) < 6;
            if (playing() && retreat()) {}
            else if (e) attack(*e);
            else if (playing() && near && hop_rest == 0) {
                // From a railing beside it he has to jump.
                if (++close % 120 < 80) approach(goal, order.within);
                else { walk(goal - here); if (close % 120 < 92) press(A); }
            }
            else if (playing()) seek(goal);
            step();
        }
    }
    // Bombs with a clock, one marked place after the other: teleports there (the clock stands still meanwhile), beats the guards, since
    // a blow breaks the work off, and works at the button. Between the waves he fights who is there and heals.
    void defuse() {
        int working = 0, idle = 0;
        float health = 0;
        Vec last{1e9f, 0, 0};
        while (!finished()) {
            const Vec here = w.player.position;
            const Thing* bomb = nullptr;
            for (const Thing& t : w.things)
                if (t.is("xmenButton") && std::ranges::any_of(w.marks, [&](const game::Mark& m) { return m.kind == 3 && length(m.position - t.position) < 2; })
                    && (!bomb || length(t.position - here) < length(bomb->position - here))) bomb = &t;
            const Thing* e = playing() ? nearest_enemy(1e9f) : nullptr;
            if (bomb && length(bomb->position - last) > 1) { last = bomb->position; working = 0; log(std::format("next bomb: {} at {}, he has {:.0f}", name_of(bomb->name), text_of(last), w.player.health)); }
            if (w.player.health < health - 1) working = 0;
            health = w.player.health;
            if (!playing()) { working = 0; }
            else if (hop_rest > 0) hop(here);
            else if (working > 0) {
                plan = "working at the bomb";
                if (working < 7) walk(last - here, 0.35f);
                else if (working > 14 && working < 18) press(X);
                if (++working > 260) working = 0;
            } else if (e && (!bomb || length(e->position - here) < 9 || length(e->position - bomb->position) < 9)) { attack(*e); idle = 0; }
            else if (bomb) {
                const bool level = std::abs(here.y - bomb->position.y) < 3;
                if (level && flat_distance(here, bomb->position) < 1.5f) working = 1;
                else if (level && flat_distance(here, bomb->position) < 9) approach(bomb->position, 1.4f);
                else seek(bomb->position);
            } else if (w.player.health < w.player.max_health - 0.5f && ++idle % 60 > 3) { plan = "healing"; heal_button(); }
            else plan = "waiting for the next bombs";
            step();
        }
    }
    // Sentinels feel no blows. Seeker drones follow him, stop close to him and explode two or three seconds later: he wakes one,
    // teleports onto the Sentinel, waits there until the drone has stopped, and teleports away.
    // "blast": the same beside the named object, until that is destroyed.
    struct Drone { Vec place; int moving = 0, still = 0; bool awake = false; };
    std::map<uint32_t, Drone> drones;
    void lure() {
        const int fuse = int(order.number("fuse", 25));
        int tries = 0, rest = 0;
        bool healing = false, seen = false;
        float health = -1;
        while (!finished()) {
            const Vec here = w.player.position;
            const Thing *sentinel = nullptr, *object = nullptr;
            if (!order.target.empty()) {
                object = w.find(game::name_hash(order.target));
                if (!object && !seen) throw Stop{"there is no " + order.target};
                if (!object || object->dead || object->health <= 0) { log(order.target + " is destroyed"); return; }
                seen = true;
            } else for (const Thing& t : w.things)
                if (t.brain.starts_with("HovSent") && !t.dead && t.health > 0 && (!sentinel || length(t.position - here) < length(sentinel->position - here))) sentinel = &t;
            if (sentinel && sentinel->health != health) { health = sentinel->health; log(std::format("a Sentinel at {} has {:.0f} of {:.0f}, he has {:.0f}", text_of(sentinel->position), health, sentinel->max_health, w.player.health)); }
            const Thing *chaser = nullptr, *asleep = nullptr;
            bool armed = false, stopped = false, set = false;
            for (const Thing& t : w.things) {
                if (!t.is("xmenMobile") || t.dead || t.health <= 0) continue;
                Drone& d = drones.try_emplace(t.serial, Drone{t.position}).first->second;
                const float moved = length(t.position - d.place), distance = length(t.position - here);
                if (moved > 5) d = {t.position};  // set back to its start: it sleeps again
                d.moving = moved > 0.03f ? d.moving + 1 : 0;
                d.still = moved > 0.03f ? 0 : d.still + 1;
                d.awake |= d.moving > 10;
                d.place = t.position;
                if (d.awake && distance < 7 && d.still > 3) (d.still >= fuse ? armed : stopped) = true;
                set |= object && d.awake && d.still > 3 && length(t.position - object->position) < 6;
                const Thing*& best = d.awake ? chaser : asleep;
                if (!best || distance < length(best->position - here)) best = &t;
            }
            if (!playing()) {}
            else if (hop_rest > 0) hop(here);
            else if (armed || stopped) { plan = "getting away from a drone"; flee(armed); }
            else if (set) { plan = "waiting for the blast"; escape = 0; if (beat % 60 > 3) heal_button(); }
            // In the breaks he heals; once begun, until he is well or something comes.
            else if ((w.player.health < 0.6f * w.player.max_health || (healing && w.player.health < 0.95f * w.player.max_health)) && (!chaser || length(chaser->position - here) > 9)) {
                plan = "healing";
                healing = true;
                if (beat % 60 > 3) heal_button();
                ++rest;
                if (rest > 240) { healing = false; rest = 0; }
            }
            else if (sentinel && here.y < sentinel->position.y - 3 && flat_distance(here, sentinel->position) < 4) { plan = "waiting on the Sentinel"; tries = 0; escape = 0; }
            // No drone is on its way to the object: he wakes one.
            else if (asleep && (!chaser || (object && length(chaser->position - here) > 30))) { escape = 0; seek(asleep->position); }
            else if (object && std::abs(here.y - object->position.y) < 4 && flat_distance(here, object->position) < order.within) { plan = "waiting beside " + order.target; escape = 0; }
            else if (object) { plan = "going to " + order.target; seek(object->position); }
            else if (sentinel) {
                plan = "going to the Sentinel";
                look(sentinel->position);
                press(LB);
                if (++tries % 20 < 3) press(B);
            }
            step();
        }
    }
    // Any place far enough from here; the more he has looked, the less he asks for.
    int escape = 0;
    // now: goes there at once; else he only finds one and keeps looking at it.
    void flee(bool now) {
        const bool good = w.can_teleport && length(w.teleport_to - w.player.position) > std::max(5.f, 11 - 0.15f * float(escape));
        if (good && now) { escape = 0; start_hop(); }
        if (good) return;
        const float yaw = std::atan2(w.view.forward.x, w.view.forward.z) + 0.5f, pitch = escape % 40 < 20 ? -0.35f : 0.1f;
        ++escape;
        look(w.camera + Vec{std::sin(yaw) * std::cos(pitch), -std::sin(pitch), std::cos(yaw) * std::cos(pitch)} * 10);
    }
    bool look_beside(Vec place, float yaw, float pitch) {
        const Vec to = place - w.camera;
        yaw += std::atan2(to.x, to.z);
        pitch += std::atan2(-to.y, std::hypot(to.x, to.z));
        return look(w.camera + Vec{std::sin(yaw) * std::cos(pitch), -std::sin(pitch), std::cos(yaw) * std::cos(pitch)} * 10);
    }
    std::string offset(Vec place) const {         // of the view, as look_beside() takes it
        const Vec to = place - w.camera, v = w.view.forward;
        return std::format("yaw {:.0f} pitch {:.0f}", 100 * std::remainder(std::atan2(v.x, v.z) - std::atan2(to.x, to.z), 6.2832f), 100 * (std::atan2(-v.y, std::hypot(v.x, v.z)) - std::atan2(-to.y, std::hypot(to.x, to.z))));
    }
    // Until the game offers the place. When it does not while he looks straight at it, he looks around it, further off each time.
    // give_up: after a while; otherwise the order's own limit ends it.
    bool aim(Vec place, float within, bool give_up) {
        const auto offered = [&] { return w.can_teleport && length(w.teleport_to - place) < within; };
        // "yaw" and "pitch": where the game showed it before, beside the place, in hundredths of a radian; from the log.
        const float yaw = order.number("yaw", 0) / 100, pitch = order.number("pitch", 0) / 100;
        // Without them he looks at the place itself: the angles of look_beside() may round differently and change a course.
        for (int i = 0; i < 40; ++i) {
            if (offered()) return true;
            if (yaw == 0 && pitch == 0) look(place); else look_beside(place, yaw, pitch);
            step();
        }
        for (int ring = 1, all = 0; !give_up || all < 5; ring = ring % 5 + 1, ++all) for (int corner = 0; corner < 8; ++corner) {
            const float angle = float(corner) * 0.7854f, off = float(ring) * 0.09f;
            for (int patience = 0; patience < 25; ++patience) {
                if (offered()) return true;
                const bool there = look_beside(place, yaw + off * std::cos(angle), pitch + off * std::sin(angle));
                step();
                if (there) break;
            }
        }
        return false;
    }
    // "air": for places that are out of reach from the ground. He runs so many steps towards it, jumps, and teleports in the air.
    bool aim_in_the_air(Vec place, float within) {
        const auto offered = [&] { return w.can_teleport && length(w.teleport_to - place) < within; };
        const float yaw = order.number("yaw", 0) / 100, pitch = order.number("pitch", 0) / 100;
        for (int i = 0; i < 40; ++i) { if (offered()) return true; look_beside(place, yaw, pitch); step(); }
        const int run = int(order.number("air", 0));
        for (int i = 0; i < run + 60; ++i) {
            if (offered()) return true;
            look_beside(place, yaw, pitch);
            walk(place - w.player.position);
            if (i >= run && i < run + 14) press(A);
            step();
        }
        return false;
    }
    bool teleport(Vec place, float within, bool give_up = true) {
        plan = "aiming a teleport at " + text_of(place);
        Vec to;
        std::string seen_at;
        for (bool moved = false; !moved;) {       // now and then the game shows a place and does not take him there
            if (order.number("air", -1) >= 0) { if (!aim_in_the_air(place, within)) return false; }
            else if (!aim(place, within, give_up)) return false;
            const Vec from = w.player.position;
            to = w.teleport_to;
            seen_at = offset(place);
            for (int i = 0; i < 60 && (i < 5 || length(w.player.position - from) < 1); ++i) { if (i < 3) press(RB); step(); }
            moved = length(w.player.position - from) >= 1 || length(to - from) < 1.5f;
            if (!moved) log("the teleport to " + text_of(to) + " did not happen");
        }
        for (int i = 0; i < 15; ++i) step();
        log(std::format("teleported to {}, at {}; aimed {}", text_of(to), text_of(w.player.position), seen_at));
        return true;
    }
};
constexpr Verb kVerbs[] = {{"heal", Takes::Nothing}, {"teleport", Takes::Place}, {"survey", Takes::Nothing}, {"explore", Takes::Place}, {"lure", Takes::Nothing}, {"blast", Takes::Name}, {"defuse", Takes::Nothing}, {"hop", Takes::Place}};
constexpr std::string_view kNumbers[] = {"leap", "hunt", "fuse", "storm", "dodge", "yaw", "pitch", "air", "retreat"}; // how far away enemies may be for the teleport attack; for hopping after them; steps that a drone has stood still; the team mate is called when so many enemies are near; steps between two dodges; percent of health below which he gets away and heals
} // namespace
const Character nightcrawler{2, "Nightcrawler", kVerbs, kNumbers, [](const Session& s) -> std::unique_ptr<Pilot> { return std::make_unique<Nightcrawler>(s); }};
} // namespace xmn::app::autopilot
