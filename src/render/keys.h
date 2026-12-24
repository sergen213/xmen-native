#pragma once
// Shader keys and pipeline state as bytes without padding: the same bytes are the lookup key in memory and the content of the
// list of known pipelines on disk. Bump kKeyVersion when a visited structure changes.
#include "gpu/gpu.h"
#include "shader/shader.h"
#include <cstring>
#include <string>
#include <string_view>
#include <type_traits>

namespace xmn::render {
constexpr uint32_t kKeyVersion = 1;

struct Writer {
    std::string bytes;
    template <class T> requires (std::is_arithmetic_v<T> || std::is_enum_v<T>) void operator()(const T& v) { bytes.append(reinterpret_cast<const char*>(&v), sizeof v); }
};
struct Reader {
    std::string_view bytes;
    bool ok = true;
    template <class T> requires (std::is_arithmetic_v<T> || std::is_enum_v<T>) void operator()(T& v) {
        if (bytes.size() < sizeof v) { ok = false; v = T{}; return; }
        if constexpr (std::is_same_v<T, bool>) v = bytes[0] != 0;
        else std::memcpy(&v, bytes.data(), sizeof v);
        bytes.remove_prefix(sizeof v);
    }
    std::string_view take(size_t n) {
        if (bytes.size() < n) { ok = false; return {}; }
        const std::string_view part = bytes.substr(0, n);
        bytes.remove_prefix(n);
        return part;
    }
};

template <class A, class K> requires std::is_same_v<std::remove_const_t<K>, shader::VertexKey> void visit(A& a, K& k) { a(k.flat); a(k.clip_planes); }
template <class A, class K> requires std::is_same_v<std::remove_const_t<K>, shader::PixelKey> void visit(A& a, K& k) {
    a(k.dims); a(k.projected); a(k.shadow); a(k.flat); a(k.alpha_test);
}
template <class A, class K> requires std::is_same_v<std::remove_const_t<K>, shader::FixedVertexKey> void visit(A& a, K& k) {
    a(k.pretransformed); a(k.has_normal); a(k.has_color0); a(k.has_color1); a(k.has_point_size);
    a(k.lighting); a(k.normalize_normals); a(k.local_viewer); a(k.specular);
    a(k.diffuse_source); a(k.specular_source); a(k.ambient_source); a(k.emissive_source);
    a(k.vertex_blend); a(k.indexed_blend); a(k.fog_mode); a(k.range_fog); a(k.texcoord_count); a(k.texcoord_sizes);
    for (auto& v : k.texcoord_index) a(v);
    for (auto& v : k.texcoord_transform) a(v);
    a(k.light_count);
    for (auto& v : k.light_types) a(v);
    a(k.flat); a(k.clip_planes);
}
template <class A, class K> requires std::is_same_v<std::remove_const_t<K>, shader::FixedPixelKey> void visit(A& a, K& k) {
    for (auto& s : k.stages) {
        a(s.color_op); a(s.color_arg1); a(s.color_arg2); a(s.color_arg0);
        a(s.alpha_op); a(s.alpha_arg1); a(s.alpha_arg2); a(s.alpha_arg0);
        a(s.result_temp); a(s.texture_bound);
    }
    a(k.specular);
    visit(a, k.common);
}
// Everything but the program.
template <class A, class K> requires std::is_same_v<std::remove_const_t<K>, gpu::PipelineDesc> void visit(A& a, K& d) {
    a(d.topology);
    for (auto& v : d.attributes) { a(v.location); a(v.stream); a(v.format); a(v.offset); }
    a(d.attribute_count);
    for (auto& v : d.strides) a(v);
    a(d.instance_streams); a(d.cull); a(d.wireframe); a(d.depth_test); a(d.depth_write); a(d.depth_compare); a(d.depth_clamp); a(d.stencil);
    for (auto* f : {&d.front, &d.back}) { a(f->fail); a(f->depth_fail); a(f->pass); a(f->compare); }
    a(d.stencil_read); a(d.stencil_write);
    for (auto& b : d.blend) { a(b.enable); a(b.src); a(b.dst); a(b.src_alpha); a(b.dst_alpha); a(b.op); a(b.op_alpha); a(b.write_mask); }
    a(d.alpha_to_coverage); a(d.sample_mask);
}
} // namespace xmn::render
