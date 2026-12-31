#include "zge/screen.h"
#include "zge/bitmap_font.h"
#include "zge/camera.h"
#include "zge/device.h"
#include "zge/emitter.h"
#include "zge/frame.h"
#include "zge/frame_timers.h"
#include "zge/material.h"
#include "zge/memory.h"
#include "zge/mirrors.h"
#include "zge/original.h"
#include "zge/render_list.h"
#include "zge/renderer.h"
#include "zge/scene_objects.h"
#include "zge/scene_view.h"
#include "zge/shader_state.h"
#include "zge/shader_store.h"
#include "zge/shadow.h"
#include "zge/xbox_material.h"

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
struct VideoMode { uint32_t width, height, unknown_08, widescreen, unknown_10; }; // one of four that the program knows
static_assert(sizeof(VideoMode) == 0x14);
struct PresentParameters {                              // D3DPRESENT_PARAMETERS
    uint32_t width, height, format, buffers, samples, quality, swap_effect, window, windowed, has_depth, depth_format, flags, refresh_rate, interval;
};
static_assert(sizeof(PresentParameters) == 0x38);
constexpr uint32_t kColourFormat = 22, kDepthFormat = 75, kDiscard = 1; // D3DFMT_X8R8G8B8, D3DFMT_D24S8, D3DSWAPEFFECT_DISCARD
constexpr uint32_t kWireframe = 2, kSolid = 3;          // D3DFILLMODE
constexpr uint32_t kAllTargets = device::Colour | device::Depth | device::Stencil;
constexpr uint32_t kPrintScreen = 0xb7;                 // DirectInput's number of the key

// Bits of the byte at kPictureNeeds, beside those of camera_picture.cpp.
constexpr uint8_t kClearTwice = 1, kShows = 2, kHasShadows = 0x20, kClearsStencil = 0x40;
// Bits of the byte at kPictureStates.
constexpr uint8_t kFogMayBeOff = 1, kMirrorModelsDrawn = 0x10, kEffectAfterCameras = 0x20, kWireframeWanted = 0x40;

template <class R, class... A> R windows(addr import, A... args) { return port::Original<R(A...)>::call(ref<addr>(import), port::Convention::Stdcall, args...); }
void set(addr to, float v) { ref<float>(to) = v; }
void set_three(addr first, float a, float b, float c) { set(first, a), set(first + 4, b), set(first + 8, c); }
RenderList* list(RenderList::Number n) { return ref<Ptr<RenderList>>(original::kRenderLists + n * 4).get(); }
enum ListSlot : uint32_t { Draw = 3, Clear = 4, Count = 5 };
void draw(RenderList::Number n) { port::virtual_call<void>(list(n), Draw); }
uint32_t count_of(RenderList::Number n) { return port::virtual_call<uint32_t>(list(n), Count); }
Ptr<Camera>& camera_at(addr a) { return ref<Ptr<Camera>>(a); }
// The camera's background: red, green and blue in the low three bytes.
uint32_t background_of(const Camera* c) { return (c->background & 0xff) << 16 | (c->background & 0xff00) | (c->background >> 16 & 0xff); }
void reset_device_states() {                            // nothing is remembered, and the shader constant of two numbers is as usual
    shader_state()->forget_shader();
    device::forget_states();
    shader_state()->set_numbers_77(1, 1);
}
void time_is_taken() {                                  // the original reads the clock here and does nothing with it
    const port::Temporary<Ticks> ticks;
    windows<int>(original::kQueryCounter, &*ticks);
}
} // namespace

int start_device() {
    set_three(original::kPicture, 0.9f, 1.0f, 0.95f);
    set_three(original::kPictureOfLevel, 1, 1, 1);
    start_shaders();
    const uint32_t width = ref<uint32_t>(original::kDesktopWidth), height = ref<uint32_t>(original::kDesktopHeight);
    set(original::kScreenSizeFloats, float(width));
    set(original::kScreenSizeFloats + 4, float(height));
    ref<uint32_t>(original::kDesktopCopy) = width;
    ref<uint32_t>(original::kDesktopCopy + 4) = height;
    ref<uint8_t>(original::kPictureNeeds) = uint8_t((ref<uint8_t>(original::kPictureNeeds) & 0xef) | kShows);
    ref<Matrix>(original::kNoMovement) = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    set_three(original::kUsualNumbers, 0.1f, 200.0f, 512.0f);
    ref<uint32_t>(original::kClearColour) = 0;
    ref<uint8_t>(original::kPictureStates) &= 0xfd;
    ref<uint32_t>(original::kBitsPerPixel) = 32;
    ref<uint32_t>(original::kInScene) = 0;
    ref<uint8_t>(original::kPictureFlags) = 0;
    struct Made { RenderList::Number number; uint32_t buckets; addr draw; };
    static constexpr Made kLists[] = {
        {RenderList::Plain, 0x80, original::kDrawBucket},       {RenderList::MixedLater, 8, original::kDrawBucket},
        {RenderList::Jointed, 0x40, original::kDrawBucket},     {RenderList::SeeThrough, 0x10, original::kDrawBucketAhead},
        {RenderList::Bright, 0x10, original::kDrawBucket},      {RenderList::Mixed, 0x100, original::kDrawBucketAhead},
        {RenderList::Shadows, 1, original::kDrawShadowedBucket}, {RenderList::Single, 1, original::kDrawSingleBucket},
        {RenderList::Flat, 0x10, original::kDrawFlatBucket},    {RenderList::Late, 1, original::kDrawBucket},
        {RenderList::Last, 2, original::kDrawBucket},
    };
    for (const Made& made : kLists) {
        auto* const l = static_cast<RenderList*>(engine_heap().allocate(16, sizeof(RenderList)));
        ref<Ptr<RenderList>>(original::kRenderLists + made.number * 4) = ptr_to(l ? l->create(made.buckets, made.draw, 0) : nullptr);
    }
    ref<uint32_t>(original::kAlertEvent) = windows<uint32_t>(original::kCreateEvent, 0u, 0u, 0u, 0u);
    create_blend_shader();
    set_three(original::kPictureTuning, 0.9f, 1.0f, 0.95f);
    send_brightness();
    return 1;
}
void set_screen_mode(uint32_t, uint32_t, uint32_t) {
    const uint32_t width = ref<uint32_t>(original::kPictureWidth), height = ref<uint32_t>(original::kPictureHeight);
    ref<uint32_t>(original::kScreenWidth) = width;
    ref<uint32_t>(original::kScreenHeight) = height;
    set(original::kLensNumbers, 1.0f);
    set(original::kLensNumbers + 4, float(int32_t(width)) / float(int32_t(height)));
    set(original::kScreenSizeFloats, float(width));
    set(original::kScreenSizeFloats + 4, float(height));
    ref<float>(original::kPictureStretch) = ref<float>(original::kLensNumbers + 4);
    if (ref<uint8_t>(original::kKeepsDevice)) return;

    set(original::kScreenRate, 60.0f);
    // The last of the four modes that is neither 1280 nor 1920 wide.
    const VideoMode* mode = nullptr;
    for (uint32_t i = 0; i < 4; ++i) {
        const VideoMode* const m = ptr<const VideoMode>(original::kVideoModes) + i;
        if (m->width != 1280 && m->width != 1920) mode = m;
    }
    ref<uint8_t>(original::kPictureNeeds) |= kClearTwice;
    ref<uint32_t>(original::kScreenWidth) = mode->width;
    ref<uint32_t>(original::kScreenHeight) = mode->height;
    ref<addr>(original::kVideoMode) = guest::to_guest(mode);
    const port::Temporary<PresentParameters> wanted;
    *wanted = {};
    wanted->width = mode->width;
    wanted->height = mode->height;
    wanted->format = kColourFormat;
    wanted->buffers = 2;
    wanted->swap_effect = kDiscard;
    wanted->has_depth = 1;
    wanted->depth_format = kDepthFormat;
    set(original::kPictureStretch, mode->width == 640 ? 0.909090936f : 1.0f);
    static const float kNarrow = 0.75f, kWide = 0.5625f;
    const x87 shape = x87(mode->width) / x87(mode->height) * (mode->widescreen ? kWide : kNarrow);
    set(original::kLensNumbers, 1.0f);
    set(original::kLensNumbers + 4, mode->widescreen ? 1.77777779f : 1.33333337f);
    set(original::kPictureStretch, float(x87(ref<float>(original::kPictureStretch)) / shape));
    if (!device::reset(&*wanted)) return;
    send_brightness();
    set(original::kScreenSizeFloats, float(mode->width));
    set(original::kScreenSizeFloats + 4, float(mode->height));
}
int end_device() {
    if (addr& blend = ref<addr>(original::kBlendShader)) {
        device::release(blend);
        blend = 0;
    }
    if (ShaderState* const state = shader_state()) {
        end_shaders(state);
        operator_delete(state);
        ref<addr>(original::kDrawState) = 0;
    }
    windows<int>(original::kCloseHandle, ref<uint32_t>(original::kAlertEvent));
    if (const addr window = ref<addr>(original::kPointerWindow)) {
        ptr<BitmapFont>(window + 0x4c)->clear();
        original::destruct_pointer_window(window);
        original::c_free(ptr(window));
    }
    if (const addr pointer = ref<addr>(original::kPointerOfMenus)) port::virtual_call<void>(ptr(pointer), 0, 1u);
    return 1;
}

void update_listed_materials() {
    if (const Pool* const changing = ref<Ptr<Pool>>(original::kChangingMaterials).get())
        for (const Link* l = changing->used.first.get(); l; l = l->next.get())
            update_material(reinterpret_cast<const MaterialChanges*>(static_cast<const PoolLink*>(l) + 1)->material.get(), nullptr);
    windows<uint32_t>(original::kWaitForObjectAlertable, ref<uint32_t>(original::kAlertEvent), 0u, 1u);
    original::reset_depth_sort();
}

void draw_scene_lists() {
    Camera* const c = camera_at(original::kDrawnCamera).get();
    ref<uint8_t>(original::kPictureNeeds) &= 0x0f;
    ref<uint8_t>(original::kListsAreDrawn) |= 1;
    draw_level();
    if (ref<uint8_t>(original::kPictureStates) & kWireframeWanted) device::set_state(device::FillMode, kWireframe);
    draw(RenderList::Plain);
    const auto draw_sorted = [](void (*sorted)()) {
        if (!ref<uint32_t>(original::kDropsSorted)) return sorted();
        ref<uint32_t>(original::kSortedKindsCount) = 0;
        ref<uint32_t>(original::kSortedCount) = 0;
    };
    draw_sorted(draw_sorted_groups);
    shader_state()->use_texture_scale(0xff, 1);
    for (uint32_t i = 0; i < 4; ++i) ref<uint32_t>(original::kBoundTextures + i * 4) = ~0u;
    forget_material();
    device::set_state(device::DepthBias, 0);
    draw(RenderList::Mixed);
    draw(RenderList::Flat);
    ref<uint8_t>(original::kListsAreDrawn) &= 0xfe;
    draw_sorted(draw_sorted_kinds);
    if (count_of(RenderList::Shadows)) ref<uint8_t>(original::kPictureNeeds) |= kHasShadows;
    forget_material();
    use_material(0, ref<Ptr<Material>>(original::kNoTexture).get(), 0, 0, 0xff);
    shrink_into_shadow_picture();
    forget_material();
    if (ref<uint8_t>(original::kShadowsWanted)) draw_shadows(c);
    draw(RenderList::Jointed);
    draw(RenderList::SeeThrough);
    draw(RenderList::MixedLater);
    run_frame_list(1);
    run_frame_list(2);
    if (!ref<uint32_t>(original::kDrawsAlways)) original::step_unseen_emitters();
    if (const addr depths = ref<addr>(original::kDepthTables)) visit_by_depth(ptr<const DepthTable>(depths), {original::kDrawByDepth});
    if (count_of(RenderList::Single)) {
        if (ref<uint8_t>(original::kPictureNeeds) & kClearsStencil) device::clear(device::Stencil, 0);
        draw(RenderList::Single);
    }
    if (count_of(RenderList::Last)) {
        device::clear(device::Depth, 0);
        draw(RenderList::Last);
    }
    if (ref<uint8_t>(original::kPictureStates) & kWireframeWanted) device::set_state(device::FillMode, kSolid);
    if (ref<uint8_t>(original::kPictureStates) & kFogMayBeOff) device::set_state(device::FogEnable, 0);

    if (c->mirror) port::virtual_call<void>(list(RenderList::Late), Clear);
    else {
        // What the sections of the camera (near to far) have collected, kind by kind.
        create_bloom_pictures(c);
        draw_sections(c, original::kDrawMotionBlur, &c->motion_blur, 0x38, 0);
        draw_sections(c, original::kDrawMotionBlur, &c->motion_blur, 0x38, 1);
        copy_picture_for_effects();
        draw(RenderList::Late);
        draw_sections(c, original::kDrawHeatHaze, &c->heat_haze, 0x14, 0);
        draw_sections(c, original::kDrawDepthOfField, &c->depth_of_field, 0x20, 0);
        draw_sections(c, original::kDrawSaturation, &c->saturation, 0x24, guest::to_guest(c));
        if (!ref<uint8_t>(original::kNoBloom)) draw_sections(c, original::kDrawBloom, &c->bloom, 0x14, guest::to_guest(c));
    }
    for (uint32_t i = 0; i <= RenderList::Last; ++i)
        if (RenderList* const l = list(RenderList::Number(i))) port::virtual_call<void>(l, Clear);
    end_frame_timers(ptr<FrameTimers>(original::kFrameTimers));
}

int draw_camera_picture(Camera* c, uint32_t clears, addr target, const Matrix* view, uint32_t unstretched) {
    camera_at(original::kDrawnCamera) = ptr_to(c);
    if (clears & 1) {
        const auto x = uint32_t(int32_t(c->clipped.x)), y = uint32_t(int32_t(c->clipped.y));
        const device::Rectangle area{int32_t(x), int32_t(y), int32_t(x + uint32_t(int32_t(c->clipped.width))), int32_t(y + uint32_t(int32_t(c->clipped.height)))};
        if (!device::clear_area(area, kAllTargets, background_of(c))) return 0;
    }
    if (clears & 2 && !device::clear(kAllTargets, background_of(c))) return 0;

    device::Description size{};
    addr old_target = 0, old_depth = 0;
    uint32_t screen_width = 0, screen_height = 0;
    float stretch = 0;
    if (target) {
        size = device::describe_surface(target);
        screen_width = ref<uint32_t>(original::kScreenWidth);
        screen_height = ref<uint32_t>(original::kScreenHeight);
        stretch = c->picture_stretch;
        if (unstretched) c->picture_stretch = 1.0f;
        old_target = device::target();
        old_depth = device::depth_target();
        if (!device::clear(device::Depth | device::Stencil, 0)) return 0;
        device::set_target(target);
        device::set_depth_target(old_depth);
        if (!device::clear(device::Colour, 0)) return 0;
        ref<uint32_t>(original::kScreenWidth) = size.width;
        ref<uint32_t>(original::kScreenHeight) = size.height;
    }
    c->derived |= 1u << Camera::InWorld;
    // The number of cameras that looked since the current one did.
    uint32_t& look = ref<uint32_t>(original::kLookIndex);
    if (camera_at(original::kCurrentCamera).get() == c) look = ~0u;
    camera_at(original::kDrawingCamera) = ptr_to(c);
    ++look;
    const Matrix in_world = c->matrices[Camera::InWorld];
    begin_camera_picture(c);
    if (target) device::set_viewport({0, 0, size.width, size.height, 0, 1});
    Matrix device_view{};
    if (view) {
        device_view = c->device_view;
        c->matrices[Camera::InWorld] = *view;
        shader_state()->set_transform(&c->matrices[Camera::InWorld], 2 /* D3DTS_VIEW */);
        shader_state()->set_matrix(&c->matrices[Camera::InWorld], ShaderState::Camera);
    }
    shader_state()->forget_shader();
    device::forget_states();
    if (!c->mirror) note_mirrors_in_sight(c);
    if (ref<uint8_t>(original::kPictureStates) & kMirrorModelsDrawn)
        for (uint32_t i = 0; i < ref<uint32_t>(original::kMirrorModelCount); ++i)
            if (ref<uint8_t>(original::kMirrorModelShown + i)) put_into_lists(ptr<GraphicObject>(ref<addr>(original::kMirrorModels + i * 4)), -1, 0x20);
    if (camera_at(original::kMainCamera).get() != camera_at(original::kDrawingCamera).get()) draw_scene_lists();
    device::end_scene();
    camera_at(original::kDrawingCamera) = {};
    if (view) c->device_view = device_view;
    set_world(c, &in_world);
    if (target) {
        c->picture_stretch = stretch;
        device::set_target(old_target);
        device::set_depth_target(old_depth);
        device::release(old_target);
        device::release(old_depth);
        ref<uint32_t>(original::kScreenWidth) = screen_width;
        ref<uint32_t>(original::kScreenHeight) = screen_height;
    }
    return 1;
}

int draw_single_picture(addr draw, addr context) {
    ++ref<uint32_t>(original::kFrameNumber);
    ref<uint32_t>(original::kDrawing) = 1;
    if (draw) port::Original<void(addr)>::call(draw, port::Convention::Cdecl, context);
    device::clear(kAllTargets, 0);
    reset_device_states();
    draw_frame();
    if (ref<uint8_t>(original::kPictureNeeds) & kShows) device::show();
    ref<uint32_t>(original::kDrawing) = 0;
    return 1;
}

int draw_everything() {
    remember_seen_mirrors();
    if (uint8_t& needs = ref<uint8_t>(original::kPictureNeeds); needs & kClearTwice) {
        needs &= uint8_t(~kClearTwice);
        if (!device::clear(kAllTargets, 0) || !device::show() || !device::clear(kAllTargets, 0)) return 1;
    }
    // A vertex shader constant that moves with time: turns of one, a half and a quarter in 1000 milliseconds, over again every 16 seconds.
    const float time = float(clock_time() % 16000);
    const Vector moving{0, time * 0.001f, time * 0.0005f, time * 0.00025f};
    device::set_vertex_constants(9, &moving, 1);
    device::Viewport whole{0, 0, ref<uint32_t>(original::kScreenWidth), ref<uint32_t>(original::kScreenHeight), 0, 1};

    // First the cameras that draw into textures.
    if (Camera* const first = find_camera(Camera::Target)) {
        for (Camera* c = first; c; c = next_of_kind(c)) {
            // The original takes the texture of the first one for all of them.
            const addr surface = device::level_surface(ref<addr>(first->target + 0x40), 0);
            draw_camera_picture(c, 4, surface, nullptr, 1);
            device::release(surface);
        }
    }
    visit_due_mirrors(1, 0, {original::kDrawMirror});
    time_is_taken();

    uint32_t drawn = 0;
    for (Camera* c = find_camera(Camera::World); c; c = next_of_kind(c)) {
        if (!(c->flags & Camera::WithPictures)) continue;
        if (++drawn == 1) {
            if (!whole.height) whole.height = 1;
            if (!whole.width) whole.width = 1;
            device::set_viewport(whole);
            device::clear(kAllTargets, background_of(c));
        }
        visit_due_mirrors(0, 0, {original::kDrawMirror});
        camera_at(original::kCameraOfMirrors) = ptr_to(c);
        ref<uint8_t>(original::kPictureStates) |= kMirrorModelsDrawn;
        ref<uint32_t>(original::kPassedMirrors) = 1;
        visit_due_mirrors(0, 1, {original::kDrawPassedMirror});
        ref<uint8_t>(original::kPictureStates) &= uint8_t(~kMirrorModelsDrawn);
        ref<uint32_t>(original::kPassedMirrors) = 0;
        ref<uint32_t>(original::kMirrorModelCount) = 0;
        // After a change of the screen's size a camera that filled the old one fills the new one.
        if (ref<uint8_t>(original::kViewsAreOutdated)
            && c->area.width == float(ref<int32_t>(original::kOldWidth)) && c->area.height == float(ref<int32_t>(original::kOldHeight))) {
            c->area.width = float(ref<int32_t>(original::kPictureWidth));
            c->area.height = float(ref<int32_t>(original::kPictureHeight));
        }
        draw_camera_picture(c, 0, 0, nullptr, 0);
    }
    if (ref<uint8_t>(original::kViewsAreOutdated)) ref<uint8_t>(original::kViewsAreOutdated) = 0;
    if (ref<uint8_t>(original::kPictureStates) & kEffectAfterCameras) original::draw_effect_after_cameras();
    if (!drawn) device::clear(kAllTargets, background_of(camera_at(original::kMainCamera).get()));
    shader_state()->forget_shader();
    device::forget_states();
    shader_state()->set_numbers_77(1, 1);
    device::clear(device::Depth | device::Stencil, ~0u);
    draw_frame();
    if (ref<uint32_t>(original::kKeyPageOpen)) original::show_key_page();
    if (ref<uint8_t>(original::kMenuHasPointer)) original::show_pointer_window(ref<addr>(original::kPointerWindow));
    if (original::key_is_down(ref<addr>(original::kInputDevices), kPrintScreen)) original::save_screenshot();
    count_down_mirrors();
    time_is_taken();
    if (ref<uint8_t>(original::kPictureNeeds) & kShows) device::show();
    return 1;
}
} // namespace xmn::zge
