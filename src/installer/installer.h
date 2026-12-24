#pragma once
// Import of original media and management of installations. No UI and no Qt: the launcher and the command line both use this.
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>
#include "core/paths.h"

namespace xmn::installer {
enum class Program {
    Unknown,      // there is none, or it cannot be read
    Modified,     // recognised: the original changed by third parties, which is the only kind known so far
    Unverified,   // not recognised, but laid out like the recognised ones, so it may work
    Foreign       // laid out differently, for example wrapped by copy protection; cannot be started
};

struct GameVersion {
    std::string id;          // stable: "modified-444ddaa60ee7", "unverified-<12 digits>", "foreign-<12 digits>" or "unknown"
    std::string label;       // for people
    std::string source;      // MediaKind of the import as text, or "directory"
    std::string exe_sha256;
    bool supported = false;  // xmen-native can try to start it: Modified or Unverified, and msvcr71.dll is there
    Program program = Program::Unknown;
};

enum class Error {
    None, NotFound, UnknownMedia /* format not recognised */, NotTheGame, MissingCompanion /* files a CUE sheet names */, MissingDisc,
    MissingTool /* innoextract */, NoSpace, Cancelled, InvalidData, AlreadyImported, Io
};

// ---- resources ---------------------------------------------------------------------------------------------
enum class Resource { Program, GameData, Levels, Audio, Movies, Manual, Leftover /* build files the game never opens */ };
struct MissingResource {
    Resource resource;
    std::vector<std::string> files; // relative to the game folder
    bool required = false;          // the game cannot be played without them
};

// ---- media -------------------------------------------------------------------------------------------------
enum class MediaKind { Unknown, OpticalDrive, DiscImage, CueSheet, Archive, DiscFolder /* mounted or copied disc */, Setup /* loose InstallShield cabinets */, InnoSetup /* setup program, GOG for example */, GameFolder /* installed or extracted game */ };
struct MediaInfo {
    std::filesystem::path path;       // as chosen by the user
    MediaKind kind = MediaKind::Unknown;
    MediaKind inside = MediaKind::Unknown; // for an Archive: what it contains, when that is known already
    Program program = Program::Unknown;    // Unknown also when it is only known after unpacking
    std::string exe_sha256, label;
    std::vector<std::string> languages;    // English names, of the texts found
    std::vector<std::filesystem::path> discs; // every part of a set that was found by its name, `path` included
    std::vector<MissingResource> missing;  // what an import from this medium will lack, as far as it can be seen now
    std::vector<std::string> notes;        // user-readable remarks
    uint64_t media_bytes = 0;
    uint64_t required_bytes = 0;      // free space an import needs, temporary files and headroom included
    std::string error;                // user-readable; empty when usable
    Error code = Error::None;         // category of `error`
};

// ---- installations -----------------------------------------------------------------------------------------
struct ValidationIssue { std::string file; enum class Kind { Missing, WrongSize, Damaged, Unreadable } kind; std::string detail; bool required = true; /* see MissingResource */ };
struct Validation {
    bool ok = false;                      // every imported file is intact; says nothing about parts that were never imported
    bool complete = false;                // ok and nothing of the known installation is missing
    GameVersion version;
    std::vector<ValidationIssue> issues;
    std::vector<MissingResource> missing; // compared with the known installation
    std::vector<std::string> additional;  // files that are neither known nor in the import record, sorted; only a remark
    uint64_t checked_files = 0, checked_bytes = 0;
};

struct Installation {
    std::string id;                    // directory name below Paths::installs(), or a hash of an external path
    std::filesystem::path game_dir;    // contains Xmen.exe
    GameVersion version;
    bool managed = false;              // imported by us (has a manifest) rather than referenced in place
    std::string imported_at;           // ISO 8601
    std::filesystem::path media;       // what it was imported from; may be gone
    std::vector<MissingResource> missing; // by presence only; empty for a complete installation
    uint64_t bytes = 0;
};

enum class Stage { Inspect, CheckSpace, Unpack /* archive or setup to a temporary folder */, Extract, Verify, Commit, Done };
struct Progress { Stage stage; double fraction = 0; std::string current_file; };
using ProgressFn = std::function<void(const Progress&)>;

// A further disc of a set is needed. Called on the thread of the import; it may block. Returns where the disc is (drive,
// image or folder; the same drive again after changing the disc), or nothing to give up.
struct DiscRequest { int number; std::string wanted /* a file that is on it */; std::string problem /* why the last answer did not help */; };
using DiscFn = std::function<std::optional<std::filesystem::path>(const DiscRequest&)>;

// A successful import can be incomplete: look at installation->missing, `message` says it too.
struct Result { Error error = Error::None; std::string message; std::optional<Installation> installation; explicit operator bool() const { return error == Error::None; } };

struct ImportRequest {
    std::filesystem::path media;                    // device, file or folder; the kind is detected from the content
    std::filesystem::path destination_root;         // empty = Paths::installs(); the game goes into a folder below it
    std::vector<std::filesystem::path> discs;       // further discs of the set, besides those found by their names
    DiscFn next_disc;                               // empty = a missing disc is an error
    bool replace = false;                           // import again over an existing import; files the player added stay
};

// Reads headers and small files only and never writes. An archive is listed, not unpacked, so not everything may be known.
MediaInfo inspect(const std::filesystem::path& media);
// Optical drives and mounted discs that hold the game right now.
std::vector<MediaInfo> detect_media();
// Extracts into <destination_root>/xmen.staging-<random>, writes manifest.json, then renames into place as
// <destination_root>/xmen. Blocking: callers run it on a worker thread; `cancel` is honoured within about 0.1 s until
// the final rename. An existing equal import returns AlreadyImported with `installation` set, unless request.replace.
// The media are only read.
Result import_media(const Paths&, const ImportRequest&, const ProgressFn&, const std::atomic<bool>& cancel);
// Restores what validation reports as bad, and nothing else. Refuses installations that are only referenced in place
// (managed == false): those are read-only to us.
Result repair(const Paths&, const Installation&, const std::filesystem::path& media, const ProgressFn&, const std::atomic<bool>& cancel, const DiscFn& = {});
// Moves an import below another folder, checked on the way. The old one is deleted when the new one is complete.
Result move_installation(const Paths&, const Installation&, const std::filesystem::path& destination_root, const ProgressFn&, const std::atomic<bool>& cancel);
// Deletes an import; an installation used in place is only forgotten.
Result remove_installation(const Paths&, const Installation&);

// Never writes. full_hash == false checks presence, size and readability, and the content of the program only.
Validation validate(const std::filesystem::path& game_dir, bool full_hash, const ProgressFn& = {}, const std::atomic<bool>* cancel = nullptr);
GameVersion identify(const std::filesystem::path& game_dir);
// Imported ones (default and custom destinations) and registered directories that are reachable right now.
std::vector<Installation> list_installations(const Paths&);
std::vector<Installation> detect_external();          // Steam/Proton, Lutris, Bottles, Heroic and Wine prefixes; not registered yet
// Remembers an existing installation in place, without writing to it. Registering twice is not an error.
Result register_directory(const Paths&, const std::filesystem::path& game_dir);
// Deletes what interrupted imports left behind; true if there was anything. Safe at every start: a staging
// directory in use by a running import is locked and skipped.
bool remove_stale_staging(const Paths&);

// English names for messages and reports; the launcher translates the enums itself.
std::string_view to_string(Resource);
std::string_view to_string(MediaKind);
} // namespace xmn::installer
