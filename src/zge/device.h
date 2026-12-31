#pragma once
// The only way from the rewritten engine to the graphics card. Today it calls the Direct3D 9 device of the original program through its
// table; a renderer without COM has to replace device.cpp alone. Numbers of states, formats and primitives are those of Direct3D 9.
#include "runtime/guest.h"

namespace xmn::zge {
struct Matrix;
struct Vector;
namespace device {
enum State : uint32_t { ZEnable = 7, FillMode = 8, ZWrite = 14, AlphaTest = 15, SourceBlend = 19, TargetBlend = 20, CullMode = 22, ZFunction = 23, AlphaReference = 24, AlphaFunction = 25, AlphaBlend = 27, FogEnable = 28, SpecularEnable = 29, StencilEnable = 52, StencilFail, StencilZFail, StencilPass, StencilFunction, StencilReference, StencilMask, StencilWriteMask, ColourWrite = 168, BlendOperation = 171, BlendFactor = 193, DepthBias = 195 };
enum Compare : uint32_t { Less = 2, Equal = 3, Greater = 5, GreaterOrEqual = 7, NotEqual = 6, Always = 8 };
enum Blend : uint32_t { Zero = 1, One = 2, SourceAlpha = 5, InverseSourceAlpha = 6, Factor = 14, InverseFactor = 15 };
enum Stage : uint32_t { ColourOperation = 1, ColourArgument1, ColourArgument2, AlphaOperation, AlphaArgument1, AlphaArgument2 };
enum Sampler : uint32_t { AddressU = 1, AddressV, AddressW, MagnifyFilter = 5, MinifyFilter, MipFilter, MipBias };
enum Target : uint32_t { Colour = 1, Depth = 2, Stencil = 4 };
struct Viewport { uint32_t x, y, width, height; float near, far; };

void set_state(uint32_t state, uint32_t value);         // nothing happens if it has this value already
uint32_t state(uint32_t);                               // the value that was set last, ~0 after forget_states()
void forget_states();                                   // of textures, too
void set_stage(uint32_t texture, uint32_t state, uint32_t value); // D3DTEXTURESTAGESTATETYPE; again nothing happens if it is so already
void set_sampler(uint32_t texture, uint32_t state, uint32_t value); // D3DSAMPLERSTATETYPE
guest::addr texture(uint32_t n);
bool set_texture(uint32_t n, guest::addr);              // always tells the device
bool clear(uint32_t targets, uint32_t colour);          // the whole target; depth 1, stencil 0
bool show();                                            // the finished picture
void end_scene();
void set_brightness(const uint16_t (&curves)[3][256]);  // of red, green and blue on the screen
void set_viewport(const Viewport&);
Viewport viewport();
void set_transform(uint32_t type, const Matrix*);      // of the fixed pipeline; the matrix lies in guest memory
struct Rows { uint32_t distance; guest::addr first; };     // distance: bytes from a row to the next one
Rows lock_level(guest::addr texture, uint32_t level);
void unlock_level(guest::addr texture, uint32_t level);
bool create_vertex_shader(guest::addr code, guest::addr* shader); // false if it fails; everything lies in guest memory
bool create_pixel_shader(guest::addr code, guest::addr* shader);
bool create_vertex_declaration(guest::addr elements, guest::addr* declaration);
void set_vertex_shader(guest::addr);
void set_pixel_shader(guest::addr);
void set_vertex_declaration(guest::addr);
void set_pixel_constants(uint32_t first, const Vector*, uint32_t count);
void set_vertex_constants(uint32_t first, const Vector*, uint32_t count);
bool draw(uint32_t primitive, uint32_t count, const void* vertices, uint32_t stride); // vertices from memory
enum Primitive : uint32_t { Lines = 2, Triangles = 4, Strip = 5, Fan = 6 };
void draw_vertices(uint32_t primitive, uint32_t first, uint32_t count); // count: of primitives
void draw_indexed(uint32_t primitive, uint32_t first_vertex, uint32_t vertices, uint32_t first_index, uint32_t count);
void draw_indexed_from(uint32_t primitive, uint32_t vertices, uint32_t count, const uint16_t* indices, const void* data, uint32_t stride); // everything from memory
void set_vertex_format(uint32_t);                        // D3DFVF, without a shader's declaration
void use_vertices(guest::addr buffer, uint32_t stride);
void use_indices(guest::addr buffer);
// ---- buffers and pictures; a negative result: it failed ----
int32_t create_vertices(uint32_t bytes, uint32_t usage, uint32_t format, uint32_t pool, guest::addr* buffer);
int32_t create_indices(uint32_t bytes, uint32_t usage, uint32_t format, uint32_t pool, guest::addr* buffer);
int32_t create_texture(uint32_t width, uint32_t height, uint32_t levels, uint32_t usage, uint32_t format, uint32_t pool, guest::addr* texture);
// The same on a device that the caller names, as the functions of the library of Direct3D do.
int32_t create_texture_on(guest::addr device, uint32_t width, uint32_t height, uint32_t levels, uint32_t usage, uint32_t format, uint32_t pool, guest::addr* texture);
int32_t create_depth(uint32_t width, uint32_t height, uint32_t format, uint32_t samples, uint32_t quality, uint32_t discard, guest::addr* surface);
int32_t copy_simple_mesh(guest::addr mesh, guest::addr* to);
void* lock(guest::addr buffer, uint32_t bytes = 0);     // from its start; 0: all
void* lock(guest::addr buffer, uint32_t offset, uint32_t bytes, uint32_t flags = 0);
void unlock(guest::addr buffer);
uint32_t add_user(guest::addr object);
// ---- textures as their loaders make them, with the device of the engine -----
struct Description { uint32_t format, type, usage, pool, samples, quality, width, height; }; // D3DSURFACE_DESC
int32_t create_picture(uint32_t width, uint32_t height, uint32_t levels, uint32_t format, guest::addr* texture); // one that survives a lost device
int32_t create_cube_picture(uint32_t edge, uint32_t format, guest::addr* texture); // one level
guest::addr bound_texture(uint32_t stage);              // asks the card; counts as one more user; 0: none
guest::addr level_surface(guest::addr texture, uint32_t level); // one more user; 0 if there is none
guest::addr face_surface(guest::addr cube, uint32_t face);      // its largest level
Description describe_surface(guest::addr surface);      // all 0 if it cannot say
guest::addr back_buffer();                              // one more user; 0 if there is none
guest::addr copy_of_target(guest::addr surface, const Description&); // in memory of the machine, one user; 0 if it fails
Description describe_level(guest::addr texture, uint32_t level);
uint32_t level_count(guest::addr texture);
bool lock_surface(guest::addr surface, Rows*);          // the rows lie in guest memory
void unlock_surface(guest::addr surface);
uint32_t release(guest::addr object);                   // how many users are left

// ---- what is drawn into. Whoever gets a surface releases it ----
struct Size { uint32_t width, height; };
struct Rectangle { int32_t left, top, right, bottom; };
guest::addr back_buffer();                              // one more user
guest::addr target();
guest::addr depth_target();                             // 0: there is none
void set_target(guest::addr surface);
void set_depth_target(guest::addr surface);
guest::addr surface_of(guest::addr picture);            // the largest one
Size size_of(guest::addr picture);
Size size_of_surface(guest::addr surface);
void set_scissor(const Rectangle&);
bool clear_area(const Rectangle&, uint32_t targets, uint32_t colour); // that part of the target; depth 1, stencil 0
bool reset(const void* parameters);                     // D3DPRESENT_PARAMETERS in guest memory
void stretch(guest::addr from, guest::addr to);         // the whole of one surface onto the whole of the other, smoothly

// For the parts of the program that draw without the renderer.
bool begin_scene();
void put_texture(uint32_t stage, guest::addr);          // set_texture() without remembering it, as this part does
void create_vertex_buffer(uint32_t bytes, uint32_t format, guest::addr* buffer); // unchanged if it fails; lies in guest memory
} // namespace device
} // namespace xmn::zge
