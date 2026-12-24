#include "game/settings_bridge.h"
#include "core/log.h"
#include "runtime/guest.h"
#include "win32/host.h"
#include <charconv>
#include <optional>
#include <string>

namespace xmn::game {
namespace {
constexpr const char* kOwnKey = "HKCU\\Software\\xmen-native\\Player values";
constexpr int kProfiles = 4;
struct Managed { const char* name; uint32_t missing; };  // missing: what the game assumes without the value
constexpr Managed kWidth{"width", 800}, kHeight{"height", 600}, kAntiAliasing{"useAntiAliasing", 0};

std::string profile_key(int n) { return std::string(kRegistryKey) + "\\Profile" + std::to_string(n); }
std::optional<uint32_t> read(const std::string& key, const std::string& name) {
    const std::string text = win32::registry_text(key, name);
    uint32_t v = 0;
    const auto [p, ec] = std::from_chars(text.data(), text.data() + text.size(), v);
    return ec == std::errc{} && p == text.data() + text.size() ? std::optional(v) : std::nullopt;
}
std::string own_name(int profile, const char* name, const char* what) { return std::to_string(profile) + " " + name + " " + what; }

void write(const Managed& m, uint32_t value) {
    for (int n = 0; n < kProfiles; ++n) {
        const std::string key = profile_key(n);
        win32::set_registry_dword(kOwnKey, own_name(n, m.name, "original"), read(key, m.name).value_or(m.missing));
        win32::set_registry_dword(kOwnKey, own_name(n, m.name, "ours"), value);
        win32::set_registry_dword(key, m.name, value);
    }
}
void restore(const Managed& m) {
    for (int n = 0; n < kProfiles; ++n) {
        const auto original = read(kOwnKey, own_name(n, m.name, "original")), ours = read(kOwnKey, own_name(n, m.name, "ours"));
        const std::string key = profile_key(n);
        if (original && ours && read(key, m.name) == ours) win32::set_registry_dword(key, m.name, *original);
        if (ours) { win32::set_registry_text(kOwnKey, own_name(n, m.name, "ours"), ""); win32::set_registry_text(kOwnKey, own_name(n, m.name, "original"), ""); }
    }
}
} // namespace

void restore_settings() {
    for (const Managed& m : {kWidth, kHeight, kAntiAliasing}) restore(m);
    win32::flush_registry();
}
void write_settings(const Settings& s, int width, int height) {
    restore_settings();
    write(kWidth, uint32_t(width));
    write(kHeight, uint32_t(height));
    // The Direct3D front end sets the samples itself; the game's own choice counts only while we have none.
    if (s.graphics().msaa > 0) write(kAntiAliasing, 0);
    win32::flush_registry();
}

bool change_resolution(int width, int height) {
    if (!win32::window_ready()) return false;
    for (int n = 0; n < kProfiles; ++n)
        for (const auto& [m, value] : {std::pair(kWidth, width), std::pair(kHeight, height)}) {
            win32::set_registry_dword(kOwnKey, own_name(n, m.name, "ours"), uint32_t(value));
            win32::set_registry_dword(profile_key(n), m.name, uint32_t(value));
        }
    win32::set_screen_size(width, height);
    // What the options menu does (end of 0x614620): remember the old size, set the new one, and raise two flags.
    // The main loop 0x449ab0 then resets the device, and the views take the new size.
    const auto store = [](guest::addr a, uint32_t v) { __atomic_store_n(guest::ptr<uint32_t>(a), v, __ATOMIC_SEQ_CST); };
    store(0x8e02bc, guest::ref<uint32_t>(0x838578));
    store(0x8e02c0, guest::ref<uint32_t>(0x83857c));
    store(0x838578, uint32_t(width));
    store(0x83857c, uint32_t(height));
    __atomic_store_n(guest::ptr<uint8_t>(0x8e0305), uint8_t(1), __ATOMIC_SEQ_CST);
    __atomic_store_n(guest::ptr<uint8_t>(0x8e0304), uint8_t(1), __ATOMIC_SEQ_CST);
    log::info(log::Cat::Renderer, "the game's picture changes to {}x{}", width, height);
    return true;
}
} // namespace xmn::game
