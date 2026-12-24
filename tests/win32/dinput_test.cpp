// Drives the DirectInput objects as the game does: on a guest thread, through their vtables.
#include "app/gamepad.h"
#include "app/keys.h"
#include "runtime/internal.h"
#include "runtime/sync.h"
#include "win32/input.h"
#include "win32/internal.h"
#include <SDL3/SDL.h>
#include <cmath>
#include <gtest/gtest.h>
using namespace xmn;
using namespace xmn::guest;
namespace in = xmn::win32::input;

// What dinput8.cpp needs from the rest of the library, under the control of the tests.
namespace {
int64_t g_clock = 1'000'000'000;
std::vector<std::pair<uint32_t, uint32_t>> g_posted;
}
namespace xmn::win32 {
uint32_t now_ms() { return uint32_t(g_clock / 1'000'000); }
int64_t clock_ns() { return g_clock; }
void post_message(uint32_t window, uint32_t message, uint32_t, uint32_t) { g_posted.emplace_back(window, message); }
}

namespace {
constexpr uint32_t OK = 0, NOEFFECT = 1, LOST = 0x8007001e, NOTACQUIRED = 0x8007000c, INVALID = 0x80070057, ACQUIRED = 0x800700aa, OTHERAPP = 0x80070005,
    UNPLUGGED = 0x80040209, NOTBUFFERED = 0x80040207;
constexpr uint32_t kWindow = 0x1234, kGameKeyboard = 0x16, kGameMouse = 6, kGamePad = 5; // the levels the game asks for
constexpr uint32_t ANY = 0x00ffff00, OPT = 0x80000000;

std::function<void()> g_body;
void run_body() { g_body(); }
void on_guest(std::function<void()> body) {
    init_memory(); init_thunks(); install_signal_handlers();
    static const addr code = [] {
        const addr f = alloc_code(16), t = stdcall_thunk<run_body>("run_body");
        const uint8_t c[] = {0xb8, uint8_t(t), uint8_t(t >> 8), uint8_t(t >> 16), uint8_t(t >> 24), 0xff, 0xd0, 0xc2, 4, 0}; // mov eax,t; call eax; ret 4
        std::memcpy(ptr(f), c, sizeof c);
        return f;
    }();
    g_body = std::move(body);
    const uint32_t h = create_thread(code, 0, 0, false, nullptr);
    const uint32_t hs[] = {h};
    ASSERT_EQ(wait_objects(hs, false, 20000), 0u);
    handles().close(h);
}

template <class T> struct Mem {        // a value in guest memory
    addr at = alloc(sizeof(T));
    ~Mem() { guest::free(at); }
    T* operator->() { return ptr<T>(at); }
    T& operator*() { return *ptr<T>(at); }
    operator uint32_t() const { return at; }
};
struct Com {
    addr o = 0;
    uint32_t operator()(int method, std::initializer_list<uint32_t> args = {}) const {
        const addr f = ref<addr>(ref<addr>(o) + 4 * uint32_t(method));
        const std::vector<uint32_t> a(args);
        switch (a.size()) {
        case 0: return call(f, {o});
        case 1: return call(f, {o, a[0]});
        case 2: return call(f, {o, a[0], a[1]});
        case 3: return call(f, {o, a[0], a[1], a[2]});
        default: return call(f, {o, a[0], a[1], a[2], a[3]});
        }
    }
    uint32_t release() const { return (*this)(2); }
};
enum { QueryInterface, AddRef, Release, GetCapabilities, EnumObjects, GetProperty, SetProperty, Acquire, Unacquire, GetDeviceState, GetDeviceData, SetDataFormat,
    SetEventNotification, SetCooperativeLevel, GetObjectInfo, GetDeviceInfo, CreateEffect = 18, GetForceFeedbackState = 21, SendForceFeedbackCommand, Poll = 25 };
enum { CreateDevice = 3, EnumDevices };

struct Guid { uint32_t a; uint16_t b, c; uint8_t d[8]; };
constexpr Guid kInput8A{0xbf798030, 0x483a, 0x4da2, {0xaa, 0x99, 0x5d, 0x64, 0xed, 0x36, 0x97, 0}}, kInput8W{0xbf798031, 0x483a, 0x4da2, {0xaa, 0x99, 0x5d, 0x64, 0xed, 0x36, 0x97, 0}};
constexpr Guid kMouse{0x6f1d2b60, 0xd5a0, 0x11cf, {0xbf, 0xc7, 0x44, 0x45, 0x53, 0x54, 0, 0}}, kKeyboard{0x6f1d2b61, 0xd5a0, 0x11cf, {0xbf, 0xc7, 0x44, 0x45, 0x53, 0x54, 0, 0}};
constexpr Guid kConstant{0x13541c20, 0x8e33, 0x11d0, {0x9a, 0xd0, 0, 0xa0, 0xc9, 0xa0, 0x6e, 0x35}}, kSine{0x13541c23, 0x8e33, 0x11d0, {0x9a, 0xd0, 0, 0xa0, 0xc9, 0xa0, 0x6e, 0x35}};

addr guid(const Guid& g) { const addr a = alloc(16); std::memcpy(ptr(a), &g, 16); return a; }
Com direct_input(const Guid& iid = kInput8A) {
    win32::register_dinput8();
    Mem<addr> out;
    EXPECT_EQ(call(find_export("dinput8", "DirectInput8Create"), {0x400000, 0x800, guid(iid), out, 0}), OK);
    return {*out};
}
struct Entry { uint32_t guid, offset, type, flags; };
uint32_t set_format(const Com& d, uint32_t flags, uint32_t bytes, const std::vector<Entry>& entries) {
    const addr list = alloc(entries.size() * 16 + 4);
    std::memcpy(ptr(list), entries.data(), entries.size() * 16);
    Mem<uint32_t[6]> f;
    const uint32_t v[] = {24, 16, flags, bytes, uint32_t(entries.size()), list};
    std::memcpy(ptr(f), v, 24);
    const uint32_t r = d(SetDataFormat, {f});
    guest::free(list);
    return r;
}
uint32_t keyboard_format(const Com& d) { std::vector<Entry> e; for (uint32_t i = 0; i < 256; ++i) e.push_back({0, i, OPT | 0x0c | i << 8, 0}); return set_format(d, 2, 256, e); }
uint32_t mouse_format(const Com& d) {
    std::vector<Entry> e{{0, 0, ANY | 3, 0}, {0, 4, ANY | 3, 0}, {0, 8, OPT | ANY | 3, 0}};
    for (uint32_t i = 0; i < 8; ++i) e.push_back({0, 12 + i, OPT | ANY | 0x0c, 0});
    return set_format(d, 2, 20, e);
}
constexpr Guid axis_guid(uint32_t n) { return {0xa36d02e0 + n, 0xc9f3, 0x11cf, {0xbf, 0xc7, 0x44, 0x45, 0x53, 0x54, 0, 0}}; }
// DIJOYSTATE2: positions, then the POVs, 128 buttons, velocities, accelerations and forces.
uint32_t joystick_format(const Com& d) {
    std::vector<Entry> e;
    const uint32_t order[] = {0, 1, 2, 0x14, 0x15, 3};            // x y z rx ry rz
    for (uint32_t i = 0; i < 6; ++i) e.push_back({guid(axis_guid(order[i])), i * 4, OPT | ANY | 3, 0x100});
    for (uint32_t i = 0; i < 2; ++i) e.push_back({guid(axis_guid(4)), 24 + i * 4, OPT | ANY | 3, 0x100});
    for (uint32_t i = 0; i < 4; ++i) e.push_back({guid(axis_guid(0x12)), 32 + i * 4, OPT | ANY | 0x10, 0});
    for (uint32_t i = 0; i < 128; ++i) e.push_back({0, 48 + i, OPT | ANY | 0x0c, 0});
    for (uint32_t i = 0; i < 6; ++i) e.push_back({guid(axis_guid(order[i])), 176 + i * 4, OPT | ANY | 3, 0x200});
    return set_format(d, 1, 272, e);
}
struct Joy { int32_t x, y, z, rx, ry, rz, slider[2]; uint32_t pov[4]; uint8_t buttons[128]; uint8_t rest[96]; };
static_assert(sizeof(Joy) == 272);

Com device(const Com& input, const Guid& which, uint32_t level) {
    Mem<addr> out;
    EXPECT_EQ(input(CreateDevice, {guid(which), out, 0}), OK);
    const Com d{*out};
    EXPECT_EQ(d(SetCooperativeLevel, {kWindow, level}), OK);
    return d;
}
std::vector<std::array<uint8_t, 1100>> g_infos;
uint32_t collect(uint32_t info, uint32_t context) {
    auto& i = g_infos.emplace_back();
    std::memcpy(i.data(), ptr(info), std::min(ref<uint32_t>(info), 1100u));
    return context != 1;                                          // 1 = stop after the first
}
addr collector() { static const addr t = stdcall_thunk<collect>("collect"); return t; }
size_t enumerate(const Com& input, uint32_t type, uint32_t flags, uint32_t context = 0) {
    g_infos.clear();
    EXPECT_EQ(input(EnumDevices, {type, collector(), context, flags}), OK);
    return g_infos.size();
}
Guid instance(size_t i = 0) { Guid g; std::memcpy(&g, g_infos.at(i).data() + 4, 16); return g; }
struct Prop { uint32_t size, header, object, how, v[2]; };
uint32_t set_prop(const Com& d, uint32_t p, uint32_t object, uint32_t how, uint32_t a, uint32_t b = 0, uint32_t size = 20) {
    Mem<Prop> m; *m = {size, 16, object, how, {a, b}};
    return d(SetProperty, {p, m});
}
// As the game: every axis from -1000 to 1000, two motors as one constant force.
Com game_pad(const Com& input, Com* effect = nullptr) {
    EXPECT_EQ(enumerate(input, 4, 1), 1u);
    const Com d = device(input, instance(), kGamePad);
    EXPECT_EQ(joystick_format(d), OK);
    g_infos.clear();
    EXPECT_EQ(d(EnumObjects, {collector(), 0, 3}), OK);
    int motors = 0;
    for (const auto& i : g_infos) {
        uint32_t type, flags, resolution;
        std::memcpy(&type, i.data() + 24, 4); std::memcpy(&flags, i.data() + 28, 4); std::memcpy(&resolution, i.data() + 0x128, 4);
        EXPECT_EQ(set_prop(d, 4, type, 2, uint32_t(-1000), 1000, 24), OK);
        if (flags & 1) { ++motors; EXPECT_EQ(resolution, 10000u); }
    }
    EXPECT_EQ(motors, 2);
    if (effect) {
        Mem<uint32_t[14]> p; Mem<uint32_t[2]> axes, direction; Mem<int32_t> force; Mem<addr> out;
        (*axes)[1] = 4;
        const uint32_t v[14] = {56, 0x12, 0xffffffff, 0, 10000, 0xffffffff, 0, 2, axes, direction, 0, 4, force, 0};
        std::memcpy(ptr(p), v, sizeof v);
        EXPECT_EQ(d(CreateEffect, {guid(kConstant), p, out, 0}), OK);
        effect->o = *out;
    }
    return d;
}
uint32_t set_motors(const Com& effect, uint32_t left, uint32_t right) { // the arithmetic of 0x62ad00
    const double l = std::trunc(10000.0 * left / 65535), r = std::trunc(10000.0 * right / 65535);
    Mem<uint32_t[14]> p; Mem<int32_t[2]> direction; Mem<int32_t> force;
    (*direction)[0] = int32_t(l); (*direction)[1] = int32_t(r); *force = int32_t(std::hypot(l, r) / 10000 * 10000);
    const uint32_t v[14] = {56, 0x12, 0, 0, 0, 0, 0, 2, 0, direction, 0, 4, force, 0};
    std::memcpy(ptr(p), v, sizeof v);
    return effect(6, {p, 0x20000140});
}

struct DirectInput : testing::Test {
    void SetUp() override { in::configure(in::kClassic); in::focus(true); g_posted.clear(); }
    void TearDown() override { for (int i = 0; i < in::kMaxPads; ++i) in::disconnect_pad(i); in::focus(false); }
};
} // namespace

TEST_F(DirectInput, EnumeratesByClassAndStopsOnRequest) {
    on_guest([] {
        in::connect_pad(0, "Pad one"); in::connect_pad(2, "Pad three");
        const Com a = direct_input(), w = direct_input(kInput8W);
        EXPECT_EQ(enumerate(a, 0, 1), 4u);
        EXPECT_EQ(enumerate(a, 3, 1), 1u);
        EXPECT_EQ(instance().a, kKeyboard.a);
        EXPECT_EQ(enumerate(a, 4, 1, 1), 1u);
        EXPECT_EQ(enumerate(a, 4, 1), 2u);
        EXPECT_STREQ(reinterpret_cast<const char*>(g_infos[1].data() + 40), "Pad three");
        uint32_t product; std::memcpy(&product, g_infos[0].data() + 20, 4);
        EXPECT_EQ(product, 0x028e045eu);                          // selects the game's Xbox 360 bindings
        EXPECT_EQ(enumerate(w, 4, 1), 2u);
        EXPECT_EQ(g_infos[0][40], 'P'); EXPECT_EQ(g_infos[0][41], 0); EXPECT_EQ(g_infos[0][42], 'a');
        EXPECT_EQ(a.release(), 0u); EXPECT_EQ(w.release(), 0u);
    });
}
TEST_F(DirectInput, KeyboardStateFollowsFocusAndAcquisition) {
    on_guest([] {
        const Com input = direct_input(), k = device(input, kKeyboard, kGameKeyboard);
        Mem<uint8_t[256]> s;
        EXPECT_EQ(k(Acquire), INVALID);                           // no data format
        ASSERT_EQ(keyboard_format(k), OK);
        EXPECT_EQ(k(GetDeviceState, {256, s}), NOTACQUIRED);
        EXPECT_EQ(k(Acquire), OK); EXPECT_EQ(k(Acquire), NOEFFECT);
        EXPECT_EQ(keyboard_format(k), ACQUIRED);
        in::key(0x11, true); in::key(0xc8, true);
        EXPECT_EQ(k(GetDeviceState, {255, s}), INVALID);
        EXPECT_EQ(k(GetDeviceState, {256, s}), OK);
        EXPECT_EQ((*s)[0x11], 0x80); EXPECT_EQ((*s)[0xc8], 0x80); EXPECT_EQ((*s)[0x1f], 0);
        in::focus(false);
        EXPECT_EQ(k(GetDeviceState, {256, s}), LOST); EXPECT_EQ(k(Poll), LOST);
        EXPECT_EQ(k(Acquire), OTHERAPP);
        EXPECT_EQ(k(GetDeviceState, {256, s}), NOTACQUIRED);
        in::focus(true);
        EXPECT_EQ(k(Acquire), OK);
        EXPECT_EQ(k(GetDeviceState, {256, s}), OK);
        EXPECT_EQ((*s)[0x11], 0);                                 // released while the window was away
        EXPECT_EQ(k(Unacquire), OK); EXPECT_EQ(k(Unacquire), NOEFFECT);
        EXPECT_EQ(k.release(), 0u); input.release();
    });
}
TEST_F(DirectInput, ShortPressesAreSeenOnceWhenAsked) {
    on_guest([] {
        const Com input = direct_input(), k = device(input, kKeyboard, kGameKeyboard);
        Mem<uint8_t[256]> s;
        ASSERT_EQ(keyboard_format(k), OK); k(Acquire);
        in::tap_key(0x39); k(GetDeviceState, {256, s});
        EXPECT_EQ((*s)[0x39], 0);
        in::configure({});
        in::tap_key(0x39); k(GetDeviceState, {256, s});
        EXPECT_EQ((*s)[0x39], 0x80);
        k(GetDeviceState, {256, s});
        EXPECT_EQ((*s)[0x39], 0);
        k.release(); input.release();
    });
}
TEST_F(DirectInput, MouseCountsDoNotDependOnHowOftenTheyAreRead) {
    on_guest([] {
        const Com input = direct_input(), fast = device(input, kMouse, kGameMouse), slow = device(input, kMouse, kGameMouse);
        ASSERT_EQ(mouse_format(fast), OK); ASSERT_EQ(mouse_format(slow), OK);
        fast(Acquire); slow(Acquire);
        struct State { int32_t x, y, z; uint8_t b[8]; };
        Mem<State> s;
        int32_t x = 0, y = 0;
        for (int i = 0; i < 1000; ++i) {
            in::mouse_motion(0.3, -0.7);
            ASSERT_EQ(fast(GetDeviceState, {20, s}), OK);
            x += s->x; y += s->y;
        }
        ASSERT_EQ(slow(GetDeviceState, {20, s}), OK);
        EXPECT_EQ(s->x, x); EXPECT_EQ(s->y, y);
        EXPECT_NEAR(x, 300, 1); EXPECT_NEAR(y, -700, 1);
        in::mouse_wheel(0.5); in::mouse_wheel(0.5); in::mouse_button(1, true);
        slow(GetDeviceState, {20, s});
        EXPECT_EQ(s->x, 0); EXPECT_EQ(s->z, 120); EXPECT_EQ(s->b[0], 0); EXPECT_EQ(s->b[1], 0x80);
        in::mouse_button(1, false);
        fast.release(); slow.release(); input.release();
    });
}
TEST_F(DirectInput, BufferedDataHasSequenceOverflowPeekAndEvent) {
    on_guest([] {
        const Com input = direct_input(), m = device(input, kMouse, kGameMouse);
        ASSERT_EQ(mouse_format(m), OK);
        auto* event = new EventObject(false, false);
        const uint32_t handle = handles().add(event), hs[] = {handle};
        struct Data { uint32_t offset, data, time, sequence, app; };
        Mem<Data[8]> d; Mem<uint32_t> n;
        EXPECT_EQ(m(SetEventNotification, {handle}), OK);
        m(Acquire);
        *n = 8;
        EXPECT_EQ(m(GetDeviceData, {20, d, n, 0}), NOTBUFFERED);
        EXPECT_EQ(set_prop(m, 1, 0, 0, 3), ACQUIRED);
        m(Unacquire);
        EXPECT_EQ(set_prop(m, 1, 0, 0, 3), OK);
        m(Acquire);
        EXPECT_EQ(wait_objects(hs, false, 0), kWaitTimeout);
        in::mouse_motion(5, -2); in::mouse_button(0, true);
        EXPECT_EQ(wait_objects(hs, false, 0), 0u);
        *n = 8;
        EXPECT_EQ(m(GetDeviceData, {20, d, n, 1}), OK); EXPECT_EQ(*n, 3u);
        *n = 8;
        EXPECT_EQ(m(GetDeviceData, {20, d, n, 0}), OK); EXPECT_EQ(*n, 3u);
        EXPECT_EQ((*d)[0].offset, 0u); EXPECT_EQ((*d)[0].data, 5u); EXPECT_EQ((*d)[1].offset, 4u); EXPECT_EQ((*d)[1].data, uint32_t(-2));
        EXPECT_EQ((*d)[0].sequence, (*d)[1].sequence); EXPECT_LT((*d)[1].sequence, (*d)[2].sequence);
        EXPECT_EQ((*d)[2].offset, 12u); EXPECT_EQ((*d)[2].data, 0x80u); EXPECT_EQ((*d)[2].time, win32::now_ms());
        for (int i = 1; i <= 4; ++i) in::mouse_motion(i, 0);
        *n = 8;
        EXPECT_EQ(m(GetDeviceData, {20, d, n, 0}), NOEFFECT /* DI_BUFFEROVERFLOW */); EXPECT_EQ(*n, 3u); EXPECT_EQ((*d)[2].data, 4u);
        in::mouse_motion(1, 0);
        *n = 0xffffffff;
        EXPECT_EQ(m(GetDeviceData, {20, 0, n, 0}), OK); EXPECT_EQ(*n, 1u); // flush
        in::mouse_button(0, false);
        m.release(); handles().close(handle); input.release();
    });
}
TEST_F(DirectInput, ControllerRangeDeadZoneAndCentredPov) {
    on_guest([] {
        in::connect_pad(0, "Pad");
        const Com input = direct_input(), p = game_pad(input);
        ASSERT_EQ(p(Acquire), OK);
        Mem<Joy> s;
        ASSERT_EQ(p(GetDeviceState, {272, s}), OK);
        EXPECT_EQ(s->x, 0); EXPECT_EQ(s->rz, 0); for (const uint32_t v : s->pov) EXPECT_EQ(v, 0xffffffffu);
        in::pad_state(0, {.x = 32767, .y = -32767, .z = 16384, .rx = -3277, .ry = 0, .pov = 9000, .buttons = 1 << in::Start});
        p(GetDeviceState, {272, s});
        EXPECT_EQ(s->x, 1000); EXPECT_EQ(s->y, -1000); EXPECT_EQ(s->z, 500); EXPECT_EQ(s->rx, -100); EXPECT_EQ(s->pov[0], 9000u);
        EXPECT_EQ(s->buttons[7], 0x80); EXPECT_EQ(s->buttons[6], 0);
        EXPECT_EQ(set_prop(p, 5, 12, 1, 2000), OK);               // dead zone of the axis at offset 12
        EXPECT_EQ(set_prop(p, 6, 8, 1, 5000), OK);                // saturation
        p(GetDeviceState, {272, s});
        EXPECT_EQ(s->rx, 0); EXPECT_EQ(s->z, 1000);
        EXPECT_EQ(set_prop(p, 4, 0, 0, 5, 5, 24), INVALID);
        EXPECT_EQ(p.release(), 0u); input.release();
    });
}
TEST_F(DirectInput, UnpluggedControllerIsLostAfterTheNextReadAndComesBack) {
    on_guest([] {
        in::connect_pad(0, "Pad");
        const Com input = direct_input(), p = game_pad(input);
        Mem<Joy> s;
        ASSERT_EQ(p(Acquire), OK);
        in::pad_state(0, {.buttons = 1});
        in::disconnect_pad(0);
        EXPECT_EQ(p(Poll), NOEFFECT);
        EXPECT_EQ(p(GetDeviceState, {272, s}), OK); EXPECT_EQ(s->buttons[0], 0);
        EXPECT_EQ(p(Poll), LOST);                                 // the game shows its message, then tries this every frame:
        EXPECT_EQ(p(Unacquire), NOEFFECT); EXPECT_EQ(p(Acquire), UNPLUGGED); EXPECT_EQ(p(Poll), NOTACQUIRED);
        EXPECT_EQ(enumerate(input, 4, 1), 0u);
        in::connect_pad(0, "Pad");
        EXPECT_TRUE(g_posted.empty());
        EXPECT_EQ(p(Unacquire), NOEFFECT); EXPECT_EQ(p(Acquire), OK);
        p.release(); input.release();
    });
}
TEST_F(DirectInput, FirstSlotIsListedWithoutControllerAndOthersAreAnnounced) {
    on_guest([] {
        in::configure({});
        const Com input = direct_input(), p = game_pad(input);
        EXPECT_EQ(p(Acquire), UNPLUGGED);
        in::connect_pad(0, "Pad");
        EXPECT_EQ(p(Acquire), OK);
        EXPECT_TRUE(g_posted.empty());                            // the game has that device already
        in::connect_pad(1, "Other");
        EXPECT_EQ(g_posted, (std::vector<std::pair<uint32_t, uint32_t>>{{kWindow, 7}}));
        p.release(); input.release();
    });
}
TEST_F(DirectInput, ConstantForceBecomesTheSpeedsOfBothMotors) {
    on_guest([] {
        in::connect_pad(0, "Pad");
        Com effect;
        const Com input = direct_input(), p = game_pad(input, &effect);
        ASSERT_NE(effect.o, 0u);
        EXPECT_EQ(set_motors(effect, 65535, 0), 0x80040205u);     // not acquired
        p(Acquire);
        EXPECT_EQ(in::rumble(0).low, 0);
        for (const auto& [l, r] : {std::pair{65535u, 0u}, {0u, 32768u}, {20000u, 50000u}, {65535u, 65535u}}) {
            EXPECT_EQ(set_motors(effect, l, r) & 0x80000000, 0u);
            EXPECT_NEAR(in::rumble(0).low, l / 65535.0, 0.001); EXPECT_NEAR(in::rumble(0).high, r / 65535.0, 0.001);
        }
        EXPECT_EQ(p(SendForceFeedbackCommand, {4}), OK); EXPECT_EQ(in::rumble(0).low, 0);
        p(SendForceFeedbackCommand, {8}); EXPECT_GT(in::rumble(0).low, 0.9f);
        EXPECT_EQ(effect(8), OK); EXPECT_EQ(in::rumble(0).low, 0); // Stop
        set_motors(effect, 65535, 65535); in::focus(false); EXPECT_EQ(in::rumble(0).low, 0);
        EXPECT_EQ(p.release(), 1u);                               // the effect holds the device, as the game releases it first
        EXPECT_EQ(effect.release(), 0u);
        input.release();
    });
}
TEST_F(DirectInput, TimedEffectWithEnvelopeAndDelayEnds) {
    on_guest([] {
        in::connect_pad(0, "Pad");
        const Com input = direct_input(), p = game_pad(input);
        p(Acquire);
        Mem<uint32_t[14]> e; Mem<uint32_t[2]> axes; Mem<int32_t[2]> direction; Mem<uint32_t[5]> envelope; Mem<int32_t[4]> wave; Mem<addr> out; Mem<uint32_t> status;
        (*axes)[1] = 4; (*direction)[0] = 1;
        const uint32_t v[5] = {20, 0, 100'000, 0, 100'000};
        std::memcpy(ptr(envelope), v, sizeof v);
        (*wave)[0] = 10000; (*wave)[3] = 10'000;
        const uint32_t f[14] = {56, 0x12, 400'000, 0, 5000, 0xffffffff, 0, 2, axes, direction, envelope, 16, wave, 50'000};
        std::memcpy(ptr(e), f, sizeof f);
        ASSERT_EQ(p(CreateEffect, {guid(kSine), e, out, 0}), OK);
        const Com effect{*out};
        EXPECT_EQ(effect(7, {1, 0}), OK);
        const auto at = [&, start = g_clock](int ms) { g_clock = start + ms * 1'000'000ll; return in::rumble(0).low; };
        EXPECT_EQ(at(40), 0);
        EXPECT_NEAR(at(100), 0.25, 0.001);                        // half of the attack, half gain
        EXPECT_NEAR(at(250), 0.5, 0.001);
        EXPECT_NEAR(at(400), 0.25, 0.001);
        effect(9, {status}); EXPECT_EQ(*status, 1u);
        EXPECT_EQ(at(451), 0);
        effect(9, {status}); EXPECT_EQ(*status, 0u);
        effect.release(); p.release(); input.release();
    });
}
TEST(Keys, DirectInputCodes) {
    EXPECT_EQ(app::dik_code(SDL_SCANCODE_W), 0x11); EXPECT_EQ(app::dik_code(SDL_SCANCODE_UP), 0xc8); EXPECT_EQ(app::dik_code(SDL_SCANCODE_KP_8), 0x48);
    EXPECT_EQ(app::dik_code(SDL_SCANCODE_PAUSE), 0xc5); EXPECT_EQ(app::dik_code(SDL_SCANCODE_NUMLOCKCLEAR), 0x45);
    EXPECT_EQ(app::from_scancode(SDL_SCANCODE_NUMLOCKCLEAR)->extended, true);
    EXPECT_EQ(app::dik_code(SDL_SCANCODE_UNKNOWN), std::nullopt);
}

// ---- SDL controllers ---------------------------------------------------------------------------------------------
namespace {
struct VirtualPad {
    SDL_JoystickID id = 0;
    SDL_Joystick* j = nullptr;
    uint16_t low = 0, high = 0;
    explicit VirtualPad(bool known = true) {
        SDL_VirtualJoystickDesc d;
        SDL_INIT_INTERFACE(&d);
        d.name = known ? "Test pad" : "Plain stick";
        d.naxes = known ? SDL_GAMEPAD_AXIS_COUNT : 4; d.nbuttons = known ? SDL_GAMEPAD_BUTTON_COUNT : 10; d.nhats = known ? 0 : 1;
        if (known) { d.type = SDL_JOYSTICK_TYPE_GAMEPAD; d.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1; d.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1; }
        else { d.vendor_id = 0x1234; d.product_id = 0x5678; }
        d.userdata = this;
        d.Rumble = [](void* u, Uint16 l, Uint16 h) { static_cast<VirtualPad*>(u)->low = l; static_cast<VirtualPad*>(u)->high = h; return true; };
        id = SDL_AttachVirtualJoystick(&d);
        j = SDL_OpenJoystick(id);
        if (known) for (const int a : {SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER}) SDL_SetJoystickVirtualAxis(j, a, SDL_JOYSTICK_AXIS_MIN);
    }
    ~VirtualPad() { unplug(); }
    void unplug() { if (id) { SDL_CloseJoystick(j); SDL_DetachVirtualJoystick(id); id = 0; } }
    void press(int b, bool down) { SDL_SetJoystickVirtualButton(j, b, down); }
    void axis(int a, double v) { SDL_SetJoystickVirtualAxis(j, a, Sint16(v * 32767)); }
};
struct Controllers : DirectInput {
    std::vector<std::string> names;
    int gone = 0;
    in::PadState last;
    std::vector<std::pair<int, bool>> keys;
    app::Gamepads::Sink sink() {
        return {[this](int slot, std::string n) { names.push_back(n); in::connect_pad(slot, n); }, [this](int slot) { ++gone; in::disconnect_pad(slot); },
            [this](int slot, const in::PadState& s) { last = s; in::pad_state(slot, s); }, [this](uint8_t k, bool d) { keys.emplace_back(k, d); }};
    }
    void SetUp() override {
        DirectInput::SetUp();
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        // Real devices of the machine stay out of the test.
        SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI, "0"); SDL_SetHint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT, "0x0000/0x0000,0x1234/0x5678");
    }
    static void pump(app::Gamepads& g) { SDL_Event e; SDL_UpdateGamepads(); while (SDL_PollEvent(&e)) g.handle(e); g.update(); }
};
Settings settings() { Settings s; s.bindings = default_bindings(); return s; }
} // namespace

TEST_F(Controllers, HotPlugStateAndLastUsedController) {
    app::Gamepads g(settings(), sink());
    ASSERT_TRUE(g.open());
    pump(g);
    EXPECT_FALSE(g.any());
    VirtualPad one, two;
    pump(g);
    EXPECT_TRUE(g.any()); EXPECT_EQ(names.size(), 1u);
    one.press(SDL_GAMEPAD_BUTTON_SOUTH, true); one.axis(SDL_GAMEPAD_AXIS_LEFTY, -1); one.axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 1);
    pump(g);
    EXPECT_EQ(last.buttons, 1u << in::A); EXPECT_EQ(last.y, -32767); EXPECT_EQ(last.x, 0); EXPECT_EQ(last.z, -32767);
    two.axis(SDL_GAMEPAD_AXIS_LEFTX, 0.3); pump(g);
    EXPECT_EQ(last.buttons, 1u << in::A);                         // a small movement does not take over
    two.press(SDL_GAMEPAD_BUTTON_WEST, true); pump(g);
    EXPECT_EQ(last.buttons, 1u << in::X); EXPECT_EQ(last.y, 0); EXPECT_EQ(names.size(), 2u);
    two.unplug(); pump(g);
    EXPECT_EQ(last.buttons, 1u << in::A); EXPECT_EQ(gone, 0);     // back to the one that is left
    one.unplug(); pump(g);
    EXPECT_EQ(gone, 1); EXPECT_FALSE(g.any());
    VirtualPad three; pump(g);
    EXPECT_TRUE(g.any());
}
TEST_F(Controllers, DeadZoneSensitivityInversionAndBindings) {
    Settings s = settings();
    s.right_dead_zone = 20; s.invert_y = true;
    s.bindings[size_t(Action::Jump)].pad = "rightshoulder"; s.bindings[size_t(Action::Block)].pad = "a";
    app::Gamepads g(s, sink());
    ASSERT_TRUE(g.open());
    VirtualPad p; pump(g);
    p.axis(SDL_GAMEPAD_AXIS_RIGHTX, 0.19); pump(g);
    EXPECT_EQ(last.rx, 0);
    p.axis(SDL_GAMEPAD_AXIS_RIGHTX, 0.21); pump(g);
    EXPECT_NEAR(std::abs(last.rx) / 32767.0, 0.25, 0.02);         // where the game's own dead zone ends
    p.axis(SDL_GAMEPAD_AXIS_RIGHTX, 0.6); pump(g);
    const int half = last.rx;
    s.stick_sensitivity = 2; g.set_settings(s);
    EXPECT_NEAR(std::abs(last.rx), 32767, 40); EXPECT_LT(std::abs(half), 25000);
    p.axis(SDL_GAMEPAD_AXIS_RIGHTX, 0); p.axis(SDL_GAMEPAD_AXIS_RIGHTY, -1); pump(g);
    const int up = last.ry;
    s.invert_y = false; g.set_settings(s);
    EXPECT_EQ(last.ry, -up); EXPECT_EQ(std::abs(up), 32767);
    p.press(SDL_GAMEPAD_BUTTON_SOUTH, true); pump(g);
    EXPECT_EQ(last.buttons, 1u << in::RB);
    p.press(SDL_GAMEPAD_BUTTON_BACK, true); pump(g); p.press(SDL_GAMEPAD_BUTTON_BACK, false); pump(g);
    EXPECT_EQ(keys, (std::vector<std::pair<int, bool>>{{1, true}, {1, false}})); // pause is the game's Escape
    g.focus(false);
    EXPECT_EQ(last, in::PadState{});
}
TEST_F(Controllers, UnknownControllerGetsAGenericLayout) {
    app::Gamepads g(settings(), sink());
    ASSERT_TRUE(g.open());
    VirtualPad p(false); pump(g);
    ASSERT_TRUE(g.any()); EXPECT_EQ(names.at(0), "Plain stick");
    p.press(0, true); p.axis(0, 1); pump(g);
    EXPECT_EQ(last.buttons, 1u << in::A); EXPECT_EQ(last.x, 32767);
    SDL_SetJoystickVirtualHat(p.j, 0, SDL_HAT_UP); p.axis(0, 0); pump(g);
    EXPECT_EQ(last.y, -32767);                                    // the direction pad walks by default
}
TEST_F(Controllers, EffectsReachTheMotorsAndStop) {
    Settings s = settings();
    s.vibration = 50;
    app::Gamepads g(s, sink());
    ASSERT_TRUE(g.open());
    VirtualPad p; pump(g);
    Com input, pad, effect;
    on_guest([&] { input = direct_input(); pad = game_pad(input, &effect); pad(Acquire); set_motors(effect, 65535, 32768); });
    pump(g);
    EXPECT_NEAR(p.low, 32768, 40); EXPECT_NEAR(p.high, 16384, 40);
    g.focus(false);
    EXPECT_EQ(p.low, 0); EXPECT_EQ(p.high, 0);
    on_guest([&] { effect.release(); pad.release(); input.release(); });
}
TEST(PadBindings, MatchTheGamesRegistryCodes) {
    const auto code = [](Action a) { return app::registry_code(*app::pad_target(kActions[size_t(a)])); };
    EXPECT_EQ(code(Action::MoveForward), 0x30004u); EXPECT_EQ(code(Action::Jump), 0x30015u); EXPECT_EQ(code(Action::Claws), 0x30006u);
    EXPECT_EQ(code(Action::CameraRight), 0x30008u); EXPECT_EQ(code(Action::Pause), 0x10001u);
}
