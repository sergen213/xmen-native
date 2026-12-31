#pragma once
// Triangles that the game makes anew in every frame ("zglPrim"): particles, beams, trails. Vertices and lists have a heap of their own. A
// list holds commands in two buffers: one is filled while the other one may still be drawn.
#include "zge/memory.h"

namespace xmn::zge {
struct Matrix;
struct DrawVertex { float x, y, z; uint32_t colour; float u, v; }; // colour: A, R, G, B from the highest byte
struct DrawVertices {
    enum Shape : uint32_t { Triangles = 0, Strip = 1, Quads = 2 };
    uint16_t count, unknown_02;
    float unknown_04;
    uint32_t unknown_08, unknown_0c;
    uint32_t shape;
    DrawVertex vertex[1];                               // `count` of them
};
struct DrawCommands {
    enum Command : uint8_t { Texture = 1, List, Vertices, Unknown, Placed, End = 7 };
    Ptr<uint8_t> data;
    uint32_t bytes;
    Ptr<uint8_t> at;                                    // for writing and for reading
    uint32_t texture;                                   // the last one, or -1
    uint32_t unknown_10[4];
    float unknown_20;
    uint32_t unknown_24[15];
    Ptr<uint8_t> last;                                  // command
    uint32_t unknown_64[7];
};
static_assert(sizeof(DrawCommands) == 0x80);
struct DrawListBuffers { Ptr<DrawCommands> both[2], filled; };
struct DrawList {
    uint32_t unknown_flags : 28, listed : 1, second : 1, unknown_30 : 2; // second: the buffer that is used now
    Ptr<DrawListBuffers> buffers;
    Ptr<DrawCommands> filled;                           // between begin() and end()
    uint32_t unknown_0c;
};
static_assert(sizeof(DrawList) == 0x10);

void set_draw_heap_size(uint32_t bytes);                // before it starts
void start_draw_heap();
void end_draw_heap();
int start_draw_lists();                                 // the lists that are drawn in every picture; always 1
int end_draw_lists();                                   // with the heap; always 1

DrawVertices* create_vertices(uint32_t shape, uint32_t unknown_0c, uint32_t count); // 0 without memory
void destroy(DrawVertices*);
void set_vertices_number(DrawVertices*, float);
void set_vertex_colour(DrawVertices*, uint32_t index, const uint8_t* rgba);

DrawCommands* init_commands(DrawCommands*, uint32_t bytes); // in memory that is there; gives it its bytes
DrawListBuffers* init_buffers(uint32_t bytes, DrawListBuffers*); // both of them
void release_commands(DrawListBuffers*);                   // both of them, not the pair itself
DrawList* create_draw_list(uint32_t, uint32_t textures, uint32_t matrices, uint32_t blocks, uint32_t vertices); // how many of each it may hold
void destroy(DrawList*);
int begin(DrawList*);                                   // empties the other buffer; always 1
void end(DrawList*);
void use_texture(DrawList*, uint32_t texture);
void place(DrawList*, const Matrix*);
void add(DrawList*, const DrawVertices*);
void draw(const DrawList*);
void draw(DrawCommands*);
void draw(uint32_t shape, const DrawVertex*, uint32_t count, uint32_t texture, const Matrix*); // shape: as Direct3D counts them, or 8 for quads
} // namespace xmn::zge
