// What a picture needs of its camera: the view volume, the projections, and the state of the device before anything is drawn.
#include "zge/screen.h"
#include "zge/camera.h"
#include "zge/device.h"
#include "zge/library_math.h"
#include "zge/material.h"
#include "zge/math.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/render_list.h"
#include "zge/scene_view.h"
#include "zge/shader_state.h"
#include "zge/xbox_material.h"
#include <array>
#include <bit>

namespace xmn::zge {
namespace {
using guest::ptr;
using guest::ref;
const float kPerRadian = 10430.3779296875f;              // units of an angle in one radian
constexpr float kProjectionNear = 0.1f, kProjectionFar = 200;
// The corners of each face of a view volume; the first one gives the distance of the plane, all three its normal.
constexpr uint8_t kFaces[6][4] = {{0, 1, 2, 3}, {5, 4, 7, 6}, {4, 0, 3, 7}, {1, 5, 6, 2}, {4, 5, 1, 0}, {3, 2, 6, 7}};

float aspect() { return ref<float>(original::kLensNumbers + 4); } // width of the screen by its height
float distance_along(const Vector& normal, const Vector& p) { return (normal.z * p.z + p.y * normal.y) + normal.x * p.x; }

// The numbers of the lens. Returns half the angle of view from the top to the bottom.
int16_t measure_lens(Camera* c) {
    const float half_height = float(x87(c->clipped.height) * 0.5f);
    const int32_t half_angle = c->angle / 2;
    // The original takes three quarters of the angle and then scales by the aspect as if the screen were 4:3.
    const x87 wider = view_options().culling_fits_picture ? x87(1.0f) : x87(aspect()) * 0.75f;
    const x87 scaled = x87(half_height) / wider;
    c->picture_distance = float(scaled / tangent(x87(int32_t(int16_t(half_angle * 3 / 4))) * kRadiansPerUnit));
    c->tan_across = c->clipped.width * 0.5f / c->picture_distance;
    c->cot_across = 1.0f / c->tan_across;
    c->tan_down = half_height / c->picture_distance;
    c->cot_down = 1.0f / c->tan_down;
    const float squared_across = c->tan_across * c->tan_across, squared_down = c->tan_down * c->tan_down;
    c->tan_across_plus_one = float(square_root(__builtin_fabsf(squared_across)) + 1.0f);
    c->tan_down_plus_one = float(square_root(__builtin_fabsf(squared_down)) + 1.0f);
    return int16_t(_mm_cvttss_si32(_mm_set_ss(float(arc_tangent(c->tan_down, 1) * kPerRadian))));
}
// The planes and corners as the camera sees them: it looks along z, and y points down.
void volume_in_view(Camera* c, int16_t half_down) {
    const Turn across = turn(int16_t(c->angle / 2)), down = turn(half_down);
    ViewVolume& v = c->in_view;
    const auto put = [](Vector& to, float x, float y, float z) { to.x = x; to.y = y; to.z = z; };
    put(v.planes[0], 0, 0, 1);
    put(v.planes[1], 0, 0, -1);
    put(v.planes[2], across.cosine, 0, across.sine);
    put(v.planes[3], -across.cosine, 0, across.sine);
    put(v.planes[4], 0, -down.cosine, down.sine);
    put(v.planes[5], 0, down.cosine, down.sine);
    const auto face = [&](int first, float distance) {
        const float x = c->tan_across * distance, y = distance * c->tan_down;
        put(v.corners[first], 0.0f - x, 0.0f - y, distance);
        put(v.corners[first + 1], x, 0.0f - y, distance);
        put(v.corners[first + 2], x, y, distance);
        put(v.corners[first + 3], 0.0f - x, y, distance);
    };
    face(0, c->near);
    face(4, c->far);
    v.plane_count = 6;
    for (uint32_t i = 0; i < v.plane_count; ++i) v.planes[i].w = distance_along(v.planes[i], v.corners[kFaces[i][0]]);
}
void volume_in_world(Camera* c) {
    const Matrix& m = c->matrices[Camera::InWorld];
    ViewVolume& to = c->in_world;
    for (int i = 0; i < 8; ++i) {
        const Vector& p = c->in_view.corners[i];
        for (float Vector::*a : {&Vector::x, &Vector::y, &Vector::z}) {
            to.corners[i].*a = (p.z * m.row[2].*a + p.y * m.row[1].*a) + p.x * m.row[0].*a;
            to.corners[i].*a = m.row[3].*a + to.corners[i].*a;
        }
    }
    to.plane_count = c->in_view.plane_count;
    for (uint32_t i = 0; i < to.plane_count; ++i) {
        const Vector &a = to.corners[kFaces[i][0]], &b = to.corners[kFaces[i][1]], &d = to.corners[kFaces[i][2]];
        const float first_x = b.x - a.x, first_y = b.y - a.y, first_z = b.z - a.z;
        const float second_x = d.x - b.x, second_y = d.y - b.y, second_z = d.z - b.z;
        Vector& plane = to.planes[i];
        plane.x = first_y * second_z - second_y * first_z;
        plane.y = first_z * second_x - second_z * first_x;
        plane.z = first_x * second_y - second_x * first_y;
        normalize(&plane, &plane);
        plane.w = distance_along(plane, a);
    }
}
// The picture before had another part of the screen: its pictures of that size are of no use.
void follow_area(Camera* c) {
    Area& last = ref<Area>(original::kLastArea);
    if (ref<uint32_t>(original::kHasLastArea)) {        // always: it is set from the start
        last = c->area;
        c->flags &= ~uint32_t(Camera::NewLens);
        ref<uint32_t>(original::kHasLastArea) = 1;
        return;
    }
    if (!(c->flags & Camera::NewLens)) return;
    c->flags &= ~uint32_t(Camera::NewLens);
    if (c->area.x == last.x && c->area.y == last.y && c->area.width == last.width && c->area.height == last.height) return;
    last = c->area;
    for (Ptr<RenderPicture>& p : c->pictures) {
        if (!p) continue;
        start_render_buffers();
        release_picture(p.get());
        p = {};
    }
}
void set_viewport_of(const Camera* c) {
    const auto whole = [](float v) { return uint32_t(_mm_cvttss_si32(_mm_set_ss(v))); };
    device::Viewport v = {whole(c->area.x), whole(c->area.y), whole(c->area.width), whole(c->area.height), 0.0f, 1.0f};
    if (!v.height) v.height = 1;
    if (!v.width) v.width = 1;
    device::set_viewport(v);
    shader_state()->send_viewport();
}
// Turns the camera and the matrix of Direct3D into what is seen in the mirror.
void set_view(Camera* c) {
    const Matrix& world = c->matrices[Camera::InWorld];
    const Vector &place = world.row[3], &forward = world.row[2], &downward = world.row[1];
    const port::Temporary<Vector> eye, at, up;
    *eye = {place.x, place.y, place.z, 0};
    *at = {forward.x + place.x, forward.y + place.y, forward.z + place.z, 0};
    *up = {0.0f - downward.x, 0.0f - downward.y, 0.0f - downward.z, 0};
    const Mirror* const mirror = c->mirror.get();
    if (!mirror) {
        library::look_at(&c->device_view, &*eye, &*at, &*up);
        return;
    }
    Matrix rotation;
    set_axes(&rotation, mirror->turn);
    rotation.row[3] = {0, 0, 0, 1};
    const port::Temporary<Vector> point, normal, plane;
    const port::Temporary<Matrix> reflection, mirrored;
    *point = {mirror->place.x, mirror->place.y, mirror->place.z, 0};
    *normal = transform(rotation, {0, -1, 0, 0});
    library::plane_from_point_normal(&*plane, &*point, &*normal);
    library::reflect(&*reflection, &*plane);
    library::transform_point(&*at, &*at, &*reflection);
    library::transform_point(&*eye, &*eye, &*reflection);
    library::transform_direction(&*up, &*up, &*reflection);
    library::look_at(&c->device_view, &*eye, &*at, &*up);
    library::multiply(&*mirrored, world, *reflection);
    set_world(c, &*mirrored);
}
void set_fog_of(const Camera* c) {
    enum : uint32_t { FogColour = 34, FogTableMode = 35, FogStart = 36, FogEnd = 37, Linear = 3 };
    uint8_t& states = ref<uint8_t>(original::kPictureStates);
    const float visible = c->fog_far > c->far ? c->far : c->fog_far;
    if (!(c->fog_near >= visible) && ref<addr>(original::kMainCamera) != ref<addr>(original::kDrawingCamera)) states |= 1;
    if (!(states & 1)) {
        device::set_state(device::FogEnable, 0);
        return;
    }
    device::set_state(device::FogEnable, 1);
    device::set_state(FogTableMode, Linear);
    const auto* const colour = reinterpret_cast<const uint8_t*>(&c->fog_color); // red, green, blue, how thick
    device::set_state(FogColour, uint32_t(colour[3]) << 24 | uint32_t(colour[0]) << 16 | uint32_t(colour[1]) << 8 | colour[2]);
    const float thickness = float(colour[3]) * (1 / 255.0f);
    float start = c->fog_near, end;
    if (thickness > 0) end = c->fog_far / thickness;
    else start = end = c->far;
    shader_state()->set_fog(thickness * end);
    device::set_state(FogStart, std::bit_cast<uint32_t>(start));
    device::set_state(FogEnd, std::bit_cast<uint32_t>(end));
}
} // namespace

Camera* next_of_kind(const Camera* c) {
    for (const Link* l = (reinterpret_cast<const PoolLink*>(c) - 1)->next.get(); l; l = l->next.get()) {
        auto* const other = reinterpret_cast<Camera*>(const_cast<PoolLink*>(static_cast<const PoolLink*>(l)) + 1);
        if (other->kind == c->kind) return other;
    }
    return nullptr;
}

void build_view_volume(Camera* c) {
    const int16_t half_down = measure_lens(c);
    volume_in_view(c, half_down);
    volume_in_world(c);
}

void perspective(Matrix* to, float angle, float aspect_of_it, float near, float far) {
    const float depth = far / (near - far);
    const float cot = float(x87(1.0f) / tangent(x87(angle) * 0.5f));
    *to = {{{cot / aspect_of_it, 0, 0, 0}, {0, cot, 0, 0}, {0, 0, depth, -1}, {0, 0, depth * near, 0}}};
}

void set_flat_projection(Camera* c, x87 half_angle, float near, float far) {
    const x87 cot = x87(1.0f) / tangent(half_angle);
    const float across = float(cot / aspect()), down = float(cot);
    const float depth = 1.0f / (near - far);
    c->flat_projection = {{{2.0f / across, 0, 0, 0}, {0, 2.0f / down, 0, 0}, {0, 0, depth, 0}, {0, 0, near * depth, 1}}};
}

int init_camera_views(Camera* c) {
    perspective(&c->projection, float(c->angle) * kRadiansPerUnit, aspect(), kProjectionNear, kProjectionFar);
    set_flat_projection(c, x87(int32_t(c->angle)) * kRadiansPerUnit * 0.5f, kProjectionNear, kProjectionFar);
    c->picture_stretch = ref<float>(original::kPictureStretch);
    c->section = 0;
    c->section_solid = {guest::to_guest(&c->solid[0])};
    c->section_58c = {guest::to_guest(&c->unknown_58c[0])};
    c->section_saturation = {guest::to_guest(&c->saturation[0])};
    c->section_550 = {guest::to_guest(&c->unknown_550[0])};
    c->section_bloom = {guest::to_guest(&c->bloom[0])};
    // What the sections start with; only the first one. What most of these numbers mean is not known.
    const auto number = [](float v) { return std::bit_cast<uint32_t>(v); };
    auto& solid = c->solid[0];
    solid.used = 0;
    solid.data[2] = 0x50ffffff;
    solid.data[6] = number(0);
    solid.data[5] = number(0);
    solid.data[4] = number(1);
    solid.data[3] = number(1);
    auto& fifth = c->unknown_58c[0];
    fifth = {0, {number(100), number(15), number(80), number(20), number(0.2f), number(1), number(0)}};
    auto& third = c->unknown_550[0];
    third.used = 0;
    third.data[0] = number(100);
    Saturation& s = c->saturation[0];
    s.shows = 0;
    s.mode = 0;
    for (int i = 0; i < 4; ++i) s.second[i] = 0xff;
    for (int i = 0; i < 3; ++i) s.first[i] = 0;
    s.first[3] = 0xff;
    for (int i = 0; i < 3; ++i) s.colour[i] = 0xff;
    s.colour[3] = 0x80;
    s.passes = 1;
    s.adds = 1;
    s.only_blurred = 0;
    c->bloom[0].shows = 0;
    create_shadow_pictures(c);
    return 1;
}

int release_camera_pictures(Camera* c) {
    const auto picture = [](Ptr<RenderPicture>& p) {
        if (!p) return;
        start_render_buffers();
        release_picture(p.get());
        p = {};
    };
    for (Ptr<RenderPicture>& p : c->pictures) picture(p);
    picture(c->scene_picture);
    picture(c->smaller_picture);
    picture(c->composed_picture);
    if (c->shadow_depth) {
        start_render_buffers();
        release_depth(c->shadow_depth.get());
        c->shadow_depth = {};
    }
    picture(c->shadow_picture);
    picture(c->unfilled_picture);
    return 1;
}

void create_screen_pictures(Camera* c) {
    constexpr uint32_t kRenderTarget = 1, kColours = 21;
    if (c->scene_picture && ref<uint32_t>(original::kScreenPictureWidth) == ref<uint32_t>(original::kPictureWidth)) return;
    for (Ptr<RenderPicture>* const p : {&c->scene_picture, &c->composed_picture}) { // old ones are not released, as in the original
        start_render_buffers();
        create_picture(ref<uint32_t>(original::kPictureWidth), ref<uint32_t>(original::kPictureHeight), 1, kRenderTarget, kColours, 0, p);
    }
    ref<uint32_t>(original::kScreenPictureWidth) = ref<uint32_t>(original::kPictureWidth);
}

void create_bloom_pictures(Camera* c) {
    constexpr uint32_t kRenderTarget = 1, kColours = 21, kLargest = 0x200;
    if (c->pictures[0]) return;
    const auto make = [](uint32_t width, uint32_t height, Ptr<RenderPicture>* to) {
        start_render_buffers();
        create_picture(width, height, 1, kRenderTarget, kColours, 0, to);
    };
    c->picture_widths[0] = c->picture_heights[0] = kLargest;
    make(c->picture_widths[0], c->picture_heights[0], &c->pictures[0]);
    for (int i = 1; i < 4; ++i) {
        c->picture_widths[i] = c->picture_widths[i - 1] >> 1;
        c->picture_heights[i] = c->picture_heights[i - 1] >> 1;
        make(c->picture_widths[i], c->picture_heights[i], &c->pictures[i]);
    }
    make(c->picture_widths[1], c->picture_heights[1], &c->smaller_picture);
}

namespace {
// The small picture with its depth that shadows are drawn into.
void create_shadow_target(Camera* c) {
    constexpr uint32_t kRenderTarget = 1, kColours = 21, kDepthAndStencil = 75, kSize = 0x100;
    if (c->shadow_depth) return;
    c->shadow_width = c->shadow_height = kSize;
    start_render_buffers();
    create_picture(c->shadow_width, c->shadow_height, 1, kRenderTarget, kColours, 0, &c->shadow_picture);
    start_render_buffers();
    create_depth(c->shadow_width, c->shadow_height, kDepthAndStencil, 0, 0, 1, &c->shadow_depth);
}
} // namespace

void create_shadow_pictures(Camera* c) {
    if (c->kind != Camera::World) return;
    create_screen_pictures(c);
    create_bloom_pictures(c);
    create_shadow_target(c);
}

void shrink_into_shadow_picture() {
    constexpr uint8_t kShadowsOrGlow = 0xa0;             // of kPictureNeeds: there are shadows (0x20), or something glows (0x80)
    constexpr uint32_t kRenderTarget = 1, kColours = 21, kClamp = 3, kPoint = 1, kDisable = 1, kModulate = 4, kTexture = 2, kDiffuse = 0, kCullNone = 1;
    Camera* const c = ptr<Camera>(ref<addr>(original::kDrawnCamera));
    uint32_t wanted = (ref<uint8_t>(original::kPictureNeeds) & kShadowsOrGlow) != 0;
    for (const auto& section : c->unknown_58c) wanted |= section.used;
    if (!wanted) return;

    const addr depth = device::depth_target();
    const device::Size size = device::size_of_surface(depth);
    Ptr<RenderPicture>& full = c->unfilled_picture;
    if (!full || full->width != size.width || full->height != size.height) {
        if (full) {
            start_render_buffers();
            release_picture(full.get());
        }
        start_render_buffers();
        create_picture(size.width, size.height, 1, kRenderTarget, kColours, 0, &full);
    }
    create_shadow_target(c);
    const addr from = full->picture, into = c->shadow_picture->picture;

    const addr small = device::surface_of(into);
    const addr screen = device::target(), screen_depth = device::depth_target();
    device::set_target(small);
    device::set_depth_target(c->shadow_depth->picture);
    device::set_state(device::ColourWrite, 15);
    device::set_state(device::ZEnable, 0);
    device::set_state(device::ZWrite, 0);
    device::set_state(device::AlphaBlend, 0);
    device::set_state(device::AlphaTest, 0);
    device::set_state(device::StencilEnable, 0);
    device::set_state(device::CullMode, kCullNone);
    const auto use_picture = [](uint32_t n, addr picture) {
        if (device::texture(n) != picture || ref<uint8_t>(original::kAlwaysSet)) device::set_texture(n, picture);
    };
    use_picture(0, from);
    for (uint32_t n = 1; n < 4; ++n) use_picture(n, 0);
    shader_state()->use_texture_scale(0, 1);
    device::set_sampler(0, device::AddressU, kClamp);
    device::set_sampler(0, device::AddressV, kClamp);
    device::set_stage(0, device::ColourOperation, kModulate);
    device::set_stage(0, device::ColourArgument1, kTexture);
    device::set_stage(0, device::ColourArgument2, kDiffuse);
    device::set_stage(0, device::AlphaOperation, kModulate);
    device::set_stage(0, device::AlphaArgument1, kTexture);
    device::set_stage(0, device::AlphaArgument2, kDiffuse);
    device::set_sampler(0, device::MinifyFilter, kPoint);
    device::set_sampler(0, device::MagnifyFilter, kPoint);
    device::set_sampler(0, device::MipFilter, kPoint);
    for (uint32_t n = 1; n < 4; ++n) {
        device::set_stage(n, device::ColourOperation, kDisable);
        device::set_stage(n, device::AlphaOperation, kDisable);
    }
    device::set_state(device::DepthBias, 0);

    struct Corner { float x, y, z, w; uint32_t colour; float u, v; };
    const port::Temporary<std::array<Corner, 4>> corners;
    const float right = float(x87(c->shadow_width) - 0.5f), bottom = float(x87(c->shadow_height) - 0.5f);
    *corners = {{{-0.5f, bottom, 0.1f, 1, ~0u, 0, 1}, {-0.5f, -0.5f, 0.1f, 1, ~0u, 0, 0}, {right, bottom, 0.1f, 1, ~0u, 1, 1}, {right, -0.5f, 0.1f, 1, ~0u, 1, 0}}};
    ref<Ptr<MaterialKind>>(ref<addr>(original::kinds::Alpha))->draw(nullptr, 0, 0);
    device::draw(device::Strip, 2, corners->data(), sizeof(Corner));
    // The original leaves out the rest when a word of its frame that it never sets ([esp+0x20] at 0x4ab273) is negative. In the game it
    // is not, or all that follows would be drawn into the small picture; here it is always done.
    device::set_target(screen);
    device::set_depth_target(screen_depth);
    device::release(small);
    device::release(screen);
    device::release(screen_depth);
    use_picture(0, 0);
    device::set_state(device::ZEnable, 1);
    device::set_state(device::ZWrite, 1);
    device::release(depth);
}

void copy_picture_for_effects() {
    constexpr uint8_t kSeenThrough = 0x10, kGlows = 0x80; // bits of kPictureNeeds: glass or water is drawn, or something that glows
    constexpr uint32_t kClamp = 3;                       // D3DTADDRESS_CLAMP
    Camera* const c = ptr<Camera>(ref<addr>(original::kDrawnCamera));
    if (c->mirror) return;
    const uint8_t needs = ref<uint8_t>(original::kPictureNeeds);
    const bool wanted = (needs & kGlows && ref<Ptr<RenderList>>(original::kRenderLists + RenderList::Bright * 4)->count)
        || (needs & kSeenThrough && c->kind == Camera::World);
    uint32_t sections = 0, bloom = 0;
    for (int i = 0; i < 3; ++i) {
        sections |= c->solid[i].used | c->solid[i].data[7] | c->unknown_550[i].used | c->unknown_58c[i].used | c->saturation[i].shows;
        bloom |= c->bloom[i].shows;
    }
    if (!wanted && !sections && !bloom) return;
    create_bloom_pictures(c);
    set_flat_states();
    device::set_state(device::AlphaBlend, 0);
    device::set_state(device::AlphaTest, 0);
    device::set_state(device::ZEnable, 0);
    device::set_state(device::ZWrite, 0);
    device::set_sampler(0, device::AddressU, kClamp);
    device::set_sampler(0, device::AddressV, kClamp);
    const addr screen = device::target(), depth = device::depth_target();
    shader_state()->use_pixel_shader(nullptr);
    // The bloom alone makes do with the three smaller ones.
    for (int i = wanted || sections ? 0 : 1; i < 4; ++i) {
        const addr surface = device::surface_of(c->pictures[i]->picture);
        device::stretch(screen, surface);
        ++ref<uint32_t>(original::kPicturesCopied);      // the original makes names of bitmap files with it, but writes none
        device::release(surface);
    }
    if (device::texture(0) || ref<uint8_t>(original::kAlwaysSet)) device::set_texture(0, 0);
    device::set_target(screen);
    device::set_depth_target(depth);
    device::release(screen);
    device::release(depth);
    forget_material();
}

int forget_sections_of_world_cameras() {
    for (Camera* c = find_camera(Camera::World); c; c = next_of_kind(c)) {
        static_cast<uint32_t*>(c->section_solid.get())[0] = 0;
        static_cast<uint32_t*>(c->section_58c.get())[0] = 0;
        static_cast<uint32_t*>(c->section_550.get())[0] = 0;
        static_cast<uint32_t*>(c->section_saturation.get())[0] = 0;
        static_cast<uint32_t*>(c->section_bloom.get())[0] = 0;
    }
    return 1;
}

int begin_camera_picture(Camera* c) {
    ref<uint32_t>(original::kZeroedEachPicture) = 0;
    ref<Ptr<Camera>>(original::kDrawnCamera) = ptr_to(c);
    update_listed_materials();
    ref<Ptr<Camera>>(original::kPictureCamera) = ptr_to(c);
    ref<float>(original::kDrawnNear) = c->near;
    ref<float>(original::kDrawnFar) = c->far;
    follow_area(c);

    const float near = ref<float>(original::kDrawnNear), far = ref<float>(original::kDrawnFar);
    const float narrowed = float(x87(int32_t(c->angle)) * kRadiansPerUnit * 0.75f); // three quarters of the angle
    perspective(&c->projection, narrowed, aspect(), near, far);
    perspective(&c->square_projection, float(c->angle) * kRadiansPerUnit, 1.0f, near, ref<float>(original::kDrawnFar));
    set_flat_projection(c, x87(narrowed) * 0.5f, near, far);
    build_view_volume(c);
    set_viewport_of(c);
    if (!device::begin_scene()) return 0;
    ref<uint32_t>(original::kInScene) = 1;

    set_view(c);
    ShaderState* const state = shader_state();
    device::set_transform(2 /* D3DTS_VIEW */, &c->device_view);
    for (int i = 0; i < 3; ++i) c->device_view.row[i].w = 0;
    c->device_view.row[3].w = 1;
    state->set_matrix(&c->device_view, 1);
    state->set_matrix(&c->matrices[Camera::InWorld], 2);
    state->set_transform(&c->projection, 3 /* D3DTS_PROJECTION */);
    state->set_depth_range(c->near, c->far);
    Matrix view_projection;
    library::multiply(&view_projection, c->device_view, c->projection);
    ref<Matrix>(original::kViewProjection) = library::transposed(view_projection);
    set_fog_of(c);
    forget_material();
    return 1;
}

void set_viewport_to(const float* area) {
    if (!area || area[2] <= 0 || area[3] <= 0) area = &guest::ptr<const Camera>(guest::ref<guest::addr>(original::kDrawingCamera))->clipped.x;
    device::Viewport v = device::viewport();
    v.x = uint32_t(whole_towards_zero(area[0]));
    v.y = uint32_t(whole_towards_zero(area[1]));
    v.width = uint32_t(whole_towards_zero(area[2]));
    v.height = uint32_t(whole_towards_zero(area[3]));
    device::set_viewport(v);
}
} // namespace xmn::zge
