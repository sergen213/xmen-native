#pragma once
// Writing Direct3D 9 shaders of version 1.1 instruction by instruction, as C++. A register is named by a value; ["xy"] chooses the
// components: of a source which are read (the last one repeats), of a destination which are written.
#include "shader/shader.h"
#include <string_view>

namespace xmn::shader::build {
enum class File : uint8_t { Temp = 0, Input = 1, Const = 2, Texture = 3 /* vertex shaders: the address register */, Position = 4, Colour = 5, TextureOut = 6 };

struct Register {
    File file = File::Temp;
    uint16_t index = 0;
    uint8_t swizzle = 0xe4, mask = 0xf;  // as a source, as a destination
    uint8_t modifier = 0;                // of a source: D3DSPSM_*
    bool saturate = false, relative = false; // relative: the address register is added to the index
    constexpr Register operator[](std::string_view parts) const { // "x", "xyz", ...; the last one counts for those that are not named
        Register r = *this;
        uint8_t last = 0, mask_of_parts = 0, swizzle_of_parts = 0;
        unsigned n = 0;
        for (; n < 4 && n < parts.size(); ++n) {
            last = parts[n] == 'x' || parts[n] == 'r' ? 0 : parts[n] == 'y' || parts[n] == 'g' ? 1 : parts[n] == 'z' || parts[n] == 'b' ? 2 : 3;
            mask_of_parts |= uint8_t(1u << last);
            swizzle_of_parts |= uint8_t(last << n * 2);
        }
        for (; n < 4; ++n) swizzle_of_parts |= uint8_t(last << n * 2);
        r.swizzle = swizzle_of_parts;
        r.mask = mask_of_parts;
        return r;
    }
    constexpr Register saturated() const { Register r = *this; r.saturate = true; return r; }                    // of a destination: kept in 0 to 1
    constexpr Register operator-() const { Register r = *this; r.modifier = uint8_t(r.modifier ^ 1); return r; } // every modifier has its negative behind it
    constexpr Register complement() const { Register r = *this; r.modifier = 6; return r; }                      // 1 - x, pixel shaders
    constexpr Register at_address(uint32_t offset) const { Register r = *this; r.relative = true; r.index = uint16_t(r.index + offset); return r; }
};
constexpr Register temp(uint32_t n) { return {File::Temp, uint16_t(n)}; }
constexpr Register input(uint32_t n) { return {File::Input, uint16_t(n)}; }
constexpr Register constant(uint32_t n) { return {File::Const, uint16_t(n)}; }
constexpr Register texture_register(uint32_t n) { return {File::Texture, uint16_t(n)}; } // pixel shaders: t0 ...
constexpr Register kAddress{File::Texture, 0, 0xe4, 1};                                  // vertex shaders: a0.x
constexpr Register kPosition{File::Position, 0};
constexpr Register kFog{File::Position, 1};
constexpr Register colour_output(uint32_t n) { return {File::Colour, uint16_t(n)}; }
constexpr Register coordinate_output(uint32_t n) { return {File::TextureOut, uint16_t(n)}; }

// The code of one shader as the device takes it.
class Program {
public:
    enum Kind : uint8_t { Vertex, Pixel };
    explicit Program(Kind);
    void declare(Usage, uint32_t usage_index, Register input_register);
    void define(Register constant_register, float x, float y, float z, float w);

    void mov(Register to, Register a) { emit(1, to, {a}); }
    void add(Register to, Register a, Register b) { emit(2, to, {a, b}); }
    void sub(Register to, Register a, Register b) { kind_ == Vertex ? emit(2, to, {a, -b}) : emit(3, to, {a, b}); } // 1.1 vertex shaders have no subtraction
    void mad(Register to, Register a, Register b, Register c) { emit(4, to, {a, b, c}); }
    void mul(Register to, Register a, Register b) { emit(5, to, {a, b}); }
    void rcp(Register to, Register a) { emit(6, to, {last(a)}); }
    void rsq(Register to, Register a) { emit(7, to, {last(a)}); }
    void dp3(Register to, Register a, Register b) { emit(8, to, {a, b}); }
    void dp4(Register to, Register a, Register b) { emit(9, to, {a, b}); }
    void min(Register to, Register a, Register b) { emit(10, to, {a, b}); }
    void max(Register to, Register a, Register b) { emit(11, to, {a, b}); }
    void slt(Register to, Register a, Register b) { emit(12, to, {a, b}); }
    void dst(Register to, Register a, Register b) { emit(17, to, {a, b}); }  // (1, a.y * b.y, a.z, b.w)
    void lrp(Register to, Register a, Register b, Register c) { emit(18, to, {a, b, c}); }
    void m4x4(Register to, Register a, Register rows) { emit(20, to, {a, rows}); }
    void m3x3(Register to, Register a, Register rows) { if (to.mask == 0xf) to.mask = 7; emit(23, to, {a, rows}); }
    void expp(Register to, Register a) { emit(78, to, {last(a)}); }
    void texture(Register to) { emit(66, to, {}); }                           // tex
    void texture_by_alpha_red(Register to, Register from) { emit(69, to, {from}); } // texreg2ar: looked up by (from.a, from.r)
    void texture_bumped(Register to, Register bump) { emit(67, to, {bump}); }       // texbem: coordinates moved by `bump`

    std::vector<uint32_t> code() &&;                                          // with the end token

private:
    Kind kind_;
    std::vector<uint32_t> code_;
    static Register last(Register r) { if (r.swizzle == 0xe4) r.swizzle = 0xff; return r; } // of one number: w, if none is named
    void emit(uint32_t operation, Register to, std::initializer_list<Register> from);
    void destination(Register);
};
} // namespace xmn::shader::build
