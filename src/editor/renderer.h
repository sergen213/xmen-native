#pragma once
// Draws levels and models into a texture through gpu::Device, and the windows of Dear ImGui into any target.
#include "editor/level.h"
#include "gpu/gpu.h"

#include <memory>
#include <span>
#include <unordered_map>

struct ImDrawData;

namespace xmn::editor {
struct Vertex {
    Vec3 position, normal;
    std::array<float, 2> uv{};
    std::uint32_t color = 0xffffffff; // red in the low byte
};
static_assert(sizeof(Vertex) == 36);
struct LineVertex {
    Vec3 position;
    std::uint32_t color = 0xffffffff;
};

// Part of a mesh with one material.
struct Batch {
    std::uint32_t first = 0, count = 0;
    std::int32_t base = 0;            // added to the indices
    gpu::Ref<gpu::Texture> texture;   // null: none
    Look look;
    std::uint32_t color = 0xffffffff;
};
struct Drawable {
    gpu::Ref<gpu::Buffer> vertices, indices;
    std::vector<Batch> batches;
    bool lit_by_vertices = false;     // has colours for the vertices; else a light from the camera shows the shape
};

struct DrawItem {
    const Drawable* drawable = nullptr;
    Matrix place;
    std::uint32_t tint = 0xffffffff;
    std::span<const Vertex> moved;    // other vertices than those of the buffer, for animated meshes; from the first batch on
};

struct ViewOptions {
    bool textures = true, vertex_colors = true, wireframe = false, cull = true, shade = false; // shade: light from the camera on everything
    float brightness = 1;
};
struct Picture3D {
    Camera camera;
    ViewOptions options;
    std::vector<DrawItem> items, helpers;  // helpers: translucent, behind everything else
    std::vector<DrawItem> outlined;        // drawn again as orange lines
    std::vector<LineVertex> lines, front_lines; // front: over everything
    std::vector<LineVertex> triangles;     // translucent
    std::array<float, 4> background{0.10f, 0.11f, 0.13f, 1};
};

class Renderer {
public:
    explicit Renderer(gpu::Device& device) : device_(device) {}
    gpu::Device& device() { return device_; }

    // Null for a texture without usable pixels.
    gpu::Ref<gpu::Texture> upload(const formats::Texture&);
    gpu::Ref<gpu::Texture> upload(const Image&, bool smaller_levels = false);

    // Meshes that share buffers. `surface` fills texture, look and colour of a batch from the material slot.
    struct Source {
        const formats::Mesh* mesh = nullptr;
        std::function<void(std::size_t slot, Batch&)> surface;
    };
    std::vector<Drawable> build(const std::vector<Source>&);

    // Renders and returns the picture. `slot` keeps the targets of several views apart.
    gpu::Texture* render(int slot, std::uint32_t width, std::uint32_t height, const Picture3D&);
    void draw_ui(ImDrawData&, gpu::Texture* target, bool clear);
    const std::string& error() const { return error_; }

private:
    struct Target { gpu::Ref<gpu::Texture> color, depth, resolved; };
    bool prepare();
    void draw_items(const Picture3D&, std::span<const DrawItem>, bool helpers);
    void draw_lines(const std::vector<LineVertex>&, gpu::Topology, bool depth);

    gpu::Device& device_;
    gpu::Ref<gpu::Program> mesh_, line_, ui_;
    gpu::Ref<gpu::Texture> white_;
    std::unordered_map<int, Target> targets_;
    std::vector<gpu::Ref<gpu::Texture>> ui_textures_;
    Matrix view_projection_;
    std::string error_;
};

std::vector<Vertex> vertices_of(const formats::Mesh&);
Image read_back(gpu::Device&, gpu::Texture*); // RGBA8
} // namespace xmn::editor
