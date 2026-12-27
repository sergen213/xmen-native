// Folders of the player.
#include "menus/original_program.h"
#include <cstdio>
#include <cstring>

namespace xmn::menus::program {
bool make_folders(const char* path) {
    constexpr int32_t kMissing = 2;
    const port::Temporary<std::array<char, 0x104>> part;
    std::snprintf(part->data(), part->size(), "%s", path);
    for (char* c = part->data(); *c; ++c)
        if (*c == '\\') {
            *c = 0;
            original::c_make_folder(part->data());
            *c = '\\';
        }
    original::c_make_folder(part->data());
    const port::Temporary<input::original::FileState> state;
    return !original::c_stat(path, &*state) || *original::c_error() != kMissing;
}
bool folder_of_player(const char* name, const char* otherwise, char* to, uint32_t room) {
    constexpr uint32_t kDocuments = 5;
    using Path = std::array<char, 0x104>;
    const port::Temporary<Path> path, documents;
    documents->front() = 0;
    if (original::call_windows<uint32_t>(original::kSystemFolder, path->data(), uint32_t(path->size()))) {
        std::strcat(path->data(), "\\shell32.dll");
        if (const addr library = original::call_windows<addr>(original::kLoadLibrary, path->data())) {
            const addr find = original::call_windows<addr>(original::kFunctionOfLibrary, library, static_cast<const char*>(original::kFolderFunction));
            if (find && port::Original<int32_t(addr, uint32_t, addr, uint32_t, char*)>::call(find, port::Convention::Stdcall, 0u, kDocuments, 0u, 0u, documents->data()) >= 0) {
                char all[0x208];
                if (uint32_t(std::snprintf(all, sizeof all, "%s\\%s", documents->data(), name)) >= room) return false;
                std::strcpy(to, all);
            }
            original::call_windows<int32_t>(original::kFreeLibrary, library);
        }
    }
    if (documents->front()) return true;
    if (std::strlen(otherwise) >= room) return false;
    std::strcpy(to, otherwise);
    return true;
}
} // namespace xmn::menus::program
