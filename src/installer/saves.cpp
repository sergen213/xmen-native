#include "installer/saves.h"
#include <algorithm>
#include <archive.h>
#include <archive_entry.h>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <iterator>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#include "core/atomic_file.h"
#include "installer/internal.h"
#include "installer/prefixes.h"

namespace fs = std::filesystem;
namespace xmn::saves {
using namespace installer::detail;
namespace {
// Data.Dat: 4 bytes that the program reads but does not check, 8 bytes not understood, then four places of 520 bytes, each
// starting with the name of the profile. The program itself only compares the size (0x47f650).
constexpr size_t kPlaces = 4, kPlace = 520, kFirst = 12, kName = 32, kDataSize = kFirst + kPlaces * kPlace;
constexpr uint64_t kMaxSave = 16u << 20;
constexpr std::string_view kData = "Data.Dat", kFolder = "Save";

std::string utc(fs::file_time_type t) {
    return std::format("{:%FT%TZ}", std::chrono::floor<std::chrono::seconds>(std::chrono::clock_cast<std::chrono::system_clock>(t)));
}
std::string stamp() { return std::format("{:%Y%m%d-%H%M%S}", std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now())); }

SaveSet look_in(const fs::path& folder) {
    SaveSet out;
    std::error_code ec;
    const auto data = resolve_nocase(folder, kData);
    if (!data || !fs::is_regular_file(*data, ec)) return out;
    out.folder = folder;
    out.changed = utc(fs::last_write_time(*data, ec));
    for (const auto& [lower, f] : list_folder(folder)) out.bytes += f.size;
    try {
        const auto content = read_all(*open_file(*data), kMaxSave);
        if (content.size() != kDataSize) {
            out.problem = std::format("{} has {} bytes instead of {}.", kData, content.size(), kDataSize);
            return out;
        }
        for (size_t i = 0; i < kPlaces; ++i) {
            const auto* at = reinterpret_cast<const char*>(content.data()) + kFirst + i * kPlace;
            std::string name = latin1_to_utf8({at, ::strnlen(at, kName)});
            while (name.ends_with(' ')) name.pop_back();
            if (!name.empty()) out.profiles.push_back(std::move(name));
        }
    } catch (const std::exception& e) {
        out.problem = e.what();
    }
    return out;
}

// The running game holds a lock on this file.
class Lock {
public:
    explicit Lock(const fs::path& documents) {
        std::error_code ec;
        fs::create_directories(documents, ec);
        fd_ = ::open((documents / ".lock").c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0644);
        if (fd_ < 0) throw Failure(installer::Error::Io, std::format("\"{}\" is not writable: {}.", documents.string(), std::strerror(errno)));
        if (::flock(fd_, LOCK_EX | LOCK_NB) != 0 && errno == EWOULDBLOCK) {
            ::close(fd_);
            throw Failure(installer::Error::Io, "The game is running. Close it first.");
        }
    }
    ~Lock() { ::close(fd_); }
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
private:
    int fd_ = -1;
};

struct Temporary {
    fs::path path;
    explicit Temporary(const fs::path& in) {
        std::error_code ec;
        fs::create_directories(in, ec);
        std::string name = (in / ".incoming-XXXXXX").string();
        if (!::mkdtemp(name.data())) throw Failure(installer::Error::Io, std::format("\"{}\" is not writable: {}.", in.string(), std::strerror(errno)));
        path = name;
    }
    ~Temporary() { std::error_code ec; fs::remove_all(path, ec); }
    Temporary(const Temporary&) = delete;
    Temporary& operator=(const Temporary&) = delete;
};

void copy_folder(const fs::path& from, const fs::path& to) {
    uint64_t total = 0;
    for (const auto& [lower, f] : list_folder(from)) {
        if ((total += f.size) > kMaxSave) throw Failure(installer::Error::InvalidData, "This folder holds far more than saved games.");
        write_new_file(to / f.path, [&](const Sink& sink) { copy(*open_file(from / f.path), sink, {}); });
        std::error_code ec;
        fs::last_write_time(to / f.path, fs::last_write_time(from / f.path, ec), ec);
    }
}
void sync_all(const fs::path& folder) {
    for (const auto& [lower, f] : list_folder(folder))
        if (const int fd = ::open((folder / f.path).c_str(), O_RDONLY | O_CLOEXEC); fd >= 0) { ::fsync(fd); ::close(fd); }
    sync_directory(folder);
}

fs::path back_up(const Paths& paths, const SaveSet& now) {
    const fs::path root = paths.data / "save-backups";
    const Temporary incoming(root);
    copy_folder(now.folder, incoming.path / kFolder);
    sync_all(incoming.path / kFolder);
    ::chmod(incoming.path.c_str(), 0755);
    const std::string name = stamp();
    fs::path to = root / name;
    for (int n = 2; ::renameat2(AT_FDCWD, incoming.path.c_str(), AT_FDCWD, to.c_str(), RENAME_NOREPLACE) != 0; ++n) {
        if (errno != EEXIST) throw Failure(installer::Error::Io, std::format("\"{}\" cannot be created: {}.", to.string(), std::strerror(errno)));
        to = root / std::format("{}-{}", name, n);
    }
    sync_directory(root);
    return to;
}

// Exchanges the whole folder, so that a crash leaves the old saves or the new ones.
Result put(const Paths& paths, const fs::path& documents, const fs::path& from, std::string_view done) {
    const Lock lock(documents);
    const Temporary incoming(documents);
    const fs::path fresh = incoming.path / kFolder;
    copy_folder(from, fresh);
    const SaveSet seen = look_in(fresh);
    if (seen.folder.empty()) throw Failure(installer::Error::NotFound, "There is no saved game (Data.Dat) here.");
    if (!seen.problem.empty()) throw Failure(installer::Error::InvalidData, "The saved game is damaged. " + seen.problem);
    sync_all(fresh);
    const SaveSet now = look(documents);
    if (!now.folder.empty()) back_up(paths, now);
    const fs::path target = now.folder.empty() || now.folder == documents ? documents / kFolder : now.folder;
    std::error_code ec;
    const bool there = fs::exists(target, ec);
    if (::renameat2(AT_FDCWD, fresh.c_str(), AT_FDCWD, target.c_str(), there ? RENAME_EXCHANGE : RENAME_NOREPLACE) != 0) {
        const fs::path old = incoming.path / "old";
        if ((there && ::rename(target.c_str(), old.c_str()) != 0) || ::rename(fresh.c_str(), target.c_str()) != 0) {
            const int error = errno;
            if (there) ::rename(old.c_str(), target.c_str());
            throw Failure(installer::Error::Io, std::format("\"{}\" cannot be replaced: {}.", target.string(), std::strerror(error)));
        }
    }
    sync_directory(documents);
    return {true, std::string(done) + (now.folder.empty() ? "" : " The saves that were there are in the backups now."), target};
}

template <class F> Result guarded(F&& body) {
    try {
        return body();
    } catch (const std::exception& e) {
        return {false, e.what(), {}};
    }
}
} // namespace

SaveSet look(const fs::path& folder) {
    if (auto s = look_in(folder); !s.folder.empty()) return s;
    if (const auto inner = resolve_nocase(folder, kFolder)) return look_in(*inner);
    return {};
}

std::vector<SaveSet> detect_external() {
    std::vector<SaveSet> out;
    for (const auto& prefix : installer::wine_prefixes()) {
        std::error_code ec, ignored;
        for (fs::directory_iterator user(prefix / "drive_c/users", ec), end; !ec && user != end; user.increment(ec))
            for (const char* documents : {"Documents", "My Documents"}) {
                SaveSet s = look(user->path() / documents / "Activision/X-Men The Official Game");
                // Both names often lead to the same folder.
                if (!s.folder.empty() && std::ranges::none_of(out, [&](const SaveSet& o) { return fs::equivalent(o.folder, s.folder, ignored); })) out.push_back(std::move(s));
            }
    }
    return out;
}

Result import_saves(const Paths& paths, const fs::path& documents, const fs::path& from) {
    return guarded([&]() -> Result {
        std::error_code ec;
        const fs::path source = fs::is_regular_file(from, ec) && ascii_lower(from.filename().string()) == ascii_lower(kData) ? fs::absolute(from).parent_path() : from;
        if (fs::is_directory(source, ec)) {
            for (const auto& [lower, f] : list_folder(source))
                if (ascii_lower(base_name(f.path)) == ascii_lower(kData)) return put(paths, documents, source / folder_of(f.path), "The saves were imported.");
            return {false, "There is no saved game (Data.Dat) in this folder.", {}};
        }
        if (!looks_like_archive(source)) return {false, "Choose a folder with saves, the file Data.Dat, or an archive of them.", {}};
        const auto members = list_archive(source, {});
        const auto data = std::ranges::find(members, ascii_lower(kData), [](const Member& m) { return ascii_lower(base_name(m.path)); });
        if (data == members.end()) return {false, "There is no saved game (Data.Dat) in this archive.", {}};
        const std::string folder = folder_of(data->path);
        std::vector<Target> targets;
        uint64_t total = 0;
        for (const auto& m : members)
            if (m.path.starts_with(folder)) { targets.push_back({m, m.path.substr(folder.size())}); total += m.size; }
        if (total > kMaxSave) return {false, "This archive holds far more than saved games.", {}};
        const Temporary unpacked(paths.cache);
        unpack_members(source, targets, unpacked.path, installer::Stage::Extract, {});
        return put(paths, documents, unpacked.path, "The saves were imported.");
    });
}

Result export_saves(const fs::path& documents, const fs::path& to) {
    return guarded([&]() -> Result {
        const SaveSet now = look(documents);
        if (now.folder.empty()) return {false, "There are no saves yet.", {}};
        std::string zip;
        const std::unique_ptr<::archive, decltype(&::archive_write_free)> a(::archive_write_new(), ::archive_write_free);
        ::archive_write_set_format_zip(a.get());
        const auto write = [](::archive*, void* to, const void* data, size_t n) -> la_ssize_t { static_cast<std::string*>(to)->append(static_cast<const char*>(data), n); return la_ssize_t(n); };
        const auto check = [&](int status) { if (status < ARCHIVE_WARN) throw Failure(installer::Error::Io, std::format("The archive could not be made: {}.", ::archive_error_string(a.get()))); };
        check(::archive_write_open2(a.get(), &zip, nullptr, write, nullptr, nullptr));
        for (const auto& [lower, f] : list_folder(now.folder)) {
            const auto content = read_all(*open_file(now.folder / f.path), kMaxSave);
            const std::unique_ptr<::archive_entry, decltype(&::archive_entry_free)> e(::archive_entry_new(), ::archive_entry_free);
            ::archive_entry_set_pathname_utf8(e.get(), (std::string(kFolder) + "/" + f.path).c_str());
            ::archive_entry_set_size(e.get(), int64_t(content.size()));
            ::archive_entry_set_filetype(e.get(), AE_IFREG);
            ::archive_entry_set_perm(e.get(), 0644);
            struct stat st{};
            if (::stat((now.folder / f.path).c_str(), &st) == 0) ::archive_entry_set_mtime(e.get(), st.st_mtime, 0);
            check(::archive_write_header(a.get(), e.get()));
            if (::archive_write_data(a.get(), content.data(), content.size()) < 0) check(ARCHIVE_FATAL);
        }
        check(::archive_write_close(a.get()));
        if (!write_file_atomic(to, zip)) return {false, std::format("\"{}\" cannot be written.", to.string()), {}};
        return {true, std::format("The saves were exported to \"{}\".", to.string()), to};
    });
}

Result make_backup(const Paths& paths, const fs::path& documents) {
    return guarded([&]() -> Result {
        const Lock lock(documents);
        const SaveSet now = look(documents);
        if (now.folder.empty()) return {false, "There are no saves yet.", {}};
        return {true, "The backup was made.", back_up(paths, now)};
    });
}

std::vector<SaveSet> list_backups(const Paths& paths) {
    std::vector<SaveSet> out;
    std::vector<fs::path> folders;
    std::error_code ec;
    for (fs::directory_iterator it(paths.data / "save-backups", ec), end; !ec && it != end; it.increment(ec))
        if (!it->path().filename().native().starts_with('.')) folders.push_back(it->path());
    std::ranges::sort(folders, std::greater{});
    for (const auto& f : folders)
        if (SaveSet s = look(f); !s.folder.empty()) out.push_back(std::move(s));
    return out;
}

Result restore_backup(const Paths& paths, const fs::path& documents, const fs::path& backup) {
    return guarded([&] { return put(paths, documents, look(backup).folder.empty() ? backup : look(backup).folder, "The backup was restored."); });
}

Result remove_backup(const Paths& paths, const fs::path& backup) {
    std::error_code ec;
    const fs::path root = fs::weakly_canonical(paths.data / "save-backups", ec);
    fs::path folder = fs::weakly_canonical(backup, ec);
    while (folder.has_relative_path() && folder.parent_path() != root) folder = folder.parent_path();
    if (!folder.has_relative_path()) return {false, "This is not a backup.", {}};
    fs::remove_all(folder, ec);
    return ec ? Result{false, std::format("\"{}\" could not be deleted: {}.", folder.string(), ec.message()), {}} : Result{true, "The backup was deleted.", {}};
}

fs::path registry_file(const Paths& paths) { return paths.config / "registry.reg"; }

Result import_registry(const Paths& paths, const fs::path& from) {
    return guarded([&]() -> Result {
        const auto raw = read_all(*open_file(from), 256u << 20);
        std::string text;
        if (raw.size() >= 2 && raw[0] == 0xff && raw[1] == 0xfe) // regedit writes UTF-16; our keys and values are plain text
            for (size_t i = 2; i + 1 < raw.size(); i += 2) text += raw[i + 1] == 0 && raw[i] < 0x80 ? char(raw[i]) : '?';
        else text.assign(raw.begin(), raw.end());

        std::string out = "Windows Registry Editor Version 5.00\n";
        size_t values = 0;
        bool ours = false;
        for (size_t at = 0; at < text.size();) {
            size_t end = std::min(text.find('\n', at), text.size());
            std::string line = text.substr(at, end - at);
            at = end + 1;
            if (line.ends_with('\r')) line.pop_back();
            if (line.starts_with('[')) {
                // Wine: [Software\\Activision\\Game] 1166000000    regedit: [HKEY_CURRENT_USER\Software\Activision\Game]
                std::string key = line.substr(1, line.rfind(']') - 1);
                for (size_t i; (i = key.find("\\\\")) != key.npos;) key.erase(i, 1);
                if (constexpr std::string_view kRoot = "HKEY_CURRENT_USER\\"; key.starts_with(kRoot)) key.erase(0, kRoot.size());
                ours = ascii_lower(key).starts_with("software\\activision\\x-men");
                if (ours) out += "\n[HKEY_CURRENT_USER\\" + key + "]\n";
            } else if (ours && (line.starts_with('"') || line.starts_with('@'))) {
                while (line.ends_with('\\') && at < text.size()) { // long binary values
                    end = std::min(text.find('\n', at), text.size());
                    std::string more = text.substr(at, end - at);
                    at = end + 1;
                    if (more.ends_with('\r')) more.pop_back();
                    line.pop_back();
                    line += more.substr(std::min(more.find_first_not_of(' '), more.size()));
                }
                out += line + "\n";
                ++values;
            }
        }
        if (values == 0) return {false, "There are no settings of X-Men: The Official Game in this file.", {}};
        const fs::path to = registry_file(paths);
        if (!write_file_atomic(to, out)) return {false, std::format("\"{}\" cannot be written.", to.string()), {}};
        return {true, std::format("{} settings of the original were imported.", values), to};
    });
}
} // namespace xmn::saves
