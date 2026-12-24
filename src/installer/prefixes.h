#pragma once
#include <filesystem>
#include <vector>

namespace xmn::installer {
// Folders with a drive_c that Wine, Steam, Lutris, Bottles and Heroic use on this computer, each once.
std::vector<std::filesystem::path> wine_prefixes();
} // namespace xmn::installer
