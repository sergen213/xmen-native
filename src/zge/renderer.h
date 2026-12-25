#pragma once
// Start and end of the renderer, and what it throws away.
#include <cstdint>

namespace xmn::zge {
// The picture that the graphics card still draws may need a thing, so its memory lives a while longer: there are two lists, and every
// release empties the older one.
enum class Thrown : uint32_t { Object, Mesh, OldLight, Model, Material };
void throw_away(void*, Thrown);
int release_thrown();                                   // 1 if there was something
void release_all_thrown();

int start_renderer();                                   // 0 if a part fails
int end_renderer();
int show_frame();                                       // draws everything
void set_picture(float brightness, float contrast, float gamma); // 1: as it is
uint32_t clock_time();                                  // milliseconds
} // namespace xmn::zge
