// Folders of the player.
#include "menus/original_program.h"
#include "zge/original.h"
#include "menus/program.h"
#include "zge/memory.h"
#include <algorithm>
#include <cstdio>
#include <string>
#include <cstring>

namespace xmn::menus::program {
bool find_file(const char* path, uint32_t* bytes) {
    struct FindData { uint32_t attributes, times[6], size_high, size_low, reserved[2]; char name[260], short_name[16]; };
    const port::Temporary<FindData> found;
    const addr search = original::call_windows<addr>(original::kFindFile, path, &*found);
    if (search == addr(-1)) return false;
    *bytes = found->size_low;
    original::call_windows<uint32_t>(original::kEndFind, search);
    return true;
}
bool make_folders(const char* path) {
    const port::Temporary<std::array<char, 0x104>> part;
    std::snprintf(part->data(), part->size(), "%s", path);
    for (char* c = part->data(); *c; ++c)
        if (*c == '\\') {
            *c = 0;
            original::call_windows<uint32_t>(original::kCreateFolder, static_cast<const char*>(part->data()), 0u);
            *c = '\\';
        }
    original::call_windows<uint32_t>(original::kCreateFolder, static_cast<const char*>(part->data()), 0u);
    uint32_t bytes = 0;
    return find_file(path, &bytes);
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
void* allocate_for_library(uint32_t bytes) { return zge::c_malloc(bytes); }
void decode(char* text, const char* key, uint32_t bytes) {
    if (!text || !key) return;
    for (const char* k = key; bytes; --bytes, ++text) {
        *text = char(*text ^ *k);
        if (!*++k) k = key;
    }
}

namespace {
using Path = std::array<char, 0x104>;
using WideName = std::array<char16_t, 0x40>;
constexpr uint32_t kNoSearch = ~0u;
// mbstowcs and wcstombs of the "C" locale: a byte is a character. At most `room` characters, the closing 0 among them.
void widen(char16_t* to, const char* from, size_t room) {
    for (size_t i = 0; i < room; ++i)
        if (!(to[i] = char16_t(uint8_t(from[i])))) break;
}
void narrow_to(char* to, const char16_t* from, size_t room) {
    for (size_t i = 0; i < room && from[i] <= 255; ++i)
        if (!(to[i] = char(from[i]))) break;
}
// The texts one behind the other. As in the original nothing asks whether they fit.
template <class... Texts> void join(char* to, const char* first, Texts... more) {
    std::strcpy(to, first);
    (std::strcat(to, more), ...);
}
// The name of a save as the files have it; "_data" if it has none.
void name_of_save(const char16_t* name, WideName* to) {
    if (const size_t length = std::char_traits<char16_t>::length(name)) std::copy_n(name, length + 1, to->data());
    else widen(to->data(), static_cast<const char*>(original::kNameOfNoSave), 6); // "_data"
}
void folder_of_saves(Path* to) {
    to->front() = 0;
    folder_of_player(original::games_folder(), original::saves_folder(), to->data(), uint32_t(to->size()));
}
}
void set_save_folders(const char* games, const char* saves) {
    std::strcpy(original::games_folder(), games);
    std::strcpy(original::saves_folder(), saves);
}
addr find_first_save(uint32_t, FoundSave* found) {
    const port::Temporary<Path> folder, pattern;
    folder_of_saves(&*folder);
    join(pattern->data(), folder->data(), "*");
    const addr search = original::call_windows<addr>(original::kFindFile, static_cast<const char*>(pattern->data()), found);
    if (search == kNoSearch) return kNoSearch;
    while (found->file[0] == '.')
        if (!original::call_windows<uint32_t>(original::kFindNextFile, search, found)) return kNoSearch; // the search stays open
    widen(found->name, found->file, std::strlen(found->file) + 1);
    char in_folder[sizeof(Path) + sizeof found->file + 1];
    join(in_folder, folder->data(), found->file, "\\");
    std::strcpy(found->folder, in_folder);
    return search;
}
uint32_t close_save_search(addr search) { return original::call_windows<uint32_t>(original::kEndFind, search); }
uint32_t create_save(uint32_t, const char16_t* name, uint32_t, uint32_t, char* to) {
    const port::Temporary<WideName> wide;
    name_of_save(name, &*wide);
    const port::Temporary<Path> folder;
    folder_of_saves(&*folder);
    std::strcat(folder->data(), original::saves_folder());
    make_folders(folder->data());
    std::strcat(folder->data(), "\\");
    std::strcpy(to, folder->data());                       // without the name of the save
    return 0;
}
uint32_t delete_save(uint32_t, const char16_t* name) {
    const port::Temporary<WideName> wide;
    name_of_save(name, &*wide);
    const port::Temporary<Path> folder, narrow, path, pattern, file;
    folder_of_saves(&*folder);
    narrow->front() = 0;
    narrow_to(narrow->data(), wide->data(), std::char_traits<char16_t>::length(wide->data()) + 1);
    join(path->data(), folder->data(), narrow->data());
    if (original::call_windows<uint32_t>(original::kDeleteFile, static_cast<const char*>(path->data()))) return 0;
    join(pattern->data(), path->data(), "\\*");
    const port::Temporary<FoundSave> found;
    const addr search = original::call_windows<addr>(original::kFindFile, static_cast<const char*>(pattern->data()), &*found);
    if (search != kNoSearch) {
        do {
            if (found->file[0] == '.') continue;
            join(file->data(), path->data(), "//", found->file);
            original::call_windows<uint32_t>(original::kDeleteFile, static_cast<const char*>(file->data()));
        } while (original::call_windows<uint32_t>(original::kFindNextFile, search, &*found));
        original::call_windows<uint32_t>(original::kEndFind, search);
        if (original::call_windows<uint32_t>(original::kRemoveDirectory, static_cast<const char*>(path->data()))) return 0;
    }
    return original::call_windows<uint32_t>(original::kLastError);
}
} // namespace xmn::menus::program
