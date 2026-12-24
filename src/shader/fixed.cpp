// The fixed-function vertex and pixel pipeline of Direct3D 9 as GLSL. See docs/shaders.md for the choices.
#include "shader/glsl.h"
#include "shader/shader.h"
#include <algorithm>
#include <format>

namespace xmn::shader {
namespace {
constexpr std::string_view kFixedBlock = R"(struct Light { vec4 diffuse, specular, ambient, position, direction, attenuation, cone; };
layout(XMN_UBO(5), std140) uniform FixedVertex {
    mat4 world_view[4], projection, view, texture_transform[8];
    vec4 ambient, material_diffuse, material_ambient, material_specular, material_emissive;
    float material_power, point_size, point_min, point_max;
    vec4 point_scale, fog;
    Light lights[8];
} fixed_state;
)";

enum : uint8_t { kDirectional = 3, kSpot = 2, kPoint = 1 };                         // D3DLIGHTTYPE
enum : uint8_t { kPass, kCameraNormal, kCameraPosition, kCameraReflection, kSphere }; // D3DTSS_TCI_* >> 16

// Material colour from the vertex when the vertex has it (D3DMCS_COLOR1, D3DMCS_COLOR2).
std::string material(const FixedVertexKey& k, uint8_t source, const char* name) {
    if (source == 1 && k.has_color0) return "in_color0";
    if (source == 2 && k.has_color1) return "in_color1";
    return std::format("fixed_state.material_{}", name);
}

std::string light_functions(const FixedVertexKey& k) {
    const std::span types(k.light_types.data(), std::min<size_t>(k.light_count, 8));
    std::string out = "vec3 position, normal; // view space\n";
    if (types.empty()) return out;
    out += k.specular ? "vec3 ambient, diffuse;\nvec4 specular;\n\n" : "vec3 ambient, diffuse;\n\n";
    out += "void shade(int n, vec3 direction, float strength) {\n"
           "    ambient += fixed_state.lights[n].ambient.rgb * strength;\n"
           "    float facing = dot(normal, direction);\n"
           "    if (facing <= 0.0) return;\n"
           "    diffuse += fixed_state.lights[n].diffuse.rgb * (facing * strength);\n";
    if (k.specular)
        out += std::format("    float shine = dot(normal, normalize(direction {}));\n"
                           "    if (shine > 0.0) specular += fixed_state.lights[n].specular * (pow(shine, fixed_state.material_power) * strength);\n",
                           k.local_viewer ? "- normalize(position)" : "+ vec3(0.0, 0.0, -1.0)");
    out += "}\n";
    if (std::ranges::contains(types, kDirectional)) out += "void directional_light(int n) { shade(n, -fixed_state.lights[n].direction.xyz, 1.0); }\n";
    for (const uint8_t type : {kPoint, kSpot}) {
        if (!std::ranges::contains(types, type)) continue;
        out += std::format("void {}_light(int n) {{\n"
                           "    vec3 to_light = fixed_state.lights[n].position.xyz - position;\n"
                           "    float d = length(to_light);\n"
                           "    if (d > fixed_state.lights[n].position.w || d == 0.0) return;\n"
                           "    to_light /= d;\n"
                           "    float strength = 1.0 / max(dot(fixed_state.lights[n].attenuation.xyz, vec3(1.0, d, d * d)), 1e-30);\n", type == kSpot ? "spot" : "point");
        if (type == kSpot)
            out += "    float rho = dot(-to_light, fixed_state.lights[n].direction.xyz);\n"
                   "    vec2 cone = fixed_state.lights[n].cone.xy; // cosines of the half inner and outer angles\n"
                   "    if (rho <= cone.y) return;\n"
                   "    if (rho < cone.x) strength *= pow((rho - cone.y) / (cone.x - cone.y), fixed_state.lights[n].direction.w);\n";
        out += "    shade(n, to_light, strength);\n}\n";
    }
    return out;
}

std::string texture_coordinate(const FixedVertexKey& k, unsigned stage) {
    const unsigned set = k.texcoord_index[stage] & 15, generated = k.texcoord_index[stage] >> 4;
    const uint8_t transform = k.texcoord_transform[stage];
    const bool projected = transform & 0x80;
    const unsigned count = std::min(transform & 0x7f, 4);
    unsigned size = 4;                         // components that the source has
    std::string out;
    if (generated == kPass || k.pretransformed) {
        if (set >= k.texcoord_count) return std::format("    oT{} = vec4(0.0, 0.0, 0.0, 1.0);\n", stage);
        size = (k.texcoord_sizes >> 2 * set & 3) + 1;
        const std::string in = std::format("in_texcoord{}", set);
        // Before a matrix the component after the last one is 1, so that a 3x3 matrix can move two coordinates.
        if (count && !k.pretransformed && size < 4)
            out = size == 1 ? std::format("vec4({}.x, 1.0, 0.0, 0.0)", in) : size == 2 ? std::format("vec4({}.xy, 1.0, 0.0)", in) : std::format("vec4({}.xyz, 1.0)", in);
        else out = in;
    } else {
        switch (generated) {
        case kCameraNormal: out = "vec4(normal, 1.0)"; break;
        case kCameraPosition: out = "vec4(position, 1.0)"; break;
        case kCameraReflection: out = "vec4(reflect(normalize(position), normal), 1.0)"; break;
        case kSphere: out = "vec4(sphere_map(), 0.0, 1.0)"; break;
        default: out = "vec4(0.0, 0.0, 0.0, 1.0)"; break;
        }
        size = 3;
    }
    if (count && !k.pretransformed) out = std::format("fixed_state.texture_transform[{}] * {}", stage, out);
    out = std::format("    oT{} = {};\n", stage, out);
    // The pixel stage divides by w; Direct3D divides by the last component of the set.
    const unsigned last = count ? count : size;
    if (projected && last < 4 && last > (count ? 0u : 2u)) out += std::format("    oT{0}.w = oT{0}.{1};\n", stage, "xyzw"[last - 1]);
    return out;
}
} // namespace

Result fixed_vertex(const FixedVertexKey& k) {
    Result r;
    r.info.vertex = true;
    auto input = [&](std::string& out, uint8_t location, const char* type, std::string_view name, Usage usage, uint8_t index = 0) {
        out += std::format("layout(location = {}) in {} {};\n", location, type, name);
        r.info.inputs.push_back({location, usage, index});
    };
    const bool lit = k.lighting && !k.pretransformed;
    const unsigned lights = std::min<unsigned>(k.light_count, 8);
    const unsigned weights = k.pretransformed || k.vertex_blend == 255 ? 0 : std::min<unsigned>(k.vertex_blend, 3);
    const bool blended = !k.pretransformed && (weights || (k.indexed_blend && k.vertex_blend));
    const bool indexed = blended && k.indexed_blend;
    bool generates_normal = false, sphere = false;
    if (!k.pretransformed)
        for (const uint8_t t : k.texcoord_index) {
            generates_normal |= t >> 4 == kCameraNormal || t >> 4 == kCameraReflection || t >> 4 == kSphere;
            sphere |= t >> 4 == kSphere;
        }
    const bool needs_normal = (lit && lights) || generates_normal;
    const bool scaled_points = !k.pretransformed;

    std::string& out = r.text;
    out = std::string(kDrawBlock);
    if (!k.pretransformed) out += kFixedBlock;
    out += "\n";
    input(out, InPosition, "vec4", "in_position", k.pretransformed ? Usage::PositionT : Usage::Position);
    if (weights) input(out, InBlendWeight, "vec4", "in_weights", Usage::BlendWeight);
    if (indexed) input(out, InBlendIndices, "vec4", "in_indices", Usage::BlendIndices);
    if (k.has_normal && needs_normal) input(out, InNormal, "vec3", "in_normal", Usage::Normal);
    if (k.has_point_size) input(out, InPointSize, "float", "in_point_size", Usage::PointSize);
    if (k.has_color0) input(out, InColor0, "vec4", "in_color0", Usage::Color);
    if (k.has_color1) input(out, InColor1, "vec4", "in_color1", Usage::Color, 1);
    uint32_t sets = 0;
    for (const uint8_t t : k.texcoord_index)
        if (k.pretransformed || t >> 4 == kPass) sets |= 1u << (t & 15);
    for (uint8_t n = 0; n < std::min<uint8_t>(k.texcoord_count, 8); ++n)
        if (sets >> n & 1) input(out, InTexCoord0 + n, "vec4", std::format("in_texcoord{}", n), Usage::TexCoord, n);
    const char* flat = k.flat ? "flat " : "";
    out += std::format("layout(location = 0) {0}out vec4 oD0;\nlayout(location = 1) {0}out vec4 oD1;\n", flat);
    for (unsigned n = 0; n < 8; ++n) out += std::format("layout(location = {}) out vec4 oT{};\n", 2 + n, n);
    out += "layout(location = 10) out vec2 oFog; // factor, view-space depth\ninvariant gl_Position;\n";
    if (k.clip_planes) out += "out float gl_ClipDistance[6];\n";
    out += "\n";
    if (!k.pretransformed) out += lit ? light_functions(k) : std::string("vec3 position, normal; // view space\n");
    if (needs_normal && k.has_normal)
        out += "\n// n times the inverse transpose of the upper 3x3 part, which is its cofactors divided by the determinant.\n"
               "vec3 transform_normal(mat4 m, vec3 n) {\n"
               "    vec3 a = cross(m[1].xyz, m[2].xyz), b = cross(m[2].xyz, m[0].xyz), c = cross(m[0].xyz, m[1].xyz);\n"
               "    float determinant = dot(m[0].xyz, a);\n"
               "    return (a * n.x + b * n.y + c * n.z) / (determinant == 0.0 ? 1.0 : determinant);\n"
               "}\n";
    if (sphere)
        out += "vec2 sphere_map() {\n"
               "    vec3 r = reflect(normalize(position), normal);\n"
               "    return r.xy / (2.0 * max(length(vec3(r.xy, r.z - 1.0)), 1e-20)) + 0.5;\n"
               "}\n";

    out += "\nvoid main() {\n";
    if (k.pretransformed) {
        // Screen pixels back to clip space; z already is the depth value, so the viewport's depth range is taken out again.
        out += "    float w = in_position.w == 0.0 ? 1.0 : 1.0 / in_position.w;\n"
               "    vec2 screen = (in_position.xy - draw.viewport.xy) / draw.viewport.zw;\n"
               "    float range = draw.viewport_depth.y - draw.viewport_depth.x;\n"
               "    float z = range == 0.0 ? 0.0 : (in_position.z - draw.viewport_depth.x) / range;\n"
               "    gl_Position = vec4(screen.x * 2.0 - 1.0, 1.0 - screen.y * 2.0, z, 1.0) * w;\n";
    } else {
        const bool normal = needs_normal && k.has_normal;
        if (!blended) {
            out += "    vec4 view_position = fixed_state.world_view[0] * in_position;\n";
            if (normal) out += "    normal = transform_normal(fixed_state.world_view[0], in_normal);\n";
        } else {
            out += "    vec4 view_position = vec4(0.0);\n";
            if (normal) out += "    normal = vec3(0.0);\n";
            std::string rest = "1.0";
            for (unsigned n = 0; n <= weights; ++n) {
                const char c = "xyzw"[n];
                const std::string weight = n < weights ? std::format("in_weights.{}", c) : weights ? "(" + rest + ")" : rest;
                const std::string matrix = indexed ? std::format("fixed_state.world_view[int(in_indices.{}) & 3]", c) : std::format("fixed_state.world_view[{}]", n);
                out += std::format("    view_position += {} * ({} * in_position);\n", weight, matrix);
                if (normal) out += std::format("    normal += {} * transform_normal({}, in_normal);\n", weight, matrix);
                rest += std::format(" - in_weights.{}", c);
            }
        }
        out += "    position = view_position.xyz;\n"
               "    gl_Position = fixed_state.projection * view_position;\n";
        if (needs_normal && !k.has_normal) out += "    normal = vec3(0.0);\n";
        if (normal && k.normalize_normals) out += "    normal *= inversesqrt(max(dot(normal, normal), 1e-37));\n";
    }

    // Colours
    if (lit) {
        const std::string diffuse = material(k, k.diffuse_source, "diffuse");
        std::string color = std::format("{}.rgb + {}.rgb * ", material(k, k.emissive_source, "emissive"), material(k, k.ambient_source, "ambient"));
        if (lights) {
            out += k.specular ? "    ambient = fixed_state.ambient.rgb, diffuse = vec3(0.0), specular = vec4(0.0);\n" : "    ambient = fixed_state.ambient.rgb, diffuse = vec3(0.0);\n";
            for (unsigned n = 0; n < lights; ++n) {
                const uint8_t t = k.light_types[n];
                if (t != kPoint && t != kSpot && t != kDirectional) { r.error = "unknown light type"; r.text.clear(); return r; }
                out += std::format("    {}_light({});\n", t == kPoint ? "point" : t == kSpot ? "spot" : "directional", n);
            }
            color += std::format("ambient + {}.rgb * diffuse", diffuse);
        } else color += "fixed_state.ambient.rgb";
        out += std::format("    oD0 = clamp(vec4({}, {}.a), 0.0, 1.0);\n", color, diffuse);
        out += lights && k.specular ? std::format("    oD1 = clamp({} * specular, 0.0, 1.0);\n", material(k, k.specular_source, "specular")) : "    oD1 = vec4(0.0);\n";
    } else {
        out += k.has_color0 ? "    oD0 = in_color0;\n" : "    oD0 = vec4(1.0);\n";
        out += k.has_color1 ? "    oD1 = in_color1;\n" : "    oD1 = vec4(0.0);\n";
    }
    for (unsigned n = 0; n < 8; ++n) out += texture_coordinate(k, n);

    // Fog; without a vertex mode the alpha of the vertex's specular colour is the factor.
    std::string factor = k.has_color1 ? "in_color1.a" : "1.0";
    if (k.fog_mode && !k.pretransformed) {
        out += k.range_fog ? "    float fog_distance = length(position);\n" : "    float fog_distance = abs(position.z);\n";
        if (k.fog_mode == 3) factor = "clamp((fixed_state.fog.y - fog_distance) / (fixed_state.fog.y - fixed_state.fog.x), 0.0, 1.0)";
        else if (k.fog_mode == 1) factor = "exp(-fog_distance * fixed_state.fog.z)";
        else factor = "exp(-(fog_distance * fixed_state.fog.z) * (fog_distance * fixed_state.fog.z))";
    }
    out += std::format("    oFog = vec2({}, gl_Position.w);\n", factor);

    if (scaled_points) {
        out += std::format("    float size = {};\n"
                           "    if (fixed_state.point_scale.w != 0.0) {{\n"
                           "        float d = length(position);\n"
                           "        size *= draw.viewport.w * inversesqrt(max(dot(fixed_state.point_scale.xyz, vec3(1.0, d, d * d)), 1e-30));\n"
                           "    }}\n"
                           "    gl_PointSize = clamp(size, fixed_state.point_min, fixed_state.point_max) * draw.viewport_depth.z;\n",
                           k.has_point_size ? "in_point_size" : "fixed_state.point_size");
    } else out += std::format("    gl_PointSize = {}draw.viewport_depth.z;\n", k.has_point_size ? "in_point_size * " : "");
    if (k.clip_planes) out += k.pretransformed ? "    for (int n = 0; n < 6; ++n) gl_ClipDistance[n] = 1.0;\n" : clip_distances("view_position");
    out += "}\n";
    r.info.writes_fog = r.info.writes_point_size = true;
    r.ok = true;
    return r;
}

// ---- pixel ------------------------------------------------------------------------------------------
namespace {
enum TextureOp : uint8_t { // D3DTEXTUREOP
    Disable = 1, SelectArg1, SelectArg2, Modulate, Modulate2x, Modulate4x, AddOp, AddSigned, AddSigned2x, Subtract, AddSmooth, BlendDiffuseAlpha,
    BlendTextureAlpha, BlendFactorAlpha, BlendTextureAlphaPm, BlendCurrentAlpha, Premodulate, ModulateAlphaAddColor, ModulateColorAddAlpha,
    ModulateInvAlphaAddColor, ModulateInvColorAddAlpha, BumpEnvMap, BumpEnvMapLuminance, DotProduct3, MultiplyAdd, Lerp,
};
enum : uint8_t { kDiffuse, kCurrent, kTexture, kFactor, kSpecular, kTemp, kConstant, kComplement = 0x10, kAlphaReplicate = 0x20 }; // D3DTA_*

// Bits: arg0, arg1, arg2 are read.
unsigned arguments(uint8_t op) {
    switch (op) {
    case Disable: return 0;
    case SelectArg1: case Premodulate: return 2;
    case SelectArg2: return 4;
    case BumpEnvMap: case BumpEnvMapLuminance: return 0;
    case MultiplyAdd: case Lerp: return 7;
    default: return 6;
    }
}
bool reads_texture(const FixedStage& s) {
    auto side = [](uint8_t op, uint8_t a0, uint8_t a1, uint8_t a2) {
        const unsigned used = arguments(op);
        return (used & 1 && (a0 & 15) == kTexture) || (used & 2 && (a1 & 15) == kTexture) || (used & 4 && (a2 & 15) == kTexture) || op == BlendTextureAlpha || op == BlendTextureAlphaPm;
    };
    return side(s.color_op, s.color_arg0, s.color_arg1, s.color_arg2) || (s.color_op != DotProduct3 && side(s.alpha_op, s.alpha_arg0, s.alpha_arg1, s.alpha_arg2))
           || s.color_op == BumpEnvMap || s.color_op == BumpEnvMapLuminance;
}

struct Combiner {
    unsigned stage;
    std::string current;                       // name of the CURRENT register
    std::string texel(unsigned n) const { return std::format("texel{}", n); }
    std::string base(uint8_t arg) const {
        switch (arg & 15) {
        case kDiffuse: return "v0";
        case kCurrent: return current;
        case kTexture: return texel(stage);
        case kFactor: return "draw.texture_factor";
        case kSpecular: return "v1";
        case kTemp: return "temp";
        case kConstant: return std::format("draw.stage_constant[{}]", stage);
        default: return "vec4(1.0)";
        }
    }
    // part: "" all four, ".rgb" or ".a"
    Expr argument(uint8_t arg, const std::string& part) const {
        const std::string alpha = base(arg) + ".a";
        Expr e{arg & kAlphaReplicate && part != ".a" ? (part.empty() ? "vec4(" : "vec3(") + alpha + ")" : base(arg) + part};
        return arg & kComplement ? Expr{"(" + (Expr{"1.0"} - e).text + ")"} : e;
    }
    // Result before the final clamp; `over` is set when it can leave 0..1.
    Expr combine(uint8_t op, uint8_t a0, uint8_t a1, uint8_t a2, const std::string& part, bool& over) const {
        const Expr x = argument(a1, part), y = argument(a2, part), one{"1.0"}, half{"0.5"};
        const Expr z = arguments(op) & 1 ? argument(a0, part) : Expr{};
        const Expr alpha = argument(a1 & ~kAlphaReplicate, ".a");
        auto blend = [&](const std::string& factor) { return Expr{std::format("mix({}, {}, {})", y.text, x.text, factor)}; };
        auto inverse = [&](const Expr& e) { return Expr{"(" + (one - e).text + ")"}; };
        over = false;
        switch (op) {
        case SelectArg1: return x;
        case SelectArg2: return y;
        case Modulate: return x * y;
        case Modulate2x: over = true; return Expr{"2.0"} * x * y;
        case Modulate4x: over = true; return Expr{"4.0"} * x * y;
        case AddOp: over = true; return x + y;
        case AddSigned: over = true; return x + y - half;
        case AddSigned2x: over = true; return Expr{"2.0"} * Expr{"(" + (x + y - half).text + ")"};
        case Subtract: over = true; return x - y;
        case AddSmooth: over = true; return x + y * inverse(x);
        case BlendDiffuseAlpha: return blend("v0.a");
        case BlendTextureAlpha: return blend(texel(stage) + ".a");
        case BlendFactorAlpha: return blend("draw.texture_factor.a");
        case BlendCurrentAlpha: return blend(current + ".a");
        case BlendTextureAlphaPm: over = true; return x + y * inverse({texel(stage) + ".a"});
        case ModulateAlphaAddColor: over = true; return x + alpha * y;
        case ModulateColorAddAlpha: over = true; return x * y + alpha;
        case ModulateInvAlphaAddColor: over = true; return x + inverse(alpha) * y;
        case ModulateInvColorAddAlpha: over = true; return inverse(x) * y + alpha;
        case MultiplyAdd: over = true; return z + x * y;
        case Lerp: return {std::format("mix({}, {}, {})", y.text, x.text, z.text)};
        default: return {current + part};
        }
    }
};
} // namespace

Result fixed_pixel(const FixedPixelKey& k) {
    Result r;
    unsigned count = 0;
    while (count < 8 && k.stages[count].color_op != Disable) ++count;
    uint32_t coordinates = 0;
    bool temp = false, premodulated = false;
    std::string body;
    std::string current = "v0";                // no register needed until something writes it
    int bump = -1;                             // stage whose texel moves the coordinates of this one
    for (unsigned n = 0; n < count; ++n) {
        const FixedStage& s = k.stages[n];
        if (s.color_op < Disable || s.color_op > Lerp || s.alpha_op < Disable || s.alpha_op > Lerp) return r.error = "unknown texture operation", r;
        Combiner c{n, current};
        const bool needed = reads_texture(s) || premodulated;
        if (needed && !s.texture_bound) body += std::format("    vec4 texel{} = vec4(0.0, 0.0, 0.0, 1.0);\n", n);
        else if (needed) {
            coordinates |= 1u << n, r.info.samplers |= static_cast<uint16_t>(1u << n);
            const unsigned dims = k.common.dims >> 2 * n & 3;
            const bool shadow = !dims && k.common.shadow >> n & 1;
            bool projected = dims != 1 && k.common.projected >> n & 1;
            std::string at = projected ? std::format("T{}", n) : std::format("T{}.{}", n, dims || shadow ? "xyz" : "xy");
            if (bump >= 0) {
                std::string xy = std::format("T{0}.xy{1} + draw.bump_matrix[{2}].xy * texel{2}.x + draw.bump_matrix[{2}].zw * texel{2}.y", n, projected ? std::format(" / T{}.w", n) : "", bump);
                at = dims || shadow ? std::format("vec3({}, T{}.z{})", xy, n, projected ? std::format(" / T{}.w", n) : "") : xy;
                projected = false;
            }
            std::string sample = std::format("texture{}(s{}, {})", projected ? "Proj" : "", n, at);
            if (shadow) sample = "vec4(" + sample + ")";
            if (bump >= 0 && k.stages[bump].color_op == BumpEnvMapLuminance)
                sample += std::format(" * clamp(texel{0}.z * draw.bump_luminance[{0}].x + draw.bump_luminance[{0}].y, 0.0, 1.0)", bump);
            body += std::format("    vec4 texel{} = {};\n", n, sample);
        }
        if (premodulated) { // the stage before asked to be multiplied by this texture
            if (current == "v0") body += "    vec4 current = v0;\n", current = c.current = "current";
            body += std::format("    current *= texel{};\n", n);
        }
        premodulated = s.color_op == Premodulate;
        bump = s.color_op == BumpEnvMap || s.color_op == BumpEnvMapLuminance ? static_cast<int>(n) : -1;

        const uint8_t alpha_op = s.alpha_op == BumpEnvMap || s.alpha_op == BumpEnvMapLuminance || s.alpha_op == DotProduct3 ? static_cast<uint8_t>(Disable) : s.alpha_op;
        const bool color_kept = bump >= 0;
        if (color_kept && alpha_op == Disable && !s.result_temp) continue;
        temp |= s.result_temp;
        for (const uint8_t a : {s.color_arg0, s.color_arg1, s.color_arg2, s.alpha_arg0, s.alpha_arg1, s.alpha_arg2}) temp |= (a & 15) == kTemp;
        std::string value;
        bool over = false;
        if (s.color_op == DotProduct3) {
            const Expr x = c.argument(s.color_arg1, ".rgb"), y = c.argument(s.color_arg2, ".rgb"), half{"0.5"};
            value = std::format("vec4(clamp(4.0 * dot({}, {}), 0.0, 1.0))", (x - half).text, (y - half).text);
        } else {
            // One statement for all four components when both halves do the same with the same arguments.
            const bool crossed = s.color_op >= ModulateAlphaAddColor && s.color_op <= ModulateInvColorAddAlpha;
            const unsigned used = arguments(s.color_op);
            const bool together = s.color_op == alpha_op && !crossed && !color_kept && (!(used & 1) || s.color_arg0 == s.alpha_arg0)
                                  && (!(used & 2) || s.color_arg1 == s.alpha_arg1) && (!(used & 4) || s.color_arg2 == s.alpha_arg2);
            if (together) {
                const Expr e = c.combine(s.color_op, s.color_arg0, s.color_arg1, s.color_arg2, "", over);
                value = over ? saturate(e).text : e.text;
            } else {
                bool over_alpha = false;
                const Expr rgb = c.combine(s.color_op, s.color_arg0, s.color_arg1, s.color_arg2, ".rgb", over);
                const Expr a = c.combine(alpha_op, s.alpha_arg0, s.alpha_arg1, s.alpha_arg2, ".a", over_alpha);
                value = std::format("vec4({}, {})", rgb.text, a.text);
                if (over || over_alpha) value = "clamp(" + value + ", 0.0, 1.0)";
            }
        }
        if (s.result_temp) body += std::format("    temp = {};\n", value);
        else {
            body += std::format("    {}current = {};\n", current == "v0" ? "vec4 " : "", value);
            current = "current";
        }
    }

    std::string& out = r.text;
    out = std::string(kDrawBlock);
    for (unsigned n = 0; n < 8; ++n) {
        if (!(r.info.samplers >> n & 1)) continue;
        const unsigned dims = k.common.dims >> 2 * n & 3;
        out += std::format("layout(XMN_TEX({0})) uniform {1} s{0};\n", n, dims == 1 ? "samplerCube" : dims ? "sampler3D" : k.common.shadow >> n & 1 ? "sampler2DShadow" : "sampler2D");
    }
    const char* flat = k.common.flat ? "flat " : "";
    out += std::format("\nlayout(location = 0) {0}in vec4 v0;\nlayout(location = 1) {0}in vec4 v1;\n", flat);
    for (unsigned n = 0; n < 8; ++n)
        if (coordinates >> n & 1 && !k.common.point_sprite) out += std::format("layout(location = {}) in vec4 T{};\n", 2 + n, n);
    out += "layout(location = 0) out vec4 oC0;\n";
    out += kFogFunction;
    if (k.common.alpha_test) out += kAlphaFunction;
    out += "\nvoid main() {\n";
    if (temp) out += "    vec4 temp = vec4(0.0);\n";
    for (unsigned n = 0; n < 8; ++n)
        if (coordinates >> n & 1 && k.common.point_sprite) out += std::format("    vec4 T{} = vec4(gl_PointCoord, 0.0, 1.0);\n", n);
    out += body;
    out += k.specular ? std::format("    vec3 color = clamp({}.rgb + v1.rgb, 0.0, 1.0);\n    oC0 = vec4(fogged(color), {}.a);\n", current, current)
                      : std::format("    oC0 = vec4(fogged({0}.rgb), {0}.a);\n", current);
    if (k.common.alpha_test) out += "    if (!alpha_passes(oC0.a)) discard;\n";
    out += "}\n";
    r.info.major = 1, r.info.uses_discard = k.common.alpha_test;
    r.ok = true;
    return r;
}
} // namespace xmn::shader
