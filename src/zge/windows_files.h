#pragma once
// The two file systems that are not made of others: the drives of Windows ("pcfs", the memory units "mu00" to "mu31" and so on, the names of
// the console version) and "rd00:", a file that is a block of memory. These are the functions in their tables, see FileSystem.
#include "zge/files.h"

namespace xmn::zge {
int start_windows_files(uint32_t* count);               // enters the drives behind the file systems that there are; 1
int end_windows_files();                                // 0 if a handle cannot be closed
int start_drives();                                     // the two events and the names of the drives; 1

// ---- drives of Windows ----
const char* drive_name(const FileSystem*);
int find_windows_file(FileSystem*, const char* path, int32_t* exists, const FileDone*); // 0 for a folder
void report_found_file(int32_t* exists, FileSystem*, bool found, const FileDone*, const char* error);
int open_windows_file(File*, const char* path, uint32_t mode, const FileDone*);
int close_windows_file(File*, const FileDone*);
uint32_t read_windows_file(File*, void* to, uint32_t bytes, const FileDone*); // with done: starts the read and answers the count of an earlier one
void windows_read_done(uint32_t error, uint32_t bytes, addr overlapped); // the completion routine of such a read
int seek_windows_file(File*, int32_t to, uint32_t origin, const FileDone*);
int size_of_windows_file(File*, uint32_t* to, const FileDone*);

// ---- "rd00:" ----
const char* memory_file_name();
const char* describe_memory_file(FileSystem*, uint32_t count, const port::Ptr<const char>* names, const uint32_t* values); // "ADDRESS" and "SIZE"
int open_memory_file(File*, const char* address_and_size, uint32_t mode, const FileDone*);
int close_memory_file(File*, const FileDone*);
uint32_t read_memory_file(File*, void* to, uint32_t bytes, const FileDone*);
uint32_t write_windows_file(File*, const void* from, uint32_t bytes, const FileDone*);
uint32_t write_memory_file(File*, const void* from, uint32_t bytes, const FileDone*);
int size_of_memory_file(File*, uint32_t* to);
int seek_memory_file(File*, int32_t to, uint32_t origin, const FileDone*);
} // namespace xmn::zge
