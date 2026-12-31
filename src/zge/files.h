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
    uint32_t handle;                                    // of Windows, or the record of a file in memory
    Ptr<FileSystem> system;
    char path[128];
    uint32_t position;
};
static_assert(sizeof(FileSystem) == 0x50 && sizeof(File) == 0x8c);

// `done` not 0: the work goes to another thread, which calls it at the end. The result then says nothing.
uint32_t read(File*, void* to, uint32_t bytes, addr done = 0); // how many there were
uint32_t write(File*, const void* from, uint32_t bytes, addr done = 0); // the position goes on by `bytes`, whatever was written
int position(File*, uint32_t* to, addr done = 0);       // always 1
int close_pooled_file(File*);                           // the destructor of the pool of files; 1
// A record of what was pressed, which a developer's build of the game can write or play: writes what is left and closes it. 1.
int close_input_record();
int not_permitted();                                    // functions that a file system of memory does not have; 0
int not_supported();
int seek(File*, int32_t to, uint32_t origin = 0, addr done = 0); // origin: 0 start, 1 here, 2 end
int size(File*, uint32_t* to, addr done = 0);
int close(File*, addr done = 0);                        // 0 if it does not work
int exists(const char* path, int32_t* to, addr done = 0);
File* open(const char* path, uint32_t mode, addr done = 0); // mode: 1 read, 2 write, 3 memory. 0 if it does not work
File* open_memory(const void* data, uint32_t bytes);
FileSystem* system_of(const char* path);                // by the four letters in front of the colon
const char* path_in_system(const char* path, Ptr<FileSystem>* system); // static memory
void* load_file(const char* path, uint32_t* bytes);     // the whole file on the heap; 0 if it does not work
void* load_file_high(const char* path, uint32_t* bytes); // at the end of the heap. bytes 0: does nothing but fail
int number_in_header(const char* path);                 // the third one, less 4; 0 if the file has no 16 bytes
char* read_line(File*, char* to, uint32_t room);        // with the line feed; 0 at the end

struct FileDone { addr function, context; };
void set_file_error(const char* text);                  // the text is kept only if somebody wants to know
int queue_work(uint32_t kind, const FileDone*, uint32_t a, uint32_t b, uint32_t c, uint32_t d); // 0: not possible, do it at once
int start_files();                                      // 0 without memory
int end_files();                                        // always 1

char* folder_of(char* to, const char* path);            // with the last slash. These give 0 for a path of 128 characters and more
char* extension_of(char* to, const char* path);         // up to 3 characters
char* base_name_of(char* to, const char* path);         // neither folder nor extension
} // namespace xmn::zge
