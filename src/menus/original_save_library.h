#pragma once
// What the library for saved games takes from the original: its variables, the threads that do the work, and two calls of Windows.
#include "menus/original_sidecar.h"
#include <cstddef>

namespace xmn::menus::sidecar::original::save_library {
using guest::addr;
inline constexpr addr kFileTypes = 0x4a9ce68;               // zge::List
inline const image::Start<uint32_t> kNotYetInitialized{0x85d6f8, 1};
inline constexpr addr kNextTypeNumber = 0x4aaf5c0, kCurrentType = 0x4aaf5c8; // the current one: its Functions
inline constexpr addr kRuns = 0x4aaf5c4, kFrameCall = 0x4a9ce74, kWorker = 0x4a9ce78; // kWorker: handle of the thread
inline constexpr addr kAnswers = 0x4bdf15c, kEvents = 0x4bdf160; // Queue*
inline constexpr addr kAsksBeforeLoading = 0x4aaf5ec, kDeletesLast = 0x4aaf5f0;
inline constexpr addr kUpdateList = 0x49c5674;              // zge::FrameList
inline constexpr addr kProcessEvents = 0x47ec80;
inline constexpr addr kFindThread = 0x47f8e0, kWriteThread = 0x47f9b0, kReadThread = 0x47fa30, kDeleteThread = 0x47fac0, kFormatThread = 0x47f940;
inline constexpr addr kCreateThread = 0x7aa0f0, kSleep = 0x7aa130; // pointers to functions of Windows
inline constexpr addr kSourceFile = 0x7fb484, kSaveFolder = image::text<0x7fb74c, "Activision\\X-Men The Official Game\\">(); // texts
// ---- the threads (save_workers.cpp)
inline constexpr addr kCreateFile = 0x7aa034, kReadFile = 0x7aa044, kCloseHandle = 0x7aa114;
inline const image::Import kWriteFile{0x7aa054, "kernel32", "WriteFile"};
inline const image::Import kGetFileSize{0x7aa050, "kernel32", "GetFileSize"};
inline const image::Import kGetDiskFreeSpace{0x7aa030, "kernel32", "GetDiskFreeSpaceExA"};
inline constexpr addr kClock = 0x49cf1fc, kStepStarted = 0x4a9ce7c; // milliseconds
inline constexpr addr kShownAsItIs = 0x4a9c5e8, kAssembledAsItIs = 0x4a9c9e8, kShown = 0x4a9bde8, kAssembled = 0x4a9c1e8; // char[0x400]
inline constexpr addr kCardWatcher = 0x4aaf5cc, kCardPutIn = 0x4aaf5d0, kCardTakenOut = 0x4aaf5d4, kCardBusy = 0x4aaf5f8;
inline constexpr addr kRoot = image::text<0x7fb748, "U:\\">();                      // "U:\", the drive of saved games
inline constexpr addr kRetryOrContinue = image::text<0x7fb4f4, "$MEMCARD_RETRY_OPTION\\n$MEMCARD_CONTINUE_WITHOUT_OPTION">(), kContinue = image::text<0x7fb5a8, "$MEMCARD_CONTINUE_OPTION">(), kRetryOrCancel = image::text<0x7fb65c, "$MEMCARD_RETRY_OPTION\\n$MEMCARD_CANCEL_OPTION">(), kOkOrNo = image::text<0x7fb6a4, "$MEMCARD_OK_OPTION\\n$MEMCARD_NO_OPTION">(), kContinueWithout = image::text<0x7fb710, "$MEMCARD_CONTINUE_WITHOUT_OPTION">(); // choices
struct FoundSave { uint8_t find_data[0x140]; char folder[0x104]; char16_t name[0x80]; }; // XGAME_FIND_DATA of the console
static_assert(offsetof(FoundSave, folder) == 0x140 && offsetof(FoundSave, name) == 0x244);
inline constexpr addr kFound = 0x4abf120;                    // FoundSave
// The console's calls for saved games (XFindFirstSaveGame and its kin), not yet rewritten.
inline constexpr auto find_first_save_game = plain<uint32_t(const char* root, FoundSave*)>(0x62f180); // ~0: none
inline constexpr auto close_find = plain<void(uint32_t)>(0x62f270);
inline constexpr auto create_save_game = plain<uint32_t(const char* root, const char16_t* name, uint32_t disposition, uint32_t flags, char* path, uint32_t room)>(0x62f280); // 0: done
inline constexpr auto delete_save_game = plain<uint32_t(const char* root, const char16_t* name)>(0x62efa0); // 0: done
} // namespace xmn::menus::sidecar::original::save_library
