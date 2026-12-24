#pragma once
// Boundary between the guest's Windows API (guest threads) and the application (main thread).
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace xmn::win32 {
// Implemented by the application. Called on guest threads; implementations return quickly unless noted.
class Host {
public:
    virtual ~Host() = default;
    virtual void set_cursor(uint32_t cursor) = 0;             // 0 = hidden, 0x7f00 arrow, 0x7f02 hourglass
    virtual void warp_mouse(int x, int y) = 0;                // game coordinates
    virtual int message_box(std::string_view text, std::string_view caption, uint32_t flags) = 0; // blocks; UTF-8; returns IDOK, IDYES...
};

struct Options {
    std::filesystem::path game_dir;                 // read-only original data
    std::vector<std::filesystem::path> mod_dirs;    // folders that shadow game_dir, highest priority first
    std::filesystem::path overlay_dir;              // whatever the game writes into its own folder; shadows everything
    std::filesystem::path documents_dir;            // "Documents\Activision\X-Men The Official Game": saved games
    std::filesystem::path registry_file;
    int screen_width = 1280, screen_height = 720;   // size of the guest's screen and window
    int refresh_rate = 60;
    std::vector<std::pair<int, int>> modes;         // display modes offered to the game; empty: a standard list plus the screen size
    int master_volume = 100, music_volume = 100, effects_volume = 100, voice_volume = 100;
    std::string audio_device;
};

void install(const Options&, Host&);   // registers every export; call before loading the executable
void shutdown();                       // stops audio and flushes the registry

// ---- registry (registry.cpp) -----------------------------------------------------------------------------
// Keys such as "HKCU\\Software\\Activision\\X-Men The Official Game". Usable as soon as the file is loaded.
bool load_registry(const std::filesystem::path&);
void set_registry_dword(std::string_view key, std::string_view name, uint32_t value);
void set_registry_text(std::string_view key, std::string_view name, std::string_view value);
std::string registry_text(std::string_view key, std::string_view name, std::string_view fallback = {}); // numbers as decimal text
void flush_registry();

// ---- clock (kernel32.cpp) ----------------------------------------------------------------------------------
// The guest's time. With a manual clock it only advances by advance_clock(), which makes runs repeatable.
int64_t clock_ns();
void set_manual_clock(bool);
void advance_clock(int64_t ns);
void set_clock_speed(double);          // 1 = real time

// ---- input from the application, in game coordinates; safe from any thread ------------------------------------
enum class Button { Left, Right, Middle };
void post_mouse_move(int x, int y);
void post_mouse_button(Button, bool down, int x, int y);
void post_mouse_wheel(int delta, int x, int y);              // 120 per notch
void post_key(uint32_t vk, uint32_t scancode, bool extended, bool down, bool repeat);
void post_text(std::string_view utf8);
void post_control_char(uint32_t c);                          // Ctrl+letter, 1..26
void post_focus(bool focused);
void post_close();
bool window_ready();
bool key_down(uint32_t vk);
void set_screen_size(int width, int height);                 // the next mode the guest sees

// Text conversion between the game's code page 1252 and UTF-8.
std::string to_utf8(std::string_view cp1252);
std::string to_cp1252(std::string_view utf8);                // unmappable characters are dropped

// Guest path ("assets\\x.zal", "C:\\X-Men\\...") to a host path; empty when outside the guest's drives.
std::filesystem::path host_path(std::string_view guest_path, bool for_write);
} // namespace xmn::win32
