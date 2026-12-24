#pragma once
// The user's installation, read only: its files and what is inside its archives.
#include "common/describe.h"
#include "editor/write.h"

#include <filesystem>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace xmn::editor {
namespace fs = std::filesystem;
using tools::Kind;

// Bytes with whatever keeps them alive.
struct Data {
    std::shared_ptr<const void> owner;
    Bytes bytes;

    static Data of(Blob blob) {
        auto shared = std::make_shared<const Blob>(std::move(blob));
        return {shared, *shared};
    }
};

struct LevelInfo {
    std::string name;   // as the game's command line wants it: "Alk.AlkWOB"
    std::string folder; // "assets/levels/Alk/AlkWOB"
    int mission = -1;   // position in the campaign from 0; 28 to 30: Danger Room; -1: a level that the menus do not reach
};

class Library {
public:
    struct Item {
        std::string path; // below the folder of the game with '/', entries of archives as "assets/npc.zal|Name"
        Kind kind = Kind::Unknown;
        std::uint64_t size = 0;
        std::int32_t archive = -1; // index of the item of the archive
        std::uint32_t entry = 0;
    };

    static Result<std::shared_ptr<const Library>> open(const fs::path& game_dir);

    const fs::path& root() const { return root_; }
    const std::vector<Item>& items() const { return items_; } // an archive is followed by its entries
    const Item* find(std::string_view path) const;            // ignores case, takes '\' too
    Result<Data> load(std::string_view path) const;
    Result<Data> load(const Item&) const;

    const std::vector<LevelInfo>& levels() const { return levels_; } // the campaign first
    const LevelInfo* find_level(std::string_view name) const;        // by either form of the name or by the stage alone

    // Names for hashes, with those of the folder of this file.
    std::string name_of(std::uint32_t id, std::string_view path = {}) const;

private:
    fs::path root_;
    std::vector<Item> items_;
    std::vector<LevelInfo> levels_;
    std::unordered_map<std::string, std::size_t> index_;
    mutable std::mutex mutex_; // below
    mutable tools::Names names_;
    struct OpenArchive {
        Data data;
        formats::Archive directory;
    };
    mutable std::unordered_map<std::int32_t, std::shared_ptr<const OpenArchive>> archives_;
    Result<std::shared_ptr<const OpenArchive>> archive(std::int32_t item) const;
};

std::string lower(std::string_view);
std::string normal_path(std::string_view); // lower case with '/'
std::string file_part(std::string_view path);   // without the entry
std::string folder_part(std::string_view path); // up to the last '/', without it
std::string leaf_part(std::string_view path);   // name of the file or entry
} // namespace xmn::editor
