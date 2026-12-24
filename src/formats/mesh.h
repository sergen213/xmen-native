#pragma once
#include "formats/texture.h"

#include <array>

namespace xmn::formats {
struct Bone {
    std::uint32_t id = 0;
    std::string name;
    std::int32_t parent = -1; // index in the skeleton
    Vec3 offset;              // from the parent; the bind pose has no rotation
};
struct Skeleton {
    std::uint32_t model = 0;
    std::vector<Bone> bones;
};
Result<Skeleton> read_skeleton(Bytes mdlb); // "MDLB" and "MOBO"

struct Face {
    std::uint8_t slot = 0;  // material slot of the mesh
    std::uint8_t flags = 0; // edge flags
    std::array<std::uint16_t, 3> vertex{};
};
static_assert(sizeof(Face) == 8);

struct Influence {
    std::uint8_t bone = 0; // index in the skeleton
    std::uint8_t weight = 0;
};

struct Strip {
    std::uint8_t slot = 0;
    std::vector<std::uint16_t> indices; // with the engine's flags, see strip_faces
    std::uint8_t palette = 0;           // index in Mesh::palettes
};
// The triangles that a strip draws. Strips whose first index has bit 15 say for each index whether it draws a triangle (bit 15
// clear) and whether that triangle is turned (bit 14); the others alternate as usual.
std::vector<std::array<std::uint16_t, 3>> strip_faces(const Strip&);

// One level of detail ("TGPT" with the chunks behind it).
struct Mesh {
    std::uint16_t flags = 0; // bit 1: skinned, bit 11: shadow mesh
    std::uint32_t checksum = 0;
    float distance = 0; // up to which the level is used
    std::vector<Vec3> positions;
    std::vector<Vec3> normals;             // these five are empty or have one entry for each position
    std::vector<std::uint32_t> colors;     // red in the low byte
    std::vector<std::array<float, 2>> uvs; // v grows downwards
    std::vector<std::array<Influence, 4>> weights;
    std::vector<Vec3> face_normals; // empty or one for each face
    std::vector<Face> faces;
    std::vector<Strip> strips;
    std::vector<Vec3> bone_pivots;                   // in model space
    std::vector<std::vector<std::uint8_t>> palettes; // lists of bones (index in the skeleton) for the strips
    std::vector<std::uint16_t> material_slots;       // index in the materials of the .txr
    std::vector<Material> materials;                 // characters bring their own
    Skeleton skeleton;
    std::vector<Mesh> shadow; // empty or one simple closed mesh without materials; that it is for the shadow is a guess
};

struct CollisionShape {
    std::uint32_t kind = 0; // chunk name, for example "HBOS"
    Vec3 half_extent;       // HBOS
    float radius = 0;       // HSPS
    std::vector<Vec3> points; // HCOS
    std::vector<Mesh> meshes; // HT1S
};

struct Geometry {
    std::uint32_t id = 0;
    std::string name;
    Box bounds;
    std::uint32_t type = 0;          // hash of a type name such as "PropDef" or "AISpawn"
    std::vector<std::uint8_t> parameters; // of that type
    std::vector<Mesh> levels;
    std::vector<CollisionShape> collision;
};
Result<Geometry> read_geometry(Bytes tgeo);

// .geo
struct GeometryFile {
    std::vector<Geometry> geometry;
    std::vector<std::uint32_t> skipped; // names of chunks that were not read
    std::size_t slack = 0;
};
Result<GeometryFile> read_geometry_file(Bytes file);

struct Instance {
    std::uint32_t id = 0;
    std::string name;
    std::uint32_t flags = 0;
    std::uint32_t geometry = 0;
    std::uint32_t parent = 0; // instance or bone, 0: none
    Vec3 position;
    Quat rotation; // v' = q v q*
    Box bounds;    // in the world
    std::uint32_t type = 0;
    std::vector<std::uint8_t> parameters;
};
// .ins
struct InstanceFile {
    std::vector<Instance> instances;
    std::vector<Skeleton> skeletons;
    std::size_t slack = 0;
};
Result<InstanceFile> read_instance_file(Bytes file);

// A character ("FMDL"), an entry of npc.zal and of the archives of the players.
struct Character {
    std::vector<Texture> textures;
    std::vector<Geometry> geometry;
    std::vector<Instance> instances;
    std::vector<std::uint32_t> skipped;
};
Result<Character> read_character(Bytes file);
} // namespace xmn::formats
