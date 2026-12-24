#pragma once
#include "editor/cli.h"

namespace xmn::editor {
// Opens the window of the editor and stays until it is closed. With Options::Task::UiShot it draws the window without a display and
// saves a picture of it.
int run_window(const Options&, const fs::path& game_dir);
} // namespace xmn::editor
