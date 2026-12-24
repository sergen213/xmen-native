#pragma once
// Mods: folders below <data>/mods with a mod.json and a folder "files" that mirrors the game's folder. Its files are used
// instead of the game's; the game itself never changes. No Qt.
//
// mod.json: {"id": "my-mod", "name": "My Mod", "version": "1.2", "author": "...", "description": "...",
//            "requires": ["other-mod", {"id": "base", "version": "2.0"}], "conflicts": ["old-mod"], "native": "0.1"}
// Only id is needed; versions are the lowest that will do, "native" is that of xmen-native.
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>
#include "core/config.h"
#include "core/paths.h"

namespace xmn::mods {
struct Need { std::string id, version; };
struct Mod {
    std::string id, name, version, author, description, native;
    std::vector<Need> needs;
    std::vector<std::string> conflicts;
    std::filesystem::path folder;
    std::vector<std::string> files; // below "files", lower case, sorted
    uint64_t bytes = 0;
    std::string problem;            // why it cannot be used at all
};
struct Entry { std::string id; bool enabled = false; bool operator==(const Entry&) const = default; };
using Profile = std::vector<Entry>; // load order: of two mods with the same file the later one wins
struct State {                      // <config>/mods.json
    std::string active = "default";
    std::map<std::string, Profile> profiles{{"default", {}}};
    Profile& profile() { return profiles[active]; }
};
// Why an enabled mod is left out, except WrongOrder, which is only a hint.
struct Issue { enum class Kind { Unusable, NeedsMissing, NeedsDisabled, NeedsNewer, NeedsNative, Conflict, WrongOrder } kind; std::string id, other; };
struct Overlap { std::string file; std::vector<std::string> ids; /* the last one wins */ };

std::vector<Mod> list(const Paths&); // sorted by name
State load_state(const Paths&, const std::vector<Mod>&); // mods without an entry are added at the end, disabled; entries of deleted mods go
bool save_state(const Paths&, const State&);
std::vector<Issue> check(const std::vector<Mod>&, const Profile&);
std::vector<Overlap> overlaps(const std::vector<Mod>&, const Profile&);
void sort_by_needs(const std::vector<Mod>&, Profile&); // moves mods behind what they need, and nothing else
// The folders to look into before the game's, highest priority first. Empty in safe mode (mods_enabled == false).
std::vector<std::filesystem::path> overlays(const Paths&, const Settings&);

struct Result { bool ok = false; std::string message, id; explicit operator bool() const { return ok; } };
// From an archive or folder that has a mod.json at its top or in its only folder. An older version is replaced.
Result install(const Paths&, const std::filesystem::path& from);
Result remove(const Paths&, const std::string& id);
bool version_less(std::string_view a, std::string_view b); // "1.9" < "1.10"
} // namespace xmn::mods
