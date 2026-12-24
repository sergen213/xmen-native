#pragma once
// Small Direct3D 9 shader assembler for the tests: vs_1_1 to 3_0 and ps_1_1 to 3_0, with #define of names and constant
// arithmetic inside c[...], as shader texts for D3DXAssembleShader use them.
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace xmn::shader::test {
// Returns no tokens and an error text with the line number when the text is wrong.
std::vector<uint32_t> assemble(std::string_view text, std::string& error);
} // namespace xmn::shader::test
