// What the game is doing, its levels, and the switches for tests; docs/engine.md and docs/simulation-analysis.md.
#include "core/log.h"
#include "game/internal.h"
#include "menus/program.h"
#include <algorithm>
#include <array>
#include <format>
#include <mutex>

namespace xmn::game {
namespace {
struct Known { Level level; uint8_t id; };
constexpr std::string_view W = "Wolverine", N = "Nightcrawler", I = "Iceman";
constexpr std::array kLevels{                     // the mission table at 0x824a08; id: position in the names at 0x824678
    Known{{"Statue.StatueB", W, 0}, 31}, Known{{"Statue.StatueA", I, 1}, 30}, Known{{"Alk.AlkNCA", N, 2}, 1}, Known{{"Alk.AlkNCE", N, 3}, 4},
    Known{{"Alk.AlkWOB", W, 4}, 5}, Known{{"Alk.AlkWOC", W, 5}, 6}, Known{{"Alk.AlkWOF", W, 6}, 8}, Known{{"Alk.AlkWOD", W, 7}, 7},
    Known{{"Alk.AlkNCC", N, 8}, 2}, Known{{"Alk.AlkNCD", N, 9}, 3}, Known{{"Nuclear.NuclearA", I, 10}, 22}, Known{{"Nuclear.NuclearB", I, 11}, 23},
    Known{{"Nuclear.NuclearD", I, 12}, 24}, Known{{"Samurai.SamuraiA", W, 13}, 25}, Known{{"Samurai.SamuraiC", W, 14}, 27}, Known{{"Bridge.BridgeA", N, 15}, 9},
    Known{{"Bridge.BridgeB", N, 16}, 10}, Known{{"Samurai.SamuraiB", W, 17}, 26}, Known{{"Samurai.SamuraiE", W, 18}, 28}, Known{{"Samurai.SamuraiF", W, 19}, 29},
    Known{{"Chase.ChaseA", I, 20}, 11}, Known{{"Chase.ChaseAB", I, 21}, 12}, Known{{"Chase.ChaseBB", I, 22}, 13}, Known{{"MMold.MMoldWOA", W, 23}, 20},
    Known{{"MMold.MMoldNCA", N, 24}, 18}, Known{{"MMold.MMoldIMA", I, 25}, 17}, Known{{"MMold.MMoldNCB", N, 26}, 19}, Known{{"MMold.MMoldWOB", W, 27}, 21},
    Known{{"Danger.DangerE", "", 28}, 16}, Known{{"Danger.DangerA", "", 29}, 14}, Known{{"Danger.DangerC", "", 30}, 15},
};
constexpr auto kPublic = [] {
    std::array<Level, kLevels.size()> v;
    for (size_t i = 0; i < v.size(); ++i) v[i] = kLevels[i].level;
    return v;
}();

std::string_view character_name(uint32_t id) { return id == 0 ? W : id == 2 ? N : id == 7 ? I : ""; }

std::string g_arguments;
std::atomic<bool> g_loading{false};
std::atomic<uint32_t> g_sub_state{0};             // of state 0, as of the last step
std::mutex g_mutex;
struct Player { bool known = false; float health = 0; std::array<float, 3> position{}; } g_player;

// The game gives its option parser an empty text; here the original is about to call that.
void command_line(guest::Call& c) {
    static const guest::addr text = guest::alloc(0x1000);
    if (g_arguments.empty()) return;
    std::memcpy(guest::ptr(text), g_arguments.c_str(), std::min<size_t>(g_arguments.size() + 1, 0xfff)); // the parser writes into it
    c.args[0] = text;
}
void loading_screen(guest::Call&) { g_loading = true; }
guest::addr game_data() { return global<uint32_t>(at::state) == 0 ? global<guest::addr>(at::state_table + 16) : 0; }
} // namespace
uint32_t sub_state() {
    const guest::addr game = game_data(), sub = game ? global<guest::addr>(game + 8) : 0;
    return sub ? global<uint32_t>(sub) : 0;
}

std::span<const Level> levels() { return kPublic; }
void set_arguments(std::string s) { g_arguments = std::move(s); }

void state_step() {
    g_loading = false;                            // levels load inside one step, so a new step means that is over
    const guest::addr game = game_data();
    g_sub_state = sub_state();
    if (options().skip_intro && global<uint32_t>(at::state) == 6) global<float>(at::state_time) = 3; // seconds the start picture stays

    Player p;
    const guest::addr level = game ? global<guest::addr>(game + 0xc) : 0, slot = level ? global<guest::addr>(level + 0xac) : 0;
    if (const guest::addr character = slot ? global<guest::addr>(slot + 0xd4) : 0) {
        p.known = true;
        p.health = global<float>(character + 0xd8);
        if (const guest::addr at = guest::thiscall(global<guest::addr>(global<guest::addr>(character) + 0x34), character)) std::copy_n(guest::ptr<float>(at), 3, p.position.begin());
    }
    std::lock_guard l(g_mutex);
    g_player = p;
}

namespace {
std::string_view state_name() {
    if (step() == 0) return "start";
    if (g_loading) return "loading";
    switch (global<uint32_t>(at::state)) {
    case 0:
        switch (g_sub_state) {
        case 2: case 5: return "pause";
        case 3: return "message";
        case 4: return "cutscene";
        case 7: return "failed";
        case 0: return "loading";
        default: return "play";
        }
    case 1: case 2: return "menu";
    case 3: return "loading";
    case 4: return "movie";
    default: return "start";
    }
}
} // namespace
bool in_state(std::string_view name) { return state_name() == name; }

std::string describe_state() {
    const uint32_t level = global<uint32_t>(at::level);
    const auto known = std::ranges::find(kLevels, level, &Known::id);
    std::string s = std::format("step {} state {} ({}.{})", step(), state_name(), global<uint32_t>(at::state), g_sub_state.load());
    if (known != kLevels.end()) s += std::format(" level {} mission {}", known->level.name, known->level.mission);
    if (const auto who = character_name(global<uint32_t>(at::character)); known != kLevels.end() && !who.empty()) s += std::format(" character {}", who);
    std::lock_guard l(g_mutex);
    if (g_player.known) s += std::format(" health {:.1f} position {:.3f} {:.3f} {:.3f}", g_player.health, g_player.position[0], g_player.position[1], g_player.position[2]);
    return s;
}

bool start_level(std::string_view name, std::string_view character) {
    const auto it = std::ranges::find(kLevels, name, [](const Known& k) { return k.level.name; });
    if (it == kLevels.end()) return false;
    uint32_t who = 9;                             // as the level wants
    if (!character.empty()) {
        if (character == W) who = 0;
        else if (character == N) who = 2;
        else if (character == I) who = 7;
        else return false;
    }
    global<uint32_t>(at::level) = it->id;
    global<uint32_t>(at::character) = who;
    guest::call(0x4cea00, {0});                   // request state 0
    return true;
}
void complete_objectives() { global<uint8_t>(0x8cade8) = 1; }
void fail_mission() { global<uint8_t>(0x8cadf4) = 1; }
void set_invincible(bool on) { global<uint8_t>(0x8d7680) = on; }

void plan_state(Plan& plan) {
    menus::program::host_options().arguments = [] { return g_arguments.c_str(); };
    plan.before(0x4496b8, "8d742410a3d4f19c04", "command line", &command_line);
    plan.before(0x4d79f0, "81ec08040000", "loading screen", &loading_screen);
}
} // namespace xmn::game
