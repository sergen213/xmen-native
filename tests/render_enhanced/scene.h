#pragma once
// Scenes of plain rectangles, drawn with a camera like the game's (D3DMATRIX, half-pixel shift), and cast rays through on the CPU to
// know the right answers.
#include "gpu/gpu.h"
#include "render/enhanced/geometry.h"
#include <array>
#include <optional>
#include <vector>

namespace xmn::render::enhanced::test {
struct Quad { Vec3 corners[4]; std::array<float, 4> color; };
struct Hit { float distance = 0; Vec3 place{}, normal{}; std::array<float, 4> color{}; }; // distance along the view axis; normal faces the ray
Vec3 operator+(const Vec3&, const Vec3&);
Vec3 operator-(const Vec3&, const Vec3&);
Vec3 operator*(const Vec3&, float);
float dot(const Vec3&, const Vec3&);
Vec3 cross(const Vec3&, const Vec3&);
Vec3 unit(const Vec3&);

class Scene {
public:
    std::vector<Quad> quads;
    std::vector<Light> lights;
    std::array<float, 4> sky{0, 0, 0, 1};
    bool half_pixel = true;

    void quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, std::array<float, 4> color) { quads.push_back({{a, b, c, d}, color}); }
    void floor(float y, float size, std::array<float, 4> color) { quad({-size, y, -size}, {size, y, -size}, {size, y, size}, {-size, y, size}, color); }
    void box(Vec3 low, Vec3 high, std::array<float, 4> color);
    void look(Vec3 eye, Vec3 at, float width, float height, float fov = 45, bool left_handed = true, float near = 0.1f, float far = 1000);

    SceneInput input(gpu::Texture* color, gpu::Texture* depth) const;
    void draw(gpu::Device&, gpu::Texture* color, gpu::Texture* depth, std::array<float, 2> jitter = {});
    gpu::PipelineDesc pipeline(gpu::Device&, bool depth_only = false); // position and colour, depth test and write; the matrix is uniform block 0
    void draw_quads(gpu::Device&, const std::vector<Quad>&, const gpu::PipelineDesc&);

    std::optional<Hit> cast(float x, float y) const; // through the centre of a pixel at whole numbers
    std::array<float, 2> pixel(Vec3 world) const;   // the same coordinates
    Vec3 to_view(Vec3 world, bool direction = false) const; // as the shaders have it
    Camera camera;
    float width = 0, height = 0;
private:
    Vec3 eye_{};
    gpu::Ref<gpu::Program> program_, depth_program_;
};
void save_picture(gpu::Device&, gpu::Texture*, const char* name); // into $XMN_FX_PICTURES
} // namespace xmn::render::enhanced::test
