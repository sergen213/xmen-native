#include "core/config.h"
#include "core/atomic_file.h"
#include "core/log.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <type_traits>

namespace fs = std::filesystem;
namespace xmn {
namespace {
std::string_view trim(std::string_view s) {
    const auto a = s.find_first_not_of(" \t\r\n");
    return a == s.npos ? std::string_view{} : s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

template <class E> struct Names;
template <> struct Names<Backend> { static constexpr std::string_view v[] = {"auto", "vulkan", "opengl"}; };
template <> struct Names<WindowMode> { static constexpr std::string_view v[] = {"windowed", "borderless", "exclusive"}; };
template <> struct Names<Aspect> { static constexpr std::string_view v[] = {"window", "original", "widescreen"}; };
template <> struct Names<Preset> { static constexpr std::string_view v[] = {"classic", "classic_plus", "low", "medium", "high", "ultra", "cinematic", "custom"}; };
template <> struct Names<PostAa> { static constexpr std::string_view v[] = {"off", "fxaa", "smaa", "taa"}; };
template <> struct Names<TextureFilter> { static constexpr std::string_view v[] = {"original", "trilinear"}; };
template <> struct Names<Shadows> { static constexpr std::string_view v[] = {"original", "medium", "high", "ultra", "rt"}; };
template <> struct Names<AmbientOcclusion> { static constexpr std::string_view v[] = {"off", "ssao", "gtao", "rt"}; };
template <> struct Names<Reflections> { static constexpr std::string_view v[] = {"off", "ssr", "rt"}; };
template <> struct Names<GlobalIllumination> { static constexpr std::string_view v[] = {"off", "ssgi", "rt"}; };
template <> struct Names<Volumetrics> { static constexpr std::string_view v[] = {"off", "low", "high"}; };
template <> struct Names<ToneMap> { static constexpr std::string_view v[] = {"off", "aces", "agx"}; };
template <> struct Names<Glyphs> { static constexpr std::string_view v[] = {"auto", "xbox", "playstation", "deck"}; };
template <> struct Names<Subtitles> { static constexpr std::string_view v[] = {"game", "on", "off"}; };
template <> struct Names<Channels> { static constexpr std::string_view v[] = {"auto", "stereo", "5.1", "7.1"}; };

struct Reader {
    const IniFile& ini;
    template <class T> void operator()(std::string_view key, T& out, double lo = 0, double hi = 0) const {
        const std::string text = ini.get(key, "\x01");
        if (text == "\x01") return;
        if constexpr (std::is_same_v<T, std::string>) out = text;
        else if constexpr (std::is_same_v<T, fs::path>) out = fs::path(text);
        else if constexpr (std::is_same_v<T, bool>) {
            if (text == "true" || text == "1" || text == "yes") out = true;
            else if (text == "false" || text == "0" || text == "no") out = false;
            else log::warn(log::Cat::App, "config: ignoring {}={}", key, text);
        }
        else if constexpr (std::is_enum_v<T>) {
            for (size_t i = 0; i < std::size(Names<T>::v); ++i)
                if (text == Names<T>::v[i]) { out = T(i); return; }
            log::warn(log::Cat::App, "config: ignoring {}={}", key, text);
        } else {
            T value{};
            const auto [p, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
            if (ec != std::errc{} || p != text.data() + text.size() || !std::isfinite(double(value))) { log::warn(log::Cat::App, "config: ignoring {}={}", key, text); return; }
            out = hi > lo ? std::clamp(value, T(lo), T(hi)) : value;
        }
    }
};
struct Writer {
    IniFile& ini;
    template <class T> void operator()(std::string_view key, const T& v, double = 0, double = 0) const {
        if constexpr (std::is_same_v<T, std::string>) ini.set(key, v);
        else if constexpr (std::is_same_v<T, fs::path>) ini.set(key, v.string());
        else if constexpr (std::is_same_v<T, bool>) ini.set(key, v ? "true" : "false");
        else if constexpr (std::is_enum_v<T>) ini.set(key, std::string(Names<T>::v[int(v)]));
        else ini.set(key, std::format("{}", v));
    }
};
template <class S, class V> void visit(S& s, V&& f) {
    f("game.directory", s.game_dir); f("game.saves", s.save_dir); f("game.mods", s.mods_enabled); f("game.skip_intro", s.skip_intro); f("game.localized_films", s.localized_films);
    f("display.renderer", s.renderer); f("display.window_mode", s.window_mode);
    f("display.width", s.width, 0, 16384); f("display.height", s.height, 0, 16384); f("display.display", s.display, 0, 64);
    f("display.vsync", s.vsync); f("display.fps_limit", s.fps_limit, 0, 1000); f("display.background_fps", s.background_fps, 1, 1000);
    f("display.hidpi", s.hidpi); f("display.hdr", s.hdr); f("display.paper_white", s.paper_white, 80, 500);
    f("display.render_width", s.render_width, 0, 16384); f("display.render_height", s.render_height, 0, 16384);
    f("display.aspect", s.aspect); f("display.hud_scale", s.hud_scale, 0.5, 2);

    auto& g = s.custom;
    f("graphics.preset", s.preset);
    f("graphics.msaa", g.msaa, 0, 8); f("graphics.post_aa", g.post_aa); f("graphics.anisotropy", g.anisotropy, 0, 16);
    f("graphics.texture_filter", g.texture_filter); f("graphics.shadows", g.shadows); f("graphics.contact_shadows", g.contact_shadows);
    f("graphics.ambient_occlusion", g.ambient_occlusion); f("graphics.reflections", g.reflections);
    f("graphics.global_illumination", g.global_illumination); f("graphics.volumetrics", g.volumetrics); f("graphics.bloom", g.bloom, 0, 100);
    f("graphics.tone_map", g.tone_map); f("graphics.exposure", g.exposure, -4, 4); f("graphics.auto_exposure", g.auto_exposure);
    f("graphics.soft_particles", g.soft_particles); f("graphics.improved_ice", g.improved_ice); f("graphics.sharpening", g.sharpening, 0, 100);
    f("graphics.frame_interpolation", g.frame_interpolation); f("graphics.draw_distance", g.draw_distance, 1, 4);

    f("camera.fov_wolverine", s.fov.wolverine, 0.5, 1.6); f("camera.fov_nightcrawler", s.fov.nightcrawler, 0.5, 1.6);
    f("camera.fov_iceman", s.fov.iceman, 0.5, 1.6); f("camera.fov_cinematic", s.fov.cinematic, 0.5, 1.6);
    f("camera.distance", s.camera_distance, 0.5, 2); f("camera.shake", s.screen_shake, 0, 100);
    f("accessibility.reduced_flashing", s.reduced_flashing); f("accessibility.subtitles", s.subtitles);

    for (size_t i = 0; i < kActionCount; ++i) {
        auto& b = s.bindings[i];
        const std::string name(kActions[i].name);
        f("keys." + name, b.key); f("keys." + name + "_2", b.key2);
        f("gamepad." + name, b.pad); f("gamepad." + name + "_2", b.pad2);
    }
    f("input.mouse_look", s.mouse_look); f("input.mouse_sensitivity", s.mouse_sensitivity, 0.1, 10);
    f("input.stick_sensitivity", s.stick_sensitivity, 0.1, 10);
    f("input.left_dead_zone", s.left_dead_zone, 0, 90); f("input.right_dead_zone", s.right_dead_zone, 0, 90);
    f("input.trigger_dead_zone", s.trigger_dead_zone, 0, 90);
    f("input.invert_x", s.invert_x); f("input.invert_y", s.invert_y); f("input.vibration", s.vibration, 0, 100); f("input.glyphs", s.glyphs);

    f("audio.device", s.audio_device); f("audio.master", s.master_volume, 0, 100); f("audio.music", s.music_volume, 0, 100);
    f("audio.effects", s.effects_volume, 0, 100); f("audio.voice", s.voice_volume, 0, 100);
    f("audio.channels", s.channels); f("audio.hrtf", s.hrtf);

    f("launcher.skip", s.skip_launcher); f("launcher.language", s.launcher_language); f("launcher.theme", s.launcher_theme);
    f("debug.log_level", s.log_level); f("debug.overlay", s.overlay);
}

constexpr Graphics kPresets[] = {
    {}, // Classic
    // Classic Plus: the same picture without jagged edges, shimmer and judder.
    {.msaa = 4, .anisotropy = 16, .texture_filter = TextureFilter::Trilinear, .frame_interpolation = true},
    // Low
    {.post_aa = PostAa::Fxaa, .anisotropy = 4, .texture_filter = TextureFilter::Trilinear, .shadows = Shadows::Medium,
     .soft_particles = true, .frame_interpolation = true},
    // Medium
    {.post_aa = PostAa::Smaa, .anisotropy = 8, .texture_filter = TextureFilter::Trilinear, .shadows = Shadows::Medium,
     .ambient_occlusion = AmbientOcclusion::Ssao, .bloom = 15, .tone_map = ToneMap::Aces, .soft_particles = true, .improved_ice = true,
     .frame_interpolation = true, .draw_distance = 1.5},
    // High
    {.msaa = 2, .post_aa = PostAa::Smaa, .anisotropy = 16, .texture_filter = TextureFilter::Trilinear, .shadows = Shadows::High, .contact_shadows = true,
     .ambient_occlusion = AmbientOcclusion::Gtao, .reflections = Reflections::ScreenSpace, .volumetrics = Volumetrics::Low, .bloom = 20,
     .tone_map = ToneMap::Aces, .auto_exposure = true, .soft_particles = true, .improved_ice = true, .sharpening = 15,
     .frame_interpolation = true, .draw_distance = 2},
    // Ultra: the most that works without ray tracing.
    {.msaa = 4, .post_aa = PostAa::Taa, .anisotropy = 16, .texture_filter = TextureFilter::Trilinear, .shadows = Shadows::Ultra, .contact_shadows = true,
     .ambient_occlusion = AmbientOcclusion::Gtao, .reflections = Reflections::ScreenSpace, .global_illumination = GlobalIllumination::ScreenSpace,
     .volumetrics = Volumetrics::High, .bloom = 20, .tone_map = ToneMap::Agx, .auto_exposure = true, .soft_particles = true, .improved_ice = true,
     .sharpening = 20, .frame_interpolation = true, .draw_distance = 3},
    // Cinematic: ray tracing where the graphics card has it.
    {.msaa = 4, .post_aa = PostAa::Taa, .anisotropy = 16, .texture_filter = TextureFilter::Trilinear, .shadows = Shadows::RayTraced, .contact_shadows = true,
     .ambient_occlusion = AmbientOcclusion::RayTraced, .reflections = Reflections::RayTraced, .global_illumination = GlobalIllumination::RayTraced,
     .volumetrics = Volumetrics::High, .bloom = 25, .tone_map = ToneMap::Agx, .auto_exposure = true, .soft_particles = true, .improved_ice = true,
     .sharpening = 20, .frame_interpolation = true, .draw_distance = 4},
    {}, // Custom has no values of its own
};
static_assert(std::size(kPresets) == std::size(Names<Preset>::v));

// The next lower of the values a graphics card can do, so 6 samples become 4.
int step_down(int value, int highest) {
    int out = 0;
    for (int step = 2; step <= highest && step <= value; step *= 2) out = step;
    return out;
}
} // namespace

// Keys: the table at 0x831450 of the executable. Gamepad: its Xbox 360 table at 0x832ae0; there the button of claws is also
// that of special, so special has none of its own.
constexpr std::array<ActionInfo, kActionCount> kActions{{
    {"move_forward", "W", "lefty-", "dpup"}, {"move_backward", "S", "lefty+", "dpdown"},
    {"move_left", "A", "leftx-", "dpleft"}, {"move_right", "D", "leftx+", "dpright"},
    {"jump", "Space", "a", ""}, {"quick_attack", "J", "x", ""}, {"heavy_attack", "L", "y", ""}, {"area_attack", "K", "b", ""},
    {"block", "Left Shift", "rightshoulder", ""}, {"fury", ";", "leftshoulder", ""},
    {"claws", "U", "righttrigger", ""}, {"special", "I", "", ""}, {"teammate", "O", "lefttrigger", ""},
    {"camera_up", "Up", "righty-", ""}, {"camera_down", "Down", "righty+", ""},
    {"camera_left", "Left", "rightx-", ""}, {"camera_right", "Right", "rightx+", ""}, {"center_camera", "H", "rightstick", ""},
    {"start", "Return", "start", ""}, {"pause", "Escape", "back", ""},
}};

const Graphics& graphics_of(Preset p) { return kPresets[size_t(p)]; }
std::string_view name_of(Preset p) { return Names<Preset>::v[size_t(p)]; }

Bindings default_bindings() {
    Bindings out;
    for (size_t i = 0; i < kActionCount; ++i)
        out[i] = {std::string(kActions[i].game_key), {}, std::string(kActions[i].pad), std::string(kActions[i].pad2)};
    return out;
}

bool IniFile::load(const fs::path& p) {
    std::ifstream in(p);
    if (!in) return false;
    std::string line, section;
    while (std::getline(in, line)) {
        const auto t = trim(line);
        if (t.empty() || t[0] == '#' || t[0] == ';') continue;
        if (t.front() == '[' && t.back() == ']') { section = trim(t.substr(1, t.size() - 2)); continue; }
        const auto eq = t.find('=');
        if (eq == t.npos || eq == 0) { log::warn(log::Cat::App, "config: dropping damaged line '{}'", t); continue; }
        values_[section + "." + std::string(trim(t.substr(0, eq)))] = trim(t.substr(eq + 1));
    }
    return true;
}
bool IniFile::save(const fs::path& p) const {
    std::string out, section = "\x01";
    for (const auto& [key, value] : values_) {
        const auto dot = key.find('.');
        if (key.substr(0, dot) != section) { section = key.substr(0, dot); out += '[' + section + "]\n"; }
        out += key.substr(dot + 1) + " = " + value + '\n';
    }
    return write_file_atomic(p, out);
}
std::string IniFile::get(std::string_view key, std::string_view fallback) const {
    const auto it = values_.find(key);
    return it == values_.end() ? std::string(fallback) : it->second;
}

Settings Settings::load(const fs::path& p) {
    IniFile ini;
    ini.load(p);
    Settings s;
    visit(s, Reader{ini});
    s.custom.msaa = step_down(s.custom.msaa, 8);
    s.custom.anisotropy = step_down(s.custom.anisotropy, 16);
    return s;
}
bool Settings::save(const fs::path& p) const {
    IniFile ini;
    ini.load(p);
    visit(*this, Writer{ini});
    return ini.save(p);
}
} // namespace xmn
