// Finding the game inside the Windows environments of other launchers. Read-only, and only at places they record or use.
#include "installer/prefixes.h"
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <functional>
#include "core/log.h"
#include "installer/internal.h"

namespace xmn::installer {
namespace detail {
namespace {
std::optional<fs::path> home_folder() {
    const char* const h = std::getenv("HOME");
    return h && h[0] == '/' ? std::optional<fs::path>(h) : std::nullopt;
}
struct Places {
    fs::path home = home_folder().value_or("/nonexistent"), config, data, flatpak = home / ".var/app";
    Places() {
        const auto xdg = [&](const char* name, const char* fallback) { const char* v = std::getenv(name); return v && v[0] == '/' ? fs::path(v) : home / fallback; };
        config = xdg("XDG_CONFIG_HOME", ".config");
        data = xdg("XDG_DATA_HOME", ".local/share");
    }
    // Proton keeps one prefix per game in every library folder. The list of those is a text file of quoted words.
    std::vector<fs::path> steam_libraries() const {
        std::vector<fs::path> out;
        for (const fs::path& root : {data / "Steam", home / ".steam/steam", flatpak / "com.valvesoftware.Steam/data/Steam"}) {
            out.push_back(root);
            std::ifstream in(root / "steamapps/libraryfolders.vdf");
            for (std::string line; std::getline(in, line);) {
                const size_t key = line.find("\"path\"");
                const size_t a = key == line.npos ? line.npos : line.find('"', key + 6), b = line.rfind('"');
                if (a != line.npos && b > a) out.emplace_back(line.substr(a + 1, b - a - 1));
            }
        }
        return out;
    }
};

struct LutrisGame { fs::path exe, prefix; };
// One YAML file per game; only the "exe:" and "prefix:" lines matter, so no YAML parser. Relative paths are below the prefix.
std::vector<LutrisGame> lutris_games(const Places& p) {
    std::vector<LutrisGame> out;
    for (const fs::path& games : {p.data / "lutris/games", p.config / "lutris/games", p.flatpak / "net.lutris.Lutris/data/lutris/games", p.flatpak / "net.lutris.Lutris/config/lutris/games"}) {
        std::error_code ec;
        for (fs::directory_iterator it(games, ec), end; !ec && it != end; it.increment(ec)) {
            if (it->path().extension() != ".yml") continue;
            std::ifstream in(it->path());
            std::string line, exe, prefix;
            const auto value = [&](std::string_view key) -> std::string {
                const size_t a = line.find_first_not_of(' ');
                if (a == line.npos || line.compare(a, key.size(), key) != 0) return {};
                std::string v = line.substr(a + key.size());
                v.erase(0, std::min(v.find_first_not_of(' '), v.size()));
                while (!v.empty() && (v.back() == ' ' || v.back() == '\r')) v.pop_back();
                if (v.size() >= 2 && (v[0] == '"' || v[0] == '\'') && v.back() == v[0]) v = v.substr(1, v.size() - 2);
                return v;
            };
            while (std::getline(in, line)) {
                if (auto v = value("exe:"); !v.empty()) exe = v;
                if (auto v = value("prefix:"); !v.empty()) prefix = v;
            }
            fs::path path = exe;
            if (path.is_relative()) path = fs::path(prefix) / path;
            out.push_back({path, prefix});
        }
    }
    return out;
}

void each_folder(const fs::path& dir, const std::function<void(const fs::path&)>& body) {
    std::error_code ec, ignored;
    size_t entries = 0;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end && entries < 2000; it.increment(ec), ++entries)
        if (it->is_directory(ignored) && !it->is_symlink(ignored)) body(it->path());
}
} // namespace
} // namespace detail

std::vector<std::filesystem::path> wine_prefixes() {
    namespace fs = std::filesystem;
    using namespace detail;
    std::vector<fs::path> out;
    const auto add = [&](const fs::path& prefix) {
        std::error_code ec;
        if (!prefix.is_absolute() || !fs::is_directory(prefix / "drive_c", ec)) return;
        const fs::path real = fs::canonical(prefix, ec);
        if (!ec && !std::ranges::contains(out, real)) out.push_back(real);
    };
    const Places p;
    if (const char* prefix = std::getenv("WINEPREFIX"); prefix && prefix[0] == '/') add(prefix);
    add(p.home / ".wine");
    for (const auto& l : p.steam_libraries()) each_folder(l / "steamapps/compatdata", [&](const fs::path& d) { add(d / "pfx"); });
    for (const auto& g : lutris_games(p)) add(g.prefix);
    for (const fs::path& d : {p.data / "wineprefixes", p.data / "bottles/bottles", p.flatpak / "com.usebottles.bottles/data/bottles/bottles", p.home / "Games", p.home / "Games/Heroic/Prefixes", p.home / "Games/Heroic/Prefixes/default"}) each_folder(d, add);
    return out;
}

std::vector<Installation> detect_external() {
    using namespace detail;
    std::vector<Installation> out;
    try {
        std::vector<fs::path> found;
        const auto try_folder = [&](const fs::path& dir) {
            std::error_code ec;
            if (!dir.is_absolute() || !is_game_folder(dir)) return;
            const fs::path real = fs::canonical(dir, ec);
            if (!ec && !std::ranges::contains(found, real)) found.push_back(real);
        };
        const std::function<void(const fs::path&, int)> below = [&](const fs::path& dir, int depth) {
            each_folder(dir, [&](const fs::path& d) { try_folder(d); if (depth > 1) below(d, depth - 1); });
        };
        const Places p;
        for (const auto& g : lutris_games(p))
            if (ascii_lower(g.exe.filename().native()) == ascii_lower(kExeName)) try_folder(g.exe.parent_path());
        // The setup offers a folder of the publisher or the game below the program files.
        for (const auto& prefix : wine_prefixes()) {
            for (const char* programs : {"Program Files", "Program Files (x86)", "Games", "GOG Games"}) below(prefix / "drive_c" / programs, 2);
            below(prefix / "drive_c", 1);
        }
        for (const auto& l : p.steam_libraries()) below(l / "steamapps/common", 1);
        below(p.home / "Games", 1);
        const Paths paths = Paths::from_environment();
        for (const auto& dir : found) out.push_back(describe(paths, dir));
    } catch (const std::exception& e) {
        log::error(log::Cat::Installer, "detecting installations: {}", e.what());
    }
    return out;
}
} // namespace xmn::installer
