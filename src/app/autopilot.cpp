#include "app/autopilot.h"
#include "app/autopilot_core.h"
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
constexpr const Character* kCharacters[] = {&wolverine, &nightcrawler, &iceman};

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
} // namespace
std::string name_of(uint32_t hash) {
    const auto it = g_names.find(hash);
    return it == g_names.end() ? std::format("{:07x}", hash) : it->second;
}
std::string text_of(Vec v) { return std::format("{:.2f} {:.2f} {:.2f}", v.x, v.y, v.z); }
namespace {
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
constexpr Verb kVerbs[] = {{"goto", Takes::Place}, {"jump", Takes::Place}, {"look", Takes::Place}, {"use", Takes::Name}, {"destroy", Takes::Name}, {"dump", Takes::Name},
    {"fight", Takes::Nothing}, {"play", Takes::Nothing}, {"wait", Takes::Nothing}, {"invincible", Takes::Nothing}};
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
    const auto known = [&]() -> std::optional<Takes> {
        for (const Verb& v : kVerbs) if (v.name == o.verb) return v.takes;
        for (const Character* c : kCharacters) for (const Verb& v : c->verbs) if (v.name == o.verb) return v.takes;
        return {};
    }();
    if (!known) return bad("there is no such order");
    if (o.verb == "goto") {
        if (!place() && !more()) return bad("expected X Y Z, the name of an object or 'objective'");
        if (!o.place) o.target = w[i++];
    } else if (known == Takes::Place && !place()) return bad("expected X Y Z");
    else if (known == Takes::Name) {
        if (!more()) return bad("expected a name");
        (o.verb == "dump" ? o.file : o.target) = w[i++];
    }
    if (o.verb == "play") o.fight = true;
    const auto numeric = [](std::string_view name) { return std::ranges::any_of(kCharacters, [&](const Character* c) { return std::ranges::find(c->numbers, name) != c->numbers.end(); }); };
    while (more()) {
        const std::string& option = w[i++];
        if (option == "fighting") { o.fight = true; continue; }
        if (option == "unbroken") { o.unbroken = true; continue; }
        if (!more()) return bad(option + " needs a value");
        const std::string& value = w[i++];
        bool ok = true;
        if (option == "within") ok = number(value, o.within);
        else if (option == "radius") ok = number(value, o.radius);
        else if (option == "run") ok = number(value, o.run_up);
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
        } else if (numeric(option)) ok = number(value, o.numbers[option]);
        else return bad("unknown option " + option);
        if (!ok) return bad("wrong value for " + option + ": " + value);
    }
    if ((o.verb == "play" || o.verb == "wait") && o.until.empty()) return bad("needs an 'until'");
    return true;
}

} // namespace

// ---- playing -------------------------------------------------------------------------------------------------
Pilot::Pilot(const Session& s) : input(s.input), next(s.next), order(s.order), w(s.world), grid(s.grid), left(s.order.steps) {}
void Pilot::log(const std::string& text) const { log::info(log::Cat::App, "autopilot: step {}: {}", w.step, text); }
void Pilot::step() {
    single_step();
    const bool wanted = std::ranges::any_of(order.until, [](const Condition& c) { return c.kind == "state" && c.name == "message"; });
    for (int i = 0; w.state == "message" && !wanted; ++i) { if (i % 20 >= 10 && i % 20 < 12) press(A); single_step(); }
}

void Pilot::single_step() {
    if (!(pad == sent)) { input.pad_state(0, pad); sent = pad; }
    log::debug(log::Cat::App, "autopilot: step {} at {} facing {:.2f} {:.2f} health {:.0f} power {:.0f}{}{} stick {} {} {} {} looks {:.2f} {:.2f} {:.2f} buttons {:x} {}", w.step, text_of(w.player.position), w.player.axes.forward.x, w.player.axes.forward.z, w.player.health, w.power, w.power_on ? "!" : "", w.can_heal ? "+" : "",
        pad.x, pad.y, pad.rx, pad.ry, w.view.forward.x, w.view.forward.y, w.view.forward.z, pad.buttons, plan);
    pad = {};
    if (!next()) throw Stop{"the simulation stands still"};
    ++beat;
    if (--left <= 0) throw Stop{std::format("not done after {} steps while doing: {}", order.steps, plan)};
    if (w.state == "failed" && !w.won) throw Stop{"the mission has failed while doing: " + plan};
}

void Pilot::walk(Vec direction, float speed) {
    const auto flat = [](Vec v) { const float l = std::hypot(v.x, v.z); return l > 1e-4f ? Vec{v.x / l, 0, v.z / l} : Vec{}; };
    const Vec d = flat(direction), right = flat(w.view.right);
    Vec forward = flat(w.view.forward);
    if (std::abs(w.view.forward.y) > 0.9f) forward = flat(Vec{} - w.view.down); // looking straight down
    pad.x = int32_t(std::lround(std::clamp(dot(d, right) * speed, -1.f, 1.f) * 32767));
    pad.y = int32_t(std::lround(std::clamp(-dot(d, forward) * speed, -1.f, 1.f) * 32767));
}

bool Pilot::enemy(const Thing& t) const {
    if (t.dead || t.health <= 0) return false;
    // Some that fly are no characters and have no mark of their own.
    if (t.is("xmenJetPack") || t.is("xmenFireRaptor") || t.is("xmenPyro")) return true;
    return t.team != 1 && t.radar >= 1 && t.radar <= 2;
}

const Thing* Pilot::nearest_enemy(float radius) const {
    const Thing* best = nullptr;
    for (const Thing& t : w.things)
        if (enemy(t) && length(t.position - w.player.position) < std::min(radius, best ? length(best->position - w.player.position) : 1e9f)) best = &t;
    return best;
}

constexpr int kMelee = 1;                         // Thing::task of somebody who strikes
bool Pilot::blows_near() const { return std::ranges::any_of(w.things, [&](const Thing& t) { return enemy(t) && t.task == kMelee && length(t.position - w.player.position) < 3.5f; }); }

bool Pilot::finished() const {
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

bool Pilot::approach(Vec goal, float within) {
    const Vec here = w.player.position;
    if (flat_distance(here, goal) < within && std::abs(here.y - goal.y) < 3) { path.clear(); path_goal.x = 1e9f; return true; }
    if (length(goal - path_goal) > 2 || path.empty()) {
        if (length(goal - path_goal) > 2) { best_distance = 1e9f; since_progress = 0; }
        path = grid.path(here, goal);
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

// From where he stands, straight at a place, steering in the air. The script chooses the edge.
void Pilot::jump(Vec goal, float within) {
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

bool Pilot::look(Vec goal) {
    const Vec to = goal - w.camera, forward = w.view.forward;
    const Vec right{forward.z, 0, -forward.x};
    const float yaw = std::atan2(to.x * right.x + to.z * right.z, to.x * forward.x + to.z * forward.z);
    const float pitch = std::atan2(-to.y, std::hypot(to.x, to.z)) - std::asin(std::clamp(-forward.y, -1.f, 1.f)); // positive: look higher
    const auto stick = [](float error) { return std::abs(error) < 0.03f ? 0.f : std::copysign(0.27f + 0.73f * std::min(std::abs(error) / 0.6f, 1.f), error); };
    pad.rx = int32_t(std::lround(stick(yaw) * 32767));
    pad.ry = int32_t(std::lround(stick(pitch) * 32767)); // pulled back lifts the view
    return std::abs(yaw) < 0.05f && std::abs(pitch) < 0.05f;
}

void Pilot::play() {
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
    if (best) { plan = "going to the objective at " + text_of(best->position); go(best->position, near_mark); }
    else if (const Thing* e = order.fight ? nearest_enemy(order.radius) : nullptr) attack(*e);
    else plan = "waiting";
}

void Pilot::use(const std::string& target) {
    const uint32_t name = game::name_hash(target);
    const Thing* t = w.find(name);
    if (!t) throw Stop{"there is no " + target};
    const Vec at = t->position;
    const float health = t->health;
    for (bool broken = true; broken;) {
        plan = "using " + target;
        for (;;) {
            const Thing* e = order.unbroken && order.fight && playing() ? nearest_enemy(4) : nullptr;
            if (e) attack(*e);
            else if (playing() && approach(at, order.within)) break;
            step();
        }
        // Turned to it and pressed once: a second press would break the action off.
        for (int i = 0; i < 6; ++i) { walk(at - w.player.position, 0.35f); step(); }
        for (int i = 0; i < 20; ++i) step();
        for (int i = 0; i < 3; ++i) { press(X); step(); }
        // A blow breaks it off too; with "unbroken" he then begins anew, and also while a condition given with it does not hold.
        broken = false;
        for (int i = 0; i < 90 && !broken && playing() && !finished(); ++i) {
            const float before = w.player.health;
            step();
            broken = order.unbroken && w.player.health < before - 1;
        }
        if (broken) log("a blow broke off the work at " + target);
        else broken = order.unbroken && !order.until.empty() && playing() && !finished();
    }
    t = w.find(name);
    log(std::format("used {}: health {} to {}", target, health, t ? t->health : 0));
}

void Pilot::heal() {
    plan = "healing";
    // Held down while standing still. It begins only some time after the last fight, so let go and try again when nothing happens.
    for (float last = 0; !finished() && w.player.health < w.player.max_health - 0.5f;) {
        if (playing() && beat % 60 > 3) heal_button();
        else if (w.player.health > last + 2) { last = w.player.health; beat = 4; heal_button(); }
        step();
    }
}

void Pilot::run() {
    if (order.verb == "wait") { plan = "waiting"; while (!finished()) step(); }
    else if (order.verb == "jump") jump(order.given_place(), order.within);
    else if (order.verb == "look") { plan = "looking"; while (!finished() && !look(order.given_place())) step(); }
    else if (order.verb == "use") use(order.target);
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
    } else own_order();
    pad = {};
    step();
}

namespace {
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
    const auto character = std::ranges::find(kCharacters, g_world.character, &Character::number);
    if (character == std::end(kCharacters)) return "nobody can play character " + std::to_string(g_world.character);
    for (const auto& [name, value] : order.numbers)
        if (std::ranges::find((*character)->numbers, name) == (*character)->numbers.end()) return std::string((*character)->name) + " has no option " + name;
    const auto pilot = (*character)->pilot({input, next, order, g_world, g_grid});
    const uint64_t from = g_world.step;
    try { pilot->run(); }
    catch (const Stop& s) {
        input.pad_state(0, {});
        dump(output / "stopped.txt");
        return s.why;
    }
    pilot->log(std::format("{} done after {} steps, health {:.0f}, mission step {}; reading took {:.2f} ms a step", order.verb, g_world.step - from, g_world.player.health, g_world.mission_step, g_read_ms / double(std::max<uint64_t>(g_reads, 1))));
    return "";
}
} // namespace xmn::app::autopilot
