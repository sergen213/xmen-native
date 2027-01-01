// Tables of the start values that are computed: the data formats of DirectInput (the standard ones of its library, DIDATAFORMAT
// with its object lists) and the table of CRC-32. Where they stand is where our code reads them.
#include "image/writer.h"
#include <array>


namespace xmn::menus {
namespace {
using guest::addr;

template <size_t N> void record(image::Writer& w, addr at, const std::array<uint32_t, N>& words) { w.put(at, words.data(), 4 * N); }

// The identifiers of the objects of an input device (DirectInput's GUID_XAxis and so on).
constexpr addr kX = 0x7f9f74, kY = 0x7f9f64, kZ = 0x7f9f54, kRx = 0x7f9f44, kRy = 0x7f9f34, kRz = 0x7f9f24, kSlider = 0x7f9f14,
               kPov = 0x7f9ef4, kKey = 0x7f9f04;
constexpr addr kJoystickObjects = 0x667990, kMouseObjects = 0x6683d0, kKeyboardObjects = 0x668480;
constexpr addr kJoystickFormat = 0x7dd15c, kMouseFormat = 0x7dd364, kKeyboardFormat = 0x7dd56c;
// Object types: DIDFT_OPTIONAL | any instance of an axis, a point of view, a button.
constexpr uint32_t kOptional = 0x80000000, kAnyInstance = 0x00ffff00, kAxis = 3, kButton = 0xc, kPointOfView = 0x10;

void identifier(image::Writer& w, addr at, uint32_t first, uint16_t second, uint16_t third, std::array<uint8_t, 8> rest) {
    const auto last = std::bit_cast<std::array<uint32_t, 2>>(rest);
    record<4>(w, at, {first, uint32_t(second | uint32_t(third) << 16), last[0], last[1]});
}
void object(image::Writer& w, addr& at, addr guid, uint32_t offset, uint32_t type, uint32_t aspect) {
    record<4>(w, at, {guid, offset, type, aspect});
    at += 16;
}
// DIDATAFORMAT: its size, the size of one object, flags (1 absolute axes, 2 relative), the size of the state, the objects.
void format(image::Writer& w, addr at, uint32_t flags, uint32_t state_size, uint32_t count, addr objects) {
    record<6>(w, at, {24, 16, flags, state_size, count, objects});
}

// c_dfDIJoystick2, the state DIJOYSTATE2: positions, then velocities, accelerations and forces of the axes.
void joystick(image::Writer& w) {
    constexpr addr kAxes[] = {kX, kY, kZ, kRx, kRy, kRz};
    addr at = kJoystickObjects;
    const auto axes = [&](uint32_t offset, uint32_t aspect) {
        for (const addr guid : kAxes) object(w, at, guid, offset, kOptional | kAnyInstance | kAxis, aspect), offset += 4;
        // Both sliders stand at the same place in every set: a quirk of the library's table.
        object(w, at, kSlider, 24, kOptional | kAnyInstance | kAxis, aspect);
        object(w, at, kSlider, 28, kOptional | kAnyInstance | kAxis, aspect);
    };
    axes(0, 0x100);
    for (uint32_t i = 0; i < 4; ++i) object(w, at, kPov, 32 + 4 * i, kOptional | kAnyInstance | kPointOfView, 0);
    for (uint32_t i = 0; i < 128; ++i) object(w, at, 0, 48 + i, kOptional | kAnyInstance | kButton, 0);
    axes(176, 0x200);
    axes(208, 0x300);
    axes(240, 0x400);
    format(w, kJoystickFormat, 1, 272, 164, kJoystickObjects);
}
// c_dfDIMouse2: two axes, an optional wheel, two buttons and six optional ones.
void mouse(image::Writer& w) {
    addr at = kMouseObjects;
    object(w, at, kX, 0, kAnyInstance | kAxis, 0);
    object(w, at, kY, 4, kAnyInstance | kAxis, 0);
    object(w, at, kZ, 8, kOptional | kAnyInstance | kAxis, 0);
    for (uint32_t i = 0; i < 8; ++i) object(w, at, 0, 12 + i, (i < 2 ? 0 : kOptional) | kAnyInstance | kButton, 0);
    format(w, kMouseFormat, 2, 20, 11, kMouseObjects);
}
// c_dfDIKeyboard: a button for every scan code.
void keyboard(image::Writer& w) {
    addr at = kKeyboardObjects;
    for (uint32_t key = 0; key < 256; ++key) object(w, at, kKey, key, kOptional | key << 8 | kButton, 0);
    format(w, kKeyboardFormat, 2, 256, 256, kKeyboardObjects);
}
void crc_table(image::Writer& w) {
    constexpr addr kCrcTable = 0x85d700;
    for (uint32_t i = 0; i < 256; ++i) {
        uint32_t c = i;
        for (int bit = 0; bit < 8; ++bit) c = c >> 1 ^ (c & 1 ? 0xedb88320u : 0);
        record<1>(w, kCrcTable + 4 * i, {c});
    }
}
} // namespace

void start_tables(image::Writer& w) {
    constexpr std::array<uint8_t, 8> kDirectInput{0xbf, 0xc7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00};
    identifier(w, kX, 0xa36d02e0, 0xc9f3, 0x11cf, kDirectInput);
    identifier(w, kY, 0xa36d02e1, 0xc9f3, 0x11cf, kDirectInput);
    identifier(w, kZ, 0xa36d02e2, 0xc9f3, 0x11cf, kDirectInput);
    identifier(w, kRx, 0xa36d02f4, 0xc9f3, 0x11cf, kDirectInput);
    identifier(w, kRy, 0xa36d02f5, 0xc9f3, 0x11cf, kDirectInput);
    identifier(w, kRz, 0xa36d02e3, 0xc9f3, 0x11cf, kDirectInput);
    identifier(w, kSlider, 0xa36d02e4, 0xc9f3, 0x11cf, kDirectInput);
    identifier(w, kPov, 0xa36d02f2, 0xc9f3, 0x11cf, kDirectInput);
    identifier(w, kKey, 0x55728220, 0xd33c, 0x11cf, kDirectInput);
    joystick(w);
    mouse(w);
    keyboard(w);
    crc_table(w);
}
} // namespace xmn::menus
