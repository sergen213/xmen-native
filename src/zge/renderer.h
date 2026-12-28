#pragma once
// Start and end of the renderer, and what it throws away.
#include <cstdint>

namespace xmn::zge {
// The picture that the graphics card still draws may need a thing, so its memory lives a while longer: there are two lists, and every
// release empties the older one.
enum class Thrown : uint32_t { Object, Material, OldLight, Emitter, EmitterKind };
void throw_away(void*, Thrown);
int release_thrown();                                   // 1 if there was something
void release_all_thrown();

int start_renderer();                                   // 0 if a part fails
int end_renderer();
int show_frame();                                       // draws everything
void set_picture(float brightness, float contrast, float gamma); // 1: as it is
void set_picture_curve(float brightness, float contrast, float gamma); // three more factors, from the tuning
void send_brightness();
uint32_t clock_time();                                  // milliseconds

struct Camera;
// Calls draw(argument) for the sections of a camera that have something in this list, each with the stencil test that keeps it to its depth.
void set_section(Camera*, uint32_t section);
void set_clears_depth(Camera*, uint32_t);                // of the section that is drawn now
// A part of the engine that the PC never starts (bit 0 of its flags is never set); flying along a spline sets its switch (0x45e0f0).
int end_dormant_effect();                               // 0 if its font cannot be ended; else 1
void forget_dormant_effect();                           // its two blocks of memory and two materials
void draw_sections(Camera*, uint32_t draw, const void* list, uint32_t stride, uint32_t argument);
} // namespace xmn::zge
