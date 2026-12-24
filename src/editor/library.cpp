#include "editor/library.h"

#include <algorithm>
#include <atomic>
#include <thread>

namespace xmn::editor {
using namespace formats;
namespace {
// The order of the campaign, from the mission table of the program (docs/engine.md); then the Danger Room.
constexpr const char* campaign[] = {
    "Statue.StatueB", "Statue.StatueA", "Alk.AlkNCA", "Alk.AlkNCE", "Alk.AlkWOB", "Alk.AlkWOC", "Alk.AlkWOF", "Alk.AlkWOD",
    "Alk.AlkNCC", "Alk.AlkNCD", "Nuclear.NuclearA", "Nuclear.NuclearB", "Nuclear.NuclearD", "Samurai.SamuraiA", "Samurai.SamuraiC",
    "Bridge.BridgeA", "Bridge.BridgeB", "Samurai.SamuraiB", "Samurai.SamuraiE", "Samurai.SamuraiF", "Chase.ChaseA", "Chase.ChaseAB",
    "Chase.ChaseBB", "MMold.MMoldWOA", "MMold.MMoldNCA", "MMold.MMoldIMA", "MMold.MMoldNCB", "MMold.MMoldWOB", "Danger.DangerE",
    "Danger.DangerA", "Danger.DangerC"};
} // namespace

std::string lower(std::string_view text) {
    std::string out(text);
    for (char& c : out)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    return out;
}
std::string normal_path(std::string_view path) {
    std::string out = lower(path);
    std::ranges::replace(out, '\\', '/');
    return out;
}
std::string file_part(std::string_view path) { return std::string(path.substr(0, path.find('|'))); }
std::string folder_part(std::string_view path) {
    path = path.substr(0, path.find('|'));
    const auto slash = path.rfind('/');
    return std::string(slash == path.npos ? std::string_view{} : path.substr(0, slash));
}
std::string leaf_part(std::string_view path) {
    if (const auto bar = path.find('|'); bar != path.npos) return std::string(path.substr(bar + 1));
    return std::string(path.substr(path.rfind('/') + 1));
}

Result<std::shared_ptr<const Library>> Library::open(const fs::path& game_dir) {
    std::error_code error;
    auto library = std::make_shared<Library>();
    library->root_ = fs::canonical(game_dir, error);
    if (error || !fs::is_directory(library->root_ / "assets", error)) return fail("{} is not the folder of the game: it has no folder \"assets\"", game_dir.string());
    std::vector<Item> files;
    for (fs::recursive_directory_iterator it(library->root_, fs::directory_options::skip_permission_denied, error), end; it != end; it.increment(error)) {
        if (error) return fail("{}: {}", game_dir.string(), error.message());
        if (!it->is_regular_file(error)) continue;
        files.push_back({it->path().lexically_relative(library->root_).generic_string(), Kind::Unknown, it->file_size(error), -1, 0});
    }
    std::ranges::sort(files, {}, [](const Item& i) { return normal_path(i.path); });

    // The first bytes of 5,600 files and all entries of 161 archives.
    std::vector<std::vector<Item>> entries(files.size());
    std::atomic<std::size_t> next{0};
    const auto work = [&] {
        for (std::size_t i; (i = next.fetch_add(1)) < files.size();) {
            const auto data = tools::MappedFile::open(library->root_ / files[i].path);
            if (!data) continue;
            files[i].kind = tools::identify(data->bytes(), files[i].path);
            if (files[i].kind != Kind::Archive) continue;
            const auto archive = read_archive(data->bytes());
            if (!archive) continue;
            for (std::uint32_t e = 0; e < archive->entries.size(); ++e) {
                const auto& entry = archive->entries[e];
                Item item{files[i].path + "|" + (entry.name.empty() ? std::format("{:08x}", entry.id) : tools::utf8(entry.name)), Kind::Unknown, entry.size, 0, e};
                if (const auto content = read_entry(data->bytes(), *archive, entry)) item.kind = tools::identify(*content, entry.name);
                entries[i].push_back(std::move(item));
            }
        }
    };
    {
        std::vector<std::jthread> threads;
        for (unsigned i = 0; i < std::clamp(std::thread::hardware_concurrency(), 1u, 6u); ++i) threads.emplace_back(work);
    }
    for (std::size_t i = 0; i < files.size(); ++i) {
        const auto archive = static_cast<std::int32_t>(library->items_.size());
        library->items_.push_back(std::move(files[i]));
        for (auto& entry : entries[i]) {
            entry.archive = archive;
            library->items_.push_back(std::move(entry));
        }
    }
    for (std::size_t i = 0; i < library->items_.size(); ++i) {
        const auto& item = library->items_[i];
        library->index_.try_emplace(normal_path(item.path), i);
        // A stage is a folder with a scene of the same name: levels/Mission/Stage/Stage.zit.
        if (item.kind != Kind::Scene || !normal_path(item.path).starts_with("assets/levels/")) continue;
        const std::string folder = folder_part(item.path), stage = folder.substr(folder.rfind('/') + 1), above = folder_part(folder);
        if (lower(leaf_part(item.path)) != lower(stage) + ".zit") continue;
        library->levels_.push_back({above.substr(above.rfind('/') + 1) + "." + stage, folder, -1});
    }
    for (auto& level : library->levels_)
        for (int i = 0; i < int(std::size(campaign)); ++i)
            if (lower(level.name) == lower(campaign[i])) level.mission = i;
    std::ranges::stable_sort(library->levels_, {}, [](const LevelInfo& l) { return std::pair(l.mission < 0 ? 1000 : l.mission, lower(l.name)); });
    return library;
}

const Library::Item* Library::find(std::string_view path) const {
    const auto it = index_.find(normal_path(path));
    return it == index_.end() ? nullptr : &items_[it->second];
}

const LevelInfo* Library::find_level(std::string_view name) const {
    const std::string wanted = normal_path(name);
    for (const auto& level : levels_)
        if (lower(level.name) == wanted || normal_path(level.folder) == wanted) return &level;
    for (const auto& level : levels_)
        if (lower(level.name.substr(level.name.find('.') + 1)) == wanted) return &level;
    return nullptr;
}

Result<std::shared_ptr<const Library::OpenArchive>> Library::archive(std::int32_t item) const {
    {
        const std::lock_guard lock(mutex_);
        if (const auto it = archives_.find(item); it != archives_.end()) return it->second;
    }
    auto data = load(items_[static_cast<std::size_t>(item)]);
    if (!data) return std::unexpected(data.error());
    auto directory = read_archive(data->bytes);
    if (!directory) return std::unexpected(directory.error());
    auto open = std::make_shared<const OpenArchive>(std::move(*data), std::move(*directory));
    const std::lock_guard lock(mutex_);
    return archives_.emplace(item, std::move(open)).first->second;
}

Result<Data> Library::load(std::string_view path) const {
    const Item* item = find(path);
    if (!item) return fail("{} is not in the installation", path);
    return load(*item);
}

Result<Data> Library::load(const Item& item) const {
    if (item.archive < 0) {
        auto file = tools::MappedFile::open(root_ / item.path);
        if (!file) return fail("{}: {}", item.path, file.error());
        auto shared = std::make_shared<const tools::MappedFile>(std::move(*file));
        return Data{shared, shared->bytes()};
    }
    const auto open = archive(item.archive);
    if (!open) return std::unexpected(open.error());
    auto content = read_entry((*open)->data.bytes, (*open)->directory, (*open)->directory.entries[item.entry]);
    if (!content) return fail("{}: {}", item.path, content.error());
    return Data::of(std::move(*content));
}

std::string Library::name_of(std::uint32_t id, std::string_view path) const {
    const std::lock_guard lock(mutex_);
    if (!path.empty()) names_.add_folder_of(root_ / file_part(path));
    return names_(id);
}
} // namespace xmn::editor
