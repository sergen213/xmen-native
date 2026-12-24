#include "render/enhanced/soft_particles.h"

namespace xmn::render::enhanced {
std::optional<SoftBlend> soft_blend(const gpu::BlendTarget& b) {
    using enum gpu::Blend;
    if (!b.enable || b.op != gpu::BlendOp::Add) return {};
    if (b.src == SrcAlpha && (b.dst == InvSrcAlpha || b.dst == One)) return SoftBlend::Alpha;
    if (b.src == One && (b.dst == One || b.dst == InvSrcAlpha || b.dst == InvSrcColor)) return SoftBlend::Add;
    if (b.src == InvDstColor && b.dst == One) return SoftBlend::Add;
    if ((b.src == DstColor && b.dst == Zero) || (b.src == Zero && b.dst == SrcColor)) return SoftBlend::Multiply;
    return {};
}
std::string_view soft_declarations() {
    return R"(layout(XMN_UBO(6), std140) uniform XmnSoft { vec4 xmn_soft; };
layout(XMN_TEX(20)) uniform sampler2D xmn_scene_distance;
float xmn_softness() {
    float own = xmn_soft.x / min(gl_FragCoord.z - xmn_soft.y, -1e-9);
    return clamp((texelFetch(xmn_scene_distance, ivec2(gl_FragCoord.xy), 0).r - own) * xmn_soft.z, 0.0, 1.0);
}
)";
}
std::string soft_code(SoftBlend how) {
    switch (how) {
    case SoftBlend::Alpha: return "    oC0.a *= xmn_softness();\n";
    case SoftBlend::Add: return "    oC0 *= xmn_softness();\n";
    case SoftBlend::Multiply: return "    oC0.rgb = mix(vec3(1.0), oC0.rgb, xmn_softness());\n";
    }
    return {};
}
SoftBlock soft_block(const FrameBlock& f, float metres) { return {{f.depth[0], f.depth[1], 1 / (metres * f.depth[2]), 0}}; }
} // namespace xmn::render::enhanced
