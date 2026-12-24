#pragma once
#include "formats/texture.h"

namespace xmn::formats {
// .zit: which files make up a scene
struct SceneFile {
    Box bounds;
    std::string textures, geometry, instances, data, animations, navigation; // file names, empty when there is none
    std::vector<std::uint32_t> skipped;                                        // names of chunks that were not read
};
Result<SceneFile> read_scene_file(Bytes file);

// .zix: text index of the tools; the game does not need it
struct IndexEntry {
    std::uint32_t id = 0;
    std::string name, type;
    std::int64_t offset = 0; // in the file of that type
};
Result<std::vector<IndexEntry>> read_index_file(Bytes file);

// .nav: where characters can walk, one bit for each square
struct WalkGrid {
    Vec3 min, max; // y is the height range of the floor
    float cell = 0;
    std::uint32_t width = 0, depth = 0; // squares along x and z
    std::vector<std::uint8_t> bits;     // column by column: all squares along z for x = 0, then x = 1

    bool walkable(std::uint32_t x, std::uint32_t z) const {
        const std::size_t i = std::size_t{x} * depth + z;
        return bits[i / 8] >> (i % 8) & 1;
    }
};
Result<std::vector<WalkGrid>> read_navigation_file(Bytes file);

struct ScenePoint { // "SDPT" and "SDDA": places with a type and its values, for example trigger logic or attachments
    std::uint32_t id = 0;
    std::uint32_t parent = 0; // instance that an attachment follows
    std::uint32_t bone = 0;
    Vec3 position;
    Quat rotation;
    std::uint32_t type = 0;
    std::vector<std::uint8_t> parameters;
};
struct Light {
    std::uint32_t id = 0;
    std::uint32_t flags = 0;
    Vec3 position, direction;
    float inner_angle = 0, outer_angle = 0; // degrees
    std::uint32_t color = 0;                // red in the low byte
    float range = 0;                        // metres
    float strength = 0;                     // negative: takes light away
};
struct Spline {
    struct Point {
        Vec3 position, in, out;
        std::uint32_t flags = 0;
    };
    std::uint32_t id = 0;
    std::vector<Point> points;
};
struct NavigationGraph {
    struct Node {
        std::uint32_t id = 0;
        Vec3 position;
        std::uint32_t type = 0; // most nodes have none
        std::vector<std::uint8_t> parameters;
        std::vector<std::uint16_t> links; // indices of nodes
    };
    std::vector<Node> nodes;
};
struct VisibilityVolume {
    std::uint32_t id = 0;
    Box bounds;
    std::vector<std::uint32_t> visible;
};
struct Force {
    std::uint32_t id = 0;
    Vec3 acceleration;
};
struct ParticleSystem {
    std::uint32_t id = 0;
    std::string name;
    std::uint32_t geometry = 0;
    std::uint32_t force = 0;
    std::vector<std::uint8_t> definition; // the whole record
    std::vector<Material> materials;
};
struct ParticleInstance {
    std::uint32_t id = 0;
    std::uint32_t system = 0;
    std::string name;
    Vec3 position;
    Quat rotation;
};
// .dat of a scene
struct SceneData {
    std::vector<ScenePoint> points, attachments;
    std::vector<Light> lights;
    std::vector<Spline> splines;
    std::vector<NavigationGraph> graphs;
    std::vector<VisibilityVolume> volumes;
    std::vector<Force> forces;
    std::vector<ParticleSystem> particles;
    std::vector<ParticleInstance> particle_instances;
    std::vector<std::pair<std::uint32_t, std::size_t>> skipped; // chunks that are not decoded: name, size
};
Result<SceneData> read_scene_data(Bytes file);
} // namespace xmn::formats
