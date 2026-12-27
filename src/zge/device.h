#pragma once
// The only way from the rewritten engine to the graphics card. Today it calls the Direct3D 9 device of the original program through its
// table; a renderer without COM has to replace device.cpp alone. Numbers of states, formats and primitives are those of Direct3D 9.
#include "runtime/guest.h"

namespace xmn::zge {
struct Matrix;
struct Vector;
namespace device {
enum State : uint32_t { ZEnable = 7, FillMode = 8, StencilEnable = 52, StencilFail, StencilZFail, StencilPass, StencilFunction, StencilReference, StencilMask };
enum Target : uint32_t { Colour = 1, Depth = 2, Stencil = 4 };
struct Viewport { uint32_t x, y, width, height; float near, far; };

void set_state(uint32_t state, uint32_t value);         // nothing happens if it has this value already
uint32_t state(uint32_t);                               // the value that was set last, ~0 after forget_states()
void forget_states();                                   // of textures, too
bool clear(uint32_t targets, uint32_t colour);          // the whole target; depth 1, stencil 0
bool show();                                            // the finished picture
void end_scene();
void set_viewport(const Viewport&);
Viewport viewport();
void set_transform(uint32_t type, const Matrix*);      // of the fixed pipeline; the matrix lies in guest memory
bool create_vertex_shader(guest::addr code, guest::addr* shader); // false if it fails; everything lies in guest memory
bool create_pixel_shader(guest::addr code, guest::addr* shader);
bool create_vertex_declaration(guest::addr elements, guest::addr* declaration);
void set_vertex_shader(guest::addr);
void set_pixel_shader(guest::addr);
void set_vertex_declaration(guest::addr);
void set_vertex_constants(uint32_t first, const Vector*, uint32_t count);
void draw(uint32_t primitive, uint32_t count, const void* vertices, uint32_t stride); // vertices from memory

// For the parts of the program that draw without the renderer.
bool begin_scene();
void set_texture(uint32_t stage, guest::addr);
void set_stage(uint32_t stage, uint32_t what, uint32_t value); // like set_state
void set_sampler(uint32_t sampler, uint32_t what, uint32_t value);
void set_vertex_format(uint32_t);
void create_vertex_buffer(uint32_t bytes, uint32_t format, guest::addr* buffer); // unchanged if it fails; lies in guest memory
void* lock(guest::addr buffer, uint32_t bytes);
void unlock(guest::addr buffer);
void release(guest::addr object);
void set_vertices(guest::addr buffer, uint32_t stride);
void draw_buffer(uint32_t primitive, uint32_t count);
} // namespace device
} // namespace xmn::zge
