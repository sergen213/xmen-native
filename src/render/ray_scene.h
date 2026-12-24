#pragma once
// The solid draws of a frame as geometry for ray tracing. What does not move keeps its structure; bent characters get new ones.
// Only what the game draws is there: it leaves out what the camera cannot see.
#include "gpu/gpu.h"
#include "render/scene.h"
#include <unordered_map>

namespace xmn::render {
struct RayMesh { std::vector<float> positions; std::vector<uint32_t> indices; enhanced::Vec3 color{1, 1, 1}; }; // object space, triangles; average vertex colour
// False when the draw holds something this cannot read. follows: how many bones bend a vertex; 0, 1 (shadow volumes) or 4 (characters).
bool read_mesh(const d3d9::Frame&, const d3d9::Draw&, std::span<const std::byte> data, int follows, SceneReader::Contents, RayMesh&);

class RayScene {
public:
    explicit RayScene(SceneReader::Contents c) : contents_(c) {}
    // In the view space of the enhanced shaders. Null fields when the device has no ray tracing or nothing could be built.
    enhanced::RayWorld build(gpu::Device&, const d3d9::Frame&, std::span<const std::byte> data, SceneReader&, const enhanced::Camera&);
    void clear() { meshes_.clear(); scene_ = {}; }
    size_t kept() const { return meshes_.size(); }
private:
    struct Mesh { gpu::Ref<gpu::AccelerationStructure> structure; enhanced::Vec3 color{}; uint64_t used = 0; };
    struct Key {
        uint32_t vertices, indices, offset, first, count; int32_t base;
        bool operator==(const Key&) const = default;
    };
    struct Hash { size_t operator()(const Key&) const; };
    Mesh make(gpu::Device&, const RayMesh&, bool fast);
    SceneReader::Contents contents_;
    std::unordered_map<Key, Mesh, Hash> meshes_;   // resources have ids that are never used again
    gpu::Ref<gpu::AccelerationStructure> scene_;
    uint64_t picture_ = 0;
};
} // namespace xmn::render
