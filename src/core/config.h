#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>

namespace xmn {
// Flat "section.key" -> value store in INI form. Unknown keys survive a load/save round trip, a damaged
// line is dropped with a warning, and save() replaces the file atomically. Both the launcher and the game
// use the typed Settings below; add new options there, never as ad-hoc string keys.
class IniFile {
public:
    bool load(const std::filesystem::path&);
    bool save(const std::filesystem::path&) const;
    std::string get(std::string_view key, std::string_view fallback = {}) const;
    void set(std::string_view key, std::string value) { values_[std::string(key)] = std::move(value); }
private:
    std::map<std::string, std::string, std::less<>> values_;
};

enum class Backend { Auto, Vulkan, OpenGL };
enum class WindowMode { Windowed, Borderless, Exclusive };
enum class Aspect {
    Window,      // the camera takes the shape of the window, whatever it is; nothing is stretched
    Original,    // 4:3 with bars
    Widescreen   // 16:9 with bars where the window has another shape
};

// ---- picture -----------------------------------------------------------------------------------------------
enum class Preset { Classic, ClassicPlus, Low, Medium, High, Ultra, Cinematic, Custom };
enum class PostAa { Off, Fxaa, Smaa, Taa };
enum class TextureFilter { Original, Trilinear };        // Original = what the game asks for in each draw
enum class Shadows { Original, Medium, High, Ultra, RayTraced };
enum class AmbientOcclusion { Off, Ssao, Gtao, RayTraced };
enum class Reflections { Off, ScreenSpace, RayTraced };
enum class GlobalIllumination { Off, ScreenSpace, RayTraced };
enum class Volumetrics { Off, Low, High };
enum class ToneMap { Off, Aces, Agx };

// Everything a preset decides. The defaults are Classic: the game's draws, unchanged.
// A ray traced choice needs Vulkan with ray query; the renderer falls back to the choice before it and says so.
struct Graphics {
    int msaa = 0;                                 // samples: 0, 2, 4 or 8
    PostAa post_aa = PostAa::Off;
    int anisotropy = 0;                           // 0, 2, 4, 8 or 16
    TextureFilter texture_filter = TextureFilter::Original;
    Shadows shadows = Shadows::Original;
    bool contact_shadows = false;
    AmbientOcclusion ambient_occlusion = AmbientOcclusion::Off;
    Reflections reflections = Reflections::Off;
    GlobalIllumination global_illumination = GlobalIllumination::Off;
    Volumetrics volumetrics = Volumetrics::Off;
    int bloom = 0;                                // percent, in addition to the game's own glow
    ToneMap tone_map = ToneMap::Off;
    double exposure = 0;                          // stops, -4 to 4; used when tone_map is on
    bool auto_exposure = false;                   // likewise
    bool soft_particles = false;
    bool improved_ice = false;
    int sharpening = 0;                           // percent
    bool frame_interpolation = false;             // draws pictures between two steps of the game
    double draw_distance = 1.0;                   // times the original, 1 to 4
    bool operator==(const Graphics&) const = default;
};
const Graphics& graphics_of(Preset);              // the one table of presets; Custom gives Classic
std::string_view name_of(Preset);                 // as in the settings file: "classic", "classic_plus", ...

// ---- controls ----------------------------------------------------------------------------------------------
// One entry per action of the game's default keyboard layout. The three characters use the same button differently:
// Block, for example, is Iceman's target lock and Nightcrawler's quick teleport, and Special is healing, shadow or turning round.
enum class Action : uint8_t {
    MoveForward, MoveBackward, MoveLeft, MoveRight, Jump, QuickAttack, HeavyAttack, AreaAttack, Block, Fury, Claws, Special, Teammate,
    CameraUp, CameraDown, CameraLeft, CameraRight, CenterCamera, Start, Pause, Count
};
struct ActionInfo {
    std::string_view name;                        // in the settings file
    std::string_view game_key;                    // what the game itself listens to, and the default binding
    std::string_view pad, pad2;                   // default gamepad controls
};
inline constexpr size_t kActionCount = size_t(Action::Count);
extern const std::array<ActionInfo, kActionCount> kActions;
// Keys are SDL scancode names ("W", "Left Shift", ";") or "Mouse 1" to "Mouse 5", "Wheel Up", "Wheel Down".
// Gamepad controls are SDL's mapping names ("a", "leftshoulder", "dpup", "lefttrigger"), sticks with a direction ("lefty-").
// Empty = not bound.
struct Binding { std::string key, key2, pad, pad2; bool operator==(const Binding&) const = default; };
using Bindings = std::array<Binding, kActionCount>;
Bindings default_bindings();

enum class Glyphs { Auto, Xbox, PlayStation, Deck };
enum class Subtitles { Game /* as set in the game's options */, On, Off };
enum class Channels { Auto, Stereo, Surround51, Surround71 };

struct Settings {
    std::filesystem::path game_dir;               // imported or user-selected installation
    std::filesystem::path save_dir;               // the game's "Activision/X-Men The Official Game" folder, so it holds Save/Data.Dat; empty = Paths::saves()

    Backend renderer = Backend::Auto;
    WindowMode window_mode = WindowMode::Borderless;
    int width = 0, height = 0;                    // size of the window, or display mode when exclusive; 0 = pick from the desktop
    int display = 0;                              // index as SDL lists them
    bool vsync = true;
    int fps_limit = 0;                            // 0 = uncapped (vsync still applies)
    int background_fps = 30;
    bool hidpi = true;                            // use every pixel of a scaled desktop
    bool hdr = false;                             // HDR output, when display and driver offer it
    double paper_white = 200;                     // with HDR: brightness of white in the interface and the original picture, cd/m2
    int render_width = 0, render_height = 0;      // size of the game's picture; 0 = that of the window
    Aspect aspect = Aspect::Window;
    double hud_scale = 1.0;                       // 0.5 to 2

    Preset preset = Preset::Classic;
    Graphics custom;                              // used while preset == Custom, kept otherwise
    const Graphics& graphics() const { return preset == Preset::Custom ? custom : graphics_of(preset); }
    Graphics& customize() { if (preset != Preset::Custom) { custom = graphics(); preset = Preset::Custom; } return custom; }

    // Factors on the angle each camera asks for; 1 = original.
    struct Fov { double wolverine = 1.0, nightcrawler = 1.0, iceman = 1.0, cinematic = 1.0; } fov;
    double camera_distance = 1.0;                 // factor for the cameras that follow a character
    int screen_shake = 100;                       // percent
    bool reduced_flashing = false;
    Subtitles subtitles = Subtitles::Game;

    Bindings bindings = default_bindings();
    bool mouse_look = true;                       // move the camera with the mouse, as the original does (0x61ed50)
    double mouse_sensitivity = 1.0, stick_sensitivity = 1.0;
    int left_dead_zone = 20, right_dead_zone = 20, trigger_dead_zone = 10; // percent of the full way
    bool invert_x = false, invert_y = false;      // camera, on top of the game's own option
    int vibration = 100;                          // percent
    Glyphs glyphs = Glyphs::Auto;

    std::string audio_device;                     // empty = system default
    int master_volume = 100, music_volume = 100, effects_volume = 100, voice_volume = 100; // on top of the game's own options
    Channels channels = Channels::Auto;
    bool hrtf = false;                            // 3D sound for headphones

    bool mods_enabled = true;                     // false = safe mode: the original files only

    bool skip_intro = false;
    bool localized_films = false;                 // their voices in the language of the game, which the original never does
    bool skip_launcher = false;
    std::string launcher_language;                // "en", "de", "tr"; empty = desktop locale
    std::string launcher_theme;                   // "light", "dark"; empty = follow the desktop
    std::string log_level = "info";
    bool overlay = false;

    static Settings load(const std::filesystem::path&);
    bool save(const std::filesystem::path&) const; // keeps unknown keys already in the file
};
} // namespace xmn
