#pragma once
// What the views show: a level with its scenes, or a model with its skeleton and animations.
#include "editor/math.h"
#include "editor/project.h"
#include "formats/animation.h"
#include "formats/mesh.h"
#include "formats/scene.h"

#include <unordered_map>

namespace xmn::editor {
enum class Blending { Opaque, Mix, Faint /* 44 percent */, Add, Subtract };
// How the program draws a material (0x48c420 and 0x4b96e0): the first bytes of "MTLS" and the flags.
struct Look {
    Blending blending = Blending::Opaque;
    bool two_sided = false, decal = false;
};
Look look_of(const formats::Material&);

// A collision shape of Havok in the space of its geometry.
struct Body {
    std::uint32_t kind = 0; // chunk name
    Vec3 position;
    Quat rotation{0, 0, 0, 1};
    Vec3 half;              // box
    Vec3 from, to;          // capsule, cylinder
    float radius = 0;
    std::vector<Vec3> points;
    std::vector<std::array<std::uint32_t, 3>> faces; // of `points`
    std::uint32_t mesh = 0; // checksum of the drawn mesh whose faces it uses
};
Result<std::vector<std::vector<Body>>> read_bodies(Bytes geo); // for each geometry of the file

struct Scene {
    enum File { Textures, Geometry, Instances, Values, Navigation, Animations, FileCount };
    std::string path, name;                     // of the .zit
    std::array<std::string, FileCount> files;   // empty when there is none
    std::array<std::string, FileCount> marks;   // Overlay::fingerprint of what was read
    std::array<std::uint32_t, FileCount> versions{}; // grow with every reading
    formats::TextureFile textures;
    formats::GeometryFile geometry;
    std::vector<std::vector<Body>> bodies;
    formats::InstanceFile instances;
    formats::SceneData data;
    std::vector<LightReach> light_reach;        // of data.lights
    std::vector<formats::WalkGrid> grids;
    std::vector<formats::Animation> animations;
    std::unordered_map<std::uint32_t, std::size_t> geometry_index, texture_index;
    bool support = false;                       // of assets/levels/Common: gives geometry to other scenes and is not shown

    Target target_of_instance(std::size_t index) const;
    Target target_of_light(std::size_t index) const;
    Target target_of_point(std::size_t index) const;
    Target target_of_particle(std::size_t index) const;
    Target target_of_texture(std::size_t index) const;
    Target target_of_material(std::size_t index) const;
};

struct Level {
    LevelInfo info;
    std::vector<Scene> scenes;
    std::vector<std::string> problems;          // files that could not be read
    Box bounds;                                 // of the most visible objects

    struct Found { std::int32_t scene = -1; std::size_t index = 0; };
    Found geometry(std::size_t scene, std::uint32_t id) const; // in this scene, then in the others
    Found texture(std::size_t scene, std::uint32_t id) const;
};
Result<Level> load_level(const Library&, Overlay&, const LevelInfo&);
// Reads the files again whose changes differ. True when there were any.
bool refresh_level(Level&, Overlay&);

// Names that say what an instance is for. Things like triggers have a mesh, but the game never draws it.
bool is_helper(std::uint32_t type);
inline bool is_visible(const formats::Instance& i) { return i.flags & 1; }
inline bool does_collide(const formats::Instance& i) { return i.flags & 2; }

// ---- models ----------------------------------------------------------------------------------------------------------
struct Model {
    std::string path;
    std::vector<formats::Geometry> geometry;
    std::vector<formats::Texture> textures;
    std::vector<formats::Material> materials;   // for meshes with numbers of materials
    std::vector<formats::Instance> instances;
    std::vector<formats::Skeleton> skeletons;   // of the .ins; meshes can bring their own
    std::vector<std::vector<Body>> bodies;

    const formats::Texture* texture(std::uint32_t id) const;
    const formats::Skeleton* skeleton(std::size_t geometry, std::size_t level) const;
};
// A .geo with the .txr and .ins beside it, a scene, or a character.
Result<Model> load_model(const Library&, Overlay&, std::string_view path);
bool is_model(Kind);

struct Local { Vec3 position; Quat rotation{0, 0, 0, 1}; Vec3 scale{1, 1, 1}; };
using Pose = std::vector<Local>;               // for each bone, relative to its parent
Pose rest_pose(const formats::Skeleton&);
Pose pose_at(const formats::Animation&, const formats::Skeleton&, float seconds);
Pose mix(const Pose&, const Pose&, float weight); // 0: the first
std::vector<Matrix> bone_places(const formats::Skeleton&, const Pose&);
std::size_t driven_bones(const formats::Animation&, const formats::Skeleton&); // how many the animation moves
// Positions and normals of a skinned mesh.
void deform(const formats::Mesh&, const formats::Skeleton&, const std::vector<Matrix>& bones, std::vector<Vec3>& positions, std::vector<Vec3>& normals);
} // namespace xmn::editor
