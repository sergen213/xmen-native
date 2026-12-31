// What the effect "FSFilter" does to the finished picture of all cameras: copy it over itself through a matrix of colours, tinted, or, as
// night vision, make it grey and green, let it glow and put lines over it.
#include "zge/screen_filters.h"
#include "zge/bloom.h"
#include "zge/camera.h"
#include "zge/material.h"
#include "zge/math.h"
#include "zge/original.h"
#include "zge/shader_store.h"
#include "zge/xbox_material.h"
#include <array>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
constexpr addr kSettings = 0x49c5374, kSwitches = 0x49c537a, kCorners = 0x8bcc70;
constexpr uint8_t kFiltered = 0x20;                       // of kSwitches
constexpr uint32_t kMatrixShader = 27, kNightShader = 28; // kinds of the shaders
constexpr uint32_t kMatrixTraits = 0x38;
constexpr uint32_t kWrap = 1, kClamp = 3, kNoFilter = 0, kPointFilter = 1, kLinearFilter = 2;
constexpr uint32_t kDisable = 1, kFirstArgument = 2, kModulate = 4;  // operations of a stage
constexpr uint32_t kDiffuse = 0, kTexture = 2;                       // arguments of a stage
constexpr uint32_t kAdd = 1, kNoCulling = 1;

struct Corner { float x, y, z, w; uint32_t colour; float u, v; };
static_assert(sizeof(Corner) == 0x1c);

void use_texture_if_new(uint32_t stage, addr picture) {
    if (device::texture(stage) != picture || ref<uint8_t>(original::kTexturesLost)) device::set_texture(stage, picture);
}
void addresses(uint32_t stage, uint32_t address) {
    device::set_sampler(stage, device::AddressU, address);
    device::set_sampler(stage, device::AddressV, address);
}
void filters(uint32_t stage, uint32_t filter) {
    device::set_sampler(stage, device::MinifyFilter, filter);
    device::set_sampler(stage, device::MagnifyFilter, filter);
}
void stage_states(uint32_t stage, uint32_t alpha_operation, uint32_t first_alpha) {
    device::set_stage(stage, device::ColourOperation, kModulate);
    device::set_stage(stage, device::ColourArgument1, kTexture);
    device::set_stage(stage, device::ColourArgument2, kDiffuse);
    device::set_stage(stage, device::AlphaOperation, alpha_operation);
    device::set_stage(stage, device::AlphaArgument1, first_alpha);
}
void set_constant(uint32_t n, const Vector& v) {
    const port::Temporary<Vector> room;
    *room = v;
    shader_state()->set_constants(int32_t(n), &*room, 1);
}
void set_pixel_constant(uint32_t n, const Vector& v) {
    const port::Temporary<Vector> room;
    *room = v;
    device::set_pixel_constants(n, &*room, 1);
}
void use_shader_of(uint32_t kind, addr piece) {
    ShaderState* const state = shader_state();
    if (state->use_shader(kind, 0, 1)) return;
    start_shader({kind, 0});
    for (const addr p : {original::piece::pre_0, original::piece::pre_1, original::piece::vertex_3, piece}) append(ptr<ShaderPiece>(ref<addr>(p)));
    store_shader(state, 0, kMatrixTraits);
    state->use_shader(kind, 0, 1);
}
// The corners of a picture of this size in points. The last one lies at depth 1, the others at 0.1, as in the original.
void cover_picture(Corner (&to)[4], uint32_t width, uint32_t height, uint32_t colour) {
    const auto edge = [](uint32_t n) { return float(x87(n) - 0.5f); };
    const float right = edge(width), bottom = edge(height);
    to[0] = {-0.5f, bottom, 0.1f, 1, colour, 0, 1};
    to[1] = {-0.5f, -0.5f, 0.1f, 1, colour, 0, 0};
    to[2] = {right, bottom, 0.1f, 1, colour, 1, 1};
    to[3] = {right, -0.5f, 1.0f, 1, colour, 1, 0};
}
uint32_t colour_of(const float* rgb) {
    const auto byte = [](float v) { return uint32_t(uint8_t(whole_towards_zero(x87(v) * 255.0f))); };
    return 0xff000000 | byte(rgb[0]) << 16 | byte(rgb[1]) << 8 | byte(rgb[2]);
}
} // namespace

// The lines of night vision: a texture of one column, two points light and two dark.
addr night_vision_lines() {
    constexpr addr kLines = 0x4aaf6c0;
    constexpr uint32_t kArgb = 21, kManaged = 1; // D3DFMT_A8R8G8B8, D3DPOOL_MANAGED
    addr& lines = ref<addr>(kLines);
    if (lines) return lines;
    if (device::create_texture(1, 4, 1, 0, kArgb, kManaged, &lines) < 0) original::print_for_debugger(original::kTextureFailedText);
    ++ref<uint32_t>(original::kTexturesMade);
    device::describe_level(lines, 0);
    const device::Rows rows = device::lock_level(lines, 0);
    for (uint32_t i = 0; i < 4; ++i) ref<uint32_t>(rows.first + i * 4) = float(i) * 0.25f < 0.5f ? 0x30303030u : 0u;
    device::unlock_level(lines, 0);
    return lines;
}

void draw_night_vision(Camera* c) {
    constexpr addr kPixels = 0x8b8ab8, kGlowAcross = 0x8bd010, kGlowDown = 0x8bd040; // ShaderPiece*, BlurPoint[4]
    constexpr uint32_t kGlowColour = 0xf0ffffff;
    create_bloom_pictures(c);
    forget_material();
    device::set_state(device::CullMode, kNoCulling);
    blur(c->pictures[1]->picture, false, c->pictures[0]->picture, 4, ptr<const BlurPoint>(kGlowAcross), 2.0f, 2.0f, nullptr, nullptr, 1);
    blur(c->pictures[1]->picture, false, c->pictures[1]->picture, 4, ptr<const BlurPoint>(kGlowDown), 2.0f, 2.0f, nullptr, nullptr, 1);

    device::set_state(device::ColourWrite, 15);
    device::set_state(device::ZEnable, 0);
    device::set_state(device::ZWrite, 0);
    device::set_state(device::AlphaBlend, 0);
    device::set_state(device::AlphaTest, 0);
    device::set_state(device::StencilEnable, 0);
    device::set_state(device::CullMode, kNoCulling);
    device::set_state(device::DepthBias, 0);
    use_texture_if_new(0, c->pictures[0]->picture);
    ShaderState* const state = shader_state();
    set_constant(0, {1, 1, 0, 0});
    addresses(0, kClamp);
    stage_states(0, kModulate, kTexture);
    device::set_stage(0, device::AlphaArgument2, kDiffuse);
    filters(0, kLinearFilter);
    device::set_sampler(0, device::MipFilter, kPointFilter);
    use_texture_if_new(1, c->pictures[1]->picture);
    set_constant(1, {0.5f, 0.5f, 0, 0});
    addresses(1, kClamp);
    stage_states(1, kModulate, kTexture);
    device::set_stage(1, device::AlphaArgument2, kDiffuse);
    filters(1, kLinearFilter);
    device::set_sampler(1, device::MipFilter, kPointFilter);
    use_texture_if_new(2, night_vision_lines());
    set_constant(2, {1.0f, 120.0f, 0, 0}); // the lines 120 times from top to bottom
    addresses(2, kWrap);
    stage_states(2, kModulate, kTexture);
    device::set_stage(2, device::AlphaArgument2, kDiffuse);
    filters(2, kLinearFilter);
    device::set_sampler(2, device::MipFilter, kPointFilter);
    use_texture_if_new(3, 0);
    device::set_stage(3, device::ColourOperation, kDisable);
    device::set_stage(3, device::AlphaOperation, kDisable);
    use_shader_of(kNightShader, original::piece::mtl_FSFilter_ColorMtxNV);
    state->use_pixel_shader(ptr<ShaderPiece>(ref<addr>(kPixels)));
    const float left = c->area.x - 0.5f, top = c->area.y - 0.5f, bottom = c->area.height + c->area.y - 0.5f, right = c->area.width + c->area.x - 0.5f;
    const port::Temporary<std::array<Corner, 4>> corners;
    *corners = {{{left, bottom, 0.1f, 1, kGlowColour, 0, 1}, {left, top, 0.1f, 1, kGlowColour, 0, 0},
                 {right, bottom, 0.1f, 1, kGlowColour, 1, 1}, {right, top, 0.1f, 1, kGlowColour, 1, 0}}};
    device::draw(device::Strip, 2, corners->data(), sizeof(Corner));
    for (uint32_t stage = 0; stage < 3; ++stage) use_texture_if_new(stage, 0);
    device::set_state(device::ZEnable, 1);
    device::set_state(device::ZWrite, 1);
}

void draw_filter() {
    constexpr addr kNightGrey = 0x8b89d8, kMatrix = 0x8b8868, kMatrixWithOffset = 0x8b86d0; // ShaderPiece*
    Camera* const c = ptr<Camera>(ref<addr>(original::kDrawnCamera));
    if (!(ref<uint8_t>(kSwitches) & kFiltered)) return;
    const FilterSettings* const s = ptr<const FilterSettings>(ref<addr>(kSettings));
    if (!s) return;
    addr target = device::back_buffer();

    device::set_state(device::ColourWrite, 15);
    device::set_state(device::ZEnable, 0);
    device::set_state(device::ZWrite, 0);
    device::set_state(device::AlphaTest, 0);
    device::set_state(device::AlphaBlend, 0);
    device::set_state(device::CullMode, kNoCulling);
    device::set_state(device::StencilEnable, 0);
    if (s->look == FilterSettings::NightVision) create_bloom_pictures(c);
    ShaderState* const state = shader_state();
    if (s->look <= FilterSettings::NightVision) {
        use_texture_if_new(0, target); // the original gives the device a surface here
        state->use_texture_scale(0, 1);
        addresses(0, kClamp);
        stage_states(0, kFirstArgument, kDiffuse);
        device::set_stage(0, device::AlphaArgument2, kTexture);
        filters(0, kPointFilter);
        device::set_sampler(0, device::MipFilter, kNoFilter);
        device::set_sampler(0, device::MipBias, 0);
        for (uint32_t stage = 1; stage < 4; ++stage) use_texture_if_new(stage, 0);
    }
    const uint32_t colour = s->look == FilterSettings::Tint ? colour_of(s->tint) : 0xffffffff;
    Corner (&corners)[4] = *reinterpret_cast<Corner(*)[4]>(ptr(ref<addr>(kCorners)));
    if (s->look <= FilterSettings::NightVision) cover_picture(corners, ref<uint32_t>(original::kScreenWidth), ref<uint32_t>(original::kScreenHeight), colour);

    const auto set_identity = [] {
        set_pixel_constant(4, {1, 0, 0, 0});
        set_pixel_constant(5, {0, 1, 0, 0});
        set_pixel_constant(6, {0, 0, 1, 0});
    };
    const auto draw_flat = [] { ref<Ptr<MaterialKind>>(ref<addr>(original::kinds::Alpha))->draw(nullptr, 0, 0); };
    switch (s->look) {
    case FilterSettings::Plain:
    case FilterSettings::Tint: draw_flat(); break;
    case FilterSettings::NightVision:
        draw_flat();
        state->use_pixel_shader(ptr<ShaderPiece>(ref<addr>(kNightGrey)));
        set_pixel_constant(0, {0.299f, 0.38f, 0.34f, 0}); // how light a colour is
        set_pixel_constant(3, {0, 0.1f, 0, 0});           // and green
        set_identity();
        use_shader_of(kMatrixShader, original::piece::mtl_FSFilter_ColorMtx);
        break;
    case FilterSettings::Matrix: {
        draw_flat();
        const Vector& offset = s->colours[0];
        const bool none = offset.x == 0 && offset.y == 0 && offset.z == 0;
        state->use_pixel_shader(ptr<ShaderPiece>(ref<addr>(none ? kMatrix : kMatrixWithOffset)));
        device::set_pixel_constants(0, s->colours, 4);
        set_identity();
        use_shader_of(kMatrixShader, original::piece::mtl_FSFilter_ColorMtx);
        break;
    }
    default: break;
    }

    if (s->look != FilterSettings::NightVision) {
        if (!device::draw(device::Strip, 2, corners, sizeof(Corner))) return;
    } else {
        // Into the first smaller picture, at its size, and from there back over the screen.
        const addr surface = device::surface_of(c->pictures[0]->picture);
        target = device::target();
        const addr depth = device::depth_target();
        device::set_target(surface);
        device::set_depth_target(depth);
        device::release(surface);
        device::set_state(device::AlphaBlend, 0);
        device::set_state(device::BlendOperation, kAdd);
        device::set_state(device::SourceBlend, device::One);
        device::set_state(device::TargetBlend, device::Zero);
        shader_state()->send_viewport();
        filters(0, kLinearFilter);
        cover_picture(corners, c->picture_widths[0], c->picture_heights[0], colour);
        device::draw(device::Strip, 2, corners, sizeof(Corner));
        device::set_target(target);
        device::set_depth_target(depth);
        device::release(target);
        device::release(depth);
        shader_state()->send_viewport();
        draw_night_vision(c);
    }
    use_texture_if_new(0, 0);
    device::set_state(device::ZEnable, 1);
    device::set_state(device::ZWrite, 1);
    shader_state()->use_texture_scale(0, 0);
    shader_state()->use_pixel_shader(nullptr);
    device::release(target); // the back buffer, or a second time what was the target
}
} // namespace xmn::zge
