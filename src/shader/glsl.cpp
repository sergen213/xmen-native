#include "shader/glsl.h"
#include "shader/shader.h"
#include <bit>
#include <charconv>
#include <cmath>
#include <format>

namespace xmn::shader {
namespace {
std::string within(const Expr& e, Expr::Rank most) { return e.rank > most ? "(" + e.text + ")" : e.text; }
}

Expr operator+(const Expr& a, const Expr& b) {
    if (b.text.starts_with('-') && b.rank != Expr::Sum) return {a.text + " - " + b.text.substr(1), Expr::Sum};
    return {a.text + " + " + within(b, Expr::Product), Expr::Sum};
}
Expr operator-(const Expr& a, const Expr& b) {
    if (b.text.starts_with('-') && b.rank != Expr::Sum) return {a.text + " + " + b.text.substr(1), Expr::Sum};
    return {a.text + " - " + within(b, Expr::Product), Expr::Sum};
}
Expr operator*(const Expr& a, const Expr& b) { return {within(a, Expr::Product) + " * " + within(b, Expr::Unary), Expr::Product}; }
Expr negate(const Expr& a) {
    if (a.text.starts_with('-') && a.rank == Expr::Unary) return {a.text.substr(1)};
    return {"-" + within(a, Expr::Unary)};
}
std::string number(float v) {
    if (!std::isfinite(v)) return std::format("uintBitsToFloat(0x{:08x}u)", std::bit_cast<uint32_t>(v));
    char b[32];
    std::string t(b, std::to_chars(b, b + sizeof b, v).ptr);
    if (t.find_first_of(".e") == t.npos) t += ".0";
    return t;
}
std::string vector(unsigned components, std::string_view scalar) {
    return components == 1 ? std::string(scalar) : std::format("vec{}({})", components, scalar);
}
Expr saturate(const Expr& e) { return {"clamp(" + e.text + ", 0.0, 1.0)"}; }

const std::string_view kDrawBlock = R"(layout(XMN_UBO(4), std140) uniform DrawParams {
    float alpha_ref;
    uint alpha_func, fog_enable, fog_mode;
    float fog_start, fog_end, fog_density;
    uint clip_mask;
    vec4 fog_color, texture_factor, bump_matrix[8], bump_luminance[8], stage_constant[8], clip_plane[6], viewport, viewport_depth;
} draw;
)";

const std::string_view kFogFunction = R"(layout(location = 10) in vec2 v_fog; // factor, view-space depth

vec3 fogged(vec3 color) {
    if (draw.fog_enable == 0u) return color;
    float factor = v_fog.x;
    if (draw.fog_enable != 1u) {
        float depth = draw.fog_enable == 2u ? gl_FragCoord.z : v_fog.y;
        if (draw.fog_mode == 3u) factor = (draw.fog_end - depth) / (draw.fog_end - draw.fog_start);
        else {
            float d = depth * draw.fog_density;
            factor = exp(draw.fog_mode == 1u ? -d : -d * d);
        }
    }
    return mix(draw.fog_color.rgb, color, clamp(factor, 0.0, 1.0));
}
)";

// Compared in steps of 1/255, the precision of the reference value and of the targets of the time.
const std::string_view kAlphaFunction = R"(
bool alpha_passes(float alpha) {
    float a = round(clamp(alpha, 0.0, 1.0) * 255.0), reference = round(draw.alpha_ref * 255.0);
    switch (draw.alpha_func) {
    case 1u: return false;
    case 2u: return a < reference;
    case 3u: return a == reference;
    case 4u: return a <= reference;
    case 5u: return a > reference;
    case 6u: return a != reference;
    case 7u: return a >= reference;
    default: return true;
    }
}
)";

std::string clip_distances(std::string_view position) {
    return std::format("    for (int n = 0; n < 6; ++n)\n"
                       "        gl_ClipDistance[n] = (draw.clip_mask >> n & 1u) != 0u ? dot({}, draw.clip_plane[n]) : 1.0;\n", position);
}

std::string inject_epilogue(const std::string& text, std::string_view declarations, std::string_view code) {
    const size_t entry = text.rfind("void main()"), end = text.rfind('}');
    if (entry == text.npos || end == text.npos || end < entry) return text;
    std::string out;
    out.reserve(text.size() + declarations.size() + code.size() + 2);
    out.append(text, 0, entry).append(declarations).append("\n");
    out.append(text, entry, end - entry).append(code).append("\n").append(text, end);
    return out;
}
} // namespace xmn::shader
