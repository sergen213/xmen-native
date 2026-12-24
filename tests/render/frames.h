#pragma once
// Builds frames by hand, the way the Direct3D 9 front end records them.
#include "d3d9/frame.h"
#include <cstring>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace xmn::render::test {
struct Vertex { float x, y, z, rhw; uint32_t argb; float u, v; }; // pre-transformed, coloured, textured

// Owns what lives longer than a frame, as the front end does. Resources are plain pointers that end with a Destroy command.
class Scene {
public:
    d3d9::TextureResource* texture(uint32_t width, uint32_t height, gpu::Format = gpu::Format::BGRA8);
    d3d9::TextureResource* target(uint32_t width, uint32_t height, gpu::Format = gpu::Format::BGRA8, uint32_t samples = 1);
    d3d9::BufferResource* buffer(uint32_t size, bool index = false, bool dynamic = false);
    d3d9::QueryResource* query();
    // Fixed function, vertices in pixels. `textured`: colour times texture 0.
    d3d9::PipelineState* flat(bool textured, bool depth = false, bool blend = false);
    // vs_1_1 that multiplies the position with c10 to c13 and passes c0 on as colour; fixed-function pixels.
    d3d9::PipelineState* solid();
    // Another pipeline id with the same state.
    d3d9::PipelineState* copy(const d3d9::PipelineState&);
private:
    uint32_t next_ = 1;
    std::vector<std::unique_ptr<d3d9::PipelineState>> pipelines_;
    std::vector<std::unique_ptr<d3d9::ShaderResource>> shaders_;
    d3d9::ShaderResource* solid_shader_ = nullptr;
};

class FrameBuilder {
public:
    FrameBuilder(uint64_t number, uint64_t step);
    d3d9::Frame& frame() { return *frame_; }
    std::unique_ptr<d3d9::Frame> finish(d3d9::TextureResource* back_buffer); // presents

    uint32_t data(std::span<const std::byte>, uint32_t alignment = 256);
    template <class T> uint32_t data(const std::vector<T>& v) { return data(std::as_bytes(std::span(v))); }

    FrameBuilder& create(d3d9::TextureResource*);
    FrameBuilder& create(d3d9::BufferResource*);
    FrameBuilder& destroy(d3d9::TextureResource*);
    FrameBuilder& destroy(d3d9::BufferResource*);
    FrameBuilder& destroy(d3d9::QueryResource*);
    FrameBuilder& fill(d3d9::TextureResource*, uint32_t argb);         // level 0 of a BGRA8 texture
    FrameBuilder& update(d3d9::BufferResource*, uint32_t offset, std::span<const std::byte>, bool discard = false);
    FrameBuilder& targets(d3d9::TextureResource* color, d3d9::TextureResource* depth = nullptr);
    FrameBuilder& clear(uint32_t argb, float z = 1, gpu::Region = {});  // width 0: everything
    FrameBuilder& stretch(d3d9::TextureResource* from, d3d9::TextureResource* to, bool linear = true);
    FrameBuilder& read(d3d9::TextureResource*, std::promise<std::vector<std::byte>>*);
    FrameBuilder& query(d3d9::QueryResource*, bool begin);

    // Rectangle in pixels of the current target.
    d3d9::Draw& rectangle(d3d9::PipelineState*, float x0, float y0, float x1, float y1, uint32_t argb, d3d9::TextureResource* = nullptr, float z = 0.5f);
    d3d9::Draw& from_buffer(d3d9::PipelineState*, d3d9::BufferResource*, uint32_t offset, uint32_t count, d3d9::TextureResource* = nullptr);
    // Square of size 1 around the origin, moved by `matrix` (rows of the object-to-clip matrix).
    d3d9::Draw& square(d3d9::PipelineState*, d3d9::BufferResource*, const std::array<float, 16>& matrix, std::array<float, 4> color);
private:
    d3d9::Draw& add(d3d9::PipelineState*);
    void command(d3d9::Command c) { frame_->commands.push_back(c); }
    std::unique_ptr<d3d9::Frame> frame_;
};
std::vector<Vertex> rectangle_vertices(float x0, float y0, float x1, float y1, uint32_t argb, float z = 0.5f); // two triangles
std::vector<float> square_vertices();              // float3, two triangles
// Perspective camera at the origin that looks along +z; the object stands at (x, y, z).
std::array<float, 16> placed(float x, float y, float z);
} // namespace xmn::render::test
