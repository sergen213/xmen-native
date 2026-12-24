// Turns the current device state into recorded draws.
#include "d3d9/objects.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <ctime>
#include <unordered_map>

namespace xmn::d3d9 {
FrameSink* g_sink = nullptr;
FrontEndOptions g_options;
Device* g_device = nullptr;
namespace {
void (*g_frame_hook)(Frame&) = nullptr;
float f(uint32_t v) { return std::bit_cast<float>(v); }
void color(float (&out)[4], uint32_t argb) { out[0] = float(argb >> 16 & 255) / 255; out[1] = float(argb >> 8 & 255) / 255; out[2] = float(argb & 255) / 255; out[3] = float(argb >> 24) / 255; }
Matrix multiply(const Matrix& a, const Matrix& b) {
    Matrix r;
    for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) r.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j] + a.m[i][3] * b.m[3][j];
    return r;
}
const Matrix& transform(uint32_t which) { return g_device->state.transforms[which]; }

// ---- pipelines --------------------------------------------------------------------------------------------------------
// All fields that make two pipelines different, flattened so that hashing and comparing are cheap.
struct PipelineKey {
    std::array<uint32_t, 64> words{};
    uint32_t used = 0;
    void add(uint32_t v) { if (used < words.size()) words[used] = v; ++used; }
    bool operator==(const PipelineKey& o) const { return used == o.used && std::equal(words.begin(), words.begin() + std::min<uint32_t>(used, 64), o.words.begin()); }
};
struct KeyHash {
    size_t operator()(const PipelineKey& k) const {
        uint64_t h = k.used;
        for (uint32_t i = 0; i < k.used && i < 64; ++i) { h = (h ^ k.words[i]) * 0x9fb21c651e98df25ull; h ^= h >> 32; }
        return h;
    }
};
std::unordered_map<PipelineKey, std::unique_ptr<PipelineState>, KeyHash> g_pipelines;

gpu::Compare compare(uint32_t v) { return gpu::Compare(std::clamp(v, 1u, 8u) - 1); }
gpu::StencilOp stencil_op(uint32_t v) {
    using S = gpu::StencilOp;
    switch (v) { case 2: return S::Zero; case 3: return S::Replace; case 4: return S::IncrementClamp; case 5: return S::DecrementClamp; case 6: return S::Invert; case 7: return S::IncrementWrap; case 8: return S::DecrementWrap; default: return S::Keep; }
}
gpu::Blend blend(uint32_t v) {
    using B = gpu::Blend;
    switch (v) {
    case 1: return B::Zero; case 2: return B::One; case 3: return B::SrcColor; case 4: return B::InvSrcColor; case 5: case 12: return B::SrcAlpha; case 6: case 13: return B::InvSrcAlpha;
    case 7: return B::DstAlpha; case 8: return B::InvDstAlpha; case 9: return B::DstColor; case 10: return B::InvDstColor; case 11: return B::SrcAlphaSaturate; case 14: return B::Constant; case 15: return B::InvConstant;
    default: return B::One;
    }
}
gpu::BlendOp blend_op(uint32_t v) { return v >= 1 && v <= 5 ? gpu::BlendOp(v - 1) : gpu::BlendOp::Add; }

struct DeclType { gpu::VertexFormat format; uint8_t components, bytes; };
DeclType decl_type(uint32_t t) {
    using V = gpu::VertexFormat;
    switch (t) {
    case 0: return {V::Float1, 1, 4}; case 1: return {V::Float2, 2, 8}; case 2: return {V::Float3, 3, 12}; case 3: return {V::Float4, 4, 16}; case 4: return {V::Color, 4, 4};
    case 5: return {V::UByte4, 4, 4}; case 6: return {V::Short2, 2, 4}; case 7: return {V::Short4, 4, 8}; case 8: return {V::UByte4N, 4, 4}; case 9: return {V::Short2N, 2, 4};
    case 10: return {V::Short4N, 4, 8}; case 11: return {V::UShort2N, 2, 4}; case 12: return {V::UShort4N, 4, 8}; case 15: return {V::Half2, 2, 4}; case 16: return {V::Half4, 4, 8};
    default: return {V::Float4, 4, 16};
    }
}

struct Current {                                         // of the pipeline that g_device->draw.pipeline describes
    std::array<uint8_t, 4> stream_map{};                 // compact slot -> Direct3D stream
    uint8_t stream_count = 0;
    bool valid = false;
    uint16_t samplers = 0;
    uint16_t shadow = 0;
} g_current;

// Vertex texture coordinate sizes and flags of the fixed-function vertex stage.
void fixed_vertex_key(shader::FixedVertexKey& k, const Declaration& d) {
    const State& s = g_device->state;
    const auto& rs = s.rs;
    for (const auto& e : d.elements) {
        const shader::Usage u = shader::Usage(e.usage);
        if (u == shader::Usage::PositionT) k.pretransformed = true;
        else if (u == shader::Usage::Normal && !e.index) k.has_normal = true;
        else if (u == shader::Usage::PointSize) k.has_point_size = true;
        else if (u == shader::Usage::Color) (e.index ? k.has_color1 : k.has_color0) = true;
        else if (u == shader::Usage::TexCoord && e.index < 8) {
            k.texcoord_count = std::max<uint8_t>(k.texcoord_count, uint8_t(e.index + 1));
            k.texcoord_sizes = uint16_t(k.texcoord_sizes | (decl_type(e.type).components - 1) << (2 * e.index));
        }
    }
    k.flat = rs[RS_SHADEMODE] == 1;
    k.clip_planes = rs[RS_CLIPPLANEENABLE] && !k.pretransformed;
    if (rs[RS_FOGENABLE] && !rs[RS_FOGTABLEMODE] && !k.pretransformed) { k.fog_mode = uint8_t(rs[RS_FOGVERTEXMODE]); k.range_fog = k.fog_mode && rs[RS_RANGEFOGENABLE]; }
    if (!k.pretransformed) {
        k.lighting = rs[RS_LIGHTING];
        if (k.lighting) {
            k.normalize_normals = rs[RS_NORMALIZENORMALS] && k.has_normal;
            k.specular = rs[RS_SPECULARENABLE];
            k.local_viewer = k.specular && rs[RS_LOCALVIEWER];
            const auto source = [&](uint32_t v) { return uint8_t(!rs[RS_COLORVERTEX] || (v == 1 && !k.has_color0) || (v == 2 && !k.has_color1) ? 0 : v); };
            k.diffuse_source = source(rs[RS_DIFFUSEMATERIALSOURCE]); k.specular_source = source(rs[RS_SPECULARMATERIALSOURCE]);
            k.ambient_source = source(rs[RS_AMBIENTMATERIALSOURCE]); k.emissive_source = source(rs[RS_EMISSIVEMATERIALSOURCE]);
            for (const auto& [i, on] : s.light_enabled) if (on && k.light_count < 8) if (const auto l = s.lights.find(i); l != s.lights.end()) k.light_types[k.light_count++] = uint8_t(l->second.type);
        }
        const uint32_t vb = rs[RS_VERTEXBLEND];
        k.vertex_blend = vb == 256 ? 255 : vb <= 3 ? uint8_t(vb) : 0;
        k.indexed_blend = k.vertex_blend && rs[RS_INDEXEDVERTEXBLENDENABLE];
    }
    for (uint32_t i = 0; i < 8; ++i) {
        const auto& t = s.tss[i];
        if (!s.ps && t[TSS_COLOROP] <= 1) break;
        const uint32_t tci = t[TSS_TEXCOORDINDEX];
        k.texcoord_index[i] = uint8_t((tci & 15) | (tci >> 16 & 15) << 4);
        const uint32_t ttf = t[TSS_TEXTURETRANSFORMFLAGS];
        k.texcoord_transform[i] = uint8_t(k.pretransformed ? ttf >> 8 << 7 : (ttf & 7) | (ttf & 0x100 ? 0x80 : 0));
    }
}
void without_texture(uint8_t& op, uint8_t& arg1, uint8_t& arg2, uint8_t& arg0) {
    constexpr uint8_t select1 = 2, select2 = 3, multiply_add = 25, lerp = 26, current = 1, texture = 2;
    const bool needed = ((arg1 & 15) == texture && op != select2) || ((arg2 & 15) == texture && op != select1) || ((arg0 & 15) == texture && (op == multiply_add || op == lerp));
    if (op > 1 && needed) { op = select1; arg1 = arg2 = arg0 = current; }
}
void pixel_keys(shader::PixelKey& k, shader::FixedPixelKey& fixed, uint16_t& samplers) {
    const State& s = g_device->state;
    const auto& rs = s.rs;
    if (s.ps) samplers = s.ps->resource->info.samplers;
    else {
        samplers = 0;
        for (uint32_t i = 0; i < 8; ++i) {
            const auto& t = s.tss[i];
            if (t[TSS_COLOROP] <= 1) break;
            shader::FixedStage& st = fixed.stages[i];
            st = {uint8_t(t[TSS_COLOROP]), uint8_t(t[TSS_COLORARG1]), uint8_t(t[TSS_COLORARG2]), uint8_t(t[TSS_COLORARG0]), uint8_t(t[TSS_ALPHAOP]), uint8_t(t[TSS_ALPHAARG1]), uint8_t(t[TSS_ALPHAARG2]), uint8_t(t[TSS_ALPHAARG0]),
                  (t[TSS_RESULTARG] & 15) == 5, s.textures[i] != nullptr};
            if (s.textures[i]) samplers = uint16_t(samplers | 1u << i);
            else { // without a texture, an operation that needs it passes on what the stage before it made
                without_texture(st.color_op, st.color_arg1, st.color_arg2, st.color_arg0);
                without_texture(st.alpha_op, st.alpha_arg1, st.alpha_arg2, st.alpha_arg0);
            }
        }
        fixed.specular = rs[RS_SPECULARENABLE];
    }
    for (uint32_t i = 0; i < 16; ++i) {
        if (!(samplers >> i & 1)) continue;
        const Texture* t = s.textures[i];
        if (t && t->type != RTYPE_TEXTURE) k.dims |= uint64_t(t->type == RTYPE_CUBETEXTURE ? 1 : 2) << (2 * i);
        if (t && t->format.depth) k.shadow = uint16_t(k.shadow | 1u << i);
        if (i < 8 && s.tss[i][TSS_TEXTURETRANSFORMFLAGS] & 0x100 && (!s.ps || (s.ps->resource->info.major == 1 && s.ps->resource->info.minor < 4))) k.projected = uint16_t(k.projected | 1u << i);
    }
    k.flat = rs[RS_SHADEMODE] == 1;
    k.alpha_test = rs[RS_ALPHATESTENABLE] && rs[RS_ALPHAFUNC] != 8;
}

bool build_pipeline(uint32_t primitive, uint32_t user_stride) { // user_stride: of stream 0 when the vertices come with the call
    Device& dev = *g_device;
    const State& s = dev.state;
    const auto& rs = s.rs;
    if (!s.declaration) return false;
    const bool pretransformed = std::ranges::any_of(s.declaration->elements, [](const VertexElement& e) { return e.usage == uint8_t(shader::Usage::PositionT); });
    const Shader* vs = pretransformed ? nullptr : s.vs;       // pre-transformed vertices skip the vertex shader

    PipelineState p;
    p.vs = vs ? vs->resource : nullptr;
    p.ps = s.ps ? s.ps->resource : nullptr;
    p.vs_hash = p.vs ? p.vs->hash : 0;
    p.ps_hash = p.ps ? p.ps->hash : 0;
    if (vs) { p.vertex_key.flat = rs[RS_SHADEMODE] == 1; p.vertex_key.clip_planes = rs[RS_CLIPPLANEENABLE]; }
    else fixed_vertex_key(p.fixed_vertex, *s.declaration);
    uint16_t samplers = 0;
    pixel_keys(p.pixel_key, p.fixed_pixel, samplers);
    p.pixel_key.point_sprite = primitive == 1 && rs[RS_POINTSPRITEENABLE];
    p.fixed_pixel.common = p.pixel_key;

    // Vertex inputs. Streams are renumbered so that the few in use are the first ones.
    gpu::PipelineDesc& g = p.desc;
    Current cur;
    cur.samplers = samplers;
    cur.shadow = p.pixel_key.shadow;
    const auto slot_of = [&](uint32_t stream) -> int {
        for (int i = 0; i < cur.stream_count; ++i) if (cur.stream_map[size_t(i)] == stream) return i;
        if (cur.stream_count == cur.stream_map.size()) return -1;
        cur.stream_map[cur.stream_count] = uint8_t(stream);
        return cur.stream_count++;
    };
    const auto input = [&](uint8_t location, shader::Usage usage, uint8_t index) {
        gpu::Attribute a{location, uint8_t(kDefaultStream), gpu::VertexFormat::Float4, 0};
        for (const auto& e : s.declaration->elements) {
            if (e.index != index || (e.usage != uint8_t(usage) && !(usage == shader::Usage::Position && e.usage == uint8_t(shader::Usage::PositionT)))) continue;
            if (user_stride ? e.stream != 0 : e.stream >= 16 || !s.streams[e.stream].buffer) continue;
            const int slot = slot_of(e.stream);
            if (slot < 0) { log::error(Cat::Direct3D, "a draw uses more than four vertex streams"); break; }
            a.stream = uint8_t(slot); a.format = decl_type(e.type).format; a.offset = e.offset;
            if (usage == shader::Usage::Position && !index) { p.position_stream = int8_t(slot); p.position_offset = e.offset; p.position_format = a.format; }
            if (usage == shader::Usage::Normal && !index) { p.normal_stream = int8_t(slot); p.normal_offset = e.offset; p.normal_format = a.format; }
            break;
        }
        g.attributes[g.attribute_count++] = a;
    };
    if (vs) { for (const auto& i : vs->resource->info.inputs) if (g.attribute_count < gpu::kMaxAttributes) input(i.reg, i.usage, i.index); }
    else {
        const auto& k = p.fixed_vertex;
        input(shader::InPosition, shader::Usage::Position, 0);
        if (k.vertex_blend && k.vertex_blend != 255) input(shader::InBlendWeight, shader::Usage::BlendWeight, 0);
        if (k.indexed_blend) input(shader::InBlendIndices, shader::Usage::BlendIndices, 0);
        if (k.has_normal) input(shader::InNormal, shader::Usage::Normal, 0);
        if (k.has_point_size) input(shader::InPointSize, shader::Usage::PointSize, 0);
        if (k.has_color0) input(shader::InColor0, shader::Usage::Color, 0);
        if (k.has_color1) input(shader::InColor1, shader::Usage::Color, 1);
        for (uint8_t i = 0; i < k.texcoord_count; ++i) input(uint8_t(shader::InTexCoord0 + i), shader::Usage::TexCoord, i);
    }
    for (int i = 0; i < cur.stream_count; ++i) {
        const Stream& st = s.streams[cur.stream_map[size_t(i)]];
        g.strides[size_t(i)] = uint16_t(user_stride ? user_stride : st.stride);
        if (!user_stride && st.frequency & 0x80000000) g.instance_streams = uint16_t(g.instance_streams | 1u << i);
    }

    g.topology = primitive == 1 ? gpu::Topology::Points : primitive == 2 ? gpu::Topology::Lines : primitive == 3 ? gpu::Topology::LineStrip : primitive == 5 ? gpu::Topology::TriangleStrip : gpu::Topology::Triangles;
    g.cull = rs[RS_CULLMODE] == 2 ? gpu::Cull::Clockwise : rs[RS_CULLMODE] == 3 ? gpu::Cull::CounterClockwise : gpu::Cull::None;
    g.wireframe = rs[RS_FILLMODE] == 2;
    if (dev.depth) {
        g.depth_test = rs[RS_ZENABLE];
        g.depth_write = rs[RS_ZENABLE] && rs[RS_ZWRITEENABLE];
        g.depth_compare = compare(rs[RS_ZFUNC]);
        g.stencil = rs[RS_STENCILENABLE] && dev.depth->texture->format.stencil;
    }
    if (!g.depth_test) { g.depth_write = false; g.depth_compare = gpu::Compare::Always; }
    if (g.stencil) {
        g.front = {stencil_op(rs[RS_STENCILFAIL]), stencil_op(rs[RS_STENCILZFAIL]), stencil_op(rs[RS_STENCILPASS]), compare(rs[RS_STENCILFUNC])};
        g.back = rs[RS_TWOSIDEDSTENCILMODE] ? gpu::StencilFace{stencil_op(rs[RS_CCW_STENCILFAIL]), stencil_op(rs[RS_CCW_STENCILZFAIL]), stencil_op(rs[RS_CCW_STENCILPASS]), compare(rs[RS_CCW_STENCILFUNC])} : g.front;
        g.stencil_read = uint8_t(rs[RS_STENCILMASK]); g.stencil_write = uint8_t(rs[RS_STENCILWRITEMASK]);
    }
    gpu::BlendTarget b;
    b.enable = rs[RS_ALPHABLENDENABLE];
    if (b.enable) {
        b.src = blend(rs[RS_SRCBLEND]); b.dst = blend(rs[RS_DESTBLEND]); b.op = blend_op(rs[RS_BLENDOP]);
        if (rs[RS_SRCBLEND] == 12) { b.src = gpu::Blend::SrcAlpha; b.dst = gpu::Blend::InvSrcAlpha; }       // BOTHSRCALPHA
        if (rs[RS_SRCBLEND] == 13) { b.src = gpu::Blend::InvSrcAlpha; b.dst = gpu::Blend::SrcAlpha; }
        const auto alpha = [](gpu::Blend v) { return v == gpu::Blend::SrcColor ? gpu::Blend::SrcAlpha : v == gpu::Blend::InvSrcColor ? gpu::Blend::InvSrcAlpha : v == gpu::Blend::DstColor ? gpu::Blend::DstAlpha : v == gpu::Blend::InvDstColor ? gpu::Blend::InvDstAlpha : v; };
        if (rs[RS_SEPARATEALPHABLENDENABLE]) { b.src_alpha = alpha(blend(rs[RS_SRCBLENDALPHA])); b.dst_alpha = alpha(blend(rs[RS_DESTBLENDALPHA])); b.op_alpha = blend_op(rs[RS_BLENDOPALPHA]); }
        else { b.src_alpha = alpha(b.src); b.dst_alpha = alpha(b.dst); b.op_alpha = b.op; }
    }
    const uint32_t masks[4] = {rs[RS_COLORWRITEENABLE], rs[RS_COLORWRITEENABLE1], rs[RS_COLORWRITEENABLE2], rs[RS_COLORWRITEENABLE3]};
    uint32_t opaque = 0;                                          // targets without alpha: it reads as one
    for (size_t i = 0; i < 4; ++i) {
        if (i && !dev.targets[i]) continue;
        g.blend[i] = b;
        g.blend[i].write_mask = uint8_t(masks[i] & 15);
        if (!b.enable || !dev.targets[i] || has_alpha(dev.targets[i]->texture->format)) continue;
        opaque |= 1u << i;
        for (gpu::Blend* v : {&g.blend[i].src, &g.blend[i].dst, &g.blend[i].src_alpha, &g.blend[i].dst_alpha}) {
            if (*v == gpu::Blend::DstAlpha) *v = gpu::Blend::One;
            if (*v == gpu::Blend::InvDstAlpha || *v == gpu::Blend::SrcAlphaSaturate) *v = gpu::Blend::Zero;
        }
    }
    g.sample_mask = dev.targets[0] && dev.targets[0]->texture->samples > 1 ? rs[RS_MULTISAMPLEMASK] : ~0u;

    PipelineKey key;
    key.add(p.vs ? p.vs->id : 0); key.add(p.ps ? p.ps->id : 0);
    key.add(uint32_t(p.vertex_key.flat) | uint32_t(p.vertex_key.clip_planes) << 1 | uint32_t(p.pixel_key.flat) << 2 | uint32_t(p.pixel_key.alpha_test) << 3 | uint32_t(p.pixel_key.point_sprite) << 4 | uint32_t(g.wireframe) << 5 |
            uint32_t(g.depth_test) << 6 | uint32_t(g.depth_write) << 7 | uint32_t(g.stencil) << 8 | uint32_t(g.topology) << 9 | uint32_t(g.cull) << 13 | uint32_t(g.depth_compare) << 16 | uint32_t(g.attribute_count) << 20);
    key.add(uint32_t(p.pixel_key.dims)); key.add(uint32_t(p.pixel_key.projected) | uint32_t(p.pixel_key.shadow) << 16);
    key.add(g.sample_mask); key.add(g.instance_streams);
    if (!vs) {
        const auto& k = p.fixed_vertex;
        key.add(uint32_t(k.pretransformed) | uint32_t(k.has_normal) << 1 | uint32_t(k.has_color0) << 2 | uint32_t(k.has_color1) << 3 | uint32_t(k.has_point_size) << 4 | uint32_t(k.lighting) << 5 | uint32_t(k.normalize_normals) << 6 |
                uint32_t(k.local_viewer) << 7 | uint32_t(k.specular) << 8 | uint32_t(k.indexed_blend) << 9 | uint32_t(k.range_fog) << 10 | uint32_t(k.flat) << 11 | uint32_t(k.clip_planes) << 12 | uint32_t(k.fog_mode) << 13 |
                uint32_t(k.diffuse_source) << 16 | uint32_t(k.specular_source) << 18 | uint32_t(k.ambient_source) << 20 | uint32_t(k.emissive_source) << 22 | uint32_t(k.vertex_blend) << 24);
        key.add(uint32_t(k.texcoord_count) | uint32_t(k.light_count) << 8 | uint32_t(k.texcoord_sizes) << 16);
        for (const auto* a : {&k.texcoord_index, &k.texcoord_transform, &k.light_types}) { uint32_t w[2]; std::memcpy(w, a->data(), 8); key.add(w[0]); key.add(w[1]); }
    }
    if (!p.ps) {
        key.add(p.fixed_pixel.specular);
        for (const auto& st : p.fixed_pixel.stages) {
            if (st.color_op <= 1) break;
            key.add(uint32_t(st.color_op) | uint32_t(st.alpha_op) << 8 | uint32_t(st.result_temp) << 16 | uint32_t(st.texture_bound) << 17);
            key.add(uint32_t(st.color_arg1) | uint32_t(st.color_arg2) << 8 | uint32_t(st.color_arg0) << 16);
            key.add(uint32_t(st.alpha_arg1) | uint32_t(st.alpha_arg2) << 8 | uint32_t(st.alpha_arg0) << 16);
        }
    }
    for (uint32_t i = 0; i < g.attribute_count; ++i) { const auto& a = g.attributes[i]; key.add(uint32_t(a.location) | uint32_t(a.stream) << 5 | uint32_t(a.format) << 9 | uint32_t(a.offset) << 16); }
    key.add(uint32_t(g.strides[0]) | uint32_t(g.strides[1]) << 16); key.add(uint32_t(g.strides[2]) | uint32_t(g.strides[3]) << 16);
    if (g.stencil) {
        for (const auto* fc : {&g.front, &g.back}) key.add(uint32_t(fc->fail) | uint32_t(fc->depth_fail) << 8 | uint32_t(fc->pass) << 16 | uint32_t(fc->compare) << 24);
        key.add(uint32_t(g.stencil_read) | uint32_t(g.stencil_write) << 8);
    }
    if (b.enable) key.add(uint32_t(b.src) | uint32_t(b.dst) << 4 | uint32_t(b.op) << 8 | uint32_t(b.src_alpha) << 12 | uint32_t(b.dst_alpha) << 16 | uint32_t(b.op_alpha) << 20 | 1u << 31);
    key.add(uint32_t(g.blend[0].write_mask) | uint32_t(g.blend[1].write_mask) << 4 | uint32_t(g.blend[2].write_mask) << 8 | uint32_t(g.blend[3].write_mask) << 12 | uint32_t(b.enable) << 16 | opaque << 17);
    if (key.used > key.words.size()) { log::error(Cat::Direct3D, "pipeline key of {} words", key.used); return false; }

    auto& slot = g_pipelines[key];
    if (!slot) {
        p.id = uint32_t(g_pipelines.size());
        slot = std::make_unique<PipelineState>(p);
        g_counters.pipelines = p.id;
        log::trace(Cat::Direct3D, "pipeline {}: vs {} ps {} topology {} blend {}", p.id, p.vs ? p.vs->id : 0, p.ps ? p.ps->id : 0, int(g.topology), b.enable);
    }
    cur.valid = true;
    g_current = cur;
    dev.draw.pipeline = slot.get();
    dev.draw.vs = p.vs;
    dev.draw.ps = p.ps;
    return true;
}

// A block that has the same content as the last one of its kind is shared: the game sets much state back and forth.
uint32_t put_changed(uint32_t last, const void* block, size_t bytes) {
    const auto& data = g_device->frame->data;
    if (last != kNone && last + bytes <= data.size() && std::memcmp(data.data() + last, block, bytes) == 0) return last;
    return put(block, bytes);
}

// ---- uniform blocks ---------------------------------------------------------------------------------------------------------
void put_params(Draw& d) {
    const State& s = g_device->state;
    const auto& rs = s.rs;
    shader::DrawParams p;
    p.alpha_ref = float(rs[RS_ALPHAREF] & 255) / 255;
    p.alpha_func = rs[RS_ALPHATESTENABLE] ? rs[RS_ALPHAFUNC] : 8;
    if (rs[RS_FOGENABLE]) {
        const Matrix& projection = transform(TS_PROJECTION);
        const bool affine = projection.m[0][3] == 0 && projection.m[1][3] == 0 && projection.m[2][3] == 0 && projection.m[3][3] == 1;
        p.fog_enable = !rs[RS_FOGTABLEMODE] ? 1 : affine ? 2 : 3;
        p.fog_mode = rs[RS_FOGTABLEMODE];
    }
    p.fog_start = f(rs[RS_FOGSTART]); p.fog_end = f(rs[RS_FOGEND]); p.fog_density = f(rs[RS_FOGDENSITY]);
    p.clip_mask = rs[RS_CLIPPLANEENABLE];
    color(p.fog_color, rs[RS_FOGCOLOR]);
    color(p.texture_factor, rs[RS_TEXTUREFACTOR]);
    for (size_t i = 0; i < 8; ++i) {
        const auto& t = s.tss[i];
        p.bump_matrix[i][0] = f(t[TSS_BUMPENVMAT00]); p.bump_matrix[i][1] = f(t[TSS_BUMPENVMAT01]); p.bump_matrix[i][2] = f(t[TSS_BUMPENVMAT10]); p.bump_matrix[i][3] = f(t[TSS_BUMPENVMAT11]);
        p.bump_luminance[i][0] = f(t[TSS_BUMPENVLSCALE]); p.bump_luminance[i][1] = f(t[TSS_BUMPENVLOFFSET]);
        color(p.stage_constant[i], t[TSS_CONSTANT]);
    }
    std::memcpy(p.clip_plane, s.clip_planes.data(), sizeof p.clip_plane);
    if (rs[RS_CLIPPLANEENABLE] && !d.vs) { // fixed function gives the planes in world space; the shader tests view space
        const Matrix& v = transform(TS_VIEW);
        // plane_view = plane_world * transpose(inverse(view)) ; the view matrix is rigid with uniform scale in practice
        for (size_t i = 0; i < 6; ++i) {
            const auto& w = s.clip_planes[i];
            float o[4]{};
            for (int c = 0; c < 3; ++c) o[c] = w[0] * v.m[0][c] + w[1] * v.m[1][c] + w[2] * v.m[2][c];
            o[3] = w[3] - (o[0] * v.m[3][0] + o[1] * v.m[3][1] + o[2] * v.m[3][2]);
            std::memcpy(p.clip_plane[i], o, sizeof o);
        }
    }
    const Viewport& vp = s.viewport;
    p.viewport[0] = float(vp.x); p.viewport[1] = float(vp.y); p.viewport[2] = float(vp.width); p.viewport[3] = float(vp.height);
    p.viewport_depth[0] = vp.min_z; p.viewport_depth[1] = vp.max_z;
    p.viewport_depth[2] = d.vs && !d.vs->info.writes_point_size ? f(rs[RS_POINTSIZE]) : 1;
    d.params = put_changed(d.params, &p, sizeof p);
}
void put_fixed_vertex(Draw& d) {
    const State& s = g_device->state;
    const auto& rs = s.rs;
    shader::FixedVertex v{};
    const Matrix& view = transform(TS_VIEW);
    for (uint32_t i = 0; i < 4; ++i) { const Matrix m = multiply(transform(TS_WORLD + i), view); std::memcpy(v.world_view[i], &m, 64); }
    std::memcpy(v.projection, &transform(TS_PROJECTION), 64);
    std::memcpy(v.view, &view, 64);
    for (uint32_t i = 0; i < 8; ++i) std::memcpy(v.texture[i], &transform(TS_TEXTURE0 + i), 64);
    color(v.ambient, rs[RS_AMBIENT]);
    std::memcpy(v.material_diffuse, s.material.diffuse, 16); std::memcpy(v.material_ambient, s.material.ambient, 16);
    std::memcpy(v.material_specular, s.material.specular, 16); std::memcpy(v.material_emissive, s.material.emissive, 16);
    v.material_power = s.material.power;
    v.point_size = f(rs[RS_POINTSIZE]); v.point_min = f(rs[RS_POINTSIZE_MIN]); v.point_max = f(rs[RS_POINTSIZE_MAX]);
    v.point_scale[0] = f(rs[RS_POINTSCALE_A]); v.point_scale[1] = f(rs[RS_POINTSCALE_B]); v.point_scale[2] = f(rs[RS_POINTSCALE_C]); v.point_scale[3] = rs[RS_POINTSCALEENABLE] ? 1.f : 0.f;
    v.fog[0] = f(rs[RS_FOGSTART]); v.fog[1] = f(rs[RS_FOGEND]); v.fog[2] = f(rs[RS_FOGDENSITY]);
    size_t n = 0;
    if (rs[RS_LIGHTING]) for (const auto& [i, on] : s.light_enabled) {
        const auto it = s.lights.find(i);
        if (!on || it == s.lights.end() || n == 8) continue;
        const Light& l = it->second;
        auto& o = v.lights[n++];
        std::memcpy(o.diffuse, l.diffuse, 16); std::memcpy(o.specular, l.specular, 16); std::memcpy(o.ambient, l.ambient, 16);
        float dir[3];
        for (int c = 0; c < 3; ++c) {
            o.position[c] = l.position[0] * view.m[0][c] + l.position[1] * view.m[1][c] + l.position[2] * view.m[2][c] + view.m[3][c];
            dir[c] = l.direction[0] * view.m[0][c] + l.direction[1] * view.m[1][c] + l.direction[2] * view.m[2][c];
        }
        const float len = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
        for (int c = 0; c < 3; ++c) o.direction[c] = len > 0 ? dir[c] / len : 0;
        o.position[3] = l.range; o.direction[3] = l.falloff;
        o.attenuation[0] = l.attenuation0; o.attenuation[1] = l.attenuation1; o.attenuation[2] = l.attenuation2;
        o.cone[0] = std::cos(l.theta / 2); o.cone[1] = std::cos(l.phi / 2);
    }
    d.fixed_vertex = put_changed(d.fixed_vertex, &v, sizeof v);
}
void put_ints(uint32_t& at, const std::array<std::array<int32_t, 4>, 16>& ints, uint32_t bools) {
    struct { std::array<std::array<int32_t, 4>, 16> i; uint32_t b[4]; } block{ints, {bools, 0, 0, 0}};
    at = put(&block, sizeof block);
}
gpu::SamplerDesc sampler(uint32_t slot, const Texture& t, bool shadow) {
    const auto& s = g_device->state.samplers[slot];
    gpu::SamplerDesc d;
    const auto address = [](uint32_t v) { switch (v) { case 2: return gpu::Address::Mirror; case 3: return gpu::Address::Clamp; case 4: return gpu::Address::Border; case 5: return gpu::Address::MirrorOnce; default: return gpu::Address::Wrap; } };
    d.u = address(s[SS_ADDRESSU]); d.v = address(s[SS_ADDRESSV]); d.w = address(s[SS_ADDRESSW]);
    if (t.type == RTYPE_CUBETEXTURE) d.u = d.v = d.w = gpu::Address::Clamp;
    d.min = s[SS_MINFILTER] >= 2 ? gpu::Filter::Linear : gpu::Filter::Nearest;
    d.mag = s[SS_MAGFILTER] >= 2 ? gpu::Filter::Linear : gpu::Filter::Nearest;
    d.mip = s[SS_MIPFILTER] == 0 ? gpu::MipFilter::None : s[SS_MIPFILTER] == 1 ? gpu::MipFilter::Nearest : gpu::MipFilter::Linear;
    if (s[SS_MINFILTER] == 3 || s[SS_MAGFILTER] == 3) d.anisotropy = uint8_t(std::clamp(s[SS_MAXANISOTROPY], 1u, 16u));
    if (d.mip != gpu::MipFilter::None && d.min == gpu::Filter::Linear) { // options, only for surfaces that are filtered anyway
        if (g_options.trilinear) d.mip = gpu::MipFilter::Linear;
        if (g_options.max_anisotropy > 1) { d.anisotropy = uint8_t(std::max<int>(d.anisotropy, g_options.max_anisotropy)); d.mip = gpu::MipFilter::Linear; }
    }
    d.max_level = uint8_t(std::max(s[SS_MAXMIPLEVEL], t.lod));
    d.lod_bias = f(s[SS_MIPMAPLODBIAS]);
    if (d.u == gpu::Address::Border || d.v == gpu::Address::Border || d.w == gpu::Address::Border) d.border_argb = s[SS_BORDERCOLOR];
    if (shadow) { d.compare = true; d.compare_op = gpu::Compare::LessEqual; }
    return d;
}
void bind_textures(Draw& d) {
    const State& s = g_device->state;
    d.texture_count = 0;
    for (uint32_t i = 0; i < d.textures.size(); ++i) {
        TextureBinding& b = d.textures[i];
        Texture* t = g_current.samplers >> i & 1 ? s.textures[i] : nullptr;
        b.texture = t ? t->resource : nullptr;
        if (!b.texture) continue;
        b.sampler = sampler(i, *t, g_current.shadow >> i & 1);
        b.srgb = s.samplers[i][SS_SRGBTEXTURE];
        d.texture_count = uint8_t(i + 1);
    }
    if (g_current.samplers >> d.textures.size()) log::error(Cat::Direct3D, "a pixel shader uses more than {} samplers", d.textures.size());
}

// Copies the used part of a dynamic buffer into the frame. Returns its offset in Frame::data for byte `low`.
uint32_t put_dynamic(Buffer& b, uint32_t low, uint32_t high) {
    high = std::min(high, b.size);
    low = std::min(low, high);
    auto& c = b.cached;
    const uint64_t stamp = g_device->frame_serial;
    if (!b.locks && c.frame == stamp && c.version == b.version && low >= c.low && high <= c.high) return c.data + (low - c.low);
    const uint32_t at = put(guest::ptr(b.memory + low), high - low, 16);
    c = {stamp, b.version, low, high, at};
    return at;
}

struct Request { // one draw call before fans are converted
    uint32_t primitive = 4, vertices = 0, first = 0; // non-indexed: first vertex
    bool indexed = false;
    int32_t base = 0;
    uint32_t min = 0, range = 0, start = 0;         // indexed
    const void* user_vertices = nullptr;
    uint32_t user_stride = 0;
    const void* user_indices = nullptr;
    bool user_index32 = false;
};
uint32_t vertex_count(uint32_t primitive, uint32_t n) {
    switch (primitive) { case 1: return n; case 2: return n * 2; case 3: return n + 1; case 4: return n * 3; case 5: case 6: return n + 2; default: return 0; }
}

uint32_t record(const Request& q) {
    Device& dev = *g_device;
    State& s = dev.state;
    if (!q.vertices) return D3DERR_INVALIDCALL;
    if (!dev.targets[0] && !dev.depth) return D3D_OK;
    Draw& d = dev.draw;
    static uint32_t last_topology = 0, last_user_stride = 0;
    const uint32_t topology = q.primitive == 6 ? 4 : q.primitive;
    if (dev.dirty & DirtyPipeline || topology != last_topology || q.user_stride != last_user_stride || !g_current.valid) {
        const ShaderResource *vs = d.vs, *ps = d.ps;
        if (!build_pipeline(topology, q.user_stride)) { g_current.valid = false; ++g_counters.calls_failed; return D3DERR_INVALIDCALL; }
        last_topology = topology;
        last_user_stride = q.user_stride;
        dev.dirty |= DirtyTextures;
        if (vs != d.vs) dev.dirty |= DirtyVsFloat | DirtyVsInt | DirtyFixedVertex | DirtyParams;
        if (ps != d.ps) dev.dirty |= DirtyPsFloat | DirtyPsInt;
    }
    if (dev.dirty & DirtyTextures) bind_textures(d);
    if (dev.dirty & DirtyParams) put_params(d);
    if (d.vs) {
        const auto& info = d.vs->info;
        if (dev.dirty & DirtyVsFloat) { d.vs_float_bytes = info.float_constants * 16; d.vs_float = d.vs_float_bytes ? put(s.vs_float.data(), d.vs_float_bytes) : kNone; }
        if (dev.dirty & DirtyVsInt) { if (info.int_constants) put_ints(d.vs_int, s.vs_int, s.vs_bool); else d.vs_int = kNone; }
        d.fixed_vertex = kNone;
    } else {
        if (dev.dirty & DirtyFixedVertex) put_fixed_vertex(d);
        d.vs_float = d.vs_int = kNone; d.vs_float_bytes = 0;
    }
    if (d.ps) {
        const auto& info = d.ps->info;
        if (dev.dirty & DirtyPsFloat) { d.ps_float_bytes = info.float_constants * 16; d.ps_float = d.ps_float_bytes ? put(s.ps_float.data(), d.ps_float_bytes) : kNone; }
        if (dev.dirty & DirtyPsInt) { if (info.int_constants) put_ints(d.ps_int, s.ps_int, s.ps_bool); else d.ps_int = kNone; }
    } else { d.ps_float = d.ps_int = kNone; d.ps_float_bytes = 0; }
    // What this draw did not need stays dirty for the next one that does.
    dev.dirty &= d.vs ? DirtyFixedVertex : uint32_t(DirtyVsFloat | DirtyVsInt);
    if (!d.ps) dev.dirty |= DirtyPsFloat | DirtyPsInt;

    d.targets = current_targets();
    const auto& rs = s.rs;
    const Viewport& vp = s.viewport;
    // Direct3D 9 puts pixel centres at whole numbers.
    d.viewport = {float(vp.x) + 0.5f, float(vp.y) + 0.5f, float(vp.width), float(vp.height), vp.min_z, vp.max_z};
    d.scissor = {int32_t(vp.x), int32_t(vp.y), int32_t(vp.width), int32_t(vp.height)};
    if (rs[RS_SCISSORTESTENABLE]) {
        const int32_t x0 = std::max(d.scissor.x, s.scissor.left), y0 = std::max(d.scissor.y, s.scissor.top);
        const int32_t x1 = std::min(d.scissor.x + d.scissor.width, s.scissor.right), y1 = std::min(d.scissor.y + d.scissor.height, s.scissor.bottom);
        d.scissor = {x0, y0, std::max(x1 - x0, 0), std::max(y1 - y0, 0)};
    }
    d.stencil_reference = uint8_t(rs[RS_STENCILREF]);
    d.depth_bias = f(rs[RS_DEPTHBIAS]); d.slope_bias = f(rs[RS_SLOPESCALEDEPTHBIAS]);
    float c[4];
    color(c, rs[RS_BLENDFACTOR]);
    d.blend_constant = {c[0], c[1], c[2], c[3]};
    d.caller = guest::caller_address();
    d.instances = 1;

    // Vertices. When any stream comes from the frame's data, all streams are moved so that the first vertex used is number 0.
    const uint32_t low = q.indexed ? uint32_t(q.base + int32_t(q.min)) : q.first;
    const uint32_t count = q.indexed ? q.range : q.vertices;
    d.stream_count = g_current.stream_count;
    bool moved = q.user_vertices != nullptr;
    std::array<bool, 4> resident{};
    if (!moved) for (uint32_t i = 0; i < d.stream_count; ++i) if (!(resident[i] = on_gpu(*s.streams[g_current.stream_map[i]].buffer))) moved = true;
    for (uint32_t i = d.stream_count; i < d.streams.size(); ++i) d.streams[i] = {};
    for (uint32_t i = 0; i < d.stream_count; ++i) {
        StreamBinding& b = d.streams[i];
        const Stream& st = s.streams[g_current.stream_map[i]];
        const bool instance = st.frequency & 0x80000000;
        if (q.user_vertices) { b = {nullptr, put(static_cast<const std::byte*>(q.user_vertices) + size_t(low) * q.user_stride, size_t(count) * q.user_stride, 16)}; continue; }
        const uint32_t shift = moved && !instance ? low * st.stride : 0;
        if (!resident[i]) b = {nullptr, instance ? put_dynamic(*st.buffer, st.offset, st.buffer->size) : put_dynamic(*st.buffer, st.offset + low * st.stride, st.offset + (low + count) * st.stride)};
        else b = {st.buffer->resource, st.offset + shift};
    }
    if (const uint32_t fr = s.streams[0].frequency; q.indexed && !q.user_vertices && fr & 0x40000000) d.instances = std::max(fr & 0x3fffffff, 1u);
    d.min_vertex = q.indexed ? q.min : 0;
    d.vertex_count = count;
    d.base_vertex = q.indexed ? (moved ? -int32_t(q.min) : q.base) : 0;
    d.first = q.indexed ? q.start : moved ? 0 : q.first;
    d.count = q.vertices;
    d.indexed = q.indexed;
    d.indices = {};

    const bool fan = q.primitive == 6;
    if (q.indexed) {
        const bool wide = q.user_indices ? q.user_index32 : s.indices->format == F_INDEX32;
        const uint32_t size = wide ? 4 : 2;
        d.index32 = wide;
        if (fan) {
            const auto* in = static_cast<const std::byte*>(q.user_indices ? q.user_indices : guest::ptr(s.indices->memory)) + size_t(q.start) * size;
            const auto at = [&](uint32_t i) { uint32_t v = 0; std::memcpy(&v, in + size_t(i) * size, size); return v; };
            std::vector<uint32_t> out;
            for (uint32_t i = 1; i + 1 < q.vertices; ++i) out.insert(out.end(), {at(0), at(i), at(i + 1)});
            d.index32 = true; d.first = 0; d.count = uint32_t(out.size());
            d.indices.offset = put(out.data(), out.size() * 4, 16);
        } else if (q.user_indices) { d.indices.offset = put(static_cast<const std::byte*>(q.user_indices) + size_t(q.start) * size, size_t(q.vertices) * size, 16); d.first = 0; }
        else if (!on_gpu(*s.indices)) { d.indices.offset = put_dynamic(*s.indices, q.start * size, (q.start + q.vertices) * size); d.first = 0; }
        else d.indices.buffer = s.indices->resource;
    } else if (fan) {
        std::vector<uint32_t> out;
        for (uint32_t i = 1; i + 1 < q.vertices; ++i) out.insert(out.end(), {0u, i, i + 1});
        d.base_vertex = int32_t(d.first); d.first = 0; d.count = uint32_t(out.size());
        d.indexed = d.index32 = true;
        d.indices.offset = put(out.data(), out.size() * 4, 16);
    }
    Command& cmd = add(CommandType::Draw);
    cmd.index = uint32_t(dev.frame->draws.size());
    dev.frame->draws.push_back(d);
    ++g_counters.draws;
    return D3D_OK;
}

// Without a renderer nobody else ends the life of resources or answers reads.
void discard(Frame& frame) {
    for (Command& c : frame.commands) {
        switch (c.type) {
        case CommandType::DestroyTexture: delete c.texture; break;
        case CommandType::DestroyBuffer: delete c.buffer; break;
        case CommandType::DestroyQuery: delete c.query; break;
        case CommandType::QueryEnd: c.query->ready = true; break;
        case CommandType::ReadTexture: c.result->set_value(std::vector<std::byte>(size_t(c.region.width) * c.region.height * gpu::block_bytes(c.texture->desc.format))); break;
        default: break;
        }
    }
}
} // namespace

void set_sink(FrameSink* s) { g_sink = s; }
void set_options(const FrontEndOptions& o) { std::lock_guard l(g_lock); g_options = o; if (g_device) g_device->dirty |= DirtyTextures; }
void set_frame_hook(void (*hook)(Frame&)) { g_frame_hook = hook; }
Counters counters() { Lock l(g_lock); return g_counters; }

Command& add(CommandType t) { Command& c = g_device->frame->commands.emplace_back(); c.type = t; return c; }
uint32_t put(const void* data, size_t bytes, size_t align) {
    auto& d = g_device->frame->data;
    const size_t at = (d.size() + align - 1) & ~(align - 1);
    if (at + bytes > d.capacity()) d.reserve(std::max(d.capacity() * 2, at + bytes + (1 << 20)));
    d.resize(at + bytes);
    std::memcpy(d.data() + at, data, bytes);
    return uint32_t(at);
}
void new_frame() {
    Device& d = *g_device;
    d.frame = g_sink ? g_sink->recycle() : nullptr;
    if (!d.frame) d.frame = std::make_unique<Frame>();
    d.frame->clear();
    d.frame->number = d.frame_number;
    ++d.frame_serial;
    d.targets_index = kNone;
    d.dirty = DirtyAll;                               // offsets into the old frame's data are gone
    g_current.valid = false;
}
void submit(bool presents) {
    Device& d = *g_device;
    d.frame->presents = presents;
    d.frame->has_gamma = d.has_gamma;
    if (d.has_gamma) d.frame->gamma = d.gamma;
    d.frame->back_buffer = d.back_buffer ? d.back_buffer->texture->resource : nullptr;
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    d.frame->recorded_ns = t.tv_sec * 1'000'000'000LL + t.tv_nsec;
    if (presents) { ++d.frame_number; ++g_counters.frames; if (g_frame_hook) g_frame_hook(*d.frame); }
    if (g_sink) g_sink->submit(std::move(d.frame)); else discard(*d.frame);
    new_frame();
}
uint32_t current_targets() {
    Device& d = *g_device;
    if (d.targets_index != kNone) return d.targets_index;
    Targets t;
    for (size_t i = 0; i < d.targets.size(); ++i) if (Surface* s = d.targets[i]) {
        t.color[i] = s->texture->resource; t.color_level[i] = uint8_t(s->level); t.color_layer[i] = uint8_t(s->layer);
        if (!t.width) { t.width = s->sub().width; t.height = s->sub().height; }
    }
    if (Surface* s = d.depth) {
        t.depth = s->texture->resource; t.depth_level = uint8_t(s->level); t.depth_layer = uint8_t(s->layer);
        if (!t.width) { t.width = s->sub().width; t.height = s->sub().height; }
    }
    auto& all = d.frame->targets;
    const auto it = std::ranges::find(all, t);
    d.targets_index = uint32_t(it - all.begin());
    if (it == all.end()) all.push_back(t);
    return d.targets_index;
}

void render_target_done(Texture& t) { if (t.resource && t.usage & USAGE_AUTOGENMIPMAP) add(CommandType::GenerateMips).texture = t.resource; }

uint32_t draw_primitive(uint32_t type, uint32_t start, uint32_t count) { if (!count) return D3D_OK; Request q; q.primitive = type; q.first = start; q.vertices = vertex_count(type, count); return record(q); }
uint32_t draw_indexed(uint32_t type, int32_t base, uint32_t min, uint32_t vertices, uint32_t start, uint32_t count) {
    if (!count) return D3D_OK;
    if (!g_device->state.indices) { ++g_counters.calls_failed; return D3DERR_INVALIDCALL; }
    Request q;
    q.primitive = type; q.vertices = vertex_count(type, count); q.indexed = true; q.base = base; q.min = min; q.range = vertices; q.start = start;
    return record(q);
}
uint32_t draw_up(uint32_t type, uint32_t count, const void* vertices, uint32_t stride) {
    if (!count) return D3D_OK;
    Stream& s = g_device->state.streams[0];
    assign(s.buffer, static_cast<Buffer*>(nullptr));
    s.offset = s.stride = 0;
    if (!stride) return D3DERR_INVALIDCALL;
    Request q;
    q.primitive = type; q.vertices = vertex_count(type, count); q.user_vertices = vertices; q.user_stride = stride;
    return record(q);
}
uint32_t draw_indexed_up(uint32_t type, uint32_t min, uint32_t vertices, uint32_t count, const void* indices, uint32_t index_format, const void* data, uint32_t stride) {
    if (!count) return D3D_OK;
    Stream& s = g_device->state.streams[0];
    assign(s.buffer, static_cast<Buffer*>(nullptr));
    assign(g_device->state.indices, static_cast<Buffer*>(nullptr));
    s.offset = s.stride = 0;
    if (!stride) return D3DERR_INVALIDCALL;
    Request q;
    q.primitive = type; q.vertices = vertex_count(type, count); q.indexed = true; q.min = min; q.range = vertices;
    q.user_vertices = data; q.user_stride = stride; q.user_indices = indices; q.user_index32 = index_format == F_INDEX32;
    return record(q);
}
uint32_t clear(uint32_t count, const Rect* rects, uint32_t flags, uint32_t argb, float z, uint32_t stencil) {
    Device& d = *g_device;
    if (!d.depth && flags & 6) return D3DERR_INVALIDCALL;
    if (d.depth && !d.depth->texture->format.stencil) flags &= 3;
    if (!flags) return D3D_OK;
    const State& s = d.state;
    Rect limit{int32_t(s.viewport.x), int32_t(s.viewport.y), int32_t(s.viewport.x + s.viewport.width), int32_t(s.viewport.y + s.viewport.height)};
    if (s.rs[RS_SCISSORTESTENABLE]) limit = {std::max(limit.left, s.scissor.left), std::max(limit.top, s.scissor.top), std::min(limit.right, s.scissor.right), std::min(limit.bottom, s.scissor.bottom)};
    const uint32_t targets = current_targets();
    limit.right = std::min(limit.right, int32_t(d.frame->targets[targets].width));
    limit.bottom = std::min(limit.bottom, int32_t(d.frame->targets[targets].height));
    for (uint32_t i = 0; i < std::max(count, 1u); ++i) {
        Rect r = limit;
        if (count && rects) r = {std::max(r.left, rects[i].left), std::max(r.top, rects[i].top), std::min(r.right, rects[i].right), std::min(r.bottom, rects[i].bottom)};
        if (r.right <= r.left || r.bottom <= r.top) continue;
        Command& c = add(CommandType::Clear);
        c.flags = uint8_t(flags);
        c.index = targets;
        c.region.x = uint32_t(r.left); c.region.y = uint32_t(r.top); c.region.width = uint32_t(r.right - r.left); c.region.height = uint32_t(r.bottom - r.top);
        float v[4];
        color(v, argb);
        c.color = {v[0], v[1], v[2], v[3]};
        c.depth = z; c.stencil = stencil;
    }
    return D3D_OK;
}

uint32_t fvf_size(uint32_t fvf) {
    uint32_t n = 0;
    for (const auto& e : declaration_for_fvf(fvf)->elements) n = std::max<uint32_t>(n, e.offset + decl_type(e.type).bytes);
    return n;
}
Declaration* declaration_for_fvf(uint32_t fvf) {
    Declaration*& slot = g_device->fvf_declarations[fvf];
    if (slot) return slot;
    std::vector<VertexElement> e;
    uint16_t at = 0;
    const auto push = [&](uint8_t type, shader::Usage usage, uint8_t index) { e.push_back({0, at, type, 0, uint8_t(usage), index}); at = uint16_t(at + decl_type(type).bytes); };
    const uint32_t position = fvf & 0x400e;
    uint32_t betas = 0;
    switch (position) {
    case 0x002: push(2, shader::Usage::Position, 0); break;
    case 0x004: push(3, shader::Usage::PositionT, 0); break;
    case 0x4002: push(3, shader::Usage::Position, 0); break;
    default: if (position) { push(2, shader::Usage::Position, 0); betas = (position - 4) / 2; }
    }
    if (betas) {
        const bool ubyte = fvf & 0x1000, color4 = fvf & 0x8000;           // LASTBETA_UBYTE4, LASTBETA_D3DCOLOR
        const uint32_t weights = betas - (ubyte || color4 || betas == 5 ? 1 : 0);
        if (weights) push(uint8_t(weights - 1), shader::Usage::BlendWeight, 0);
        if (ubyte) push(5, shader::Usage::BlendIndices, 0);
        else if (color4) push(4, shader::Usage::BlendIndices, 0);
        else if (betas == 5) push(0, shader::Usage::BlendIndices, 0);
    }
    if (fvf & 0x10) push(2, shader::Usage::Normal, 0);
    if (fvf & 0x20) push(0, shader::Usage::PointSize, 0);
    if (fvf & 0x40) push(4, shader::Usage::Color, 0);
    if (fvf & 0x80) push(4, shader::Usage::Color, 1);
    for (uint32_t i = 0; i < (fvf >> 8 & 15); ++i) {
        constexpr uint8_t types[4] = {1, 2, 3, 0};                          // 0: two components, 1: three, 2: four, 3: one
        push(types[fvf >> (16 + 2 * i) & 3], shader::Usage::TexCoord, uint8_t(i));
    }
    slot = new Declaration(std::move(e));
    slot->fvf = fvf;
    slot->com->refs = 0;
    hold(slot);
    return slot;
}
} // namespace xmn::d3d9
