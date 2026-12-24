#pragma once
#include "core/log.h"
#include "runtime/guest.h"
#include "runtime/sync.h"
#include "win32/host.h"

namespace xmn::win32 {
using namespace xmn::guest;
using log::Cat;
extern Options g_options;
extern Host* g_host;

constexpr uint32_t kInvalidHandle = 0xffffffff;
constexpr const char* kGuestDir = "C:\\X-Men";              // the merged view of installation, mods and overlay
constexpr const char* kGuestDocuments = "C:\\Documents";    // CSIDL_PERSONAL
constexpr const char* kExeName = "Xmen.exe";
constexpr uint32_t kMainWindow = 0x20058;

void register_kernel32();
void register_files();
void register_locale();
void register_registry();
void register_user32();
void register_misc();        // gdi32, shell32, shlwapi, winmm
void register_dsound();      // dsound.cpp
void register_dinput8();     // dinput8.cpp
addr create_direct_input8();
void shutdown_audio();

void queue_apc(addr routine, uint32_t a, uint32_t b, uint32_t c); // for the calling thread; runs in its next alertable wait
void post_message(uint32_t hwnd, uint32_t m, uint32_t w, uint32_t l); // any thread
uint32_t now_ms();           // timeGetTime, GetTickCount
void guest_screen(int& width, int& height);
void set_guest_window(int width, int height);               // Direct3D changed the display mode

// ---- helpers for COM objects --------------------------------------------------------------------------------
inline uint32_t com_add_ref(ComObject* o) { return uint32_t(__atomic_add_fetch(&o->refs, 1, __ATOMIC_ACQ_REL)); }
inline uint32_t com_drop_ref(ComObject* o) { return uint32_t(__atomic_sub_fetch(&o->refs, 1, __ATOMIC_ACQ_REL)); }

#define XMN_EXPORT(dll, fn) export_symbol(dll, #fn, stdcall_thunk<fn>(#fn))
} // namespace xmn::win32
