#include "menus/radar.h"
#include "menus/displays.h"
#include "menus/original.h"
#include "zge/camera.h"
#include "zge/textures.h"
#include "zge/device.h"
#include "zge/files.h"
#include "zge/frame.h"
#include "zge/memory.h"
#include "zge/shapes.h"
#include "zge/text.h"
#include "world/game_state.h"
#include "zge/graphic_object.h"
#include <cstring>

namespace xmn::menus {
namespace {
using world::kStepsPerRadian, world::kRadiansPerStep;
enum Picture : uint32_t { ThreatPicture = 2, GlassPicture, GroundPicture, DiskPicture = 6, CompassPicture };
int32_t to_whole(x87 v) { return _mm_cvttss_si32(_mm_set_ss(float(v))); }
x87 aspect() {                                              // of the canvas
    float v = original::is_wide() ? options().canvas.width / options().canvas.height : 1.3333334f;
    asm("" : "+x"(v));                                      // or the compiler computes 1 / aspect() by itself, with more digits
    return v;
}
addr picture(uint32_t i) { return original::radar_pictures()[i].material; }
}

// ---- marks ------------------------------------------------------------------------------------------------------
MarksOfKind* MarksOfKind::construct(MarksOfKind* m) {
    m->count = 0;
    m->is_sorted = 1;
    return m;
}
FixedMark* FixedMark::destroy(FixedMark* m, uint32_t with_memory) {
    m->table = original::kFixedMarkTable;
    original::leave_radar(m);
    if (with_memory & 1) zge::operator_delete(m);
    return m;
}
void FixedMark::read_place(float* to) { std::memcpy(to, place, sizeof place); }
void sort_marks(MarksOfKind* by_kind) {
    auto* const all = original::radar_marks();
    for (uint32_t i = 0; i < all->count; ++i) {
        RadarMark* const m = all->items[i].get();
        if (!m->is_on_radar()) continue;
        MarksOfKind& same = by_kind[m->kind()];
        if (same.count >= std::size(same.items)) continue;
        same.items[same.count++] = {guest::to_guest(m)};
        same.is_sorted = 0;
    }
}
void set_radar_range(float first, float second) {
    original::radar_range() = first;
    original::second_radar_range() = second;
}

// ---- elements of the screen -------------------------------------------------------------------------------------
ScreenElement* ScreenElement::destroy(ScreenElement* e, uint32_t with_memory) {
    e->table = original::kScreenElementTable;
    original::screen_elements()->remove(e);
    if (with_memory & 1) zge::operator_delete(e);
    return e;
}
void start_screen_elements() {
    load_radar_pictures();
    for (uint32_t i = 0; i < original::screen_elements()->count; ++i) port::virtual_call<void>(original::screen_elements()->items[i].get(), ScreenElement::Start);
    constexpr uint32_t kOrder = 0, kLine = 174;
    original::call_of_screen_elements() = guest::to_guest(zge::add_frame_call(zge::FrameList::Drawn, original::kDrawScreenElements, nullptr, kOrder, original::kElementSource, kLine));
}
void end_screen_elements() {
    zge::remove_frame_call(guest::ptr<zge::FrameCall>(original::call_of_screen_elements()));
    release_radar_pictures();
}
int draw_screen_elements() {
    constexpr uint32_t kPlay = 1, kMessage = 3;
    if (!original::always_draws_elements()) {
        if (world::original::front_end_runs()) return 1;
        if (original::state_of_game() != kPlay && original::state_of_game() != kMessage) return 1;
    }
    for (uint32_t i = 0; i < original::screen_elements()->count; ++i) {
        port::virtual_call<void>(original::screen_elements()->items[i].get(), ScreenElement::Update);
        port::virtual_call<void>(original::screen_elements()->items[i].get(), ScreenElement::Draw);
    }
    return 1;
}

// ---- places on the screen ---------------------------------------------------------------------------------------
void area_on_screen(float* to, float x, float y, float width, float height, float from, float until) {
    const x87 half_width = x87(width) * 0.5f, half_height = x87(height) * 0.5f;
    const x87 left = (x87(from) + from - 1) * half_width;
    const float right = float((x87(until) + until - 1) * half_width);
    const float first_x = float(x + left), first_y = float(x87(y) - half_height), last_x = float(x87(x) + right);
    const x87 last_y = y + half_height, screen_width = original::screen_width();
    const float pixel_x = float(first_x * screen_width);
    const x87 screen_height = original::screen_height();
    const float pixel_y = float(screen_height * first_y), pixel_last_y = float(float(screen_height) * last_y);
    to[1] = pixel_y;
    to[0] = pixel_x;
    to[2] = float(screen_width * last_x - pixel_x);
    to[3] = float(x87(pixel_last_y) - pixel_y);
}
void rotate_on_screen(Place* p, int16_t angle) {
    const float x = float(aspect() * p->x), y = p->y, turn = float(x87(int32_t(angle)) * kRadiansPerStep);
    const float c = float(zge::cosine(turn));
    const x87 s = zge::sine(turn);
    p->x = float((x87(c) * x - s * y) / aspect());
    p->y = float(s * x + x87(c) * y);
}
namespace {
void draw_turned(float x, float y, float width, float height, addr material, Colour colour, uint32_t angle, float from, float until, float depth, uint32_t flags) {
    if (!material) return;
    const auto limit = [](float v) { return v < 1 ? v > 0 ? v : 0.0f : 1.0f; };
    from = limit(from), until = limit(until);
    const float half_width = width * 0.5f, half_height = height * 0.5f;
    const float left = float((x87(from) + from - 1) * half_width), right = float((x87(until) + until - 1) * half_width);
    Place corner[4]{{left, -half_height}, {right, -half_height}, {right, half_height}, {left, half_height}};
    if (int16_t(angle)) for (Place& p : corner) rotate_on_screen(&p, int16_t(angle));

    struct Vertex { float x, y, z; uint32_t unknown_0c; float u, v; Colour colour; uint32_t unknown_1c; };
    struct Quad { Vertex vertex[4]; struct { addr material; Ptr<Vertex> vertex[4]; } order; };
    static_assert(sizeof(Vertex) == 0x20);
    const world::Local<Quad> room;
    const x87 screen_width = original::screen_width(), screen_height = original::screen_height();
    room->order.material = material;
    for (uint32_t i = 0; i < 4; ++i) {
        const x87 px = x87(x) + corner[i].x, py = x87(y) + corner[i].y;
        Vertex& v = room->vertex[i];
        // The first corner is not rounded in between.
        v.x = float(i ? float(px) * x87(float(screen_width)) : px * screen_width);
        v.y = float(i ? float(py) * x87(float(screen_height)) : py * screen_height);
        v.z = depth;
        v.u = i == 0 || i == 3 ? from : until;
        v.v = i < 2 ? 0 : 1;
        v.colour = colour;
        room->order.vertex[i] = {guest::to_guest(&v)};
    }
    zge::draw_quads(nullptr, flags, reinterpret_cast<zge::QuadShape*>(&room->order), 1);
}
}
void draw_picture(float x, float y, float width, float height, addr material, Colour colour, uint32_t angle, float from, float until, uint32_t in_front) {
    draw_turned(x, y, width, height, material, colour, angle, from, until, original::picture_depth(), uint8_t(in_front) ? 0x2000002 : 0x2000006);
}
void draw_picture_far(float x, float y, float width, float height, addr material, Colour colour, uint32_t angle, float from, float until) {
    draw_turned(x, y, width, height, material, colour, angle, from, until, 10, 0x2000006);
}
void draw_flashing_picture(float per_second, float x, float y, float width, float height, addr material, Colour colour, uint32_t angle, float from, float until) {
    draw_picture(x, y, width, height, material, colour, angle, from, until, 1);
    if (!(per_second > 0)) return;
    const x87 turns = world::time_played() * per_second, part = turns - uint32_t(to_whole(turns)); // of the flash: it grows and disappears
    colour.alpha = uint8_t(0xff - to_whole(part * 255));
    const float growth = float(part + 1.5f);
    draw_picture(x, y, float(x87(width) * aspect() * growth / aspect()), growth * height, material, colour, angle, from, until, 1);
}

// ---- the radar --------------------------------------------------------------------------------------------------
Radar* Radar::construct(Radar* r) {
    r->table = original::kScreenElementTable;
    const Ptr<ScreenElement> entry{guest::to_guest(r)};
    original::screen_elements()->add(&entry);
    r->is_started = 0;
    r->table = original::kRadarTable;
    r->clear();
    auto* const m = static_cast<FixedMark*>(zge::operator_new(sizeof(FixedMark)));
    if (m) {
        m->table = original::kRadarMarkTable;
        m->is_shown = 1;
        const Ptr<RadarMark> marked{guest::to_guest(m)};
        original::radar_marks()->add(&marked);
        m->table = original::kFixedMarkTable;
        std::memcpy(m->place, original::no_place(), sizeof m->place);
        m->own_kind = 1;
        m->own_angle = 0;
        m->threat = 0;
        m->is_shown = 0;
    }
    r->mark = {guest::to_guest(m)};
    return r;
}
void Radar::destruct(Radar* r) {
    r->table = original::kRadarTable;
    if (r->mark) port::virtual_call<void>(r->mark.get(), 5, 1u);
    r->table = original::kScreenElementTable;
    original::screen_elements()->remove(r);
}
Radar* Radar::destroy(Radar* r, uint32_t with_memory) {
    destruct(r);
    if (with_memory & 1) zge::operator_delete(r);
    return r;
}
void Radar::clear() {
    is_started = 0;
    zoom = 0;
    to_screen = {};
    middle = {};
    angle = 0;
    std::memset(static_cast<void*>(reinterpret_cast<uint8_t*>(this) + 0x80), 0, 0x40);
    never_negative = 0;
    mark = {};
}
void Radar::start() {
    is_started = 1;
    centre = {original::radar_x(), original::radar_y()};
    centre_z = 0;
    radius = original::radar_radius();
    range = original::radar_range();
    second_range = original::second_radar_range();
}
Place* Radar::get_centre(Place* to) { return *to = {original::radar_x(), original::radar_y()}, to; }
Place* Radar::get_size(Place* to) { return *to = {float(original::radar_radius() / aspect()), original::radar_radius()}, to; }
void Radar::read_tuning() {
    auto* const kinds = original::mark_kinds();
    for (const uint32_t k : {0u, 1u, 2u, 3u, 5u}) kinds[k].size = original::mark_size();
    for (const uint32_t k : {1u, 2u}) kinds[k].far_size = original::far_mark_size();
    // At 4:3 the file of tuning values says where the centre is. The original had 0.88 for 16:9, 96 of 800 units from the right.
    if (original::is_wide()) original::radar_x() = 1 - 96 / options().canvas.width;
    if (original::screen_height() != 480) original::radar_y() = original::is_wide() ? 1 - 81 / options().canvas.height : 0.82f;
    centre = {original::radar_x(), original::radar_y()};
    ignored_radius = original::ignored_radius();
    limit = original::radar_limit();
    for (float& r : original::ranges_of_zoom()) r = original::radar_range();
    if (radius != original::radar_radius()) radius = original::radar_radius();
}
void make_radar_matrix(const Vector* middle, const Vector* centre, Matrix* to, uint32_t angle, float scale) {
    *to = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {-middle->x, -middle->y, -middle->z, 1}}};
    zge::turn_y(to, to, int16_t(angle));
    for (uint32_t i = 0; i < 3; ++i) to->row[i] = {to->row[i].x * scale, to->row[i].y * scale, to->row[i].z * scale, to->row[i].w * scale};
    to->row[3].x *= scale, to->row[3].y *= scale, to->row[3].z *= scale;
    zge::turn_x(to, to, 0x4000);
    const x87 narrower = 1 / aspect();
    for (uint32_t i = 0; i < 3; ++i) to->row[i].x = float(narrower * to->row[i].x);
    to->row[3].x = float(narrower * to->row[3].x + centre->x);
    to->row[3].y += centre->y;
    to->row[3].z += centre->z;
}
void Radar::look(const Vector* at, uint32_t turned, const Matrix*) {
    read_tuning();
    middle = *at;
    angle = int16_t(turned);
    make_radar_matrix(at, reinterpret_cast<const Vector*>(&centre), &to_screen, turned, radius / range);
    never_negative = 0;
    range = float((x87(original::ranges_of_zoom()[zoom]) - range) * original::range_filter() + range);
}
void Radar::update() {
    if (!original::radar_is_on() || !original::displays().runs) return;
    const addr player = world::original::player_object(0);
    struct Look { Matrix hero, camera; };
    const world::Local<Look> look_from;
    void* const objects[2]{guest::ptr(guest::ref<addr>(player + 0xd4)), guest::ptr(guest::ref<addr>(player + 0xd8))};
    Matrix* const matrices[2]{&look_from->hero, &look_from->camera};
    for (uint32_t i = 0; i < 2; ++i) {
        port::virtual_call<void>(objects[i], 14, matrices[i]);
        if (const Vector* const place = port::virtual_call<const Vector*>(objects[i], 13)) std::memcpy(&matrices[i]->row[3], place, 12);
    }
    const Vector& ahead = look_from->camera.row[2];
    look(&look_from->hero.row[3], uint32_t(to_whole(zge::arc_tangent(-ahead.x, ahead.z) * kStepsPerRadian)), &look_from->camera);
}

bool keep_in_circle(const Vector* middle, Vector* place, float radius) {
    const float x = place->x - middle->x;
    const x87 y = x87(place->y) - middle->y, z = x87(place->z) - middle->z, length = zge::square_root(z * z + x87(x) * x);
    if (!(length > radius)) return false;
    const x87 shorter = radius / length;
    const float near_z = float(z * shorter);
    *place = {float(x * shorter + middle->x), float(y + middle->y), float(x87(near_z) + middle->z), place->w}; // the height stays
    return true;
}
void Radar::draw_mark(const Vector* place, uint32_t turned, uint32_t kind, float threat) {
    if (!original::disk_is_on()) return;
    const auto& k = original::mark_kinds()[kind];
    const float size = k.size + k.size;
    Vector at = *place;
    constexpr uint32_t kEnemy = 1;
    if (kind == kEnemy && !world::near_zero(second_range) && second_range >= range && keep_in_circle(&middle, &at, float(limit / (x87(radius) / second_range)))) return;
    const bool outside = keep_in_circle(&middle, &at, float(limit / (x87(radius) / range)));
    const auto& m = to_screen.row;
    const Place p{at.x * m[0].x + at.y * m[1].x + (at.z * m[2].x + m[3].x), at.x * m[0].y + at.y * m[1].y + (at.z * m[2].y + m[3].y)};
    if (outside) {                                          // an arrow at the edge
        const uint32_t towards = uint32_t(to_whole(zge::arc_tangent(x87(p.x) - centre.x, -(x87(p.y) - centre.y)) * kStepsPerRadian));
        draw_flashing_picture(threat == 0 ? 0 : original::flashes_per_second(), p.x, p.y, size, size, picture(ThreatPicture), k.colour, towards, 0, 1);
        return;
    }
    constexpr uint32_t kObjective = 3;
    draw_flashing_picture(kind == kObjective ? 1 : 0, p.x, p.y, size, size, picture(k.picture), k.colour, uint16_t(angle + turned), 0, 1);
}
void Radar::draw_mark_of(RadarMark* m, uint32_t hidden) {
    const world::Local<Vector> place;
    m->get_place(&*place);
    if (never_negative < 0) never_negative = 0;
    if (hidden || !m->is_on_radar()) return;
    const uint32_t kind = m->kind(), turned = m->angle();
    draw_mark(&*place, turned, kind, 0);
}
void Radar::draw_marks(MarksOfKind* marks, uint32_t hidden) {
    for (uint32_t i = 0; i < marks->count; ++i) draw_mark_of(marks->items[i].get(), hidden);
}
namespace {
Place centre_of(Radar* r) {
    const port::Temporary<Place> to;
    return *port::virtual_call<const Place*>(r, 4, &*to);
}
void draw_round(Radar* r, float radius, Picture which) {
    if (!original::disk_is_on()) return;
    const x87 size = x87(radius) + radius;
    const Place at = centre_of(r);
    draw_picture(at.x, at.y, float(size / aspect()), float(size), picture(which), original::white(), 0, 0, 1, 1);
}
}
void Radar::draw_glass() { draw_round(this, original::glass_radius(), GlassPicture); }
void Radar::draw_ground() { draw_round(this, original::ground_radius(), GroundPicture); }
void Radar::draw_disk() {
    const auto set_states = [](addr material, std::initializer_list<std::pair<uint32_t, uint32_t>> states) { for (const auto& [state, value] : states) original::set_material_state(material, 0, state, value); };
    const Place first = centre_of(this);
    const float size = original::glass_radius() * 2.1f;
    const addr disk = picture(DiskPicture), compass = picture(CompassPicture);
    set_states(disk, {{0, 1}, {6, 2}, {4, 0}, {5, 1}});
    draw_picture(first.x, first.y, size, size, disk, kWhite, 0, 0, 1, 0);
    const x87 height = x87(original::compass_radius()) + original::compass_radius();
    const float width = float(height / aspect());
    set_states(compass, {{4, 0}, {5, 1}, {0x11, 1}});
    const Place second = centre_of(this);
    draw_picture_far(second.x, second.y, width, float(height), compass, kWhite, 0, 0, 1);
}
void Radar::draw() {
    if (!is_started || !original::radar_is_on() || !original::displays().runs) return;
    const Place at = centre_of(this);
    const float size = original::glass_radius() + original::glass_radius();
    float area[4];
    area_on_screen(area, at.x, at.y, size, size, 0, 1);
    struct Rectangle { int32_t left, top, right, bottom; };
    const port::Temporary<Rectangle> inside;
    *inside = {to_whole(area[0]), to_whole(area[1]), to_whole(x87(area[2]) + area[0]), to_whole(x87(area[3]) + area[1])};
    constexpr uint32_t kSetRenderState = 57, kSetScissorRect = 75, kScissorTest = 174; // of Direct3D 9
    original::call_device(kSetScissorRect, guest::to_guest(&*inside));
    original::call_device(kSetRenderState, kScissorTest, 1u);
    MarksOfKind marks[kMarkKinds];
    for (MarksOfKind& m : marks) MarksOfKind::construct(&m);
    sort_marks(marks);
    draw_ground();
    draw_disk();
    draw_glass();
    for (uint32_t kind = kMarkKinds; kind--;) draw_marks(&marks[kind], 0);
    zge::set_viewport_to(nullptr);
    original::call_device(kSetRenderState, kScissorTest, 0u);
}

// ---- pictures ---------------------------------------------------------------------------------------------------
namespace {
bool ends_with(const char* text, const char* end) {
    const uint32_t length = zge::text_length(text), wanted = zge::text_length(end);
    return length >= wanted && !std::strcmp(text + length - wanted, end);
}
}
addr load_picture(const char* path) {
    zge::File* const file = zge::open(path, 1);
    const port::Temporary<uint32_t> bytes;
    if (!file || !zge::size(file, &*bytes)) return 0;
    void* const data = zge::operator_new(*bytes);
    if (!data) return 0;
    zge::read(file, data, *bytes);
    zge::Image* const image = zge::create_image();
    enum Format : uint32_t { Bmp = 1, Tga, Zmp, Dds };
    for (const auto& [end, format] : {std::pair(".bmp", Bmp), std::pair(".zmp", Zmp), std::pair(".tga", Tga), std::pair(".dds", Dds)}) {
        if (!ends_with(path, end)) continue;
        zge::read_image(image, data, format);
        break;
    }
    const addr material = original::create_material();
    if (!material) return 0;
    for (const auto& [state, value] : {std::pair(0xcu, 1u), std::pair(4u, 0u), std::pair(5u, 0u), std::pair(0x10u, 1u), std::pair(0xbu, 2u), std::pair(0u, 1u), std::pair(6u, 4u)})
        original::set_material_state(material, 0, state, value);
    zge::Texture* const texture = zge::create_texture(image);
    original::add_texture(material, guest::to_guest(texture));
    zge::drop_texture(texture);
    zge::release_image(image);
    zge::operator_delete(data);
    zge::close(file);
    return material;
}
constexpr uint32_t kFirstPicture = 1, kPictures = 8;
void load_radar_pictures() {
    for (uint32_t i = kFirstPicture; i < kPictures; ++i) if (auto& p = original::radar_pictures()[i]; p.path) p.material = load_picture(p.path.get());
    constexpr uint32_t kMapObject = zge::name_hash(0, "Prop_HUDmap01");
    original::map_object() = guest::to_guest(zge::find_any_object(kMapObject));
}
void release_radar_pictures() {
    for (uint32_t i = kFirstPicture; i < kPictures; ++i) {
        addr& material = original::radar_pictures()[i].material;
        if (material) original::release_material(material);
        material = 0;
    }
}

// ---- points -----------------------------------------------------------------------------------------------------
void ScoreMeter::start() {
    end();
    visible = {guest::to_guest(find(root(), "InGame.Visible"))};
}
void ScoreMeter::end() {
    last_gain = level = points = 0;
    std::memset(needed, 0, sizeof needed);
    factor = 1;
    time = 0;
    time_of_factor = 10;
    visible = {};
}
void ScoreMeter::set_needed(const uint32_t* v) { std::memcpy(needed, v, sizeof needed); }
void ScoreMeter::add(uint32_t more) {
    last_gain = factor * more;
    points += last_gain;
    constexpr uint32_t kLastLevel = 3;
    if (level > kLastLevel || points < needed[level < 2 ? level : 2]) return;
    points = 0;
    if (level < kLastLevel) ++level;
}
void ScoreMeter::add_for_move(const char*, uint32_t more, uint32_t, uint32_t, uint32_t, uint32_t) { points += more; }
void ScoreMeter::raise_factor() {
    if (factor < kLargestFactor) ++factor;
    time = time_of_factor;
}
void ScoreMeter::lower_factor() { if (factor > 1) --factor; }
void ScoreMeter::update(float seconds) {
    if (!(seconds > 0)) return;
    const x87 left = x87(time) - seconds;
    time = float(left);
    if (!(left < 0)) return;
    time = time_of_factor;
    lower_factor();
}
} // namespace xmn::menus
