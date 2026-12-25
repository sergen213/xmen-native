#include "zge/files.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/text.h"
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
enum Work : uint32_t { WorkExists = 8, WorkClose = 12, WorkRead = 13, WorkSeek = 15, WorkSize = 17 };
template <class T> uint32_t word(T v) { if constexpr (std::is_pointer_v<T>) return guest::to_guest(v); else return uint32_t(v); }
// Gives the work to the thread that reads files. False: do it here.
template <class... A> bool later(Work kind, addr done, A... args) {
    if (!done) return false;
    const port::Temporary<addr> place;
    *place = done;
    const uint32_t a[4] = {word(args)...};
    return original::queue_file_work(kind, &*place, a[0], a[1], a[2], a[3]) != 0;
}
void set_error(const char* text) {                      // only when somebody wants to know
    char* const last = ptr<char>(original::kFileError);
    if (*last && std::strlen(text) < 63) copy_text(last, text);
}
} // namespace
uint32_t read(File* f, void* to, uint32_t bytes, addr done) {
    if (!bytes) return 0;
    if (later(WorkRead, done, f, to, bytes, done)) return bytes;
    const uint32_t count = f->system->read(f, to, bytes, done);
    f->position += count;
    ref<uint32_t>(original::kBytesRead) += count;
    return count;
}
int seek(File* f, int32_t to, uint32_t origin, addr done) {
    const uint32_t position = origin == 0 ? uint32_t(to) : origin == 1 ? f->position + uint32_t(to) : origin == 2 ? ~0u : 0;
    if (later(WorkSeek, done, f, to, origin, done)) return 1;
    f->position = position;
    return f->system->seek(f, to, origin, done);
}
int size(File* f, uint32_t* to, addr done) { return later(WorkSize, done, f, to, done) ? 1 : f->system->size(f, to, done); }
int close(File* f, addr done) {
    if (later(WorkClose, done, f, done)) return 1;
    if (!f->system->close(f, done)) { set_error("Error when trying to close file through device."); return 0; }
    give_back(ptr<Pool>(ref<addr>(original::kFilePool)), f);
    return 1;
}
File* open(const char* path, uint32_t mode) { return static_cast<File*>(original::open_file(path, mode, 0)); }
FileSystem* system_of(const char* path) {
    if (std::strlen(path) >= 4) {
        const auto* const systems = ptr<Ptr<FileSystem>>(original::kFileSystems);
        for (uint32_t i = 0; i < ref<uint32_t>(original::kFileSystemCount); ++i) {
            const char* const name = systems[i]->name(systems[i].get());
            if (name && std::strncmp(path, name, 4) == 0) return systems[i].get(); // all names have four letters
        }
    }
    return ptr<FileSystem>(ref<addr>(original::kUsualFileSystem));
}
const char* path_in_system(const char* path, Ptr<FileSystem>* system) {
    FileSystem* const s = system_of(path);
    *system = ptr_to(s);
    const char* const name = s->name(s);
    if (!name) return nullptr;
    char* const to = ptr<char>(original::kPathInSystem);
    return copy_text(to, std::strncmp(path, name, 4) == 0 && path[4] == ':' ? path + 5 : path);
}
int exists(const char* path, int32_t* to, addr done) {
    if (later(WorkExists, done, path, to, done)) return 1;
    const port::Temporary<Ptr<FileSystem>> system;
    const char* const inside = path_in_system(path, &*system);
    return (*system)->exists(system->get(), inside, to, done);
}
File* open_memory(const void* data, uint32_t bytes) {
    const auto* const systems = ptr<Ptr<FileSystem>>(original::kFileSystems);
    auto& memory = ref<Ptr<FileSystem>>(original::kMemorySystem);
    for (uint32_t i = 0; i < ref<uint32_t>(original::kFileSystemCount); ++i) if (std::strcmp(systems[i]->name(systems[i].get()), "rd00") == 0) { memory = systems[i]; break; }
    struct Place { addr values[2]; addr names[2]; };
    const port::Temporary<Place> place;
    *place = {{guest::to_guest(data), bytes}, {original::kNameAddress, original::kNameSize}};
    return open(memory->describe(memory.get(), 2, reinterpret_cast<const Ptr<const char>*>(place->names), place->values), 3);
}
namespace {
template <class Allocate> void* load(const char* path, uint32_t* bytes, Allocate allocate) {
    File* const f = open(path, 1);
    if (!f) return nullptr;
    const port::Temporary<uint32_t> length;
    void* data = nullptr;
    if (size(f, &*length) == 1 && *length && (data = allocate(engine_heap(), *length))) {
        const uint32_t count = read(f, data, *length);
        if (count != *length) { engine_heap().release(data); data = nullptr; }
        else if (bytes) *bytes = count;
    }
    close(f);
    return data;
}
} // namespace
void* load_file(const char* path, uint32_t* bytes) { return load(path, bytes, [](Heap& h, uint32_t n) { return h.allocate(16, n); }); }
void* load_file_high(const char* path, uint32_t* bytes) { return load(path, bytes, [](Heap& h, uint32_t n) { return h.allocate_high(16, n); }); }
int number_in_header(const char* path) {
    File* const f = open(path, 1);
    if (!f) return 0;
    struct Header { int32_t numbers[4]; };
    const port::Temporary<Header> header;
    const bool whole = read(f, &*header, sizeof(Header)) == sizeof(Header);
    close(f);
    return whole ? header->numbers[2] - 4 : 0;
}
char* read_line(File* f, char* to, uint32_t room) {
    if (!room) return nullptr;
    char* at = to;
    for (char c = 0; c != '\n' && --room;) {
        if (read(f, at, 1) != 1) break;
        c = *at++;
    }
    *at = 0;
    return *to ? to : nullptr;
}

// ---- paths -----------------------------------------------------------------------------------------------------------
namespace {
constexpr size_t kLongest = 128;
// Behind the last character that is wanted; the start if there is none.
template <class Is> const char* behind_last(const char* path, Is is) {
    const char* p = path + std::strlen(path);
    while (p != path && !is(p[-1])) --p;
    return p;
}
bool is_slash(char c) { return c == '\\' || c == '/'; }
} // namespace
char* folder_of(char* to, const char* path) {
    if (!path || std::strlen(path) >= kLongest) return nullptr;
    const auto length = size_t(behind_last(path, is_slash) - path);
    std::memcpy(to, path, length);
    to[length] = 0;
    return to;
}
char* extension_of(char* to, const char* path) {
    if (!path || std::strlen(path) >= kLongest) return nullptr;
    const char* const from = behind_last(path, [](char c) { return c == '.'; });
    return std::strlen(from) < 4 ? copy_text(to, from) : nullptr;
}
char* base_name_of(char* to, const char* path) {
    if (!path || std::strlen(path) >= kLongest) return nullptr;
    copy_text(to, behind_last(path, is_slash));
    if (char* const dot = std::strrchr(to, '.')) *dot = 0;
    return to;
}
} // namespace xmn::zge
