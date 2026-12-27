#pragma once
// Functions and variables of the original program that the menus still use. Entries disappear with their rewrite.
#include "menus/radar.h"
#include "world/original.h"
#include "zge/chunk_file.h"
#include "zge/text_table.h"

namespace xmn::menus {
struct Displays;
namespace original {
using world::OriginalText;
using world::original::method, world::original::plain;

inline Ptr<Application>& application() { return guest::ref<Ptr<Application>>(0x4aaf3ac); }
inline Ptr<Slot>& root_of_menus() { return guest::ref<Ptr<Slot>>(0x4aaf3b0); }
inline constexpr addr kSlotType = 0x8bb22c, kComponentType = 0x8bb1a0; // type descriptors
inline Size& canvas_of_menus() { return guest::ref<Size>(application().value + 0x3e0); }
inline Ptr<zge::Pack>& pack_of_menus() { return guest::ref<Ptr<zge::Pack>>(application().value + 0x3cc); }
inline addr* sound_callbacks() { return guest::ptr<addr>(application().value + 0x3fc); }
inline Ptr<zge::TextTable>& texts_of_menus() { return guest::ref<Ptr<zge::TextTable>>(application().value + 0x768); }
inline Slot* language_of_menus() { return guest::ptr<Slot>(application().value + 0x200); }
inline constexpr uint32_t kApplicationBytes = 0x7a0;
inline uint32_t accept_keys() { return guest::ref<uint32_t>(application().value + 0x3ec); }
inline uint32_t back_keys() { return guest::ref<uint32_t>(application().value + 0x3f8); }
inline float letter_scale() { return guest::ref<float>(application().value + 0x3d0); }
inline bool is_wide() { return guest::ref<uint32_t>(0x85cdb0) != 0; }

// ---- displays
inline Displays& displays() { return guest::ref<Displays>(0x8ddb20); }
inline uint8_t& radar_is_on() { return guest::ref<uint8_t>(0x8de1b0); }
inline constexpr addr kHudElementTable = 0x7d18a4, kHudManagerTable = 0x7d2184, kHeroDisplayTable = 0x7d240c, kBossDisplayTable = 0x7d2514, kAllyDisplayTable = 0x7d2590, kRadarDisplayTable = 0x7d25b4,
    kMessageDisplayTable = 0x7d26a0, kSubtitleDisplayTable = 0x7d2728, kHelpDisplayTable = 0x7d274c, kPickupDisplayTable = 0x7d27fc, kClockDisplayTable = 0x7d2884, kResultDisplayTable = 0x7d2924;
inline constexpr OriginalText kNoText{0x7f7c8a};
inline constexpr OriginalText kStateSmall{0x7d1e38}, kStateInvisible{0x7d1e20}, kStateInvisibleHealing{0x7d1e04}, kStateIcemanHeals{0x7d1dec}, kStateFury{0x7d1dd4}, kStateBoost{0x7d1db8};
inline constexpr OriginalText kPowerFury{0x7d1d48}, kPowerTeleport{0x7d1d64}, kPowerIce{0x7d1d80};
inline constexpr OriginalText kBossWithPower{0x7d1ea4}, kBossWithoutPower{0x7d1e70}, kAllyWithPower{0x7d1f18}, kAllyWithout{0x7d1f50}, kAllyHealthEnd{0x7d1fa4};
inline constexpr OriginalText kObjectiveOpen{0x7d1cf8}, kObjectiveDone{0x7d1d10}, kObjectiveFailed{0x7d1cdc};
inline constexpr OriginalText kCountOfFive{0x7aecb0}, kCountOfOne{0x7aecc4}, kClockTime{0x7d2070}, kClockChange{0x7d2080}, kClockLoss{0x7d208c}; // "%d/5", "%d/1", "%d:%02d:%03d", "%02d:%03d", "-%02d:%03d"
inline constexpr OriginalText kDisplayFont{0x7fd154}, kButtonFont{0x7d2a5c};
inline constexpr auto format_two_numbers = plain<const char*(const char* format, uint32_t, uint32_t)>(0x407610);
inline constexpr auto format_three_numbers = plain<const char*(const char* format, uint32_t, uint32_t, uint32_t)>(0x407610);
inline constexpr auto play_accept = plain<void()>(0x5ffaa0), play_back = plain<void()>(0x5ffac0); // sounds
inline constexpr auto canvas_width = plain<float()>(0x41f6c0), canvas_height = plain<float()>(0x41f6e0);
inline constexpr auto profile_options = plain<addr()>(0x611c70);
inline bool shows_film_subtitles() { return guest::ref<uint32_t>(profile_options() + 0x14) != 0; }
inline bool shows_game_subtitles() { return guest::ref<uint32_t>(profile_options() + 0x18) != 0; }

// ---- fonts
struct TextStyle {
    float x, y, unknown_08, unknown_0c;
    float scale[3];
    uint32_t alignment;
    uint32_t colour;
    float spacing, tracking;
    uint32_t unknown_2c, flags, unknown_34[3];
};
static_assert(sizeof(TextStyle) == 0x40);
struct TextBox { float left, top, right, bottom; };
inline constexpr auto measure_text = plain<int32_t(addr font, const TextStyle*, const char* text, TextBox* to, int32_t* widths)>(0x482210);
inline constexpr auto find_font = method<addr(addr library, const char* name)>(0x484a20);
inline addr menu_library() { return guest::ref<addr>(0x4a9f494); }

// ---- the page for keys, and the state of the game
struct KeyPage {                                            // variables of the main program
    addr bindings_of_page, kept_bindings;                   // 8e032c
};
inline KeyPage& key_page() { return guest::ref<KeyPage>(0x8e032c); }
inline uint32_t& unknown_8e0340() { return guest::ref<uint32_t>(0x8e0340); }
inline uint8_t& page_takes_input() { return guest::ref<uint8_t>(0x8e02d6); }
inline constexpr auto use_bindings = method<void(addr user_interface, uint32_t device, addr bindings)>(0x62ab20);
inline uint32_t state_of_game() { return guest::ref<uint32_t>(guest::ref<uint32_t>(world::original::game_registries() + 8)); }

// ---- radar
struct RadarPicture { addr material; Ptr<const char> path; };
struct MarkKind { float size; Colour colour; uint32_t picture; uint32_t unknown_0c[4]; float far_size; uint32_t unknown_20[4]; };
static_assert(sizeof(MarkKind) == 0x30);
inline RadarPicture* radar_pictures() { return guest::ptr<RadarPicture>(0x831138); }
inline MarkKind* mark_kinds() { return guest::ptr<MarkKind>(0x83117c); }
inline float (&ranges_of_zoom())[3] { return guest::ref<float[3]>(0x831298); }
inline float picture_depth() { return guest::ref<float>(0x831130); }
inline Colour white() { return guest::ref<Colour>(0x85d28c); }
inline addr& map_object() { return guest::ref<addr>(0x8ddf40); }
inline addr& call_of_screen_elements() { return guest::ref<addr>(0x8dde34); }
inline uint32_t screen_width() { return guest::ref<uint32_t>(0x85cd9c); }
inline uint32_t screen_height() { return guest::ref<uint32_t>(0x85cda0); }
inline const float* no_place() { return guest::ptr<float>(0x4aaf480); }
inline constexpr addr kScreenElementTable = 0x7d2db8, kRadarTable = 0x7d2dd4, kFixedMarkTable = 0x7d2d9c, kRadarMarkTable = 0x7b7fd0, kDrawScreenElements = 0x61c8f0;
inline constexpr OriginalText kElementSource{0x7d2ac4};
// Lists that are made when somebody asks for them first.
template <class List> List* on_demand(addr list, addr made, addr end) {
    if (uint32_t& flags = guest::ref<uint32_t>(made); !(flags & 1)) {
        flags |= 1;
        guest::ref<List>(list).count = 0;
        guest::ref<List>(list).is_sorted = 1;
        plain<int(addr)>(0x7759e6)(end);                    // atexit
    }
    return guest::ptr<List>(list);
}
inline MarksOfKind* radar_marks() { return on_demand<MarksOfKind>(0x8ddbb8, 0x8dddc0, 0x7a4710); }
inline ScreenElements* screen_elements() { return on_demand<ScreenElements>(0x8dde38, 0x8dde60, 0x7a4740); }
// Tuning values "UI.Radar..."; the program changes the place of the centre itself.
inline float& radar_x() { return guest::ref<float>(0x8de000); }
inline float& radar_y() { return guest::ref<float>(0x8de018); }
inline float& radar_range() { return guest::ref<float>(0x8de030); }
inline float& second_radar_range() { return guest::ref<float>(0x8de048); }
inline float range_filter() { return guest::ref<float>(0x8de060); }
inline float radar_radius() { return guest::ref<float>(0x8de090); }
inline float radar_limit() { return guest::ref<float>(0x8de0a8); }
inline float compass_radius() { return guest::ref<float>(0x8de0c0); }
inline float glass_radius() { return guest::ref<float>(0x8de0d8); }
inline float ground_radius() { return guest::ref<float>(0x8de0f0); }
inline float flashes_per_second() { return guest::ref<float>(0x8de150); }
inline float ignored_radius() { return guest::ref<float>(0x8ddf4c); }
inline float mark_size() { return guest::ref<float>(0x8ddfe8); }
inline float far_mark_size() { return guest::ref<float>(0x8ddf94); }
inline bool disk_is_on() { return guest::ref<uint8_t>(0x8ddfdc) != 0; }
inline constexpr auto leave_radar = method<void(RadarMark*)>(0x4f4610);
inline constexpr auto always_draws_elements = plain<bool()>(0x4d73b0);
inline constexpr auto game_time = plain<x87()>(0x4d7f00);      // seconds
inline constexpr auto draw_quads = plain<int(uint32_t flags, const void* quads, uint32_t count, const Matrix*)>(0x44b470);
inline constexpr auto set_material_state = plain<void(addr material, uint32_t stage, uint32_t state, uint32_t value)>(0x46c7a0);
inline constexpr auto set_viewport_of_camera = plain<void(const float* area)>(0x47fc20); // 0: the whole one
template <class... A> void call_device(uint32_t method, A... args) { // Direct3D 9, without what the renderer remembers of its state
    const addr device = guest::ref<addr>(0x49cf1a8);
    port::Original<int(addr, A...)>::call(guest::ref<addr>(guest::ref<addr>(device) + method * 4), port::Convention::Stdcall, device, args...);
}
// ---- pictures
inline constexpr auto create_image = plain<addr()>(0x47fe70);
inline constexpr auto read_image = plain<int(addr image, const void* data, uint32_t format)>(0x47fed0);
inline constexpr auto release_image = plain<int(addr)>(0x47feb0);
inline constexpr auto create_texture = plain<addr(addr image)>(0x480450);
inline constexpr auto release_texture = plain<int(addr)>(0x480350);
inline constexpr auto create_material = plain<addr()>(0x46c330);
inline constexpr auto release_material = plain<int(addr)>(0x46c410);
inline constexpr auto add_texture = plain<void(addr material, addr texture)>(0x46c720);
inline constexpr auto find_any_object = plain<addr(uint32_t name)>(0x42d580);

// ---- start of the menus
struct ScriptReader;
inline constexpr OriginalText kLibraryPath{0x7d2a0c}, kCommonScript{0x7d2a98};
inline constexpr addr kLanguageFiles = 0x831100, kCommonReader = 0x8dddd4;
inline constexpr OriginalText kLanguages[] = {{0x7fa3e0}, {0}, {0x7d2a04}, {0x7d29fc}, {0x7d29f4}, {0x7d29ec}};
struct Menus {                                              // variables of src/menus/start.cpp in the original
    Ptr<Slot> assertion, console;                           // of the developers
    Ptr<zge::TextTable> texts;                              // 8dddcc
    uint32_t pack_users;
};
inline Menus& menus() { return guest::ref<Menus>(0x8dddc4); }
inline uint32_t language() { return guest::ref<uint32_t>(0x8bdd5c); }
inline addr& menu_memory() { return guest::ref<addr>(0x4aaf46c); }
inline constexpr auto create_memory = plain<addr(uint32_t bytes, uint32_t)>(0x485e00);
inline constexpr auto take_memory = plain<void*(addr memory, uint32_t bytes)>(0x485ee0);
inline constexpr auto construct_application = method<Application*(void*)>(0x41e910);
inline constexpr auto load_script = method<Slot*(Slot* into, addr reader, zge::Pack*, const char* name)>(0x433e80);
inline constexpr auto allocate_texts = plain<void*(uint32_t bytes)>(0x407190);
inline constexpr auto raise = method<bool(Slot* in, Slot* child)>(0x433690); // one place towards the front; false when it is there
inline constexpr auto use_button_font = plain<void(addr font)>(0x481a80);
inline constexpr auto name_button = plain<void(const char* name, uint32_t number)>(0x481a90);
struct ButtonName { OriginalText name; uint32_t number; };
inline constexpr ButtonName kButtonNames[] = {{{0x7d2a54}, 3}, {{0x7fa428}, 4}, {{0x7fa420}, 5}, {{0x7d2a4c}, 6}, {{0x7b9150}, 7}, {{0x7b9168}, 8}, {{0x7c414c}, 9}, {{0x7c4144}, 10},
    {{0x7c4148}, 11}, {{0x7c4140}, 12}, {{0x7d2a44}, 21}, {{0x7d2a3c}, 22}, {{0x7d2a34}, 1}, {{0x7d2a2c}, 2}, {{0x7d2a20}, 0}}; // Cross, Start, Select, DPad, both sticks, L1, R1, L2, R2, L3Press, R3Press, Circle, Square, Triangle
inline constexpr addr kSoundCallbacks[] = {0x61b6d0, 0x61b710, 0x61b750, 0x61b7d0, 0x61b790}; // in the order in which the application has them
} // namespace original
} // namespace xmn::menus
