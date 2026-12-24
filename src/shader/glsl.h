#pragma once
// GLSL text shared by the bytecode translator and the fixed-function generators. Private to this module.
#include <cstdint>
#include <string>
#include <string_view>

namespace xmn::shader {
// An expression with the precedence of its outermost operator, so that parentheses appear only where they matter.
struct Expr {
    enum Rank : uint8_t { Unary, Product, Sum };
    std::string text;
    Rank rank = Unary;
};
Expr operator+(const Expr&, const Expr&);
Expr operator-(const Expr&, const Expr&);
Expr operator*(const Expr&, const Expr&);
Expr negate(const Expr&);
std::string number(float);                     // literal of type float, exact
std::string vector(unsigned components, std::string_view scalar); // vec3(x), or x for one component
Expr saturate(const Expr&);

constexpr const char* kSwizzles[16] = {"", "x", "y", "xy", "z", "xz", "yz", "xyz", "w", "xw", "yw", "xyw", "zw", "xzw", "yzw", "xyzw"}; // by write mask

extern const std::string_view kDrawBlock;      // uniform DrawParams { ... } draw;
extern const std::string_view kFogFunction;    // vec3 fogged(vec3), reads varying 10
extern const std::string_view kAlphaFunction;  // bool alpha_passes(float)
std::string clip_distances(std::string_view position); // statements for main()
} // namespace xmn::shader
