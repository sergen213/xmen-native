#pragma once
// What graphic objects look like (.geo): a geometry has levels of detail, a level uses meshes, a mesh has up to 16 kinds of data and its
// materials. All of them count their users.
#include "zge/containers.h"
#include "zge/entity.h"
#include "zge/memory.h"

namespace xmn::zge {
struct ChunkReader;
// form: bits 2 to 5 the kind of the values, 6 to 15 the bytes in a row, 16 to 31 the rows behind the values.
struct BufferForm { uint32_t form, values; };
struct Buffer {                                          // values of one kind, or a small picture
    uint8_t type, unknown_01[5];
    uint16_t users;
    uint32_t name;
    BufferForm form;
    addr rows;                                           // 0: there are none
};
static_assert(sizeof(Buffer) == 0x18);
Buffer* create_buffer(const BufferForm*);
Buffer* copy(const Buffer*);
Buffer* release(Buffer*);                                // 0: it is gone

struct MeshData { uint8_t kind, unknown_01[3], wide, unknown_05; uint16_t users; uint32_t bytes; addr indices; uint32_t unknown_10[4]; }; // the values follow
static_assert(sizeof(MeshData) == 0x20);
struct MaterialSet { uint16_t users, count, bytes, flags; }; // the materials follow
struct Mesh {
    enum Part : uint32_t { Positions, Faces, FaceNormals, Normals, Colours, Places, Part6, Pivots, Bones, Part9, Weights, Strips, Buffer12, Buffer13, Buffer14, Materials, Parts };
    enum Flag : uint16_t { Transparent = 0x1000, Shadow = 0x800, KeepsValues = 0x2000 }; // Shadow: joined to the mesh before it
    uint16_t kind;                                       // 0: drawn
    uint16_t unknown_02;
    int16_t users;
    addr name;                                           // that of the geometry
    addr parts_0a[13];                                   // see part()
    addr next;                                           // drawn or used with this one
    uint16_t vertices, faces, slots;
    uint8_t unknown_48, unknown_49, bones, unknown_4b, group_count;
    uint16_t flags;
    uint32_t checksum;
    addr face_normals;                                   // the values themselves
    uint32_t unknown_57;
    addr positions;
    addr parts_5f[3];
    addr drawable;                                       // XBoxMesh
    addr shadow_volume;                                  // Drawable of its edges, made at the first shadow
} __attribute__((packed));
static_assert(sizeof(Mesh) == 0x73);
struct MeshUse { uint16_t users; float distance; addr mesh; } __attribute__((packed));
struct Detail {
    uint8_t kind_and_count;                              // count: bits 4 to 7
    uint8_t levels;                                      // see first() and end()
    uint16_t users;
    uint32_t has_shadow;
    Ptr<Mesh> shadow;
    addr collision;
    Ptr<Buffer> values;
    Ptr<MeshUse> uses[4];
    uint32_t count() const { return kind_and_count >> 4; }
    uint32_t kind() const { return kind_and_count & 3; }
    uint32_t first() const { return levels >> 4; }
    uint32_t end() const { return levels & 15; }          // behind the last level
};
static_assert(sizeof(MeshUse) == 10 && sizeof(Detail) == 0x24);
struct Geometry {                                        // TGEO
    uint16_t users;
    uint8_t flags;                                       // bits 0 to 3: levels of detail; 0x10: a copy
    addr details;                                        // PointerArray
    addr values;                                         // Buffer
    uint8_t unknown_0b[5];
    float box[8];
    uint32_t id;
    char name[32];
    uint32_t id_54, part_name, unknown_5c;
} __attribute__((packed));
static_assert(sizeof(Geometry) == 0x60);
uint32_t count_details(const Geometry*);

enum CopyGeometry : uint32_t {                           // what does not stay shared
    OwnPositions = 0x1000, OwnFaces = 0x800, OwnFaceNormals = 0x400, OwnNormals = 0x100, OwnColours = 0x200, OwnPlaces = 0x80, OwnPart6 = 0x40, OwnBones = 0x20, OwnPart9 = 0x10,
    OwnStrips = 8, OwnBuffer12 = 4, OwnBuffer13 = 2, OwnBuffer14 = 1, OwnMaterials = 0x6000, MaterialsThemselves = 0x2000,
    OwnMeshes = 0xffff, OwnUses = 0x1ffff, OwnDetailValues = 0x20000, OwnDetails = 0x4ffff, OwnValues = 0x80000,
};
Geometry* create_geometry();
Geometry* copy(Geometry*, uint32_t flags);
int release(Geometry*);                                  // always 1, like the next ones
int release(Detail*);
int release(Mesh*);
Detail* detail_of(const Geometry*, int32_t index);       // 0 behind the last one
void prepare(const Geometry*);                           // for drawing
Detail* copy(const Detail*, uint32_t flags);
Mesh* copy(Mesh*, uint32_t flags);
Mesh* create_mesh();
void* create_drawable(Mesh*);
void add_detail(Geometry*, Detail*);
bool has_changing_material(const Geometry*);             // one that every object needs for itself
uint32_t has_part(const Mesh*, uint32_t part);
uint32_t part_of(const Mesh*, uint32_t part);
void set_part(Mesh*, uint32_t part, addr);
void release_part(Mesh*, uint32_t part);
void* create_part(uint32_t bytes, Mesh*, uint32_t part, uint32_t keep); // the place for the values; keep: a copy of the present part itself
int release(MaterialSet*);
MaterialSet* copy(const MaterialSet*, uint32_t flags);
Buffer* read_buffer(ChunkReader*);                       // a name, then one row of bytes
Pool* mesh_uses();
Pool* meshes();
Pool* details();
void start_pictures();                                  // the buffers that all geometry draws through
void end_pictures();
} // namespace xmn::zge
