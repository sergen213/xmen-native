#include "zge/windows_files.h"
#include "core/log.h"
#include "zge/memory.h"
#include "zge/original.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace xmn::zge {
namespace {
using guest::addr;
using guest::ref;

// What a function that was given `done` hands to it.
struct Report { addr context, object; uint32_t ok, value; };
void report(const FileDone* done, const void* object, uint32_t ok, uint32_t value) {
    const port::Temporary<Report> r;
    *r = {done->context, guest::to_guest(object), ok, value};
    port::Original<void(Report*)>::call(done->function, port::Convention::Cdecl, &*r);
}

struct Drive {                                          // behind the table of a drive
    uint32_t unknown_00, unknown_04;                    // 1 in the first and the last one
    char folder[0x20];
    char name[6];
    char cache_folder[0x20];
    char extensions[32][4];
    uint8_t extension_count;
    uint8_t unknown_cf;
};
static_assert(sizeof(Drive) == 0xd0 && offsetof(Drive, name) == 0x28 && offsetof(Drive, extensions) == 0x4e && offsetof(Drive, extension_count) == 0xce);
constexpr uint32_t kDriveCount = 12, kTableBytes = 0x58;

struct Overlapped { uint32_t internal, internal_high, offset, offset_high, event; };
Overlapped* overlapped() { return guest::ptr<Overlapped>(original::kOverlapped); }

template <class R, class... A> R windows(addr import, A... args) { return port::Original<R(A...)>::call(ref<addr>(import), port::Convention::Stdcall, args...); }
constexpr uint32_t kFromHere = 1, kFromEnd = 2;
uint32_t move_in(uint32_t handle, uint32_t by, uint32_t origin) { return windows<uint32_t>(original::kSetFilePointer, handle, by, 0u, origin); }
void signal(addr event) { windows<int>(original::kSetEvent, ref<uint32_t>(event)); }

// A read that waits for its data needs a completion routine all the same. The original gives the one of the reads that do not wait; it is
// then called with the next picture and reports whatever read was asked for last, too early or twice. This one does nothing.
addr nothing_to_report() {
    static const addr routine = guest::make_thunk("windows_read_waited_for", [](guest::Call&) {}, 12);
    return routine;
}
} // namespace

int start_windows_files(uint32_t* count) {
    *count = 0;
    if (start_drives() == 1) {
        auto* const systems = reinterpret_cast<addr*>(count + 1);
        for (uint32_t i = 0; i < kDriveCount; ++i, ++*count) systems[*count] = original::kDriveTables + i * kTableBytes;
    }
    return 1;
}

int start_drives() {
    ref<uint32_t>(original::kReadEvent) = windows<uint32_t>(original::kCreateEvent, 0u, 0u, 0u, 0u);
    ref<uint32_t>(original::kIdleEvent) = windows<uint32_t>(original::kCreateEvent, 0u, 0u, 1u, 0u);
    ref<addr>(original::kReadingFile) = 0;
    ref<uint32_t>(original::kReadingUnused) = 0;
    ref<addr>(original::kReadingDone) = 0;
    Drive* const drives = guest::ptr<Drive>(original::kDrives);
    static constexpr char kNames[kDriveCount][5] = {"pcfs", "mu00", "mu01", "mu10", "mu11", "mu20", "mu21", "mu30", "mu31", "titl", "mc00", "util"};
    for (uint32_t i = 0; i < kDriveCount; ++i) std::strcpy(drives[i].name, kNames[i]);
    Drive& first = drives[0];
    first.unknown_00 = first.unknown_04 = 1;
    std::strcpy(first.folder, guest::ptr<const char>(original::kPictureFolder));
    std::strcpy(first.cache_folder, "Z:\\CacheData\\");
    first.extension_count = 1;
    std::strcpy(first.extensions[0], "ZAL");
    for (const char* const extension : {"ZIT", "TXR", "INS", "GEO", "DAT"}) std::strcpy(first.extensions[first.extension_count++], extension);
    std::strcpy(drives[10].folder, "U:\\");
    std::strcpy(drives[9].folder, "T:\\");
    drives[11].unknown_00 = drives[11].unknown_04 = 1;
    std::strcpy(drives[11].folder, "Z:\\");
    ref<uint32_t>(original::kDrivesReady) = 1;
    return 1;
}

int end_windows_files() {
    int closed = 1;
    if (ref<uint32_t>(original::kDrivesReady))          // the second handle is never made, so the second call fails
        closed = windows<int>(original::kCloseHandle, ref<uint32_t>(original::kReadEvent)) && windows<int>(original::kCloseHandle, ref<uint32_t>(original::kOtherEvent));
    ref<uint32_t>(original::kDrivesReady) = 0;
    return closed;
}

const char* drive_name(const FileSystem* system) { return guest::ptr<const char>(ref<addr>(guest::to_guest(system) + 0x54) + offsetof(Drive, name)); }

void report_found_file(int32_t* exists, FileSystem* system, bool found, const FileDone* done, const char* error) {
    if (exists) *exists = found;
    if (!done) return;
    if (!found) set_file_error(error);
    report(done, system, found, found);
}

int find_windows_file(FileSystem* system, const char* path, int32_t* exists, const FileDone* done) {
    constexpr uint32_t kFolder = 0x10, kNone = ~0u;
    const uint32_t attributes = windows<uint32_t>(original::kGetFileAttributes, path);
    if (attributes == kFolder) {                        // only one without any other attribute counts as a folder
        if (exists) *exists = 0;
        if (done) {
            set_file_error("file is a directory");
            report(done, system, 0, 0);
        }
        return 0;
    }
    report_found_file(exists, system, attributes != kNone, done, "");
    return 1;
}

int open_windows_file(File* f, const char* path, uint32_t mode, const FileDone* done) {
    constexpr uint32_t kRead = 0x80000000u, kWrite = 0x40000000u, kShareRead = 1, kNormalSequential = 0x08000080, kInvalid = ~0u;
    static constexpr uint32_t kAccess[4] = {kRead, kRead, kWrite, kRead | kWrite}, kDisposition[4] = {3, 3, 2, 4};
    constexpr size_t kLongestName = 127;                // the original copies the name into 128 bytes
    if (path && ::strnlen(path, kLongestName + 1) > kLongestName) {
        log::error(log::Cat::Filesystem, "the game cannot open a file whose name is longer than {} characters: {}", kLongestName, path);
        static const addr refused = guest::strdup("?"); // no such file: the game takes its own way out
        path = guest::ptr<const char>(refused);
    }
    f->handle = windows<uint32_t>(original::kCreateFile, path, kAccess[mode], kShareRead, 0u, kDisposition[mode], kNormalSequential, 0u);
    if (!done) {
        if (f->handle != kInvalid) return 1;
        set_file_error("fopen() failed.");
        return 0;
    }
    report(done, f, f->handle != kInvalid, f->handle != kInvalid);
    return 1;
}

int close_windows_file(File* f, const FileDone* done) {
    if (!windows<int>(original::kCloseHandle, f->handle)) {
        set_file_error("rwfclose() failed");
        return 0;
    }
    if (done) report(done, f, 1, 1);
    return 1;
}

uint32_t read_windows_file(File* f, void* to, uint32_t bytes, const FileDone* done) {
    constexpr uint32_t kPending = 997;                  // ERROR_IO_PENDING
    if (!(ref<uint32_t>(original::kReadCountSet) & 1)) {
        ref<uint32_t>(original::kReadCountSet) |= 1;
        ref<uint32_t>(original::kReadCount) = bytes;
    }
    ref<uint32_t>(original::kReadingBytes) = bytes;
    ref<uint32_t>(original::kReadingUnused) = 0;
    overlapped()->offset_high = 0;
    ref<addr>(original::kReadingFile) = guest::to_guest(f);
    overlapped()->event = ref<uint32_t>(original::kReadEvent);
    ref<addr>(original::kReadingDone) = guest::to_guest(done);
    overlapped()->offset = move_in(f->handle, 0, kFromHere);
    move_in(f->handle, bytes, kFromHere);               // the position is behind the data at once
    const addr routine = done ? original::kWindowsReadDone : nothing_to_report();
    if (!windows<int>(original::kReadFileEx, f->handle, to, bytes, overlapped(), routine) && windows<uint32_t>(original::kLastError) != kPending) {
        signal(original::kIdleEvent);
        return 0;
    }
    if (done) return ref<uint32_t>(original::kReadCount);
    windows<int>(original::kGetOverlappedResult, f->handle, overlapped(), guest::ptr<uint32_t>(original::kReadCount), 1u);
    signal(original::kIdleEvent);
    if (ref<uint32_t>(original::kReadCount) != bytes) set_file_error("fread() failed.");
    return ref<uint32_t>(original::kReadCount);
}

// As read_windows_file(), with the count of an earlier write; the routine of a finished read is named as the one to run at the end.
uint32_t write_windows_file(File* f, const void* from, uint32_t bytes, const FileDone* done) {
    constexpr uint32_t kPending = 997;                  // ERROR_IO_PENDING
    constexpr addr kWriteCount = 0x4abfab8, kWriteCountSet = 0x4abfabc;
    if (!(ref<uint32_t>(kWriteCountSet) & 1)) {
        ref<uint32_t>(kWriteCountSet) |= 1;
        ref<uint32_t>(kWriteCount) = bytes;
    }
    ref<uint32_t>(original::kReadingUnused) = 0;
    overlapped()->offset_high = 0;
    ref<addr>(original::kReadingFile) = guest::to_guest(f);
    overlapped()->event = ref<uint32_t>(original::kReadEvent);
    ref<addr>(original::kReadingDone) = guest::to_guest(done);
    if (done) ref<uint32_t>(original::kReadingBytes) = bytes;
    overlapped()->offset = move_in(f->handle, 0, kFromHere);
    move_in(f->handle, bytes, kFromHere);
    if (!windows<int>(original::kWriteFileEx, f->handle, from, bytes, overlapped(), original::kWindowsReadDone) && windows<uint32_t>(original::kLastError) != kPending) {
        signal(original::kIdleEvent);
        return 0;
    }
    if (done) return ref<uint32_t>(kWriteCount);
    windows<int>(original::kGetOverlappedResult, f->handle, overlapped(), guest::ptr<uint32_t>(kWriteCount), 1u);
    signal(original::kIdleEvent);
    if (ref<uint32_t>(kWriteCount) != bytes) set_file_error("rwfwrite() failed.");
    return ref<uint32_t>(kWriteCount);
}

void windows_read_done(uint32_t, uint32_t bytes, addr) {
    if (const addr done = ref<addr>(original::kReadingDone)) {
        File* const f = guest::ptr<File>(ref<addr>(original::kReadingFile));
        const port::Temporary<uint32_t> count;
        windows<int>(original::kGetOverlappedResult, f->handle, overlapped(), &*count, 1u);
        report(guest::ptr<const FileDone>(done), f, *count == ref<uint32_t>(original::kReadingBytes), bytes);
    }
    signal(original::kIdleEvent);
}

int seek_windows_file(File* f, int32_t to, uint32_t origin, const FileDone* done) {
    if (move_in(f->handle, uint32_t(to), origin) != uint32_t(to)) { // so only seeks from the start work for certain
        set_file_error("fseek() failed");
        return 0;
    }
    if (done) report(done, f, 1, origin ? 0 : uint32_t(to));
    return 1;
}

int size_of_windows_file(File* f, uint32_t* to, const FileDone* done) {
    const uint32_t position = move_in(f->handle, 0, kFromHere);
    *to = move_in(f->handle, 0, kFromEnd);
    move_in(f->handle, position, 0);
    if (done) report(done, f, 1, *to);
    return 1;
}

// ---- "rd00:" -----------------------------------------------------------------------------------------------------------------------------
namespace {
struct MemoryFile { enum Flag : uint32_t { Writable = 1, Readable = 2 }; uint32_t position, size, flags; addr data; };
MemoryFile* memory_file(const File* f) { return guest::ptr<MemoryFile>(f->handle); }
Pool* memory_files() { return guest::ptr<Pool>(ref<addr>(original::kMemoryNodes)); }
}

const char* memory_file_name() { return guest::ptr<const char>(original::kMemoryName); }

const char* describe_memory_file(FileSystem*, uint32_t count, const port::Ptr<const char>* names, const uint32_t* values) {
    if (count != 2 || std::strcmp(names[0].get(), "ADDRESS") != 0 || std::strcmp(names[1].get(), "SIZE") != 0) {
        set_file_error("Invalid RAM disk file name attributes");
        return nullptr;
    }
    char* const to = guest::ptr<char>(original::kMemoryDescription);
    std::snprintf(to, 32, "rd00:%#10x:%#10x", values[0], values[1]);
    return to;
}

int open_memory_file(File* f, const char* path, uint32_t mode, const FileDone* done) {
    const auto number = [](const char* text) { return uint32_t(std::strtoul(text, nullptr, 16)); };
    const uint32_t data = number(path);
    const char* const colon = std::strchr(path, ':');
    if (!colon) {
        set_file_error("Invalid file name");
        return 0;
    }
    const uint32_t size = number(colon + 1);
    if (!size || !data) set_file_error("Invalid file name given for RAM disk"); // and goes on
    auto* const m = static_cast<MemoryFile*>(take(memory_files()));
    m->size = size;
    m->position = 0;
    m->data = data;
    m->flags = (m->flags & ~3u) | ((mode & 1) ? uint32_t(MemoryFile::Readable) : 0u) | ((mode & 2) ? uint32_t(MemoryFile::Writable) : 0u);
    f->handle = guest::to_guest(m);
    if (done) report(done, f, 1, 0);
    return 1;
}

int close_memory_file(File* f, const FileDone* done) {
    MemoryFile* const m = memory_file(f);
    m->position = m->size = 0;
    m->data = 0;
    give_back(memory_files(), m);
    if (done) report(done, f, 1, 0);
    return 1;
}

uint32_t read_memory_file(File* f, void* to, uint32_t bytes, const FileDone* done) {
    MemoryFile* const m = memory_file(f);
    if (!(m->flags & MemoryFile::Readable)) {
        set_file_error("File access violation");
        return 0;
    }
    const uint32_t count = m->position + bytes > m->size ? m->size - m->position : bytes;
    if (!count) return 0;
    copy_bytes(to, guest::ptr(m->data + m->position), count);
    m->position += count;
    if (done) report(done, f, count == bytes, count);
    return count;
}

uint32_t write_memory_file(File* f, const void* from, uint32_t bytes, const FileDone* done) {
    MemoryFile* const m = memory_file(f);
    if (!(m->flags & MemoryFile::Writable)) {
        set_file_error("File access violation");
        return 0;
    }
    const uint32_t count = m->position + bytes > m->size ? m->size - m->position : bytes;
    if (!count) return 0;
    copy_bytes(guest::ptr(m->data + m->position), from, count);
    m->position += count;
    if (done) report(done, f, count == bytes, count);
    return count;
}

int size_of_memory_file(File* f, uint32_t* to) {
    *to = memory_file(f)->size;
    return 1;
}

int seek_memory_file(File* f, int32_t to, uint32_t origin, const FileDone* done) {
    enum : uint32_t { FromStart, FromPosition, FromBack };
    MemoryFile* const m = memory_file(f);
    if (origin == FromBack) m->position = m->size - uint32_t(to); // not checked
    else if (origin == FromStart || origin == FromPosition) {
        const uint32_t position = origin == FromStart ? uint32_t(to) : m->position + uint32_t(to);
        if (position > m->size) {
            set_file_error("Seek past end of file");
            return 0;
        }
        m->position = position;
    }
    if (done) report(done, f, 1, m->position);
    return 1;
}
} // namespace xmn::zge
