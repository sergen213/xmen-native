#pragma once
#include "zge/chunk_file.h"
#include "zge/geometry.h"

namespace xmn::zge {
struct GeometryReading {                                 // what the handlers of the chunks hand to each other
    uint32_t unknown_00[3];
    Ptr<Geometry> geometry;
    Ptr<Detail> detail;
    Ptr<MeshUse> use;
    Ptr<Mesh> mesh;
    uint32_t unknown_1c[5];
    AnyPtr table;
    uint32_t table_bytes;
    AnyPtr indices_8, indices_16;
    uint32_t index_bytes;
    uint32_t value_bytes[3];                             // in all meshes: buffers 14, 12, 13
};
static_assert(sizeof(GeometryReading) == 0x50);
int finish_table(uint32_t part, GeometryReading*);
int read_inner(ChunkReader*, void* context);
} // namespace xmn::zge
