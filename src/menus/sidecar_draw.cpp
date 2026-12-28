#include "menus/sidecar_draw.h"
#include "menus/options.h"
#include "menus/original_sidecar.h"
#include "menus/pictures.h"
#include "menus/sidecar_behavior.h"
#include "world/base.h"
#include "zge/camera.h"
#include "zge/textures.h"
#include "zge/random.h"
#include "zge/shapes.h"
#include "zge/text.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace xmn::menus::sidecar {
Placement placement() {
    const int32_t across = original::window_width(), down = original::window_height();
    if (!options().front_end_keeps_shape) return {0, 0, float(across), float(down)};
    const auto width = float(std::min(double(across), down * 4.0 / 3)), height = float(std::min(double(down), across * 3.0 / 4));
    return {(float(across) - width) / 2, (float(down) - height) / 2, width, height};
}
namespace {
constexpr Matrix kNoChange{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
constexpr float kPerWidth = 1 / 640.0f, kPerHeight = 1 / 480.0f;
uint32_t key_of(const Resource* r) { return guest::to_guest(r); }
float floored(double v) { return float(std::floor(v)); }
float raised(double v) { return float(std::ceil(v)); }
uint8_t byte_of(float part) { return uint8_t(int32_t(std::clamp<x87>(x87(part) * 255.0f, 0, 255))); }
float x_of(const Matrix& m, float x, float y) { return float(x87(x) * m.m[0][0] + x87(y) * m.m[0][1] + m.m[0][3]); }
float y_of(const Matrix& m, float x, float y) { return float(x87(x) * m.m[1][0] + x87(y) * m.m[1][1] + m.m[1][3]); }

void set_view_of(const Area& a) {
    const float rectangle[4] = {a.left, a.top, a.right - a.left, a.bottom - a.top}; // x, y, width, height
    zge::set_viewport_to(rectangle);
}
} // namespace

// ---- textures ----------------------------------------------------------------------------------------------------------------------------
void TextureNodes::fill() {
    const auto count = int32_t(end.get() - begin.get());
    Textures::Node* n = begin.get();
    unused = begin;
    for (int32_t i = 1; i < count; ++i, ++n) n->key = guest::to_guest(n + 1);
    n->key = 0;
    used = 0;
}
Textures::Node* TextureNodes::take() {
    Textures::Node* const n = unused.get();
    if (!n) return nullptr;
    ++used;
    unused = {n->key};
    return n;
}
void TextureNodes::give_back(Textures::Node* n) {
    --used;
    n->key = unused.value;
    unused = zge::ptr_to(n);
}
void Textures::link(Node* n) {
    for (Node* at = root.get(); at->key != n->key;) {
        Ptr<Node>& next = n->key < at->key ? at->less : at->more;
        if (!next) {
            next = zge::ptr_to(n);
            n->parent = zge::ptr_to(at);
            return;
        }
        at = next.get();
    }
    original::texture_nodes().give_back(n);
}
Textures::Node* Textures::insert(uint32_t key, const Texture& t) {
    Node* const n = original::texture_nodes().take();
    if (n) *n = {key, t, {}, {}, {}};
    if (!root) root = zge::ptr_to(n);
    else link(n);
    return n;
}
void Textures::remove(Node* n) {
    if (!n) return;
    // The nearest node on one side takes its place.
    const auto nearest = [n](Ptr<Node> Node::*side, Ptr<Node> Node::*other) {
        Node* p = (n->*side).get();
        while (p->*other) p = (p->*other).get();
        if (p != (n->*side).get()) {
            p->parent.get()->*other = p->*side;
            if (p->*side) (p->*side)->parent = p->parent;
            p->*side = n->*side;
            (p->*side)->parent = zge::ptr_to(p);
        }
        p->*other = n->*other;
        if (p->*other) (p->*other)->parent = zge::ptr_to(p);
        p->parent = n->parent;
        return p;
    };
    Node* const p = n->less ? nearest(&Node::less, &Node::more) : n->more ? nearest(&Node::more, &Node::less) : nullptr;
    if (Node* const parent = n->parent.get()) (parent->less.get() == n ? parent->less : parent->more) = zge::ptr_to(p);
    if (root.get() == n) root = zge::ptr_to(p);
    original::texture_nodes().give_back(n);
}
namespace {
void give_back_all(Textures::Node* n) {
    if (n->less) give_back_all(n->less.get());
    if (n->more) give_back_all(n->more.get());
    original::texture_nodes().give_back(n);
}
}
void Textures::clear() {
    if (root) give_back_all(root.get());
    root = {};
}
Textures::Node* Textures::first(Node* n) {
    while (n && n->less) n = n->less.get();
    return n;
}
Textures::Node* Textures::after(Node* n) {
    if (n->more) return first(n->more.get());
    while (n->parent && n->parent->more.get() == n) n = n->parent.get();
    return n->parent.get();
}

bool RenderContext::load(Resource* r) {
    const auto& d = *r->call<const PictureData*>(Resource::Data);
    Texture t{0, 0, d.number(PictureData::Width), d.number(PictureData::Height)};
    const uint32_t bits = d.number(PictureData::Bits);
    if (bits == 32) t.texture = guest::to_guest(zge::make_plain_texture(guest::ptr<const uint32_t>(d.at(PictureData::Pixels)), t.width, t.height, 0, 0));
    else {
        const uint32_t for_two = bits == 4 ? 1 : 0;         // pixels in one byte
        zge::Image* const image = zge::create_image();
        image->width = t.width;
        image->height = t.height;
        image->row_bytes = t.width >> for_two;
        image->pixels = d.at(PictureData::Pixels);
        image->bytes = (t.width * t.height) >> for_two;
        image->bits = uint8_t(bits);
        image->colours = bits == 4 ? 16 : 256;
        image->palette = {d.at(PictureData::Palette)};
        zge::Texture* const made = zge::new_texture();
        t.texture = guest::to_guest(made);
        std::array<char, 20> name{};
        for (uint32_t n = 0; n < 16; ++n) name[n] = char('a' + zge::next_random() % 26);
        zge::prepare_texture(made, image->width, image->height, image->bits, zge::name_hash(0, name.data()), zge::Texture::Flat, name.data(), 0);
        zge::fill_texture(made, image);
        image->pixels = 0;
        image->palette = {};
        zge::release_image(image);
    }
    t.material = original::create_material();
    original::add_texture(t.material, t.texture);
    static constexpr std::pair<uint32_t, uint32_t> kStates[] = {{2, 1}, {3, 0}, {0, 1}, {6, 4}, {4, 0}, {5, 0}, {8, 1}, {12, 1}};
    for (const auto& [state, value] : kStates) original::set_material_state(t.material, 0, state, value);
    textures.insert(key_of(r), t);
    ++original::loaded_textures();
    return true;
}
void RenderContext::unload(Resource* r) {
    Textures::Node* const n = textures.find(key_of(r));
    original::release_material(n->value.material);
    zge::drop_texture(guest::ptr<zge::Texture>(n->value.texture));
    n->value.texture = n->value.material = 0;
    textures.remove(n);
    --original::loaded_textures();
}
void RenderContext::use(Resource* r) {
    texture = textures.find(key_of(r))->value;
    if (Textures::Node* const n = used.find(key_of(r))) n->value = texture;
    else used.insert(key_of(r), texture);
}

// ---- life ----------------------------------------------------------------------------------------------------------------------------------
RenderContext* RenderContext::construct() {
    table = original::kContextTable;
    loader_table = original::kContextLoaderTable;
    matrices.count = tints.count = areas.count = 0;
    textures.table = used.table = original::kTexturesTable;
    textures.root = used.root = {};
    return this;
}
void RenderContext::destruct() {
    table = original::kContextTable;
    loader_table = original::kContextLoaderTable;
    for (Textures::Node* n = Textures::first(textures.root.get()); n; n = Textures::after(n)) {
        ++original::freed_textures();
        original::release_material(n->value.material);
        zge::drop_texture(guest::ptr<zge::Texture>(n->value.texture));
    }
    used.table = textures.table = original::kTexturesTable;
    used.clear();
    textures.clear();
    loader_table = original::kNoLoaderTable;
    table = original::kNoContextTable;
}
bool RenderContext::attach() {
    register_behaviors();
    port::virtual_call<void>(original::service(original::kViewService), original::AddLoader, uint32_t(Resource::kPicture), &loader_table);
    matrix = kNoChange;
    return true;
}
bool RenderContext::detach() {
    port::virtual_call<void>(original::service(original::kViewService), original::RemoveLoader, uint32_t(Resource::kPicture), &loader_table);
    return true;
}

// ---- matrices, colours and areas -------------------------------------------------------------------------------------------------------------
Matrix product(const Matrix& a, const Matrix& b) {
    Matrix r;
    for (uint32_t i = 0; i < 4; ++i) {
        const float(&l)[4] = a.m[i];
        const auto part = [&](uint32_t row, uint32_t column) { return x87(l[row]) * b.m[row][column]; };
        r.m[i][0] = float(part(2, 0) + part(3, 0) + part(1, 0) + part(0, 0)); // the order decides the last bit
        r.m[i][1] = float(part(2, 1) + part(0, 1) + part(3, 1) + part(1, 1));
        r.m[i][2] = float(part(2, 2) + part(0, 2) + part(3, 2) + part(1, 2));
        r.m[i][3] = float(part(3, 3) + part(1, 3) + part(0, 3) + part(2, 3));
    }
    return r;
}
void RenderContext::move(float x, float y, float z) {
    Matrix by = kNoChange;
    by.m[0][3] = x;
    by.m[1][3] = y;
    by.m[2][3] = z;
    matrix = product(matrix, by);
}
void RenderContext::scale(float x, float y, float z) {
    Matrix by = kNoChange;
    by.m[0][0] = x;
    by.m[1][1] = y;
    by.m[2][2] = z;
    matrix = product(matrix, by);
}
void RenderContext::multiply_tint(const Tint& t) {
    tint.red *= t.red;
    tint.green *= t.green;
    tint.blue *= t.blue;
    tint.alpha *= t.alpha;
}
void RenderContext::push_area(float width, float height) {
    constexpr float kFar = 9999999;
    areas.push(area);
    const float x[2] = {x_of(matrix, 0, 0), x_of(matrix, width, height)}, y[2] = {y_of(matrix, 0, 0), y_of(matrix, width, height)};
    const auto across = [&](float v) { return std::clamp(v, area.left, area.right); };
    const auto down = [&](float v) { return std::clamp(v, area.top, area.bottom); };
    area = {across(std::min({kFar, x[0], x[1]})), down(std::min({kFar, y[0], y[1]})), across(std::max({-kFar, x[0], x[1]})), down(std::max({-kFar, y[0], y[1]}))};
    set_view_of(area);
}
void RenderContext::pop_area() {
    area = areas.pop();
    set_view_of(area);
}

// ---- drawing ---------------------------------------------------------------------------------------------------------------------------------
Colour RenderContext::colour() const { return {byte_of(tint.red), byte_of(tint.green), byte_of(tint.blue), byte_of(tint.alpha)}; }
Area RenderContext::on_screen(const Area& a) const {
    // Only the first number is not rounded to 32 bits in between.
    const float (&m)[4][4] = matrix.m;
    const x87 left = x87(a.top) * m[0][1] + x87(a.left) * m[0][0] + m[0][3];
    const float top = y_of(matrix, a.left, a.top), right = x_of(matrix, a.right, a.bottom), bottom = y_of(matrix, a.right, a.bottom);
    const uint32_t width = original::screen_pixels_across(), height = original::screen_pixels_down();
    const auto across = [&](float v) { return double(x87(width) * kPerWidth * v); };
    const auto down = [&](float v) { return double(x87(height) * kPerHeight * v); };
    return {floored(across(floored(double(left)))), floored(down(floored(top))), raised(across(raised(right))), raised(down(raised(bottom)))};
}
void RenderContext::draw_quad(const Area& a, const float (*places)[2], addr material) {
    struct Room { Vertex corners[4]; Shape<4> shape; Matrix to_pixels; };
    const world::Local<Room> room;
    const float x[4] = {a.right, a.left, a.left, a.right}, y[4] = {a.top, a.top, a.bottom, a.bottom};
    const Colour c = colour();
    room->shape.material = material;
    for (uint32_t i = 0; i < 4; ++i) {
        Vertex& v = room->corners[i];
        v.x = x[i];
        v.y = y[i];
        v.z = 0;
        v.u = places[i][0];
        v.v = places[i][1];
        v.colour = c;
        port::garbage(&v.unset, sizeof v.unset);
        port::garbage(&v.padding, sizeof v.padding);
        room->shape.corners[i] = zge::ptr_to<const Vertex>(&v);
    }
    room->to_pixels = kNoChange;
    if (options().front_end_keeps_shape) {
        const Placement p = placement();
        float (&m)[4][4] = room->to_pixels.m;               // this one moves with its last row
        m[0][0] *= p.width / float(original::window_width());
        m[1][1] *= p.height / float(original::window_height());
        m[3][0] += p.x;
        m[3][1] += p.y;
    }
    zge::draw_quads(reinterpret_cast<const zge::Matrix*>(&room->to_pixels), zge::WithoutDepth | zge::Blended, reinterpret_cast<zge::QuadShape*>(&room->shape), 1);
}
void RenderContext::fill(float left, float top, float right, float bottom) {
    static constexpr float kPlaces[4][2] = {{1, 0}, {0, 0}, {0, 1}, {1, 1}};
    draw_quad(on_screen({left, top, right, bottom}), kPlaces, 0);
}
void RenderContext::draw_part(const Area& to, const Area& part, bool is_turned) {
    enum Method : uint32_t { SetViewport = 47, GetViewport = 48, SetRenderState = 57, SetScissorRect = 75 };
    constexpr uint32_t kScissors = 174;
    struct Viewport { uint32_t x, y, width, height; float near, far; };
    const int32_t width = original::window_width(), height = original::window_height();
    // As in the original, an area that touches one edge of the window does not cut anything.
    const bool cuts = area.left != 0 && float(width) != area.right && area.top != 0 && float(height) != area.bottom;
    const world::Local<Viewport> before;
    if (cuts) {
        original::call_device(GetViewport, &*before);
        const world::Local<Viewport> all;
        *all = {0, 0, uint32_t(width), uint32_t(height), 0, 1};
        original::call_device(SetViewport, &*all);
        const world::Local<std::array<int32_t, 4>> edges;
        const x87 across = original::screen_pixels_across(), down = original::screen_pixels_down();
        *edges = {int32_t(across * area.left * kPerWidth), int32_t(down * area.top * kPerHeight), int32_t(across * area.right * kPerWidth), int32_t(down * area.bottom * kPerHeight)};
        if (options().front_end_keeps_shape) {
            const Placement p = placement();
            const float x = p.width / float(width), y = p.height / float(height);
            for (uint32_t i = 0; i < 4; ++i) (*edges)[i] = int32_t(float((*edges)[i]) * (i & 1 ? y : x) + (i & 1 ? p.y : p.x) + 0.5f);
        }
        original::call_device(SetScissorRect, edges->data());
    }
    original::call_device(SetRenderState, kScissors, uint32_t(cuts));

    const Area on = on_screen(to);
    const uint32_t down = original::screen_pixels_down();
    if ((on.top < 0 && on.bottom < 0) || (x87(on.top) > down && x87(on.bottom) > down)) return; // the original leaves the viewport then, too
    const float texture_width = float(texture.width);
    const x87 texture_height = texture.height;
    const float left = float((x87(part.left) + 0.5f) / texture_width), right = float((x87(part.right) + 0.5f) / texture_width);
    const float top = float((x87(part.top) + 0.5f) / texture_height), bottom = float((x87(part.bottom) + 0.5f) / texture_height);
    const float straight[4][2] = {{right, top}, {left, top}, {left, bottom}, {right, bottom}}, turned[4][2] = {{left, bottom}, {left, top}, {right, top}, {right, bottom}};
    draw_quad(on, is_turned ? turned : straight, texture.material);
    if (!cuts) return;
    original::call_device(SetRenderState, kScissors, 0u);
    original::call_device(SetViewport, &*before);
}
void RenderContext::draw(Resource* r) {
    if (r->kind() == Resource::kPart) {
        const auto& d = *r->call<const PartData*>(Resource::Data);
        auto* const picture = r->call<Resource*>(Resource::Part, 0u);
        use(picture);
        picture->call<void>(Resource::RemoveUser);
        const uint32_t left = d.number(PartData::Left), top = d.number(PartData::Top), right = d.number(PartData::Right), bottom = d.number(PartData::Bottom);
        const bool is_turned = d.number(PartData::IsTurned) != 0;
        const uint32_t width = is_turned ? bottom - top : right - left, height = is_turned ? right - left : bottom - top;
        const float x = -floored(double(x87(width) * 0.5f)), y = -floored(double(x87(height) * 0.5f));
        draw_part({x, y, float(x87(float(width)) + x), float(x87(float(height)) + y)}, {float(x87(left) + 0.5f), float(top), float(right - 1), float(bottom - 1)}, is_turned);
        return;
    }
    use(r);
    const auto& d = *r->call<const PictureData*>(Resource::Data);
    const auto width = float(d.number(PictureData::Width)), height = float(d.number(PictureData::Height));
    const float x = -floored(double(x87(width) * 0.5f)), y = -floored(double(x87(height) * 0.5f));
    draw_part({x, y, float(x87(width) + x), float(x87(height) + y)}, {0, 0, width, height}, false);
}
bool RenderContext::begin(void* picture) {
    matrix = kNoChange;
    move(-320, 0, 0);
    move(0, -120, 0);
    area = {0, 0, float(original::screen_pixels_across()), float(original::screen_pixels_down())};
    tint = {1, 1, 1, 1};
    used.clear();
    if (port::virtual_call<addr>(picture, Picture::Root)) port::virtual_call<void>(port::virtual_call<void*>(picture, Picture::Root), Picture::Draw);
    bytes_used = 0;
    for (Textures::Node* n = Textures::first(used.root.get()); n; n = Textures::after(n)) {
        auto* r = guest::ptr<Resource>(n->key);
        if (r->kind() != Resource::kPicture) r = r->call<Resource*>(Resource::Part, 0u);
        const auto& d = *r->call<const PictureData*>(Resource::Data);
        bytes_used += d.number(PictureData::Width) * d.number(PictureData::Height) / (d.number(PictureData::Bits) == 4 ? 2 : 1);
    }
    port::virtual_call<Tree*>(picture, Picture::Values)->call(Tree::SetNumber, static_cast<const char*>(original::names::kTextureBytes), bytes_used);
    return true;
}
} // namespace xmn::menus::sidecar
