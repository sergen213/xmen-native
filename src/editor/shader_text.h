#pragma once
// The shaders of the game are assembler texts, which it compiles itself. This does the same, so that they can be shown as GLSL.
#include "formats/reader.h"

namespace xmn::editor {
// vs.1.1 and ps.1.1 with #define, as in the folder "shaders", to Direct3D 9 bytecode.
formats::Result<std::vector<std::uint32_t>> assemble(std::string_view text);
} // namespace xmn::editor
