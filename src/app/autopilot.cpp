#include "app/autopilot.h"
#include "app/input.h"
#include "app/path_grid.h"
#include "core/log.h"
#include "core/paths.h"
#include "game/game.h"
#include "game/world.h"
#include <algorithm>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cmath>
#include <fstream>
#include <optional>
#include <unordered_map>

namespace fs = std::filesystem;
namespace xmn::app::autopilot {
namespace {
using game::World, game::Thing, game::Vec;
using enum win32::input::PadButton;

// ---- shared between the game's thread and the script's; the step gate keeps them from running at the same time ----
std::atomic<bool> g_watch{false}, g_invincible{false};
World g_world;
double g_read_ms = 0;
uint64_t g_reads = 0;
fs::path g_game_dir;

// ---- the level's files: names of its objects, and where one can walk ----
std::unordered_map<uint32_t, std::string> g_names;
PathGrid g_grid;
int g_named_level = -2;
void add_name(std::string_view text) { if (!text.empty()) g_names.try_emplace(game::name_hash(text), text); }
void load_level_files(int level) {
    if (level == g_named_level) return;
    g_named_level = level;
    g_names.clear();
    g_grid = {};
    const std::string state = game::describe_state();
    const auto at = state.find(" level ");
    if (at == state.npos || g_game_dir.empty()) return;
    std::string name = state.substr(at + 7);
    name.resize(name.find(' '));
    const auto dot = name.find('.');
    const auto folder = resolve_nocase(g_game_dir, "assets/levels/" + name.substr(0, dot) + "/" + name.substr(dot + 1));
    if (!folder) return;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(*folder, ec)) {
        std::string kind = e.path().extension().string();
        for (char& c : kind) c = char(std::tolower(uint8_t(c)));
        std::ifstream in(e.path(), std::ios::binary);
        if (kind == ".zix") {                     // hash, name, kind of file, ... with tabs in between
            for (std::string line; std::getline(in, line);) {
                const auto a = line.find('\t'), b = line.find('\t', a + 1);
                if (b == line.npos) continue;
                std::string_view text = std::string_view(line).substr(a + 1, b - a - 1);
                add_name(text);
                if (const auto end = text.rfind("_t_"); end != text.npos) add_name(text.substr(0, end)); // the object made from a model
            }
        } else if (kind == ".xml") {              // every value may be a name
            const std::string text(std::istreambuf_iterator<char>(in), {});
            for (size_t a = text.find('"'); a != text.npos;) {
                const size_t b = text.find('"', a + 1);
                if (b == text.npos) break;
                if (b - a < 64) add_name(std::string_view(text).substr(a + 1, b - a - 1));
                a = text.find('"', b + 1);
            }
        } else if (kind == ".nav") {
            const std::string bytes(std::istreambuf_iterator<char>(in), {});
            g_grid.add(std::as_bytes(std::span(bytes)));
        }
    }
}
std::string name_of(uint32_t hash) {
    const auto it = g_names.find(hash);
    return it == g_names.end() ? std::format("{:07x}", hash) : it->second;
}
std::string text_of(Vec v) { return std::format("{:.2f} {:.2f} {:.2f}", v.x, v.y, v.z); }
std::string line_of(const Thing& t) {
    std::string s = std::format("{} {} at {}", t.kind, name_of(t.name), text_of(t.position));
    if (t.has_health) s += std::format(" health {:.0f}/{:.0f}{}", t.health, t.max_health, t.dead ? " dead" : "");
    if (!t.brain.empty()) s += std::format(" brain {} team {}", t.brain, t.team);
    if (t.radar >= 0) s += std::format(" radar {}", t.radar);
    return s;
}

template <class T> bool number(std::string_view text, T& out) {
    const auto [p, ec] = std::from_chars(text.data(), text.data() + text.size(), out);
    return ec == std::errc{} && p == text.data() + text.size();
}

// ---- commands ----
struct Condition { std::string kind, name; float value = 0; };
struct Order {
    std::string verb, file, target, buttons = "XXY";
    std::optional<Vec> place;
    float within = 1.5f, radius = 1e9f, guard = 70;
    int run_up = 0;                               // steps of running before a jump
    int steps = 1800;                             // a minute; the most that this order may take
    std::vector<Condition> until;                 // any of them ends the order
    bool fight = false;                           // on the way, deal with enemies nearby
};
constexpr std::string_view kStates[] = {"start", "menu", "movie", "loading", "play", "cutscene", "pause", "message", "failed"};

bool parse(const std::vector<std::string>& w, Order& o, std::string& error) {
    const auto bad = [&](std::string why) { error = "auto " + w[0] + ": " + why; return false; };
    o.verb = w[0];
    size_t i = 1;
    const auto more = [&] { return i < w.size(); };
    const auto place = [&] {
        Vec v;
        if (w.size() < 4 || !number(w[1], v.x) || !number(w[2], v.y) || !number(w[3], v.z)) return false;
        o.place = v; i = 4;
        return true;
    };
    if (o.verb == "dump") { if (!more()) return bad("expected a file"); o.file = w[i++]; }
    else if (o.verb == "goto") {
        if (!place() && !more()) return bad("expected X Y Z, the name of an object or 'objective'");
        if (!o.place) o.target = w[i++];
    } else if (o.verb == "jump" || o.verb == "teleport" || o.verb == "look") {
        if (!place()) return bad("expected X Y Z");
    } else if (o.verb == "destroy" || o.verb == "use") {
        if (!more()) return bad("expected the name of an object");
        o.target = w[i++];
    } else if (o.verb == "play") o.fight = true;
    else if (o.verb != "fight" && o.verb != "wait" && o.verb != "heal" && o.verb != "invincible") return bad("there is no such order");
    while (more()) {
        const std::string option = w[i++];
        if (option == "fighting") { o.fight = true; continue; }
        if (!more()) return bad(option + " needs a value");
        const std::string value = w[i++];
        bool ok = true;
        if (option == "within") ok = number(value, o.within);
        else if (option == "radius") ok = number(value, o.radius);
        else if (option == "run") ok = number(value, o.run_up);
        else if (option == "guard") ok = number(value, o.guard); // block below so many percent of health
        else if (option == "steps") ok = number(value, o.steps) && o.steps > 0;
        else if (option == "with") { o.buttons = value; ok = value.find_first_not_of("ABXY.") == value.npos; }
        else if (option == "until") {             // until step 3 | complete NAME | active NAME | state NAME | dead NAME | health N | enemies N
            if (value == "won") { o.until.push_back({value, "", 0}); continue; }
            if (!more()) return bad("until " + value + " needs a value");
            Condition c{value, w[i++], 0};
            const bool counted = value == "step" || value == "enemies" || value == "health";
            if (counted) ok = number(c.name, c.value);
            else if (value == "state") ok = std::ranges::find(kStates, c.name) != std::end(kStates);
            else ok = value == "complete" || value == "active" || value == "dead" || value == "alive";
            o.until.push_back(c);
        } else return bad("unknown option " + option);
        if (!ok) return bad("wrong value for " + option + ": " + value);
    }
    if ((o.verb == "play" || o.verb == "wait") && o.until.empty()) return bad("needs an 'until'");
    return true;
}

// ---- playing -------------------------------------------------------------------------------------------------
struct Stop { std::string why; };

struct Pilot {
    Input& input;
    const std::function<bool()>& next;
    const Order& order;
    const World& w = g_world;
    win32::input::PadState pad{}, sent{};
    int left = order.steps;
    uint64_t beat = 0;                            // steps of this order; rhythm of the buttons
    std::string plan = "nothing";                 // for messages

    Pilot(Input& i, const std::function<bool()>& n, const Order& o) : input(i), next(n), order(o) {}

    void log(const std::string& text) const { log::info(log::Cat::App, "autopilot: step {}: {}", w.step, text); }

    // One step of the game with this pad. Hints that stop the game are answered on the way, so an order goes on where it was.
    void step() {
        single_step();
        const bool wanted = std::ranges::any_of(order.until, [](const Condition& c) { return c.kind == "state" && c.name == "message"; });
        for (int i = 0; w.state == "message" && !wanted; ++i) { if (i % 20 >= 10 && i % 20 < 12) press(A); single_step(); }
    }
    void single_step() {
        if (!(pad == sent)) { input.pad_state(0, pad); sent = pad; }
        log::debug(log::Cat::App, "autopilot: step {} at {} facing {:.2f} {:.2f} health {:.0f} power {:.0f}{}{} stick {} {} {} {} looks {:.2f} {:.2f} {:.2f} buttons {:x} {}", w.step, text_of(w.player.position), w.player.axes.forward.x, w.player.axes.forward.z, w.player.health, w.power, w.power_on ? "!" : "", w.can_heal ? "+" : "",
            pad.x, pad.y, pad.rx, pad.ry, w.view.forward.x, w.view.forward.y, w.view.forward.z, pad.buttons, plan);
        pad = {};
        if (!next()) throw Stop{"the simulation stands still"};
        ++beat;
        if (--left <= 0) throw Stop{std::format("not done after {} steps while doing: {}", order.steps, plan)};
        if (w.state == "failed" && !w.won) throw Stop{"the mission has failed while doing: " + plan};
    }

    // The stick, for a direction in the world; the characters walk relative to the camera.
    void walk(Vec direction, float speed = 1) {
        const auto flat = [](Vec v) { const float l = std::hypot(v.x, v.z); return l > 1e-4f ? Vec{v.x / l, 0, v.z / l} : Vec{}; };
        const Vec d = flat(direction), right = flat(w.view.right);
        Vec forward = flat(w.view.forward);
        if (std::abs(w.view.forward.y) > 0.9f) forward = flat(Vec{} - w.view.down); // looking straight down
        pad.x = int32_t(std::lround(std::clamp(dot(d, right) * speed, -1.f, 1.f) * 32767));
        pad.y = int32_t(std::lround(std::clamp(-dot(d, forward) * speed, -1.f, 1.f) * 32767));
    }
    void press(win32::input::PadButton b) { pad.buttons |= uint16_t(1u << b); }
    void press(char b) { if (b != '.') press(b == 'A' ? A : b == 'B' ? B : b == 'X' ? X : Y); }
    void release() { pad = {}; step(); }
    void heal_button() { pad.z = -32767; }        // right trigger: Wolverine's claws and healing, Nightcrawler's shadow

    bool enemy(const Thing& t) const {
        if (t.dead || t.health <= 0) return false;
        // Some that fly are no characters and have no mark of their own.
        if (t.is("xmenJetPack") || t.is("xmenFireRaptor") || t.is("xmenPyro")) return true;
        return t.team != 1 && t.radar >= 1 && t.radar <= 2;
    }
    const Thing* nearest_enemy(float radius) const {
        const Thing* best = nullptr;
        for (const Thing& t : w.things)
            if (enemy(t) && length(t.position - w.player.position) < std::min(radius, best ? length(best->position - w.player.position) : 1e9f)) best = &t;
        return best;
    }
    bool done() const {
        for (const Condition& c : order.until) {
            const uint32_t name = game::name_hash(c.name);
            const game::Goal* g = w.goal(name);
            const Thing* t = w.find(name);
            if (c.kind == "won" ? w.won : c.kind == "step" ? w.mission_step >= int(c.value) : c.kind == "state" ? w.state == c.name : c.kind == "health" ? w.player.health >= c.value
                : c.kind == "enemies" ? std::ranges::count_if(w.things, [&](const Thing& e) { return enemy(e); }) <= long(c.value)
                : c.kind == "complete" ? g && g->complete() : c.kind == "active" ? g && g->active() : c.kind == "dead" ? !t || t->dead : t && !t->dead) {
                log(std::format("reached: {} {}", c.kind, c.name));
                return true;
            }
        }
        return false;
    }
    bool playing() const { return w.valid && w.state == "play"; }

    // ---- walking ----
    std::vector<Vec> path;
    Vec path_goal{1e9f, 0, 0}, last_place{};
    int since_progress = 0, detours = 0;
    float best_distance = 1e9f;
    // One step towards a place. Returns true when it is reached.
    bool approach(Vec goal, float within) {
        const Vec here = w.player.position;
        if (flat_distance(here, goal) < within && std::abs(here.y - goal.y) < 3) { path.clear(); path_goal.x = 1e9f; return true; }
        if (length(goal - path_goal) > 2 || path.empty()) {
            if (length(goal - path_goal) > 2) { best_distance = 1e9f; since_progress = 0; }
            path = g_grid.path(here, goal);
            path_goal = goal;
        }
        while (path.size() > 1 && flat_distance(here, path.front()) < 1.2f) path.erase(path.begin());
        const Vec to = path.empty() ? goal : path.front();
        const float distance = flat_distance(here, to) + 2 * float(path.size());
        if (distance < best_distance - 0.3f) { best_distance = distance; since_progress = 0; }
        else ++since_progress;
        Vec direction = to - here;
        if (since_progress > 30) {                // something is in the way: jump, then go around, the other side each time
            const int phase = since_progress - 30;
            if (phase == 1) log(std::format("stuck at {} on the way to {}", text_of(here), text_of(to)));
            if (phase < 8) press(A);
            else if (phase < 40) direction = detours % 2 ? Vec{-direction.z, 0, direction.x} : Vec{direction.z, 0, -direction.x};
            else { ++detours; since_progress = 0; best_distance = 1e9f; path.clear(); }
        }
        if (detours > 12) throw Stop{std::format("cannot get from {} to {}", text_of(here), text_of(goal))};
        walk(direction);
        return false;
    }

    // ---- jumps and teleports ----
    // From where he stands, straight at a place, steering in the air. The script chooses the edge.
    void jump(Vec goal, float within) {
        const Vec from = w.player.position;
        plan = "jumping to " + text_of(goal);
        for (int i = 0; i < order.run_up; ++i) { walk(goal - w.player.position); step(); }
        for (int still = 0, air = 0; still < 6; ++air) {
            const Vec here = w.player.position;
            const float distance = flat_distance(here, goal);
            if (distance > 0.3f) walk(goal - here, std::clamp(distance / 1.5f, 0.35f, 1.f));
            if (air > 1 && air < 14) press(A);
            step();
            still = air > 16 && length(w.player.position - here) < 0.02f ? still + 1 : 0;
            if (flat_distance(w.player.position, goal) < within && std::abs(w.player.position.y - goal.y) < 1.5f && std::abs(w.player.position.y - here.y) < 0.02f && air > 16) return;
            if (air > 150) break;
        }
        const Vec here = w.player.position;
        if (flat_distance(here, goal) > within || std::abs(here.y - goal.y) > 1.5f) throw Stop{std::format("jump from {} to {} ended at {}", text_of(from), text_of(goal), text_of(here))};
    }
    // Turns the camera until its middle points at a place. Returns true when it does.
    bool look(Vec goal) {
        const Vec to = goal - w.camera, forward = w.view.forward;
        const Vec right{forward.z, 0, -forward.x};
        const float yaw = std::atan2(to.x * right.x + to.z * right.z, to.x * forward.x + to.z * forward.z);
        const float pitch = std::atan2(-to.y, std::hypot(to.x, to.z)) - std::asin(std::clamp(-forward.y, -1.f, 1.f)); // positive: look higher
        const auto stick = [](float error) { return std::abs(error) < 0.03f ? 0.f : std::copysign(0.27f + 0.73f * std::min(std::abs(error) / 0.6f, 1.f), error); };
        pad.rx = int32_t(std::lround(stick(yaw) * 32767));
        pad.ry = int32_t(std::lround(stick(pitch) * 32767)); // pulled back lifts the view
        return std::abs(yaw) < 0.05f && std::abs(pitch) < 0.05f;
    }

    // ---- Iceman's flight: he never stands; the stick turns him like an aeroplane ----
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
    void strafe(const Thing& t) {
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
    bool go(Vec goal, float within) { return w.character == 7 ? fly(goal, within) : approach(goal, within); }

    // ---- fighting ----
    static constexpr int kMelee = 1;              // Thing::task of somebody who strikes
    bool blows_near() const { return std::ranges::any_of(w.things, [&](const Thing& t) { return enemy(t) && t.task == kMelee && length(t.position - w.player.position) < 3.5f; }); }
    size_t blow = 0;
    int rhythm = 0;
    void attack(const Thing& enemy) {
        if (w.character == 7) return strafe(enemy);
        const float reach = 2.0f;
        const float distance = length(enemy.position - w.player.position);
        plan = std::format("fighting {} {:.0f}/{:.0f} at {:.1f} task {}", name_of(enemy.name), enemy.health, enemy.max_health, distance, enemy.task);
        if (distance > reach + 0.6f) { approach(enemy.position, reach); rhythm = 0; return; }
        path.clear();
        if (w.character == 0 && !w.power_on && w.power >= 99.5f) { if (beat % 10 < 2) press(LB); return; } // fury
        if (w.character == 0 && !w.power_on && w.player.health < w.player.max_health * order.guard / 100 && blows_near()) { press(RB); rhythm = 0; return; }
        walk(enemy.position - w.player.position, distance > 1.2f ? 1.f : 0.5f);
        if (rhythm < 2) press(order.buttons[blow % order.buttons.size()]);
        if (++rhythm == 7) { rhythm = 0; ++blow; }
    }

    // What a player does when nothing special is asked for: fight who is near, else follow the mark.
    void play() {
        if (!playing()) { plan = "waiting in state " + std::string(w.state); return; }
        if (order.fight) if (const Thing* e = nearest_enemy(std::min(order.radius, 25.f))) return attack(*e);
        // Objects that the mission wants destroyed have a mark of their own.
        const Thing* object = nullptr;
        for (const Thing& t : w.things)
            if (t.radar == 3 && !t.dead && t.health > 0 && (!object || length(t.position - w.player.position) < length(object->position - w.player.position))) object = &t;
        if (object) return attack(*object);
        const game::Mark* best = nullptr;
        for (const auto& m : w.marks)
            if (m.objective && (!best || length(m.position - w.player.position) < length(best->position - w.player.position))) best = &m;
        if (best) { plan = "going to the objective at " + text_of(best->position); go(best->position, w.character == 7 ? 3.f : 0.5f); }
        else if (const Thing* e = order.fight ? nearest_enemy(order.radius) : nullptr) attack(*e);
        else plan = "waiting";
    }

    void run() {
        const auto finished = [&] { return done(); };
        if (order.verb == "wait") { plan = "waiting"; while (!finished()) step(); }
        else if (order.verb == "jump") jump(*order.place, order.within);
        else if (order.verb == "look") { plan = "looking"; while (!finished() && !look(*order.place)) step(); }
        else if (order.verb == "teleport") {
            plan = "aiming a teleport at " + text_of(*order.place);
            while (!(w.can_teleport && length(w.teleport_to - *order.place) < order.within)) { look(*order.place); step(); }
            const Vec to = w.teleport_to, from = w.player.position;
            for (int i = 0; i < 60 && (i < 5 || length(w.player.position - from) < 1); ++i) { if (i < 3) press(RB); step(); }
            for (int i = 0; i < 15; ++i) step();
            log(std::format("teleported to {}, at {}", text_of(to), text_of(w.player.position)));
        }
        else if (order.verb == "use") {
            const uint32_t name = game::name_hash(order.target);
            const Thing* t = w.find(name);
            if (!t) throw Stop{"there is no " + order.target};
            const Vec at = t->position;
            const float health = t->health;
            plan = "using " + order.target;
            for (;;) {
                if (playing() && approach(at, order.within)) break;
                step();
            }
            // Turned to it and pressed once: a second press would break the action off.
            for (int i = 0; i < 6; ++i) { walk(at - w.player.position, 0.35f); step(); }
            for (int i = 0; i < 20; ++i) step();
            for (int i = 0; i < 3; ++i) { press(X); step(); }
            for (int i = 0; i < 90 && playing() && !finished(); ++i) step();
            t = w.find(name);
            log(std::format("used {}: health {} to {}", order.target, health, t ? t->health : 0));
        }
        else if (order.verb == "heal") {
            plan = "healing";
            // Held down while standing still. It begins only some time after the last fight, so let go and try again when nothing happens.
            for (float last = 0; !finished() && w.player.health < w.player.max_health - 0.5f;) {
                if (playing() && beat % 60 > 3) heal_button();
                else if (w.player.health > last + 2) { last = w.player.health; beat = 4; heal_button(); }
                step();
            }
        }
        else if (order.verb == "play") { while (!finished()) { play(); step(); } }
        else if (order.verb == "fight") {
            for (int quiet = 0; !finished();) {
                const Thing* e = playing() ? nearest_enemy(order.radius) : nullptr;
                if (e) { attack(*e); quiet = 0; }
                else if (order.until.empty() && playing() && ++quiet > 15) break;
                step();
            }
        } else if (order.verb == "destroy") {
            while (!finished()) {
                const Thing* t = w.find(game::name_hash(order.target));
                if (playing()) {
                    if (!t || t->dead || (t->has_health && t->health <= 0)) break;
                    attack(*t);
                }
                step();
            }
        } else if (order.verb == "goto") {
            while (!finished()) {
                std::optional<Vec> goal = order.place;
                if (order.target == "objective") { for (const auto& m : w.marks) if (m.objective) { goal = m.position; break; } }
                else if (!order.target.empty()) if (const Thing* t = w.find(game::name_hash(order.target))) goal = t->position;
                if (playing() && !goal) throw Stop{"there is no " + order.target};
                plan = "going to " + (goal ? text_of(*goal) : order.target);
                const Thing* e = order.fight && playing() ? nearest_enemy(std::min(order.radius, 6.f)) : nullptr;
                if (e) attack(*e);
                else if (playing() && go(*goal, order.within)) break;
                step();
            }
        }
        release();
    }
};

std::string dump(const fs::path& file) {
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    std::ofstream out(file);
    const World& w = g_world;
    out << game::describe_state() << "\nmission step " << w.mission_step << (w.won ? " won" : "") << " mission state " << name_of(w.mission_state) << '\n';
    out << "camera " << text_of(w.camera) << " right " << text_of(w.view.right) << " down " << text_of(w.view.down) << " forward " << text_of(w.view.forward) << '\n';
    if (w.can_teleport) out << "teleport to " << text_of(w.teleport_to) << '\n';
    out << "player " << line_of(w.player) << " forward " << text_of(w.player.axes.forward) << '\n';
    for (const auto& g : w.goals) out << "goal " << name_of(g.name) << (g.active() ? " active" : g.complete() ? " complete" : "") << (g.mission() ? " mission" : "") << (g.required ? " required" : "") << '\n';
    for (const auto& m : w.marks) out << "mark " << m.kind << (m.objective ? " objective" : "") << " at " << text_of(m.position) << '\n';
    for (const Thing& t : w.things) out << line_of(t) << '\n';
    return out ? "" : "cannot write " + file.string();
}
} // namespace

void set_game_dir(const fs::path& folder) { g_game_dir = folder; }
bool check(const std::vector<std::string>& words, std::string& error) {
    Order o;
    return parse(words, o, error);
}
void observe(uint64_t) {
    if (g_invincible) game::set_invincible(true);
    if (!g_watch) return;
    const auto start = std::chrono::steady_clock::now();
    g_world = game::read_world();
    g_read_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    ++g_reads;
}
std::string run(const std::vector<std::string>& words, Input& input, const fs::path& output, const std::function<bool()>& next) {
    Order order;
    if (std::string why; !parse(words, order, why)) return why;
    if (order.verb == "invincible") {
        g_invincible = true;
        log::warn(log::Cat::App, "PARTIAL: the character cannot die from here on; this run proves no mission");
        return "";
    }
    g_watch = true;
    struct Off { ~Off() { g_watch = false; } } off;
    input.pad_connect(0, "Autopilot");
    if (!next()) return "the simulation stands still";
    load_level_files(g_world.level);
    if (order.verb == "dump") return dump(output / order.file);
    Pilot pilot(input, next, order);
    const uint64_t from = g_world.step;
    try { pilot.run(); }
    catch (const Stop& s) {
        input.pad_state(0, {});
        dump(output / "stopped.txt");
        return s.why;
    }
    pilot.log(std::format("{} done after {} steps, health {:.0f}, mission step {}; reading took {:.2f} ms a step", order.verb, g_world.step - from, g_world.player.health, g_world.mission_step, g_read_ms / double(std::max<uint64_t>(g_reads, 1))));
    return "";
}
} // namespace xmn::app::autopilot
