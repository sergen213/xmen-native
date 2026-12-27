// The window of the program and what Windows tells it.
#include "menus/original_program.h"
#include "menus/sidecar_draw.h"
#include <algorithm>

namespace xmn::menus::program {
namespace {
enum SystemNumber : uint32_t { ScreenSaverTime = 0xe, SetScreenSaverTime = 0xf, StickyKeys = 0x3a, SetStickyKeys = 0x3b };
template <class T> bool system_numbers(SystemNumber n, uint32_t bytes, T* data) { return original::call_windows<int32_t>(original::kSystemNumbers, uint32_t(n), bytes, data, 0u) != 0; }
int32_t number_of_screen(uint32_t which) { return original::call_windows<int32_t>(original::kScreenNumber, which); }
// The menus compute with a mouse in the whole window, so a place in their 4:3 part is stretched to that. Beside it the pointer stops at its edge.
uint32_t place_in_menus(uint32_t place) {
    const auto [x, y, width, height] = sidecar::placement();
    if (width <= 0) return place;
    const auto stretched = [](int16_t v, float start, float length, int32_t whole) {
        return uint32_t(std::clamp((float(v) - start) * float(whole) / length, 0.f, float(whole - 1)) + 0.5f);
    };
    return stretched(int16_t(place), x, width, original::window_width()) | stretched(int16_t(place >> 16), y, height, original::window_height()) << 16;
}
} // namespace

void register_class(addr name, addr procedure, addr instance, uint32_t icon, uint8_t is_wide) {
    constexpr uint32_t kOwnContext = 0x40;
    struct Class { uint32_t bytes, style; addr procedure; uint32_t class_extra, window_extra; addr instance, icon, pointer, background, menu, name, small_icon; };
    if (original::window_class()) original::call_windows<int32_t>(original::kUnregisterClass, name, instance);
    const port::Temporary<Class> c;
    *c = {};
    c->bytes = sizeof(Class), c->style = kOwnContext, c->procedure = procedure, c->instance = instance, c->name = name;
    if (icon) c->icon = original::call_windows<addr>(original::kLoadIcon, instance, icon & 0xffff);
    original::window_class() = uint16_t(original::call_windows<uint32_t>(is_wide ? original::kRegisterClassWide : original::kRegisterClass, &*c));
}
void create_window(addr class_name, addr title, addr instance, int32_t x, int32_t y, int32_t width, int32_t height, uint8_t is_full_screen, uint8_t is_wide) {
    constexpr uint32_t kWithTitle = 0x80c80000, kWithoutFrame = 0x80000000, kAlwaysInFront = 8;
    const int32_t screen_width = number_of_screen(0), screen_height = number_of_screen(1);
    if (is_full_screen) x = y = 0, width = screen_width, height = screen_height;
    else {
        const port::Temporary<std::array<int32_t, 4>> area; // left, top, right, bottom
        *area = {0, 0, width, height};
        original::call_windows<int32_t>(original::kAdjustArea, area->data(), kWithTitle, 0u, 0u);
        width = (*area)[2] - (*area)[0], height = (*area)[3] - (*area)[1];
        if (x == -1) x = (screen_width - width) / 2;
        if (y == -1) y = (screen_height - height) / 2;
    }
    original::call_windows<void>(original::kSetLastError, 0u);
    original::window_of_program() = original::call_windows<addr>(is_wide ? original::kCreateWindowWide : original::kCreateWindow, is_full_screen ? kAlwaysInFront : 0u, class_name, title,
        is_full_screen ? kWithoutFrame : kWithTitle, x, y, width, height, 0u, 0u, instance, 0u);
}
void replace_window(addr class_name, addr title, int32_t x, int32_t y, int32_t width, int32_t height, addr procedure, addr instance, uint32_t icon, uint8_t is_full_screen, uint8_t is_wide) {
    if (addr& window = original::window_of_program()) {
        original::call_windows<int32_t>(original::kDestroyWindow, window);
        window = 0;
    }
    register_class(class_name, procedure, instance, icon, is_wide);
    create_window(class_name, title, instance, x, y, width, height, is_full_screen, is_wide);
}

uint32_t hear(addr window, uint32_t message, uint32_t keys, uint32_t place) {
    enum Message : uint32_t { Destroy = 2, Activate = 6, ActivateProgram = 0x1c, SetPointer = 0x20, SystemKeyDown = 0x104, FirstOfMouse = 0x200, MouseMove = 0x200, LeftDown = 0x201, LeftUp = 0x202, LastOfMouse = 0x20a };
    constexpr uint32_t kF4 = 0x73;
    if (options().front_end_keeps_shape && message >= FirstOfMouse && message <= LastOfMouse) place = place_in_menus(place);
    if (original::program_is_over()) return 0;
    if (keys::Window* const w = original::key_menu().window.get(); w && original::key_page_is_open()) w->hear(message, keys, place);
    if (original::menu_has_pointer()) original::pointer_window()->hear_menus(message, keys, place);
    sidecar::WindowState& state = original::window_state();
    const auto quit = [] {
        original::sounds_end() = 1;
        original::call_windows<void>(original::kPostQuitMessage, 0u);
    };
    const auto keep_place = [&] { state.mouse_x = int32_t(place & 0xffff), state.mouse_y = int32_t(place >> 16); };
    switch (message) {
    case Destroy: quit(); return 0;
    case Activate:
        if (!original::is_paused()) {
            original::devices()->find(true);
            original::devices()->read();
        }
        return 0;
    case ActivateProgram:
        if (!original::sounds_end()) keys == 1 ? gain_focus() : lose_focus();
        return 0;
    case SetPointer: original::call_windows<addr>(original::kSetPicture, 0u); return 0;
    case SystemKeyDown:
        if (keys == kF4) quit();
        return 0;
    case MouseMove: keep_place(); break;
    case LeftDown:
        keep_place();
        state.left_button = 1;
        break;
    case LeftUp: state.left_button = 0; break;
    default: break;
    }
    return original::call_windows<uint32_t>(original::kDefaultProcedure, window, message, keys, place);
}
void read_messages() {
    constexpr uint32_t kPassesUntilNext = 200, kRemove = 1;
    struct Message { uint32_t words[7]; };
    if (original::ScreenSaver& s = original::screen_saver(); s.seconds && s.passes++ >= kPassesUntilNext) { // setting its time starts it again
        s.passes = 0;
        original::call_windows<int32_t>(original::kSystemNumbers, uint32_t(SetScreenSaverTime), s.seconds, 0u, 0u);
    }
    const port::Temporary<Message> m;
    while (original::call_windows<int32_t>(original::kPeekMessage, &*m, original::window_of_program(), 0u, 0u, kRemove)) {
        original::call_windows<int32_t>(original::kTranslateMessage, &*m);
        original::call_windows<int32_t>(original::kDispatchMessage, &*m);
    }
}

// ---- keys of Windows --------------------------------------------------------------------------------------------------------------------
void start_shortcuts() {
    constexpr uint32_t kHotKeyAndQuestion = 6;
    original::StickyKeys &own = original::own_sticky_keys(), &none = original::no_sticky_keys();
    own.bytes = sizeof own;
    system_numbers(StickyKeys, sizeof own, &own);
    none = {own.bytes, own.flags & ~kHotKeyAndQuestion};
    system_numbers(SetStickyKeys, sizeof none, &none);
    if (!system_numbers(ScreenSaverTime, 0, &original::screen_saver().seconds)) original::screen_saver().seconds = 0;
}
void allow_shortcuts() {
    original::has_focus() = 0;
    system_numbers(SetStickyKeys, sizeof(original::StickyKeys), &original::own_sticky_keys());
}
void forbid_shortcuts() {
    system_numbers(SetStickyKeys, sizeof(original::StickyKeys), &original::no_sticky_keys());
    original::has_focus() = 1;
}
void gain_focus() {
    if (original::has_focus()) return;
    forbid_shortcuts();
    original::is_paused() = 0;
}
void lose_focus() {
    if (!original::has_focus()) return;
    original::is_paused() = 1;
    allow_shortcuts();
}
void end_window() {
    system_numbers(SetStickyKeys, sizeof(original::StickyKeys), &original::own_sticky_keys());
    if (addr& window = original::window_of_program()) {
        original::call_windows<int32_t>(original::kDestroyWindow, window);
        window = 0;
    }
}
} // namespace xmn::menus::program
