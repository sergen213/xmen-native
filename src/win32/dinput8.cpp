// DirectInput 8 for keyboard, mouse and game controllers. The game's side of it is described in docs/input.md.
//
// A Source is a physical thing (keyboard, mouse, controller slot) whose state the main thread writes through input.h. A Device
// is a COM object of the guest that reads one Source with its own data format, properties and event buffer.
#include "runtime/sync.h"
#include "win32/input.h"
#include "win32/internal.h"
#include <algorithm>
#include <bitset>
#include <cmath>
#include <deque>
#include <format>
#include <memory>
#include <mutex>
#include <numbers>
#include <optional>
#include <vector>

namespace xmn::win32 {
namespace {
constexpr uint32_t DI_OK = 0, DI_NOEFFECT = 1, DI_NOTATTACHED = 1, DI_BUFFEROVERFLOW = 1, DI_TRUNCATED = 8;
constexpr uint32_t DIERR_NOTFOUND = 0x80070002, DIERR_INVALIDPARAM = 0x80070057, DIERR_NOINTERFACE = 0x80004002, DIERR_UNSUPPORTED = 0x80004001,
    DIERR_OUTOFMEMORY = 0x8007000e, DIERR_OTHERAPPHASPRIO = 0x80070005, DIERR_READONLY = 0x80070005, DIERR_INPUTLOST = 0x8007001e,
    DIERR_ACQUIRED = 0x800700aa, DIERR_NOTACQUIRED = 0x8007000c, DIERR_DEVICENOTREG = 0x80040154, DIERR_NOAGGREGATION = 0x80040110,
    DIERR_OLDDIRECTINPUTVERSION = 0x8007047e, DIERR_BETADIRECTINPUTVERSION = 0x80070481, DIERR_NOTEXCLUSIVEACQUIRED = 0x80040205,
    DIERR_INCOMPLETEEFFECT = 0x80040206, DIERR_NOTBUFFERED = 0x80040207, DIERR_UNPLUGGED = 0x80040209, DIERR_MOREDATA = 0x80040202,
    E_HANDLE = 0x80070006, E_POINTER = 0x80004003;
constexpr uint32_t INFINITE_ = 0xffffffff;

struct Guid {
    uint32_t a; uint16_t b, c; uint8_t d[8];
    bool operator==(const Guid&) const = default;
};
static_assert(sizeof(Guid) == 16);
constexpr Guid di_guid(uint32_t a) { return {a, 0xc9f3, 0x11cf, {0xbf, 0xc7, 0x44, 0x45, 0x53, 0x54, 0, 0}}; }
constexpr Guid effect_guid(uint32_t a) { return {a, 0x8e33, 0x11d0, {0x9a, 0xd0, 0, 0xa0, 0xc9, 0xa0, 0x6e, 0x35}}; }
constexpr Guid system_guid(uint32_t a) { return {a, 0xd5a0, 0x11cf, {0xbf, 0xc7, 0x44, 0x45, 0x53, 0x54, 0, 0}}; }
constexpr Guid kXAxis = di_guid(0xa36d02e0), kYAxis = di_guid(0xa36d02e1), kZAxis = di_guid(0xa36d02e2), kButton = di_guid(0xa36d02f0),
    kPov = di_guid(0xa36d02f2), kRxAxis = di_guid(0xa36d02f4), kRyAxis = di_guid(0xa36d02f5);
constexpr Guid kKey{0x55728220, 0xd33c, 0x11cf, {0xbf, 0xc7, 0x44, 0x45, 0x53, 0x54, 0, 0}};
constexpr Guid kSysMouse = system_guid(0x6f1d2b60), kSysKeyboard = system_guid(0x6f1d2b61), kSysMouseEm = system_guid(0x6f1d2b80),
    kSysMouseEm2 = system_guid(0x6f1d2b81), kSysKeyboardEm = system_guid(0x6f1d2b82), kSysKeyboardEm2 = system_guid(0x6f1d2b83);
// The product names vendor and product; the game compares its text form with 028E045E-... to choose the default bindings.
constexpr uint32_t kXbox360 = 0x028e045e;
constexpr Guid kPadProduct{kXbox360, 0, 0, {0, 0, 'P', 'I', 'D', 'V', 'I', 'D'}};
constexpr Guid pad_instance(int slot) { return {0x786d6e00u + uint32_t(slot), 0x7061, 0x11db, {0x80, 1, 'x', 'm', 'n', 'p', 'a', 'd'}}; }
constexpr Guid kUnknown{0, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}};
constexpr Guid kDirectInput8A{0xbf798030, 0x483a, 0x4da2, {0xaa, 0x99, 0x5d, 0x64, 0xed, 0x36, 0x97, 0}},
    kDirectInput8W{0xbf798031, 0x483a, 0x4da2, {0xaa, 0x99, 0x5d, 0x64, 0xed, 0x36, 0x97, 0}},
    kDevice8A{0x54d41080, 0xdc15, 0x4833, {0xa4, 0x1b, 0x74, 0x8f, 0x73, 0xa3, 0x81, 0x79}},
    kDevice8W{0x54d41081, 0xdc15, 0x4833, {0xa4, 0x1b, 0x74, 0x8f, 0x73, 0xa3, 0x81, 0x79}},
    kEffect{0xe7e1f7c0, 0x88d2, 0x11d0, {0x9a, 0xd0, 0, 0xa0, 0xc9, 0xa0, 0x6e, 0x35}};

// Object types (DIDFT_*): kind in the low byte, instance number in the next two, attributes above.
enum : uint32_t { RELAXIS = 1, ABSAXIS = 2, AXIS = 3, PSHBUTTON = 4, BUTTON = 12, POV = 0x10, ACTUATOR = 0x01000000, OPTIONAL = 0x80000000 };
constexpr uint32_t kAnyInstance = 0x00ffff00;

// ---- sources -----------------------------------------------------------------------------------------------------
enum class Kind { Keyboard, Mouse, Pad };
struct Control {
    uint32_t type;                     // DIDFT_*
    uint32_t offset;                   // in the device's own layout
    const Guid* guid;
    uint16_t usage_page, usage;
    std::string name;
    bool is_axis() const { return type & AXIS; }
};
struct Source {
    Kind kind;
    int slot = 0;                      // controllers
    bool connected = true;
    std::string name = {};
    std::vector<Control> controls = {};
    std::vector<int32_t> value = {};        // per control: axis position or total of the counts, 0 or 0x80, direction or -1
};
constexpr int kPadAxes = 5, kMouseAxes = 3, kMouseButtons = 8;

struct KeyName { uint8_t code; const char* name; };
constexpr KeyName kKeyNames[] = {
    {0x01, "Esc"}, {0x02, "1"}, {0x03, "2"}, {0x04, "3"}, {0x05, "4"}, {0x06, "5"}, {0x07, "6"}, {0x08, "7"}, {0x09, "8"}, {0x0a, "9"}, {0x0b, "0"},
    {0x0c, "-"}, {0x0d, "="}, {0x0e, "Backspace"}, {0x0f, "Tab"}, {0x10, "Q"}, {0x11, "W"}, {0x12, "E"}, {0x13, "R"}, {0x14, "T"}, {0x15, "Y"},
    {0x16, "U"}, {0x17, "I"}, {0x18, "O"}, {0x19, "P"}, {0x1a, "["}, {0x1b, "]"}, {0x1c, "Enter"}, {0x1d, "Ctrl"}, {0x1e, "A"}, {0x1f, "S"},
    {0x20, "D"}, {0x21, "F"}, {0x22, "G"}, {0x23, "H"}, {0x24, "J"}, {0x25, "K"}, {0x26, "L"}, {0x27, ";"}, {0x28, "'"}, {0x29, "`"},
    {0x2a, "Shift"}, {0x2b, "\\"}, {0x2c, "Z"}, {0x2d, "X"}, {0x2e, "C"}, {0x2f, "V"}, {0x30, "B"}, {0x31, "N"}, {0x32, "M"}, {0x33, ","},
    {0x34, "."}, {0x35, "/"}, {0x36, "Right Shift"}, {0x37, "Num *"}, {0x38, "Alt"}, {0x39, "Space"}, {0x3a, "Caps Lock"}, {0x3b, "F1"},
    {0x3c, "F2"}, {0x3d, "F3"}, {0x3e, "F4"}, {0x3f, "F5"}, {0x40, "F6"}, {0x41, "F7"}, {0x42, "F8"}, {0x43, "F9"}, {0x44, "F10"},
    {0x45, "Num Lock"}, {0x46, "Scroll Lock"}, {0x47, "Num 7"}, {0x48, "Num 8"}, {0x49, "Num 9"}, {0x4a, "Num -"}, {0x4b, "Num 4"},
    {0x4c, "Num 5"}, {0x4d, "Num 6"}, {0x4e, "Num +"}, {0x4f, "Num 1"}, {0x50, "Num 2"}, {0x51, "Num 3"}, {0x52, "Num 0"}, {0x53, "Num Del"},
    {0x56, "OEM 102"}, {0x57, "F11"}, {0x58, "F12"}, {0x64, "F13"}, {0x65, "F14"}, {0x66, "F15"}, {0x70, "Kana"}, {0x73, "ABNT C1"},
    {0x79, "Convert"}, {0x7b, "No Convert"}, {0x7d, "Yen"}, {0x7e, "ABNT C2"}, {0x8d, "Num ="}, {0x90, "Prev Track"}, {0x91, "@"}, {0x92, ":"},
    {0x93, "_"}, {0x94, "Kanji"}, {0x95, "Stop"}, {0x99, "Next Track"}, {0x9c, "Num Enter"}, {0x9d, "Right Ctrl"}, {0xa0, "Mute"},
    {0xa1, "Calculator"}, {0xa2, "Play/Pause"}, {0xa4, "Media Stop"}, {0xae, "Volume Down"}, {0xb0, "Volume Up"}, {0xb2, "Web Home"},
    {0xb3, "Num ,"}, {0xb5, "Num /"}, {0xb7, "Prnt Scrn"}, {0xb8, "Right Alt"}, {0xc5, "Pause"}, {0xc7, "Home"}, {0xc8, "Up"}, {0xc9, "Page Up"},
    {0xcb, "Left"}, {0xcd, "Right"}, {0xcf, "End"}, {0xd0, "Down"}, {0xd1, "Page Down"}, {0xd2, "Insert"}, {0xd3, "Delete"}, {0xdb, "Left Windows"},
    {0xdc, "Right Windows"}, {0xdd, "Application"}, {0xde, "Power"}, {0xdf, "Sleep"}, {0xe3, "Wake"}, {0xe5, "Web Search"}, {0xe6, "Web Favorites"},
    {0xe7, "Web Refresh"}, {0xe8, "Web Stop"}, {0xe9, "Web Forward"}, {0xea, "Web Back"}, {0xeb, "My Computer"}, {0xec, "Mail"}, {0xed, "Media Select"},
};

struct Sources {
    Source keyboard{Kind::Keyboard}, mouse{Kind::Mouse}, pads[input::kMaxPads];
    std::array<int16_t, 256> key_index;
    Sources() {
        key_index.fill(-1);
        keyboard.name = "Keyboard";
        for (const auto& k : kKeyNames) {
            key_index[k.code] = int16_t(keyboard.controls.size());
            keyboard.controls.push_back({PSHBUTTON | uint32_t(k.code) << 8, k.code, &kKey, 0, 0, k.name});
        }
        mouse.name = "Mouse";
        const Guid* axes[] = {&kXAxis, &kYAxis, &kZAxis, &kRxAxis, &kRyAxis};
        const char* mouse_axes[] = {"X-axis", "Y-axis", "Wheel"};
        for (uint32_t i = 0; i < kMouseAxes; ++i) mouse.controls.push_back({RELAXIS | i << 8, i * 4, axes[i], 0, 0, mouse_axes[i]});
        for (uint32_t i = 0; i < kMouseButtons; ++i) mouse.controls.push_back({PSHBUTTON | (kMouseAxes + i) << 8, 12 + i, &kButton, 0, 0, std::format("Button {}", i)});
        const char* pad_axes[] = {"X Axis", "Y Axis", "Z Axis", "X Rotation", "Y Rotation"};
        for (int s = 0; s < input::kMaxPads; ++s) {
            Source& p = pads[s];
            p = {.kind = Kind::Pad, .slot = s, .connected = false, .name = kPadName};
            // The two motors are offered as force feedback on the first two axes.
            for (uint32_t i = 0; i < kPadAxes; ++i) p.controls.push_back({ABSAXIS | i << 8 | (i < 2 ? uint32_t(ACTUATOR) : 0), i * 4, axes[i], 1, uint16_t(0x30 + i), pad_axes[i]});
            p.controls.push_back({POV, 32, &kPov, 1, 0x39, "Hat Switch"});
            for (uint32_t i = 0; i < input::kPadButtons; ++i) p.controls.push_back({PSHBUTTON | i << 8, 48 + i, &kButton, 9, uint16_t(i + 1), std::format("Button {}", i)});
        }
        for (Source* s : all()) s->value.assign(s->controls.size(), 0);
        for (Source& p : pads) p.value[kPadAxes] = -1;
    }
    std::array<Source*, 2 + input::kMaxPads> all() {
        std::array<Source*, 2 + input::kMaxPads> out{&mouse, &keyboard};
        for (int s = 0; s < input::kMaxPads; ++s) out[size_t(2 + s)] = &pads[s];
        return out;
    }
    static constexpr const char* kPadName = "Controller (XBOX 360 For Windows)";
};

// ---- COM objects -------------------------------------------------------------------------------------------------
// The A and W interfaces of an object share one reference count.
struct Com {
    addr face[2]{};                    // A, W
    uint32_t refs = 1;
};
struct DirectInput : Com {};

struct AxisScale { int32_t low = 0, high = 65535; uint32_t dead = 0, saturation = 10000; };
struct Event { uint32_t offset, data, time, sequence, app; };
struct Effect;
enum class Status { Unacquired, Acquired, Lost };
enum : uint32_t { EXCLUSIVE = 1, NONEXCLUSIVE = 2, FOREGROUND = 4, BACKGROUND = 8 };

struct Device : Com {
    Source* source = nullptr;
    Status status = Status::Unacquired;
    bool unplugged = false;            // the controller went away while acquired; the game is told after its next read
    uint32_t level = NONEXCLUSIVE | BACKGROUND;
    // Data format. Offsets are per control, -1 = not part of it.
    bool has_format = false, relative = false;
    uint32_t data_size = 0;
    std::vector<int32_t> offset;
    std::vector<uint32_t> app;
    std::vector<uint32_t> spare_povs;  // POVs of the format that the device does not have; they read as centred
    std::vector<AxisScale> scale;
    std::vector<int32_t> last;         // axis position at the last read, for relative axes
    std::bitset<256> pressed;          // went down since the last read
    // Buffered data
    std::deque<Event> events;
    uint32_t capacity = 0;
    bool overflow = false;
    uint32_t event_handle = 0;
    // Force feedback
    uint32_t gain = 10000;
    bool actuators = true, paused = false;
    int64_t paused_at = 0;
    std::vector<Effect*> effects;

    explicit Device(Source& s) : source(&s), relative(s.kind == Kind::Mouse) {
        const size_t n = s.controls.size();
        offset.assign(n, -1); app.assign(n, 0); scale.resize(n); last.assign(n, 0);
    }
};

struct Envelope { uint32_t size, attack_level, attack_time, fade_level, fade_time; };
struct Effect : Com {
    Device* device = nullptr;          // holds a reference
    uint32_t kind = 0;                 // index into kEffects
    uint32_t duration = INFINITE_, sample_period = 0, gain = 10000, trigger = INFINITE_, trigger_repeat = 0, start_delay = 0;
    std::vector<uint32_t> axes;        // control numbers
    std::vector<int32_t> direction;
    uint32_t coordinates = 0;          // 0x10 Cartesian, 0x20 polar, 0x40 spherical
    std::optional<Envelope> envelope;
    std::array<int32_t, 4> force{};    // the type specific parameters
    bool has_force = false;
    bool playing = false;
    int64_t started = 0;               // microseconds
    uint32_t iterations = 1;
};
struct EffectType { Guid guid; uint32_t type; const char* name; uint32_t force_bytes; };
constexpr uint32_t kCommonEffect = 0x200 | 0x400 | 0x8000; // attack, fade, start delay
constexpr EffectType kEffects[] = {
    {effect_guid(0x13541c20), 1 | kCommonEffect, "Constant", 4}, {effect_guid(0x13541c21), 2 | kCommonEffect, "Ramp Force", 8},
    {effect_guid(0x13541c22), 3 | kCommonEffect, "Square Wave", 16}, {effect_guid(0x13541c23), 3 | kCommonEffect, "Sine Wave", 16},
    {effect_guid(0x13541c24), 3 | kCommonEffect, "Triangle Wave", 16}, {effect_guid(0x13541c25), 3 | kCommonEffect, "Sawtooth Up", 16},
    {effect_guid(0x13541c26), 3 | kCommonEffect, "Sawtooth Down", 16},
};
enum EffectKind : uint32_t { Constant, Ramp, Square, Sine, Triangle, SawUp, SawDown };

struct Vtables { addr input[2]{}, device[2]{}, effect = 0; } g_vt;
std::mutex g_mutex;                    // everything below; never held while the guest is called
std::vector<Device*> g_devices;
input::Options g_input_options;
bool g_focus = false;
uint32_t g_window = 0;                 // the window of the last SetCooperativeLevel
uint32_t g_sequence = 0;
double g_mouse_rest[2]{}, g_wheel_rest = 0;
Sources& sources() { static Sources s; return s; }

int64_t now_us() { return clock_ns() / 1000; }

template <class T> T& host(ComObject* o) { return *static_cast<T*>(reinterpret_cast<Com*>(o->host)); }
bool is_wide(const ComObject* o) { return o->vtable == g_vt.device[1] || o->vtable == g_vt.input[1]; }
addr make_face(Com& c, addr vtable, int which) {
    if (!c.face[which]) c.face[which] = make_com_object(vtable, &c);
    return c.face[which];
}
void free_faces(Com& c) { for (const addr f : c.face) if (f) guest::free(f); }
uint32_t c_AddRef(ComObject* o) { std::lock_guard l(g_mutex); return ++host<Com>(o).refs; }

// ---- values ------------------------------------------------------------------------------------------------------
int32_t scaled(const AxisScale& a, int32_t raw) {
    const int64_t centre = (int64_t(a.low) + a.high) / 2;
    const double way = std::min(std::abs(double(raw)) / 32767, 1.0) * 10000;
    if (way <= a.dead) return int32_t(centre);
    const double part = way >= a.saturation ? 1 : (way - a.dead) / (double(a.saturation) - a.dead);
    return int32_t(raw >= 0 ? centre + std::llround(part * double(a.high - centre)) : centre - std::llround(part * double(centre - a.low)));
}
int32_t position(const Device& d, size_t i, int32_t raw) { return d.source->kind == Kind::Pad && d.source->controls[i].is_axis() ? scaled(d.scale[i], raw) : raw; }

void stop_effects(Device& d);
void lose(Device& d, Status s) { d.status = s; d.unplugged = false; stop_effects(d); }
void signal(const Device& d) {
    if (d.event_handle) if (const auto e = handles().as<EventObject>(d.event_handle)) e->set();
}
void trigger_effects(Device& d, size_t control, bool down);

// One control of a source has a new value. Simultaneous changes share a sequence number.
void change(Source& s, size_t i, int32_t value, uint32_t sequence) {
    const int32_t old = s.value[i];
    if (old == value) return;
    s.value[i] = value;
    const Control& c = s.controls[i];
    for (Device* d : g_devices) {
        if (d->source != &s || d->status != Status::Acquired) continue;
        if (c.type & BUTTON) {
            if (value) d->pressed.set(i);
            if (!d->effects.empty()) trigger_effects(*d, i, value);
        }
        if (d->offset[i] < 0) continue;
        uint32_t data = uint32_t(position(*d, i, value));
        if (c.is_axis()) {
            const uint32_t before = uint32_t(position(*d, i, old));
            if (data == before) continue;
            if (d->relative) data -= before;
        }
        if (d->capacity) {
            if (d->events.size() == d->capacity) { d->events.pop_front(); d->overflow = true; } // the oldest is lost
            d->events.push_back({uint32_t(d->offset[i]), data, now_ms(), sequence, d->app[i]});
        }
        signal(*d);
    }
}

// ---- texts and structures of the guest ---------------------------------------------------------------------------
void put_text(uint8_t* to, std::string_view text, bool wide) { // char or wchar_t [260]
    const size_t n = std::min<size_t>(text.size(), 259);
    for (size_t i = 0; i <= n; ++i) {
        const char c = i < n ? text[i] : '\0';
        if (wide) { to[2 * i] = uint8_t(c); to[2 * i + 1] = 0; } else to[i] = uint8_t(c);
    }
}
template <class T> void put(uint8_t* to, const T& v) { std::memcpy(to, &v, sizeof v); }

const Guid& instance_of(const Source& s) {
    static const Guid pads[] = {pad_instance(0), pad_instance(1), pad_instance(2), pad_instance(3)};
    static_assert(std::size(pads) == input::kMaxPads);
    return s.kind == Kind::Mouse ? kSysMouse : s.kind == Kind::Keyboard ? kSysKeyboard : pads[s.slot];
}
const Guid& product_of(const Source& s) { return s.kind == Kind::Pad ? kPadProduct : instance_of(s); }
uint32_t type_of(const Source& s) { return s.kind == Kind::Mouse ? 0x212 : s.kind == Kind::Keyboard ? 0x413 : 0x10215; } // class, subtype, HID
std::string product_name(const Source& s) { return s.kind == Kind::Pad ? Sources::kPadName : s.name; }
bool listed(const Source& s) { return s.kind != Kind::Pad || s.connected || (s.slot == 0 && g_input_options.pad_always_listed); }

// The size names the version of the structure and tells A from W.
constexpr uint32_t kDeviceA = 580, kDeviceW = 1100, kObjectA = 316, kObjectW = 576, kEffectInfoA = 292, kEffectInfoW = 552;
bool fill_device(const Source& s, uint8_t* to) {
    uint32_t size;
    std::memcpy(&size, to, 4);
    const bool wide = size == kDeviceW || size == 1080;
    if (!wide && size != kDeviceA && size != 560) return false; // the DirectX 3 forms end before the driver's GUID
    std::memset(to + 4, 0, size - 4);
    const size_t text = wide ? 520 : 260;
    put(to + 4, instance_of(s)); put(to + 20, product_of(s)); put(to + 36, type_of(s));
    put_text(to + 40, s.name, wide); put_text(to + 40 + text, product_name(s), wide);
    if (size == kDeviceA || size == kDeviceW) {
        uint8_t* tail = to + 40 + 2 * text;
        if (s.kind == Kind::Pad) { put(tail, kPadProduct); put(tail + 16, uint16_t(1)); put(tail + 18, uint16_t(5)); }
        else { put(tail + 16, uint16_t(1)); put(tail + 18, uint16_t(s.kind == Kind::Mouse ? 2 : 6)); }
    }
    return true;
}
bool fill_object(const Device& d, size_t i, uint8_t* to) {
    uint32_t size;
    std::memcpy(&size, to, 4);
    const bool wide = size == kObjectW || size == 552;
    if (!wide && size != kObjectA && size != 292) return false;
    std::memset(to + 4, 0, size - 4);
    const Control& c = d.source->controls[i];
    put(to + 4, *c.guid);
    put(to + 20, c.offset); put(to + 24, c.type);
    put(to + 28, uint32_t(c.is_axis() ? 0x100 : 0) | (c.type & ACTUATOR ? 1u : 0u)); // position, takes part in force feedback
    put_text(to + 32, c.name, wide);
    if (size == kObjectA || size == kObjectW) {
        uint8_t* tail = to + 32 + (wide ? 520 : 260);
        // The game scales the speed of each motor by the resolution and truncates to integers (0x62ad00), so it must not be small.
        if (c.type & ACTUATOR) { put(tail, 10000u); put(tail + 4, 10000u); }
        put(tail + 12, c.usage_page); put(tail + 14, c.usage);
    }
    return true;
}

// ---- finding a control -------------------------------------------------------------------------------------------
enum : uint32_t { BY_DEVICE = 0, BY_OFFSET = 1, BY_ID = 2, BY_USAGE = 3 };
int find_control(const Device& d, uint32_t what, uint32_t how) {
    const auto& c = d.source->controls;
    for (size_t i = 0; i < c.size(); ++i) {
        const bool hit = how == BY_OFFSET ? (d.has_format ? d.offset[i] >= 0 && uint32_t(d.offset[i]) == what : c[i].offset == what)
            : how == BY_ID ? (c[i].type & what & 0xff) && ((c[i].type ^ what) & kAnyInstance) == 0
            : how == BY_USAGE && c[i].usage_page && (uint32_t(c[i].usage_page) << 16 | c[i].usage) == what;
        if (hit) return int(i);
    }
    return -1;
}

// ---- device: life ------------------------------------------------------------------------------------------------
void drop_device(Device& d) {          // g_mutex held
    if (--d.refs) return;
    std::erase(g_devices, &d);
    free_faces(d);
    delete &d;
}
uint32_t v_Release(ComObject* o) {
    std::lock_guard l(g_mutex);
    Device& d = host<Device>(o);
    const uint32_t left = d.refs - 1;
    drop_device(d);
    return left;
}
uint32_t v_QueryInterface(ComObject* o, const Guid* iid, addr* out) {
    if (!out || !iid) return E_POINTER;
    std::lock_guard l(g_mutex);
    Device& d = host<Device>(o);
    if (*iid == kDevice8A) *out = make_face(d, g_vt.device[0], 0);
    else if (*iid == kDevice8W) *out = make_face(d, g_vt.device[1], 1);
    else if (*iid == kUnknown) *out = d.face[0] ? d.face[0] : d.face[1];
    else { *out = 0; return DIERR_NOINTERFACE; }
    ++d.refs;
    return DI_OK;
}
uint32_t v_Initialize(ComObject*, uint32_t, uint32_t, const Guid*) { return DI_OK; }
uint32_t v_RunControlPanel(ComObject*, uint32_t, uint32_t) { return DI_OK; }

// ---- device: description -----------------------------------------------------------------------------------------
uint32_t v_GetCapabilities(ComObject* o, uint32_t* c) {
    if (!c || (c[0] != 44 && c[0] != 24)) return DIERR_INVALIDPARAM;
    std::lock_guard l(g_mutex);
    const Source& s = *host<Device>(o).source;
    uint32_t axes = 0, buttons = 0, povs = 0;
    for (const Control& x : s.controls) { axes += x.is_axis(); buttons += (x.type & BUTTON) != 0; povs += (x.type & POV) != 0; }
    const bool pad = s.kind == Kind::Pad;
    c[1] = uint32_t(s.connected) | (pad ? 0x100 | 0x200 | 0x400 | 0x8000 : 0); // attached, force feedback with attack, fade and delay
    c[2] = type_of(s); c[3] = axes; c[4] = buttons; c[5] = povs;
    if (c[0] == 44) { c[6] = c[7] = pad ? 10000 : 0; c[8] = c[9] = c[10] = 0; }
    return DI_OK;
}
uint32_t v_GetDeviceInfo(ComObject* o, uint8_t* info) {
    if (!info) return E_POINTER;
    std::lock_guard l(g_mutex);
    return fill_device(*host<Device>(o).source, info) ? DI_OK : DIERR_INVALIDPARAM;
}
uint32_t v_GetObjectInfo(ComObject* o, uint8_t* info, uint32_t what, uint32_t how) {
    if (!info) return E_POINTER;
    std::lock_guard l(g_mutex);
    const Device& d = host<Device>(o);
    const int i = how == BY_DEVICE ? -1 : find_control(d, what, how);
    if (i < 0) return how == BY_DEVICE || how > BY_USAGE ? DIERR_INVALIDPARAM : DIERR_NOTFOUND;
    return fill_object(d, size_t(i), info) ? DI_OK : DIERR_INVALIDPARAM;
}
uint32_t v_EnumObjects(ComObject* o, uint32_t callback, uint32_t context, uint32_t filter) {
    if (!callback) return DIERR_INVALIDPARAM;
    Device& d = host<Device>(o);
    const uint32_t size = is_wide(o) ? kObjectW : kObjectA;
    const addr info = alloc(size);
    if (!info) return DIERR_OUTOFMEMORY;
    for (size_t i = 0; i < d.source->controls.size(); ++i) { // the list of controls never changes
        const uint32_t type = d.source->controls[i].type;
        if ((filter & 0xff) && !(filter & type & 0xff)) continue;
        if ((filter & kAnyInstance) && (filter & kAnyInstance) != kAnyInstance && ((filter ^ type) & kAnyInstance)) continue;
        if ((filter & 0x7f000000) & ~type) continue;         // attributes such as "takes part in force feedback"
        ref<uint32_t>(info) = size;
        { std::lock_guard l(g_mutex); fill_object(d, i, ptr<uint8_t>(info)); }
        if (!call(callback, {info, context})) break;
    }
    guest::free(info);
    return DI_OK;
}

// ---- device: properties ------------------------------------------------------------------------------------------
enum Property : uint32_t {
    BUFFERSIZE = 1, AXISMODE, GRANULARITY, RANGE, DEADZONE, SATURATION, FFGAIN, FFLOAD, AUTOCENTER, CALIBRATIONMODE, CALIBRATION, GUIDANDPATH,
    INSTANCENAME, PRODUCTNAME, JOYSTICKID, GETPORTDISPLAYNAME, PHYSICALRANGE = 18, LOGICALRANGE, KEYNAME, CPOINTS, APPDATA, SCANCODE, VIDPID, USERNAME, TYPENAME
};
struct PropHeader { uint32_t size, header_size, object, how; };
constexpr uint32_t kDword = 20, kRange = 24, kString = 536, kPath = 552;

// Properties are named by small integers in place of a GUID pointer.
uint32_t property_size(uint32_t p) {
    switch (p) {
    case RANGE: case PHYSICALRANGE: case LOGICALRANGE: return kRange;
    case INSTANCENAME: case PRODUCTNAME: case KEYNAME: case GETPORTDISPLAYNAME: case USERNAME: case TYPENAME: return kString;
    case GUIDANDPATH: return kPath;
    case CPOINTS: return 84;
    default: return kDword;
    }
}
bool valid_header(const PropHeader* h, uint32_t p) {
    return h && h->header_size == sizeof(PropHeader) && h->size == property_size(p) && h->how <= BY_USAGE && (h->how != BY_DEVICE || h->object == 0);
}

uint32_t v_GetProperty(ComObject* o, uint32_t p, PropHeader* h) {
    if (p >= 0x10000) return DIERR_UNSUPPORTED;
    if (!valid_header(h, p)) return DIERR_INVALIDPARAM;
    std::lock_guard l(g_mutex);
    const Device& d = host<Device>(o);
    const Source& s = *d.source;
    auto* out = reinterpret_cast<uint32_t*>(h + 1);
    auto* bytes = reinterpret_cast<uint8_t*>(h + 1);
    int i = -1;
    if (h->how != BY_DEVICE) {
        i = find_control(d, h->object, h->how);
        if (i < 0) return DIERR_NOTFOUND;
    }
    switch (p) {
    case BUFFERSIZE: *out = d.capacity; return DI_OK;
    case AXISMODE: *out = d.relative; return DI_OK;
    case FFGAIN: *out = d.gain; return DI_OK;
    case FFLOAD: *out = 0; return s.kind == Kind::Pad ? d.status == Status::Acquired && d.level & EXCLUSIVE ? DI_OK : DIERR_NOTEXCLUSIVEACQUIRED : DIERR_UNSUPPORTED;
    case AUTOCENTER: *out = 0; return s.kind == Kind::Pad ? DI_OK : DIERR_UNSUPPORTED;
    case CALIBRATIONMODE: *out = 0; return DI_OK;
    case INSTANCENAME: case USERNAME: case TYPENAME:
        if (p != INSTANCENAME) return DI_NOEFFECT;            // no action map, no type name
        put_text(bytes, s.name, true); return DI_OK;
    case PRODUCTNAME: put_text(bytes, product_name(s), true); return DI_OK;
    case GUIDANDPATH:
        if (s.kind != Kind::Pad) return DIERR_UNSUPPORTED;
        put(bytes, Guid{0x4d1e55b2, 0xf16f, 0x11cf, {0x88, 0xcb, 0, 0x11, 0x11, 0, 0, 0x30}}); // the class of HID devices
        put_text(bytes + 16, std::format(R"(\\?\hid#vid_045e&pid_028e#{}&xmn)", s.slot + 1), true);
        return DI_OK;
    case JOYSTICKID: *out = uint32_t(s.slot); return s.kind == Kind::Pad ? DI_OK : DIERR_UNSUPPORTED;
    case VIDPID: *out = kXbox360; return s.kind == Kind::Pad ? DI_OK : DIERR_UNSUPPORTED;
    default: break;
    }
    if (i < 0) return DIERR_UNSUPPORTED;                      // the rest belongs to one control
    const Control& c = s.controls[size_t(i)];
    const AxisScale& a = d.scale[size_t(i)];
    const bool pad_axis = s.kind == Kind::Pad && c.is_axis();
    switch (p) {
    case GRANULARITY: *out = s.kind == Kind::Mouse && i == 2 ? 120 : 1; return c.is_axis() ? DI_OK : DIERR_UNSUPPORTED;
    case RANGE: case LOGICALRANGE: case PHYSICALRANGE:
        if (!c.is_axis()) return DIERR_UNSUPPORTED;
        out[0] = pad_axis ? p == RANGE ? uint32_t(a.low) : uint32_t(-32767) : 0x80000000; // no limits for the mouse
        out[1] = pad_axis ? p == RANGE ? uint32_t(a.high) : 32767u : 0x7fffffff;
        return DI_OK;
    case DEADZONE: *out = a.dead; return pad_axis ? DI_OK : DIERR_UNSUPPORTED;
    case SATURATION: *out = a.saturation; return pad_axis ? DI_OK : DIERR_UNSUPPORTED;
    case KEYNAME: put_text(bytes, c.name, true); return DI_OK;
    case SCANCODE: *out = c.offset; return s.kind == Kind::Keyboard ? DI_OK : DIERR_UNSUPPORTED;
    case APPDATA: *out = d.app[size_t(i)]; return DI_OK;
    default: return DIERR_UNSUPPORTED;
    }
}

uint32_t v_SetProperty(ComObject* o, uint32_t p, const PropHeader* h) {
    if (p >= 0x10000) return DIERR_UNSUPPORTED;
    if (!valid_header(h, p)) return DIERR_INVALIDPARAM;
    std::lock_guard l(g_mutex);
    Device& d = host<Device>(o);
    const auto* in = reinterpret_cast<const uint32_t*>(h + 1);
    const bool pad = d.source->kind == Kind::Pad, acquired = d.status == Status::Acquired;
    switch (p) {
    case BUFFERSIZE:
        if (h->how != BY_DEVICE) return DIERR_UNSUPPORTED;
        if (acquired) return DIERR_ACQUIRED;
        d.capacity = std::min(*in, 65536u);                   // "as much as possible" is asked for with 0xffffffff
        d.events.clear(); d.overflow = false;
        return DI_OK;
    case AXISMODE:
        if (h->how != BY_DEVICE) return DIERR_UNSUPPORTED;
        if (*in > 1) return DIERR_INVALIDPARAM;
        if (acquired) return DIERR_ACQUIRED;
        d.relative = *in;
        return DI_OK;
    case FFGAIN:
        if (!pad) return DIERR_UNSUPPORTED;
        if (h->how != BY_DEVICE || *in > 10000) return DIERR_INVALIDPARAM;
        d.gain = *in;
        return DI_OK;
    case AUTOCENTER:                                          // motors have no centre: only "off" can be had
        if (!pad) return DIERR_UNSUPPORTED;
        if (*in > 1) return DIERR_INVALIDPARAM;
        return acquired ? DIERR_ACQUIRED : *in ? DIERR_UNSUPPORTED : DI_OK;
    case CALIBRATIONMODE: return DI_OK;
    case APPDATA: {
        const int i = h->how == BY_DEVICE ? -1 : find_control(d, h->object, h->how);
        if (i < 0) return DIERR_NOTFOUND;
        if (acquired) return DIERR_ACQUIRED;
        d.app[size_t(i)] = *in;
        return DI_OK;
    }
    case RANGE: case DEADZONE: case SATURATION: {
        if (!pad) return DIERR_UNSUPPORTED;
        if (p == RANGE ? int32_t(in[0]) >= int32_t(in[1]) : *in > 10000) return DIERR_INVALIDPARAM;
        const auto apply = [&](AxisScale& a) {
            if (p == RANGE) { a.low = int32_t(in[0]); a.high = int32_t(in[1]); }
            else if (p == DEADZONE) a.dead = *in;
            else a.saturation = *in;
        };
        if (h->how == BY_DEVICE) { for (size_t i = 0; i < kPadAxes; ++i) apply(d.scale[i]); return DI_OK; }
        const int i = find_control(d, h->object, h->how);
        if (i < 0) return DIERR_NOTFOUND;
        if (!d.source->controls[size_t(i)].is_axis()) return DIERR_UNSUPPORTED;
        apply(d.scale[size_t(i)]);
        return DI_OK;
    }
    case GRANULARITY: case FFLOAD: case GUIDANDPATH: case PRODUCTNAME: case JOYSTICKID: case GETPORTDISPLAYNAME: case PHYSICALRANGE: case LOGICALRANGE:
    case KEYNAME: case SCANCODE: case VIDPID: case USERNAME: case TYPENAME: return DIERR_READONLY;
    default: return DIERR_UNSUPPORTED;
    }
}

// ---- device: data format and access ------------------------------------------------------------------------------
struct FormatObject { Ptr<const Guid> guid; uint32_t offset, type, flags; };
struct DataFormat { uint32_t size, object_size, flags, data_size, count; Ptr<const FormatObject> objects; };
static_assert(sizeof(FormatObject) == 16 && sizeof(DataFormat) == 24);

uint32_t v_SetDataFormat(ComObject* o, const DataFormat* f) {
    if (!f) return E_POINTER;
    if (f->size != sizeof(DataFormat) || f->object_size != sizeof(FormatObject) || f->data_size % 4 || (f->count && !f->objects)) return DIERR_INVALIDPARAM;
    std::lock_guard l(g_mutex);
    Device& d = host<Device>(o);
    if (d.status == Status::Acquired) return DIERR_ACQUIRED;
    const auto& controls = d.source->controls;
    std::vector<int32_t> offsets(controls.size(), -1);
    std::vector<uint32_t> spare;
    for (uint32_t n = 0; n < f->count; ++n) {
        const FormatObject& want = f->objects.get()[n];
        const uint32_t kinds = want.type & 0xff, aspect = want.flags & 0xf00;
        const bool number = kinds & (AXIS | POV);             // four bytes; a button has one
        if (want.offset + (number ? 4 : 1) > f->data_size || (number && want.offset % 4)) return DIERR_INVALIDPARAM;
        size_t i = 0;
        // Velocity, acceleration and force are never offered.
        for (; i < controls.size(); ++i) {
            const Control& c = controls[i];
            if (offsets[i] < 0 && (c.type & kinds) && (aspect <= 0x100) && (!want.guid || *want.guid == *c.guid)
                && ((want.type & kAnyInstance) == kAnyInstance || ((want.type ^ c.type) & kAnyInstance) == 0)) break;
        }
        if (i < controls.size()) offsets[i] = int32_t(want.offset);
        else if (!(want.type & OPTIONAL)) return DIERR_INVALIDPARAM;
        else if (kinds & POV) spare.push_back(want.offset);
    }
    d.offset = std::move(offsets);
    d.spare_povs = std::move(spare);
    d.data_size = f->data_size;
    if (f->flags & 3) d.relative = f->flags & 2;
    d.has_format = true;
    d.events.clear(); d.overflow = false;
    return DI_OK;
}
uint32_t v_SetCooperativeLevel(ComObject* o, uint32_t window, uint32_t level) {
    const bool exclusive = level & EXCLUSIVE, foreground = level & FOREGROUND;
    if (exclusive == bool(level & NONEXCLUSIVE) || foreground == bool(level & BACKGROUND) || level & ~0x1fu) return DIERR_INVALIDPARAM;
    if (!window && (exclusive || foreground)) return E_HANDLE;
    std::lock_guard l(g_mutex);
    Device& d = host<Device>(o);
    if (d.status == Status::Acquired) return DIERR_ACQUIRED;
    if (exclusive && !foreground && d.source->kind != Kind::Pad) return DIERR_UNSUPPORTED;
    d.level = level;
    if (window) g_window = window;
    return DI_OK;
}
uint32_t v_SetEventNotification(ComObject* o, uint32_t handle) {
    std::lock_guard l(g_mutex);
    Device& d = host<Device>(o);
    if (d.status == Status::Acquired) return DIERR_ACQUIRED;
    d.event_handle = handle;
    return DI_OK;
}
uint32_t v_Acquire(ComObject* o) {
    std::lock_guard l(g_mutex);
    Device& d = host<Device>(o);
    if (d.status == Status::Acquired) return DI_NOEFFECT;
    if (!d.has_format) return DIERR_INVALIDPARAM;
    d.status = Status::Unacquired;
    if (d.level & FOREGROUND && !g_focus) return DIERR_OTHERAPPHASPRIO;
    if (!d.source->connected) return DIERR_UNPLUGGED;
    if (d.level & EXCLUSIVE)
        for (const Device* other : g_devices)
            if (other != &d && other->source == d.source && other->status == Status::Acquired && other->level & EXCLUSIVE) return DIERR_OTHERAPPHASPRIO;
    d.status = Status::Acquired;
    d.unplugged = false;
    d.events.clear(); d.overflow = false;
    d.pressed.reset();
    for (size_t i = 0; i < d.last.size(); ++i) d.last[i] = position(d, i, d.source->value[i]);
    return DI_OK;
}
uint32_t v_Unacquire(ComObject* o) {
    std::lock_guard l(g_mutex);
    Device& d = host<Device>(o);
    const bool was = d.status == Status::Acquired;
    lose(d, Status::Unacquired);
    return was ? DI_OK : DI_NOEFFECT;
}
// A lost device says so until the game tries to acquire it, then it is simply not acquired.
uint32_t access(const Device& d) { return d.status == Status::Acquired ? DI_OK : d.status == Status::Lost ? DIERR_INPUTLOST : DIERR_NOTACQUIRED; }
// The game reads the controller at one place (0x62b400) and looks for a lost one at another (0x613ff0), which must see it first to
// show its message. So the loss follows a successful read.
void after_read(Device& d) { if (d.unplugged) lose(d, Status::Lost); }

uint32_t v_Poll(ComObject* o) {
    std::lock_guard l(g_mutex);
    const uint32_t r = access(host<Device>(o));
    return r ? r : DI_NOEFFECT;                               // nothing here needs polling
}
uint32_t v_GetDeviceState(ComObject* o, uint32_t size, uint8_t* out) {
    if (!out) return DIERR_INVALIDPARAM;
    std::lock_guard l(g_mutex);
    Device& d = host<Device>(o);
    if (const uint32_t r = access(d)) return r;
    if (size != d.data_size) return DIERR_INVALIDPARAM;
    std::memset(out, 0, size);
    const Source& s = *d.source;
    for (size_t i = 0; i < s.controls.size(); ++i) {
        if (d.offset[i] < 0) continue;
        uint8_t* to = out + d.offset[i];
        const uint32_t type = s.controls[i].type;
        if (type & BUTTON) *to = s.value[i] || (d.pressed[i] && g_input_options.keep_short_presses) ? 0x80 : 0;
        else {
            const int32_t v = position(d, i, s.value[i]);
            put(to, d.relative && type & AXIS ? int32_t(uint32_t(v) - uint32_t(d.last[i])) : v);
            d.last[i] = v;
        }
    }
    d.pressed.reset();
    for (const uint32_t at : d.spare_povs) put(out + at, -1);
    after_read(d);
    return DI_OK;
}
uint32_t v_GetDeviceData(ComObject* o, uint32_t size, uint8_t* out, uint32_t* count, uint32_t flags) {
    if (!count || (size != 16 && size != 20) || flags & ~1u) return DIERR_INVALIDPARAM; // 16 without the application's own value
    std::lock_guard l(g_mutex);
    Device& d = host<Device>(o);
    if (const uint32_t r = access(d)) return r;
    if (!d.capacity) return DIERR_NOTBUFFERED;
    const uint32_t n = std::min(*count, uint32_t(d.events.size()));
    if (out) for (uint32_t i = 0; i < n; ++i) std::memcpy(out + i * size, &d.events[i], size);
    const uint32_t result = d.overflow ? DI_BUFFEROVERFLOW : DI_OK;
    if (!(flags & 1)) { d.events.erase(d.events.begin(), d.events.begin() + n); d.overflow = false; } // 1 = peek
    *count = n;
    after_read(d);
    return result;
}
uint32_t v_SendDeviceData(ComObject*, uint32_t, uint32_t, uint32_t*, uint32_t) { return DIERR_UNSUPPORTED; } // no lights to set

// ---- force feedback ----------------------------------------------------------------------------------------------
void stop_effects(Device& d) { for (Effect* e : d.effects) e->playing = false; }
void play(Effect& e, uint32_t iterations) { e.playing = iterations != 0; e.iterations = iterations; e.started = now_us(); }
void trigger_effects(Device& d, size_t control, bool down) {
    for (Effect* e : d.effects) {
        if (e->trigger != control || !e->has_force) continue;
        if (down) play(*e, e->trigger_repeat == INFINITE_ ? 1 : INFINITE_); else e->playing = false;
    }
}
// Total length in microseconds, or -1 for one without an end.
int64_t length_of(const Effect& e) { return e.duration == INFINITE_ || e.iterations == INFINITE_ ? -1 : int64_t(e.duration) * e.iterations; }
bool alive(Effect& e, int64_t now) {
    if (e.playing && length_of(e) >= 0 && now - e.started >= int64_t(e.start_delay) + length_of(e)) e.playing = false;
    return e.playing;
}
// Unit vector of the force: how much of it goes to the first and the second axis.
std::array<double, 2> direction_of(const Effect& e) {
    if (e.axes.size() < 2 || e.direction.size() < 2) return {1, 1};
    double x = e.direction[0], y = e.direction[1];
    if (e.coordinates != 0x10) {                              // hundredths of a degree
        const double turn = x * std::numbers::pi / 18000;
        x = e.coordinates == 0x20 ? std::sin(turn) : std::cos(turn);
        y = e.coordinates == 0x20 ? -std::cos(turn) : std::sin(turn);
    }
    const double length = std::hypot(x, y);
    return length > 0 ? std::array{x / length, y / length} : std::array{1.0, 1.0};
}
double strength(const Effect& e, int64_t now) {               // 0 to 1, or more where both motors take a full force
    int64_t t = now - e.started - e.start_delay;
    if (t < 0) return 0;
    if (e.duration != INFINITE_ && e.duration) t %= e.duration;
    double level = 0, offset = 0;
    if (e.kind == Constant) level = std::abs(double(e.force[0]));
    else if (e.kind == Ramp) level = std::abs(e.duration == INFINITE_ || !e.duration ? e.force[0] : e.force[0] + double(e.force[1] - e.force[0]) * double(t) / e.duration);
    else { level = std::abs(double(e.force[0])); offset = e.force[1]; }
    if (e.envelope) {
        const Envelope& v = *e.envelope;
        if (t < v.attack_time) level = v.attack_level + (level - v.attack_level) * double(t) / v.attack_time;
        else if (e.duration != INFINITE_ && t > int64_t(e.duration) - v.fade_time) level = v.fade_level + (level - v.fade_level) * double(e.duration - t) / v.fade_time;
    }
    if (e.kind >= Square) {
        const uint32_t period = std::max(uint32_t(e.force[3]), 1u);
        double wave = 1;
        if (period > 100000) {                                // a motor can follow slow waves, fast ones are felt as their peak
            const double at = std::fmod(double(t) / period + uint32_t(e.force[2]) / 36000.0, 1.0);
            wave = e.kind == Square ? (at < 0.5 ? 1 : -1) : e.kind == Sine ? std::sin(at * 2 * std::numbers::pi)
                : e.kind == Triangle ? 1 - 4 * std::abs(at - 0.5) : e.kind == SawUp ? 2 * at - 1 : 1 - 2 * at;
        } else offset = std::abs(offset);
        level = std::abs(offset + level * wave);
    }
    return level / 10000 * e.gain / 10000;
}

struct EffectParams {
    uint32_t size, flags, duration, sample_period, gain, trigger, trigger_repeat, axis_count;
    Ptr<uint32_t> axes; Ptr<int32_t> direction; Ptr<Envelope> envelope;
    uint32_t force_bytes; Ptr<int32_t> force; uint32_t start_delay;
};
static_assert(sizeof(EffectParams) == 56);
enum : uint32_t { P_DURATION = 1, P_SAMPLEPERIOD = 2, P_GAIN = 4, P_TRIGGER = 8, P_TRIGGERREPEAT = 0x10, P_AXES = 0x20, P_DIRECTION = 0x40, P_ENVELOPE = 0x80,
    P_FORCE = 0x100, P_DELAY = 0x200, P_START = 0x20000000, P_NORESTART = 0x40000000, P_NODOWNLOAD = 0x80000000 };
constexpr uint32_t kCoordinates = 0x70;

int effect_control(const Device& d, uint32_t what, uint32_t flags) { return flags & 1 ? find_control(d, what, BY_ID) : flags & 2 ? find_control(d, what, BY_OFFSET) : -1; }

uint32_t set_effect(Effect& e, const EffectParams* p, uint32_t what) { // g_mutex held
    if (!p || (p->size != 56 && p->size != 52)) return DIERR_INVALIDPARAM;
    if (p->size == 52) what &= ~P_DELAY;
    Device& d = *e.device;
    // Everything is checked before anything is changed.
    std::vector<uint32_t> axes = e.axes;
    if (what & P_AXES) {
        if (!e.axes.empty() || !p->axes || !p->axis_count || p->axis_count > 2) return DIERR_INVALIDPARAM; // the axes are set once
        for (uint32_t n = 0; n < p->axis_count; ++n) {
            const int i = effect_control(d, p->axes.get()[n], p->flags);
            if (i < 0 || !(d.source->controls[size_t(i)].type & ACTUATOR)) return DIERR_INVALIDPARAM;
            axes.push_back(uint32_t(i));
        }
    }
    const uint32_t system = p->flags & kCoordinates;
    if (what & P_DIRECTION) {
        const bool one = system == 0x10 || system == 0x20 || system == 0x40;
        if (!one || !p->direction || p->axis_count != axes.size() || (system == 0x20 && p->axis_count != 2)) return DIERR_INVALIDPARAM;
    }
    uint32_t trigger = e.trigger;
    if (what & P_TRIGGER) {
        const int i = p->trigger == INFINITE_ ? -1 : effect_control(d, p->trigger, p->flags);
        if (p->trigger != INFINITE_ && (i < 0 || !(d.source->controls[size_t(i)].type & BUTTON))) return DIERR_INVALIDPARAM;
        trigger = uint32_t(i);
    }
    if (what & P_ENVELOPE && p->envelope && p->envelope->size != sizeof(Envelope)) return DIERR_INVALIDPARAM;
    if (what & P_FORCE && (p->force_bytes != kEffects[e.kind].force_bytes || !p->force)) return DIERR_INVALIDPARAM;

    uint32_t result = DI_OK;
    if (what & P_DURATION) e.duration = p->duration;
    if (what & P_SAMPLEPERIOD) e.sample_period = p->sample_period;
    if (what & P_GAIN) { e.gain = std::min(p->gain, 10000u); if (p->gain > 10000) result = DI_TRUNCATED; }
    if (what & P_TRIGGERREPEAT) e.trigger_repeat = p->trigger_repeat;
    e.trigger = trigger;
    e.axes = std::move(axes);
    if (what & P_DIRECTION) { e.coordinates = system; e.direction.assign(p->direction.get(), p->direction.get() + p->axis_count); }
    if (what & P_ENVELOPE) { if (p->envelope) e.envelope = *p->envelope; else e.envelope.reset(); }
    if (what & P_FORCE) {
        std::memcpy(e.force.data(), p->force.get(), p->force_bytes);
        e.has_force = true;
        // The game computes one force from the speeds of both motors, up to the root of 2 beyond the nominal maximum.
        const int32_t most = e.kind == Constant && e.axes.size() == 2 ? 14143 : 10000;
        for (int n = 0; n < (e.kind == Ramp ? 2 : 1); ++n) {
            if (std::abs(int64_t(e.force[size_t(n)])) > 10000) result = DI_TRUNCATED;
            e.force[size_t(n)] = std::clamp(e.force[size_t(n)], -most, most);
        }
    }
    if (what & P_DELAY) e.start_delay = p->start_delay;
    if (what & P_START) {
        if (d.status != Status::Acquired || !(d.level & EXCLUSIVE)) return DIERR_NOTEXCLUSIVEACQUIRED;
        if (!e.has_force || e.axes.empty() || e.direction.empty()) return DIERR_INCOMPLETEEFFECT;
        play(e, 1);
    }
    return result;
}

uint32_t e_QueryInterface(ComObject* o, const Guid* iid, addr* out) {
    if (!iid || !out) return E_POINTER;
    if (!(*iid == kEffect) && !(*iid == kUnknown)) { *out = 0; return DIERR_NOINTERFACE; }
    *out = to_guest(o);
    c_AddRef(o);
    return DI_OK;
}
uint32_t e_Release(ComObject* o) {
    std::lock_guard l(g_mutex);
    Effect& e = host<Effect>(o);
    if (const uint32_t left = --e.refs) return left;
    Device& d = *e.device;
    std::erase(d.effects, &e);
    free_faces(e);
    delete &e;
    drop_device(d);
    return 0;
}
uint32_t e_Initialize(ComObject*, uint32_t, uint32_t, const Guid*) { return DI_OK; }
uint32_t e_GetEffectGuid(ComObject* o, Guid* out) { if (!out) return E_POINTER; *out = kEffects[host<Effect>(o).kind].guid; return DI_OK; }
uint32_t e_GetParameters(ComObject* o, EffectParams* p, uint32_t what) {
    if (!p || (p->size != 56 && p->size != 52)) return DIERR_INVALIDPARAM;
    std::lock_guard l(g_mutex);
    const Effect& e = host<Effect>(o);
    const Device& d = *e.device;
    const auto name = [&](uint32_t i) { return p->flags & 1 ? d.source->controls[i].type : uint32_t(d.offset[i]); };
    uint32_t result = DI_OK;
    if (what & P_DURATION) p->duration = e.duration;
    if (what & P_SAMPLEPERIOD) p->sample_period = e.sample_period;
    if (what & P_GAIN) p->gain = e.gain;
    if (what & P_TRIGGER) { if (!(p->flags & 3)) return DIERR_INVALIDPARAM; p->trigger = e.trigger == INFINITE_ ? INFINITE_ : name(e.trigger); }
    if (what & P_TRIGGERREPEAT) p->trigger_repeat = e.trigger_repeat;
    if (what & (P_AXES | P_DIRECTION)) {
        const uint32_t room = p->axis_count, n = uint32_t(e.axes.size());
        p->axis_count = n;
        if (room < n) result = DIERR_MOREDATA;
        else {
            if (what & P_AXES) {
                if (!(p->flags & 3) || !p->axes) return DIERR_INVALIDPARAM;
                for (uint32_t i = 0; i < n; ++i) p->axes.get()[i] = name(e.axes[i]);
            }
            if (what & P_DIRECTION) {
                if (!p->direction || !(p->flags & kCoordinates)) return DIERR_INVALIDPARAM;
                if (p->flags & e.coordinates || e.direction.size() < 2) std::ranges::copy(e.direction, p->direction.get());
                else {
                    const auto [x, y] = direction_of(e);
                    const bool cartesian = p->flags & 0x10, polar = !cartesian && p->flags & 0x20;
                    const double turn = std::fmod((polar ? std::atan2(x, -y) : std::atan2(y, x)) * 18000 / std::numbers::pi + 36000, 36000.0);
                    p->direction.get()[0] = int32_t(std::lround(cartesian ? x * 10000 : turn));
                    p->direction.get()[1] = cartesian ? int32_t(std::lround(y * 10000)) : 0;
                }
                p->flags = (p->flags & ~kCoordinates) | (p->flags & e.coordinates ? e.coordinates : p->flags & 0x10 ? 0x10 : p->flags & 0x20 ? 0x20 : 0x40);
            }
        }
    }
    if (what & P_ENVELOPE) {
        if (!e.envelope) p->envelope.value = 0;
        else if (!p->envelope || p->envelope->size != sizeof(Envelope)) return DIERR_INVALIDPARAM;
        else *p->envelope = *e.envelope;
    }
    if (what & P_FORCE) {
        const uint32_t need = kEffects[e.kind].force_bytes, room = p->force_bytes;
        p->force_bytes = need;
        if (room < need) result = DIERR_MOREDATA;
        else if (!p->force) return DIERR_INVALIDPARAM;
        else std::memcpy(p->force.get(), e.force.data(), need);
    }
    if (what & P_DELAY && p->size == 56) p->start_delay = e.start_delay;
    return result;
}
uint32_t e_SetParameters(ComObject* o, const EffectParams* p, uint32_t what) { std::lock_guard l(g_mutex); return set_effect(host<Effect>(o), p, what); }
uint32_t e_Start(ComObject* o, uint32_t iterations, uint32_t flags) {
    if (flags & ~0x80000001u) return DIERR_INVALIDPARAM;
    std::lock_guard l(g_mutex);
    Effect& e = host<Effect>(o);
    Device& d = *e.device;
    if (d.status != Status::Acquired || !(d.level & EXCLUSIVE)) return DIERR_NOTEXCLUSIVEACQUIRED;
    if (!e.has_force || e.axes.empty() || e.direction.empty()) return DIERR_INCOMPLETEEFFECT;
    if (flags & 1) stop_effects(d);                           // alone
    play(e, iterations);
    return DI_OK;
}
uint32_t e_Stop(ComObject* o) {
    std::lock_guard l(g_mutex);
    Effect& e = host<Effect>(o);
    if (e.device->status != Status::Acquired || !(e.device->level & EXCLUSIVE)) return DIERR_NOTEXCLUSIVEACQUIRED;
    e.playing = false;
    return DI_OK;
}
uint32_t e_GetEffectStatus(ComObject* o, uint32_t* out) {
    if (!out) return E_POINTER;
    std::lock_guard l(g_mutex);
    Effect& e = host<Effect>(o);
    *out = alive(e, e.device->paused ? e.device->paused_at : now_us());
    return DI_OK;
}
uint32_t e_Download(ComObject* o) {
    std::lock_guard l(g_mutex);
    const Effect& e = host<Effect>(o);
    if (e.device->status != Status::Acquired || !(e.device->level & EXCLUSIVE)) return DIERR_NOTEXCLUSIVEACQUIRED;
    return e.has_force && !e.axes.empty() && !e.direction.empty() ? DI_OK : DIERR_INCOMPLETEEFFECT;
}
uint32_t e_Unload(ComObject* o) { return e_Stop(o); }
uint32_t e_Escape(ComObject*, uint32_t) { return DIERR_UNSUPPORTED; }

int effect_kind(const Guid* g) {
    for (size_t i = 0; g && i < std::size(kEffects); ++i) if (kEffects[i].guid == *g) return int(i);
    return -1;
}
uint32_t v_CreateEffect(ComObject* o, const Guid* type, const EffectParams* p, addr* out, uint32_t outer) {
    if (!out) return E_POINTER;
    *out = 0;
    if (outer) return DIERR_NOAGGREGATION;
    std::lock_guard l(g_mutex);
    Device& d = host<Device>(o);
    const int kind = effect_kind(type);
    if (d.source->kind != Kind::Pad || kind < 0) return DIERR_UNSUPPORTED; // springs and the like need a motor on the stick
    auto e = std::make_unique<Effect>();
    e->device = &d;
    e->kind = uint32_t(kind);
    uint32_t result = DI_OK;
    if (p) {
        uint32_t what = P_DURATION | P_SAMPLEPERIOD | P_GAIN | P_TRIGGER | P_TRIGGERREPEAT | P_ENVELOPE | P_DELAY;
        if (p->axis_count) what |= P_AXES;
        if (p->axis_count && p->direction) what |= P_DIRECTION;
        if (p->force_bytes) what |= P_FORCE;
        result = set_effect(*e, p, what);
        if (result & 0x80000000) return result;
    }
    if (!make_face(*e, g_vt.effect, 0)) return DIERR_OUTOFMEMORY;
    ++d.refs;
    d.effects.push_back(e.get());
    *out = e.release()->face[0];
    return result;
}
bool fill_effect(uint32_t kind, uint8_t* to) {
    uint32_t size;
    std::memcpy(&size, to, 4);
    if (size != kEffectInfoA && size != kEffectInfoW) return false;
    const EffectType& t = kEffects[kind];
    put(to + 4, t.guid); put(to + 20, t.type);
    put(to + 24, 0x3ffu); put(to + 28, 0x3ffu & ~P_AXES);     // what can be set, and changed while it plays
    put_text(to + 32, t.name, size == kEffectInfoW);
    return true;
}
uint32_t v_EnumEffects(ComObject* o, uint32_t callback, uint32_t context, uint32_t type) {
    if (!callback) return DIERR_INVALIDPARAM;
    if (host<Device>(o).source->kind != Kind::Pad) return DI_OK;
    const uint32_t size = is_wide(o) ? kEffectInfoW : kEffectInfoA;
    const addr info = alloc(size);
    if (!info) return DIERR_OUTOFMEMORY;
    for (uint32_t i = 0; i < std::size(kEffects); ++i) {
        if ((type & 0xff) && (type & 0xff) != (kEffects[i].type & 0xff)) continue;
        ref<uint32_t>(info) = size;
        fill_effect(i, ptr<uint8_t>(info));
        if (!call(callback, {info, context})) break;
    }
    guest::free(info);
    return DI_OK;
}
uint32_t v_GetEffectInfo(ComObject* o, uint8_t* info, const Guid* type) {
    if (!info) return E_POINTER;
    const int kind = host<Device>(o).source->kind == Kind::Pad ? effect_kind(type) : -1;
    if (kind < 0) return DIERR_DEVICENOTREG;
    return fill_effect(uint32_t(kind), info) ? DI_OK : DIERR_INVALIDPARAM;
}
uint32_t v_GetForceFeedbackState(ComObject* o, uint32_t* out) {
    if (!out) return E_POINTER;
    std::lock_guard l(g_mutex);
    Device& d = host<Device>(o);
    if (d.source->kind != Kind::Pad) return DIERR_UNSUPPORTED;
    if (d.status != Status::Acquired || !(d.level & EXCLUSIVE)) return DIERR_NOTEXCLUSIVEACQUIRED;
    bool any = false;
    for (Effect* e : d.effects) any |= alive(*e, d.paused ? d.paused_at : now_us());
    *out = (d.effects.empty() ? 1 : 0) | (any ? 0 : 2) | (d.paused ? 4 : 0) | (d.actuators ? 0x10 : 0x20) | 0x40;
    return DI_OK;
}
uint32_t v_SendForceFeedbackCommand(ComObject* o, uint32_t command) {
    std::lock_guard l(g_mutex);
    Device& d = host<Device>(o);
    if (d.source->kind != Kind::Pad) return DIERR_UNSUPPORTED;
    if (d.status != Status::Acquired || !(d.level & EXCLUSIVE)) return DIERR_NOTEXCLUSIVEACQUIRED;
    switch (command) {
    case 1: stop_effects(d); d.paused = false; d.actuators = true; return DI_OK; // reset
    case 2: stop_effects(d); d.paused = false; return DI_OK;
    case 4: if (!d.paused) { d.paused = true; d.paused_at = now_us(); } return DI_OK;
    case 8:
        if (d.paused) for (Effect* e : d.effects) e->started += now_us() - d.paused_at;
        d.paused = false;
        return DI_OK;
    case 0x10: d.actuators = true; return DI_OK;
    case 0x20: d.actuators = false; return DI_OK;
    default: return DIERR_INVALIDPARAM;
    }
}
uint32_t v_EnumCreatedEffectObjects(ComObject* o, uint32_t callback, uint32_t context, uint32_t flags) {
    if (!callback || flags) return DIERR_INVALIDPARAM;
    std::vector<addr> list;
    { std::lock_guard l(g_mutex); for (const Effect* e : host<Device>(o).effects) list.push_back(e->face[0]); }
    for (const addr e : list) if (!call(callback, {e, context})) break;
    return DI_OK;
}
uint32_t v_Escape(ComObject*, uint32_t) { return DIERR_UNSUPPORTED; }

// Effect files and action maps are not offered, which is a documented answer; the game uses neither.
uint32_t v_EnumEffectsInFile(ComObject*, uint32_t, uint32_t, uint32_t, uint32_t) { return DIERR_UNSUPPORTED; }
uint32_t v_WriteEffectToFile(ComObject*, uint32_t, uint32_t, uint32_t, uint32_t) { return DIERR_UNSUPPORTED; }
uint32_t v_BuildActionMap(ComObject*, uint32_t, uint32_t, uint32_t) { return DIERR_UNSUPPORTED; }
uint32_t v_SetActionMap(ComObject*, uint32_t, uint32_t, uint32_t) { return DIERR_UNSUPPORTED; }
uint32_t v_GetImageInfo(ComObject*, uint32_t) { return DIERR_UNSUPPORTED; }

// ---- IDirectInput8 -----------------------------------------------------------------------------------------------
uint32_t i_QueryInterface(ComObject* o, const Guid* iid, addr* out) {
    if (!iid || !out) return E_POINTER;
    std::lock_guard l(g_mutex);
    auto& i = host<DirectInput>(o);
    if (*iid == kDirectInput8A) *out = make_face(i, g_vt.input[0], 0);
    else if (*iid == kDirectInput8W) *out = make_face(i, g_vt.input[1], 1);
    else if (*iid == kUnknown) *out = i.face[0] ? i.face[0] : i.face[1];
    else { *out = 0; return DIERR_NOINTERFACE; }
    ++i.refs;
    return DI_OK;
}
uint32_t i_Release(ComObject* o) {
    std::lock_guard l(g_mutex);
    auto& i = host<DirectInput>(o);
    if (const uint32_t left = --i.refs) return left;
    free_faces(i);
    delete &i;
    return 0;
}
Source* find_source(const Guid* g) {   // g_mutex held
    if (!g) return nullptr;
    Sources& s = sources();
    if (*g == kSysMouse || *g == kSysMouseEm || *g == kSysMouseEm2) return &s.mouse;
    if (*g == kSysKeyboard || *g == kSysKeyboardEm || *g == kSysKeyboardEm2) return &s.keyboard;
    for (Source& p : s.pads) if (listed(p) && *g == instance_of(p)) return &p;
    return nullptr;
}
uint32_t i_CreateDevice(ComObject* o, const Guid* which, addr* out, uint32_t outer) {
    if (!which || !out) return E_POINTER;
    *out = 0;
    if (outer) return DIERR_NOAGGREGATION;
    std::lock_guard l(g_mutex);
    Source* s = find_source(which);
    if (!s) return DIERR_DEVICENOTREG;
    auto d = std::make_unique<Device>(*s);
    const int wide = is_wide(o);
    *out = make_face(*d, g_vt.device[wide], wide);
    if (!*out) return DIERR_OUTOFMEMORY;
    g_devices.push_back(d.release());
    log::info(Cat::Input, "DirectInput device created: {}", s->name);
    return DI_OK;
}
uint32_t i_EnumDevices(ComObject* o, uint32_t type, uint32_t callback, uint32_t context, uint32_t flags) {
    if (!callback || (type > 4 && type < 0x11)) return DIERR_INVALIDPARAM;
    const uint32_t size = is_wide(o) ? kDeviceW : kDeviceA;
    const addr info = alloc(size);
    if (!info) return DIERR_OUTOFMEMORY;
    for (Source* s : sources().all()) {
        // Classes: 0 all, 1 other devices, 2 pointers, 3 keyboards, 4 game controllers; from 0x11 on one type of device.
        const uint32_t own = s->kind == Kind::Mouse ? 2 : s->kind == Kind::Keyboard ? 3 : 4;
        if (type >= 0x11 ? (type_of(*s) & 0xff) != type : type && type != own) continue;
        if (flags & 0x100 && s->kind != Kind::Pad) continue;  // only force feedback
        {
            std::lock_guard l(g_mutex);
            if (!listed(*s)) continue;
            ref<uint32_t>(info) = size;
            fill_device(*s, ptr<uint8_t>(info));
        }
        if (!call(callback, {info, context})) break;
    }
    guest::free(info);
    return DI_OK;
}
uint32_t i_GetDeviceStatus(ComObject*, const Guid* which) {
    std::lock_guard l(g_mutex);
    const Source* s = find_source(which);
    return !s ? DIERR_DEVICENOTREG : s->connected ? DI_OK : DI_NOTATTACHED;
}
uint32_t i_RunControlPanel(ComObject*, uint32_t, uint32_t) { return DI_OK; }
uint32_t i_Initialize(ComObject*, uint32_t, uint32_t version) { return version == 0x800 ? DI_OK : version > 0x800 ? DIERR_OLDDIRECTINPUTVERSION : DIERR_BETADIRECTINPUTVERSION; }
uint32_t i_FindDevice(ComObject*, const Guid*, uint32_t, Guid*) { return DIERR_DEVICENOTREG; } // finds devices by their Plug and Play name
uint32_t i_EnumDevicesBySemantics(ComObject*, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) { return DIERR_UNSUPPORTED; }
uint32_t i_ConfigureDevices(ComObject*, uint32_t, uint32_t, uint32_t, uint32_t) { return DIERR_UNSUPPORTED; }

// The A and W interfaces differ only in structures that carry their size, so they share all functions.
void make_vtables() {
#define FN(prefix, name) stdcall_thunk<prefix##_##name>(#name)
    const addr add_ref = stdcall_thunk<c_AddRef>("AddRef");
    const addr input[] = {FN(i, QueryInterface), add_ref, FN(i, Release), FN(i, CreateDevice), FN(i, EnumDevices), FN(i, GetDeviceStatus), FN(i, RunControlPanel),
        FN(i, Initialize), FN(i, FindDevice), FN(i, EnumDevicesBySemantics), FN(i, ConfigureDevices)};
    const addr device[] = {FN(v, QueryInterface), add_ref, FN(v, Release), FN(v, GetCapabilities), FN(v, EnumObjects), FN(v, GetProperty), FN(v, SetProperty),
        FN(v, Acquire), FN(v, Unacquire), FN(v, GetDeviceState), FN(v, GetDeviceData), FN(v, SetDataFormat), FN(v, SetEventNotification),
        FN(v, SetCooperativeLevel), FN(v, GetObjectInfo), FN(v, GetDeviceInfo), FN(v, RunControlPanel), FN(v, Initialize), FN(v, CreateEffect),
        FN(v, EnumEffects), FN(v, GetEffectInfo), FN(v, GetForceFeedbackState), FN(v, SendForceFeedbackCommand), FN(v, EnumCreatedEffectObjects),
        FN(v, Escape), FN(v, Poll), FN(v, SendDeviceData), FN(v, EnumEffectsInFile), FN(v, WriteEffectToFile), FN(v, BuildActionMap), FN(v, SetActionMap),
        FN(v, GetImageInfo)};
    const addr effect[] = {FN(e, QueryInterface), add_ref, FN(e, Release), FN(e, Initialize), FN(e, GetEffectGuid), FN(e, GetParameters), FN(e, SetParameters),
        FN(e, Start), FN(e, Stop), FN(e, GetEffectStatus), FN(e, Download), FN(e, Unload), FN(e, Escape)};
#undef FN
    static_assert(std::size(input) == 11 && std::size(device) == 32 && std::size(effect) == 13);
    for (int w = 0; w < 2; ++w) { g_vt.input[w] = make_vtable(input); g_vt.device[w] = make_vtable(device); }
    g_vt.effect = make_vtable(effect);
}

uint32_t DirectInput8Create(uint32_t instance, uint32_t version, const Guid* iid, addr* out, uint32_t outer) {
    if (!out || !iid) return E_POINTER;
    *out = 0;
    if (!instance) return DIERR_INVALIDPARAM;
    if (outer) return DIERR_NOAGGREGATION;
    if (version != 0x800) return version > 0x800 ? DIERR_OLDDIRECTINPUTVERSION : DIERR_BETADIRECTINPUTVERSION;
    const addr first = create_direct_input8();
    const uint32_t r = i_QueryInterface(ptr<ComObject>(first), iid, out);
    i_Release(ptr<ComObject>(first));
    return r;
}
} // namespace

addr create_direct_input8() {
    static std::once_flag once;
    std::call_once(once, make_vtables);
    return make_face(*new DirectInput, g_vt.input[0], 0);
}
void register_dinput8() { XMN_EXPORT("dinput8", DirectInput8Create); }

// ---- host side ---------------------------------------------------------------------------------------------------
namespace input {
void configure(const Options& o) { std::lock_guard l(g_mutex); g_input_options = o; }

void focus(bool on) {
    std::lock_guard l(g_mutex);
    if (g_focus == on) return;
    g_focus = on;
    if (on) return;
    for (Device* d : g_devices) if (d->status == Status::Acquired && d->level & FOREGROUND) lose(*d, Status::Lost);
    // Nobody reports the releases that happen in another window.
    const uint32_t n = ++g_sequence;
    Sources& s = sources();
    for (size_t i = 0; i < s.keyboard.value.size(); ++i) change(s.keyboard, i, 0, n);
    for (size_t i = kMouseAxes; i < s.mouse.value.size(); ++i) change(s.mouse, i, 0, n);
    g_mouse_rest[0] = g_mouse_rest[1] = g_wheel_rest = 0;
}
void key(uint8_t dik, bool down) {
    std::lock_guard l(g_mutex);
    Sources& s = sources();
    if (const int i = s.key_index[dik]; i >= 0) change(s.keyboard, size_t(i), down ? 0x80 : 0, ++g_sequence);
}
void tap_key(uint8_t dik) {
    std::lock_guard l(g_mutex);
    Sources& s = sources();
    const int i = s.key_index[dik];
    if (i < 0 || s.keyboard.value[size_t(i)]) return;
    change(s.keyboard, size_t(i), 0x80, ++g_sequence);
    change(s.keyboard, size_t(i), 0, ++g_sequence);
}
void mouse_motion(double dx, double dy) {
    std::lock_guard l(g_mutex);
    Source& m = sources().mouse;
    const uint32_t n = ++g_sequence;
    const double d[] = {dx, dy};
    for (size_t i = 0; i < 2; ++i) {
        g_mouse_rest[i] += d[i];
        const double whole = std::trunc(g_mouse_rest[i]);
        g_mouse_rest[i] -= whole;
        change(m, i, int32_t(uint32_t(m.value[i]) + uint32_t(int32_t(whole))), n);
    }
}
void mouse_button(int button, bool down) {
    if (button < 0 || button >= kMouseButtons) return;
    std::lock_guard l(g_mutex);
    change(sources().mouse, size_t(kMouseAxes + button), down ? 0x80 : 0, ++g_sequence);
}
void mouse_wheel(double notches) {
    std::lock_guard l(g_mutex);
    Source& m = sources().mouse;
    g_wheel_rest += notches * 120;
    const double whole = std::trunc(g_wheel_rest);
    g_wheel_rest -= whole;
    change(m, 2, int32_t(uint32_t(m.value[2]) + uint32_t(int32_t(whole))), ++g_sequence);
}

void pad_state(int slot, const PadState& p) {
    if (slot < 0 || slot >= kMaxPads) return;
    std::lock_guard l(g_mutex);
    Source& s = sources().pads[slot];
    if (!s.connected) return;
    const uint32_t n = ++g_sequence;
    const int32_t axes[kPadAxes] = {p.x, p.y, p.z, p.rx, p.ry};
    for (size_t i = 0; i < kPadAxes; ++i) change(s, i, std::clamp(axes[i], -32767, 32767), n);
    change(s, kPadAxes, p.pov, n);
    for (size_t i = 0; i < kPadButtons; ++i) change(s, kPadAxes + 1 + i, p.buttons >> i & 1 ? 0x80 : 0, n);
}
void connect_pad(int slot, std::string name) {
    if (slot < 0 || slot >= kMaxPads) return;
    uint32_t tell = 0;
    {
        std::lock_guard l(g_mutex);
        Source& s = sources().pads[slot];
        s.connected = true;
        if (!name.empty()) s.name = std::move(name);
        bool known = false;
        for (Device* d : g_devices) if (d->source == &s) { known = true; d->unplugged = false; }
        if (!known && g_input_options.announce_pads && g_focus) tell = g_window;
    }
    if (tell) post_message(tell, 0x0007 /* WM_SETFOCUS */, 0, 0);
}
void disconnect_pad(int slot) {
    if (slot < 0 || slot >= kMaxPads) return;
    pad_state(slot, {});
    std::lock_guard l(g_mutex);
    Source& s = sources().pads[slot];
    s.connected = false;
    for (Device* d : g_devices) if (d->source == &s && d->status == Status::Acquired) { d->unplugged = true; stop_effects(*d); }
}

Rumble rumble(int slot) {
    Rumble r;
    if (slot < 0 || slot >= kMaxPads) return r;
    std::lock_guard l(g_mutex);
    const int64_t now = now_us();
    for (Device* d : g_devices) {
        if (d->source != &sources().pads[slot] || d->status != Status::Acquired || !d->actuators || d->paused) continue;
        for (Effect* e : d->effects) {
            if (!alive(*e, now)) continue;
            const double force = strength(*e, now) * d->gain / 10000;
            const auto [x, y] = direction_of(*e);
            r.low += float(force * std::abs(x));
            r.high += float(force * std::abs(y));
        }
    }
    r.low = std::min(r.low, 1.f); r.high = std::min(r.high, 1.f);
    return r;
}
} // namespace input
} // namespace xmn::win32
