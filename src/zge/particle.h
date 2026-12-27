#pragma once
// One particle, and where it is now. See particles.cpp.
#include "zge/emitter.h"
#include "zge/math.h"

namespace xmn::zge {
struct Camera;
struct DepthTable;
struct Particle {
    float place[3];
    float born;
    float size;                                          // +10
    float width, height, angle;
    float velocity[3];                                   // or the four numbers of a turn
    float life;                                          // of the kind, divided by its own
    Ptr<Emitter> emitter;
};
static_assert(sizeof(Particle) == 0x34);
Particle* next(const EmitterKind*, const Particle*);     // the younger one; 0 behind the last
float age_of(const EmitterKind*, const Particle*);       // seconds
Vector carried(const Matrix&, const Vector&);
Vector* place_now(const Particle*, const EmitterKind*, Vector* to, Vector* velocity);
void axes_now(Matrix* to, const Vector* velocity, const EmitterKind*, const Particle*);

// ---- drawing, see particles_drawing.cpp ----
Matrix* turn_with_camera(Matrix* to, uint32_t only_heading, Camera*, const Matrix* from); // from: within what turns
void add_light(ParticleColours* to, const ParticleColours* from, const Vector* light, float most);
void colour_at(const ParticleColours*, Vector* colour, float part, float* size); // part of the life: 0 to 1
void draw_by_kind(Emitter*, DepthTable* from_behind);
void draw_as_meshes(Emitter*);
void draw_as_lines(Emitter*);
void draw_as_squares(Emitter*);
} // namespace xmn::zge
