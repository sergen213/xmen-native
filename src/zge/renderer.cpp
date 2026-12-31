#include "zge/bitmap_font.h"
#include "zge/level.h"
#include "zge/renderer.h"
#include "zge/screen.h"
#include "zge/material.h"
#include "zge/textures.h"
#include "zge/camera.h"
#include "zge/device.h"
#include "zge/draw_list.h"
#include "zge/emitter.h"
#include "zge/frame.h"
#include "zge/light.h"
#include "zge/graphic_object.h"
#include "zge/memory.h"
#include "zge/original.h"

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
struct ThrownThing { AnyPtr what; Thrown kind; };
Ptr<Pool>& thrown(uint32_t list) { return ref<Ptr<Pool>>(original::kThrownAway + list * 4); }
uint32_t& now() { return ref<uint32_t>(original::kThrownAwayNow); }
void set(addr to, float v) { ref<float>(to) = v; }
void set_numbers(addr first, float v) { for (uint32_t i = 0; i < 3; ++i) set(first + i * 4, v); }
} // namespace
void create_frame_lists() {
    ref<Ptr<Pool>>(original::kFrameCallPool) = ptr_to(create_pool(sizeof(FrameCall), 34, 0, 0, 0));
    for (uint32_t i = 0; i < 11; ++i) *frame_list(i) = {{}, 1};
}

void throw_away(void* what, Thrown kind) { *static_cast<ThrownThing*>(take(thrown(now()).get())) = {{guest::to_guest(what)}, kind}; }
int release_thrown() {
    Pool* const old = thrown(now()).get();
    now() ^= 1;
    int any = 0;
    while (Link* const l = old ? old->used.first.get() : nullptr) {
        auto* const t = reinterpret_cast<ThrownThing*>(static_cast<PoolLink*>(l) + 1);
        void* const what = t->what.get();
        switch (t->kind) {
        case Thrown::Object: delete_object(static_cast<GraphicObject*>(what)); break;
        case Thrown::Material: delete_material(static_cast<Material*>(what)); break;
        case Thrown::OldLight: {
            auto* const light = static_cast<Light*>(what);
            if (light->extra) engine_heap().release(light->extra.get());
            give_back(ptr<Pool>(ref<addr>(original::kLightPool)), light);
            break;
        }
        case Thrown::Emitter: give_back(ptr<Pool>(ref<addr>(original::kEmitters)), what); break;
        case Thrown::EmitterKind: delete_kind(static_cast<EmitterKind*>(what)); break;
        }
        give_back(old, t);
        any = 1;
    }
    return any;
}
void release_all_thrown() { while (release_thrown()) {} }

// The desktop's own settings are not known, so this is a curve around the middle: contrast, brightness and gamma of the game, the player and the level.
void send_brightness() {
    constexpr float kHalf = 32767, kMost = 65535;
    static const float kPart = 1.0f / 255;
    const auto product = [](uint32_t i) { return ref<float>(original::kPictureOfLevel + i * 4) * ref<float>(original::kPicture + i * 4) * ref<float>(original::kPictureTuning + i * 4); };
    const float brighter = (product(0) - 1.0f) * kHalf, contrast = product(1), power = 1.0f / product(2);
    uint16_t curves[3][256];
    for (int32_t i = 0; i < 256; ++i) {
        const float bent = float(int32_t(zge::power(x87(i) * kPart, power) * kMost));
        const float v = (bent - kHalf) * contrast + kHalf + brighter;
        const float in_range = v > 0 ? v < kMost ? v : kMost : 0;
        curves[0][i] = curves[1][i] = curves[2][i] = uint16_t(int32_t(in_range));
    }
    device::set_brightness(curves);
}
int start_renderer() {
    fill_bytes(ptr(original::kRendererState), 0, 0xc4);
    ref<uint32_t>(original::kRendererState) |= 5;
    fill_bytes(ptr(original::kScreenState), 0, 0x60);
    start_device();
    set_screen_mode(ref<uint32_t>(original::kDesktopWidth), ref<uint32_t>(original::kDesktopHeight), 80);
    set(original::kScreenNumbers, 0);
    ref<uint32_t>(original::kClearColour) = ref<uint32_t>(original::kWantedClearColour);
    for (uint32_t i = 2; i < 6; ++i) set(original::kScreenNumbers + i * 4, 1);
    set_numbers(original::kPicture, 1);
    send_brightness();
    set_numbers(original::kPictureOfLevel, 1);
    send_brightness();
    ref<uint32_t>(original::kPassesOn) = 1;
    create_frame_lists();
    for (uint32_t i = 0; i < 2; ++i) thrown(i) = ptr_to(create_pool(sizeof(ThrownThing), 900, 0, 0, 0));
    ref<uint32_t>(original::kNamesFlag) = 1;
    for (const addr part : original::kStartParts) if (!original::cdecl_call<int>(part)) return 0;
    ref<uint32_t>(original::kDebugTextOn) = 1;
    ref<uint32_t>(original::kDebugTextOn + 4) = 0x80202020;
    ref<uint32_t>(original::kDebugTextOn + 8) = 1;
    return 1;
}
int end_renderer() {
    ref<uint32_t>(original::kRendererState) &= ~1u;
    ref<uint32_t>(original::kDebugTextOn) = 0;
    if (!end_level_parts() || !end_emitters()) return 0;
    end_draw_lists();
    if (!end_lights()) return 0;
    if (ref<uint32_t>(original::kModelsReady + 4) & 1) {
        destroy(ptr<Pool>(ref<addr>(original::kModelsReady + 8)));
        ref<uint32_t>(original::kModelsReady + 4) &= ~1u;
    }
    if (!original::end_meshes() || !end_textures()) return 0;
    ref<uint32_t>(original::kNamesFlag) = 0;
    for (uint32_t i = 0; i < 2; ++i) {
        destroy(thrown(i).get());
        thrown(i) = {};
    }
    end_device();
    destroy(ptr<Pool>(ref<addr>(original::kFrameCallPool)));
    return 1;
}
int show_frame() {
    run_frame_list(0);
    ref<uint32_t>(original::kDrawing) = 1;
    ++ref<uint32_t>(original::kFrameNumber);
    const int result = draw_everything();
    ref<uint32_t>(original::kDrawing) = 0;
    release_all_thrown();
    return result;
}
void set_picture(float brightness, float contrast, float gamma) {
    set(original::kPicture, brightness);
    set(original::kPicture + 4, contrast);
    set(original::kPicture + 8, gamma);
    send_brightness();
}
void set_picture_curve(float brightness, float contrast, float gamma) {
    set(original::kPictureTuning, brightness);
    set(original::kPictureTuning + 4, contrast);
    set(original::kPictureTuning + 8, gamma);
    send_brightness();
}
void set_section(Camera* c, uint32_t i) {
    c->section_heat_haze = {guest::to_guest(&c->heat_haze[i])};
    c->section_saturation = {guest::to_guest(&c->saturation[i])};
    c->section_depth_of_field = {guest::to_guest(&c->depth_of_field[i])};
    c->section_motion_blur = {guest::to_guest(&c->motion_blur[i])};
    c->section_bloom = {guest::to_guest(&c->bloom[i])};
    c->section = uint8_t(i);
}
void set_clears_depth(Camera* c, uint32_t clears) { c->clears_depth[c->section] = clears; }

int end_dormant_effect() {
    uint32_t& flags = ref<uint32_t>(original::kDormantFlags);
    if (!(flags & 1)) return 1;
    if (!end_dormant_font()) return 0;
    addr& pool = ref<addr>(original::kDormantPool);
    destroy(guest::ptr<Pool>(pool));
    pool = 0;
    for (const addr call : {original::kDormantUpdate, original::kDormantDraw}) if (ref<addr>(call)) {
        remove_frame_call(guest::ptr<FrameCall>(ref<addr>(call)));
        ref<addr>(call) = 0;
    }
    forget_dormant_effect();
    flags &= ~1u;
    return 1;
}
void forget_dormant_effect() {
    for (const addr at : original::kDormantBlocks) if (ref<addr>(at)) {
        engine_heap().release(guest::ptr(ref<addr>(at)));
        ref<addr>(at) = 0;
    }
    for (const addr at : original::kDormantMaterials) if (ref<addr>(at)) {
        release(guest::ptr<Material>(ref<addr>(at)));
        ref<addr>(at) = 0;
    }
}
void draw_sections(Camera* c, uint32_t draw, const void* list, uint32_t stride, uint32_t argument) {
    if (!ref<uint32_t>(original::kPassesOn)) return;
    const uint32_t mask = draw == original::kDrawBloom ? 0xff : ~0x20u;
    for (uint32_t i = 0; i < 3; ++i) {
        if (!*reinterpret_cast<const uint32_t*>(static_cast<const char*>(list) + i * stride)) continue;
        ref<uint8_t>(original::kPictureFlags + 2) |= 4;
        device::set_state(device::StencilEnable, 1);
        device::set_state(device::StencilReference, i * 2);
        device::set_state(device::StencilFunction, 3);  // equal
        device::set_state(device::StencilMask, mask);
        for (const device::State s : {device::StencilFail, device::StencilZFail, device::StencilPass}) device::set_state(s, 1); // keep
        set_section(c, i);
        original::cdecl_call<void>(draw, argument);
    }
    if (device::state(device::StencilEnable)) device::set_state(device::StencilEnable, 0);
}
uint32_t clock_time() { return ref<uint32_t>(original::kClock); }
} // namespace xmn::zge
