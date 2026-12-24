#include "app/keys.h"
#include <SDL3/SDL_keyboard.h>
#include <string>

namespace xmn::app {
namespace {
// Virtual key of a US keyboard and scan code (set 1) of every key that Windows knows. 0x80 marks the extended keys.
struct Entry { SDL_Scancode key; uint8_t vk, scan; };
constexpr Entry kKeys[] = {
    {SDL_SCANCODE_A, 'A', 0x1e}, {SDL_SCANCODE_B, 'B', 0x30}, {SDL_SCANCODE_C, 'C', 0x2e}, {SDL_SCANCODE_D, 'D', 0x20}, {SDL_SCANCODE_E, 'E', 0x12},
    {SDL_SCANCODE_F, 'F', 0x21}, {SDL_SCANCODE_G, 'G', 0x22}, {SDL_SCANCODE_H, 'H', 0x23}, {SDL_SCANCODE_I, 'I', 0x17}, {SDL_SCANCODE_J, 'J', 0x24},
    {SDL_SCANCODE_K, 'K', 0x25}, {SDL_SCANCODE_L, 'L', 0x26}, {SDL_SCANCODE_M, 'M', 0x32}, {SDL_SCANCODE_N, 'N', 0x31}, {SDL_SCANCODE_O, 'O', 0x18},
    {SDL_SCANCODE_P, 'P', 0x19}, {SDL_SCANCODE_Q, 'Q', 0x10}, {SDL_SCANCODE_R, 'R', 0x13}, {SDL_SCANCODE_S, 'S', 0x1f}, {SDL_SCANCODE_T, 'T', 0x14},
    {SDL_SCANCODE_U, 'U', 0x16}, {SDL_SCANCODE_V, 'V', 0x2f}, {SDL_SCANCODE_W, 'W', 0x11}, {SDL_SCANCODE_X, 'X', 0x2d}, {SDL_SCANCODE_Y, 'Y', 0x15},
    {SDL_SCANCODE_Z, 'Z', 0x2c}, {SDL_SCANCODE_1, '1', 0x02}, {SDL_SCANCODE_2, '2', 0x03}, {SDL_SCANCODE_3, '3', 0x04}, {SDL_SCANCODE_4, '4', 0x05},
    {SDL_SCANCODE_5, '5', 0x06}, {SDL_SCANCODE_6, '6', 0x07}, {SDL_SCANCODE_7, '7', 0x08}, {SDL_SCANCODE_8, '8', 0x09}, {SDL_SCANCODE_9, '9', 0x0a},
    {SDL_SCANCODE_0, '0', 0x0b}, {SDL_SCANCODE_RETURN, 0x0d, 0x1c}, {SDL_SCANCODE_ESCAPE, 0x1b, 0x01}, {SDL_SCANCODE_BACKSPACE, 0x08, 0x0e},
    {SDL_SCANCODE_TAB, 0x09, 0x0f}, {SDL_SCANCODE_SPACE, 0x20, 0x39}, {SDL_SCANCODE_MINUS, 0xbd, 0x0c}, {SDL_SCANCODE_EQUALS, 0xbb, 0x0d},
    {SDL_SCANCODE_LEFTBRACKET, 0xdb, 0x1a}, {SDL_SCANCODE_RIGHTBRACKET, 0xdd, 0x1b}, {SDL_SCANCODE_BACKSLASH, 0xdc, 0x2b}, {SDL_SCANCODE_NONUSHASH, 0xdc, 0x2b},
    {SDL_SCANCODE_SEMICOLON, 0xba, 0x27}, {SDL_SCANCODE_APOSTROPHE, 0xde, 0x28}, {SDL_SCANCODE_GRAVE, 0xc0, 0x29}, {SDL_SCANCODE_COMMA, 0xbc, 0x33},
    {SDL_SCANCODE_PERIOD, 0xbe, 0x34}, {SDL_SCANCODE_SLASH, 0xbf, 0x35}, {SDL_SCANCODE_CAPSLOCK, 0x14, 0x3a}, {SDL_SCANCODE_F1, 0x70, 0x3b},
    {SDL_SCANCODE_F2, 0x71, 0x3c}, {SDL_SCANCODE_F3, 0x72, 0x3d}, {SDL_SCANCODE_F4, 0x73, 0x3e}, {SDL_SCANCODE_F5, 0x74, 0x3f}, {SDL_SCANCODE_F6, 0x75, 0x40},
    {SDL_SCANCODE_F7, 0x76, 0x41}, {SDL_SCANCODE_F8, 0x77, 0x42}, {SDL_SCANCODE_F9, 0x78, 0x43}, {SDL_SCANCODE_F10, 0x79, 0x44}, {SDL_SCANCODE_F11, 0x7a, 0x57},
    {SDL_SCANCODE_F12, 0x7b, 0x58}, {SDL_SCANCODE_F13, 0x7c, 0x64}, {SDL_SCANCODE_F14, 0x7d, 0x65}, {SDL_SCANCODE_F15, 0x7e, 0x66},
    {SDL_SCANCODE_PRINTSCREEN, 0x2c, 0xb7}, {SDL_SCANCODE_SCROLLLOCK, 0x91, 0x46}, {SDL_SCANCODE_PAUSE, 0x13, 0x45}, {SDL_SCANCODE_INSERT, 0x2d, 0xd2},
    {SDL_SCANCODE_HOME, 0x24, 0xc7}, {SDL_SCANCODE_PAGEUP, 0x21, 0xc9}, {SDL_SCANCODE_DELETE, 0x2e, 0xd3}, {SDL_SCANCODE_END, 0x23, 0xcf},
    {SDL_SCANCODE_PAGEDOWN, 0x22, 0xd1}, {SDL_SCANCODE_RIGHT, 0x27, 0xcd}, {SDL_SCANCODE_LEFT, 0x25, 0xcb}, {SDL_SCANCODE_DOWN, 0x28, 0xd0},
    {SDL_SCANCODE_UP, 0x26, 0xc8}, {SDL_SCANCODE_NUMLOCKCLEAR, 0x90, 0xc5}, {SDL_SCANCODE_KP_DIVIDE, 0x6f, 0xb5}, {SDL_SCANCODE_KP_MULTIPLY, 0x6a, 0x37},
    {SDL_SCANCODE_KP_MINUS, 0x6d, 0x4a}, {SDL_SCANCODE_KP_PLUS, 0x6b, 0x4e}, {SDL_SCANCODE_KP_ENTER, 0x0d, 0x9c}, {SDL_SCANCODE_KP_1, 0x61, 0x4f},
    {SDL_SCANCODE_KP_2, 0x62, 0x50}, {SDL_SCANCODE_KP_3, 0x63, 0x51}, {SDL_SCANCODE_KP_4, 0x64, 0x4b}, {SDL_SCANCODE_KP_5, 0x65, 0x4c},
    {SDL_SCANCODE_KP_6, 0x66, 0x4d}, {SDL_SCANCODE_KP_7, 0x67, 0x47}, {SDL_SCANCODE_KP_8, 0x68, 0x48}, {SDL_SCANCODE_KP_9, 0x69, 0x49},
    {SDL_SCANCODE_KP_0, 0x60, 0x52}, {SDL_SCANCODE_KP_PERIOD, 0x6e, 0x53}, {SDL_SCANCODE_NONUSBACKSLASH, 0xe2, 0x56}, {SDL_SCANCODE_APPLICATION, 0x5d, 0xdd},
    {SDL_SCANCODE_KP_EQUALS, 0x92, 0x8d}, {SDL_SCANCODE_KP_COMMA, 0xc2, 0x7e}, {SDL_SCANCODE_INTERNATIONAL1, 0xc1, 0x73}, {SDL_SCANCODE_INTERNATIONAL2, 0x15, 0x70},
    {SDL_SCANCODE_INTERNATIONAL3, 0xdc, 0x7d}, {SDL_SCANCODE_INTERNATIONAL4, 0x1c, 0x79}, {SDL_SCANCODE_INTERNATIONAL5, 0x1d, 0x7b},
    {SDL_SCANCODE_LCTRL, 0x11, 0x1d}, {SDL_SCANCODE_LSHIFT, 0x10, 0x2a}, {SDL_SCANCODE_LALT, 0x12, 0x38}, {SDL_SCANCODE_LGUI, 0x5b, 0xdb},
    {SDL_SCANCODE_RCTRL, 0x11, 0x9d}, {SDL_SCANCODE_RSHIFT, 0x10, 0x36}, {SDL_SCANCODE_RALT, 0x12, 0xb8}, {SDL_SCANCODE_RGUI, 0x5c, 0xdc},
    {SDL_SCANCODE_MUTE, 0xad, 0xa0}, {SDL_SCANCODE_VOLUMEUP, 0xaf, 0xb0}, {SDL_SCANCODE_VOLUMEDOWN, 0xae, 0xae}, {SDL_SCANCODE_MEDIA_NEXT_TRACK, 0xb0, 0x99},
    {SDL_SCANCODE_MEDIA_PREVIOUS_TRACK, 0xb1, 0x90}, {SDL_SCANCODE_MEDIA_STOP, 0xb2, 0xa4}, {SDL_SCANCODE_MEDIA_PLAY_PAUSE, 0xb3, 0xa2},
};
const Entry* find(SDL_Scancode s) {
    for (const Entry& e : kKeys) if (e.key == s) return &e;
    return nullptr;
}
} // namespace

std::optional<WinKey> from_scancode(SDL_Scancode s) {
    const Entry* e = find(s);
    if (!e) return std::nullopt;
    uint32_t vk = e->vk;
    if (s >= SDL_SCANCODE_A && s <= SDL_SCANCODE_0) {
        // Letters and digits follow the layout, so text and shortcuts match the printed key.
        const SDL_Keycode k = SDL_GetKeyFromScancode(s, SDL_KMOD_NONE, false);
        if (k >= 'a' && k <= 'z') vk = uint32_t(k - 32);
        else if (k >= '0' && k <= '9') vk = uint32_t(k);
    }
    return WinKey{vk, e->scan & 0x7fu, e->scan >= 0x80};
}
std::optional<uint8_t> dik_code(SDL_Scancode s) {
    // Window messages and DirectInput have the codes of these two keys the other way round.
    if (s == SDL_SCANCODE_PAUSE) return uint8_t(0xc5);
    if (s == SDL_SCANCODE_NUMLOCKCLEAR) return uint8_t(0x45);
    const Entry* e = find(s);
    return e ? std::optional(e->scan) : std::nullopt;
}
std::optional<WinKey> from_name(std::string_view n) {
    // X11 names used by the reference paths.
    if (n == "Control_L" || n == "Ctrl") n = "Left Ctrl";
    else if (n == "Alt_L" || n == "Alt") n = "Left Alt";
    else if (n == "Shift_L" || n == "Shift") n = "Left Shift";
    const SDL_Scancode s = SDL_GetScancodeFromName(std::string(n).c_str());
    return s == SDL_SCANCODE_UNKNOWN ? std::nullopt : from_scancode(s);
}
} // namespace xmn::app
