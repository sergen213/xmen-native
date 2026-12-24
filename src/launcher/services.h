#pragma once
#include <functional>
#include "core/paths.h"
#include "installer/installer.h"

namespace xmn::launcher {
// The installer functions as values, so tests can run every wizard state without original media.
struct InstallerApi {
    using Cancel = std::atomic<bool>;
    std::function<installer::MediaInfo(const std::filesystem::path& media)> inspect;
    std::function<std::vector<installer::MediaInfo>()> detect_media;
    std::function<installer::Result(const Paths&, const installer::ImportRequest&, const installer::ProgressFn&, const Cancel&)> import_media;
    std::function<installer::Result(const Paths&, const installer::Installation&, const std::filesystem::path& media, const installer::ProgressFn&, const Cancel&, const installer::DiscFn&)> repair;
    std::function<installer::Result(const Paths&, const installer::Installation&, const std::filesystem::path& destination_root, const installer::ProgressFn&, const Cancel&)> move;
    std::function<installer::Result(const Paths&, const installer::Installation&)> remove;
    std::function<installer::Validation(const std::filesystem::path& game_dir, bool full_hash, const installer::ProgressFn&, const Cancel*)> validate;
    std::function<std::vector<installer::Installation>(const Paths&)> list_installations;
    std::function<std::vector<installer::Installation>()> detect_external;
    std::function<installer::Result(const Paths&, const std::filesystem::path& game_dir)> register_directory;
};

struct Services {
    Paths paths;
    InstallerApi installer;
    std::filesystem::path game_binary; // xmen-native
    std::vector<std::string> directory_arguments; // --config-dir and --data-dir as given to the launcher; for every run of the game
};
} // namespace xmn::launcher
