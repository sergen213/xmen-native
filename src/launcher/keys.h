#pragma once
// Names of keys and controller buttons: those of the settings file are stored, words the user knows are shown.
#include <QString>
#include <string>
#include "core/config.h"

class QKeyEvent;
namespace xmn::launcher {
QString sdl_key_name(const QKeyEvent&);          // empty for keys without a usable name
QString key_label(const std::string& name);
QString button_label(const std::string& name, Glyphs family = Glyphs::Xbox); // "a", "dpup", "leftx-", ...
QString action_label(Action);                    // what it does for Wolverine
QString action_note(Action);                     // and for the other two, where that differs
} // namespace xmn::launcher
