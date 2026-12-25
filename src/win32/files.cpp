// The guest's drives. C:\X-Men is a merged view: mods and the overlay shadow the read-only installation, and every write goes
// to the overlay. C:\Documents\... holds the saved games.
#include "win32/internal.h"
#include "core/paths.h"
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <deque>
#include <fcntl.h>
#include <fnmatch.h>
#include <map>
#include <mutex>
#include <shared_mutex>
#include <strings.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#include <unordered_map>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
namespace xmn::win32 {
namespace {
uint32_t win_error(int e) {
    switch (e) {
    case ENOENT: return 2; case ENOTDIR: return 3; case EACCES: case EPERM: case EROFS: return 5; case EEXIST: return 80; case ENOSPC: return 112; default: return 31;
    }
}
uint32_t fail(uint32_t e) { set_last_error(e); return 0; }
std::string lower(std::string_view s) { std::string r(s); for (char& c : r) if (c >= 'A' && c <= 'Z') c = char(c + 32); return r; }

// ---- the merged game folder ----------------------------------------------------------------------------------
// The installation is indexed once: the game opens thousands of files, and a case-insensitive search costs a directory
// scan per path component.
struct Node { fs::path path; bool directory = false; std::vector<std::string> children; /* names as spelled, UTF-8 */ };
std::shared_mutex g_tree_mutex;
std::unordered_map<std::string, Node> g_tree;             // key: lower case, backslashes, relative to C:\X-Men; "" is the root

void add_node(const std::string& rel, const fs::path& path, bool directory) { // exclusive lock held
    const std::string key = lower(rel);
    auto [it, fresh] = g_tree.try_emplace(key);
    it->second.path = path;
    it->second.directory = directory;
    if (!fresh || key.empty()) return;
    const auto cut = rel.rfind('\\');
    const std::string parent = cut == rel.npos ? "" : rel.substr(0, cut);
    g_tree[lower(parent)].children.push_back(cut == rel.npos ? rel : rel.substr(cut + 1));
}
void add_layer(const fs::path& root) { // later layers win
    std::error_code ec;
    if (root.empty() || !fs::is_directory(root, ec)) return;
    const size_t skip = root.native().size() + (root.native().ends_with('/') ? 0 : 1);
    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        std::string rel = it->path().native().substr(skip);
        std::ranges::replace(rel, '/', '\\');
        const bool directory = it->is_directory(ec);
        if (directory && g_tree.contains(lower(rel))) continue;
        add_node(rel, it->path(), directory);
    }
}
void build_tree() {
    std::unique_lock l(g_tree_mutex);
    g_tree.clear();
    g_tree[""] = {g_options.game_dir, true, {}};
    add_layer(g_options.game_dir);
    for (auto it = g_options.mod_dirs.rbegin(); it != g_options.mod_dirs.rend(); ++it) add_layer(*it);
    add_layer(g_options.overlay_dir);
    log::debug(Cat::Filesystem, "{} files and folders in the game's view", g_tree.size());
}

// ---- paths ------------------------------------------------------------------------------------------------------
struct Place { enum Drive { None, Game, Documents } drive = None; std::string rel; };
std::mutex g_cwd_mutex;
std::string g_cwd;                                        // relative to C:\X-Men

Place place(std::string_view in) {
    std::vector<std::string_view> parts;
    const auto push = [&](std::string_view p) {
        for (size_t i = 0; i <= p.size();) {
            const size_t e = std::min(p.find_first_of("\\/", i), p.size());
            const auto s = p.substr(i, e - i);
            i = e + 1;
            if (s.empty() || s == ".") continue;
            if (s == "..") { if (parts.empty()) return false; parts.pop_back(); }
            else parts.push_back(s);
        }
        return true;
    };
    Place r{Place::Game, {}};
    std::string cwd;
    if (in.empty()) return {};
    if (in.starts_with("\\\\?\\") || in.starts_with("\\\\.\\")) in.remove_prefix(4);
    if (in.size() >= 2 && in[1] == ':') {
        std::string head(in);
        std::ranges::replace(head, '/', '\\');
        const std::string_view full(head);
        const std::string_view game(kGuestDir), documents(kGuestDocuments);
        const auto starts = [&](std::string_view root) { return full.size() >= root.size() && strncasecmp(head.data(), root.data(), root.size()) == 0 && (full.size() == root.size() || full[root.size()] == '\\'); };
        if (starts(game)) in.remove_prefix(game.size());
        else if (starts(documents)) { in.remove_prefix(documents.size()); r.drive = Place::Documents; }
        else return {};
    } else if (in[0] == '\\' || in[0] == '/') return {};
    else { std::lock_guard l(g_cwd_mutex); cwd = g_cwd; push(cwd); }
    if (!push(in)) return {};
    for (const auto& p : parts) { if (!r.rel.empty()) r.rel += '\\'; r.rel += to_utf8(p); }
    return r;
}
// The guest sees Documents\Activision\X-Men The Official Game\...; the host keeps only what is below that folder.
constexpr std::string_view kDocumentsPrefix = "Activision\\X-Men The Official Game";
std::optional<fs::path> documents_path(const std::string& rel, bool allow_missing) {
    // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage): rel is not longer than the prefix
    if (rel.size() <= kDocumentsPrefix.size()) return strncasecmp(rel.data(), kDocumentsPrefix.data(), rel.size()) == 0 ? std::optional(g_options.documents_dir) : std::nullopt;
    if (strncasecmp(rel.data(), kDocumentsPrefix.data(), kDocumentsPrefix.size()) != 0 || rel[kDocumentsPrefix.size()] != '\\') return std::nullopt;
    return resolve_nocase(g_options.documents_dir, rel.substr(kDocumentsPrefix.size() + 1), allow_missing);
}
std::optional<fs::path> existing(const Place& p) {
    if (p.drive == Place::Documents) return documents_path(p.rel, false);
    if (p.drive == Place::None) return std::nullopt;
    std::shared_lock l(g_tree_mutex);
    const auto it = g_tree.find(lower(p.rel));
    return it == g_tree.end() ? std::nullopt : std::optional(it->second.path);
}
// Host path for writing; creates the parents that exist in the merged view.
std::optional<fs::path> writable(const Place& p) {
    if (p.drive == Place::Documents) return documents_path(p.rel, true);
    if (p.drive == Place::None || p.rel.empty()) return std::nullopt;
    const auto cut = p.rel.rfind('\\');
    fs::path dir = g_options.overlay_dir;
    if (cut != p.rel.npos) {
        const auto real = existing({Place::Game, p.rel.substr(0, cut)});
        std::error_code ec;
        if (!real || !fs::is_directory(*real, ec)) return std::nullopt;
        std::string rel = lower(p.rel.substr(0, cut)); // one spelling for folders inside the overlay
        std::ranges::replace(rel, '\\', '/');
        dir /= rel;
        fs::create_directories(dir, ec);
    }
    const std::string leaf = cut == p.rel.npos ? p.rel : p.rel.substr(cut + 1);
    return resolve_nocase(dir, leaf, true);
}
void created(const Place& p, const fs::path& host, bool directory) {
    if (p.drive != Place::Game) return;
    std::unique_lock l(g_tree_mutex);
    add_node(p.rel, host, directory);
}
void removed(const Place& p) {
    if (p.drive != Place::Game) return;
    std::unique_lock l(g_tree_mutex);
    const auto cut = p.rel.rfind('\\');
    const auto parent = g_tree.find(cut == p.rel.npos ? "" : lower(p.rel.substr(0, cut)));
    const std::string leaf = lower(cut == p.rel.npos ? p.rel : p.rel.substr(cut + 1));
    if (parent != g_tree.end()) std::erase_if(parent->second.children, [&](const std::string& c) { return lower(c) == leaf; });
    g_tree.erase(lower(p.rel));
}

// ---- files -------------------------------------------------------------------------------------------------------
fs::path partial_name(const fs::path& target) { return target.parent_path() / ("." + target.filename().string() + ".tmp"); }

class FileObject final : public Object {
public:
    FileObject(int f, std::string n, bool o, fs::path t) : fd(f), name(std::move(n)), overlapped(o), target(std::move(t)) {}
    ~FileObject() override {
        if (!target.empty()) commit();
        else if (fd >= 0) ::close(fd);
    }
    bool waitable() const override { return true; }       // I/O completes before the call returns
    int fd;
    std::string name;
    bool overlapped;
    fs::path target;             // replaced on close by the temporary file behind fd
    bool failed = false;
private:
    // A saved game is written beside the old one and then takes its place; the previous generation stays as <name>.bak.
    void commit() {
        const fs::path partial = partial_name(target), backup = target.string() + ".bak";
        std::string why = failed ? "writing failed" : "";
        std::error_code ec;
        if (::fsync(fd) != 0 && why.empty()) why = std::strerror(errno);
        if (::close(fd) != 0 && why.empty()) why = std::strerror(errno);
        if (why.empty() && fs::exists(target, ec)) {
            fs::remove(backup, ec);
            fs::create_hard_link(target, backup, ec);
            if (ec) fs::copy_file(target, backup, fs::copy_options::overwrite_existing, ec); // no links on FAT
            if (ec) log::warn(Cat::Filesystem, "no backup of {}: {}", target.string(), ec.message());
        }
        if (why.empty()) { fs::rename(partial, target, ec); if (ec) why = ec.message(); }
        if (!why.empty()) {
            fs::remove(partial, ec);
            log::error(Cat::Filesystem, "{} was not saved: {}", target.string(), why);
            g_host->message_box("The file could not be saved: " + target.filename().string() + "\n" + why + "\nThe previous version was kept.", "X-Men: The Official Game", 0x10);
            return;
        }
        if (const int d = ::open(target.parent_path().c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC); d >= 0) { ::fsync(d); ::close(d); }
        log::info(Cat::Filesystem, "saved {}", target.string());
    }
};

uint32_t CreateFileA(const char* name, uint32_t access, uint32_t, uint32_t, uint32_t disposition, uint32_t flags_attributes, uint32_t) {
    const Place p = name ? place(name) : Place{};
    if (p.drive == Place::None) { log::debug(Cat::Filesystem, "outside the guest's drives: {}", name ? name : ""); set_last_error(3); return kInvalidHandle; }
    const bool write = access & 0x50000000, create = disposition != 3;
    std::error_code ec;
    const auto real = existing(p);
    if (real && fs::is_directory(*real, ec)) { set_last_error(5); return kInvalidHandle; }
    int flags = O_CLOEXEC | (write ? (access & 0x90000000 ? O_RDWR : O_WRONLY) : O_RDONLY);
    fs::path path, final_path;
    if (write || create) {
        // 1 CREATE_NEW, 2 CREATE_ALWAYS, 3 OPEN_EXISTING, 4 OPEN_ALWAYS, 5 TRUNCATE_EXISTING
        if (disposition == 1 && real) { set_last_error(80); return kInvalidHandle; }
        if ((disposition == 3 || disposition == 5) && !real) { set_last_error(2); return kInvalidHandle; }
        const auto target = writable(p);
        if (!target) { set_last_error(3); return kInvalidHandle; }
        if (real && *real != *target && disposition != 2 && disposition != 5) fs::copy_file(*real, *target, ec); // copy up
        path = *target;
        if (p.drive == Place::Documents && (disposition == 2 || disposition == 5)) { final_path = path; path = partial_name(path); }
        flags |= disposition == 3 || (disposition == 5 && final_path.empty()) ? 0 : O_CREAT;
        if (disposition == 2 || disposition == 5) flags |= O_TRUNC;
        if (!write) flags = (flags & ~O_ACCMODE) | O_RDWR;
    } else {
        if (!real) { set_last_error(2); log::debug(Cat::Filesystem, "not found: {}", to_utf8(name)); return kInvalidHandle; }
        path = *real;
    }
    const int fd = ::open(path.c_str(), flags, 0644);
    if (fd < 0) { set_last_error(win_error(errno)); log::warn(Cat::Filesystem, "cannot open {}: {}", path.string(), std::strerror(errno)); return kInvalidHandle; }
    if (write || create) created(p, path, false);
    set_last_error((disposition == 2 || disposition == 4) && real ? 183 : 0);
    log::trace(Cat::Filesystem, "open {} {}", write ? "rw" : "r", path.string());
    return handles().add(new FileObject(fd, p.rel, flags_attributes & 0x40000000, std::move(final_path)));
}
uint32_t CreateFileW(const uint16_t* name, uint32_t access, uint32_t share, uint32_t security, uint32_t disposition, uint32_t flags, uint32_t tmpl) {
    std::string s;
    for (; name && *name; ++name) s += *name < 256 ? char(*name) : '?';
    return CreateFileA(s.c_str(), access, share, security, disposition, flags, tmpl);
}

struct Overlapped { uint32_t status, transferred, offset, offset_high, event; };
struct Transfer { uint32_t bytes = 0; uint32_t error = 0; };
Transfer transfer(FileObject& f, void* buffer, uint32_t n, const Overlapped* o, bool write) {
    Transfer t;
    int64_t at = o ? int64_t(uint64_t(o->offset_high) << 32 | o->offset) : 0;
    auto* data = static_cast<char*>(buffer);
    while (t.bytes < n) {
        const ssize_t r = o ? (write ? ::pwrite(f.fd, data + t.bytes, n - t.bytes, at) : ::pread(f.fd, data + t.bytes, n - t.bytes, at))
                            : (write ? ::write(f.fd, data + t.bytes, n - t.bytes) : ::read(f.fd, data + t.bytes, n - t.bytes));
        if (r < 0) {
            if (errno == EINTR) continue;
            t.error = win_error(errno);
            if (write) f.failed = true;
            log::error(Cat::Filesystem, "{} {}: {}", write ? "write" : "read", f.name, std::strerror(errno));
            break;
        }
        if (!r) break;
        t.bytes += uint32_t(r); at += r;
    }
    if (o && !write && !t.bytes && n && !t.error) t.error = 38; // ERROR_HANDLE_EOF
    return t;
}
// Overlapped requests complete at once, which Windows also does for cached data.
uint32_t complete(const Transfer& t, uint32_t* done, Overlapped* o) {
    if (done) *done = t.bytes;
    if (o) {
        o->status = t.error == 38 ? 0xc0000011 : t.error ? 0xc0000001 : 0;
        o->transferred = t.bytes;
        if (o->event) if (auto e = handles().as<EventObject>(o->event & ~1u)) e->set();
    }
    if (t.error) { set_last_error(t.error); return 0; }
    return 1;
}
uint32_t ReadFile(uint32_t h, void* buffer, uint32_t n, uint32_t* done, Overlapped* o) {
    auto f = handles().as<FileObject>(h);
    if (done) *done = 0;
    if (!f) return fail(6);
    return complete(transfer(*f.p, buffer, n, o, false), done, o);
}
uint32_t WriteFile(uint32_t h, void* buffer, uint32_t n, uint32_t* done, Overlapped* o) {
    auto f = handles().as<FileObject>(h);
    if (done) *done = 0;
    if (!f) return fail(6);
    return complete(transfer(*f.p, buffer, n, o, true), done, o);
}
uint32_t io_ex(uint32_t h, void* buffer, uint32_t n, Overlapped* o, addr routine, bool write) {
    auto f = handles().as<FileObject>(h);
    if (!f || !o) return fail(6);
    const uint32_t event = std::exchange(o->event, 0);      // the field belongs to the caller here
    const Transfer t = transfer(*f.p, buffer, n, o, write);
    const uint32_t ok = complete(t, nullptr, o);
    o->event = event;
    if (!ok) return 0;
    if (routine) queue_apc(routine, 0, t.bytes, to_guest(o));
    set_last_error(0);
    return 1;
}
uint32_t ReadFileEx(uint32_t h, void* buffer, uint32_t n, Overlapped* o, addr routine) { return io_ex(h, buffer, n, o, routine, false); }
uint32_t WriteFileEx(uint32_t h, void* buffer, uint32_t n, Overlapped* o, addr routine) { return io_ex(h, buffer, n, o, routine, true); }
uint32_t GetOverlappedResult(uint32_t, const Overlapped* o, uint32_t* bytes, uint32_t) {
    *bytes = o->transferred;
    if (o->status) return fail(o->status == 0xc0000011 ? 38 : 31);
    return 1;
}
uint32_t CancelIo(uint32_t h) { return handles().as<FileObject>(h) ? 1 : fail(6); }

uint32_t SetFilePointer(uint32_t h, int32_t low, int32_t* high, uint32_t method) {
    auto f = handles().as<FileObject>(h);
    if (!f) { set_last_error(6); return ~0u; }
    const int64_t off = high ? (int64_t(*high) << 32) | uint32_t(low) : low;
    const int64_t r = ::lseek(f->fd, off, method == 0 ? SEEK_SET : method == 1 ? SEEK_CUR : SEEK_END);
    if (r < 0) { set_last_error(131); return ~0u; }
    if (high) *high = int32_t(r >> 32);
    set_last_error(0);
    return uint32_t(r);
}
uint32_t SetEndOfFile(uint32_t h) { auto f = handles().as<FileObject>(h); return f && ::ftruncate(f->fd, ::lseek(f->fd, 0, SEEK_CUR)) == 0; }
uint32_t FlushFileBuffers(uint32_t h) { auto f = handles().as<FileObject>(h); return f && ::fdatasync(f->fd) == 0; }
uint32_t GetFileType(uint32_t h) { return handles().as<FileObject>(h) ? 1 : 0; }
uint32_t GetFileSize(uint32_t h, uint32_t* high) {
    auto f = handles().as<FileObject>(h);
    struct stat st;
    if (!f || fstat(f->fd, &st)) { set_last_error(6); return ~0u; }
    if (high) *high = uint32_t(uint64_t(st.st_size) >> 32);
    set_last_error(0);
    return uint32_t(st.st_size);
}
uint32_t GetStdHandle(uint32_t) { return 0; }
uint32_t SetStdHandle(uint32_t, uint32_t) { return 1; }
uint32_t SetHandleCount(uint32_t n) { return n; }

uint32_t attributes(const struct stat& st) { return S_ISDIR(st.st_mode) ? 0x10 : 0x20; }
bool is_system_module(std::string_view path);
uint32_t GetFileAttributesA(const char* name) {
    if (name && is_system_module(name)) return 0x20;
    struct stat st;
    if (name) if (const auto p = existing(place(name)); p && ::stat(p->c_str(), &st) == 0) return attributes(st);
    set_last_error(2);
    return ~0u;
}
uint32_t SetFileAttributesA(const char* name, uint32_t) { return GetFileAttributesA(name) != ~0u; }
uint32_t DeleteFileA(const char* name) {
    const Place p = place(name);
    const auto real = existing(p);
    if (!real) return fail(2);
    const auto target = writable(p);
    if (!target || *target != *real) return fail(5);        // part of the original installation
    // The old generation of a save stays available until the next one is complete.
    if (p.drive == Place::Documents ? ::rename(real->c_str(), (real->string() + ".bak").c_str()) != 0 : ::unlink(real->c_str()) != 0) return fail(win_error(errno));
    removed(p);
    return 1;
}
uint32_t CreateDirectoryA(const char* name, uint32_t) {
    const Place p = place(name);
    if (p.drive == Place::None) return fail(3);
    if (existing(p)) return fail(183);
    const auto host = writable(p);
    if (!host) return fail(3);
    if (::mkdir(host->c_str(), 0755) != 0) return fail(errno == EEXIST ? 183 : win_error(errno));
    created(p, *host, true);
    return 1;
}
uint32_t RemoveDirectoryA(const char* name) {
    const Place p = place(name);
    const auto real = existing(p);
    if (!real) return fail(2);
    if (::rmdir(real->c_str()) != 0) return fail(errno == ENOTEMPTY ? 145 : win_error(errno));
    removed(p);
    return 1;
}
uint32_t SetCurrentDirectoryA(const char* name) {
    const Place p = place(name);
    const auto real = existing(p);
    std::error_code ec;
    if (p.drive != Place::Game || !real || !fs::is_directory(*real, ec)) return fail(3);
    std::lock_guard l(g_cwd_mutex);
    g_cwd = to_cp1252(p.rel);
    return 1;
}
std::string current_directory() { std::lock_guard l(g_cwd_mutex); return g_cwd.empty() ? kGuestDir : std::string(kGuestDir) + "\\" + g_cwd; }
uint32_t give(const std::string& s, char* out, uint32_t size) {
    if (size <= s.size()) return uint32_t(s.size() + 1);
    std::memcpy(out, s.c_str(), s.size() + 1);
    return uint32_t(s.size());
}
uint32_t GetCurrentDirectoryA(uint32_t size, char* out) { return give(current_directory(), out, size); }
uint32_t GetSystemDirectoryA(char* out, uint32_t n) { return give("C:\\WINDOWS\\system32", out, n); }
uint32_t GetWindowsDirectoryA(char* out, uint32_t n) { return give("C:\\WINDOWS", out, n); }
uint32_t GetFullPathNameA(const char* name, uint32_t size, char* out, addr* leaf) {
    std::string in(name);
    std::ranges::replace(in, '/', '\\');
    if (in.size() < 2 || in[1] != ':') in = in.starts_with('\\') ? "C:" + in : current_directory() + "\\" + in;
    std::vector<std::string> parts;
    for (size_t i = 2; i < in.size();) {
        const size_t e = std::min(in.find('\\', i), in.size());
        const std::string s = in.substr(i, e - i);
        i = e + 1;
        if (s.empty() || s == ".") continue;
        if (s == "..") { if (!parts.empty()) parts.pop_back(); } else parts.push_back(s);
    }
    std::string full = in.substr(0, 2);
    for (const auto& p : parts) full += "\\" + p;
    if (parts.empty() || in.ends_with('\\')) full += "\\";
    const uint32_t n = give(full, out, size);
    if (leaf) *leaf = n < size && !full.ends_with('\\') ? to_guest(out) + uint32_t(full.rfind('\\') + 1) : 0;
    return n;
}
uint32_t GetDiskFreeSpaceExA(const char*, uint64_t* available, uint64_t* total, uint64_t* free_bytes) {
    struct statvfs s;
    // The game compares with small numbers, and old programs mistake sizes above 2 TiB.
    constexpr uint64_t limit = 1ull << 40;
    if (::statvfs(g_options.documents_dir.c_str(), &s) != 0) return fail(win_error(errno));
    const uint64_t room = std::min<uint64_t>(uint64_t(s.f_bavail) * s.f_frsize, limit);
    if (available) *available = room;
    if (total) *total = std::max<uint64_t>(std::min<uint64_t>(uint64_t(s.f_blocks) * s.f_frsize, limit), room);
    if (free_bytes) *free_bytes = room;
    return 1;
}

#pragma pack(push, 1)
struct FindData { uint32_t attributes; uint64_t created, accessed, written; uint32_t size_high, size_low, reserved[2]; char name[260], alternate[14]; };
struct SystemTime { uint16_t year, month, weekday, day, hour, minute, second, ms; };
#pragma pack(pop)
static_assert(sizeof(FindData) == 318);
constexpr uint64_t kUnixEpoch = 116444736000000000ULL;

class FindObject final : public Object { public: std::deque<std::pair<std::string, struct stat>> entries; };
void next_entry(FindObject& f, FindData* out) {
    const auto [name, st] = f.entries.front();
    f.entries.pop_front();
    std::memset(out, 0, sizeof *out);
    out->attributes = attributes(st);
    const auto time = [](const timespec& t) { return kUnixEpoch + uint64_t(t.tv_sec) * 10'000'000 + uint64_t(t.tv_nsec) / 100; };
    out->created = out->written = time(st.st_mtim);
    out->accessed = time(st.st_atim);
    out->size_low = uint32_t(st.st_size); out->size_high = uint32_t(uint64_t(st.st_size) >> 32);
    std::strncpy(out->name, name.c_str(), sizeof out->name - 1);
}
// Programs look for system files to learn whether DirectX is installed. Only the modules that exist here are there.
bool is_system_module(std::string_view path) {
    constexpr std::string_view root = "C:\\WINDOWS\\system32\\";
    // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage): root is shorter than path
    return path.size() > root.size() && strncasecmp(path.data(), root.data(), root.size()) == 0 && has_module(path.substr(root.size()));
}
uint32_t FindFirstFileA(const char* pattern, FindData* out) {
    const std::string in(pattern);
    if (is_system_module(in)) {
        std::memset(out, 0, sizeof *out);
        out->attributes = 0x20;
        std::strncpy(out->name, in.c_str() + in.rfind('\\') + 1, sizeof out->name - 1);
        return handles().add(new FindObject);
    }
    const auto cut = in.find_last_of("\\/");
    const Place dir = place(cut == in.npos ? "." : in.substr(0, cut));
    std::string mask = cut == in.npos ? in : in.substr(cut + 1);
    if (mask == "*.*") mask = "*";
    if (dir.drive == Place::None) { set_last_error(3); return kInvalidHandle; }
    struct Less { bool operator()(const std::string& a, const std::string& b) const { return strcasecmp(a.c_str(), b.c_str()) < 0; } };
    std::map<std::string, struct stat, Less> found; // NTFS lists in name order
    const auto consider = [&](const std::string& utf8, const fs::path& path) {
        const std::string name = to_cp1252(utf8);
        struct stat st;
        if (fnmatch(mask.c_str(), name.c_str(), FNM_CASEFOLD | FNM_NOESCAPE) == 0 && ::stat(path.c_str(), &st) == 0) found.try_emplace(name, st);
    };
    if (dir.drive == Place::Game) {
        std::shared_lock l(g_tree_mutex);
        const std::string key = lower(dir.rel);
        if (const auto it = g_tree.find(key); it != g_tree.end())
            for (const auto& c : it->second.children)
                if (const auto child = g_tree.find(key.empty() ? lower(c) : key + "\\" + lower(c)); child != g_tree.end()) consider(c, child->second.path);
    } else if (const auto host = existing(dir)) {
        std::error_code ec;
        for (fs::directory_iterator it(*host, ec), end; !ec && it != end; it.increment(ec))
            if (const auto name = it->path().filename().string(); !name.starts_with('.') && !name.ends_with(".bak")) consider(name, it->path());
    }
    if (mask == "*" && !dir.rel.empty())
        if (const auto host = existing(dir)) for (const char* dot : {".", ".."}) { struct stat st; if (::stat(host->c_str(), &st) == 0) found.try_emplace(dot, st); }
    if (found.empty()) { set_last_error(2); return kInvalidHandle; }
    auto* object = new FindObject;
    object->entries.assign(found.begin(), found.end());
    next_entry(*object, out);
    return handles().add(object);
}
uint32_t FindNextFileA(uint32_t h, FindData* out) {
    auto f = handles().as<FindObject>(h);
    if (!f) return fail(6);
    if (f->entries.empty()) return fail(18);
    next_entry(*f.p, out);
    return 1;
}
uint32_t FindClose(uint32_t h) { return handles().close(h); }
uint32_t FileTimeToLocalFileTime(const uint64_t* in, uint64_t* out) {
    const time_t t = time_t((*in - kUnixEpoch) / 10'000'000);
    tm v; localtime_r(&t, &v);
    *out = *in + uint64_t(int64_t(v.tm_gmtoff) * 10'000'000);
    return 1;
}
uint32_t FileTimeToSystemTime(const uint64_t* in, SystemTime* s) {
    const time_t t = time_t((*in - kUnixEpoch) / 10'000'000);
    tm v; gmtime_r(&t, &v);
    *s = {uint16_t(v.tm_year + 1900), uint16_t(v.tm_mon + 1), uint16_t(v.tm_wday), uint16_t(v.tm_mday), uint16_t(v.tm_hour), uint16_t(v.tm_min), uint16_t(v.tm_sec), uint16_t(*in / 10'000 % 1000)};
    return 1;
}
void GetSystemTimeAsFileTime(uint64_t* out) { timespec t; clock_gettime(CLOCK_REALTIME, &t); *out = kUnixEpoch + uint64_t(t.tv_sec) * 10'000'000 + uint64_t(t.tv_nsec) / 100; }

// ---- mappings --------------------------------------------------------------------------------------------------------
// Views are copies in guest memory; a writable view of a file is written back when it is unmapped.
class MappingObject final : public Object { public: int fd = -1; uint64_t size = 0; bool write = false; ~MappingObject() override { if (fd >= 0) ::close(fd); } };
struct View { uint32_t bytes; int fd; uint64_t offset; };
std::mutex g_view_mutex;
std::map<addr, View> g_views;
uint32_t CreateFileMappingA(uint32_t file, uint32_t, uint32_t protect, uint32_t high, uint32_t low, const char*) {
    auto* m = new MappingObject;
    m->size = uint64_t(high) << 32 | low;
    m->write = protect & 4;
    if (file != kInvalidHandle) {
        auto f = handles().as<FileObject>(file);
        struct stat st;
        if (!f || fstat(f->fd, &st) != 0) { m->release(); return fail(6); }
        if (!m->size) m->size = uint64_t(st.st_size);
        if (!m->size) { m->release(); return fail(1006); }
        if (m->write && m->size > uint64_t(st.st_size) && ::ftruncate(f->fd, off_t(m->size)) != 0) { m->release(); return fail(win_error(errno)); }
        m->fd = ::fcntl(f->fd, F_DUPFD_CLOEXEC, 3);
    }
    set_last_error(0);
    return handles().add(m);
}
addr MapViewOfFile(uint32_t h, uint32_t access, uint32_t high, uint32_t low, uint32_t bytes) {
    auto m = handles().as<MappingObject>(h);
    if (!m) return fail(6);
    const uint64_t offset = uint64_t(high) << 32 | low;
    if (offset > m->size) return fail(87);
    const uint64_t n = bytes ? bytes : m->size - offset;
    const addr a = n < 0x60000000 ? alloc_pages(n) : 0;
    if (!a) return fail(8);
    if (m->fd >= 0) for (uint64_t done = 0; done < n;) {
        const ssize_t r = ::pread(m->fd, ptr<char>(a) + done, n - done, off_t(offset + done));
        if (r <= 0) break;
        done += uint64_t(r);
    }
    std::lock_guard l(g_view_mutex);
    g_views[a] = {uint32_t(n), m->fd >= 0 && m->write && access & 2 ? ::fcntl(m->fd, F_DUPFD_CLOEXEC, 3) : -1, offset};
    return a;
}
uint32_t UnmapViewOfFile(addr a) {
    View v;
    { std::lock_guard l(g_view_mutex); const auto it = g_views.find(a); if (it == g_views.end()) return fail(487); v = it->second; g_views.erase(it); }
    uint32_t ok = 1;
    if (v.fd >= 0) { if (::pwrite(v.fd, ptr(a), v.bytes, off_t(v.offset)) != ssize_t(v.bytes)) ok = fail(win_error(errno)); ::close(v.fd); }
    free_pages(a, v.bytes);
    return ok;
}
} // namespace

fs::path host_path(std::string_view guest, bool for_write) {
    const Place p = place(guest);
    const auto host = for_write ? writable(p) : existing(p);
    return host ? *host : fs::path{};
}

void register_files() {
    std::error_code ec;
    fs::create_directories(g_options.overlay_dir, ec);
    fs::create_directories(g_options.documents_dir, ec);
    build_tree();
    constexpr const char* k = "kernel32";
    XMN_EXPORT(k, CreateFileA); XMN_EXPORT(k, CreateFileW); XMN_EXPORT(k, ReadFile); XMN_EXPORT(k, WriteFile); XMN_EXPORT(k, ReadFileEx); XMN_EXPORT(k, WriteFileEx);
    XMN_EXPORT(k, GetOverlappedResult); XMN_EXPORT(k, CancelIo); XMN_EXPORT(k, SetFilePointer); XMN_EXPORT(k, SetEndOfFile);
    XMN_EXPORT(k, FlushFileBuffers); XMN_EXPORT(k, GetFileType); XMN_EXPORT(k, GetFileSize); XMN_EXPORT(k, GetStdHandle); XMN_EXPORT(k, SetStdHandle); XMN_EXPORT(k, SetHandleCount);
    XMN_EXPORT(k, GetFileAttributesA); XMN_EXPORT(k, SetFileAttributesA); XMN_EXPORT(k, DeleteFileA); XMN_EXPORT(k, CreateDirectoryA); XMN_EXPORT(k, RemoveDirectoryA);
    XMN_EXPORT(k, SetCurrentDirectoryA); XMN_EXPORT(k, GetCurrentDirectoryA); XMN_EXPORT(k, GetSystemDirectoryA); XMN_EXPORT(k, GetWindowsDirectoryA); XMN_EXPORT(k, GetFullPathNameA);
    XMN_EXPORT(k, GetDiskFreeSpaceExA); XMN_EXPORT(k, FindFirstFileA); XMN_EXPORT(k, FindNextFileA); XMN_EXPORT(k, FindClose);
    XMN_EXPORT(k, FileTimeToLocalFileTime); XMN_EXPORT(k, FileTimeToSystemTime); XMN_EXPORT(k, GetSystemTimeAsFileTime);
    XMN_EXPORT(k, CreateFileMappingA); XMN_EXPORT(k, MapViewOfFile); XMN_EXPORT(k, UnmapViewOfFile);
}
} // namespace xmn::win32
