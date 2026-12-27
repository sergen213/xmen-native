// What particles do: how they begin, where they are, what they bounce from, and when an emitter is drawn. A particle does not move by
// itself: it keeps where and when it began, and its place follows from its age.
#include "zge/emitter.h"
#include "zge/bodies.h"
#include "zge/level.h"
#include "zge/math.h"
#include "zge/original.h"
#include "zge/random.h"
#include <cmath>
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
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
struct Birth { Vector place, velocity; Quaternion turn; float width, height; uint32_t unknown_38[2]; uint8_t size, unknown_41[3]; Ptr<Emitter> emitter; int16_t angle; uint16_t unknown_4a[3]; };
static_assert(sizeof(Birth) == 0x50 && offsetof(Birth, emitter) == 0x44 && offsetof(Birth, angle) == 0x48);
struct Ball { float place[3], radius; };
namespace {
constexpr addr kFrame = 0x49cf0a4, kSpeed = 0x49cf058, kSeconds = 0x4aaf4b0, kNoHaze = 0x8e03f8, kNowhere = 0x4aaf480, kLargestShift = 0x85cf3c, kView = 0x4bdf408, kLook = 0x4bdf168, kLookIndex = 0x4bdf404;
constexpr float kDay = 4096, kStep = 1 / 60.0f, kNearlyStep = 1 / 61.0f, kSmall = 0.01f; // kDay: the time of a kind starts again
constexpr uint32_t kKillAll = 0x2000;                    // EmitterKind::flags

float& number(EmitterKind* k, uint32_t at) { return ref<float>(guest::to_guest(k) + at); }
float number(const EmitterKind* k, uint32_t at) { return ref<float>(guest::to_guest(k) + at); }
Particle* oldest(const EmitterKind* k) { return k->alive ? ptr<Particle>(k->oldest) : nullptr; }
addr behind(const EmitterKind* k, addr p) { return p + k->particle_bytes == k->room_end ? k->first : p + k->particle_bytes; }
Particle* next(const EmitterKind* k, const Particle* p) {
    const addr n = behind(k, guest::to_guest(p));
    return n == k->next ? nullptr : ptr<Particle>(n);
}
float age_of(const EmitterKind* k, const Particle* p) {
    float age = number(k, 0x30) - p->born;
    if (0 > age) age = age + kDay;
    return age;
}
Vector* place_of(Emitter* e) { return &e->matrix.row[3]; }
// Everything four wide, as the original has it.
Vector carried(const Matrix& m, const Vector& v) {
    const auto one = [&](float Vector::*c) { return (v.x * (m.row[0].*c) + v.y * (m.row[1].*c)) + (v.z * (m.row[2].*c) + m.row[3].*c); };
    return {one(&Vector::x), one(&Vector::y), one(&Vector::z), one(&Vector::w)};
}
Vector turned(const Matrix& m, const Vector& v) {
    const auto one = [&](float Vector::*c) { return (v.z * (m.row[2].*c) + v.y * (m.row[1].*c)) + v.x * (m.row[0].*c); };
    return {one(&Vector::x), one(&Vector::y), one(&Vector::z), 0};
}
void set3(Vector* to, float x, float y, float z) { to->x = x; to->y = y; to->z = z; }
void* born(EmitterKind* k, float time, uint32_t depth) { return Callback<void*(EmitterKind*, uint32_t, float)>{k->start}.at_depth(depth, k, k->unknown_190, time); }
// The same particle once more. No mission has a kind that needs it, so it is not rewritten.
void begin_again(EmitterKind* k, Particle* p) { port::OriginalAt<void(EmitterKind*, Particle*), port::At::None, port::At::Ebx, port::At::Eax>{0x445110}(k, p); }
void ended(EmitterKind* k, Particle* p, uint32_t depth) { Callback<void(EmitterKind*, Particle*)>{k->end_particle}.at_depth(depth, k, p); }
} // namespace

// ---- the ring of particles ---------------------------------------------------------------------------------------------------------------
Particle* new_particle(EmitterKind* k) {
    if (k->alive == k->particle_count) return nullptr;
    const addr p = k->next;
    k->next = behind(k, p);
    ++k->alive;
    return ptr<Particle>(p);
}
void end_particle(EmitterKind* k, Particle*) {           // always the oldest one
    k->oldest = behind(k, k->oldest);
    --k->alive;
    --k->unknown_28;
}
void end_emitter_particle(EmitterKind* k, Particle* p) {
    if (Emitter* const e = p->emitter.get(); e->users) release_emitter(e);
    end_particle(k, p);
}
void make_room(EmitterKind* k) {
    if (!k->particles) {
        const addr room = guest::to_guest(take_particles(k->room));
        k->particles = k->first = k->next = k->oldest = room;
        k->particle_count = k->room / uint32_t(sizeof(Particle));
        k->room_end = room + k->particle_count * uint32_t(sizeof(Particle));
        k->particle_bytes = sizeof(Particle);
        k->alive = 0;
    }
    k->flags &= ~uint32_t(EmitterKind::MemoryIsOld);
}

// ---- birth -------------------------------------------------------------------------------------------------------------------------------
void set_start(EmitterKind* k, addr f) { k->start = f; }
void set_start_context(EmitterKind* k, uint32_t v) { k->unknown_190 = v; }
uint32_t start_context(const EmitterKind* k) { return k->unknown_190; }
void random_angle(const EmitterKind* k, int16_t* to) {
    if (number(k, 0x288) == 0) { *to = 0; return; }
    *to = int16_t(k->settings.unknown_dc);
    *to = int16_t(*to + int32_t(random_part() * k->settings.unknown_e0 * 65536.0f));
}
void random_start(const EmitterKind* k, Vector* to) {    // within the shape of the kind
    const float x = number(k, 0x214), y = number(k, 0x218), z = number(k, 0x21c);
    switch (k->settings.start_kind) {
    case 0: {                                            // a ball
        random_vector(to);
        const float square = (to->x * to->x + to->y * to->y) + to->z * to->z;
        const float r = 1.0f > square ? x : x / square;
        set3(to, to->x * r, r * to->y, to->z * r);
        break;
    }
    case 1:                                              // a box
        to->x = (random_part() - 0.5f) * x;
        to->y = (random_part() - 0.5f) * y;
        to->z = (random_part() - 0.5f) * z;
        break;
    case 2: {                                            // the surface of a ball
        const float r = x == 0 ? 0.001f : x;
        random_vector(to);
        const x87 part = r / square_root(x87(to->x) * to->x + x87(to->y) * to->y + x87(to->z) * to->z);
        set3(to, float(part * to->x), float(part * to->y), float(part * to->z));
        break;
    }
    case 3: {                                            // the corners of a box
        const uint32_t bits = next_random();
        if (x == 0 && y == 0 && z == 0) set3(to, 0, 0.001f, 0);
        else set3(to, x * 0.5f, y * 0.5f, z * 0.5f);
        if (bits & 1) to->x = 0 - to->x;
        if (bits & 2) to->y = 0 - to->y;
        if (bits & 4) to->z = 0 - to->z;
        break;
    }
    default: *to = {0, 0, 0, 0};
    }
}
namespace {
uint16_t about(int16_t middle, int16_t spread) {         // an angle
    uint16_t angle = uint16_t(middle + spread);
    if (spread) angle = uint16_t(angle - int16_t(next_random() % 0xffff) % (spread * 2));
    return angle;
}
struct Direction { float cosine, sine; };
Direction direction(uint16_t angle) {
    const float a = float(x87(int16_t(angle)) * 9.5873799e-05f);
    return {float(cosine(a)), float(sine(a))};
}
} // namespace
void first_velocity(const EmitterKind* k, Vector* v) {   // v: where it begins, for the kinds that fly away from the middle
    const float speed = ((random_part() * 2.0f - 1.0f) * number(k, 0x244) - 1.0f) * k->settings.speed;
    const auto length = [](const Vector& a) { return float(square_root(x87(a.z) * a.z + x87(a.y) * a.y + x87(a.x) * a.x)); };
    if (k->settings.start_kind == 2) {
        const float long_ = length(*v);
        if (0 >= long_) normalize(v, v);
        else {
            const float part = 1.0f / long_;
            set3(v, v->x * part, part * v->y, v->z * part);
        }
        const float back = 0 - speed;
        set3(v, v->x * back, back * v->y, v->z * back);
        return;
    }
    if (k->settings.start_kind == 3) {                   // away from the sides that it touches; the speed is not used
        const auto side = [&](float at, uint32_t size) {
            const float half = float(x87(number(k, size)) * 0.5f);
            return x87(half) - 1e-5f > absolute(x87(at)) ? 0 : at;
        };
        const Vector away{side(v->x, 0x214), side(v->y, 0x218), side(v->z, 0x21c), 0};
        const float long_ = length(away);
        if (0 >= long_) normalize(v, &away);
        else {
            const float part = 1.0f / long_;
            set3(v, part * away.x, part * away.y, part * away.z);
        }
    } else set3(v, 0, speed, 0);
    const auto angle = [k](uint32_t at) { return ref<int16_t>(guest::to_guest(k) + at); };
    if (const uint16_t a = about(angle(0x22c), angle(0x22e))) {
        const auto [c, s] = direction(a);
        const float x = v->x, y = v->y;
        v->x = c * x - s * y;
        v->y = c * y + s * x;
    }
    if (const uint16_t a = about(angle(0x230), angle(0x232))) {
        const auto [c, s] = direction(a);
        const float x = v->x, z = v->z;
        v->x = c * x + s * z;
        v->z = (0 - s * x) + c * z;
    }
}
// time: how much of the frame has gone by, so that a moving emitter leaves no gaps.
void begin(EmitterKind* k, Birth* b, float time) {
    random_start(k, &b->place);
    set3(&b->velocity, b->place.x, b->place.y, b->place.z);
    first_velocity(k, &b->velocity);
    Emitter* const e = k->emitter.get();
    if (!(k->flags & EmitterKind::Fresh) || !e) return;
    b->place = carried(e->matrix, b->place);
    const Vector v = turned(e->matrix, b->velocity);
    set3(&b->velocity, v.x, v.y, v.z);
    const Vector &now = *place_of(e), &before = e->unknown_60;
    const float inherits = k->settings.unknown_fc;
    if (inherits > kSmall) {
        const float x = float(x87(now.x) - before.x), y = float(x87(now.y) - before.y);
        const x87 long_z = x87(now.z) - before.z;
        const float z = float(long_z), way = float(square_root(long_z * z + x87(y) * y + x87(x) * x)), seconds = ref<float>(kSeconds);
        float add[3] = {0, 0, 0};
        if (seconds > kSmall && way > kSmall) {
            const float speed = inherits / seconds * way, part = 1.0f / way;
            add[0] = part * x * speed;
            add[1] = y * part * speed;
            add[2] = z * part * speed;
            time = (1.0f - inherits) * time;
        }
        set3(&b->velocity, b->velocity.x + add[0], b->velocity.y + add[1], b->velocity.z + add[2]);
    }
    if (time > kSmall) set3(&b->place, b->place.x + (before.x - now.x) * time, (before.y - now.y) * time + b->place.y, b->place.z + (before.z - now.z) * time);
}
Particle* add_particle(EmitterKind* k, const Birth* b) {
    const float life = number(k, 0x38), own = life - random_part() * k->settings.life_varies;
    const float part = life / own;
    if (k->unknown_28 >= k->element_words) return nullptr;
    Particle* const p = new_particle(k);
    if (!p) return nullptr;
    std::memcpy(p->place, &b->place, sizeof p->place);
    p->born = number(k, 0x30);
    p->life = part;
    switch (k->type()) {
    case 1: case 3: case 8:
        std::memcpy(p->velocity, &b->velocity, sizeof p->velocity);
        p->angle = float(b->angle) * 9.5873799e-05f;
        break;
    case 0: case 2: case 7: std::memcpy(p->velocity, &b->velocity, sizeof p->velocity); break;
    case 4:
        std::memcpy(p->velocity, &b->turn, sizeof b->turn);
        p->width = b->width / number(k, 0x2a0);
        p->height = b->height / number(k, 0x2a4);
        p->size = float(b->size) * (1 / 255.0f);
        break;
    case 5:
        std::memcpy(p->velocity, &b->turn, sizeof b->turn);
        p->width = b->width;
        p->height = b->height;
        break;
    case 6:
        std::memcpy(p->velocity, &b->velocity, sizeof p->velocity);
        p->emitter = b->emitter;
        break;
    }
    ++k->unknown_28;
    return p;
}
Particle* start_plain(EmitterKind* k, uint32_t, float time) {
    const AlignedTemporary<Birth> b;
    begin(k, &*b, time);
    return add_particle(k, &*b);
}
Particle* start_turned(EmitterKind* k, uint32_t, float time) {
    const AlignedTemporary<Birth> b;
    begin(k, &*b, time);
    random_angle(k, &b->angle);
    return add_particle(k, &*b);
}
Particle* start_geometry(EmitterKind* k, uint32_t context, float time) { return start_turned(k, context, time); }
Particle* start_emitter(EmitterKind* k, uint32_t, float time) {
    if (k->alive == k->particle_count) return nullptr;
    Emitter* const e = copy_emitter(k->what.get(), k->flags >> 10 & 1);
    if (!e) return nullptr;
    e->flags |= 1;
    const AlignedTemporary<Birth> b;
    begin(k, &*b, time);
    b->emitter = ptr_to(e);
    Particle* const p = add_particle(k, &*b);
    if (!p) release_emitter(e);
    return p;
}
Particle* start_in_a_row(EmitterKind* k, uint32_t, float) { // each one is a little older and lower than the one before
    const AlignedTemporary<Birth> b;
    const float part = float(int32_t(k->unknown_28)) / float(int32_t(k->element_words));
    b->place = {0, 0 - number(k, 0x214) * part, 0, 0};
    b->velocity = {0, 0, 0, 0};
    if (const Emitter* const e = k->emitter.get(); e && k->flags & EmitterKind::Fresh) {
        b->place = carried(e->matrix, b->place);
        const Vector v = turned(e->matrix, b->velocity);
        set3(&b->velocity, v.x, v.y, v.z);
    }
    Particle* const p = add_particle(k, &*b);
    if (p) p->born = number(k, 0x30) - number(k, 0x38) * part;
    return p;
}
int32_t start_some(EmitterKind* k, uint32_t wanted) {    // how many more it should have been, -1: all began
    make_room(k);
    uint32_t left = k->element_words - k->unknown_28;
    if (left > wanted) left = wanted;
    while (left) {
        --left;
        if (!born(k, 0, 24)) return int32_t(left);
    }
    return -1;
}

// ---- where a particle is -----------------------------------------------------------------------------------------------------------------
Vector* place_now(const Particle* p, const EmitterKind* k, Vector* to, Vector* velocity) {
    const float pull = number(k, 0x248);                 // along its own way
    float age = age_of(k, p);
    if (k->settings.flags >> 9 & 1 && 0 > pull) {        // it comes to rest and does not turn back
        const float rest = 0 - k->settings.speed / pull;
        if (!(rest > age)) age = rest;
    }
    const float *const v = p->velocity, *const force = k->force;
    float a[3] = {force[0], force[1], force[2]};
    if (pull != 0) {
        const float speed = float(square_root(x87(v[2]) * v[2] + x87(v[1]) * v[1] + x87(v[0]) * v[0]));
        Vector way;
        if (0 >= speed) {
            const Vector from{v[0], v[1], v[2], 0};
            normalize(&way, &from);
        } else {
            const float part = 1.0f / speed;
            way = {part * v[0], v[1] * part, v[2] * part, 0};
        }
        a[0] = way.x * pull + a[0];
        a[1] = way.y * pull + a[1];
        a[2] = way.z * pull + a[2];
    }
    if (force[3] > 0) {
        const float drag = number(k, 0x44);
        for (int i = 0; i < 3; ++i) a[i] = a[i] - v[i] * drag;
    }
    const float half = age * age * 0.5f;
    set3(to, p->place[0] + (a[0] * half + v[0] * age), p->place[1] + (a[1] * half + v[1] * age), (a[2] * half + v[2] * age) + p->place[2]);
    if (velocity) set3(velocity, force[0] * age + v[0], force[1] * age + v[1], force[2] * age + v[2]); // without pull and drag, as in the original
    return to;
}
void axes_now(Matrix* to, const Vector* velocity, const EmitterKind* k, const Particle* p) {
    Vector &x = to->row[0], &y = to->row[1], &z = to->row[2];
    x = {1.0f, 0, 0, 0};
    y = {0, 1.0f, 0, 0};
    z = {0, 0, 1.0f, 0};
    const uint32_t axis = k->settings.axis;
    if (axis == 1) {                                     // along its way
        if (!k->emitter) return;
        if (k->named_force) {
            const Vector* const way = port::Original<const Vector*(addr, float)>{"xmen", 0x439390, port::Convention::Cdecl}(k->named_force, float(x87(age_of(k, p)) / number(k, 0x38)));
            set3(&z, way->x, way->y, way->z);
        } else {
            const Vector& nowhere = ref<Vector>(kNowhere);
            const auto near = [](float a, float b) { return 1e-5f > absolute(x87(a - b)); };
            if (near(nowhere.x, velocity->x) && near(nowhere.y, velocity->y) && near(nowhere.z, velocity->z)) return;
            const float speed = float(square_root(x87(velocity->x) * velocity->x + (x87(velocity->y) * velocity->y + x87(velocity->z) * velocity->z)));
            if (0 >= speed) normalize(&z, velocity);
            else {
                const float part = 1.0f / speed;
                set3(&z, part * velocity->x, part * velocity->y, velocity->z * part);
            }
        }
        if (0.99f > absolute(x87(z.y))) set3(&x, z.z, 0, 0 - z.x);
        else set3(&x, z.y, 0 - z.x, 0);
        y = {x.z * z.y - x.y * z.z, x.x * z.z - x.z * z.x, x.y * z.x - z.y * x.x, 0};
        normalize(&y, &y);
        x = {z.y * y.z - z.z * y.y, z.z * y.x - z.x * y.z, z.x * y.y - z.y * y.x, 0};
        return;
    }
    const float spin = number(k, 0x288);
    if (spin == 0) return;
    float gain = number(k, 0x290) * (spin > 0 ? 1.0f : -1.0f);
    if (k->settings.flags >> 11 & 1) gain = gain - number(k, 0x44) * spin;
    float age = age_of(k, p);
    if (k->settings.flags >> 10 & 1 && 0 > gain * spin) { // it stops and does not turn back
        const float rest = 0 - spin / gain;
        if (!(rest > age)) age = rest;
    }
    float angle = age * spin;
    if (gain != 0) angle = age * age * gain * 0.5f + angle;
    const int32_t turned_by = int32_t(angle * 65536.0f) - uint16_t(int32_t(p->angle * -10430.378f));
    if (axis == 3) turn_axes_x(to, to, int16_t(turned_by));
    else if (axis == 4) turn_axes_y(to, to, int16_t(turned_by));
    else if (axis == 5) turn_axes_z(to, to, int16_t(turned_by));
}

// ---- what they bounce from ---------------------------------------------------------------------------------------------------------------
namespace {
bool can_bounce(const EmitterKind* k) { return !(k->force[3] > 0) && k->flags & EmitterKind::Fresh; }
// It gets the beginning that brings it to this place with this velocity at its present age.
void change_course(const EmitterKind* k, Particle* p, float age, const Vector& place, const float (&v)[3]) {
    const float half = age * age * 0.5f;
    const float at[3] = {place.x, place.y, place.z};
    float began[3];
    for (int i = 0; i < 3; ++i) {
        p->velocity[i] = v[i] - k->force[i] * age;
        began[i] = (at[i] - (k->force[i] * half + p->velocity[i] * age)) + v[i] * kStep;
    }
    std::memcpy(p->place, began, sizeof began);
}
} // namespace
void bounce_from_planes(EmitterKind* k, void*) {
    if (!k->plane_count || !can_bounce(k)) return;
    for (Particle* p = oldest(k); p; p = next(k, p)) {
        for (uint32_t i = 0; i < k->plane_count; ++i) {
            const Vector &plane = k->planes[i].plane, &keeps = k->planes[i].numbers;
            Vector place, v;
            place_now(p, k, &place, &v);
            if (!(0 > ((plane.y * place.y + plane.x * place.x) + plane.z * place.z) + plane.w)) continue;
            const float twice = ((plane.y * v.y + plane.x * v.x) + plane.z * v.z) * 2.0f;
            change_course(k, p, age_of(k, p), place, {keeps.x * (v.x - plane.x * twice), keeps.y * (v.y - plane.y * twice), keeps.z * (v.z - plane.z * twice)});
        }
    }
}
void bounce_from_ball(EmitterKind* k, const Ball* ball, const float* keeps) { // from the inside
    if (!can_bounce(k)) return;
    for (Particle* p = oldest(k); p; p = next(k, p)) {
        Vector place, v;
        place_now(p, k, &place, &v);
        Vector in{float(x87(ball->place[0]) - place.x), float(x87(ball->place[1]) - place.y), 0, 0};
        const x87 long_z = x87(ball->place[2]) - place.z;
        in.z = float(long_z);
        float away = float(square_root(long_z * in.z + x87(in.y) * in.y + x87(in.x) * in.x));
        if (0 >= away) away = normalize(&in, &in);
        else {
            const float part = 1.0f / away;
            in = {part * in.x, in.y * part, in.z * part, 0};
        }
        if (!(away > ball->radius)) continue;
        const float twice = ((v.z * in.z + v.y * in.y) + v.x * in.x) * 2.0f;
        change_course(k, p, age_of(k, p), place, {keeps[0] * (v.x - twice * in.x), keeps[1] * (v.y - twice * in.y), keeps[2] * (v.z - in.z * twice)});
    }
}
void bounce_within_ball(EmitterKind* k, void*) {
    const AlignedTemporary<Ball> ball;
    const float* const at = k->emitter ? &place_of(k->emitter.get())->x : ptr<const float>(kNowhere);
    std::memcpy(ball->place, at, sizeof ball->place);
    ball->radius = number(k, 0x214) + 0.5f;
    bounce_from_ball(k, &*ball, &number(k, 0x220));
}
void bounce_within_box(EmitterKind* k, void*) {          // that is, within the ball around it
    const AlignedTemporary<Ball> ball;
    float half[3];
    for (uint32_t i = 0; i < 3; ++i) {
        const float middle = ref<float>(kNowhere + i * 4), size = number(k, 0x214 + i * 4) * 0.5f, low = middle - size, high = middle + size;
        ball->place[i] = (high - low) * 0.5f + low;
        half[i] = high - ball->place[i];
    }
    ball->radius = float(square_root(x87(half[2]) * half[2] + x87(half[1]) * half[1] + x87(half[0]) * half[0]));
    bounce_from_ball(k, &*ball, &number(k, 0x220));
}
void follow_path(EmitterKind* k, void* path) {
    for (Particle* p = oldest(k); p; p = next(k, p)) {
        const Vector* const at = port::Original<const Vector*(void*, float)>{"xmen", 0x4391c0, port::Convention::Cdecl}(path, float(x87(age_of(k, p)) / number(k, 0x38)));
        std::memcpy(p->place, at, sizeof p->place);
    }
}

// ---- every frame -------------------------------------------------------------------------------------------------------------------------
void step_kind(EmitterKind* k) {
    constexpr uint32_t kBirth = 32, kEnd = 28;
    const float seconds = number(k, 0x188) * ref<float>(kSpeed) * ref<float>(kSeconds);
    float& now = number(k, 0x30);
    now = now + seconds;
    if (now > kDay) now = now - kDay;
    const char* const text = reinterpret_cast<const char*>(k->settings.unknown_1c);
    const bool haze = std::strcmp(text, "ZPE_Haze") == 0 || std::strcmp(text, "ZPE_Haze01") == 0;
    if (k->flags & kKillAll || (ref<uint8_t>(kNoHaze) && haze)) {
        while (Particle* const p = oldest(k)) ended(k, p, kEnd);
        k->flags &= ~kKillAll;
    } else {
        for (Particle* p; (p = oldest(k)) && age_of(k, p) + kNearlyStep >= number(k, 0x38);) k->flags & EmitterKind::BeginsAgain ? begin_again(k, p) : ended(k, p, kEnd);
    }
    const auto begin_new_ones = [&] {
        const uint32_t type = uint32_t(k->type());
        if (type == 4 || type == 5 || type == 7 || type == 8) { // all at once
            for (uint32_t left = k->element_words - k->unknown_28; left && born(k, 0, kBirth); --left) {}
            if (k->flags & EmitterKind::unknown_100) k->flags &= ~uint32_t(EmitterKind::Visible);
            return;
        }
        float& rest = number(k, 0x180);                  // of a particle
        if (k->flags & EmitterKind::unknown_100) {       // as if it had been running for long
            k->flags &= ~uint32_t(EmitterKind::unknown_100);
            while (k->unknown_28 < k->element_words) {
                const float due = k->settings.births * kStep + rest;
                const int32_t count = int32_t(due);
                rest = due - float(count);
                for (int32_t left = count; left && born(k, 0, kBirth); --left) {}
                now = now + kStep;
            }
            return;
        }
        const float pause = number(k, 0x238);
        float due = k->settings.births * seconds;
        if (pause > 0) {
            rest = rest - seconds;
            if (0 > rest) {
                number(k, 0x184) = 1.0f - random_part() * pause;
                rest = pause;
            }
            due = number(k, 0x184) * due;
        }
        const float all = rest + due;
        const int32_t count = int32_t(all);
        rest = all - float(count);
        const float part = 1.0f / float(count ? count : 1);
        float time = 0;
        for (int32_t left = count; left && born(k, time, kBirth); --left) time = part + time;
    };
    if (!(k->flags & EmitterKind::EndsWhenEmpty) && k->flags & EmitterKind::Visible && material_moves(k) && (k->last_frame == ref<uint32_t>(kFrame) || k->flags & EmitterKind::unknown_8000)) {
        begin_new_ones();
        if (Emitter* const e = k->emitter.get()) {
            std::memcpy(&e->unknown_60, place_of(e), 12);
            e->flags &= uint8_t(~2u);
        }
    }
    run_calls(k, 0);
}
namespace { void measure(EmitterKind* k) { port::OriginalAt<void(EmitterKind*), port::At::None, port::At::Eax>{0x4a9dc0}(k); } }
void update_kind(EmitterKind* k) {
    step_kind(k);
    measure(k);
}
void update_emitter_kind(EmitterKind* k) {               // its particles are emitters
    if (!uint8_t(k->flags)) return;
    step_kind(k);
    measure(k);
    const Matrix* const parent = k->emitter && !(k->flags & EmitterKind::Fresh) ? &k->emitter->matrix : nullptr;
    for (const Particle* p = oldest(k); p; p = next(k, p)) {
        Emitter* const e = p->emitter.get();
        Matrix m{};
        Vector velocity;
        place_now(p, k, &m.row[3], &velocity);
        axes_now(&m, &velocity, k, p);
        if (parent) {
            const Vector* const a = parent->row;
            for (int i = 0; i < 3; ++i) {
                const Vector r = m.row[i];
                const auto one = [&](float Vector::*c) { return (r.x * (a[0].*c) + r.y * (a[1].*c)) + r.z * (a[2].*c); };
                set3(&m.row[i], one(&Vector::x), one(&Vector::y), one(&Vector::z));
            }
            const Vector r = m.row[3];
            const auto one = [&](float Vector::*c) { return ((a[3].*c + r.x * (a[0].*c)) + r.y * (a[1].*c)) + r.z * (a[2].*c); };
            set3(&m.row[3], one(&Vector::x), one(&Vector::y), one(&Vector::z));
        }
        move_emitter(e, &m);
        port::garbage(&e->matrix.row[3].w, 4);           // at esp + 0x7c, which 0x4449b0 never sets
        ref<uint32_t>(guest::to_guest(e) + 0xb8) = 0xffffffff;
    }
}
void set_largest_shift(float v) { ref<float>(kLargestShift) = v; }
int draw_emitter(Emitter* e) {
    const addr at = guest::to_guest(e), view = ref<addr>(kView);
    const auto f = [at](uint32_t offset) -> float& { return ref<float>(at + offset); };
    if (!(e->flags & 1)) return 0;                       // not shown
    if (!(e->flags & 0x20)) {
        if (!e->zone) e->zone = ptr_to(zone_at(&e->unknown_80));
        if (const addr zone = e->zone.value; zone && ref<uint32_t>(view + 0x18)) {
            const uint32_t i = ref<uint32_t>(kLookIndex);
            if (ref<uint32_t>(zone + i * 4 + 4) == ref<uint32_t>(kLook + i * 4) || ref<uint8_t>(zone + 0xc) & 0x10) return 0;
        }
        if (port::Original<uint32_t(addr, const Vector*)>{"xmen", 0x45c850, port::Convention::Cdecl}(view, &e->unknown_80) & 1) return 0;
        ref<uint32_t>(view + 0x180) |= 1;
        e->unknown_70 = carried(ref<Matrix>(view + 0x80), e->unknown_80);
        const auto* const k = static_cast<const EmitterKind*>(e->settings.get());
        const float shift = f(8) + f(0x8c), most = ref<float>(kLargestShift), z = f(0x78) - (shift > most ? most : shift);
        if (z > 0) return 0;
        f(0x98) = 1.0f;                                  // how much of it one sees
        const float fades = number(k, 0x30c), edge = 0 - fades;
        if (z > edge) f(0x98) = z / edge;
        else if (number(k, 0x310) > 0) {
            const float left = f(0x78) + f(0x8c) - number(k, 0x308);
            if (0 > left) return 0;
            if (fades > left) f(0x98) = left / fades;
        }
    }
    auto* const k = static_cast<EmitterKind*>(e->settings.get());
    k->last_frame = ref<uint32_t>(kFrame);
    if (!k->unknown_28) return 0;
    port::OriginalAt<void(Emitter*, uint32_t), port::At::None, port::At::Eax, port::At::Stack>{0x470800}(e, ref<uint32_t>(0x4aa9a10));
    return 1;
}

void set_programs(EmitterKind* k) {
    constexpr addr kPlain = 0x4445b0, kTurned = 0x4445e0, kGeometry = 0x444870, kNone = 0x6d6400, kEmitter = 0x4448d0, kInARow = 0x444c80, kInARowTurned = 0x444e40;
    constexpr addr kEnd = 0x444620, kEndEmitter = 0x444960, kUpdate = 0x444660, kUpdateEmitters = 0x4449b0, kDraw = 0x444690, kDrawGeometry = 0x4448c0;
    constexpr struct { addr start, end, update, draw; } kPrograms[] = {
        {kPlain, kEnd, kUpdate, kDraw}, {kTurned, kEnd, kUpdate, kDraw}, {kPlain, kEnd, kUpdate, kDraw}, {kGeometry, kEnd, kUpdate, kDrawGeometry}, {kNone, kEnd, kUpdate, kDraw},
        {kNone, kEnd, kUpdate, kDrawGeometry}, {kEmitter, kEndEmitter, kUpdateEmitters, 0}, {kInARow, kEnd, kUpdate, kDraw}, {kInARowTurned, kEnd, kUpdate, kDrawGeometry},
    };
    const uint32_t type = uint32_t(k->type());
    if (type >= std::size(kPrograms)) return;
    k->start = kPrograms[type].start;
    k->end_particle = kPrograms[type].end;
    k->update = kPrograms[type].update;
    k->draw = kPrograms[type].draw;
    k->unknown_190 = 0;
    if (type == 6) k->flags |= EmitterKind::unknown_8000;
    if (type >= 7) {
        k->flags = (k->flags & ~uint32_t(EmitterKind::Fresh)) | EmitterKind::unknown_100;
        k->unknown_188 = 0;                              // their time stands still
    }
}
} // namespace xmn::zge
