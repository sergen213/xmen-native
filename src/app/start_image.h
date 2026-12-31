#pragma once
// Where the program's data come from at the start. XMN_IMAGE=exe (the default) loads the user's Xmen.exe and msvcr71.dll. own takes
// the program's addresses, zeroed, and writes what our code reads there from our own descriptions (image/start.h);
// neither file is opened, and code that was not rewritten stops the game. compare loads them and prints where own would differ.
#include "port/port.h"
#include "runtime/guest.h"
#include <filesystem>
#include <optional>
#include <span>
#include <string>

namespace xmn::app {
enum class ImageSource { Program, Own, Compare };
ImageSource image_source();
// tables: all bindings, by which class tables find their functions.
std::optional<guest::Module> make_own_image(const std::filesystem::path& game_dir, std::span<const std::span<const port::Binding>> tables, std::string& error);
void compare_own_image(const std::filesystem::path& game_dir, std::span<const std::span<const port::Binding>> tables);
} // namespace xmn::app
