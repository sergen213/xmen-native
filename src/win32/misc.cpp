// gdi32, shell32 and winmm: the few functions the game asks for.
#include "win32/internal.h"

namespace xmn::win32 {
namespace {
uint32_t DeleteObject(uint32_t) { return 1; }
uint32_t timeBeginPeriod(uint32_t) { return 0; }
uint32_t timeEndPeriod(uint32_t) { return 0; }
uint32_t timeGetTime() { return now_ms(); }
uint32_t SHGetFolderPathA(uint32_t, uint32_t folder, uint32_t, uint32_t, char* out) {
    // 5 CSIDL_PERSONAL, 0x1a APPDATA, 0x1c LOCAL_APPDATA, 0x23 COMMON_APPDATA, 0x2e COMMON_DOCUMENTS
    if ((folder & 0xff) != 5) log::warn(Cat::Compat, "SHGetFolderPath of folder {:#x}", folder);
    std::strcpy(out, kGuestDocuments);
    return 0;
}
} // namespace

void register_misc() {
    XMN_EXPORT("gdi32", DeleteObject);
    XMN_EXPORT("winmm", timeBeginPeriod); XMN_EXPORT("winmm", timeEndPeriod); XMN_EXPORT("winmm", timeGetTime);
    XMN_EXPORT("shell32", SHGetFolderPathA);
}
} // namespace xmn::win32
