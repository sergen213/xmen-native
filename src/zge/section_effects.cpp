// What the sections of a camera draw over the picture: blur by motion, the haze of heat and the blur by distance. Each is called once for every
// section that has collected something (renderer.h: draw_sections), with the states of the device as whoever drew last left them.
#include "zge/screen_filters.h"
#include "zge/camera.h"
#include "zge/library_math.h"
#include "zge/material.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/shader_store.h"
#include "zge/xbox_material.h"
#include <array>
#include <bit>
#include <cstdio>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
constexpr uint32_t kFilterShader = 29, kMotionBlurVertices = 0, kHeatHazeShader = 26, kDepthShader = 25;
constexpr uint32_t kWrap = 1, kClamp = 3, kPointFilter = 1, kLinearFilter = 2;           // of textures
constexpr uint32_t kDisable = 1, kFirstArgument = 2, kSecondArgument = 3, kModulate = 4; // operations of a stage
constexpr uint32_t kDiffuse = 0, kTexture = 2;                                           // arguments of a stage
constexpr uint32_t kBumpMatrix00 = 7, kBumpMatrix01 = 8, kBumpMatrix10 = 9, kBumpMatrix11 = 10;
constexpr uint32_t kColourWriteAll = 15, kAdd = 1, kSourceColour = 3, kNoCulling = 1, kCullCounterClockwise = 3;
constexpr uint32_t kColourOfQuads = 0x80ffffff;

struct Corner { float x, y, z, w; uint32_t colour; float u, v; };
static_assert(sizeof(Corner) == 0x1c);
template <class R, class... A> R windows_call(addr import, A... args) { return port::Original<R(A...)>::call(ref<addr>(import), port::Convention::Stdcall, args...); }

Camera* drawn_camera() { return ptr<Camera>(ref<addr>(original::kDrawnCamera)); }
void use_texture_if_new(uint32_t stage, addr picture) {
    if (device::texture(stage) != picture || ref<uint8_t>(original::kTexturesLost)) device::set_texture(stage, picture);
}
void sample(uint32_t stage, uint32_t address, uint32_t filter) {
    device::set_sampler(stage, device::AddressU, address);
    device::set_sampler(stage, device::AddressV, address);
    device::set_sampler(stage, device::MinifyFilter, filter);
    device::set_sampler(stage, device::MagnifyFilter, filter);
}
// The corners of the whole area of the camera, with the whole texture on it.
void cover_area(const Camera* c, Corner (&to)[4], float z, uint32_t colour, float u0, float v0, float u1, float v1) {
    const float left = c->area.x - 0.5f, top = c->area.y - 0.5f, bottom = c->area.height + c->area.y - 0.5f, right = c->area.width + c->area.x - 0.5f;
    to[0] = {left, bottom, z, 1, colour, u0, v1};
    to[1] = {left, top, z, 1, colour, u0, v0};
    to[2] = {right, bottom, z, 1, colour, u1, v1};
    to[3] = {right, top, z, 1, colour, u1, v0};
}
// What the haze of heat and the blur by distance set alike, up to the picture of the shadows in the first texture.
void set_distortion_states(const Camera* c) {
    forget_material();
    device::set_state(device::ZEnable, 0);
    device::set_state(device::ZWrite, 0);
    device::set_state(device::AlphaTest, 1);
    device::set_state(device::AlphaBlend, 1);
    device::set_state(device::AlphaReference, 1);
    device::set_state(device::AlphaFunction, device::Greater);
    device::set_state(device::BlendOperation, kAdd);
    device::set_state(device::SourceBlend, device::SourceAlpha);
    device::set_state(device::TargetBlend, device::InverseSourceAlpha);
    device::set_state(device::CullMode, kCullCounterClockwise);
    device::set_stage(0, device::ColourOperation, kModulate);
    device::set_stage(0, device::ColourArgument1, kTexture);
    device::set_stage(0, device::ColourArgument2, kDiffuse);
    device::set_stage(0, device::AlphaOperation, kFirstArgument);
    device::set_stage(0, device::AlphaArgument1, kDiffuse);
    device::set_stage(0, device::AlphaArgument2, kTexture);
    ShaderState* const state = shader_state();
    state->use_texture_scale(0, 0);
    use_texture_if_new(0, c->shadow_picture->picture);
    state->use_texture_scale(1, 0);
}
// Draws the corners with the shader of this kind, which `make` writes the first time, and the pixel shader; afterwards the device is as new.
void draw_distortion(uint32_t kind, void (*make)(uint32_t, uint32_t), addr pixel_piece, const Corner* corners, bool culls) {
    ShaderState* const state = shader_state();
    if (!state->use_shader(kind, 0, 1)) {
        make(kind, 0);
        state->use_shader(kind, 0, 1);
    }
    state->use_pixel_shader(ptr<ShaderPiece>(ref<addr>(pixel_piece)));
    if (culls) device::set_state(device::CullMode, kCullCounterClockwise);
    if (!device::draw(device::Strip, 2, corners, sizeof(Corner))) return;
    forget_material();
    device::forget_states();
    shader_state()->use_pixel_shader(nullptr);
}
void write_distortion_shader(uint32_t kind, uint32_t vertices, addr piece) {
    start_shader({kind, vertices});
    for (const addr p : {original::piece::pre_0, original::piece::pre_1, original::piece::vertex_3, piece}) append(ptr<ShaderPiece>(ref<addr>(p)));
    store_shader(shader_state(), 0, 8);
}
// The vertex buffer of one row of texels that a CreateTexture makes; a message if it cannot.
void create_table_texture(uint32_t width, uint32_t height, addr* to) {
    constexpr uint32_t kAlphaOnly = 28, kManaged = 1; // D3DFMT_A8, D3DPOOL_MANAGED
    if (device::create_texture(width, height, 1, 0, kAlphaOnly, kManaged, to) < 0) original::print_for_debugger(original::kTextureFailedText);
    ++ref<uint32_t>(original::kTexturesMade);
}
// Where a distance in front of the camera lands in the depths of its picture.
float depth_at(const Camera* c, float distance) {
    const port::Temporary<Vector> from, to;
    *from = {0, 0, 0 - distance, 1};
    library::transform(&*to, &*from, &c->projection);
    return to->z / to->w;
}

constexpr addr kPattern = 0x4aaf6a4;                  // of PackedResources*, 0: not yet loaded
} // namespace

struct PackedResources {                              // XDK: CXBPackedResource
    addr header;                                      // the file's description of what it holds
    uint32_t header_bytes;
    addr memory;                                      // and what it holds
    uint32_t memory_bytes;
    uint32_t unknown_10, unknown_14;
};
static_assert(sizeof(PackedResources) == 0x18);

int32_t find_media_file(const char* name, char* to) {
    constexpr uint32_t kGenericRead = 0x80000000, kShareRead = 1, kOpenExisting = 3;
    size_t i = 0;
    do to[i] = name[i]; while (name[i++]);
    const addr file = windows_call<addr>(original::kCreateFile, to, kGenericRead, kShareRead, 0u, kOpenExisting, 0u, 0u);
    if (file == ~0u) {
        const port::Temporary<std::array<char, 80>> text;
        std::snprintf(text->data(), text->size(), "XBUtil_FindMediaFile(): Could not find file [%s]\n", name);
        original::print_for_debugger(guest::to_guest(text->data()));
        return int32_t(0x82000004);
    }
    windows_call<int>(original::kCloseHandle, file);
    return 0;
}
int32_t load_packed_resources(PackedResources* r, const char* name, uint32_t first, uint32_t second) {
    constexpr uint32_t kGenericRead = 0x80000000, kShareRead = 1, kOpenExisting = 3, kReadOnly = 1, kMagic = 0x30525058; // "XPR0"
    constexpr int32_t kFailed = int32_t(0x80004005), kBadArgument = int32_t(0x80070057);
    const port::Temporary<std::array<char, 0x200>> path;
    if (find_media_file(name, path->data()) < 0) return kFailed;
    const addr file = windows_call<addr>(original::kCreateFile, path->data(), kGenericRead, kShareRead, 0u, kOpenExisting, kReadOnly, 0u);
    if (file == ~0u) return kFailed;
    struct Start { uint32_t magic, file_bytes, header_end; };
    const port::Temporary<Start> start;
    const port::Temporary<uint32_t> got;
    windows_call<int>(original::kReadFile, file, &*start, uint32_t(sizeof(Start)), &*got, 0u);
    if (start->magic != kMagic) {
        windows_call<int>(original::kCloseHandle, file);
        return kBadArgument;
    }
    r->header_bytes = start->header_end - uint32_t(sizeof(Start));
    r->memory_bytes = start->file_bytes - start->header_end;
    r->header = guest::to_guest(operator_new(start->header_end - uint32_t(sizeof(Start))));
    Heap& heap = engine_heap();
    r->memory = guest::to_guest(r->memory_bytes ? heap.allocate(16, r->memory_bytes) : nullptr);
    windows_call<int>(original::kReadFile, file, ptr(r->header), r->header_bytes, &*got, 0u);
    windows_call<int>(original::kReadFile, file, ptr(r->memory), r->memory_bytes, &*got, 0u);
    windows_call<int>(original::kCloseHandle, file);
    r->unknown_10 = second;
    r->unknown_14 = first;
    return 0;
}
// The part of the pattern's description this many bytes in; loads it the first time. The original gives it to the device as a texture.
addr heat_haze_pattern(uint32_t offset) {
    if (!ref<addr>(kPattern)) {
        auto* const r = static_cast<PackedResources*>(engine_heap().allocate(16, sizeof(PackedResources)));
        if (r) *r = {};
        ref<addr>(kPattern) = guest::to_guest(r);
        const port::Temporary<std::array<char, 0x80>> name;
        std::snprintf(name->data(), name->size(), "%s%s", ptr<const char>(original::kPictureFolder), "implicit.xpr");
        load_packed_resources(r, name->data(), 2, 0);
    }
    return ptr<PackedResources>(ref<addr>(kPattern))->header + offset;
}

void make_heat_haze_picture(Camera* c) {
    HeatHaze& h = *static_cast<HeatHaze*>(c->section_heat_haze.get());
    const float at = depth_at(c, h.strength - h.strength * 0.15f); // the original also asks for 1.5 times the distance, and uses it not
    if (c->far == h.far && at == h.at && h.map) return;
    h.at = at;
    h.far = c->far;
    if (!h.map) create_table_texture(0x200, 0x40, &h.map); // nothing fills it
}
void make_depth_of_field_pictures(Camera* c) {
    DepthOfField& d = *static_cast<DepthOfField*>(c->section_depth_of_field.get());
    // Half the depth of the sharp range around its middle; the original also transforms two points further out and uses neither.
    const float far_edge = depth_at(c, d.focus[1] * 0.5f + d.focus[0]);
    const float near_edge = depth_at(c, d.focus[0] - d.focus[1] * 0.5f);
    d.focus[2] = near_edge;
    d.focus[3] = far_edge;
    if (!d.map) create_table_texture(0x100, 1, &d.map); // nothing fills it
}

void create_heat_haze_shader(uint32_t kind, uint32_t vertices) { write_distortion_shader(kind, vertices, original::piece::mtl_FSHeatHaze); }
void create_depth_of_field_shader(uint32_t kind, uint32_t vertices) { write_distortion_shader(kind, vertices, original::piece::mtl_DepthOfField); }

void draw_motion_blur(uint32_t second) {
    Camera* const c = drawn_camera();
    MotionBlur& b = *static_cast<MotionBlur*>(c->section_motion_blur.get());
    if (!(second ? b.second_used : b.used)) return;
    if (b.changed) { // the pictures of the frames before are not of this blur yet
        --b.changed;
        return;
    }
    const uint32_t colour = second ? b.second_colour : b.colour;
    const float* const n = second ? b.second_numbers : b.numbers;
    // The part of the picture before that lands on the area: its middle is (n[2], n[3]) and its size 1 / (n[0], n[1]).
    const float u = (n[2] + 1.0f) * 0.5f, across = 0.5f / n[0], v = (n[3] + 1.0f) * 0.5f, down = 0.5f / n[1];
    const float u0 = u - across, u1 = u + across, v0 = v - down, v1 = v + down;

    device::set_state(device::ColourWrite, kColourWriteAll);
    device::set_state(device::ZEnable, 0);
    device::set_state(device::ZWrite, 0);
    device::set_state(device::AlphaBlend, 1);
    device::set_state(device::AlphaTest, 0);
    device::set_state(device::BlendOperation, kAdd);
    device::set_state(device::SourceBlend, second ? kSourceColour : uint32_t(device::SourceAlpha));
    device::set_state(device::TargetBlend, second ? device::One : device::InverseSourceAlpha);
    device::set_state(device::CullMode, kNoCulling);
    use_texture_if_new(0, c->pictures[second ? 1 : 0]->picture);
    for (uint32_t stage = 1; stage < 4; ++stage) use_texture_if_new(stage, 0);
    shader_state()->use_texture_scale(0, 0);
    device::set_sampler(0, device::AddressU, kClamp);
    device::set_sampler(0, device::AddressV, kClamp);
    device::set_stage(0, device::ColourOperation, kModulate);
    device::set_stage(0, device::ColourArgument1, kTexture);
    device::set_stage(0, device::ColourArgument2, kDiffuse);
    device::set_stage(0, device::AlphaOperation, kSecondArgument);
    device::set_stage(0, device::AlphaArgument1, kTexture);
    device::set_stage(0, device::AlphaArgument2, kDiffuse);
    device::set_sampler(0, device::MinifyFilter, kLinearFilter);
    device::set_sampler(0, device::MagnifyFilter, kLinearFilter);
    device::set_sampler(0, device::MipFilter, kPointFilter);
    for (uint32_t stage = 1; stage < 4; ++stage) {
        device::set_stage(stage, device::ColourOperation, kDisable);
        device::set_stage(stage, device::AlphaOperation, kDisable);
    }
    device::set_state(device::DepthBias, 0);
    const port::Temporary<std::array<Corner, 4>> corners;
    cover_area(c, *reinterpret_cast<Corner(*)[4]>(corners->data()), 0.1f, colour, u0, v0, u1, v1);
    ref<Ptr<MaterialKind>>(ref<addr>(original::kinds::Alpha))->draw(nullptr, kMotionBlurVertices, 0);
    if (!device::draw(device::Strip, 2, corners->data(), sizeof(Corner))) return;
    use_texture_if_new(0, 0);
    device::set_state(device::ZEnable, 1);
    device::set_state(device::ZWrite, 1);
}

void draw_heat_haze(uint32_t) {
    constexpr addr kPixelPiece = 0x8b8344, kCorners = 0x8bcc68;
    constexpr float kBump = 0.017578125f, kDistance = 3.0f;
    Camera* const c = drawn_camera();
    HeatHaze& h = *static_cast<HeatHaze*>(c->section_heat_haze.get());
    if (!h.used) return;
    if (!(c->far == h.far) || !h.map) make_heat_haze_picture(c);
    set_distortion_states(c);
    ShaderState* const state = shader_state();
    use_texture_if_new(1, h.map);
    const addr pattern = heat_haze_pattern(0);
    use_texture_if_new(2, pattern);
    state->use_texture_scale(2, 0);
    use_texture_if_new(3, c->pictures[0]->picture);
    state->use_texture_scale(3, 0);
    for (uint32_t stage = 0; stage < 2; ++stage) {
        sample(stage, kClamp, kLinearFilter);
        device::set_sampler(stage, device::MipBias, 0);
    }
    device::set_sampler(3, device::MinifyFilter, kLinearFilter);
    device::set_sampler(3, device::MagnifyFilter, kLinearFilter);
    device::set_sampler(3, device::MipFilter, kPointFilter);
    device::set_sampler(3, device::AddressU, kClamp);
    device::set_sampler(3, device::AddressV, kClamp);
    device::set_sampler(3, device::AddressW, kClamp);
    device::set_stage(3, device::ColourOperation, kModulate);
    device::set_stage(3, device::ColourArgument1, kTexture);
    device::set_stage(3, device::ColourArgument2, kDiffuse);
    device::set_stage(3, device::AlphaOperation, kSecondArgument);
    device::set_stage(3, device::AlphaArgument1, kTexture);
    device::set_stage(3, device::AlphaArgument2, kDiffuse);
    device::set_stage(3, kBumpMatrix00, std::bit_cast<uint32_t>(kBump));
    device::set_stage(3, kBumpMatrix01, 0);
    device::set_stage(3, kBumpMatrix10, 0);
    device::set_stage(3, kBumpMatrix11, std::bit_cast<uint32_t>(kBump));
    device::set_sampler(2, device::MinifyFilter, kLinearFilter);
    device::set_sampler(2, device::MagnifyFilter, kLinearFilter);
    device::set_sampler(2, device::MipFilter, kPointFilter);
    device::set_sampler(2, device::AddressU, kWrap);
    device::set_sampler(2, device::AddressV, kWrap);
    device::set_sampler(2, device::AddressW, kWrap);

    const port::Temporary<Vector> place;
    *place = {c->area.x, c->area.y, kDistance, 0};
    state->set_constants(0, &*place, 1);
    auto& corners = *reinterpret_cast<Corner(*)[4]>(ptr(ref<addr>(kCorners)));
    cover_area(c, corners, 1.0f, kColourOfQuads, 0, 0, 1, 1);
    draw_distortion(kHeatHazeShader, create_heat_haze_shader, kPixelPiece, corners, true);
}

void draw_depth_of_field(uint32_t) {
    constexpr addr kPixelPiece = 0x8b6fac, kCorners = 0x8bcc6c, kWanted = 0x838574; // kWanted: a byte, the option of the game
    if (!ref<uint8_t>(kWanted)) return;
    Camera* const c = drawn_camera();
    DepthOfField& d = *static_cast<DepthOfField*>(c->section_depth_of_field.get());
    if (!d.used) return;
    if (!d.map) make_depth_of_field_pictures(c);
    set_distortion_states(c);
    ShaderState* const state = shader_state();
    use_texture_if_new(1, d.map);
    state->use_texture_scale(2, 0);
    use_texture_if_new(2, c->pictures[1]->picture);
    for (uint32_t stage = 0; stage < 4; ++stage) {
        sample(stage, kClamp, kLinearFilter);
        device::set_sampler(stage, device::MipBias, 0);
    }
    const port::Temporary<Vector> constant;
    *constant = {1, 0, 0, 0};
    state->set_constants(0, &*constant, 1);
    auto& corners = *reinterpret_cast<Corner(*)[4]>(ptr(ref<addr>(kCorners)));
    cover_area(c, corners, 1.0f, kColourOfQuads, 0, 0, 1, 1);
    draw_distortion(kDepthShader, create_depth_of_field_shader, kPixelPiece, corners, false);
}
} // namespace xmn::zge
