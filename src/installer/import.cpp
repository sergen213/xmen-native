// Import, repair, moving and removal. Everything is written below a locked staging directory next to the destination and
// becomes visible through one rename (import, move) or one rename per file (repair).
#include "installer/internal.h"
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <random>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#include "core/atomic_file.h"
#include "core/log.h"
#include "version.h"

namespace xmn::installer {
namespace detail {
namespace {
constexpr std::string_view kStagingMark = ".xmen-native-staging", kFolder = "xmen";

// <state>/logs/import-<time>.log, mirrored into the application log.
class ImportLog {
public:
    ImportLog(const Paths& paths, std::string_view what) {
        const fs::path dir = paths.log_file().parent_path();
        std::error_code ec;
        fs::create_directories(dir, ec);
        out_.open(dir / std::format("{}-{:%Y%m%d-%H%M%S}.log", what, std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now())), std::ios::app);
        line(std::format("xmen-native {} {} {}", XMN_VERSION, what, iso_time()));
    }
    void line(std::string_view s) {
        const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - start_).count();
        out_ << std::format("[{:8.3f}] {}", t, s) << std::endl;
        log::debug(log::Cat::Installer, "{}", s);
    }
private:
    std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
    std::ofstream out_;
};

// The directory is flock()ed for as long as the import runs; the kernel drops the lock with the process, which is
// how remove_stale_staging() tells an interrupted import from a running one.
class Staging {
public:
    explicit Staging(const fs::path& root) {
        for (int attempt = 0; attempt < 5; ++attempt) {
            std::random_device random;
            dir_ = root / std::format("{}{:08x}{:08x}", kStagingPrefix, random(), random());
            if (::mkdir(dir_.c_str(), 0700) != 0) {
                if (errno == EEXIST) continue;
                throw Failure(errno == ENOSPC ? Error::NoSpace : Error::Io, std::format("\"{}\" is not writable: {}.", root.string(), std::strerror(errno)));
            }
            fd_ = ::open(dir_.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
            // Some network and FUSE filesystems have no locks; the import itself does not depend on it.
            // A concurrent cleanup may take the still empty directory for a stale one: it then holds the lock or
            // has already deleted the directory, and we try again under another name.
            const bool taken = fd_ >= 0 && ::flock(fd_, LOCK_EX | LOCK_NB) != 0 && errno == EWOULDBLOCK;
            std::error_code ec;
            if (!taken && std::ofstream(dir_ / kStagingMark) && fs::create_directory(content(), ec)) return;
            if (fd_ >= 0) ::close(fd_);
        }
        throw Failure(Error::Io, std::format("No temporary directory can be created in \"{}\".", root.string()));
    }
    ~Staging() {
        std::error_code ec;
        fs::remove_all(dir_, ec);
        if (ec) log::warn(log::Cat::Installer, "cannot remove {}: {}", dir_.string(), ec.message());
        if (fd_ >= 0) ::close(fd_);
    }
    Staging(const Staging&) = delete;
    Staging& operator=(const Staging&) = delete;
    fs::path content() const { return dir_ / "content"; }
    fs::path scratch(std::string_view name) const { return dir_ / name; }
    // Thousands of files are flushed at once, which is far quicker than one by one.
    void flush() const {
        if (fd_ >= 0 && ::syncfs(fd_) != 0) throw Failure(errno == ENOSPC || errno == EDQUOT ? Error::NoSpace : Error::Io, std::format("The files could not be written to the disk: {}.", std::strerror(errno)));
    }
private:
    fs::path dir_;
    int fd_ = -1;
};

bool remove_stale_below(const fs::path& root) {
    bool any = false;
    std::error_code ec;
    std::vector<fs::path> dirs;
    for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec))
        if (it->path().filename().native().starts_with(kStagingPrefix)) dirs.push_back(it->path());
    for (const auto& dir : dirs) {
        std::error_code ignored;
        const int fd = ::open(dir.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (fd < 0) continue;
        // Only what we marked, or an empty directory from a crash before the mark was written.
        const bool ours = fs::exists(dir / kStagingMark, ignored) || fs::is_empty(dir, ignored);
        if (ours && (::flock(fd, LOCK_EX | LOCK_NB) == 0 || errno != EWOULDBLOCK)) {
            // The mark goes last, so that an interrupted cleanup is still recognised as ours.
            std::vector<fs::path> parts;
            for (fs::directory_iterator it(dir, ignored), end; !ignored && it != end; it.increment(ignored))
                if (it->path().filename() != kStagingMark) parts.push_back(it->path());
            for (const auto& p : parts) fs::remove_all(p, ignored);
            fs::remove_all(dir, ignored);
            log::info(log::Cat::Installer, "removed interrupted import {}", dir.string());
            any = true;
        }
        ::close(fd);
    }
    return any;
}

void check_space(const fs::path& at, uint64_t need, const Context& context) {
    context.report(Stage::CheckSpace, 0);
    const uint64_t have = free_bytes(at);
    context.line(std::format("space: need {} bytes, have {} at {}", need, have, at.string()));
    if (have < need) throw Failure(Error::NoSpace, std::format("Not enough free space at \"{}\": {} MB needed, {} MB available.", at.string(), (need + 999'999) / 1'000'000, have / 1'000'000));
}

Medium look_at(const fs::path& path, const std::vector<fs::path>& discs, const Context& context) {
    context.report(Stage::Inspect, 0, path.filename().string());
    Medium m = open_medium(path, context, {}, discs);
    const MediaInfo& i = m.info;
    context.line(std::format("medium {} ({}, {} part(s), {} bytes): {}; lacks: {}", path.string(), to_string(i.kind), i.discs.size(), i.media_bytes, i.label, describe_missing(i.missing)));
    for (const auto& n : i.notes) context.line("note: " + n);
    return m;
}
// Only an archive with the game's files in it can be read without unpacking it first.
Medium ready(Medium seen, const std::vector<fs::path>& discs, const fs::path& scratch, const Context& context) {
    const bool packed = (seen.info.kind == MediaKind::Archive || seen.info.kind == MediaKind::InnoSetup) && seen.archive.empty();
    return packed ? open_medium(seen.info.path, context, scratch, discs) : std::move(seen);
}

// ---- results -------------------------------------------------------------------------------------------------
std::string summary(const Installation& i, const std::vector<FileEntry>& files, const std::vector<std::string>& notes) {
    std::string out = std::format("The game was imported into \"{}\".", i.game_dir.string());
    if (i.missing.empty()) out += " All parts of the game are there.";
    else out += std::format(" The game is NOT complete. Missing: {}.", describe_missing(i.missing));
    if (!i.version.supported) out += " This version of the program cannot be started.";
    const auto differs = std::ranges::count_if(files, [](const FileEntry& f) { const auto* k = known_file(f.path); return k && k->digest != f.digest; });
    if (differs) out += std::format("\n{} file(s) differ from the installation this program was tested with. That is normal for another edition.", differs);
    for (const auto& n : notes) out += "\n" + n;
    return out;
}

// The same names and sizes, and the same program as far as it is known.
bool holds_all_of(const Manifest& have, const std::vector<Item>& items, const std::string& exe_sha256) {
    if (!exe_sha256.empty() && have.version.exe_sha256 != exe_sha256) return false;
    std::map<std::string, uint64_t> sizes;
    for (const auto& f : have.files) sizes.emplace(ascii_lower(f.path), f.size);
    return !items.empty() && std::ranges::all_of(items, [&](const Item& i) { const auto it = sizes.find(ascii_lower(i.path)); return it != sizes.end() && it->second == i.size; });
}

// ---- putting an import in place --------------------------------------------------------------------------------
// Files the player added to the old directory move to the new one.
void carry_over(const fs::path& old, const fs::path& content, const std::vector<FileEntry>& files, const Context& context) {
    std::map<std::string, bool> known;
    for (const auto& f : files) known[ascii_lower(f.path)] = true;
    if (const auto manifest = load_manifest(old)) for (const auto& f : manifest->files) known[ascii_lower(f.path)] = true;
    for (const auto& [lower, f] : list_folder(old)) {
        context.check();
        if (known.contains(lower) || f.path == kManifestName) continue;
        const fs::path to = content / f.path;
        fs::create_directories(to.parent_path());
        if (::link((old / f.path).c_str(), to.c_str()) != 0) fs::copy_file(old / f.path, to);
        context.line(std::format("kept {}", f.path));
    }
}

void put_in_place(const fs::path& content, const fs::path& target, bool replace, const Staging& staging) {
    std::error_code ec;
    if (replace) {
        // The old directory ends up in the staging directory and is deleted with it.
        if (::renameat2(AT_FDCWD, content.c_str(), AT_FDCWD, target.c_str(), RENAME_EXCHANGE) == 0) return;
        const fs::path old = staging.scratch("old");
        if (::rename(target.c_str(), old.c_str()) == 0) {
            if (::rename(content.c_str(), target.c_str()) == 0) return;
            const int error = errno;
            ::rename(old.c_str(), target.c_str());
            errno = error;
        }
    } else if (::renameat2(AT_FDCWD, content.c_str(), AT_FDCWD, target.c_str(), RENAME_NOREPLACE) == 0
               || ((errno == EINVAL || errno == ENOSYS) && !fs::exists(target, ec) && ::rename(content.c_str(), target.c_str()) == 0)) return;
    throw Failure(Error::Io, std::format("\"{}\" cannot be created: {}.", target.string(), std::strerror(errno)));
}

fs::path free_name(const fs::path& root, std::string_view wanted) {
    std::error_code ec;
    fs::path out = root / wanted;
    for (int n = 2; fs::exists(fs::symlink_status(out, ec)); ++n) out = root / std::format("{}-{}", wanted, n); // not ours: leave it alone
    return out;
}

// The folder for imports, made if need be. `existing` is the part of it that was there before.
fs::path make_root(const Paths& paths, const fs::path& wanted, fs::path& existing) {
    std::error_code ec;
    fs::path root = fs::absolute(wanted, ec);
    if (!root.has_filename()) root = root.parent_path();
    existing = root;
    while (!fs::exists(existing, ec) && existing.has_relative_path()) existing = existing.parent_path();
    existing = fs::weakly_canonical(existing, ec);
    fs::create_directories(root, ec);
    if (ec || !fs::is_directory(root, ec)) throw Failure(Error::Io, std::format("\"{}\" cannot be created: {}.", root.string(), ec ? ec.message() : "it is not a directory"));
    root = fs::canonical(root);
    if (root != fs::weakly_canonical(paths.installs(), ec)) {
        // Before staging starts, so that an interrupted import there is found again.
        if (!valid_utf8(root.native())) throw Failure(Error::Io, "The destination name is not valid UTF-8.");
        Registry registry = load_registry(paths);
        if (!std::ranges::contains(registry.import_roots, root.string())) {
            registry.import_roots.push_back(root.string());
            if (!save_registry(paths, registry)) throw Failure(Error::Io, std::format("\"{}\" is not writable.", paths.data.string()));
        }
    }
    return root;
}
// Directories we created ourselves; rmdir() refuses those that are in use.
void unmake_root(const fs::path& root, const fs::path& existing) {
    for (fs::path p = root; p != existing && p.has_relative_path() && ::rmdir(p.c_str()) == 0;) p = p.parent_path();
}

// target: the import to replace; empty for a new one.
Result import_into(const Paths& paths, Medium seen, const std::vector<fs::path>& discs, const fs::path& root, fs::path target, const Context& context) {
    const Staging staging(root);
    std::vector<std::string> notes;
    Medium medium = ready(std::move(seen), discs, staging.scratch("medium"), context);
    auto files = write_items(medium, items_of(medium), staging.content(), notes, context);
    std::ranges::sort(files, {}, [](const FileEntry& f) { return ascii_lower(f.path); });
    context.line(std::format("wrote {} files", files.size()));

    context.report(Stage::Commit, 0);
    Manifest manifest{{}, iso_time(), XMN_VERSION, identify(staging.content()), std::string(to_string(medium.info.kind)), fs::absolute(medium.info.path).string(), medium.info.media_bytes, files};
    const bool replace = !target.empty();
    if (replace) carry_over(target, staging.content(), files, context);
    else target = free_name(root, kFolder);
    manifest.id = target.filename().string();
    if (!write_file_atomic(staging.content() / kManifestName, to_json(manifest))) throw Failure(Error::Io, "The import record could not be written.");
    context.check();
    staging.flush();
    context.check();
    put_in_place(staging.content(), target, replace, staging);
    sync_directory(root);
    context.line(std::format("finished: {} files in {}", files.size(), target.string()));
    auto installation = describe(paths, target);
    std::string text = summary(installation, files, notes);
    return {Error::None, std::move(text), std::move(installation)};
}

Result import_impl(const Paths& paths, const ImportRequest& request, const Context& context) {
    Medium medium = look_at(request.media, request.discs, context);
    const fs::path wanted = request.destination_root.empty() ? paths.installs() : request.destination_root;
    remove_stale_staging(paths);
    std::error_code ec;
    fs::path target;
    const auto items = items_of(medium);
    for (const auto& i : list_installations(paths)) {
        if (!i.managed || i.game_dir.parent_path() != fs::weakly_canonical(fs::absolute(wanted, ec), ec)) continue;
        const auto manifest = load_manifest(i.game_dir);
        if (!manifest || (!medium.info.exe_sha256.empty() && manifest->version.exe_sha256 != medium.info.exe_sha256)) continue;
        if (request.replace) { target = i.game_dir; break; }
        if (!holds_all_of(*manifest, items, medium.info.exe_sha256)) continue;
        const bool intact = validate(i.game_dir, false).ok;
        return {Error::AlreadyImported, std::format("This game is already imported in \"{}\"{}", i.game_dir.string(), intact ? "." : ", but files are missing or damaged. Repair it instead."), i};
    }
    check_space(wanted, medium.info.required_bytes, context);
    fs::path existing;
    const fs::path root = make_root(paths, wanted, existing);
    try {
        return import_into(paths, std::move(medium), request.discs, root, target, context);
    } catch (...) {
        unmake_root(root, existing);
        throw;
    }
}

// ---- changes to an installation --------------------------------------------------------------------------------
void replace_file(const fs::path& game_dir, const fs::path& staged, const std::string& rel) {
    std::error_code ec;
    fs::path target = game_dir / rel;
    if (const auto found = resolve_nocase(game_dir, rel, true)) target = *found; // keep the spelling on disk
    fs::create_directories(target.parent_path(), ec);
    const fs::path parent = fs::canonical(target.parent_path(), ec);
    const auto inside = ec ? fs::path("..") : parent.lexically_relative(fs::canonical(game_dir, ec));
    if (inside.empty() || *inside.begin() == "..") throw Failure(Error::Io, std::format("\"{}\" leads outside the installation.", rel));
    if (::rename(staged.c_str(), target.c_str()) != 0) throw Failure(Error::Io, std::format("\"{}\" could not be replaced: {}.", rel, std::strerror(errno)));
    sync_directory(parent);
}

Installation need_managed(const Paths& paths, const Installation& installation) {
    Installation current = describe(paths, installation.game_dir);
    if (!current.managed) throw Failure(Error::InvalidData, "This installation was not imported by this program and is never changed. Import the game from it to get a copy that can be changed.");
    return current;
}

Result repair_impl(const Paths& paths, const Installation& installation, const fs::path& path, const Context& context) {
    const Installation current = need_managed(paths, installation);
    const fs::path& dir = current.game_dir;
    remove_stale_staging(paths);
    const auto manifest = load_manifest(dir);
    if (!manifest) {
        context.line("no usable import record: importing again over this directory");
        Medium medium = look_at(path, {}, context);
        check_space(dir.parent_path(), medium.info.required_bytes, context);
        return import_into(paths, std::move(medium), {}, dir.parent_path(), dir, context);
    }
    const Validation found = validate(dir, true, context.progress, context.cancel);
    context.check();
    std::map<std::string, FileEntry> bad;
    for (const auto& i : found.issues) {
        context.line(std::format("bad: {} ({})", i.file, i.detail));
        const auto it = std::ranges::find(manifest->files, i.file, &FileEntry::path);
        if (it != manifest->files.end()) bad.emplace(ascii_lower(i.file), *it);
    }
    if (bad.empty()) return {Error::None, "All files are intact.", current};

    Medium seen = look_at(path, {}, context);
    uint64_t need = kHeadroom + seen.scratch_bytes;
    for (const auto& [name, f] : bad) need += f.size;
    check_space(dir.parent_path(), need, context);
    const Staging staging(dir.parent_path());
    std::vector<std::string> notes;
    Medium medium = ready(std::move(seen), {}, staging.scratch("medium"), context);
    auto items = items_of(medium);
    std::erase_if(items, [&](const Item& i) { return !bad.contains(ascii_lower(i.path)); });
    auto fresh = write_items(medium, std::move(items), staging.content(), notes, context);
    std::erase_if(fresh, [&](const FileEntry& f) { return bad.at(ascii_lower(f.path)).digest != f.digest; });

    context.report(Stage::Commit, 0);
    staging.flush();
    for (const auto& f : fresh) {
        context.check(); // each file is replaced atomically, so stopping here is safe
        replace_file(dir, staging.content() / f.path, bad.at(ascii_lower(f.path)).path);
        context.line(std::format("restored {}", f.path));
        bad.erase(ascii_lower(f.path));
    }
    if (!bad.empty()) {
        std::string names;
        size_t shown = 0;
        for (const auto& [name, f] : bad) if (++shown <= 5) names += (names.empty() ? "" : ", ") + f.path;
        if (bad.size() > 5) names += std::format(" and {} more", bad.size() - 5);
        return {Error::InvalidData, std::format("{} file(s) restored, but this medium does not have the original of: {}. Use the medium the game was imported from.", fresh.size(), names), describe(paths, dir)};
    }
    return {Error::None, std::format("{} file(s) restored.", fresh.size()), describe(paths, dir)};
}

Result move_impl(const Paths& paths, const Installation& installation, const fs::path& wanted, const Context& context) {
    const Installation current = need_managed(paths, installation);
    auto manifest = load_manifest(current.game_dir);
    if (!manifest) throw Failure(Error::InvalidData, "The import record of this installation is unreadable. Repair the installation first.");
    std::error_code ec;
    if (fs::weakly_canonical(fs::absolute(wanted, ec), ec) == current.game_dir.parent_path()) return {Error::None, "The game is already in this folder.", current};
    if (const auto inside = fs::weakly_canonical(fs::absolute(wanted, ec), ec).lexically_relative(current.game_dir); !inside.empty() && *inside.begin() != "..")
        throw Failure(Error::Io, "The game cannot be moved into its own folder.");
    remove_stale_staging(paths);
    const Listing files = list_folder(current.game_dir);
    uint64_t total = 0, done = 0;
    for (const auto& [lower, f] : files) total += f.size;
    check_space(wanted, total + kHeadroom, context);
    fs::path existing;
    const fs::path root = make_root(paths, wanted, existing);
    try {
        const Staging staging(root);
        std::map<std::string, std::string> digests;
        for (const auto& f : manifest->files) digests.emplace(ascii_lower(f.path), f.digest);
        for (const auto& [lower, f] : files) {
            if (f.path == kManifestName) continue;
            Hasher hasher;
            write_new_file(staging.content() / f.path, [&](const Sink& sink) {
                copy(*open_file(current.game_dir / f.path), [&](std::span<const uint8_t> d) {
                    hasher.add(d);
                    sink(d);
                    context.report(Stage::Extract, total ? double(done += d.size()) / double(total) : 1, f.path);
                }, context);
            });
            if (const auto it = digests.find(lower); it != digests.end() && it->second != hasher.hex()) throw Failure(Error::InvalidData, std::format("\"{}\" is damaged. Repair the installation before moving it.", f.path));
        }
        context.report(Stage::Commit, 0);
        const fs::path target = free_name(root, kFolder);
        manifest->id = target.filename().string();
        if (!write_file_atomic(staging.content() / kManifestName, to_json(*manifest))) throw Failure(Error::Io, "The import record could not be written.");
        staging.flush();
        context.check();
        put_in_place(staging.content(), target, false, staging);
        sync_directory(root);
        std::string text = std::format("The game was moved to \"{}\".", target.string());
        if (const Result old = remove_installation(paths, current); !old) text += " " + old.message;
        return {Error::None, std::move(text), describe(paths, target)};
    } catch (...) {
        unmake_root(root, existing);
        throw;
    }
}

template <class F> Result guarded(const Paths& paths, std::string_view what, const ProgressFn& progress, const std::atomic<bool>& cancel, const DiscFn& next_disc, F&& body) {
    Result r;
    try {
        ImportLog log(paths, what);
        try {
            r = body(Context{&cancel, progress, [&](std::string_view s) { log.line(s); }, next_disc});
        } catch (const Failure& f) {
            r = {f.code, f.message, {}};
        } catch (const std::exception& e) {
            r = {Error::Io, e.what(), {}};
        }
        log.line(std::format("{} {}: {}", what, r ? "succeeded" : "failed", r.message));
    } catch (const std::exception& e) {
        r = {Error::Io, e.what(), {}};
    }
    if (r && progress) progress({Stage::Done, 1, {}});
    return r;
}
} // namespace
} // namespace detail

Result import_media(const Paths& paths, const ImportRequest& request, const ProgressFn& progress, const std::atomic<bool>& cancel) {
    return detail::guarded(paths, "import", progress, cancel, request.next_disc, [&](const auto& context) { return detail::import_impl(paths, request, context); });
}

Result repair(const Paths& paths, const Installation& installation, const std::filesystem::path& media, const ProgressFn& progress, const std::atomic<bool>& cancel, const DiscFn& next_disc) {
    return detail::guarded(paths, "repair", progress, cancel, next_disc, [&](const auto& context) { return detail::repair_impl(paths, installation, media, context); });
}

Result move_installation(const Paths& paths, const Installation& installation, const std::filesystem::path& destination_root, const ProgressFn& progress, const std::atomic<bool>& cancel) {
    return detail::guarded(paths, "move", progress, cancel, {}, [&](const auto& context) { return detail::move_impl(paths, installation, destination_root, context); });
}

Result remove_installation(const Paths& paths, const Installation& installation) {
    namespace fs = std::filesystem;
    try {
        const fs::path& dir = installation.game_dir;
        auto registry = detail::load_registry(paths);
        if (std::erase(registry.directories, dir.string()) && !detail::save_registry(paths, registry)) return {Error::Io, std::format("\"{}\" is not writable.", paths.data.string()), {}};
        if (!detail::describe(paths, dir).managed) return {Error::None, "The installation was removed from the list. Its files were not touched.", {}};
        // Under the name of an interrupted import, a deletion that stops half-way is finished at the next start.
        const fs::path doomed = dir.parent_path() / std::format("{}removed-{}", detail::kStagingPrefix, dir.filename().string());
        std::error_code ec;
        fs::remove_all(doomed, ec);
        { const std::ofstream mark(dir / detail::kStagingMark); } // an empty file
        fs::rename(dir, doomed, ec);
        if (ec) return {Error::Io, std::format("\"{}\" could not be deleted: {}.", dir.string(), ec.message()), {}};
        fs::remove_all(doomed, ec);
        if (ec) return {Error::Io, std::format("\"{}\" could not be deleted completely: {}.", doomed.string(), ec.message()), {}};
        return {Error::None, "The imported game was deleted.", {}};
    } catch (const std::exception& e) {
        return {Error::Io, e.what(), {}};
    }
}

bool remove_stale_staging(const Paths& paths) {
    try {
        bool any = detail::remove_stale_below(paths.installs());
        const auto registry = detail::load_registry(paths);
        for (const auto& root : registry.import_roots) any = detail::remove_stale_below(root) || any;
        // Changing an import that was moved and registered again stages next to it.
        for (const std::filesystem::path dir : registry.directories)
            if (detail::load_manifest(dir)) any = detail::remove_stale_below(dir.parent_path()) || any;
        return any;
    } catch (const std::exception& e) {
        log::error(log::Cat::Installer, "cleaning up interrupted imports: {}", e.what());
        return false;
    }
}
} // namespace xmn::installer
