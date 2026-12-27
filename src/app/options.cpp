#include "app/options.h"
#include "core/log.h"
#include <algorithm>
#include <charconv>

namespace xmn::app {
const char* const kHelp = R"(xmen-native: plays your own copy of X-Men: The Official Game on Linux

Values follow after a blank or an equals sign: --renderer vulkan, --renderer=vulkan.

Start
  --launcher | --skip-launcher  open the launcher, or start the game directly
  --game-dir DIR                use this installation
  --data-dir DIR                imported games and saves (default $XDG_DATA_HOME/xmen-native)
  --save-dir DIR                saved games
  --config-dir DIR              settings (default $XDG_CONFIG_HOME/xmen-native)
  --classic | --enhanced        the original picture, or modern rendering (preset high)
  --preset classic|classic_plus|low|medium|high|ultra|cinematic|custom
  --no-mods                     only the original files
  --safe-mode                   OpenGL, small window, original picture, no mods
  --level MISSION.STAGE         start in this level, for example Alk.AlkWOB; see --list-missions
  --character wolverine|nightcrawler|iceman
  --no-movies                   skip every film

Display
  --renderer auto|vulkan|opengl
  --window-size WxH             size of the window, or display mode with --exclusive
  --render-size WxH             size of the game's picture (default: that of the window)
  --windowed | --borderless | --exclusive
  --display N                   which screen, from 0
  --aspect window|original|widescreen
  --vsync on|off
  --fps-limit N                 0 = no limit
  --overlay                     developer overlay (F10)

Installation
  --import-media PATH           import a disc image, archive, drive or folder
  --inspect-media [PATH]        what a disc, image or archive holds
  --list-installations
  --list-supported-versions
  --validate-installation       quick check: every file present and readable
  --verify-assets               full check with checksums
  --repair-installation [MEDIA] restore damaged files
  --move-installation DIR, --import-saves PATH, --export-saves ZIP, --backup-saves, --list-saves
  --install-mod PATH, --list-mods

Diagnostics
  --self-test                   check this computer and the installation
  --self-test-json FILE         also write the results as JSON
  --diagnostics                 print a report
  --export-diagnostics FILE     write a report without personal or game data
  --benchmark [SECONDS]         measure the place that --level or --script leads to, else the main menu
  --benchmark-all-missions [SECONDS]
  --benchmark-json FILE
  --list-missions
  --headless                    no window and no sound
  --no-pictures                 with --headless: no graphics device either; nothing is drawn
  --script FILE                 run a test script (docs/testing.md)
  --output-dir DIR              where scripts put pictures; the log goes there too (default: this folder,
                                and the log to $XDG_STATE_HOME/xmen-native/logs)
  --record-input FILE | --play-input FILE   input by simulation step
  --lockstep                    a clock that only the simulation moves, so that equal input gives equal runs; no sound
  --picture-every N             with --lockstep: one picture after N steps, for faster runs
  --state-log FILE              one line about the game for every simulation step
  --sound-log FILE              one line about everything that is heard, for every simulation step
  --dump-frame DIR              write everything one picture consists of
  --trace-api                   log every call of the game to Windows
  --gpu-validation              Vulkan validation layer or OpenGL debug output
  --debug | --log-level trace|debug|info|warn|error
  --version | --help
)";

namespace {
constexpr std::string_view kInstaller[] = {
    "--import-media", "--import-iso", "--import-cue", "--import-archive", "--import-installer", "--inspect-media", "--validate-assets",
    "--verify-installation", "--repair-installation", "--move-installation", "--list-installations", "--import-saves", "--export-saves",
    "--backup-saves", "--list-saves", "--install-mod", "--list-mods"};

struct Arguments {
    std::vector<std::pair<std::string, bool>> list;  // text; whether it was the value behind an equals sign
    size_t at = 0;
    std::string& error;

    bool next(std::string& out) {
        if (at >= list.size()) return false;
        if (list[at].second) { error = list[at - 1].first + " takes no value"; return false; }
        out = list[at++].first;
        return true;
    }
    bool has_value() const { return at < list.size() && (list[at].second || !list[at].first.starts_with("--")); }
    std::string value() {
        if (has_value()) return list[at++].first;
        if (error.empty()) error = list[at - 1].first + " needs a value";
        return {};
    }
    void number(int& out, int low, int high) { parse_number(value(), out, low, high); }
    void parse_number(std::string_view text, int& out, int low, int high) {
        if (!error.empty()) return;
        int n = 0;
        const auto [p, ec] = std::from_chars(text.data(), text.data() + text.size(), n);
        if (ec != std::errc{} || p != text.data() + text.size() || n < low || n > high) error = std::format("expected a number from {} to {}, not '{}'", low, high, text);
        else out = n;
    }
    void size(int& w, int& h) {
        const std::string text = value();
        const auto x = text.find('x');
        if (!error.empty()) return;
        if (x == text.npos) { error = "a size looks like 1920x1080, not '" + text + "'"; return; }
        parse_number(std::string_view(text).substr(0, x), w, 64, 16384);
        parse_number(std::string_view(text).substr(x + 1), h, 64, 16384);
    }
    template <class T> void choice(T& out, std::initializer_list<std::pair<std::string_view, T>> choices) {
        const std::string text = value();
        if (!error.empty()) return;
        std::string known;
        for (const auto& [name, v] : choices) {
            if (name == text) { out = v; return; }
            known += (known.empty() ? "" : ", ") + std::string(name);
        }
        error = "'" + text + "' is not one of " + known;
    }
};
} // namespace

CommandLine parse(const std::vector<std::string>& args, Paths& paths, Settings& s) {
    using Task = CommandLine::Task;
    CommandLine c;
    Arguments in{{}, 0, c.error};
    for (const auto& a : args) {
        const auto eq = a.starts_with("--") ? a.find('=') : a.npos;
        in.list.emplace_back(a.substr(0, eq), false);
        if (eq != a.npos) in.list.emplace_back(a.substr(eq + 1), true);
    }
    // Folders first, because they decide which configuration file is read.
    for (size_t i = 0; i + 1 < in.list.size(); ++i) {
        if (in.list[i].first == "--config-dir") paths.config = in.list[i + 1].first;
        else if (in.list[i].first == "--data-dir") paths.data = in.list[i + 1].first;
    }
    s = Settings::load(paths.config_file());
    log::set_level(s.log_level);

    for (auto& [text, is_value] : in.list) {
        if (is_value) continue;
        const std::string own = text == "--validate-installation" ? "--validate-assets" : text == "--verify-assets" ? "--verify-installation" : text;
        if (std::ranges::find(kInstaller, own) == std::end(kInstaller)) continue;
        c.task = Task::Installer;
        for (const auto& [t, v] : in.list) c.installer_args.push_back(&t == &text ? own : t);
        return c;
    }

    const auto preset = [&](Preset p) { s.preset = p; };
    for (std::string a; c.error.empty() && in.next(a);) {
        if (a == "--config-dir" || a == "--data-dir") in.value();
        else if (a == "--help" || a == "-h") c.task = Task::Help;
        else if (a == "--version") c.task = Task::Version;
        else if (a == "--launcher") c.task = Task::Launcher;
        else if (a == "--skip-launcher") c.skip_launcher = true;
        else if (a == "--game-dir") s.game_dir = in.value();
        else if (a == "--save-dir") s.save_dir = in.value();
        else if (a == "--classic") preset(Preset::Classic);
        else if (a == "--enhanced") preset(Preset::High);
        else if (a == "--preset") {
            const std::string name = in.value();
            Preset found = Preset::Classic;
            while (found != Preset::Custom && name_of(found) != name) found = Preset(int(found) + 1);
            if (c.error.empty() && name_of(found) != name) c.error = "unknown preset: " + name;
            preset(found);
        }
        else if (a == "--no-mods") s.mods_enabled = false;
        else if (a == "--safe-mode") c.safe_mode = true;
        else if (a == "--language") in.choice<std::string>(s.launcher_language, {{"auto", ""}, {"en", "en"}, {"de", "de"}, {"tr", "tr"}});
        else if (a == "--level") c.level = in.value();
        else if (a == "--character") in.choice<std::string>(c.character, {{"wolverine", "Wolverine"}, {"nightcrawler", "Nightcrawler"}, {"iceman", "Iceman"}});
        else if (a == "--no-movies") c.no_movies = true;
        else if (a == "--renderer") in.choice(s.renderer, {{"auto", Backend::Auto}, {"vulkan", Backend::Vulkan}, {"opengl", Backend::OpenGL}});
        else if (a == "--window-size") in.size(s.width, s.height);
        else if (a == "--render-size") in.size(s.render_width, s.render_height);
        else if (a == "--display") in.number(s.display, 0, 64);
        else if (a == "--windowed") s.window_mode = WindowMode::Windowed;
        else if (a == "--borderless") s.window_mode = WindowMode::Borderless;
        else if (a == "--exclusive") s.window_mode = WindowMode::Exclusive;
        else if (a == "--aspect") in.choice(s.aspect, {{"window", Aspect::Window}, {"original", Aspect::Original}, {"widescreen", Aspect::Widescreen}});
        else if (a == "--vsync") in.choice(s.vsync, {{"on", true}, {"off", false}});
        else if (a == "--fps-limit") in.number(s.fps_limit, 0, 1000);
        else if (a == "--overlay") s.overlay = true;
        else if (a == "--self-test") c.task = Task::SelfTest;
        else if (a == "--self-test-json") { c.task = Task::SelfTest; c.json = in.value(); }
        else if (a == "--diagnostics") c.task = Task::Diagnostics;
        else if (a == "--export-diagnostics") { c.task = Task::Diagnostics; c.report = in.value(); }
        else if (a == "--list-supported-versions") c.task = Task::ListVersions;
        else if (a == "--list-missions") c.task = Task::ListMissions;
        else if (a == "--benchmark" || a == "--benchmark-all-missions") {
            c.task = a == "--benchmark" ? Task::Benchmark : Task::BenchmarkAll;
            if (in.has_value()) in.number(c.benchmark_seconds, 1, 86400);
        }
        else if (a == "--benchmark-json") c.json = in.value();
        else if (a == "--headless") c.headless = true;
        else if (a == "--no-pictures") c.no_pictures = true;
        else if (a == "--script") c.script = in.value();
        else if (a == "--output-dir") c.output_dir = in.value();
        else if (a == "--record-input") c.record_input = in.value();
        else if (a == "--play-input") c.play_input = in.value();
        else if (a == "--lockstep") c.lockstep = true;
        else if (a == "--picture-every") in.number(c.picture_every, 1, 1000);
        else if (a == "--state-log") c.state_log = in.value();
        else if (a == "--sound-log") c.sound_log = in.value();
        else if (a == "--dump-frame") c.dump_frame = in.value();
        else if (a == "--trace-api") c.trace_api = true;
        else if (a == "--gpu-validation") c.validation = true;
        else if (a == "--debug") s.log_level = "debug";
        else if (a == "--log-level") s.log_level = in.value();
        else c.error = "unknown option: " + a;
    }
    if (c.error.empty() && !log::set_level(s.log_level)) c.error = "unknown log level: " + s.log_level;
    if (c.error.empty() && !c.record_input.empty() && !c.play_input.empty()) c.error = "--record-input and --play-input exclude each other";
    if (c.error.empty() && c.no_pictures && !c.headless) c.error = "--no-pictures needs --headless";
    if (c.error.empty() && c.no_pictures && (c.task != Task::Play || !c.dump_frame.empty())) c.error = "--no-pictures excludes --benchmark and --dump-frame";
    if (c.error.empty() && c.picture_every > 1 && !c.lockstep) c.error = "--picture-every needs --lockstep";
    if (c.safe_mode) {
        s.renderer = Backend::OpenGL; s.window_mode = WindowMode::Windowed; s.width = 1024; s.height = 768;
        s.render_width = s.render_height = 0; s.aspect = Aspect::Window; s.hud_scale = 1; s.hdr = false;
        s.preset = Preset::Classic; s.vsync = true; s.fps_limit = 0; s.mods_enabled = false;
        s.bindings = default_bindings();
    }
    return c;
}

std::string engine_arguments(const CommandLine& c) {
    std::string out;
    const auto add = [&](const std::string& t) { out += (out.empty() ? "-" : " -") + t; };
    if (c.no_movies) add("noMovies");
    if (!c.level.empty()) add("Level=" + c.level);
    if (!c.character.empty()) add("Character=" + c.character);
    return out;
}
} // namespace xmn::app
