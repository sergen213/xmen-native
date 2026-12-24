#include "render/ray_scene.h"
#include <algorithm>
#include <cstring>

namespace xmn::render {
using namespace d3d9;

bool read_mesh(const Frame& frame, const Draw& d, std::span<const std::byte> data, int follows, SceneReader::Contents contents, RayMesh& out) {
    const gpu::PipelineDesc& p = d.pipeline->desc;
    if ((p.topology != gpu::Topology::TriangleStrip && p.topology != gpu::Topology::Triangles) || d.count < 3) return false;
    const uint32_t vertex_count = d.indexed ? d.vertex_count : d.count, lowest = d.indexed ? d.min_vertex : 0;
    int place = -1, color = -1, weights = -1, bones = -1;
    for (int n = 0; n < p.attribute_count; ++n) {
        const gpu::Attribute& a = p.attributes[n];
        if (a.stream != 0) continue;
        if (a.location == 0 && a.format == gpu::VertexFormat::Float3) place = a.offset;
        if (a.location == 3 && a.format == gpu::VertexFormat::Color) color = a.offset;
        if (a.location == 1 && a.format == gpu::VertexFormat::Color) weights = a.offset;
        if (a.location == 13 && a.format == gpu::VertexFormat::Short4) bones = a.offset;
    }
    if (place < 0 || (follows && (bones < 0 || (follows > 1 && weights < 0) || d.vs_float == kNone))) return false;
    const auto bytes = [&](const StreamBinding& b) -> std::span<const std::byte> {
        const std::span<const std::byte> all = b.buffer ? contents ? contents(*b.buffer) : std::span<const std::byte>() : std::span<const std::byte>(frame.data);
        return b.offset <= all.size() ? all.subspan(b.offset) : std::span<const std::byte>();
    };
    const std::span<const std::byte> vertices = bytes(d.streams[0]), indices = d.indexed ? bytes(d.indices) : std::span<const std::byte>();
    const uint32_t stride = p.strides[0], index_size = d.index32 ? 4 : 2;
    const int64_t first = (d.indexed ? int64_t(d.base_vertex) + d.min_vertex : int64_t(d.first)) * stride;
    if (!stride || !vertex_count || first < 0 || uint64_t(first) + uint64_t(vertex_count) * stride > vertices.size()) return false;
    if (d.indexed && (uint64_t(d.first) + d.count) * index_size > indices.size()) return false;

    out.positions.resize(size_t(vertex_count) * 3);
    const float* constants = d.vs_float != kNone ? reinterpret_cast<const float*>(data.data() + d.vs_float) : nullptr;
    uint64_t sum[3]{};
    for (uint32_t n = 0; n < vertex_count; ++n) {
        const std::byte* v = vertices.data() + first + uint64_t(n) * stride;
        float at[3];
        std::memcpy(at, v + place, sizeof at);
        float* to = &out.positions[size_t(n) * 3];
        if (color >= 0) for (int c = 0; c < 3; ++c) sum[c] += uint8_t(v[color + 2 - c]);
        if (!follows) { std::copy_n(at, 3, to); continue; }
        int16_t bone[4];
        std::memcpy(bone, v + bones, sizeof bone);
        uint8_t weight[4]{255, 0, 0, 0};               // shadow volumes: one bone
        if (follows > 1) for (int k = 0; k < 4; ++k) weight[k] = uint8_t(v[weights + (k == 3 ? 3 : 2 - k)]); // stored blue first
        for (int k = 0; k < 4; ++k) {
            if (!weight[k]) continue;
            if (bone[k] < 0 || uint32_t(bone[k] + 3) * 16 > d.vs_float_bytes) return false;
            const float w = float(weight[k]) / 255;
            for (int r = 0; r < 3; ++r) { const float* m = constants + (bone[k] + r) * 4; to[r] += w * (m[0] * at[0] + m[1] * at[1] + m[2] * at[2] + m[3]); }
        }
    }
    if (color >= 0) for (int c = 0; c < 3; ++c) out.color[size_t(c)] = float(double(sum[c]) / vertex_count / 255);

    const auto index = [&](uint32_t n) {
        if (!d.indexed) return n;
        uint32_t i = 0;
        std::memcpy(&i, indices.data() + (uint64_t(d.first) + n) * index_size, index_size);
        return i - lowest;
    };
    const bool strip = p.topology == gpu::Topology::TriangleStrip;
    for (uint32_t n = 0; n + 2 < d.count; n += strip ? 1 : 3) {
        const uint32_t a = index(n), b = index(n + 1), c = index(n + 2);
        if (a == b || b == c || a == c) continue;  // joins the strips of a mesh
        if (std::max({a, b, c}) >= vertex_count) return false;
        out.indices.insert(out.indices.end(), {a, b, c}); // rays do not care about the winding
    }
    return !out.indices.empty();
}

size_t RayScene::Hash::operator()(const Key& k) const {
    size_t h = 0;
    for (const uint32_t v : {k.vertices, k.indices, k.offset, k.first, k.count, uint32_t(k.base)}) h = (h ^ v) * 0x9e3779b97f4a7c15ull, h ^= h >> 32;
    return h;
}

RayScene::Mesh RayScene::make(gpu::Device& device, const RayMesh& m, bool fast) {
    gpu::RayGeometry g;
    g.vertices = device.upload(std::as_bytes(std::span(m.positions)));
    g.stride = 12;
    g.vertex_count = uint32_t(m.positions.size() / 3);
    g.indices = device.upload(std::as_bytes(std::span(m.indices)));
    g.index32 = true;
    g.index_count = uint32_t(m.indices.size());
    return {device.ray_tracing()->build_geometry({&g, 1}, fast), m.color, picture_};
}

enhanced::RayWorld RayScene::build(gpu::Device& device, const Frame& frame, std::span<const std::byte> data, SceneReader& reader, const enhanced::Camera& camera) {
    gpu::RayTracing* rays = device.ray_tracing();
    if (!rays) return {};
    ++picture_;
    const SceneFacts& facts = reader.facts();
    const double sign = camera.projection[11] > 0 ? 1 : -1;
    std::vector<gpu::RayInstance> instances;
    std::vector<std::array<float, 4>> colors;
    std::vector<gpu::Ref<gpu::AccelerationStructure>> fresh; // of this picture only
    std::vector<uint32_t> draws = facts.solid;
    for (const SceneFacts::Shadow& s : facts.shadows) if (s.casters.empty()) draws.push_back(s.volume);
    for (const uint32_t n : draws) {
        const Draw& d = frame.draws[n];
        const VertexFacts& f = reader.of(*d.vs);
        Rows world;
        if (!reader.object_to_world(d, data, world)) continue;
        gpu::RayInstance i;
        enhanced::Vec3 color{};
        const BufferResource *vertices = d.streams[0].buffer, *indices = d.indices.buffer;
        if (!f.skinned && vertices && indices && !vertices->dynamic && !indices->dynamic) {
            const Key key{vertices->id, indices->id, d.streams[0].offset ^ d.indices.offset << 1, d.first, d.count, d.base_vertex};
            auto known = meshes_.find(key);
            if (known == meshes_.end()) {
                RayMesh m;
                known = meshes_.emplace(key, read_mesh(frame, d, data, 0, contents_, m) ? make(device, m, false) : Mesh{}).first;
            }
            known->second.used = picture_;
            i.geometry = known->second.structure.get();
            color = known->second.color;
        } else {
            RayMesh m;
            if (!read_mesh(frame, d, data, !f.skinned ? 0 : f.volume_light >= 0 ? 1 : 4, contents_, m)) continue;
            i.geometry = fresh.emplace_back(make(device, m, true).structure).get();
            color = m.color;
        }
        if (!i.geometry) continue;
        for (int r = 0; r < 3; ++r)                // object to world to view
            for (int c = 0; c < 4; ++c) {
                double v = c == 3 ? camera.view[size_t(12 + r)] : 0;
                for (int k = 0; k < 3; ++k) v += double(camera.view[size_t(k * 4 + r)]) * world[size_t(k * 4 + c)];
                i.transform[size_t(r * 4 + c)] = float(v * (r == 2 ? sign : 1));
            }
        i.id = uint32_t(colors.size());
        i.mask = 1;
        for (size_t s = 0; s < facts.shadows.size(); ++s)
            if (std::ranges::contains(facts.shadows[s].casters, n) || (facts.shadows[s].casters.empty() && facts.shadows[s].volume == n)) i.mask = enhanced::character_mask(s);
        instances.push_back(i);
        colors.push_back({color[0], color[1], color[2], 1});
    }
    std::erase_if(meshes_, [&](const auto& m) { return m.second.used + 600 < picture_; });
    if (instances.empty()) return {};
    scene_ = rays->build_scene(instances);
    return {scene_.get(), scene_ ? device.upload(std::as_bytes(std::span(colors))) : gpu::Slice{}};
}
} // namespace xmn::render
