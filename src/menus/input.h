#pragma once
// Keyboard, mouse and pads: the devices themselves, which of their keys belong to which action, and the pads of the players that the game asks.
#include "zge/math.h"
#include "zge/memory.h"
#include <cstddef>
#include <cstdint>

namespace xmn::world { struct PadInput; }
namespace xmn::menus::input {
using guest::addr, guest::Ptr;
using zge::x87;

// ---- places of an action: a key, a button or half an axis -------------------------------------------------------------------------------
enum DeviceKind : uint32_t { NoDevice = 0, Keyboard = 1, Mouse = 2, FirstPad = 3, LastPad = 12 };
struct Place { uint32_t device, code; float value; };
struct ControlTable {
    static constexpr uint32_t kActions = 50, kPlaces = 6;
    uint32_t count;
    Place places[kActions][kPlaces];

    ControlTable* clear();
    void look_up(uint32_t action, uint32_t place, uint32_t* device, uint32_t* code) const;
    void first_of(uint32_t action, uint32_t* device, uint32_t* code) const; // 0, 0 without one
    void add(uint32_t action, uint32_t device, uint32_t code);              // in the first free place, or instead of the first one
    void set(uint32_t action, uint32_t place, uint32_t device, uint32_t code);
    float strongest(uint32_t action) const;                                 // farthest from 0
};
struct Controls {                                           // of a hero or a page
    uint8_t unset, only_cleared, centres_pointer, smooths_mouse;
    float mouse_factor, mouse_limit, last_x, last_y, kept; // the part of the last movement that is added to the next one
    ControlTable table;

    Controls* construct();
};
static_assert(sizeof(Controls) == 0xe2c && offsetof(Controls, table) == 0x18);

// ---- devices ----------------------------------------------------------------------------------------------------------------------------
struct MouseState { int32_t x, y, wheel; uint8_t buttons[8]; };
struct PadState { int32_t axes[6], sliders[2]; uint32_t directions[4]; uint8_t buttons[128]; int32_t velocities[8], accelerations[8], forces[8]; };
struct Guid { uint32_t words[4]; };
struct DeviceInstance { uint32_t bytes; Guid instance, product; uint32_t kind; char name[260]; };
struct AxisInstance { uint32_t bytes; Guid kind; uint32_t offset, id, flags; char name[260]; uint32_t max_force, force_steps; };
static_assert(sizeof(MouseState) == 0x14 && sizeof(PadState) == 0x110 && offsetof(AxisInstance, force_steps) == 0x128);

enum MouseCode : uint32_t { Wheel, WheelUp, WheelDown, MouseY, MouseX, MouseUp, MouseDown, MouseLeft, MouseRight, LeftButton, RightButton, MiddleButton };
enum PadCode : uint32_t { FirstAxis = 1, LastAxis = 16, FirstDirection = 17, LastDirection = 20, FirstButton = 21, LastButton = 0x31 };

struct Devices {
    static constexpr uint32_t kPads = 10, kPlayers = 4, kKeys = 256;
    uint8_t smooths_mouse, unknown_01[3];                   // the mean with the last movement, when the mouse stops
    int32_t dead_zone;                                      // of 1000
    uint8_t waits_for_release, may_add, unknown_0a[2];      // what was held while the controls changed counts again when it was released
    addr keyboard, mouse, pads[kPads], effects[kPads];
    uint32_t force_axes[kPads], force_steps[kPads][2];
    char names[kPads][100];
    MouseState mouse_now, mouse_before;
    uint8_t is_found[kPads], unknown_4f6[2];
    PadState pads_now[kPads], pads_before[kPads];
    MouseState mouse_held;
    PadState pads_held[kPads];
    uint8_t keys_held[kKeys], keys_now[kKeys], keys_before[kKeys];
    addr library;                                           // IDirectInput8
    Guid instances[kPads], products[kPads];
    float least_strength;                                   // of a direction that counts as pressed
    uint8_t is_ready, unknown_2935[3];
    addr window;
    float mouse_scale;
    uint32_t unknown_2940[2];
    char key_names[kKeys][256];
    char left_name[30], middle_name[30], right_name[30], mouse_button_pattern[30], mouse_axis_pattern[30], wheel_up_name[30], wheel_down_name[30];
    char pad_axis_pattern[30], pad_button_pattern[30], pad_direction_pattern[30];
    uint32_t players, pads_there;                           // a bit for each
    Ptr<Controls> controls[kPlayers];

    Devices* construct();
    bool start(addr window_);
    void find(bool adds);
    uint32_t add_pad(const DeviceInstance*);                // always 1: go on
    uint32_t add_axis(const AxisInstance*, addr device);
    void release();
    void read();                                            // everything, then the values of all controls

    void set_dead_zone(float part);
    void use(uint32_t player, Controls*);
    bool is_down(uint32_t key) const { return keys_now[key] != 0; }
    bool was_down(uint32_t key) const { return keys_before[key] != 0; }
    x87 mouse_value(uint32_t code, uint32_t player);
    x87 pad_value(uint32_t pad, uint32_t code) const;
    x87 pad_value_before(uint32_t pad, uint32_t code) const;
    uint32_t pad_count() const;                             // up to the first one that is missing
    addr pad(int32_t) const;
    bool has_force(uint32_t pad) const { return pads[pad] && force_axes[pad]; }
    void vibrate(uint32_t pad, uint32_t right, uint32_t left); // up to 0xffff
    const char* product_of(uint32_t pad) const;             // as text; changes with the next call

    void name_mouse(const char* left, const char* right, const char* middle, const char* button, const char* axis, const char* wheel_up, const char* wheel_down);
    void name_pads(const char* axis, const char* direction, const char* button);
    void name_key(uint32_t key, const char*);
    const char* name_of(uint32_t device, uint32_t code);    // may change with the next call; null for nothing
    const char* name_of_place(uint32_t action, uint32_t place, const Controls*);

private:
    void read_keyboard();
    void read_mouse();
    void read_pads();
    void forget_held();
    void evaluate(ControlTable*, uint32_t player);
    void move_pad(uint32_t to, uint32_t from);
    friend void evaluate(Devices*, ControlTable*, uint32_t player);
};
static_assert(offsetof(Devices, mouse_now) == 0x4c4 && offsetof(Devices, pads_now) == 0x4f8 && offsetof(Devices, keys_now) == 0x25ec && offsetof(Devices, window) == 0x2938);
static_assert(offsetof(Devices, players) == 0x12a74 && sizeof(Devices) == 0x12a8c);
void evaluate(Devices*, ControlTable*, uint32_t player);
int32_t part_of(const PadState*, uint32_t code);            // 0 to 1000

// ---- pads of the players ----------------------------------------------------------------------------------------------------------------
struct PadDevice;
struct PlayerPad {
    enum Flag : uint16_t { IsThere = 1 };
    enum Button : uint32_t { Up = 1, Down = 2, Left = 4, Right = 8, Trigger3 = 0x10, Trigger2 = 0x20, Trigger1 = 0x40, Trigger0 = 0x80, Trigger6 = 0x100, Trigger7 = 0x200, Trigger5 = 0x400,
        Trigger4 = 0x800, LeftStick = 0x1000, RightStick = 0x2000, Start = 0x4000, Back = 0x8000, LeftStick2 = 0x10000, RightStick2 = 0x20000, Changed = 0x40000, Changed2 = 0x80000 };
    uint32_t player;
    uint16_t flags, unknown_06;
    uint32_t held, changed, released, wanted;                // wanted: only these count, once all
    struct Values {
        float sticks[4], left, right, up, down, trigger3, trigger2, trigger1, trigger0, left_stick2, right_stick2, trigger6, trigger7, trigger5, trigger4, left_stick, right_stick, start, back;
    } values;
    uint32_t cleared_with_values, strengths_wanted;         // the second: buttons whose strength counts, once all
    uint32_t right, left;                                   // how strong the motors run
    Ptr<PadDevice> device;
};
static_assert(sizeof(PlayerPad) == 0x84 && offsetof(PlayerPad, cleared_with_values) == 0x70);
struct Packet {                                             // as the console reads a pad
    enum Button : uint16_t { Up = 1, Down = 2, Left = 4, Right = 8, Start = 0x10, Back = 0x20, LeftStick = 0x40, RightStick = 0x80 };
    uint32_t number;
    uint16_t buttons;
    uint8_t triggers[8], padding[2];
    int32_t sticks[4];
};
static_assert(sizeof(Packet) == 0x20);
struct Vibration { uint32_t state, unknown_04[2], right, left; };
struct PadAbilities { uint16_t is_there, unknown_02; uint32_t unknown_04[7], right, left; };
struct PadDevice {
    static constexpr uint32_t kBusy = 0x3e5;                // the last order to vibrate is not carried out yet
    Ptr<PlayerPad> owner;
    uint16_t buttons;
    uint8_t triggers[8], unknown_0e[2];
    int32_t sticks[4];
    float stick_values[4];
    uint16_t buttons_again, unknown_32;
    uint32_t triggers_pressed[8];
    uint16_t buttons_now, unknown_56;
    uint32_t triggers_pressed_now[8];
    PadAbilities abilities;
    Vibration vibration;
    int32_t handle;                                         // 0: none
    uint32_t bit;
    int32_t number;
    uint32_t unknown_c0, started, length;
    struct Motors { float right, left; } lost_per_ms, at_start; // the vibration fades
    uint32_t last_argument;                                 // of vibrate(); nothing here reads it
};
static_assert(sizeof(PadDevice) == 0xe0 && offsetof(PadDevice, abilities) == 0x78 && offsetof(PadDevice, vibration) == 0xa0 && offsetof(PadDevice, handle) == 0xb4);

int start_pad_devices();
PadDevice* new_device(PlayerPad* owner);
int start_pads();                                           // always 1, like the next one
int end_pads();
PlayerPad* new_pad(uint32_t player);                        // null if there is no memory
int delete_pad(PlayerPad*);
PlayerPad* pad_of(uint32_t player);
inline world::PadInput* as_input(PlayerPad* p) { return reinterpret_cast<world::PadInput*>(p); } // the part that the game asks
int32_t number_of(const PlayerPad*);
bool can_vibrate(const PlayerPad*);
void vibrate(PlayerPad*, uint32_t left, uint32_t right, uint32_t milliseconds, uint32_t);
int update_pads();                                          // reads the devices; always 1, like the next one
int update_devices();

// The functions of the console for pads, made from the devices. A handle is the number of the player + 1.
void look_for_changes(uint32_t kind, uint32_t* added, uint32_t* removed);
int32_t open_pad(uint32_t kind, uint32_t player, uint32_t, uint32_t);
uint32_t pads_there(uint32_t kind);
void abilities_of(int32_t handle, PadAbilities*);
int32_t send(int32_t handle, Vibration*);                   // 0, like the next one
int32_t read_pad(int32_t handle, Packet*);
void start_devices();
void make_controls(Ptr<Controls>* made);
} // namespace xmn::menus::input
