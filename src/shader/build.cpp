#include "shader/build.h"
#include <bit>

namespace xmn::shader::build {
namespace {
constexpr uint32_t kParameter = 0x80000000;
// The numbers of File are those of D3DSPR_* (0 to 6), all of which fit into the lower three bits of the token.
constexpr uint32_t file_bits(File f) { return uint32_t(f) << 28; }
} // namespace

Program::Program(Kind kind) : kind_(kind) {
    code_.reserve(512);
    code_.push_back(kind == Vertex ? 0xfffe0101 : 0xffff0101);
}
void Program::destination(Register r) {
    code_.push_back(kParameter | file_bits(r.file) | uint32_t(r.mask) << 16 | uint32_t(r.saturate) << 20 | r.index);
}
void Program::emit(uint32_t operation, Register to, std::initializer_list<Register> from) {
    code_.push_back(operation);
    destination(to);
    for (const Register& r : from)
        code_.push_back(kParameter | file_bits(r.file) | uint32_t(r.modifier) << 24 | uint32_t(r.swizzle) << 16 | uint32_t(r.relative) << 13 | r.index);
}
void Program::declare(Usage usage, uint32_t usage_index, Register r) {
    code_.push_back(31);                                                      // dcl
    code_.push_back(kParameter | uint32_t(usage) | usage_index << 16);
    destination(r);
}
void Program::define(Register r, float x, float y, float z, float w) {
    code_.push_back(81);                                                      // def
    destination(r);
    for (const float v : {x, y, z, w}) code_.push_back(std::bit_cast<uint32_t>(v));
}
std::vector<uint32_t> Program::code() && {
    code_.push_back(0xffff);
    return std::move(code_);
}
} // namespace xmn::shader::build
