#pragma once
// Direct3D 9 shader text to bytecode, versions vs.1.1 and ps.1.1: the game writes its shaders as text. In place of D3DXAssembleShader, with equal tokens.
#include <cstdint>
#include <string_view>
#include <vector>

namespace xmn::shader {
bool assemble(std::string_view text, std::vector<uint32_t>& code); // false, and no code: the text has a mistake
}
