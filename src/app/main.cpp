#include "app/autopilot.h"
#include "app/diagnostics.h"
#include "app/display.h"
#include "app/options.h"
#include "app/script.h"
#include "app/session.h"
#include "app/state_trace.h"
#include "bodies/counts.h"
#include "core/log.h"
#include "bodies/body_compare.h"
#include "bodies/own_bindings.h"
#include "havok/bindings.h"
#include "image/classes.h"
#include "game/game.h"
#include "game/settings_bridge.h"
#include "game/world.h"
#include "port/coverage.h"
#include "port/direct.h"
#include "port/order.h"
#include "port/port.h"
#include "installer/cli.h"
#include "installer/installer.h"
#include "runtime/guest.h"
#include "version.h"
#include "win32/input.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <atomic>
#include <csignal>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include "win32/sound.h"
#include <sys/file.h>
#include <thread>
#include <unistd.h>

namespace fs = std::filesystem;
using namespace xmn;
namespace {
// Replaces this process; returns only when there is no launcher.
void run_launcher(const std::vector<std::string>& args) {
    std::error_code ec;
    const fs::path p = fs::read_symlink("/proc/self/exe", ec).parent_path() / "xmen-launcher";
    std::vector<char*> argv{const_cast<char*>(p.c_str())};
    for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);
    execv(p.c_str(), argv.data());
}
int fail(const std::string& message, bool window) {
    log::error(log::Cat::App, "{}", message);
    if (window) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "X-Men: The Official Game", message.c_str(), nullptr);
    return 1;
}
// Arguments for another process of the same setup: everything except the task itself.
std::vector<std::string> without_task(const std::vector<std::string>& args) {
    std::vector<std::string> out;
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string name = args[i].substr(0, args[i].find('='));
        if (name == "--benchmark-all-missions" || name == "--benchmark-json" || name == "--level") {
            if (name == args[i] && i + 1 < args.size() && !args[i + 1].starts_with("--")) ++i;
        } else out.push_back(args[i]);
    }
    return out;
}

// What happens before every update of the simulation, on the game's thread.
app::Input* g_input = nullptr;
app::StepGate g_gate;
std::ofstream g_state_log, g_sound_log;
bool g_lockstep = false;
// For scripts/parity. Only in lockstep, so that a variable left in the environment does nothing to a normal game.
void trace_state(uint64_t step) {
    if (!g_lockstep) return;
    state_trace::write_step(uint32_t(step), [](state_trace::Addr o, uint32_t offset) {
        return guest::thiscall(state_trace::at<uint32_t>(state_trace::at<uint32_t>(o) + offset), o); });
}
void before_step(uint64_t step) {
    trace_state(step);
    port::order_step(uint32_t(step));
    bodies::look_at_bodies();                              // XMN_PHYSICS_COUNTS
    port::direct_step(uint32_t(step));
    app::autopilot::observe(step);
    g_gate.arrive(step);
    g_input->before_step(step);
    if (g_state_log.is_open()) g_state_log << step << ' ' << game::describe_state() << std::format(" random {:08x}\n", game::random_state());
    if (g_sound_log.is_open()) g_sound_log << step << win32::describe_sounds() << '\n';
}
} // namespace

int main(int argc, char** argv) {
    const std::vector<std::string> args(argv + 1, argv + argc);
    for (const auto& a : args) if (a == "--trace-api") setenv("XMN_TRACE", "1", 1); // read together with the memory below
    guest::init_memory();                             // before graphics drivers take the addresses; a failure is reported later
    Paths paths = Paths::from_environment();
    Settings settings;
    app::CommandLine cl = app::parse(args, paths, settings);
    using Task = app::CommandLine::Task;
    if (cl.task == Task::Installer) return installer::run_cli(cl.installer_args, paths).value_or(2);
    if (!cl.error.empty()) { std::cerr << cl.error << "\nTry --help.\n"; return 2; }
    if (cl.task == Task::Help) { std::cout << app::kHelp; return 0; }
    if (cl.task == Task::Version) { std::cout << "xmen-native " XMN_VERSION " (" XMN_REVISION "; " XMN_BUILD ")\n"; return 0; }
    if (cl.task == Task::ListMissions) return app::list_missions();
    // The launcher reads the same folders and the language; everything else it takes from the configuration file.
    std::vector<std::string> launcher_args{"--config-dir", paths.config.string(), "--data-dir", paths.data.string()};
    if (!settings.launcher_language.empty()) launcher_args.insert(launcher_args.end(), {"--language", settings.launcher_language});
    if (cl.task == Task::Launcher) { launcher_args.insert(launcher_args.begin(), "--launcher"); run_launcher(launcher_args); return fail("The launcher is not installed beside xmen-native.", true); }

    if (settings.game_dir.empty())
        for (const auto& i : installer::list_installations(paths)) if (i.version.supported) { settings.game_dir = i.game_dir; break; }
    if (cl.task == Task::ListVersions) return app::list_supported_versions(settings, paths);
    if (cl.task == Task::SelfTest) { const int result = app::self_test(settings, paths, cl.json); std::cout.flush(); _exit(result); } // guest threads may live on
    if (cl.task == Task::Diagnostics) {
        const std::string r = app::report(settings, paths);
        if (cl.report.empty()) { std::cout << r; return 0; }
        std::ofstream out(cl.report);
        out << r << std::flush;
        return out ? 0 : fail("cannot write " + cl.report.string(), false);
    }
    if (cl.task == Task::BenchmarkAll) return app::benchmark_all(without_task(args), cl.benchmark_seconds, paths, cl.json);

    // ---- play ----
    const bool benchmark = cl.task == Task::Benchmark, unattended = cl.headless || benchmark || !cl.script.empty();
    // A test keeps its log with its results and leaves the player's logs alone.
    const std::filesystem::path log_file = cl.output_dir.empty() ? paths.log_file() : cl.output_dir / "xmen-native.log";
    log::open_file(log_file);
    log::info(log::Cat::App, "xmen-native {} ({}; {})", XMN_VERSION, XMN_REVISION, XMN_BUILD);
    installer::remove_stale_staging(paths);
    if (settings.game_dir.empty()) {
        if (!unattended && !cl.skip_launcher) run_launcher(launcher_args); // opens the import wizard; does not return when it exists
        for (const auto& i : installer::list_installations(paths)) // imported, but its program cannot run
            return fail("The imported game cannot be started: " + i.version.label + "\n" + i.game_dir.string(), !unattended);
        return fail("No installation of X-Men: The Official Game was found. Import your copy with the launcher or --import-media.", !unattended);
    }
    if (const auto version = installer::identify(settings.game_dir); !version.supported)
        return fail("This version of the game cannot be started: " + version.label + "\n" + settings.game_dir.string(), !unattended);

    std::vector<app::ScriptLine> script;
    if (!cl.script.empty()) {
        std::ifstream in(cl.script);
        std::string problem = in ? "" : "cannot be read";
        if (!in || !app::parse_script(in, script, problem)) { std::cerr << cl.script.string() << ": " << problem << '\n'; return 2; }
    }

    if (!cl.lockstep && std::ranges::any_of(script, [](const app::ScriptLine& l) { return l.command == "auto"; })) { std::cerr << "\"auto\" in a script needs --lockstep\n"; return 2; }

    app::SessionOptions o;
    o.settings = settings; o.paths = paths;
    o.save_dir = settings.save_dir.empty() ? paths.saves() : settings.save_dir;
    o.engine_arguments = app::engine_arguments(cl);
    o.silent = cl.headless;
    o.lockstep = cl.lockstep;
    std::error_code ec;
    const fs::path saves = fs::weakly_canonical(o.save_dir, ec), original = fs::weakly_canonical(settings.game_dir, ec);
    if (std::ranges::mismatch(original, saves).in1 == original.end())
        return fail("The saved games must not go into the folder of the original game, which is never changed.\n" + o.save_dir.string(), !unattended);
    fs::create_directories(o.save_dir, ec);
    if (!fs::is_directory(o.save_dir, ec) || access(o.save_dir.c_str(), W_OK) != 0)
        return fail("The folder of the saved games cannot be written: " + o.save_dir.string(), !unattended);
    // Two running games would overwrite each other's saves.
    const int lock = open((o.save_dir / ".lock").c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0644);
    if (lock >= 0 && flock(lock, LOCK_EX | LOCK_NB) != 0) return fail("The game is already running with these saved games.", !unattended);

    std::signal(SIGTERM, [](int) { guest::request_exit(0); });
    std::signal(SIGINT, [](int) { guest::request_exit(0); });

    // These live until _exit: threads of the game may still call them.
    std::string error;
    auto& input = *new app::Input(settings, app::input_mode);
    g_input = &input;
    g_lockstep = cl.lockstep;
    app::Display* display = nullptr;
    render::Renderer* renderer = nullptr;
    win32::Host* host = nullptr;
    app::Size window{settings.width > 0 ? settings.width : 1280, settings.height > 0 ? settings.height : 720};
    if (cl.headless) {
        host = new app::SilentHost;
        win32::input::focus(true);                    // nobody else will say that the game may read its input
        if (!cl.no_pictures) renderer = app::create_renderer(settings, paths, cl.validation, {}, error).release();
        if (!renderer && !cl.no_pictures) return fail("No graphics driver works.\n" + error, false);
    } else {
        display = new app::Display(settings, paths, input);
        if (!display->open(cl.validation, error)) return fail("The window could not be opened.\n" + error, !unattended);
        window = display->window_size();
        renderer = &display->renderer();
        host = display;
        display->on_resize([](app::Size s) { return game::change_resolution(s.width, s.height); });
        if (const SDL_DisplayMode* m = SDL_GetCurrentDisplayMode(SDL_GetPrimaryDisplay()); m && m->refresh_rate > 0) o.refresh_rate = int(m->refresh_rate + 0.5f);
    }
    if (settings.overlay && renderer) renderer->toggle_overlay();
    o.screen = app::game_size(settings, window);
    log::info(log::Cat::App, "the game's picture is {}x{}", o.screen.width, o.screen.height);
    if (!cl.record_input.empty() && !input.record(cl.record_input, o.screen.width, o.screen.height, error)) return fail(error, false);
    if (!cl.play_input.empty() && !input.play(cl.play_input, o.screen.width, o.screen.height, error)) return fail(error, false);
    if (!cl.state_log.empty()) { g_state_log.open(cl.state_log); if (!g_state_log) return fail("cannot write " + cl.state_log.string(), false); }
    if (!cl.sound_log.empty()) { g_sound_log.open(cl.sound_log); if (!g_sound_log) return fail("cannot write " + cl.sound_log.string(), false); }
    app::autopilot::set_game_dir(settings.game_dir);
    game::set_step_hook(before_step);
    game::set_picture_every(cl.picture_every);
    // The game chooses its key assignment by the controllers it finds at the start.
    if (std::ranges::any_of(script, [](const app::ScriptLine& l) { return l.command == "pad" || l.command == "auto"; })) input.pad_connect(0, "Script");
    if (cl.lockstep && !script.empty()) g_gate.close();
    if (!app::start_game(o, *host, renderer, error)) { game::restore_settings(); return fail("The game could not be started.\n" + error, !unattended); }

    // Scripts, recordings and measurements run beside the game; the main thread stays with the window.
    std::atomic<int> result{0};
    std::thread director([&] {
        const auto stop = [&](const std::string& why) { std::cerr << "FAIL: " << why << '\n'; log::error(log::Cat::App, "{}", why); result = 1; };
        bool leave = unattended, asked = false;
        if (!script.empty()) {
            const auto r = app::run_script(script, cl.output_dir.empty() ? "." : cl.output_dir, input, renderer, o.screen, cl.lockstep ? &g_gate : nullptr);
            if (!r.ok) stop("script " + r.error);
            leave = r.quit || !r.ok || cl.headless;
            // Asked while it is held, the game ends after this very step, so that equal runs also end equally.
            if (leave && !benchmark && cl.play_input.empty() && cl.dump_frame.empty()) asked = app::ask_game_to_end();
            g_gate.open();
        }
        if (!cl.play_input.empty()) {
            while (!input.playback_ended() && !guest::has_exited()) std::this_thread::sleep_for(std::chrono::milliseconds(5));
            if (!input.playback_ended()) stop("the game ended before the recording did");
        }
        const auto arrived = [] { return game::in_state("menu") || game::in_state("play"); };
        if (!cl.dump_frame.empty() && !result) {
            if (!app::wait_until(arrived, 120)) stop("the game did not reach the menu or a level");
            else if (!renderer->dump_frame(cl.dump_frame)) stop("the picture was not written");
        }
        if (benchmark && !result) {
            // After what is still loaded once the state is there: in the menu the title comes first.
            const char* place = cl.level.empty() ? "menu" : "play";
            const uint64_t settle = cl.level.empty() ? 400 : 60;
            uint64_t start = 0;
            if (script.empty() && !(app::wait_until([&] { start = game::step(); return game::in_state(place); }, 180) && app::wait_until([&] { return game::step() >= start + settle; }, 120)))
                stop(std::string("the game did not reach the ") + place + " state: " + game::describe_state());
            else {
                app::Benchmark b;
                b.level = cl.level;
                b.renderer = renderer->info().api == gpu::Api::Vulkan ? "vulkan" : "opengl";
                b.device = renderer->info().name;
                b.window = window; b.picture = o.screen;
                renderer->take_stats();
                const uint64_t steps = game::step();
                const double cpu = app::processor_seconds();
                const auto begin = std::chrono::steady_clock::now();
                const auto end = begin + std::chrono::seconds(cl.benchmark_seconds);
                while (!guest::has_exited() && std::chrono::steady_clock::now() < end) std::this_thread::sleep_for(std::chrono::milliseconds(5));
                b.frames = renderer->take_stats();
                b.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
                b.steps = game::step() - steps;
                b.processor_seconds = app::processor_seconds() - cpu;
                if (guest::has_exited()) stop("the game ended during the measurement");
                else if (!app::print_benchmark(b, cl.json)) result = 1;
            }
            leave = true;
        }
        // A headless run without anything to do goes on until it is told to stop.
        if (leave && (benchmark || !script.empty() || !cl.play_input.empty() || !cl.dump_frame.empty())) app::wait_for_end(asked || app::ask_game_to_end());
    });

    if (display) display->run([] { return !guest::has_exited(); });
    else while (!guest::has_exited()) {
        if (renderer && renderer->lost()) { std::cerr << "FAIL: the graphics device was lost\n"; result = 1; guest::request_exit(1); }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    director.join();

    uint32_t code = 0;
    guest::has_exited(&code);
    game::restore_settings();
    port::coverage_end();
    havok::report();
    bodies::report();
    bodies::report_bodies();
    bodies::report_ragdolls();
    bodies::report_step_compare();
    bodies::report_counts();
    port::direct_report();
    image::report_casts();
    if (port::report().different) result = 1;
    input.finish();
    const auto counters = d3d9::counters();
    log::info(log::Cat::App, "the game ended with code {} after {} steps and {} pictures", code, game::step(), counters.frames);
    if (guest::crashed()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50)); // the report is written after the exit flag
        fail("The game stopped because of an internal error. Your saved games are untouched.\n\nLog: " + log_file.string(), !unattended);
        result = 1;
    } else if (code != 0 && !result) {
        fail("The game stopped unexpectedly (code " + std::to_string(code) + ").\n\nLog: " + log_file.string(), !unattended);
        result = 1;
    }
    win32::shutdown();
    if (display) display->close(); else delete renderer;
    g_state_log.close();
    g_sound_log.close();
    std::cout.flush();
    // Threads of the game may still be blocked in host calls; leave without running destructors under them.
    _exit(result);
}
