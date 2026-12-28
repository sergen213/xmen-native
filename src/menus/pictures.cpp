#include "menus/pictures.h"
#include "menus/original.h"
#include "zge/shapes.h"
#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace xmn::menus {
namespace {
enum Corner { UpperLeft, UpperRight, LowerRight, LowerLeft, Corners };
struct Picture {                                            // on the stack of the game, for its drawing functions
    zge::Matrix matrix;
    Vertex vertices[Corners];
    Shape<4> quad;
};
void draw(const Picture& p) { // the drawing fills in a missing material and the fourth column of the matrix
    zge::draw_quads(reinterpret_cast<const zge::Matrix*>(&p.matrix), kBlended, reinterpret_cast<zge::QuadShape*>(const_cast<Shape<4>*>(&p.quad)), 1);
}
void connect(Picture& p) {
    constexpr Corner kOrder[] = {LowerLeft, LowerRight, UpperRight, UpperLeft};
    for (uint32_t i = 0; i < 4; ++i) p.quad.corners[i] = {guest::to_guest(&p.vertices[kOrder[i]])};
}
} // namespace

float pixels_across(float units) { return application()->pixels_per_unit[0] * units; }
float pixels_down(float units) { return application()->pixels_per_unit[1] * units; }
zge::Matrix pixels_of(const zge::Vector& scale, const zge::Vector* at) {
    const float* const unit = application()->pixels_per_unit;
    // The original scales the empty places, too: they are -0 where something is mirrored.
    const float x = 0 * scale.x, y = 0 * scale.y, z = 0 * scale.z;
    return {{{unit[0] * scale.x, x, x, 0}, {y, unit[1] * scale.y, y, 0}, {z, z, unit[2] * scale.z, 0}, {unit[0] * at->x - 0.5f, unit[1] * at->y - 0.5f, unit[2] * at->z, 1}}};
}
addr texture_of(addr material) { return guest::ref<addr>(material + 0x98); }
TextureSize size_of_texture(addr material) {
    const addr texture = texture_of(material);
    return {guest::ref<uint16_t>(texture + 0x12), guest::ref<uint16_t>(texture + 0x14)};
}

void Image::draw(const zge::Vector* at) {
    const float w = own_width.value, h = own_height.value;
    if (int32_t(w) && int32_t(h)) {
        constexpr float kStepsPerDegree = 182.044448853f;
        const world::Local<Picture> p;
        const auto edges = [](uint32_t part, float size, float* low, float* high) {
            if (part == Alignment::Middle) *low = size * -0.5f, *high = size * 0.5f;
            else if (part == Alignment::End) *low = 0 - size, *high = 0;
            else *low = 0, *high = size;
        };
        float left, right, top, bottom;
        const Alignment a{uint32_t(alignment.value)};
        edges(a.across(), w, &left, &right);
        edges(a.down(), h, &top, &bottom);
        const float u = u_scale.value, v = v_scale.value;
        p->vertices[UpperLeft] = {left, top, 0, 0, 0, 0, top_left.current(), 0};
        p->vertices[UpperRight] = {right, top, 0, 0, u, 0, top_right.current(), 0};
        p->vertices[LowerRight] = {right, bottom, 0, 0, u, v, bottom_right.current(), 0};
        p->vertices[LowerLeft] = {left, bottom, 0, 0, 0, v, bottom_left.current(), 0};
        connect(*p);
        const addr own = material.material();
        p->quad.material = own ? own : application()->material_for_all();
        const zge::Matrix m = pixels_of(scale.value, at);
        p->matrix = m;
        if (angle.value != 0) {                             // only the axes turn
            p->matrix.row[3] = {0, 0, 0, 1};
            zge::turn_axes_z(&p->matrix, &p->matrix, int16_t(int32_t(angle.value * kStepsPerDegree)));
            p->matrix.row[3] = m.row[3];
        }
        menus::draw(*p);
    }
    Component::draw(at);
}

// ---- frames --------------------------------------------------------------------------------------------------------------------
namespace {
// One of the nine pieces. Where a frame has no picture for it, that of the opposite side serves, mirrored.
struct Piece {
    addr material;
    float width = 0, height = 0;
    bool is_mirrored = false, is_flipped = false;           // left and right, top and bottom
    float left_u() const { return is_mirrored ? 1 : 0; }
    float right_u() const { return is_mirrored ? 0 : 1; }
    float top_v() const { return is_flipped ? 1 : 0; }
    float bottom_v() const { return is_flipped ? 0 : 1; }
};
struct Source { AssetProperty* picture; bool is_mirrored, is_flipped; };
Piece piece(std::initializer_list<Source> sources) {
    for (const Source& s : sources) if (const addr m = s.picture->material()) {
        const TextureSize size = size_of_texture(m);
        return {m, float(size.width), float(size.height), s.is_mirrored, s.is_flipped};
    }
    return {application()->material_for_all()};
}
struct Area { float left, top, right, bottom; };
struct Part { float left, top, right, bottom; };            // of the picture
void draw_piece(Picture& p, const Piece& from, const Area& a, const Part& of) {
    const auto put = [&](Corner c, float x, float y, float u, float v) {
        Vertex& to = p.vertices[c];
        to.x = x, to.y = y, to.z = 0, to.u = u, to.v = v;
    };
    put(UpperLeft, a.left, a.top, of.left, of.top);
    put(UpperRight, a.right, a.top, of.right, of.top);
    put(LowerRight, a.right, a.bottom, of.right, of.bottom);
    put(LowerLeft, a.left, a.bottom, of.left, of.bottom);
    p.quad.material = from.material;
    draw(p);
}
float times(bool repeats, float size, float picture) { return !repeats ? 1 : picture != 0 ? size / picture : 0; }
// A piece at the right side that reaches into the left one is cut off there.
struct RightSide {
    float x, width, u;
    RightSide(const Piece& p, float all, float left) : x(all - p.width), width(p.width), u(p.left_u()) {
        if (!(left > x)) return;
        const float over = left - x;
        u = p.is_mirrored ? 0 - over / width : over / width; // of a mirrored one this is not quite the right place
        width -= over;
        x = left;
    }
};
} // namespace

void Frame::draw(const zge::Vector* at) {
    const world::Local<Picture> p;
    p->matrix = pixels_of(scale.value, at);
    const float all_w = own_width.value, all_h = own_height.value, *const unit = application()->pixels_per_unit;
    const auto shift = [](uint32_t part, float size, float half) { return part == Alignment::End ? size : part == Alignment::Middle ? size * half : 0; };
    const Alignment a{uint32_t(alignment.value)};
    p->matrix.row[3].x = unit[0] * at->x - shift(a.across(), all_w * unit[0], 0.5f) - 0.5f;
    p->matrix.row[3].y = unit[1] * at->y - shift(a.down(), all_h * unit[1], 0.5f) - 0.5f;
    connect(*p);
    for (const Corner c : {LowerLeft, LowerRight, UpperRight, UpperLeft}) p->vertices[c].colour = colour.current();
    float upper = 0, lower = 0;                             // height of the first and the last row

    const Piece tl = piece({{&top_left, false, false}, {&top_right, true, false}, {&bottom_left, false, true}, {&bottom_right, true, true}});
    if (tl.width > 0 && tl.height > 0) draw_piece(*p, tl, {0, 0, tl.width, tl.height}, {tl.left_u(), tl.top_v(), tl.right_u(), tl.bottom_v()});
    if (tl.height > 0) upper = tl.height;

    const Piece tr = piece({{&top_right, false, false}, {&top_left, true, false}, {&bottom_right, false, true}, {&bottom_left, true, true}});
    const RightSide corner(tr, all_w, tl.width);
    if (corner.width > 0 && tr.height > 0) draw_piece(*p, tr, {corner.x, 0, corner.x + corner.width, tr.height}, {corner.u, tr.top_v(), tr.right_u(), tr.bottom_v()});
    if (tr.height > upper) upper = tr.height;

    const Piece t = piece({{&top, false, false}, {&bottom, false, true}});
    const float top_w = all_w - (tr.width + tl.width);
    if (top_w > 0 && t.height > 0) draw_piece(*p, t, {tl.width, 0, top_w + tl.width, t.height}, {0, t.top_v(), times(repeats_across.value, top_w, t.width), t.bottom_v()});
    if (t.height > upper) upper = t.height;

    const Piece br = piece({{&bottom_right, false, false}, {&bottom_left, true, false}, {&top_right, false, true}, {&top_left, true, true}});
    if (br.width > 0 && br.height > 0) {
        const float x = all_w - br.width, y = all_h - br.height;
        draw_piece(*p, br, {x, y, x + br.width, y + br.height}, {br.left_u(), br.top_v(), br.right_u(), br.bottom_v()});
    }
    if (br.height > 0) lower = br.height;

    const Piece bl = piece({{&bottom_left, false, false}, {&bottom_right, true, false}, {&top_left, false, true}, {&top_right, true, true}});
    if (bl.width > 0 && bl.height > 0) {
        const float y = all_h - bl.height;
        draw_piece(*p, bl, {0, y, bl.width, bl.height + y}, {bl.left_u(), bl.top_v(), bl.right_u(), bl.bottom_v()});
    }
    if (bl.height > lower) lower = bl.height;

    const Piece b = piece({{&bottom, false, false}, {&top, false, true}});
    const float bottom_w = all_w - (bl.width + br.width);
    if (bottom_w > 0 && b.height > 0) {
        const float y = all_h - b.height;
        draw_piece(*p, b, {bl.width, y, bl.width + bottom_w, y + b.height}, {0, b.top_v(), times(repeats_across.value, bottom_w, b.width), b.bottom_v()});
    }
    if (b.height > lower) lower = b.height;

    const Piece l = piece({{&left, false, false}, {&right, true, false}});
    const float side_h = all_h - (lower + upper);
    if (l.width > 0 && side_h > 0) draw_piece(*p, l, {0, upper, l.width, side_h + upper}, {l.left_u(), 0, l.right_u(), times(repeats_down.value, side_h, l.height)});

    const Piece r = piece({{&right, false, false}, {&left, true, false}});
    const RightSide side(r, all_w, l.width);
    if (side.width > 0 && side_h > 0) draw_piece(*p, r, {side.x, upper, side.x + side.width, side_h + upper}, {side.u, 0, r.right_u(), times(repeats_down.value, side_h, r.height)});

    const Piece m = piece({{&centre, false, false}});
    const float middle_w = all_w - (r.width + l.width), middle_h = all_h - upper - lower;
    if (middle_w > 0 && middle_h > 0) draw_piece(*p, m, {l.width, upper, l.width + middle_w, middle_h + upper}, {0, 0, times(repeats_across.value, middle_w, m.width), times(repeats_down.value, middle_h, m.height)});

    Component::draw(at);
}

// ---- timer ----------------------------------------------------------------------------------------------------------------------
void PieTimer::draw(const zge::Vector* at) {
    if (radius.value == 0) return;                          // and nothing that is in it
    constexpr int32_t kQuarters = 4;
    constexpr float kCorner = 1.414213538f, kHalfCorner = 0.707106769f, kStepsOfTurn = 65536, kRadiansPerStep = 9.58738019e-05f;
    struct Pie { Picture disk; Vertex centre, start[kQuarters], end[kQuarters], hand; Shape<3> quarters[kQuarters]; Shape<2> line; };
    const world::Local<Pie> p;
    inner.look_for_asset();
    outer.look_for_asset();

    // How far round the last quarter goes; those behind it are gone.
    struct Quarter { bool is_there = false; float sine = 0, cosine = 0; } quarters[kQuarters];
    const auto most = float(most_time.value);
    const float each = most * 0.25f;
    float rest = float(time.value);
    for (int32_t i = kQuarters - 1; i >= 0; --i) {
        rest -= each;
        quarters[i] = {true, 1, 0};
        if (!(0 > rest)) continue;
        rest += each;
        const float angle = float(x87(int16_t(int32_t(rest / most * kStepsOfTurn))) * kRadiansPerStep);
        quarters[i] = {true, float(zge::sine(angle)), float(zge::cosine(angle))};
        break;
    }
    const float size = radius.value * 2.0f, reach = radius.value * kCorner;
    Picture& disk = p->disk;
    disk.matrix = pixels_of(scale.value, at);
    disk.vertices[UpperLeft] = {0, 0, 0, 0, 0, 0, outer_colour.Slot::colour(), 0};
    disk.vertices[UpperRight] = {size, 0, 0, 0, 1, 0, outer_colour.Slot::colour(), 0};
    disk.vertices[LowerRight] = {size, size, 0, 0, 1, 1, outer_colour.Slot::colour(), 0};
    disk.vertices[LowerLeft] = {0, size, 0, 0, 0, 1, outer_colour.Slot::colour(), 0};
    connect(disk);
    disk.quad.material = outer.material();

    const Vertex c = p->centre = {radius.value, radius.value, 0, 0, 0.5f, 0.5f, inner_colour.Slot::colour(), 0};
    const addr filled = inner.material();
    const auto at_place = [&](float x, float y) {           // on the edge of the disk, seen from the centre
        return Vertex{x * reach + c.x, y * reach + c.y, 0, 0, x * kHalfCorner + c.u, y * kHalfCorner + c.v, c.colour, 0};
    };
    constexpr struct { float x, y; } kStarts[kQuarters] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    for (int32_t i = 0; i < kQuarters; ++i) {
        const auto [is_there, sine, cosine] = quarters[i];
        p->start[i] = at_place(kStarts[i].x, kStarts[i].y);
        p->end[i] = i == 0 ? at_place(cosine, -sine) : i == 1 ? at_place(sine, cosine) : i == 2 ? at_place(-cosine, sine) : at_place(-sine, -cosine);
        p->quarters[i] = {filled, {{guest::to_guest(&p->end[i])}, {guest::to_guest(&p->centre)}, {guest::to_guest(&p->start[i])}}};
    }
    menus::draw(disk);
    if (time.value > 0) {
        for (int32_t i = 0; i < kQuarters; ++i) if (quarters[i].is_there) zge::draw_triangles(reinterpret_cast<const zge::Matrix*>(&disk.matrix), kBlended, reinterpret_cast<zge::TriangleShape*>(&p->quarters[i]), 1);
        p->hand = at_place(0, -1);
        p->hand.colour = inner_colour.Slot::colour();
        p->line = {filled, {{guest::to_guest(&p->centre)}, {guest::to_guest(&p->hand)}}};
        zge::draw_lines(reinterpret_cast<const zge::Matrix*>(&disk.matrix), kBlended, reinterpret_cast<zge::LineShape*>(&p->line), 1);
    }
    Component::draw(at);
}
} // namespace xmn::menus
