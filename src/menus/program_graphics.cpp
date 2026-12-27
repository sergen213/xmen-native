// The graphics card: making the device, what it can do, and a new size of the picture.
#include "menus/original_program.h"
#include <algorithm>
#include <bit>
#include <cstring>

namespace xmn::menus::program {
namespace device = zge::device;
namespace {
using original::call_object;
enum : int32_t { Lost = int32_t(0x88760868), CanBeReset = int32_t(0x88760869), Failed = int32_t(0x80004005) };
enum : uint32_t { FormatX8R8G8B8 = 0x16, FormatD24S8 = 0x4b };
enum Direct3dMethod : uint32_t { GetIdentifier = 5, GetModeCount = 6, EnumModes = 7, GetMode = 8, CheckSamples = 11, CreateDevice = 16 };
enum DeviceMethod : uint32_t { TestLevel = 3, GetDirect3D = 6, GetCapabilities = 7, GetSwapChain = 14, Reset = 16 };
enum ChainMethod : uint32_t { GetParameters = 9 };
struct Identifier { char driver[512], description[512]; uint32_t rest[19]; };
static_assert(sizeof(Identifier) == 0x44c);
struct Capabilities { uint32_t kind, adapter, unknown_08[0x37], number_in_group, unknown_e8[18]; };
static_assert(sizeof(Capabilities) == 0x130 && offsetof(Capabilities, number_in_group) == 0xe4);

void set_first_states() {
    constexpr struct { uint32_t state, value; } kFirst[] = {{device::CullMode, 2}, {137, 0}, {device::ZEnable, 1}, {device::ZWrite, 1}, {device::AlphaBlend, 1}, {device::SourceBlend, device::SourceAlpha},
        {device::TargetBlend, device::InverseSourceAlpha}, {device::AlphaTest, 1}, {device::AlphaReference, 8}, {device::AlphaFunction, device::GreaterOrEqual}}; // 137: lighting
    for (const auto& f : kFirst) device::set_state(f.state, f.value);
}
} // namespace

int32_t create_device() {
    constexpr uint32_t kVersion = 0x80000020, kCard = 1, kPureAndExact = 0x54, kDiscard = 1;
    if (original::has_device()) return 1;
    original::EngineState& e = original::engine();
    e.direct3d = original::create_direct3d(kVersion);
    if (!e.direct3d) return 0;
    original::PresentParameters& p = original::present_parameters();
    p = {};
    original::direct3d() = e.direct3d;
    const port::Temporary<input::DisplayMode> desktop;
    if (call_object(e.direct3d, GetMode, 0u, &*desktop) < 0) return 0;
    e.mode_count = call_object(e.direct3d, GetModeCount, 0u, uint32_t(FormatX8R8G8B8));
    e.modes = zge::ptr_to(static_cast<input::DisplayMode*>(zge::original::c_malloc(uint32_t(e.mode_count) * sizeof(input::DisplayMode))));
    for (int32_t i = 0; i < e.mode_count; ++i)
        if (call_object(e.direct3d, EnumModes, 0u, uint32_t(FormatX8R8G8B8), uint32_t(i), e.modes.get() + i) < 0) return 0;

    const auto width = uint32_t(original::window_width()), height = uint32_t(original::window_height());
    const bool is_full_screen = original::is_full_screen();
    uint32_t rate = 0;
    for (int32_t i = 0; i < e.mode_count; ++i)
        if (const input::DisplayMode& m = e.modes.get()[i]; m.width == width && m.height == height) rate = std::max(rate, m.rate);
    p.width = width, p.height = height, p.format = FormatX8R8G8B8, p.count = 1, p.swap = kDiscard;
    p.window = original::window(), p.is_windowed = !is_full_screen, p.rate = is_full_screen ? rate : 0;
    p.has_depth = 1, p.depth_format = FormatD24S8;
    original::has_device() = 1;
    if (call_object(e.direct3d, CreateDevice, 0u, kCard, original::window(), kPureAndExact, &p, &e.device)) {
        original::has_device() = 0;
        return Failed;
    }
    original::device() = e.device;

    const port::Temporary<Identifier> card;
    *card = {};
    const port::Temporary<addr> direct3d;
    call_object(e.device, GetDirect3D, &*direct3d);
    call_object(*direct3d, GetIdentifier, 0u, 0u, &*card);
    call_object(*direct3d, original::Release);
    const auto is_one_of = [&](auto... names) { return (std::strstr(card->description, names) || ...); };
    if (is_one_of("NVIDIA GeForce3", "NVIDIA GeForce4")) original::is_early_geforce() = 1;
    if (is_one_of("RADEON 9000", "RADEON 8500", "RADEON 9200", "RADEON 9250")) original::is_early_radeon() = 1;
    if (!is_one_of("NVIDIA")) original::is_not_nvidia() = 1;
    device::forget_states();
    set_first_states();
    find_samplings();
    return 1;
}
void find_samplings() {
    constexpr uint32_t kKinds[] = {0, 2, 4};                // samples for each pixel
    std::array<original::Samples, 3>& all = original::samples();
    for (uint32_t i = 0; i < all.size(); ++i) all[i] = {0, kKinds[i], 0, {}};
    const addr of_device = original::device(), direct3d = original::direct3d();
    const port::Temporary<Capabilities> c;
    const port::Temporary<original::PresentParameters> p;
    const port::Temporary<addr> chain;
    call_object(of_device, GetCapabilities, &*c);
    call_object(of_device, GetSwapChain, c->number_in_group, &*chain);
    call_object(*chain, GetParameters, &*p);
    for (uint32_t i = 0; i < all.size(); ++i) {
        original::Samples& s = all[i];
        s.number = i;
        const auto works = [&](uint32_t format) { return call_object(direct3d, CheckSamples, c->adapter, c->kind, format, p->is_windowed, s.kind, 0u) >= 0; };
        if (works(p->format) && works(p->depth_format)) s.works = 1;
    }
    call_object(*chain, original::Release);
}
int release_device() {
    original::EngineState& e = original::engine();
    for (uint32_t i = 0; i < 4; ++i)
        if (device::texture(i) || original::textures_always_set()) device::set_texture(i, 0);
    for (const addr o : {e.device, e.direct3d})
        if (o) call_object(o, original::Release);
    original::has_device() = 0;
    zge::original::c_free(e.modes.get());
    return 1;
}

// ---- another size, or the card was taken away -------------------------------------------------------------------------------------------
int32_t reset_device() {
    original::device_is_new() = 1;
    if (!original::buffers_are_released()) {
        original::start_render_buffers();
        original::release_all_buffers();
    }
    const auto width = uint32_t(original::window_width()), height = uint32_t(original::window_height());
    original::PresentParameters& p = original::present_parameters();
    p.width = width, p.height = height, p.flags = 0;
    p.samples = original::samples()[uint32_t(original::window_state().sampling)].kind;
    const int32_t result = call_object(original::engine().device, Reset, &p);
    original::set_picture_size(width, height, 0u);
    original::start_render_buffers();
    original::create_all_buffers();
    uint32_t states[0x1d6];
    std::copy_n(original::states(), std::size(states), states);
    restore_states(states);
    original::send_all_constants(original::shader_state());
    device::forget_states();
    set_first_states();
    return result;
}
int32_t restore_device() {
    const int32_t level = call_object(original::engine().device, TestLevel);
    return level == CanBeReset ? reset_device() : level;
}
void restore_states(const uint32_t (&states)[0x1d6]) {
    constexpr uint32_t kFirstStage = 0xd6, kFirstSampler = 0x156, kPerTexture = 32, kNone = ~0u;
    constexpr uint8_t kStates[] = {7, 8, 9, 14, 15, 16, 19, 20, 22, 23, 24, 25, 26, 27, 28, 29, 34, 35, 36, 37, 38, 48, 52, 53, 54, 55, 56, 57, 58, 59, 60, 128, 129, 130, 131, 132, 133, 134, 135, 136, 137, 139,
        140, 141, 142, 143, 145, 146, 147, 148, 151, 152, 154, 155, 156, 157, 158, 159, 160, 161, 162, 163, 165, 166, 167, 168, 170, 171, 172, 173, 174, 175, 176, 178, 179, 180, 181, 182, 183, 184, 185,
        186, 187, 188, 189, 190, 191, 192, 193, 194, 195, 198, 199, 200, 201, 202, 203, 204, 205, 206, 207, 208, 209}; // all that Direct3D 9 has
    constexpr uint8_t kStages[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 22, 23, 24, 26, 27, 28, 32}, kSamplers[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13};
    device::forget_states();
    for (const uint32_t s : kStates) {
        const uint32_t v = states[s];
        if (v == kNone) continue;
        device::set_state(s, v);
    }
    for (uint32_t texture = 0; texture < 4; ++texture) {
        for (const uint32_t s : kStages)
            if (const uint32_t v = states[kFirstStage + texture * kPerTexture + s]; v != kNone) device::set_stage(texture, s, v);
        for (const uint32_t s : kSamplers)
            if (const uint32_t v = states[kFirstSampler + texture * kPerTexture + s]; v != kNone) device::set_sampler(texture, s, v);
    }
}
void resize() {
    constexpr uint32_t kKeepsOrder = 4, kSizeOfScreen = 0x180000;
    constexpr int32_t kFrameWidth = 6, kFrameHeight = 0x20;
    struct ScreenSettings { char name[32]; uint16_t version, driver_version, bytes, driver_bytes; uint32_t fields; uint8_t unknown_2c[0x40]; uint32_t width, height; uint8_t unknown_74[0x28]; }; // DEVMODEA
    static_assert(sizeof(ScreenSettings) == 0x9c && offsetof(ScreenSettings, width) == 0x6c);
    original::is_paused() = 1;
    const int32_t width = original::window_width(), height = original::window_height();
    if (!original::is_full_screen()) {
        forbid_shortcuts();
        const auto place = [](int32_t w, int32_t h) { original::call_windows<int32_t>(original::kSetWindowPlace, original::window(), 0u, 0u, 0u, w, h, kKeepsOrder); };
        place(width + kFrameWidth, height + kFrameHeight);
        const auto screen = [](uint32_t n) { return original::call_windows<int32_t>(original::kScreenNumber, n); };
        if (width > screen(0) || height > screen(1)) {
            const port::Temporary<ScreenSettings> s;
            *s = {};
            s->bytes = sizeof(ScreenSettings), s->fields = kSizeOfScreen, s->width = uint32_t(width), s->height = uint32_t(height);
            original::call_windows<int32_t>(original::kChangeScreen, &*s, 0u);
            place(width, height);
        }
    }
    reset_device();
    keys::forget_areas();
    original::is_paused() = 0;
}

// ---- small things -----------------------------------------------------------------------------------------------------------------------
void load_pointer_pictures() {
    constexpr const char* kFiles[] = {"IGUI\\cursor_default.png", "IGUI\\cursor_rollover.png", "IGUI\\cursor_hit.png"};
    for (uint32_t i = original::kPointerPictures; i--;) keys::original::load_picture(original::device(), kFiles[i], nullptr, original::pictures_of_pointer() + i);
}
void release_pointer_pictures() {
    for (uint32_t i = 0; i < original::kPointerPictures; ++i)
        if (addr& p = original::pictures_of_pointer()[i]) {
            call_object(p, original::Release);
            p = 0;
        }
}
uint32_t bits_of(uint32_t format) {
    enum : uint32_t { A8R8G8B8 = 21, X8R8G8B8 = 22, A4R4G4B4 = 26, D24S8 = 75, D24X8 = 77, Indices16 = 101, Indices32 = 102, Dxt1 = 0x31545844, Dxt3 = 0x33545844, Dxt5 = 0x35545844 };
    switch (format) {
    case Dxt1: return 4;
    case Dxt3: case Dxt5: return 8;
    case A4R4G4B4: case Indices16: return 16;
    case A8R8G8B8: case X8R8G8B8: case D24S8: case D24X8: case Indices32: return 32;
    default: return 0;
    }
}
void end_render_buffers() { zge::original::c_free(guest::ptr(original::render_buffers())); }
} // namespace xmn::menus::program
