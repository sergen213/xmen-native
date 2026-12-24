#pragma once
// Turns levels and models into pictures: buffers and textures on the graphics card, the lines of the overlays, and picking.
#include "editor/renderer.h"

namespace xmn::editor {
struct Pick {
    enum class Kind { None, Instance, Light, Point, Particle, Spline, Volume, Node };
    Kind kind = Kind::None;
    std::size_t scene = 0, index = 0;
    bool operator==(const Pick&) const = default;
    explicit operator bool() const { return kind != Kind::None; }
};
std::string_view kind_name(Pick::Kind);

struct Overlays {
    bool helpers = false;    // triggers, spawn points and other things with a mesh that the game does not draw
    bool hidden = false;     // objects that are switched off
    bool collision = false, lights = true, points = false, particles = false, grids = false, graphs = false, splines = false, volumes = false, normals = false, shadows = false;
    bool operator==(const Overlays&) const = default;
};

// Where a thing is while it is dragged, before the project knows.
struct Moved {
    Pick what;
    Vec3 position;
    Quat rotation{0, 0, 0, 1};
};

class LevelView {
public:
    explicit LevelView(Renderer& renderer) : renderer_(renderer) {}
    // Uploads what has changed since the last call; inside a frame.
    void update(const Level&);
    void fill(Picture3D&, const Level&, const Overlays&, const std::vector<Pick>& selected, const Moved* moved);
    Pick pick(const Level&, const Overlays&, const Ray&) const;
    std::size_t objects() const { return shown_; }  // of the last fill()
    std::size_t faces() const { return faces_; }

private:
    struct SceneGpu {
        std::uint32_t textures = 0, geometry = 0; // versions
        std::vector<gpu::Ref<gpu::Texture>> images;
        std::vector<std::uint64_t> marks;
        std::vector<Drawable> drawables;          // the first level of detail of each geometry
        std::vector<Drawable> shadows;
    };
    void build_overlays(const Level&, const Overlays&, const std::vector<Pick>&, const Moved*);
    Renderer& renderer_;
    std::vector<SceneGpu> scenes_;
    std::uint32_t stamp_ = 0;                     // of all versions
    // The lines are made again only when something they show differs.
    std::vector<LineVertex> lines_, front_, triangles_;
    Overlays built_;
    std::vector<Pick> built_selection_;
    std::uint32_t built_stamp_ = 0;
    bool built_moved_ = false;
    std::size_t shown_ = 0, faces_ = 0;
};

Vec3 position_of(const Level&, const Pick&);
Box bounds_of(const Level&, const Pick&);
std::string name_of(const Library&, const Level&, const Pick&);

struct ModelOptions {
    std::size_t geometry = 0, level = 0;
    bool all = false;                             // every geometry in a row, else only the chosen one
    bool skeleton = true, normals = false, collision = false, shadow = false;
    std::int32_t weights_of = -1;                 // shows how much this bone moves each vertex
    std::int32_t bone = -1;                       // selected
    const std::vector<Local>* pose = nullptr;
};
class ModelView {
public:
    explicit ModelView(Renderer& renderer) : renderer_(renderer) {}
    void set(const Model&);                       // inside a frame
    void fill(Picture3D&, const Model&, const ModelOptions&);
    static Box bounds(const Model&, const ModelOptions&);
    const std::vector<gpu::Ref<gpu::Texture>>& images() const { return images_; }

private:
    Renderer& renderer_;
    std::vector<gpu::Ref<gpu::Texture>> images_;
    std::vector<std::vector<Drawable>> drawables_; // for each geometry and level of detail
    std::vector<Vertex> moved_;
};

void add_body(std::vector<LineVertex>&, const Body&, const formats::Geometry*, const Matrix& place, std::uint32_t color);
void add_box(std::vector<LineVertex>&, const Box&, const Matrix& place, std::uint32_t color);
} // namespace xmn::editor
