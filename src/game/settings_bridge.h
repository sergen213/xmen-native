#pragma once
// Our settings in the places where the game looks for its own: the registry (docs/engine.md, "Registry").
// Values that the player chose in the game's menus are kept aside while it runs and put back afterwards, so the registry
// file always holds the player's own settings and can be moved from and to Windows.
#include "core/config.h"

namespace xmn::game {
inline constexpr const char* kRegistryKey = "HKCU\\Software\\Activision\\X-Men The Official Game";

// After win32::load_registry (win32::install does it), before the game starts. Also repairs what a crashed run left behind.
void write_settings(const Settings&, int width, int height);
// When the game has ended. What the player changed in the game's menus meanwhile stays.
void restore_settings();
// The game's picture gets another size while it runs, as if chosen in its menu. False before the game has a window.
bool change_resolution(int width, int height);
} // namespace xmn::game
