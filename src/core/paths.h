#pragma once
#include <filesystem>
#include <optional>
#include <string_view>

namespace xmn {
// XDG locations; environment overrides win, then the documented fallbacks.
struct Paths {
    std::filesystem::path data;   // $XDG_DATA_HOME/xmen-native   (imported game, saves)
    std::filesystem::path config; // $XDG_CONFIG_HOME/xmen-native
    std::filesystem::path cache;  // $XDG_CACHE_HOME/xmen-native
    std::filesystem::path state;  // $XDG_STATE_HOME/xmen-native  (logs, diagnostics)

    // Portable: a folder "xmen-native-data" next to the AppImage or the program holds all four and wins over everything.
    static Paths from_environment();
    static Paths below(const std::filesystem::path& folder); // data, config, cache and state in one folder
    std::filesystem::path saves() const { return data / "saves"; }
    std::filesystem::path installs() const { return data / "installations"; }
    std::filesystem::path config_file() const { return config / "config.ini"; }
    std::filesystem::path log_file() const { return state / "logs" / "xmen-native.log"; }
};

// Resolves a Windows-style relative path below root ignoring ASCII case, one component at a time.
// Accepts '\\' and '/'. Rejects "..", absolute paths and drive letters. Returns the real path if every
// component exists; with allow_missing_leaf the last component may be missing and is returned as spelled.
std::optional<std::filesystem::path> resolve_nocase(const std::filesystem::path& root, std::string_view windows_path, bool allow_missing_leaf = false);
} // namespace xmn
