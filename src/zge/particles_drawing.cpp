// How emitters come onto the screen: as meshes, as short lines, or as flat pictures that the vertex shader turns to the camera. The fourth
// way, one by one (draw_one_by_one()), is for the other types, which no mission shows.
#include "zge/camera.h"
#include "zge/device.h"
#include "zge/drawable.h"
#include "zge/emitter.h"
#include "zge/material.h"
#include "zge/light.h"
#include "zge/math.h"
#include "zge/original.h"
#include "zge/particle.h"
#include "zge/scene_objects.h"
#include "zge/shader_state.h"
#include "zge/xbox_material.h"
#include "zge/memory.h"
#include "zge/shapes.h"
#include <array>
#include <cmath>
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
constexpr addr kCamera = 0x4bdf408, kSeconds = 0x4aaf4b0; // kSeconds: of this step
constexpr uint32_t kUnlitMesh = 0x1000000, kNotSkinned = 0x40;
constexpr uint32_t kInWorld = 0x400, kTurnsWithCamera = 0x10, kIsLit = 0x40; // EmitterKind::flags; the others: Emitter::flags
Camera* drawing_camera() { return ptr<Camera>(ref<addr>(kCamera)); }

const Matrix& placed(Emitter* e) {
    constexpr addr kResult = 0x4abff00;
    return e->flags & kTurnsWithCamera ? *turn_with_camera(ptr<Matrix>(kResult), 1, drawing_camera(), &e->matrix) : e->matrix;
}
// From the places of the particles into the view.
Matrix into_view(Emitter* e, const EmitterKind* k) {
    Camera* const c = drawing_camera();
    c->derived |= 1u << Camera::InWorld;
    if (k->flags & kInWorld) {
        c->derived |= 1u << Camera::View;
        return c->matrices[Camera::View];
    }
    const Matrix& from = placed(e);
    c->derived |= 1u << Camera::View;
    Matrix m{};
    multiply(&m, from, c->matrices[Camera::View]);
    return m;
}
// The colours over the life of a particle; those of a lit emitter in the light of the place where it stands.
struct Colours {
    port::Temporary<ParticleColours> lit;
    const ParticleColours* now;
    Colours(Emitter* e, const EmitterKind* k) : now(&k->colours) {
        if (!(e->flags & kIsLit)) return;
        constexpr float kWhole = 128;
        const port::Temporary<Vector> light;
        light_at(e, &*light);
        light->x *= kWhole;
        light->y *= kWhole;
        light->z *= kWhole;
        add_light(&*lit, now, &*light, kWhole);
        now = &*lit;
    }
};
struct Age {
    float now, whole, part;
    Age(const EmitterKind* k, const Particle* p) : now(age_of(k, p) * p->life), whole(k->lifetime * p->life), part(now / whole) {}
    bool over() const { return !(1.0f >= part); }
    float shown(const EmitterKind* k, float all) const { // it fades in and out
        if (k->fade_in > now && k->fade_in != 0) return now / k->fade_in * all;
        if (now > k->fade_out) return (1.0f - (now - k->fade_out) / (whole - k->fade_out)) * all;
        return all;
    }
};
const Mesh* mesh_at(const Geometry* g, float away) {     // away: from the camera, negative in front of it
    const auto* const details = ptr<const PointerArray>(g->details);
    if (!details->count) return nullptr;                  // no detail level: the original reads through address 0
    const auto* const d = static_cast<const Detail*>(details->items.get()[0].get());
    for (uint32_t i = d->levels >> 4; i < (d->levels & 0xfu); ++i) if (d->uses[i]->distance - away > 0) return ptr<const Mesh>(d->uses[i]->mesh);
    return nullptr;
}
void turned_by(Matrix* m, const Particle* p) {           // velocity and life are the four numbers of a turn
    const float x = p->velocity[0], y = p->velocity[1], z = p->velocity[2], w = p->life;
    const float x2 = x * 2.0f, y2 = y * 2.0f, z2 = z * 2.0f;
    const float xx = x * x2, xy = x * y2, xz = x * z2, yy = y * y2, yz = y * z2, zz = z * z2, wx = w * x2, wy = w * y2, wz = w * z2;
    const float depth = port::undefined_number();        // the original forgot to set it
    m->row[0] = {(1.0f - (zz + yy)) * p->width, (wz + xy) * p->width, (xz - wy) * p->width, 0};
    m->row[1] = {(xy - wz) * p->height, (1.0f - (zz + xx)) * p->height, (wx + yz) * p->height, 0};
    m->row[2] = {(wy + xz) * depth, (yz - wx) * depth, (1.0f - (yy + xx)) * depth, 0};
    m->row[3] = {p->place[0], p->place[1], p->place[2], 0};
}
} // namespace

// Lights of limited reach fade from the fraction `inner` of their radius to nothing at the radius; the nearest one is laid on last.
Vector* light_at(Emitter* e, Vector* to) {
    constexpr uint32_t kRoom = 4, kGroups = 1;
    *to = {1, 1, 1, 1};
    if (!(e->flags & kIsLit)) return to;
    const float reach = e->place.w;
    const port::Temporary<Box> box;
    box->low = {e->place.x - reach, e->place.y - reach, e->place.z - reach, 0};
    box->high = {e->place.x + reach, e->place.y + reach, e->place.z + reach, 0};
    const port::Temporary<std::array<Ptr<Light>, kRoom>> near;
    for (uint32_t i = lights_near(&*box, near->data(), kRoom, kGroups, nullptr, 0); i--;) {
        const Light* const l = (*near)[i].get();
        if (l->kind != Light::Limited) continue;
        const float inner = std::bit_cast<float>(l->unknown_80[2]);
        const float dx = e->place.x - l->place.x, dy = e->place.y - l->place.y, dz = e->place.z - l->place.z;
        const x87 length = square_root(x87(dz) * dz + x87(dy) * dy + x87(dx) * dx);
        float distance = float(length);
        if (0 >= length) {                               // at the light itself: as far as a direction (1, 1, 1) is long
            const port::Temporary<Vector> ones, direction;
            *ones = {1, 1, 1, 1};
            distance = normalize(&*direction, &*ones);
        }
        float share = 1.0f;
        const float beyond = distance / l->radius - inner;
        if (!(inner >= 1.0f)) {
            share = 1.0f - beyond / (1.0f - inner);
            if (!(share > 0)) continue;
            if (!(1.0f > share)) share = 1.0f;
        }
        to->x = (l->colour[0] - to->x) * share + to->x;
        to->y = (l->colour[1] - to->y) * share + to->y;
        to->z = (l->colour[2] - to->z) * share + to->z;
    }
    return to;
}

Matrix* turn_with_camera(Matrix* to, uint32_t only_heading, Camera* c, const Matrix* from) {
    multiply(to, *from, *matrix(c, only_heading ? Camera::Heading : Camera::TurnBack));
    return to;
}
void add_light(ParticleColours* to, const ParticleColours* from, const Vector* light, float most) {
    const auto up_to = [most](float v) { return most > v ? v : most; };
    to->count = from->count;
    to->steps = from->steps;
    for (uint32_t i = 0; i < from->count; ++i) {
        const Vector& c = from->colours[i];
        to->colours[i] = {up_to(light->x + c.x), up_to(c.y + light->y), up_to(c.z + light->z), c.w};
    }
}
void set_colours(ParticleColours* to, uint32_t count, const uint8_t (*colours)[4], const float* sizes, uint32_t fractions) {
    constexpr float kOfByte = 0.00392156886f, kBetween = 0.142857149f;
    constexpr uint8_t kWhite[1][4] = {{0xff, 0xff, 0xff, 0xff}};
    constexpr float kFull = 1;
    if (!count) count = 1, colours = kWhite, sizes = &kFull;
    to->count = count;
    to->steps = float(count - 1);
    for (uint32_t i = 0; i < count; ++i) {
        Vector& c = to->colours[i];
        c = {float(colours[i][0]), float(colours[i][1]), float(colours[i][2]), float(colours[i][3])};
        if (fractions) c.x *= kOfByte, c.y *= kOfByte, c.z *= kOfByte, c.w *= kOfByte;
        std::memcpy(to->sizes + i, sizes + i, sizeof(float));
    }
    if (!fractions) return;
    // The shaders take eight entries, whatever the file has.
    const port::Temporary<ParticleColours> even;
    even->colours[0] = to->colours[0];
    even->colours[ParticleColours::kMost - 1] = to->colours[count - 1];
    even->sizes[0] = to->sizes[0];
    even->sizes[ParticleColours::kMost - 1] = to->sizes[count - 1];
    for (uint32_t i = 1; i < ParticleColours::kMost - 1; ++i) colour_at(to, &even->colours[i], float(int32_t(i)) * kBetween, &even->sizes[i]);
    std::memcpy(to->colours, even->colours, sizeof to->colours);
    std::memcpy(to->sizes, even->sizes, sizeof to->sizes);
    to->steps = float(ParticleColours::kMost - 1);
    to->count = ParticleColours::kMost;
}
void colour_at(const ParticleColours* c, Vector* colour, float part, float* size) {
    if (c->count == 1) {
        *colour = c->colours[0];
        *size = c->sizes[0];
        return;
    }
    const float at = c->steps * part, whole = float(std::floor(double(at))), way = at - whole, left = 1.0f - way;
    const int32_t i = int32_t(whole);
    const Vector &a = c->colours[i], &b = c->colours[i + 1];
    colour->x = (b.x - a.x) * way + a.x;
    colour->y = (b.y - a.y) * way + a.y;
    colour->z = (b.z - a.z) * way + a.z;
    colour->w = a.w * left + b.w * way;
    *size = c->sizes[i] * left + c->sizes[i + 1] * way;
}
void draw_by_depth(Emitter* e) {                         // those that draw_by_kind() put into the table
    switch (uint32_t(static_cast<const EmitterKind*>(e->settings.get())->type())) {
    case Billboard: case Poly: case FixedBillboard: draw_as_squares(e); break;
    case Spark: draw_as_lines(e); break;
    case OfGeometry: case 5: draw_as_meshes(e); break;   // no name of a file gives 5
    }
}
void draw_by_kind(Emitter* e, DepthTable* from_behind) {
    const auto* const k = static_cast<const EmitterKind*>(e->settings.get());
    const uint32_t type = uint32_t(k->type());
    if (type < 8 && type != 4 && type != 6) put_by_depth(from_behind, e);
    else draw_one_by_one(e);
}

namespace {
// The strip of a particle's picture and the line of a spark, as the drawing functions of shapes.h read them.
struct OnePicture {
    enum Corner : uint32_t { First, Across, Opposite, Down }; // with the texture points (0, 0), (1, 0), (1, 1), (0, 1)
    ShapeCorner corners[4];
    Ptr<ShapeCorner> around[4];                          // of the strip: Down, Opposite, First, Across
    StripShape strip;
    LineShape line;                                      // from First to Across
};
void put_at(ShapeCorner& c, const Vector& v) {           // the w, garbage in the original, goes into unknown_0c, which no drawing reads
    c.x = v.x;
    c.y = v.y;
    c.z = v.z;
}
void paint(OnePicture& s, const uint8_t (&colour)[4]) {
    for (ShapeCorner& c : s.corners) std::memcpy(&c.red, colour, 4);
}
// The axes of a picture that turns in the plane the camera sees, at `centre`.
void turned_axes(Matrix* m, const EmitterKind* k, const Particle* p, const Vector& velocity, const Matrix& view) {
    constexpr float kTurnsPerRadian = 10430.378f;       // of 65536 in a full turn
    constexpr addr kUp = 0x85cf00;                       // of Vector
    Vector &x = m->row[0], &y = m->row[1], &z = m->row[2];
    const int16_t begins = int16_t(_mm_cvttss_si32(_mm_set_ss(p->angle * kTurnsPerRadian)));
    // The original mixes the units here: parts of a turn and radians, then scales the sum once more.
    const int32_t turn = _mm_cvttss_si32(_mm_set_ss((float(int32_t(begins)) + age_of(k, p) * k->settings.angle) * kTurnsPerRadian));
    switch (k->settings.axis) {
    case 1: {                                            // its picture faces along its way
        const Vector *const r = view.row;
        const float vx = velocity.x, vy = velocity.y, vz = velocity.z;
        const float ax = float((x87(vz) * r[2].x + x87(vy) * r[1].x) + x87(vx) * r[0].x);
        const float ay = float((x87(vz) * r[2].y + x87(vy) * r[1].y) + x87(vx) * r[0].y);
        const x87 along = (x87(vz) * r[2].z + x87(vy) * r[1].z) + x87(vx) * r[0].z;
        const float az = float(along);
        const x87 length = square_root((along * az + x87(ay) * ay) + x87(ax) * ax);
        const float stored = float(length);
        const port::Temporary<std::array<Vector, 2>> n; // the direction, and what a length of 0 becomes
        if (0 < length) {
            const float by = 1.0f / stored;
            (*n)[0] = {by * ax, by * ay, by * az, 0};
        } else {
            (*n)[1] = {1, 1, 1, 1};
            normalize(&(*n)[0], &(*n)[1]);
        }
        y = {0 - (*n)[0].x, 0 - (*n)[0].y, 0 - (*n)[0].z, y.w};
        const Vector up = ref<Vector>(kUp);
        x = {y.z * up.y - y.y * up.z, y.x * up.z - y.z * up.x, y.y * up.x - y.x * up.y, 0};
        const x87 across = square_root((x87(x.y) * x.y + x87(x.z) * x.z) + x87(x.x) * x.x);
        const float across_stored = float(across);
        if (0 < across) {
            const float by = 1.0f / across_stored;
            x = {by * x.x, by * x.y, by * x.z, x.w};
        } else {
            (*n)[1] = {1, 1, 1, 1};
            normalize(&x, &(*n)[1]);
        }
        z = {x.y * y.z - x.z * y.y, y.x * x.z - x.x * y.z, x.x * y.y - y.x * x.y, 0};
        break;
    }
    case 3: turn_axes_x(m, m, int16_t(turn)); break;
    case 4: turn_axes_y(m, m, int16_t(turn)); break;
    case 5: turn_axes_z(m, m, int16_t(turn)); break;
    default: break;
    }
}
} // namespace

void draw_one_by_one(Emitter* e) {
    constexpr uint32_t kBlendedLines = 2;
    constexpr float kOfByte = 255.0f;
    Camera* const c = drawing_camera();
    const auto* const k = static_cast<const EmitterKind*>(e->settings.get());
    const float shown = e->shown, seconds = ref<float>(kSeconds);
    c->derived |= 1u << Camera::InWorld;
    const Matrix* const world = &c->matrices[Camera::InWorld];
    Material* const material = static_cast<Material*>(e->material.get());
    const Texture* const texture = material->layers[0].texture.get();
    const float aspect = texture ? float(int32_t(texture->height)) / float(int32_t(texture->width)) : 1.0f;
    const port::Temporary<std::array<Matrix, 2>> matrices;
    Matrix& view = (*matrices)[0];
    Matrix& axes = (*matrices)[1];
    view = into_view(e, k);

    const port::Temporary<OnePicture> shape;
    OnePicture& s = *shape;
    const bool lines = k->type() == ParticleType::Spark;
    if (lines) s.line = {ptr_to(material), {ptr_to(&s.corners[OnePicture::First]), ptr_to(&s.corners[OnePicture::Across])}};
    else {
        constexpr uint32_t kOrder[] = {OnePicture::Down, OnePicture::Opposite, OnePicture::First, OnePicture::Across};
        for (uint32_t i = 0; i < 4; ++i) s.around[i] = ptr_to(&s.corners[kOrder[i]]);
        s.strip = {ptr_to(material), ptr_to(s.around), 4};
        s.corners[OnePicture::Opposite].u = 1, s.corners[OnePicture::Opposite].v = 1;
        s.corners[OnePicture::Down].u = 0, s.corners[OnePicture::Down].v = 1;
    }
    s.corners[OnePicture::Across].u = 1, s.corners[OnePicture::Across].v = 0;
    s.corners[OnePicture::First].u = 0, s.corners[OnePicture::First].v = 0;

    const Colours colours(e, k);
    if (!k->alive) return;
    const port::Temporary<Vector> place, velocity, colour;
    const port::Temporary<float> size;
    for (const Particle* p = ptr<const Particle>(k->oldest); p; p = next(k, p)) {
        place_now(p, k, &*place, &*velocity);
        const Vector seen = transform(view, {place->x, place->y, place->z, 1});
        const Age age(k, p);
        if (age.over()) continue;
        colour_at(colours.now, &*colour, age.part, &*size);
        const float opacity = age.shown(k, shown);
        const uint8_t alpha = uint8_t(whole_towards_zero(x87(opacity) * colour->w));
        uint8_t rgba[4] = {uint8_t(whole_towards_zero(colour->x)), uint8_t(whole_towards_zero(colour->y)), uint8_t(whole_towards_zero(colour->z)), alpha};
        for (const OnePicture::Corner corner : {OnePicture::First, OnePicture::Across}) std::memcpy(&s.corners[corner].red, rgba, 4);
        const auto width = [&] { return ((k->size_to - k->size_from) * age.part + k->size_from) * *size; };
        ShapeCorner &first = s.corners[OnePicture::First], &across = s.corners[OnePicture::Across], &opposite = s.corners[OnePicture::Opposite], &down = s.corners[OnePicture::Down];
        switch (k->type()) {
        case ParticleType::Poly: {                       // a picture that turns
            paint(s, rgba);
            axes = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, seen}};
            if (k->settings.angle != 0) turned_axes(&axes, k, p, *velocity, view);
            const float x = width(), y = x * aspect;
            put_at(first, transform(axes, {0 - x, 0 - y, 0, 1}));
            put_at(across, transform(axes, {x, 0 - y, 0, 1}));
            put_at(opposite, transform(axes, {x, y, 0, 1}));
            put_at(down, transform(axes, {0 - x, y, 0, 1}));
            draw_strips(world, 1, 0, &s.strip);
            break;
        }
        case ParticleType::Spark:                        // a line along its way of one step
            put_at(first, seen);
            put_at(across, {velocity->x * seconds + seen.x, velocity->y * seconds + seen.y, velocity->z * seconds + seen.z, 0});
            draw_lines(world, kBlendedLines, &s.line, 1);
            break;
        case ParticleType::Lying: {                      // a picture that lies in the level, turned by the four numbers in place of its velocity
            rgba[3] = uint8_t((uint32_t(uint8_t(whole_towards_zero(x87(p->size) * kOfByte))) * alpha) >> 8);
            paint(s, rgba);
            const float x = k->settings.direction[0] * p->width * 0.5f, y = k->settings.direction[1] * p->height * 0.5f;
            const float qx = p->velocity[0], qy = p->velocity[1], qz = p->velocity[2], w = p->life;
            const float x2 = qx * 2.0f, y2 = qy * 2.0f, z2 = qz * 2.0f;
            const float xx = x2 * qx, xy = y2 * qx, xz = z2 * qx, yy = y2 * qy, yz = z2 * qy, zz = z2 * qz, wx = x2 * w, wy = y2 * w, wz = z2 * w;
            axes.row[0] = {1.0f - (zz + yy), xy + wz, xz - wy, 0};
            axes.row[1] = {xy - wz, 1.0f - (zz + xx), wx + yz, 0};
            axes.row[2] = {wy + xz, yz - wx, 1.0f - (yy + xx), 0};
            axes.row[3] = {p->place[0], p->place[1], p->place[2], 0};
            put_at(first, transform(axes, {0 - x, 0 - y, 0, 1}));
            put_at(across, transform(axes, {x, 0 - y, 0, 1}));
            put_at(opposite, transform(axes, {x, y, 0, 1}));
            put_at(down, transform(axes, {0 - x, y, 0, 1}));
            draw_strips(nullptr, 1, 0, &s.strip);
            break;
        }
        default: {                                       // a picture that faces the camera
            paint(s, rgba);
            const float x = width(), y = x * aspect;
            const float left = seen.x - x, up = seen.y - y, right = x + seen.x, below = y + seen.y;
            put_at(first, {left, up, seen.z, 0});
            put_at(across, {right, up, seen.z, 0});
            put_at(opposite, {right, below, seen.z, 0});
            put_at(down, {left, below, seen.z, 0});
            draw_strips(world, 1, 0, &s.strip);
            break;
        }
        }
    }
}

void draw_as_meshes(Emitter* e) {
    constexpr uint32_t kTurnedOnce = 5, kEverywhere = 1;
    constexpr float kOfByte = 0.00392156886f;
    const auto* const k = static_cast<const EmitterKind*>(e->settings.get());
    const Colours colours(e, k);
    const port::Temporary<Light> light;                  // that shows the colour of the particle
    std::memset(static_cast<void*>(&*light), 0, sizeof(Light));
    light->kind = kEverywhere;
    light->strength = 1;
    if (!k->alive || !k->oldest) return;
    const Mesh* const mesh = mesh_at(k->geometry.get(), e->place_in_view.z);
    if (!mesh) return;
    const auto* const sets = ptr<const PointerArray>(part_of(mesh, Mesh::Materials));
    const auto* const set = sets && sets->count ? static_cast<const MaterialSet*>(sets->items.get()[0].get()) : nullptr;
    Material* const m = ref<Ptr<Material>>(guest::to_guest(set) + sizeof(MaterialSet)).get();
    Drawable* const d = ptr<Drawable>(mesh->drawable);
    uint32_t key = kUnlitMesh;
    if (m) {
        MaterialKind* const kind = m->kinds ? m->kinds->parts[0].get() : ref<Ptr<MaterialKind>>(ref<addr>(original::kinds::Standard)).get();
        key |= kind->features(m) & 0xffffff;
    }
    use_and_draw(m, 0, key, ((d->form & 0x3f) | kNotSkinned) << 9, 0xff, 0xff, 0xff, 0xff, 0);
    device::set_state(device::ZWrite, 0);
    device::use_vertices(d->vertices->buffer, stride_of(d->form));
    if (d->indices) device::use_indices(d->indices->buffer);
    ShaderState* const state = shader_state();
    const port::Temporary<Vector> velocity;
    for (const Particle* p = ptr<const Particle>(k->oldest); p; p = next(k, p)) {
        const Age age(k, p);
        if (age.over()) continue;
        const port::Temporary<Matrix> at;
        if (k->type() == int32_t(kTurnedOnce)) turned_by(&*at, p);
        else {
            place_now(p, k, &at->row[3], &*velocity);
            axes_now(&*at, &*velocity, k, p);
        }
        if (!(k->flags & kInWorld)) multiply(&*at, *at, placed(e));
        const float shown = age.shown(k, 1.0f);
        Vector c;
        float size;
        colour_at(colours.now, &c, age.part, &size);
        light->colour[0] = c.x * kOfByte;
        light->colour[1] = c.y * kOfByte;
        light->colour[2] = c.z * kOfByte;
        light->colour[3] = float(x87(c.w) * kOfByte * shown);
        const float by = ((k->size_to - k->size_from) * age.part + k->size_from) * size;
        for (uint32_t i = 0; i < 3; ++i) for (float Vector::*const v : {&Vector::x, &Vector::y, &Vector::z, &Vector::w}) at->row[i].*v *= by;
        state->set_world(&*at);
        state->set_ambient(&*light, nullptr, light->colour[3]);
        for (uint32_t i = 0; i < d->group_count; ++i) d->draw(d->groups.get() + i);
    }
}

void draw_as_lines(Emitter* e) {                         // from where a particle is to where it will be in the next picture
    constexpr uint32_t kVertices = 0x8800, kPlaceColourTexture = 0x144, kWorld = 256; // of Direct3D
    const float seconds = ref<float>(kSeconds), all = e->shown;
    const auto* const k = static_cast<const EmitterKind*>(e->settings.get());
    const Matrix to_view = into_view(e, k);
    const Colours colours(e, k);
    shader_state()->set_transform(&drawing_camera()->matrices[Camera::InWorld], kWorld);
    Material* const m = static_cast<Material*>(e->material.get());
    const port::Temporary<Vector> place, velocity;
    struct End { float x, y, z, w; uint32_t colour; float u, v; };
    const port::Temporary<std::array<End, 2>> line;
    for (uint32_t part = 0, parts = m && m->kinds ? m->kinds->count : 1; part < parts; ++part) {
        use_and_draw(m, part, 0, kVertices, 0xff, 0xff, 0xff, 0xff, 0);
        device::set_state(device::ZWrite, 0);
        device::set_state(device::CullMode, 1);
        if (!k->alive || !k->oldest) continue;
        for (const Particle* p = ptr<const Particle>(k->oldest); p; p = next(k, p)) {
            place_now(p, k, &*place, &*velocity);
            *place = transform(to_view, *place);
            const Age age(k, p);
            if (age.over()) continue;
            Vector c;
            float size;
            colour_at(colours.now, &c, age.part, &size);
            const float shown = age.shown(k, all);
            c.w = float(x87(shown) * c.w);
            const auto byte = [](x87 v) { return uint32_t(uint8_t(int32_t(float(v)))); };
            const uint32_t colour = byte(x87(shown) * c.w) << 24 | byte(c.x) << 16 | byte(c.y) << 8 | byte(c.z);
            const Vector &at = *place, &v = *velocity;
            *line = {{{at.x, at.y, at.z, 1, colour, 0, 0}, {v.x * seconds + at.x, v.y * seconds + at.y, v.z * seconds + at.z, 1, colour, 1, 0}}};
            device::set_vertex_format(kPlaceColourTexture);
            device::draw(device::Lines, 1, line->data(), sizeof(End));
        }
    }
}

namespace {
const uint16_t* indices_of_squares(uint32_t squares) {   // two triangles each; made anew when there are more than ever before
    constexpr addr kIndices = 0x4aaf51c, kRoom = 0x4ab6b70;
    uint32_t& room = ref<uint32_t>(kRoom);
    addr& all = ref<addr>(kIndices);
    if (squares * 6 > room) {
        room = squares * 6;
        if (all) c_free(ptr(all));
        all = guest::to_guest(c_malloc(room * 2));
        auto* to = ptr<uint16_t>(all);
        for (uint32_t i = 0; i < squares; ++i) for (const uint32_t corner : {0, 1, 2, 0, 2, 3}) *to++ = uint16_t(i * 4 + corner);
    }
    return ptr<const uint16_t>(all);
}
} // namespace
void draw_as_squares(Emitter* e) {
    enum Setting : uint32_t { ComesToRest = 0x200, TurnsBack = 0x400, TurnsFromStart = 0x800 }; // EmitterSettings::flags
    enum Axis : uint32_t { FromDirection = 1, AxisX = 3, AxisY = 4, AxisZ = 5 };
    constexpr addr kShaders = 0x8a6f48, kDrawsAlways = 0x4aaf6e0, kLargerPictures = 0x8e02d4, kDeclarations = 0x4aa07f8, kSquaresDrawn = 0x4aaf518;
    constexpr addr kAdded = 0x85d214, kMerged = 0x85d218, kSubtracted = 0x85d21c;
    constexpr float kNever = 1e8f, kNeverStops = 1e7f;
    const auto* const k = static_cast<const EmitterKind*>(e->settings.get());
    if (!k->elements) return;
    const auto* const m = static_cast<const Material*>(k->material.get());
    float shown = e->shown;
    if (m) shown = ref<float>(m->blend == 2 ? kAdded : m->blend == 3 ? kSubtracted : kMerged) * shown;
    Camera* const camera = drawing_camera();
    const Matrix to_view = into_view(e, k);
    if (ref<uint32_t>(kShaders) != 2 || (!k->corners && !ref<uint32_t>(kDrawsAlways))) return;
    const port::Temporary<Matrix> world;
    multiply(&*world, to_view, camera->matrices[Camera::InWorld]);
    for (Vector& v : world->row) v.w = 0;
    world->row[3].w = 1;
    ShaderState* const state = shader_state();
    state->set_world(&*world);

    const EmitterSettings& s = k->settings;
    const float turn = s.angle, slows = s.slows;         // turn: in a second
    float turn_slows = s.turn_slows * (turn > 0 ? 1.0f : -1.0f);
    if (s.flags & TurnsFromStart) turn_slows = turn_slows - k->per_life * turn;
    const float turns_until = s.flags & TurnsBack && 0 > turn_slows * turn ? 0 - turn / turn_slows : kNever;
    const float moves_until = s.flags & ComesToRest && 0 > slows ? 0 - s.speed / slows : kNeverStops;
    float high = 1;                                      // height of a picture for its width
    const Emitter* const from = k->emitter.get();
    if (from) if (const Texture* const t = static_cast<const Material*>(from->material.get())->layers[0].texture.get()) {
        high = float(t->height) / float(t->width);
        if (m->picture_change) {                         // several pictures side by side
            const int32_t rows = m->pictures / m->columns + (m->pictures % m->columns ? 1 : 0);
            high = float(x87(float(m->columns) * high) / uint32_t(rows));
        }
    }
    const port::Temporary<Vector> sizes;
    sizes->x = (k->size_to - k->size_from) / k->lifetime;
    sizes->y = sizes->x * high;
    sizes->z = k->size_from;
    sizes->w = k->size_from * high;
    if (ref<uint8_t>(kLargerPictures) && from && (from->name == 0x12a38f5 || from->name == 0x18d28b5)) shown = 1.2f;
    state->set_waves(ptr<const Vector>(guest::to_guest(k->force)), turn, k->force[3] > 0 ? k->per_life : 0, slows, moves_until, int32_t(k->colours.count), k->colours.steps * k->per_life,
                     k->colours.colours, k->colours.sizes, &*sizes, shown, turn_slows * 0.5f, turns_until, m->unknown_6c, m->unknown_70);
    state->matrix(ShaderState::WorldView);

    uint32_t form = 12;                                  // the pictures look to the camera
    if (const int32_t type = k->type(); type != 0 && type != 7) form = s.axis == AxisX || s.axis == FromDirection ? 13 : s.axis == AxisY ? 14 : s.axis == AxisZ ? 15 : 12;
    use_and_draw(static_cast<Material*>(e->material.get()), 0, 0, (form | kNotSkinned) << 9, 0xff, 0xff, 0xff, 0xff, 0);
    device::set_state(device::CullMode, 1);
    device::viewport();                                  // the original asks for it and does nothing with it
    const uint32_t squares = k->corner_count / 4;
    if (!squares) return;
    const uint16_t* const indices = indices_of_squares(squares);
    ++ref<uint32_t>(kSquaresDrawn);
    device::set_vertex_declaration(ref<addr>(kDeclarations + form * 4));
    device::draw_indexed_from(device::Triangles, k->corner_count, squares * 2, indices, ptr(k->corners), stride_of(form));
}
} // namespace xmn::zge
