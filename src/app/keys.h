#pragma once
#include <cstdint>
#include <optional>
#include <string_view>
#include <SDL3/SDL_scancode.h>

namespace xmn::app {
struct WinKey { uint32_t vk, scan; bool extended; };
std::optional<WinKey> from_scancode(SDL_Scancode);
std::optional<WinKey> from_name(std::string_view); // SDL key names, e.g. "Escape", "F1", "Left"
// DirectInput names keys by their place on the keyboard, whatever is printed on them.
std::optional<uint8_t> dik_code(SDL_Scancode);
} // namespace xmn::app
