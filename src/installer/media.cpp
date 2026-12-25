// Recognises what the user chose, by content rather than by name, and lists and writes what of the game it can deliver.
#include "installer/internal.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <regex>
#include <set>
#include <sys/stat.h>
#include "core/log.h"

namespace xmn::installer {
namespace detail {
namespace {
constexpr uint64_t kMaxHeader = 64u << 20, kMaxCue = 1u << 20;
constexpr auto kImages = std::to_array<std::string_view>({"iso", "bin", "img", "mdf", "nrg"});

class Memory final : public ByteSource {
public:
    explicit Memory(std::vector<uint8_t> d) : data_(std::move(d)) {}
    uint64_t size() const override { return data_.size(); }
    void read(uint64_t at, void* to, size_t count) const override {
        if (at > data_.size() || count > data_.size() - at) throw Failure(Error::InvalidData, "A file in the archive is incomplete.");
        if (count) std::memcpy(to, data_.data() + at, count);
    }
private:
    std::vector<uint8_t> data_;
};

// The files of an archive or setup program that has not been unpacked; good enough to recognise what it holds.
class MemberTree final : public Tree {
public:
    MemberTree(fs::path archive, const std::vector<Member>& members, Context context) : archive_(std::move(archive)), context_(std::move(context)) {
        for (const auto& m : members) add({m.path, m.size, 0});
    }
    Source open(const TreeFile& f) const override { return std::make_shared<Memory>(read_member(archive_, f.path, kMaxHeader, context_)); }
private:
    fs::path archive_;
    Context context_;
};

// The folder that has the game in it, "" or with a slash at the end. Of several the one closest to the top.
template <class Files> std::optional<std::string> find_root(const Files& files) {
    std::optional<std::string> best;
    for (const auto& f : files) {
        const std::string lower = ascii_lower(f.path);
        if (!lower.ends_with(kMarker)) continue;
        std::string root = f.path.substr(0, f.path.size() - kMarker.size());
        if ((root.empty() || root.ends_with('/')) && (!best || std::ranges::count(root, '/') < std::ranges::count(*best, '/'))) best = std::move(root);
    }
    return best;
}
template <class Files> const auto* shallowest(const Files& files, std::string_view lower_name) {
    decltype(files.data()) best = nullptr;
    for (const auto& f : files)
        if (ascii_lower(base_name(f.path)) == lower_name && (!best || std::ranges::count(f.path, '/') < std::ranges::count(best->path, '/'))) best = &f;
    return best;
}

// ---- sets of discs -------------------------------------------------------------------------------------------
// "Game CD2.iso", "Disc 1", "x_dvd-1.bin": where the number is.
std::optional<size_t> disc_digit(const std::string& name) {
    static const std::regex pattern("(^|[^a-z])(cd|dvd|disc|disk)[ _.#-]*([1-9])([^0-9]|$)", std::regex::icase);
    std::smatch m;
    return std::regex_search(name, m, pattern) ? std::optional(size_t(m.position(3))) : std::nullopt;
}
// Every part of the set `path` belongs to that lies where its name says; at least `path` itself.
std::vector<fs::path> disc_set(const fs::path& path) {
    std::vector<fs::path> out;
    const std::string name = path.filename().string(), folder = path.parent_path().filename().string();
    const bool by_name = disc_digit(name).has_value();
    if (const auto digit = by_name ? disc_digit(name) : disc_digit(folder))
        for (char n = '1'; n <= '9'; ++n) {
            std::string changed = by_name ? name : folder;
            changed[*digit] = n;
            const fs::path other = by_name ? path.parent_path() / changed : path.parent_path().parent_path() / changed / path.filename();
            std::error_code ec;
            if (fs::exists(other, ec)) out.push_back(other);
        }
    if (out.empty()) out.push_back(path);
    return out;
}

// ---- images --------------------------------------------------------------------------------------------------
std::shared_ptr<Tree> mount(Source raw) {
    const auto layout = detect_sectors(*raw);
    if (!layout) throw Failure(Error::UnknownMedia, "The image has no ISO 9660 file system. It is damaged, or not the image of a data disc.");
    return open_iso(user_data(std::move(raw), *layout));
}

std::optional<fs::path> companion(const fs::path& dir, const std::string& name) {
    std::error_code ec;
    if (const auto p = resolve_nocase(dir, name); p && fs::is_regular_file(*p, ec)) return p;
    // Sheets often keep the absolute path of the computer they were made on.
    if (const auto p = resolve_nocase(dir, base_name(name)); p && fs::is_regular_file(*p, ec)) return p;
    return std::nullopt;
}

CueSheet read_cue(const fs::path& path) {
    const auto text = read_all(*open_file(path), kMaxCue);
    return parse_cue({reinterpret_cast<const char*>(text.data()), text.size()});
}

std::shared_ptr<Tree> open_cue(const fs::path& path) {
    const CueSheet cue = read_cue(path);
    for (size_t i = 0; i < cue.tracks.size(); ++i) {
        const CueTrack& t = cue.tracks[i];
        if (t.mode == "audio") continue;
        const std::string& name = cue.files[t.file].name;
        const auto found = companion(path.has_parent_path() ? path.parent_path() : ".", name);
        if (!found) throw Failure(Error::MissingCompanion, std::format("The CUE sheet needs a file that is missing: \"{}\". Put it next to the sheet and try again.", name));
        const Source file = open_file(*found);
        const Extent e = track_extent(cue, i, file->size());
        return mount(slice(file, e.at, e.count));
    }
    throw Failure(Error::NotTheGame, "The CUE sheet describes a disc without a data track.");
}

// The sheet beside an image that describes it; it knows where the data track starts.
std::optional<fs::path> cue_beside(const fs::path& image) {
    std::error_code ec;
    size_t entries = 0;
    const std::string wanted = ascii_lower(image.filename().string());
    for (fs::directory_iterator it(image.has_parent_path() ? image.parent_path() : ".", ec), end; !ec && it != end && entries < kMaxEntries; it.increment(ec), ++entries) {
        std::error_code ignored;
        if (extension_of(it->path().native()) != "cue" || !it->is_regular_file(ignored)) continue;
        try {
            for (const auto& f : read_cue(it->path()).files)
                if (ascii_lower(base_name(f.name)) == wanted) return it->path();
        } catch (const Failure&) { continue; } // another disc's broken sheet does not matter here
    }
    return std::nullopt;
}

// One disc: a drive, an image or a folder.
Disc open_disc(const fs::path& path, MediaInfo& info) {
    std::error_code ec;
    const auto status = fs::status(path, ec);
    if (!fs::exists(status)) throw Failure(Error::NotFound, std::format("\"{}\" was not found.", path.string()));
    if (fs::is_block_file(status)) {
        info.kind = MediaKind::OpticalDrive;
        if (!disc_present(path)) throw Failure(Error::NotFound, "There is no disc in the drive.");
        return {path, mount(open_file(path))};
    }
    if (fs::is_directory(status)) {
        info.kind = MediaKind::DiscFolder;
        return {path, open_directory(path)};
    }
    if (!fs::is_regular_file(status)) throw Failure(Error::UnknownMedia, std::format("\"{}\" is neither a file, a folder nor a drive.", path.string()));
    const auto cue = extension_of(path.native()) == "cue" ? std::optional(path) : cue_beside(path);
    info.kind = cue ? MediaKind::CueSheet : MediaKind::DiscImage;
    return {path, cue ? open_cue(*cue) : mount(open_file(path))};
}

// ---- finding the game ----------------------------------------------------------------------------------------
struct Place { const Disc* disc; const TreeFile* file; };
// A file of the setup, under the name its header gives it. Later discs can have it in the same folder or at their top.
std::optional<Place> locate(const Medium& m, const std::string& name) {
    for (const std::string& n : {m.setup_root + name, name})
        for (const auto& d : m.discs)
            if (const TreeFile* f = d.tree->find(n)) return Place{&d, f};
    const std::string lower = "/" + ascii_lower(name);
    for (const auto& d : m.discs)
        for (const auto& f : d.tree->files)
            if (f.path.size() > lower.size() && ascii_lower(std::string_view(f.path).substr(f.path.size() - lower.size())) == lower) return Place{&d, &f};
    return std::nullopt;
}
Source open_place(const Place& p) { return p.disc->tree->open(*p.file); }

void describe_program(Medium& m, const std::vector<Item>& items, const Context& context) {
    MediaInfo& info = m.info;
    info.label = "X-Men: The Official Game";
    const auto exe = std::ranges::find(items, kExeName, &Item::path);
    if (exe == items.end() || exe->size > kMaxProgram) return;
    std::vector<uint8_t> content;
    const Sink keep = [&](std::span<const uint8_t> d) { content.insert(content.end(), d.begin(), d.end()); };
    try {
        if (exe->packed) {
            m.cabinet->extract(*exe->packed, [&](int n) -> Source {
                const auto p = locate(m, std::format("data{}.cab", n));
                return p ? open_place(*p) : nullptr;
            }, keep, context);
        } else if (const auto p = locate(m, exe->loose)) copy(*open_place(*p), keep, context);
        else return;
    } catch (const Failure& f) {
        if (f.code == Error::Cancelled) throw;
        info.notes.push_back("The program cannot be examined before the import: " + f.message);
        return;
    }
    Hasher h;
    h.add(content);
    const GameVersion v = version_of_program(h.hex(), content);
    info.program = v.program;
    info.exe_sha256 = v.exe_sha256;
    info.label = v.label;
    if (v.program == Program::Modified) info.notes.push_back("The program in this copy was modified by third parties. It is imported and used as you supplied it.");
    if (v.program == Program::Unverified) info.notes.push_back("This version of the program has not been tested with xmen-native. It is built like the tested one, so it may work.");
    if (v.program == Program::Foreign) info.notes.push_back("The program in this copy is built differently from the tested one, for example because of copy protection. It can be imported, but not started.");
}

// Finds the game on the discs, or in the list of the setup, and fills in the rest of info.
void recognise(Medium& m, const Context& context) {
    MediaInfo& info = m.info;
    const auto loose = [&]() -> std::optional<std::string> {
        for (const auto& d : m.discs) if (auto r = find_root(d.tree->files)) return r;
        return std::nullopt;
    }();
    const bool installed = loose && std::ranges::any_of(m.discs, [&](const Disc& d) { return d.tree->find(*loose + std::string(kExeName)); });
    std::optional<Place> header;
    if (!installed)
        for (const auto& d : m.discs)
            if (const TreeFile* f = shallowest(d.tree->files, kSetupHeader); f && !header) header = Place{&d, f};
    if (header) {
        m.setup_root = folder_of(header->file->path);
        auto cabinet = std::make_shared<Cabinet>(read_all(*open_place(*header), kMaxHeader));
        if (const auto root = find_root(cabinet->files())) {
            m.root = *root;
            m.cabinet = std::move(cabinet);
            if (info.kind == MediaKind::DiscFolder && std::ranges::none_of(m.cabinet->files(), [&](const CabinetFile& f) { return !f.outside.empty() && locate(m, f.outside); })) info.kind = MediaKind::Setup;
        } else if (!loose) throw Failure(Error::NotTheGame, "This is the setup of another program, not of X-Men: The Official Game.");
    }
    if (!m.cabinet) {
        if (!loose) {
            const bool program = std::ranges::any_of(m.discs, [](const Disc& d) { return shallowest(d.tree->files, ascii_lower(kExeName)) != nullptr; });
            const bool saves = std::ranges::any_of(m.discs, [](const Disc& d) { return shallowest(d.tree->files, "data.dat") != nullptr; });
            if (saves) throw Failure(Error::NotTheGame, "These are saved games, not the game. Import them on the Saves page, or with --import-saves.");
            throw Failure(Error::NotTheGame, program ? "There is only a program file here, not the game. Choose the installed game, its discs, or an archive with all of its files."
                                                     : "X-Men: The Official Game was not found here.");
        }
        m.root = *loose;
        if (info.kind == MediaKind::DiscFolder) info.kind = MediaKind::GameFolder;
    }
    const auto items = items_of(m);
    std::set<std::string> have;
    info.required_bytes = kHeadroom;
    for (const auto& i : items) { have.insert(ascii_lower(i.path)); info.required_bytes += i.size; }
    const auto has = [&](const std::string& lower) { return have.contains(lower); };
    info.missing = missing_resources(has);
    info.languages = languages_of(has);
    if (info.kind != MediaKind::InnoSetup) describe_program(m, items, context);
}

// ---- opening what the user chose -------------------------------------------------------------------------------
void open_set(Medium& m, const std::vector<fs::path>& paths) {
    for (const auto& p : paths) {
        if (std::ranges::contains(m.discs, p, &Disc::from)) continue;
        MediaInfo part;
        try {
            m.discs.push_back(open_disc(p, part));
        } catch (Failure& f) {
            if (paths.size() > 1) f.message = std::format("{}: {}", p.filename().string(), f.message);
            throw;
        }
        if (m.discs.size() == 1) m.info.kind = part.kind;
        m.info.discs.push_back(p);
    }
}

void open_folder(Medium& m, const fs::path& dir, const std::vector<fs::path>& more) {
    m.info.kind = MediaKind::DiscFolder;
    const auto tree = open_directory(dir);
    const bool game = find_root(tree->files) || shallowest(tree->files, kSetupHeader);
    if (!game) {
        std::vector<fs::path> cues, images;
        for (const auto& f : tree->files) {
            const std::string ext = extension_of(f.path);
            if (ext == "cue") cues.push_back(dir / f.path);
            else if (std::ranges::contains(kImages, ext) && f.size > (64u << 10)) images.push_back(dir / f.path);
        }
        std::vector<fs::path>& set = cues.empty() ? images : cues;
        if (!set.empty()) {
            std::ranges::sort(set);
            if (set.size() > 1 && !std::ranges::all_of(set, [&](const fs::path& p) { return disc_digit(p.lexically_relative(dir).string()).has_value(); }))
                throw Failure(Error::UnknownMedia, "There are several disc images in this folder. Choose one of them.");
            set.insert(set.end(), more.begin(), more.end());
            return open_set(m, set);
        }
    }
    m.discs.push_back({dir, tree});
    m.info.discs.push_back(dir);
    std::vector<fs::path> set = game ? disc_set(dir) : std::vector<fs::path>{};
    set.insert(set.end(), more.begin(), more.end());
    open_set(m, set);
}

void open_any(Medium& m, const fs::path& path, const Context& context, const fs::path& scratch, const std::vector<fs::path>& more, int depth);

// The game's files lie directly in the archive, or it has to be unpacked because it holds discs or a setup.
void open_archive(Medium& m, const fs::path& path, const Context& context, const fs::path& scratch, const std::vector<fs::path>& more, int depth) {
    const auto all = list_archive(path, context);
    m.info.kind = MediaKind::Archive;
    m.discs.push_back({path, std::make_shared<MemberTree>(path, all, context)});
    m.info.discs.push_back(path);
    if (find_root(all) && shallowest(all, ascii_lower(kExeName))) { m.archive = path; m.info.inside = MediaKind::GameFolder; return; }

    std::string open; // what to choose of the unpacked files; empty = their folder
    bool nested = false;
    const auto of_kind = [&](auto&& ok) { return std::ranges::find_if(all, [&](const Member& x) { return ok(extension_of(x.path)); }); };
    if (shallowest(all, kSetupHeader)) m.info.inside = MediaKind::Setup;
    else if (of_kind([](const std::string& e) { return e == "cue"; }) != all.end()) m.info.inside = MediaKind::CueSheet;
    else if (of_kind([](const std::string& e) { return std::ranges::contains(kImages, e); }) != all.end()) m.info.inside = MediaKind::DiscImage;
    else if (find_root(all)) { m.archive = path; m.info.inside = MediaKind::GameFolder; return; } // the data without the program
    else if (shallowest(all, ascii_lower(kExeName))) return; // recognise() explains it
    else {
        const auto inner = of_kind([](const std::string& e) { return e == "zip" || e == "7z" || e == "rar" || e == "001"; });
        const auto setup = std::ranges::find_if(all, [](const Member& x) { return extension_of(x.path) == "exe" && ascii_lower(base_name(x.path)).starts_with("setup"); });
        if (inner != all.end()) open = inner->path;
        else if (setup != all.end()) { open = setup->path; m.info.inside = MediaKind::InnoSetup; }
        else return;
        nested = true;
    }
    for (const auto& x : all) m.scratch_bytes += x.size;
    if (scratch.empty()) {
        // A setup lists its files in the header. Of images and inner archives nothing can be said yet.
        m.unseen = m.info.inside != MediaKind::Setup;
        return;
    }
    if (nested && depth >= 2) throw Failure(Error::UnknownMedia, "This archive holds an archive in an archive. Unpack it and choose the inner one.");
    context.line(std::format("unpacking {} files, {} bytes", all.size(), m.scratch_bytes));
    const fs::path to = scratch / std::format("media{}", depth);
    std::vector<Target> targets;
    for (const auto& x : all) targets.push_back({x, x.path});
    unpack_members(path, targets, to, Stage::Unpack, context);
    Medium inner;
    open_any(inner, open.empty() ? to : to / open, context, scratch, more, depth + 1);
    inner.info.inside = inner.info.inside == MediaKind::Unknown ? inner.info.kind : inner.info.inside;
    inner.info.kind = MediaKind::Archive;
    inner.temporary = true;
    m = std::move(inner);
}

void open_inno(Medium& m, const fs::path& path, const Context& context, const fs::path& scratch) {
    if (!scratch.empty()) {
        const fs::path to = scratch / "setup";
        unpack_inno_setup(path, to, context);
        m.discs.push_back({path, open_directory(to)});
        m.temporary = true;
    } else {
        auto members = list_inno_setup(path, context);
        for (auto& x : members) { // the list has no sizes
            if (const auto* k = known_file(x.path.starts_with("app/") ? x.path.substr(4) : x.path)) x.size = k->size;
            m.scratch_bytes += x.size;
        }
        m.discs.push_back({path, std::make_shared<MemberTree>(path, members, context)});
    }
    m.info.kind = MediaKind::InnoSetup;
    m.info.discs.push_back(path);
}

void open_any(Medium& m, const fs::path& path, const Context& context, const fs::path& scratch, const std::vector<fs::path>& more, int depth) {
    std::error_code ec;
    if (fs::is_directory(path, ec)) return open_folder(m, path, more);
    if (fs::is_regular_file(path, ec)) {
        const std::string name = ascii_lower(path.filename().string());
        const fs::path dir = path.has_parent_path() ? path.parent_path() : ".";
        if (name == "data1.cab" || name == kSetupHeader || name == ascii_lower(kExeName)) return open_folder(m, dir, more);
        if (looks_like_archive(path)) return open_archive(m, path, context, scratch, more, depth);
        if (extension_of(name) == "exe") {
            if (looks_like_inno_setup(path)) return open_inno(m, path, context, scratch);
            const auto beside = open_directory(dir);
            if (find_root(beside->files) || shallowest(beside->files, kSetupHeader)) return open_folder(m, dir, more);
            throw Failure(Error::UnknownMedia, "This setup program is of a kind that cannot be read directly. Install the game with it in Windows or Wine, then choose the installed folder.");
        }
        if (extension_of(name) == "msi") throw Failure(Error::UnknownMedia, "Windows Installer packages cannot be read directly. Install the game with it in Windows or Wine, then choose the installed folder.");
    }
    auto set = disc_set(path);
    set.insert(set.end(), more.begin(), more.end());
    open_set(m, set);
}

uint64_t bytes_of(const MediaInfo& info) {
    uint64_t out = 0;
    std::error_code ec;
    for (const auto& d : info.discs)
        if (fs::is_block_file(d, ec)) out += open_file(d)->size();
        else if (fs::is_regular_file(d, ec)) out += fs::file_size(d, ec);
        else for (const auto& [lower, f] : list_folder(d)) out += f.size;
    return out;
}
} // namespace

Medium open_medium(const fs::path& path, const Context& context, const fs::path& scratch, const std::vector<fs::path>& more_discs) {
    std::error_code ec;
    if (!fs::exists(path, ec)) throw Failure(Error::NotFound, std::format("\"{}\" was not found.", path.string()));
    Medium m;
    open_any(m, path, context, scratch, more_discs, 0);
    if (m.unseen) {
        m.info.label = "Identified after unpacking";
        m.info.required_bytes = kHeadroom;
        for (const auto& f : catalogue().files) m.info.required_bytes += f.size;
    } else recognise(m, context);
    m.info.required_bytes += m.scratch_bytes;
    m.info.path = path;
    m.info.media_bytes = bytes_of(m.info);
    return m;
}

std::vector<Item> items_of(const Medium& m) {
    std::vector<Item> out;
    std::set<std::string> seen;
    const std::string root = ascii_lower(m.root);
    const auto add = [&](const std::string& path, Item i) {
        if (path.size() <= root.size() || ascii_lower(std::string_view(path).substr(0, root.size())) != root) return;
        i.path = path.substr(root.size());
        if (!belongs_to_game(i.path) || !seen.insert(ascii_lower(i.path)).second) return;
        if (const auto* k = known_file(i.path)) i.path = k->path; // discs often spell names in capitals
        out.push_back(std::move(i));
    };
    if (m.cabinet) {
        for (const auto& f : m.cabinet->files()) add(f.path, {{}, f.size, f.outside.empty() ? &f : nullptr, f.outside, f.md5});
    } else
        for (const auto& d : m.discs)
            for (const auto& f : d.tree->files) add(f.path, {{}, f.size, nullptr, f.path, {}});
    return out;
}

std::vector<FileEntry> write_items(Medium& m, std::vector<Item> items, const fs::path& to, std::vector<std::string>& notes, const Context& context) {
    if (!m.archive.empty()) {
        std::vector<Target> targets;
        for (const auto& i : items) targets.push_back({{i.loose, i.size}, i.path});
        return unpack_members(m.archive, targets, to, Stage::Extract, context);
    }
    std::vector<FileEntry> out;
    uint64_t total = 0, done = 0;
    for (const auto& i : items) total += i.size;

    const auto ask_for_disc = [&](const std::string& wanted) {
        DiscRequest request{int(m.discs.size()) + 1, wanted, {}};
        for (int tries = 0; !locate(m, wanted); ++tries) {
            context.check();
            if (!context.next_disc || tries == 20) throw Failure(Error::MissingDisc, std::format("The game is on several discs, and the one with \"{}\" is missing. Give all discs of the set.", wanted));
            const auto answer = context.next_disc(request);
            if (!answer) throw Failure(Error::Cancelled, "Cancelled.");
            try {
                MediaInfo part;
                Disc disc = open_disc(*answer, part);
                context.line(std::format("disc {}: {}", request.number, answer->string()));
                const auto same = std::ranges::find(m.discs, disc.from, &Disc::from); // another disc in the same drive
                if (same != m.discs.end()) *same = std::move(disc);
                else m.discs.push_back(std::move(disc));
                request.problem = "This disc does not have the file that is needed.";
            } catch (const Failure& f) {
                request.problem = f.message;
            }
        }
    };
    const Cabinet::Volumes volumes = [&](int n) -> Source {
        const std::string name = std::format("data{}.cab", n);
        ask_for_disc(name);
        return open_place(*locate(m, name));
    };
    const auto write = [&](const Item& i) {
        const uint64_t before = done;
        const auto on_bytes = [&](uint64_t n) { done += n; context.report(Stage::Extract, total ? std::min(1.0, double(done) / double(total)) : 1.0, i.path); };
        const fs::path target = to / i.path;
        try {
            const auto place = i.packed ? std::nullopt : locate(m, i.loose);
            if (place && m.temporary && i.md5.empty())
                if (const auto native = place->disc->tree->native(*place->file)) {
                    std::error_code ec;
                    fs::create_directories(target.parent_path(), ec);
                    if (!fs::exists(target, ec) && ::rename(native->c_str(), target.c_str()) == 0) {
                        const auto hash = hash_file(target, context.cancel, on_bytes);
                        context.check();
                        if (!hash) throw Failure(Error::Io, std::format("\"{}\" cannot be read: {}.", target.string(), std::strerror(errno)));
                        out.push_back({i.path, hash->size, hash->digest});
                        return;
                    }
                }
            Hasher sha;
            uint64_t size = 0;
            write_new_file(target, [&](const Sink& file) {
                const Sink sink = [&](std::span<const uint8_t> d) { sha.add(d); file(d); size += d.size(); on_bytes(d.size()); };
                if (i.packed) return m.cabinet->extract(*i.packed, volumes, sink, context);
                Hasher md5(Digest::Md5);
                copy(*open_place(*place), [&](std::span<const uint8_t> d) { if (!i.md5.empty()) md5.add(d); sink(d); }, context);
                if (!i.md5.empty() && md5.hex() != i.md5) throw Failure(Error::InvalidData, std::format("\"{}\" is damaged on the medium.", i.path));
            });
            out.push_back({i.path, size, sha.hex()});
        } catch (const Failure& f) {
            if (f.code != Error::InvalidData || is_required(resource_of(i.path))) throw;
            notes.push_back(std::format("Left out: {} ({})", i.path, f.message));
            done = before + i.size;
        }
    };
    // What is at hand comes first and the cabinets in their order, so that every disc has to be inserted once.
    std::ranges::stable_sort(items, {}, [](const Item& i) { return i.packed ? std::pair(int(i.packed->volume), i.packed->at) : std::pair(0, uint64_t(0)); });
    while (!items.empty()) {
        std::vector<Item> later;
        for (auto& i : items) {
            context.check();
            if (locate(m, i.packed ? std::format("data{}.cab", i.packed->volume) : i.loose)) write(i);
            else later.push_back(std::move(i));
        }
        items = std::move(later);
        if (!items.empty()) ask_for_disc(items.front().packed ? std::format("data{}.cab", items.front().packed->volume) : items.front().loose);
    }
    return out;
}
} // namespace detail

MediaInfo inspect(const std::filesystem::path& media) {
    MediaInfo info;
    info.path = media;
    try {
        return detail::open_medium(media, {}).info;
    } catch (const detail::Failure& f) {
        info.code = f.code;
        info.error = f.message;
    } catch (const std::exception& e) {
        info.code = Error::Io;
        info.error = e.what();
    }
    return info;
}

std::vector<MediaInfo> detect_media() {
    namespace fs = std::filesystem;
    std::vector<MediaInfo> out;
    try {
        const auto try_medium = [&](const fs::path& p) {
            MediaInfo i = inspect(p);
            const bool good = i.code == Error::None;
            if (good) out.push_back(std::move(i));
            return good;
        };
        std::vector<std::string> done;
        std::error_code ec;
        for (fs::directory_iterator it("/sys/class/block", ec), end; !ec && it != end; it.increment(ec)) {
            const std::string name = it->path().filename().string();
            if (name.starts_with("sr") && detail::disc_present("/dev/" + name) && try_medium("/dev/" + name)) done.push_back("/dev/" + name);
        }
        // Mounted images, and drives that only the desktop may open.
        std::ifstream mounts("/proc/self/mounts");
        for (std::string line; std::getline(mounts, line);) {
            const size_t a = line.find(' '), b = line.find(' ', a + 1), c = line.find(' ', b + 1);
            if (c == line.npos) continue;
            const std::string device = line.substr(0, a), type = line.substr(b + 1, c - b - 1);
            if ((type != "iso9660" && type != "udf") || std::ranges::contains(done, device)) continue;
            std::string at;
            for (size_t i = a + 1; i < b; ++i) {
                if (line[i] == '\\' && i + 3 < b) { at += char((line[i + 1] - '0') * 64 + (line[i + 2] - '0') * 8 + (line[i + 3] - '0')); i += 3; }
                else at += line[i];
            }
            try_medium(at);
        }
    } catch (const std::exception& e) {
        log::error(log::Cat::Installer, "looking for discs: {}", e.what());
    }
    return out;
}
} // namespace xmn::installer
