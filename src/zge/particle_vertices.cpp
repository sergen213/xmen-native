// What the vertex shaders turn into the pictures of particles: four corners for each particle of a kind, written again every time the
// kind is drawn or stepped. A kind whose particles keep to an axis writes their angle too. Where the material holds several pictures
// side by side, each particle shows one of them, which changes with its age.
#include "zge/particle.h"
#include "zge/material.h"
#include "zge/memory.h"
#include <bit>
#include <cmath>
#include <cstddef>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
// Four colours that the vertex shader reads as the corner of the picture: red is across, green down, both 0 or 255 for a whole texture.
// The two other bytes are left as they are; what the program holds in them at its start stays.
constexpr addr kCornerColours = 0x8ba768, kParticlesInCorners = 0x4ab07e0;
// The functions of the original that pick a picture, by Material::picture_change.
constexpr addr kByLife = 0x4bc210, kInALoop = 0x4bc220, kForthAndBack = 0x4bc250, kInALoopFromItsOwn = 0x4bc280, kFirstOnly = 0x4bc2f0;

struct Corner { float place[3], velocity[3], age; uint32_t colour; };
struct TurnedCorner { Corner corner; float angle; };
static_assert(sizeof(Corner) == 0x20 && sizeof(TurnedCorner) == 0x24);

uint8_t corner_byte(float v) { return uint8_t(int32_t(v * 255.0f)); }
void set_corner(uint32_t corner, uint32_t byte, uint8_t value) { ref<uint8_t>(kCornerColours + corner * 4 + byte) = value; }
void set_corners(uint8_t left, uint8_t right, uint8_t top, uint8_t bottom) {
    set_corner(0, 0, left), set_corner(3, 0, left), set_corner(1, 0, right), set_corner(2, 0, right);
    set_corner(0, 1, top), set_corner(1, 1, top), set_corner(2, 1, bottom), set_corner(3, 1, bottom);
}
void write_corner(Corner* to, const Particle* p, float age, uint32_t which) {
    for (uint32_t i = 0; i < 3; ++i) to->place[i] = p->place[i], to->velocity[i] = p->velocity[i];
    to->age = age;
    const uint32_t c = ref<uint32_t>(kCornerColours + which * 4);
    to->colour = (c & 0xff00ff00) | (c & 0xff) << 16 | (c >> 16 & 0xff); // as a D3DCOLOR: red and blue change places
}
void write_corners(Corner* to, const Particle* p, float age) {
    ++ref<uint32_t>(kParticlesInCorners);
    for (uint32_t i = 0; i < 4; ++i) write_corner(to + i, p, age, i);
}
void write_corners(TurnedCorner* to, const Particle* p, float age) {
    ++ref<uint32_t>(kParticlesInCorners);
    for (uint32_t i = 0; i < 4; ++i) write_corner(&to[i].corner, p, age, i), to[i].angle = p->angle;
}
addr take(uint32_t bytes) { return bytes ? guest::to_guest(engine_heap().allocate(16, bytes)) : 0; }
// Both lists are made at the first time, for as many particles as the kind can have. Nothing ever writes the second one.
void make_lists(EmitterKind* k, uint32_t corner_bytes) {
    if (k->corners) return;
    k->corners = take(k->element_words * 4 * corner_bytes);
    k->other_corners = take(k->element_words * 4 * uint32_t(sizeof(Corner)));
}
const Particle* oldest(const EmitterKind* k) { return k->alive ? ptr<Particle>(k->oldest) : nullptr; }
template <class C> void make_still(EmitterKind* k) {      // the whole texture for every particle
    if (!k->elements) return;
    set_corners(0, 255, 0, 255);
    make_lists(k, sizeof(C));
    uint32_t count = 0;
    C* to = ptr<C>(k->corners);
    for (const Particle* p = oldest(k); p; p = next(k, p), to += 4, count += 4) write_corners(to, p, k->clock - p->born);
    k->corner_count = count;
}
template <class C> void make_changing(EmitterKind* k) {   // each particle with the picture of its age
    if (!k->elements) return;
    FlipBook pictures;
    start_flipbook(&pictures, &static_cast<const Material*>(k->material.get())->look);
    const float by_lifetime = 1.0f / k->lifetime;
    make_lists(k, sizeof(C));
    uint32_t count = 0;
    C* to = ptr<C>(k->corners);
    for (const Particle* p = oldest(k); p; p = next(k, p), to += 4, count += 4) {
        const float age = k->clock - p->born;
        float left, right, top, bottom;
        next_picture(&pictures, p, age, age * by_lifetime, &left, &right, &top, &bottom);
        set_corners(corner_byte(left), corner_byte(right), corner_byte(top), corner_byte(bottom));
        write_corners(to, p, age);
    }
    k->corner_count = count;
}
const Material& material_of(const uint32_t* look) { return *reinterpret_cast<const Material*>(reinterpret_cast<const char*>(look) - offsetof(Material, look)); }
uint8_t shown_until(float rate, float age) { return uint8_t(whole_towards_zero(x87(rate) * age)); } // pictures that have passed, one byte of it
} // namespace

uint8_t picture_by_life(const uint32_t*, const FlipState* s) { return uint8_t(whole_towards_zero(x87(s->part) * s->pictures)); }
uint8_t picture_in_loop(const uint32_t* look, const FlipState* s) {
    const Material& m = material_of(look);
    return uint8_t(shown_until(m.picture_rate, s->age) % m.pictures);
}
uint8_t picture_forth_and_back(const uint32_t* look, const FlipState* s) {
    const Material& m = material_of(look);
    const uint32_t at = shown_until(m.picture_rate, s->age) % s->period;
    return uint8_t(uint8_t(at) < m.pictures ? at : s->period - at);
}
// A loop that each particle starts somewhere else: the number comes from the time of its birth and from where it lies in memory.
uint8_t picture_first_only(const uint32_t*, const FlipState*) { return 0; }
uint8_t picture_in_own_loop(const uint32_t* look, const FlipState* s) {
    const Material& m = material_of(look);
    const uint32_t seed = (std::bit_cast<uint32_t>(ptr<Particle>(s->particle)->born) & 0xffff) * 0x13d309 + 0x2174ed;
    const uint32_t passed = uint32_t(int32_t(whole_towards_zero(x87(m.picture_rate) * s->age)));
    const uint32_t turned = std::rotl(seed, int(passed * uint32_t(-7) & 31));
    const uint32_t by_place = s->particle >> 3 & 31;
    return uint8_t(uint8_t(std::rotl(turned, int(by_place))) % m.pictures);
}

void start_flipbook(FlipBook* to, const uint32_t* look) {
    const Material& m = material_of(look);
    to->look = guest::to_guest(look);
    to->state.pictures = float(m.pictures);
    to->state.period = m.pictures == 1 ? uint8_t(1) : uint8_t((m.pictures + 0x7f) * 2);
    switch (m.picture_change) {
    case 1: to->choose = kByLife; break;
    case 2: to->choose = kInALoop; break;
    case 3: to->choose = kForthAndBack; break;
    case 4: to->choose = kInALoopFromItsOwn; break;
    default: to->choose = kFirstOnly;
    }
    to->columns = m.columns;
    const x87 width = x87(1.0f) / m.columns;
    to->width = float(width);
    const float rows = float(m.pictures) * float(width);
    float whole = float(std::floor(double(rows)));
    if (whole != rows) whole = whole + 1.0f;
    to->height = 1.0f / whole;
}

void next_picture(FlipBook* f, const Particle* p, float age, float part, float* left, float* right, float* top, float* bottom) {
    f->state.age = age;
    f->state.part = part;
    f->state.particle = guest::to_guest(p);
    const uint32_t* look = ptr<uint32_t>(f->look);
    uint8_t picture = 0;
    switch (f->choose) {
    case kByLife: picture = picture_by_life(look, &f->state); break;
    case kInALoop: picture = picture_in_loop(look, &f->state); break;
    case kForthAndBack: picture = picture_forth_and_back(look, &f->state); break;
    case kInALoopFromItsOwn: picture = picture_in_own_loop(look, &f->state); break;
    }
    const uint32_t row = picture / f->columns, column = picture - f->columns * row;
    const x87 x = x87(int32_t(column)) * f->width;
    *left = float(x);
    *right = float(x + f->width);
    const x87 y = x87(int32_t(row)) * f->height;
    *top = float(y);
    *bottom = float(y + f->height);
}

void make_corners_of_still(EmitterKind* k) { make_still<Corner>(k); }
void make_corners_of_changing(EmitterKind* k) { make_changing<Corner>(k); }
void make_turned_corners_of_still(EmitterKind* k) { make_still<TurnedCorner>(k); }
void make_turned_corners_of_changing(EmitterKind* k) { make_changing<TurnedCorner>(k); }

void make_corners(EmitterKind* k) {
    const auto* const m = static_cast<const Material*>(k->material.get());
    const bool changes = m && m->picture_change;
    if (k->type() == Billboard || k->type() == FixedBillboard)
        changes ? make_corners_of_changing(k) : make_corners_of_still(k);
    else if (const uint32_t axis = k->settings.axis; axis == 3 || axis == 4 || axis == 5)
        changes ? make_turned_corners_of_changing(k) : make_turned_corners_of_still(k);
}

void free_corners(EmitterKind* k) {
    if (k->corners) {
        engine_heap().release(ptr(k->corners));
        k->corner_count = 0;                               // the list itself stays noted
    }
    if (k->other_corners) {
        engine_heap().release(ptr(k->other_corners));
        k->other_corners = 0;
    }
}
} // namespace xmn::zge
