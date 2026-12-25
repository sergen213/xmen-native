#pragma once
// Files of the engine: a file belongs to a file system, which is a table of functions. "rd00:" is memory.
#include "zge/callback.h"

namespace xmn::zge {
struct File;
struct FileSystem {                                     // cdecl
    Callback<const char*(FileSystem*)> name;
    Callback<const char*(FileSystem*, uint32_t count, const Ptr<const char>* names, const addr* values)> describe; // a path made of values
    uint32_t unknown_08[5];
    uint32_t unknown_1c[3];
    Callback<int(FileSystem*, const char* path, int32_t* exists, addr done)> exists; // +28
    uint32_t unknown_2c[2];
    Callback<int(File*, const char* path, uint32_t mode, addr done)> open; // +34
    Callback<int(File*, addr done)> close;
    Callback<uint32_t(File*, void* to, uint32_t bytes, addr done)> read;
    Callback<uint32_t(File*, const void* from, uint32_t bytes, addr done)> write;
    Callback<int(File*, int32_t to, uint32_t origin, addr done)> seek; // +44
    uint32_t unknown_48;
    Callback<int(File*, uint32_t* to, addr done)> size; // +4c
};
struct File {
    uint32_t unknown_00;
    Ptr<FileSystem> system;
    char path[128];
    uint32_t position;
};
static_assert(sizeof(FileSystem) == 0x50 && sizeof(File) == 0x8c);

uint32_t read(File*, void* to, uint32_t bytes);         // how many there were
void seek(File*, uint32_t position);
uint32_t size(File*);
File* open_memory(const void* data, uint32_t bytes);
void close(File*);
void* load_file(const char* path, uint32_t* bytes);     // the whole file on the heap; 0 if it does not work
void* load_file_high(const char* path, uint32_t* bytes); // at the end of the heap. bytes 0: does nothing but fail
int size_of_unpacked(const char* path);                 // for a file with a header of 16 bytes; see .cpp

char* folder_of(char* to, const char* path);            // with the last slash. These give 0 for a path of 128 characters and more
char* extension_of(char* to, const char* path);         // up to 3 characters
char* base_name_of(char* to, const char* path);         // neither folder nor extension
} // namespace xmn::zge
