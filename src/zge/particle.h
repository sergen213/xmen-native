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
void begin_again(EmitterKind*, Particle* oldest);        // the oldest one ends and begins again as the youngest
Particle* next(const EmitterKind*, const Particle*);     // the younger one; 0 behind the last
float age_of(const EmitterKind*, const Particle*);       // seconds
Vector* place_now(const Particle*, const EmitterKind*, Vector* to, Vector* velocity);
void axes_now(Matrix* to, const Vector* velocity, const EmitterKind*, const Particle*);

// ---- drawing, see particles_drawing.cpp ----
Matrix* turn_with_camera(Matrix* to, uint32_t only_heading, Camera*, const Matrix* from); // from: within what turns
Vector* light_at(Emitter*, Vector* to);                  // the light where it stands, 1 is the usual strength; `to` back
void add_light(ParticleColours* to, const ParticleColours* from, const Vector* light, float most);
void colour_at(const ParticleColours*, Vector* colour, float part, float* size); // part of the life: 0 to 1
void draw_by_kind(Emitter*, DepthTable* from_behind);
void draw_by_depth(Emitter*);                           // the visitor of visit_by_depth() for that table
void draw_one_by_one(Emitter*);                          // the types that are not drawn together or from behind
void draw_as_meshes(Emitter*);
void draw_as_lines(Emitter*);
void draw_as_squares(Emitter*);

// ---- the corners of the pictures for the vertex shaders, see particle_vertices.cpp ----
struct FlipState {                                       // what the choice of a picture looks at
    uint8_t period, unknown_01[3];                       // of the pictures that go forth and back
    float age, pictures, part;                           // part: of its life
    addr particle;
};
struct FlipBook {
    addr choose;                                         // the function of the original that picks the picture
    addr look;                                           // Material::look
    FlipState state;
    uint32_t columns;
    float width, height;                                 // of one picture, in parts of the texture
};
static_assert(sizeof(FlipBook) == 0x28 && offsetof(FlipBook, state) == 8 && offsetof(FlipState, particle) == 0x10);
uint8_t picture_by_life(const uint32_t* look, const FlipState*);
uint8_t picture_in_loop(const uint32_t* look, const FlipState*);
uint8_t picture_forth_and_back(const uint32_t* look, const FlipState*);
uint8_t picture_in_own_loop(const uint32_t* look, const FlipState*);
uint8_t picture_first_only(const uint32_t* look, const FlipState*); // the first, always. A menu class has it as its answer "no", too
void start_flipbook(FlipBook*, const uint32_t* look);
void next_picture(FlipBook*, const Particle*, float age, float part, float* left, float* right, float* top, float* bottom);
void make_corners(EmitterKind*);
void make_corners_of_still(EmitterKind*);
void make_corners_of_changing(EmitterKind*);
void make_turned_corners_of_still(EmitterKind*);
void make_turned_corners_of_changing(EmitterKind*);
void free_corners(EmitterKind*);
} // namespace xmn::zge
