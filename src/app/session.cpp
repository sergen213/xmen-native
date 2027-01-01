#include "app/session.h"
#include "app/own_start.h"
#include "app/start_image.h"
#include "bodies/body_compare.h"
#include "bodies/own.h"
#include "bodies/own_bindings.h"
#include "bodies/ragdoll_compare.h"
#include "core/log.h"
#include "game/game.h"
#include "game/settings_bridge.h"
#include "effects/bindings.h"
#include "sidecar/bindings.h"
#include "sounds/bindings.h"
#include "films/bindings.h"
#include "havok/bindings.h"
#include "havok/containers.h"
#include "havok/own_bindings.h"
#include "havok/ragdoll.h"
#include "heroes/bindings.h"
#include "movement/bindings.h"
#include "lua/bindings.h"
#include "menus/bindings.h"
#include "installer/mods.h"
#include "port/coverage.h"
#include "port/direct.h"
#include "port/order.h"
#include "port/sound_calls.h"
#include "runtime/guest.h"
#include "win32/input.h"
#include "win32/sound.h"
#include "world/bindings.h"
#include "zge/bindings.h"
#include "zge/memory.h"
#include <atomic>
#include <chrono>
#include <thread>

namespace fs = std::filesystem;
namespace xmn::app {
namespace {
std::atomic<bool> g_loaded{false};                    // the executable is mapped, so its variables can be read
}

InputMode input_mode() {
    if (!g_loaded.load(std::memory_order_acquire)) return InputMode::Menu;
    const auto flag = [](guest::addr a) { return __atomic_load_n(guest::ptr<uint8_t>(a), __ATOMIC_RELAXED) != 0; };
    if (flag(0x8e02ac)) return InputMode::Text;       // set while a name is typed
    return flag(0x8e02d6) ? InputMode::Menu : InputMode::Play;
}

int character() { return g_loaded.load(std::memory_order_acquire) ? int(__atomic_load_n(guest::ptr<uint32_t>(0x8bda00), __ATOMIC_RELAXED)) : -1; }

win32::Options win32_options(const SessionOptions& o) {
    win32::Options w;
    w.game_dir = o.settings.game_dir;
    w.mod_dirs = mods::overlays(o.paths, o.settings);
    w.overlay_dir = o.paths.data / "written";
    w.documents_dir = o.save_dir;
    w.registry_file = o.paths.config / "registry.reg";
    w.screen_width = o.screen.width; w.screen_height = o.screen.height;
    w.refresh_rate = o.refresh_rate;
    w.master_volume = o.settings.master_volume; w.music_volume = o.settings.music_volume;
    w.effects_volume = o.settings.effects_volume; w.voice_volume = o.settings.voice_volume;
    w.audio_device = o.settings.audio_device;
    return w;
}

bool start_game(const SessionOptions& o, win32::Host& host, d3d9::FrameSink* sink, std::string& error) {
    if (!guest::init_memory()) { error = "The memory below 4 GiB that the game needs is not available."; return false; }
    const win32::Options w = win32_options(o);
    std::error_code ec;
    for (const fs::path& folder : {w.overlay_dir, w.documents_dir, w.registry_file.parent_path()}) {
        fs::create_directories(folder, ec);
        if (ec) { error = "Cannot create " + folder.string() + ": " + ec.message(); return false; }
    }
    for (const auto& m : w.mod_dirs) log::info(log::Cat::App, "mod folder {}", m.string());
    if (o.silent || o.lockstep) win32::set_sound_offline();
    port::direct_begin(port::mode_from_environment());     // before the Windows functions: some have shortcuts inside the segment
    win32::install(w, host);
    if (!o.silent && !o.lockstep) {
        const int channels = o.settings.channels == Channels::Stereo ? 2 : o.settings.channels == Channels::Surround51 ? 6 : o.settings.channels == Channels::Surround71 ? 8 : 0;
        win32::set_sound_device(o.settings.audio_device, channels);
        win32::sound_mixer().set_headphones(o.settings.hrtf);
    }
    const Graphics& g = o.settings.graphics();
    win32::input::configure(o.settings.preset == Preset::Classic ? win32::input::kClassic : win32::input::Options{});
    d3d9::register_d3d9();
    d3d9::set_sink(sink);
    d3d9::set_options({.multisample = g.msaa, .max_anisotropy = g.anisotropy, .trilinear = g.texture_filter == TextureFilter::Trilinear});
    game::write_settings(o.settings, o.screen.width, o.screen.height);

    const auto load = [&](const char* name, bool dll) -> std::optional<guest::Module> {
        const auto file = resolve_nocase(o.settings.game_dir, name);
        if (!file) { error = std::string(name) + " was not found in " + o.settings.game_dir.string(); return std::nullopt; }
        return guest::load_module(*file, dll, error);
    };
    std::vector<std::span<const port::Binding>> all;
    for (const auto& tables : {lua::bindings(), zge::bindings(), sidecar::bindings(), sounds::bindings(), movement::bindings(), world::bindings(), heroes::bindings(), effects::bindings(), menus::bindings(), films::bindings()})
        all.insert(all.end(), tables.begin(), tables.end());
    all.push_back(havok::own_bindings());             // the physics' functions that the class tables name
    const ImageSource source = image_source();
    std::optional<guest::Module> program;
    if (source == ImageSource::Own) program = make_own_image(o.settings.game_dir, all, error);
    else if (load("msvcr71.dll", true)) program = load("Xmen.exe", false);
    if (!program) return false;
    if (source == ImageSource::Compare) compare_own_image(o.settings.game_dir, all);   // before anything runs or is changed
    if (!game::install(o.settings, {.arguments = o.engine_arguments, .program_code = source != ImageSource::Own}, error)) return false;
    if (port::mode_from_environment() == port::Mode::Check) port::compare_sound_calls([] {
        const auto t = win32::sound_tables();
        return port::SoundTables{t[0], t[1], t[2], t[3]};
    });
    for (const auto table : all) port::install(table, port::mode_from_environment());
    havok::install();
    bodies::install();                                     // beside Havok while it steps
    bodies::install_bodies();
    bodies::install_own();                                 // XMN_PHYSICS=own
    bodies::install_step_compare();                        // XMN_STEP_COMPARE: our step beside Havok's
    if (bodies::comparing()) havok::watch_properties(&bodies::watch_property);
    bodies::install_ragdolls();
    if (bodies::comparing_ragdolls()) havok::watch_frames(&bodies::ragdolls::watch_frame);
    zge::hook_heap_fill();
    guest::hook_stack_fill();
    port::coverage_begin();
    port::order_begin();
    if (!o.engine_arguments.empty()) log::info(log::Cat::App, "engine options: {}", o.engine_arguments);
    if (o.lockstep) win32::set_manual_clock(true);
    game::set_lockstep(o.lockstep);
    // Without pictures in between there is nothing to repeat: the renderer makes its own.
    game::set_draw_steps_once(g.frame_interpolation);
    g_loaded.store(true, std::memory_order_release);
    guest::Module start = *program;
    if (own_start_wanted() || source == ImageSource::Own) start.entry = own_start(all);    // the original's entry point is not run at all
    return guest::start_main(start, 0x100000, error);
}

bool ask_game_to_end() {
    if (!win32::window_ready()) return false;
    win32::post_close();
    return true;
}
void wait_for_end(bool asked, int seconds) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(asked ? seconds : 0);
    while (!guest::has_exited() && std::chrono::steady_clock::now() < end) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    if (guest::has_exited()) return;
    log::warn(log::Cat::App, "the game did not end by itself and is stopped");
    guest::request_exit(0);
}
} // namespace xmn::app
