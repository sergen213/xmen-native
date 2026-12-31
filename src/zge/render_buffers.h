#pragma once
// Vertices and indices on the graphics card, and the lists of all that would have to be made again if the card lost it.
#include "zge/containers.h"
#include "zge/device.h"

namespace xmn::zge {
struct RenderBuffer {
    uint32_t bytes, usage, format, pool;                 // as for Direct3D
    addr buffer;                                         // IDirect3DVertexBuffer9* or IDirect3DIndexBuffer9*
    addr copy;                                           // of its contents, in memory. 0: none yet
};
static_assert(sizeof(RenderBuffer) == 0x18);
struct RenderPicture {                                   // a texture
    uint32_t width, height, levels, usage, format, pool;
    addr picture;                                        // IDirect3DTexture9*
    uint32_t bytes[16];                                  // of a level
    addr copies[16];
};
static_assert(sizeof(RenderPicture) == 0x9c);
struct DepthPicture { uint32_t width, height, format, samples, quality; addr picture; uint32_t discard; };
static_assert(sizeof(DepthPicture) == 0x1c);

void start_render_buffers();                             // at the first use of any of them
int32_t create_vertices(uint32_t bytes, uint32_t usage, uint32_t format, uint32_t pool, Ptr<RenderBuffer>* to); // negative: it fails
int32_t create_indices(uint32_t bytes, uint32_t usage, uint32_t format, uint32_t pool, Ptr<RenderBuffer>* to);
int32_t create_picture(uint32_t width, uint32_t height, uint32_t levels, uint32_t usage, uint32_t format, uint32_t pool, Ptr<RenderPicture>* to);
int32_t create_depth(uint32_t width, uint32_t height, uint32_t format, uint32_t samples, uint32_t quality, uint32_t discard, Ptr<DepthPicture>* to);
int32_t copy_simple_mesh(addr mesh, addr* to);           // ID3DXMesh, with places, normals, colours and one texture
uint32_t release_vertices(RenderBuffer*);                // how many users the buffer still has
uint32_t release_indices(RenderBuffer*);
uint32_t release_picture(RenderPicture*);
uint32_t release_depth(DepthPicture*);
void keep_copy(RenderBuffer*, const void* from, uint32_t offset = 0, int32_t bytes = -1); // of what it holds from there on; -1: up to the end
uint32_t bits_of(uint32_t format);                       // of a pixel
bool buffers_are_released();
void release_all_buffers();                              // all resources, not what is known of them
void create_all_buffers();                               // again, with the copies that were kept
void end_render_buffers();

struct ResourceNode { Ptr<ResourceNode> next, previous; addr resource; };
struct ResourceList {                                    // std::list
    uint32_t unknown_00;
    Ptr<ResourceNode> head;                              // one more, without a resource
    uint32_t count;
    static ResourceNode* create_head();
    ResourceNode* create_node(ResourceNode* next, ResourceNode* previous, const addr* resource);
    void grow(uint32_t by) { count += by; }
    void remove(const addr* resource);
    void add(addr resource);
    void destroy();                                      // at the end of the program: the nodes and the head
};
static_assert(sizeof(ResourceNode) == 12);
} // namespace xmn::zge
