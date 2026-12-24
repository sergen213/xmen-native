#pragma once
// Shared by the installer sources and its tests; not for other modules.
#include <atomic>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "installer/installer.h"

namespace xmn::installer::detail {
namespace fs = std::filesystem;

inline constexpr std::string_view kExeName = "Xmen.exe";
inline constexpr std::string_view kRuntimeName = "msvcr71.dll";      // the C runtime the program brings along
inline constexpr std::string_view kMarker = "assets/tuning.xml";     // in lower case; every kind of game folder has it
inline constexpr std::string_view kSetupHeader = "data1.hdr";
inline constexpr std::string_view kManifestName = "manifest.json";
inline constexpr std::string_view kStagingPrefix = "xmen.staging-";
inline constexpr uint64_t kHeadroom = 64u << 20;
// Media are untrusted. The game has 3.2 GB in 5,400 files, so these bounds never meet a genuine one.
inline constexpr uint64_t kMaxFile = 8ull << 30, kMaxTotal = 24ull << 30, kMaxProgram = 64u << 20;
inline constexpr size_t kMaxEntries = 60'000;
inline constexpr int kMaxDepth = 12, kMaxDiscs = 9;

// Leaves an operation; the public functions turn it into a Result.
struct Failure : std::exception {
    Error code;
    std::string message;
    Failure(Error c, std::string m) : code(c), message(std::move(m)) {}
    const char* what() const noexcept override { return message.c_str(); }
};

struct Context {
    const std::atomic<bool>* cancel = nullptr;
    ProgressFn progress;
    std::function<void(std::string_view)> log;
    DiscFn next_disc;
    void check() const { if (cancel && *cancel) throw Failure(Error::Cancelled, "Cancelled."); }
    void line(std::string_view s) const { if (log) log(s); }
    void report(Stage stage, double fraction, std::string file = {}) const { if (progress) progress({stage, fraction, std::move(file)}); }
};

// ---- names -------------------------------------------------------------------------------------------------
std::string ascii_lower(std::string_view);
std::string base_name(std::string_view path);
std::string folder_of(std::string_view path); // "" or with a '/' at the end
std::string extension_of(std::string_view path); // lower case, without the dot
bool valid_utf8(std::string_view);
// True for absolute paths and any ".." component, with either slash.
bool has_traversal(std::string_view);
// A plain relative path with '/' separators that is safe to create below a directory of ours.
bool is_safe_relative(std::string_view);
std::string latin1_to_utf8(std::string_view);

// ---- hashing and files -------------------------------------------------------------------------------------
enum class Digest { Sha256, Md5 }; // MD5 only to compare with the checksums in InstallShield headers
class Hasher {
public:
    explicit Hasher(Digest = Digest::Sha256);
    ~Hasher();
    Hasher(const Hasher&) = delete;
    Hasher& operator=(const Hasher&) = delete;
    void add(std::span<const uint8_t>);
    std::string hex();
private:
    void* context_;
};
struct FileHash { std::string digest; uint64_t size = 0; };
using BytesFn = std::function<void(uint64_t)>;
using Sink = std::function<void(std::span<const uint8_t>)>;
std::string sha256_text(std::string_view);
// nullopt with errno set on I/O errors, with errno == ECANCELED when cancelled.
std::optional<FileHash> hash_file(const fs::path&, const std::atomic<bool>* cancel = nullptr, const BytesFn& on_bytes = {});
// Creates `to` (never follows or replaces anything there) and its parent directories; body gets a sink for the content.
void write_new_file(const fs::path& to, const std::function<void(const Sink&)>& body);
void sync_directory(const fs::path&);
std::string iso_time();
// Free bytes for unprivileged users at path or its nearest existing parent.
uint64_t free_bytes(const fs::path&);
// Test seam for "disk full"; empty = statvfs.
extern std::function<uint64_t(const fs::path&)> free_bytes_override;

// Every plain file below a folder, by lower-case path. Links are left out unless they stay inside the folder.
struct Listed { std::string path; uint64_t size = 0; };
using Listing = std::map<std::string, Listed>;
Listing list_folder(const fs::path&);

// ---- known originals ---------------------------------------------------------------------------------------
struct FileEntry { std::string path; uint64_t size = 0; std::string digest; };
struct KnownFile { std::string_view path; uint64_t size; std::string_view digest; };
struct KnownProgram { std::string_view digest, label; };
struct Catalogue { std::span<const KnownProgram> programs; std::span<const KnownFile> files; /* sorted by lower-case path */ };
const Catalogue& catalogue();
extern const Catalogue* catalogue_override; // test seam: synthetic media cannot have the real hashes
const KnownFile* known_file(std::string_view path); // any case; nullptr when unknown

// Recognised by its hash, or judged by its headers. `head` is the beginning of the file, 4 KiB are enough.
Program judge_program(std::string_view sha256, std::span<const uint8_t> head);
GameVersion version_of_program(std::string_view sha256, std::span<const uint8_t> head); // supported as if the C runtime were there

Resource resource_of(std::string_view path);
bool is_required(Resource);
// Part of the game, going by name and place; keeps out programs and tools that were added to a copy.
bool belongs_to_game(std::string_view path);
std::vector<MissingResource> missing_resources(const std::function<bool(const std::string& lower)>& have);
std::string describe_missing(const std::vector<MissingResource>&); // "films (24 files), manual (1 file)"
// "English" and so on for the text files among the names; all in lower case.
std::vector<std::string> languages_of(const std::function<bool(const std::string& lower)>& have);

// ---- reading media -----------------------------------------------------------------------------------------
class ByteSource {
public:
    virtual ~ByteSource() = default;
    virtual uint64_t size() const = 0;
    virtual void read(uint64_t at, void* to, size_t count) const = 0; // all of it, or a Failure
};
using Source = std::shared_ptr<const ByteSource>;
Source open_file(const fs::path&); // regular file or block device
Source slice(Source, uint64_t at, uint64_t count);
void copy(const ByteSource&, const Sink&, const Context&);
std::vector<uint8_t> read_all(const ByteSource&, uint64_t limit);

struct SectorLayout { uint32_t stride = 2048, header = 0; bool operator==(const SectorLayout&) const = default; };
// Finds the ISO 9660 volume descriptor under every known sector format, whatever the file is called.
std::optional<SectorLayout> detect_sectors(const ByteSource&);
Source user_data(Source raw, SectorLayout); // the 2048 data bytes of each sector

struct TreeFile { std::string path; uint64_t size = 0, at = 0; };
class Tree {
public:
    virtual ~Tree() = default;
    virtual Source open(const TreeFile&) const = 0;
    virtual std::optional<fs::path> native(const TreeFile&) const { return std::nullopt; }
    const TreeFile* find(std::string_view path) const; // ignores ASCII case
    std::vector<TreeFile> files; // every path is_safe_relative
protected:
    void add(TreeFile); // ignores a second spelling of the same name
private:
    std::map<std::string, size_t> index_;
};
std::shared_ptr<Tree> open_iso(Source data);
std::shared_ptr<Tree> open_directory(const fs::path&);

struct CueTrack { int number = 0; std::string mode; size_t file = 0; std::optional<uint32_t> index0; uint32_t index1 = 0; };
struct CueSheet { struct File { std::string name, type; }; std::vector<File> files; std::vector<CueTrack> tracks; };
CueSheet parse_cue(std::string_view text);
struct Extent { uint64_t at = 0, count = 0; };
Extent track_extent(const CueSheet&, size_t track, uint64_t file_size); // where the track lies in its file
uint32_t sector_size(std::string_view mode); // 0 when unknown
bool disc_present(const fs::path& device);

// ---- InstallShield cabinets, versions 6 and later ----------------------------------------------------------
struct CabinetFile {
    std::string path;     // below the game folder
    std::string outside;  // where it lies loose on the disc; empty when it is packed
    std::string md5;      // empty when the header has none
    uint64_t size = 0, packed = 0, at = 0;
    uint16_t flags = 0, volume = 0;
    uint32_t index = 0;
};
class Cabinet {
public:
    using Volumes = std::function<Source(int)>; // dataN.cab; nullptr when missing
    explicit Cabinet(std::span<const uint8_t> header);
    const std::vector<CabinetFile>& files() const { return files_; }
    void extract(const CabinetFile&, const Volumes&, const Sink&, const Context&) const; // checks size and MD5
private:
    std::vector<CabinetFile> files_;
};

// ---- archives and setup programs ---------------------------------------------------------------------------
struct Member { std::string path; uint64_t size = 0; };
bool looks_like_archive(const fs::path&);
std::vector<Member> list_archive(const fs::path&, const Context&); // files only, checked names, without macOS debris
std::vector<uint8_t> read_member(const fs::path&, const std::string& member, size_t limit, const Context&); // its beginning
// Writes the listed members, each to the path `to` gives it, and returns what was written with its SHA-256.
struct Target { Member member; std::string to; };
std::vector<FileEntry> unpack_members(const fs::path&, const std::vector<Target>&, const fs::path& below, Stage, const Context&);

bool looks_like_inno_setup(const fs::path&);
std::vector<Member> list_inno_setup(const fs::path&, const Context&); // names only
void unpack_inno_setup(const fs::path&, const fs::path& to, const Context&);

// ---- media -------------------------------------------------------------------------------------------------
struct Disc { fs::path from; std::shared_ptr<Tree> tree; };
struct Medium {
    MediaInfo info;
    std::vector<Disc> discs;       // of these the first has the setup or the game
    std::string root;              // where the game starts in the names of the tree or the cabinet: "" or "Folder/"
    std::string setup_root;        // where data1.hdr lies
    std::shared_ptr<Cabinet> cabinet;
    fs::path archive;              // the game's files lie packed in here; the tree only lists them
    bool temporary = false;        // the tree lies in our scratch directory, so files can be moved instead of copied
    uint64_t scratch_bytes = 0;    // what has to be unpacked there first
    bool unseen = false;           // disc images in an archive that was only listed: nothing is known about them yet
};
// Throws Failure. Without a scratch directory archives and setup programs are only listed, which is enough for info.
Medium open_medium(const fs::path&, const Context&, const fs::path& scratch = {}, const std::vector<fs::path>& more_discs = {});
struct Item {
    std::string path;              // below the game folder
    uint64_t size = 0;
    const CabinetFile* packed = nullptr; // into the medium's cabinet
    std::string loose;             // or: the name on the discs or in the archive
    std::string md5;
};
// Everything of the game that the medium can deliver.
std::vector<Item> items_of(const Medium&);
// Writes them below `to` with their hashes. What the game can do without is left out when the medium is damaged there.
std::vector<FileEntry> write_items(Medium&, std::vector<Item>, const fs::path& to, std::vector<std::string>& notes, const Context&);

// ---- manifest and registry --------------------------------------------------------------------------------
struct Manifest {
    std::string id, imported_at, tool_version;
    GameVersion version;
    std::string source_kind, source_path;
    uint64_t source_bytes = 0;
    std::vector<FileEntry> files;
};
std::string to_json(const Manifest&);
std::optional<Manifest> load_manifest(const fs::path& game_dir);

struct Registry { std::vector<std::string> import_roots, directories; }; // absolute paths
Registry load_registry(const Paths&);
bool save_registry(const Paths&, const Registry&);

// ---- installations -----------------------------------------------------------------------------------------
Installation describe(const Paths&, const fs::path& game_dir);
bool is_game_folder(const fs::path&); // has the program and its data
} // namespace xmn::installer::detail
