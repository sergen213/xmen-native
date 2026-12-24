#pragma once
// Saved games and settings of the original: finding, checking, copying. No Qt.
//
// `documents` always means the folder that stands for "Documents/Activision/X-Men The Official Game": Settings::save_dir, or
// Paths::saves(). The game uses the first folder in it whose name does not start with a dot, so nothing but "Save" may lie there.
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>
#include "core/paths.h"

namespace xmn::saves {
struct SaveSet {
    std::filesystem::path folder;        // holds Data.Dat
    std::vector<std::string> profiles;   // names of the used places, of four
    std::string changed;                 // ISO 8601, UTC
    uint64_t bytes = 0;
    std::string problem;                 // why the game could not load it; empty when it looks good
};
struct Result { bool ok = false; std::string message; std::filesystem::path path; explicit operator bool() const { return ok; } };

// The set in this folder or in its "Save" folder; without files `folder` is empty.
SaveSet look(const std::filesystem::path& folder);
// In the user folders of Wine and Proton prefixes.
std::vector<SaveSet> detect_external();

// From a folder, a Data.Dat or an archive. What was there becomes a backup first. All changes fail while the game is running.
Result import_saves(const Paths&, const std::filesystem::path& documents, const std::filesystem::path& from);
Result export_saves(const std::filesystem::path& documents, const std::filesystem::path& to_zip);

Result make_backup(const Paths&, const std::filesystem::path& documents);
std::vector<SaveSet> list_backups(const Paths&); // newest first; below <data>/save-backups
Result restore_backup(const Paths&, const std::filesystem::path& documents, const std::filesystem::path& backup);
Result remove_backup(const Paths&, const std::filesystem::path& backup);

// The settings the original keeps in the registry, from Wine's user.reg or a file made with regedit. They end up in
// registry_file(), which is in the format of regedit too.
std::filesystem::path registry_file(const Paths&);
Result import_registry(const Paths&, const std::filesystem::path& from);
} // namespace xmn::saves
