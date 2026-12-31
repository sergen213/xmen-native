#pragma once
// A mesh as the graphics card draws it (XBoxMesh): its vertices in one buffer, its indices in another, and groups of triangles with one material
// each. The mesh itself then gives up its normals, colours and texture places, unless somebody still needs them.
#include "zge/geometry.h"
#include "zge/render_buffers.h"

namespace xmn::zge {
struct Material;
struct ShaderKey;
struct Pivot { float place[3]; uint32_t unknown_0c[2]; uint16_t bone; }; // from 1
struct EdgeVertex {                                      // of the shadow: every triangle has its own three
    float place[3];
    uint8_t weights[4];
    int16_t bones[3], unknown_16;                        // of the three corners, first matrix constants
    float next[3], previous[3];                          // the other corners
};
struct SkinVertex { float place[3]; uint8_t weights[4]; float normal[3]; uint8_t colour[4]; float u, v; int16_t bones[4]; }; // bones: first matrix constants
static_assert(sizeof(EdgeVertex) == 48 && sizeof(SkinVertex) == 48);
struct SkinPart {                                        // vertices that together need no more bones than the graphics card has room for
    static constexpr uint32_t kBones = 38;
    int32_t constant[kBones];                            // where the matrix of a bone goes; -1: not needed
    uint32_t first, count;
    uint32_t unknown_a0[2];
};
static_assert(sizeof(SkinPart) == 0xa8);
struct SkinParts {                                       // std::vector
    uint32_t unknown_00;
    Ptr<SkinPart> first, last, end;
    uint32_t count() const { return first ? uint32_t(last.get() - first.get()) : 0; }
    void add(const SkinPart&);
    SkinParts* assign(const SkinParts*);                 // this one
    void clear();
    // The parts of std::vector behind `add` and `assign`.
    static void construct(SkinPart* to, const SkinPart* from); // to 0: nothing
    static SkinPart* copy_to_new(const SkinPart* first, const SkinPart* last, SkinPart* to); // the end of them
    static void construct_copies(SkinPart* first, uint32_t n, const SkinPart* value);
    static SkinPart* fill(SkinParts*, SkinPart* first, uint32_t n, const SkinPart* value); // the end of them
    static void insert_copies(SkinParts*, SkinPart* where, uint32_t n, const SkinPart* value);
    static Ptr<SkinPart>* insert(SkinParts*, Ptr<SkinPart>* result, SkinPart* where, const SkinPart* value);
};
struct DrawGroup {
    enum Kind : uint32_t { List, Fan, Strip, Lines };
    uint32_t kind, first_index, indices, first_vertex, vertices, form, material;
    uint32_t bone_set;                                   // see Mesh::BoneSets
    Matrix bones[SkinPart::kBones];                      // +20, unless the drawable has them
    int32_t constant[SkinPart::kBones];                  // +9a0
    uint32_t one_part;                                   // +a38: all its bones fit, and its vertices know where they are
    Ptr<RenderBuffer> unknown_a3c, unknown_a40, unknown_a44;
    SkinParts parts;                                     // +a48
    uint32_t unknown_a58;
    Ptr<uint16_t> index_copy;                            // +a5c
    Ptr<SkinVertex> vertex_copy;
    void copy(const DrawGroup*);
    void forget_parts() { parts.first = parts.last = parts.end = {}; } // of memory that becomes a group
};
static_assert(offsetof(DrawGroup, constant) == 0x9a0 && offsetof(DrawGroup, parts) == 0xa48 && sizeof(DrawGroup) == 0xa64);
struct Drawable {
    enum Form : uint32_t { Simple = 4, WithNormals = 6, Skinned = 9, Edges = 10, Reflecting = 16, ReflectingSkinned = 17 };
    enum Element : uint32_t { Place, Weights, Normal, Colour, Element4, Texture, Bones = 10, Tangent, Binormal, kElements = 14 };
    enum Type : uint8_t { Float1 = 0x12, Float2 = 0x22, Float3 = 0x32, Float4 = 0x42, Colours = 0x40, Bytes4 = 0x44, Shorts4 = 0x45, Packed3 = 0x16 };
    enum Flag : uint32_t { MeshHasValues = 1, WithoutIndices = 2, Unknown4 = 4 };
    addr table;
    int32_t vertex_locks, index_locks;
    uint32_t group_count;
    Ptr<DrawGroup> groups;                               // +10
    uint32_t vertex_count;
    Ptr<RenderBuffer> vertices, more_vertices;           // +18
    addr edges;                                          // while they are written
    uint32_t form, index_count;                          // +24
    Ptr<RenderBuffer> indices;                           // +2c
    addr index_memory;
    struct { uint8_t type, offset; } elements[kElements]; // +34; offset 0xff: it has none
    uint16_t stride, unknown_52;
    uint32_t flags;                                      // +54
    addr vertex_memory, locked_indices, more_memory;     // +58, while they are locked
    Matrix bones[SkinPart::kBones];                      // +64, if own_bones
    uint8_t own_bones, is_shadow, is_split, unknown_9e7; // +9e4
    SkinParts parts;                                     // +9e8
    uint32_t unknown_9f8;

    // ---- made and gone ----
    Drawable* create(uint32_t form, const Mesh*);
    Drawable* create_shadow(const Mesh*);                     // the edges of its triangles
    Drawable* create_copy(const Drawable*, uint32_t own_values); // 0: they share their buffers
    void clear();
    void* destroy(uint32_t free);
    void set_form(uint32_t);                             // where the elements of a vertex lie
    void fill(const Mesh*);
    void find_tangents(const Mesh*);                     // for the materials with a picture of normals
    // ---- an element of a vertex, while the vertices are locked ----
    Vector* normal(uint32_t i, Vector* to);              // without one: down
    Vector* tangent(uint32_t i, Vector* to);
    Vector* binormal(uint32_t i, Vector* to);
    Vector* texture_place_of(uint32_t i, Vector* to);       // without one: zeros
    void colour(uint32_t i, uint8_t* rgba);              // without one: white
    void colour_parts(uint32_t i, float* rgba);          // the same, from 0 to 1
    void set_colour_parts(uint32_t i, const float* rgba);
    void set_tangent(uint32_t i, const Vector* v);
    DrawGroup* group(uint32_t i);
    void draw_group(uint32_t i);
    // ---- vertices ----
    void lock();                                         // counts
    void unlock();
    void lock_all(uint8_t more);                         // more: the other vertices, too, not counted
    void unlock_all(uint8_t more);
    // Locks of some vertices or indices alone, of the copies that the buffers keep or on the card.
    void lock_vertex_copy(uint32_t first, uint32_t count);
    void unlock_vertex_copy() { vertex_memory = 0; }
    void lock_vertices(uint32_t first, uint32_t count);
    void unlock_vertices();                              // the buffer keeps what was written
    void lock_index_copy(uint32_t first, uint32_t count);
    void unlock_index_copy() { locked_indices = 0; }
    Vector* place(uint32_t i, Vector* to);
    void set_place(uint32_t i, const Vector*);
    void set_normal(uint32_t i, const Vector*);
    void set_colour(uint32_t i, const uint8_t* rgba);
    void set_texture_place(uint32_t i, const Vector*);
    void set_bones(uint32_t i, uint8_t* bone_and_weight); // four pairs, until bone 0. The last weight becomes what is left of 255
    uint8_t* vertex(uint32_t i, uint32_t element) { return guest::ptr<uint8_t>(vertex_memory) + stride * i + elements[element].offset; }
    // ---- drawing ----
    void draw(const DrawGroup*);
    Matrix* bone(int32_t i, DrawGroup*);
    Matrix* bone_of_constant(int32_t constant, DrawGroup*);
    void skin(const DrawGroup*);                         // into the other vertices
    void draw_skinned(DrawGroup*);
    void split_shadow();
    void draw_part(const SkinPart*, DrawGroup*);
    void draw_shadow();                                  // twice, counting in the stencil
};
static_assert(offsetof(Drawable, form) == 0x24 && offsetof(Drawable, stride) == 0x50 && offsetof(Drawable, vertex_memory) == 0x58 && offsetof(Drawable, bones) == 0x64);
static_assert(offsetof(Drawable, own_bones) == 0x9e4 && offsetof(Drawable, parts) == 0x9e8 && sizeof(Drawable) == 0x9fc);
uint32_t stride_of(uint32_t form);
void insert_two(Drawable*, uint32_t at, const EdgeVertex* two);

// ---- of a mesh ----
void* material_set(const Mesh*, int32_t);                // 0 behind the last one
void add_material_set(Mesh*, void*);
uint16_t material_set_count(const Mesh*);
addr mesh_of(const MeshUse*);
void place_of_vertex(const Mesh*, uint32_t i, Vector* to);
Vector* normal_of_face(const Mesh*, uint32_t face, Vector* to);
Vector* texture_place(const Mesh*, uint32_t i, Vector* to); // z, w: 1
struct Edge { uint16_t from, to; };
int32_t edge_of(const Mesh*, int32_t n, Ptr<Edge>* to);  // three for each face; not 0: that was its last one
int32_t edge_number(uint32_t, int32_t face, int32_t edge);
struct MaterialSet;
void draw_skinned_mesh(GraphicObject*);                // once more, into the mask (stencil), as far as its materials belong there
void draw_mask_of_group(Drawable*, DrawGroup*, const MaterialSet*, uint32_t, GraphicObject*, ShaderKey*);
} // namespace xmn::zge
