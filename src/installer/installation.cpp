// Installations that already exist: listing, identification, validation, registration.
#include "installer/internal.h"
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <set>
#include <unistd.h>
#include "core/log.h"

namespace xmn::installer {
namespace detail {
Installation describe(const Paths& paths, const fs::path& game_dir) {
    std::error_code ec;
    Installation out;
    out.game_dir = fs::weakly_canonical(game_dir, ec);
    if (ec || out.game_dir.empty()) out.game_dir = fs::absolute(game_dir, ec);
    if (!out.game_dir.has_filename()) out.game_dir = out.game_dir.parent_path();
    const bool in_installs = out.game_dir.parent_path() == fs::weakly_canonical(paths.installs(), ec);
    const auto manifest = load_manifest(out.game_dir);
    out.id = in_installs ? out.game_dir.filename().string() : "ext-" + sha256_text(out.game_dir.native()).substr(0, 12);
    out.managed = manifest.has_value() || in_installs;
    out.version = identify(out.game_dir);
    if (manifest) {
        out.imported_at = manifest->imported_at;
        out.media = manifest->source_path;
    }
    const Listing files = list_folder(out.game_dir);
    for (const auto& [lower, f] : files) out.bytes += f.size;
    out.missing = missing_resources([&](const std::string& lower) { return files.contains(lower); });
    return out;
}

bool is_game_folder(const fs::path& dir) { return resolve_nocase(dir, kExeName) && resolve_nocase(dir, kMarker); }
} // namespace detail

using namespace detail;

Validation validate(const fs::path& game_dir, bool full_hash, const ProgressFn& progress, const std::atomic<bool>* cancel) {
    using Kind = ValidationIssue::Kind;
    Validation out;
    try {
        std::error_code ec;
        if (!fs::is_directory(game_dir, ec)) {
            out.issues.push_back({game_dir.string(), Kind::Missing, "the directory does not exist"});
            return out;
        }
        out.version = identify(game_dir);
        const auto manifest = load_manifest(game_dir);
        const Listing here = list_folder(game_dir);
        std::vector<FileEntry> files;
        if (manifest) files = manifest->files;
        else // Without a record: the known files. Only with a known program do their contents say anything.
            for (const auto& f : catalogue().files)
                if (here.contains(ascii_lower(f.path)) || is_required(resource_of(f.path)))
                    files.push_back({std::string(f.path), f.size, out.version.program == Program::Modified ? std::string(f.digest) : std::string()});
        if (!manifest && fs::exists(game_dir / kManifestName, ec)) out.issues.push_back({std::string(kManifestName), Kind::Damaged, "the import record is unreadable"});

        uint64_t total = 0, done = 0;
        for (const auto& f : files) total += f.size;
        for (const auto& f : files) {
            if (cancel && *cancel) break;
            const auto issue = [&](Kind kind, std::string detail) { out.issues.push_back({f.path, kind, std::move(detail), is_required(resource_of(f.path))}); };
            const auto report = [&](uint64_t bytes) { if (progress) progress({Stage::Verify, total ? std::min(1.0, double(bytes) / double(total)) : 1, f.path}); };
            ++out.checked_files;
            const uint64_t base = done;
            done += f.size;
            if (!full_hash) report(done);
            const auto it = here.find(ascii_lower(f.path));
            if (it == here.end()) { issue(Kind::Missing, "missing"); continue; }
            const fs::path path = game_dir / it->second.path;
            if (it->second.size != f.size && (manifest || !f.digest.empty())) { issue(Kind::WrongSize, std::format("{} bytes instead of {}", it->second.size, f.size)); continue; }
            if (!full_hash || f.digest.empty()) {
                if (::access(path.c_str(), R_OK) != 0) { issue(Kind::Unreadable, std::strerror(errno)); continue; }
                // identify() has hashed the program anyway. Without this a changed one looks like another version.
                if (!f.digest.empty() && f.path == kExeName && out.version.exe_sha256 != f.digest) issue(Kind::Damaged, "the content differs from the record");
                continue;
            }
            uint64_t read = 0;
            const auto hash = hash_file(path, cancel, [&](uint64_t n) { report(base + (read += n)); });
            out.checked_bytes += read;
            if (!hash) {
                if (errno != ECANCELED) issue(Kind::Unreadable, std::strerror(errno));
            } else if (hash->digest != f.digest) issue(Kind::Damaged, manifest ? "the content differs from the record" : "the content differs from the known installation");
        }
        out.missing = missing_resources([&](const std::string& lower) { return here.contains(lower); });
        std::set<std::string> listed;
        for (const auto& f : files) listed.insert(ascii_lower(f.path));
        for (const auto& [lower, f] : here)
            if (!listed.contains(lower) && !known_file(lower) && f.path != kManifestName) out.additional.push_back(f.path);
        out.ok = out.issues.empty() && !(cancel && *cancel);
        out.complete = out.ok && std::ranges::none_of(out.missing, &MissingResource::required);
    } catch (const std::exception& e) {
        out.ok = out.complete = false;
        out.issues.push_back({game_dir.string(), Kind::Unreadable, e.what()});
    }
    return out;
}

GameVersion identify(const fs::path& game_dir) {
    GameVersion v{"unknown", std::format("No {} found", kExeName), "directory", {}, false, Program::Unknown};
    try {
        const auto manifest = load_manifest(game_dir);
        if (manifest) v.source = manifest->source_kind;
        const auto exe = resolve_nocase(game_dir, kExeName);
        std::error_code ec;
        if (!exe || !fs::is_regular_file(*exe, ec)) return v;
        const auto content = read_all(*open_file(*exe), kMaxProgram);
        Hasher h;
        h.add(content);
        const std::string source = v.source;
        v = version_of_program(h.hex(), content);
        v.source = source;
        if (v.supported && !resolve_nocase(game_dir, kRuntimeName)) {
            v.supported = false;
            v.label += std::format(", {} is missing", kRuntimeName);
        }
    } catch (const std::exception& e) {
        log::error(log::Cat::Installer, "identify {}: {}", game_dir.string(), e.what());
        v.label = "Unreadable";
    }
    return v;
}

std::vector<Installation> list_installations(const Paths& paths) {
    std::vector<Installation> out;
    try {
        const auto add = [&](const fs::path& dir) {
            auto i = describe(paths, dir);
            if (!std::ranges::contains(out, i.game_dir, &Installation::game_dir)) out.push_back(std::move(i));
        };
        const Registry registry = load_registry(paths);
        std::vector<fs::path> roots{paths.installs()};
        roots.insert(roots.end(), registry.import_roots.begin(), registry.import_roots.end());
        for (const auto& root : roots) {
            std::error_code ec;
            std::vector<fs::path> dirs;
            for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
                std::error_code ignored;
                const fs::path& dir = it->path();
                if (!it->is_directory(ignored) || dir.filename().native().starts_with(kStagingPrefix)) continue;
                // Below our own directory a game without a manifest is still ours (and repairable).
                if (fs::exists(dir / kManifestName, ignored) ? root == roots.front() || load_manifest(dir) : root == roots.front() && resolve_nocase(dir, kExeName)) dirs.push_back(dir);
            }
            std::ranges::sort(dirs);
            for (const auto& d : dirs) add(d);
        }
        for (const auto& d : registry.directories)
            if (resolve_nocase(d, kExeName)) add(d);
    } catch (const std::exception& e) {
        log::error(log::Cat::Installer, "listing installations: {}", e.what());
    }
    return out;
}

Result register_directory(const Paths& paths, const fs::path& game_dir) {
    try {
        std::error_code ec;
        const fs::path dir = fs::canonical(game_dir, ec);
        if (ec || !fs::is_directory(dir, ec)) return {Error::NotFound, std::format("\"{}\" is not a directory.", game_dir.string()), {}};
        if (!is_game_folder(dir)) return {Error::NotTheGame, std::format("\"{}\" does not contain an installed game: {} and {} are expected there.", dir.string(), kExeName, "assets/Tuning.xml"), {}};
        if (!valid_utf8(dir.native())) return {Error::Io, "The name of the directory is not valid UTF-8.", {}};
        Installation i = describe(paths, dir);
        Registry registry = load_registry(paths);
        const bool listed = std::ranges::contains(list_installations(paths), dir, &Installation::game_dir);
        if (!listed) {
            registry.directories.push_back(dir.string());
            if (!save_registry(paths, registry)) return {Error::Io, std::format("\"{}\" is not writable.", paths.data.string()), {}};
        }
        return {Error::None, std::format("\"{}\" is used in place; nothing in it is changed.", dir.string()), std::move(i)};
    } catch (const std::exception& e) {
        return {Error::Io, e.what(), {}};
    }
}
} // namespace xmn::installer
