#pragma once
// What the library for saved games takes from the original: its variables, the threads that do the work, and two calls of Windows.
#include "menus/original_sidecar.h"

namespace xmn::menus::sidecar::original::save_library {
using guest::addr;
inline constexpr addr kFileTypes = 0x4a9ce68;               // zge::List
inline constexpr addr kNotYetInitialized = 0x85d6f8, kNextTypeNumber = 0x4aaf5c0, kCurrentType = 0x4aaf5c8; // the current one: its Functions
inline constexpr addr kRuns = 0x4aaf5c4, kFrameCall = 0x4a9ce74, kWorker = 0x4a9ce78; // kWorker: handle of the thread
inline constexpr addr kAnswers = 0x4bdf15c, kEvents = 0x4bdf160; // Queue*
inline constexpr addr kReadSlot = 0x4aaf5ec, kDeletesLast = 0x4aaf5f0;
inline constexpr addr kUpdateList = 0x49c5674;              // zge::FrameList
inline constexpr addr kProcessEvents = 0x47ec80;
inline constexpr addr kFindThread = 0x47f8e0, kWriteThread = 0x47f9b0, kReadThread = 0x47fa30, kDeleteThread = 0x47fac0, kFormatThread = 0x47f940;
inline constexpr addr kCreateThread = 0x7aa0f0, kSleep = 0x7aa130; // pointers to functions of Windows
inline constexpr addr kSourceFile = 0x7fb484, kSaveFolder = 0x7fb74c; // texts
inline constexpr auto set_save_folder = plain<void(const char* folder, const char* name)>(0x62ef70);
} // namespace xmn::menus::sidecar::original::save_library
