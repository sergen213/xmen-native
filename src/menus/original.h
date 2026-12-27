#pragma once
// Functions and variables of the original program that the menus still use. Entries disappear with their rewrite.
#include "menus/actions.h"
#include "menus/components.h"
#include "menus/original_names.h"
#include "menus/radar.h"
#include "menus/script.h"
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
inline bool is_wide() { return guest::ref<uint32_t>(0x85cdb0) != 0; }

// ---- displays
inline Displays& displays() { return guest::ref<Displays>(0x8ddb20); }
inline uint8_t& radar_is_on() { return guest::ref<uint8_t>(0x8de1b0); }
inline constexpr addr kHudElementTable = 0x7d18a4, kHudManagerTable = 0x7d2184, kHeroDisplayTable = 0x7d240c, kBossDisplayTable = 0x7d2514, kAllyDisplayTable = 0x7d2590, kRadarDisplayTable = 0x7d25b4,
    kMessageDisplayTable = 0x7d26a0, kSubtitleDisplayTable = 0x7d2728, kHelpDisplayTable = 0x7d274c, kPickupDisplayTable = 0x7d27fc, kClockDisplayTable = 0x7d2884, kResultDisplayTable = 0x7d2924;
inline constexpr OriginalText kNoText{0x7f7c8a};
inline const zge::Vector* no_vector() { return guest::ptr<const zge::Vector>(0x4ab6b20); }
inline constexpr OriginalText kStateSmall{0x7d1e38}, kStateInvisible{0x7d1e20}, kStateInvisibleHealing{0x7d1e04}, kStateIcemanHeals{0x7d1dec}, kStateFury{0x7d1dd4}, kStateBoost{0x7d1db8};
inline constexpr OriginalText kPowerFury{0x7d1d48}, kPowerTeleport{0x7d1d64}, kPowerIce{0x7d1d80};
inline constexpr OriginalText kBossWithPower{0x7d1ea4}, kBossWithoutPower{0x7d1e70}, kAllyWithPower{0x7d1f18}, kAllyWithout{0x7d1f50}, kAllyHealthEnd{0x7d1fa4};
inline constexpr OriginalText kObjectiveOpen{0x7d1cf8}, kObjectiveDone{0x7d1d10}, kObjectiveFailed{0x7d1cdc};
inline constexpr OriginalText kCountOfFive{0x7aecb0}, kCountOfOne{0x7aecc4}, kClockTime{0x7d2070}, kClockChange{0x7d2080}, kClockLoss{0x7d208c}; // "%d/5", "%d/1", "%d:%02d:%03d", "%02d:%03d", "-%02d:%03d"
inline constexpr OriginalText kDisplayFont{0x7fd154}, kButtonFont{0x7d2a5c};
inline constexpr auto format_two_numbers = plain<const char*(const char* format, uint32_t, uint32_t)>(0x407610);
inline constexpr auto format_three_numbers = plain<const char*(const char* format, uint32_t, uint32_t, uint32_t)>(0x407610);
inline constexpr auto play_accept = plain<void()>(0x5ffaa0), play_back = plain<void()>(0x5ffac0); // sounds
inline constexpr auto profile_options = plain<addr()>(0x611c70);
inline bool shows_film_subtitles() { return guest::ref<uint32_t>(profile_options() + 0x14) != 0; }
inline bool shows_game_subtitles() { return guest::ref<uint32_t>(profile_options() + 0x18) != 0; }

// ---- fonts
struct TextStyle {
    float x, y, unknown_08, unknown_0c;
    float scale[3];
    uint32_t unknown_1c;
    Colour colour;
    float spacing, tracking;
    uint32_t alignment;                                     // see Alignment
    uint32_t flags;                                         // 0x10: all letters are equally wide
    float angle;
    float width, height;                                    // in pixels: the answer of draw_text
};
static_assert(sizeof(TextStyle) == 0x40);
struct TextBox { float left, top, right, bottom; };
inline constexpr auto measure_text = plain<int32_t(addr font, const TextStyle*, const char* text, TextBox* to, int32_t* widths)>(0x482210);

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
inline constexpr OriginalText kLibraryPath{0x7d2a0c}, kCommonScript{0x7d2a98};
inline constexpr addr kLanguageFiles = 0x831100;
inline ScriptReader* common_reader() { return guest::ptr<ScriptReader>(0x8dddd4); }
inline constexpr OriginalText kLanguages[] = {{0x7fa3e0}, {0}, {0x7d2a04}, {0x7d29fc}, {0x7d29f4}, {0x7d29ec}};
struct Menus {                                              // variables of src/menus/start.cpp in the original
    Ptr<Slot> assertion, console;                           // of the developers
    Ptr<zge::TextTable> texts;                              // 8dddcc
    uint32_t pack_users;
};
inline Menus& menus() { return guest::ref<Menus>(0x8dddc4); }
inline uint32_t language() { return guest::ref<uint32_t>(0x8bdd5c); }
inline constexpr auto allocate_texts = plain<void*(uint32_t bytes)>(0x407190);
inline constexpr auto use_button_font = plain<void(addr font)>(0x481a80);
inline constexpr auto name_button = plain<void(const char* name, uint32_t number)>(0x481a90);
struct ButtonName { OriginalText name; uint32_t number; };
inline constexpr OriginalText kStartButton{0x7fa428}, kSelectButton{0x7fa420}, kCancelButton{0x7fa418}, kOptionsButton{0x7fa410}, kOptions2Button{0x7fa404};
inline constexpr ButtonName kButtonNames[] = {{{0x7d2a54}, 3}, {kStartButton, 4}, {kSelectButton, 5}, {{0x7d2a4c}, 6}, {{0x7b9150}, 7}, {{0x7b9168}, 8}, {{0x7c414c}, 9}, {{0x7c4144}, 10},
    {{0x7c4148}, 11}, {{0x7c4140}, 12}, {{0x7d2a44}, 21}, {{0x7d2a3c}, 22}, {{0x7d2a34}, 1}, {{0x7d2a2c}, 2}, {{0x7d2a20}, 0}}; // Cross, Start, Select, DPad, both sticks, L1, R1, L2, R2, L3Press, R3Press, Circle, Square, Triangle
inline constexpr addr kSoundCallbacks[] = {0x61b6d0, 0x61b710, 0x61b750, 0x61b7d0, 0x61b790}; // in the order in which the application has them

// ---- memory, classes ----
inline Memory (&memories())[128] { return guest::ref<Memory[128]>(0x4a9f4a0); }
inline const Memory::Source& usual_memory() { return guest::ref<Memory::Source>(0x4a9f498); }
inline Ptr<Memory>& menu_memory_place() { return guest::ref<Ptr<Memory>>(0x4aaf46c); }
inline Memory* menu_memory() { return menu_memory_place().get(); }
inline ClassList& slot_classes() { return guest::ref<ClassList>(0x4ab10b0); }
// Tables of virtual functions. They also tell what a slot is.
inline constexpr addr kSlotTable = 0x7fa824, kPropertyTable = 0x7fa1c4, kBoolTable = 0x7fa2bc, kWholeTable = 0x7fa304, kWholePointerTable = 0x7fa274, kBytePointerTable = 0x7fc7b4, kNumberPointerTable = 0x7fc76c,
    kNumberTable = 0x7fc8d4, kColourTable = 0x7fca4c, kVectorTable = 0x7fc88c, kTextTable = 0x7fc71c, kAssetTable = 0x7fca94, kTextListTable = 0x7fcef4, kReferenceTable = 0x7fcf3c, kScriptTable = 0x7fc6d4;
inline constexpr addr kComponentTable = 0x7fc824, kScreenSpaceTable = 0x7fc91c, kApplicationTable = 0x7fa20c, kKeySnifferTable = 0x7fcd54, kMenuTable = 0x7fce24, kMenuPlusTable = 0x7fcc1c, kImageTable = 0x7fcae4,
    kFrameTable = 0x7fce8c, kLabelTable = 0x7fc9e4, kTextAreaTable = 0x7fccec, kGroupTable = 0x7fcbb4, kPieTimerTable = 0x7fcdbc, kButtonTable = 0x7fcf8c, kKeyboardTable = 0x7fcb4c, kInputGroupTable = 0x7fcff4, kTogglerTable = 0x7fcc84;
inline constexpr addr kAssetItemTable = 0x7fb85c, kLibraryTable = 0x7fb89c, kLibrarySystemTable = 0x7fb8dc, kActionTable = 0x7fdf54, kActionScriptTable = 0x7fdefc, kInterpolateTable = 0x7fdea4, kActionSystemTable = 0x7fdf9c,
    kInstanceTable = 0x7fdf40, kInterpolateInstanceTable = 0x7fdee8;
inline constexpr addr kPropertyTables[] = {kPropertyTable, kBoolTable, kWholeTable, kWholePointerTable, kBytePointerTable, kNumberPointerTable, kNumberTable, kColourTable, kVectorTable, kTextTable, kAssetTable, kTextListTable, kReferenceTable, kScriptTable};
inline constexpr addr kComponentTables[] = {kComponentTable, kScreenSpaceTable, kApplicationTable, kKeySnifferTable, kMenuTable, kMenuPlusTable, kImageTable, kFrameTable, kLabelTable, kTextAreaTable, kGroupTable, kPieTimerTable, kButtonTable,
    kKeyboardTable, kInputGroupTable, kTogglerTable};
inline constexpr addr kActionTables[] = {kActionTable, kActionScriptTable, kInterpolateTable};
struct ComponentClass { const char* name; addr create; };
inline constexpr ComponentClass kComponentClasses[] = {{"guiGroup", 0x498200}, {"guiImage", 0x498250}, {"guiLabel", 0x498110}, {"guiTextBox", 0x4981b0}, {"guiFrame", 0x498160}, {"guiMenu", 0x497f20}, {"guiMenuPlus", 0x497f80},
    {"guiKeyboard", 0x498060}, {"guiKeySniffer", 0x497ff0}, {"guiPieTimer", 0x498320}, {"guiButton", 0x4982f0}, {"guiToggler", 0x4980e0}, {"guiInputGroup", 0x4980b0}};
inline constexpr addr kCreateScreenSpace = 0x41e690, kCreateActionScript = 0x4a6250, kCreateInterpolate = 0x4a62b0;
// ---- scripts ----
struct LastCommand { addr run; uint32_t name; };
inline LastCommand& last_command() { return guest::ref<LastCommand>(0x4ab6b30); }
inline Command (&commands())[37] { return guest::ref<Command[37]>(0x8a6c50); }
inline constexpr uint32_t kEventCount = 55;
inline Event (&events())[kEventCount] { return guest::ref<Event[kEventCount]>(0x4aa96e0); }
inline Ptr<Slot> running_object() { const addr state = guest::ref<addr>(0x4aa96d8); return state ? guest::ref<Ptr<Slot>>(state + 0x1614) : Ptr<Slot>{}; }
inline zge::Tree& native_functions() { return application()->native_functions; }
inline Ptr<ActionSystem>& action_system() { return guest::ref<Ptr<ActionSystem>>(0x4aa9974); }
// ---- texts ----
inline constexpr OriginalText kWhole{0x7f92ec}, kNumber{0x7f9538}, kFourWholes{0x7fc800}, kThreeNumbers{0x7fc7f4}, kOnlyHash{0x7f7dac}, kNothing{0x4ab6b0c}, kLetters{0x7fd338};
inline constexpr auto format_number = plain<const char*(const char* format, double)>(0x407610);
inline constexpr auto format_three_floats = plain<const char*(const char* format, double, double, double)>(0x407610);
inline constexpr auto format_four_numbers = plain<const char*(const char* format, uint32_t, uint32_t, uint32_t, uint32_t)>(0x407610);
inline constexpr auto print_whole = plain<int32_t(char*, const char* format, int32_t)>(0x4075f0);
inline constexpr auto print_number = plain<int32_t(char*, const char* format, double)>(0x4075f0);
inline constexpr auto print_text = plain<int32_t(char*, const char* format, const char*)>(0x4075f0);
inline constexpr auto print_three_numbers = plain<int32_t(char*, const char* format, double, double, double)>(0x4075f0);
inline constexpr auto print_four_wholes = plain<int32_t(char*, const char* format, uint32_t, uint32_t, uint32_t, uint32_t)>(0x4075f0);
inline constexpr auto print_name_and_number = plain<int32_t(char*, const char* format, const char*, uint32_t)>(0x4075f0);
inline char* text_of_palette_name() { return guest::ptr<char>(0x4ab6b90); }
inline zge::Vector* colour_as_vector() { return guest::ptr<zge::Vector>(0x4ab6d10); }
inline zge::Vector* text_as_vector() { return guest::ptr<zge::Vector>(0x4ab6b80); }
inline char* expanded_text() { return guest::ptr<char>(0x49b5210); }
inline Ptr<zge::TextTable>& texts_in_use() { return guest::ref<Ptr<zge::TextTable>>(0x4aaf2e4); }
// ---- libraries ----
inline Ptr<Slot>& libraries() { return guest::ref<Ptr<Slot>>(0x4a9f494); }
inline Slot* menu_library() { return libraries().get(); }
struct LibraryChunk { char id[5]; addr read; };
inline constexpr LibraryChunk kLibraryChunks[] = {{"HLIB", 0x484a50}, {"UAST", 0x484d00}, {"HAST", 0x484c30}, {"UMTL", 0x484d00}, {"HMTL", 0x485290}, {"HFNT", 0x4853f0}, {"UFNT", 0x484d00}, {"UNAD", 0x484d50}};
inline constexpr addr kReadLibrary = 0x485990, kReadImage = 0x485ab0, kTextureLoaded = 0x484de0, kKeepAnimation = 0x484d30, kSkipChunk = 0x41e760;
inline Ptr<AssetItem>& loading_asset() { return guest::ref<Ptr<AssetItem>>(0x4aaf610); }
inline addr& texture_hook() { return guest::ref<addr>(0x4a9cea8); }
inline constexpr auto read_chunk = port::OriginalAt<int(zge::ChunkReader*, void* context), port::At::Eax, port::At::Esi, port::At::Edi>{0x44ad00}; // the one whose header was read
inline constexpr auto make_font = plain<addr(const void* data)>(0x481b10);
inline constexpr auto release_font = plain<void(addr)>(0x481ca0);
inline uint16_t page_count(addr font) { return guest::ref<uint16_t>(font + 4); }
inline addr page_of_font(addr font, uint32_t page) { return guest::ref<addr>(font + 8) + page * 0x28; }
inline addr& material_of_page(addr font, uint32_t page) { return guest::ref<addr>(page_of_font(font, page) + 0x24); }
inline const char* file_of_font(addr font) { return guest::ptr<const char>(page_of_font(font, 0) + 4); }
inline uint16_t& users_of_material(addr material) { return guest::ref<uint16_t>(material + 6); }
inline constexpr auto set_state_of_material = port::OriginalAt<void(uint32_t value, uint32_t state, addr material, uint32_t stage), port::At::None, port::At::Eax, port::At::Edx, port::At::Ecx>{0x46ce30};
struct ImageHeader { uint32_t flags, width, height, unknown_0c; addr unknown_10; uint32_t unknown_14; uint8_t format, unknown_19; uint16_t bits; addr pixels; };
inline constexpr OriginalText kNameAndNumber{0x7fa9d8}, kProcedural{0x85db00};
inline uint32_t& white_materials() { return guest::ref<uint32_t>(0x4aaf5fc); }
inline constexpr auto make_texture = port::OriginalAt<addr(addr name, addr image), port::At::Eax, port::At::Eax>{0x480390};
inline zge::Pool* pool_of_images() { return guest::ref<Ptr<zge::Pool>>(0x4a9ce88).get(); }
// ---- drawing ----
inline constexpr auto draw_triangles = port::OriginalAt<void(const zge::Matrix*, uint32_t flags, const void* triangles, uint32_t count), port::At::None, port::At::Edx>{0x44b840};
inline constexpr auto draw_lines = port::OriginalAt<void(const zge::Matrix*, uint32_t flags, const void* lines, uint32_t count), port::At::None, port::At::Edx>{0x44b4c0};
inline constexpr auto draw_text = plain<int32_t(addr font, TextStyle*, const char* text, uint32_t)>(0x483220);
inline constexpr auto draw_lines_of_text = port::OriginalAt<int32_t(const char* text, addr font, TextStyle*, float width, float height, int32_t first_line, int32_t* lines, uint32_t draws), port::At::Eax, port::At::Edx>{0x482680};
// ---- frame ----
inline constexpr addr kKeyLess = 0x4043d0;                  // order of a tree
inline int32_t* screen_size() { return guest::ptr<int32_t>(0x85cd9c); }
inline zge::FrameList* list_of_drawn() { return guest::ptr<zge::FrameList>(0x49c5624); }
inline zge::FrameList* list_of_updates() { return guest::ptr<zge::FrameList>(0x49c5664); }
inline constexpr addr kDrawMenus = 0x41eef0, kUpdateMenus = 0x41ef90;
inline constexpr OriginalText kApplicationSource{0x7fa344};
inline uint32_t milliseconds() { return guest::ref<uint32_t>(0x49cf1fc); }
inline uint32_t& last_update() { return guest::ref<uint32_t>(0x4ab6b10); }
inline uint32_t unknown_49cf32c() { return guest::ref<uint32_t>(0x49cf32c); }
inline Ptr<Component>& waiting_sniffer() { return guest::ref<Ptr<Component>>(0x4aaf69c); }
inline uint8_t& sniffer_may_work() { return guest::ref<uint8_t>(0x4aaf3b4); }
// ---- the page for keys ----
inline uint32_t& page_of_keys() { return guest::ref<uint32_t>(0x8e0308); }
inline uint8_t& unknown_8e030c() { return guest::ref<uint8_t>(0x8e030c); }
inline constexpr auto prepare_key_page = plain<void()>(0x61f7c0);
inline constexpr auto first_key_page = plain<uint32_t()>(0x61f870);
inline constexpr auto open_key_page = plain<void(uint32_t)>(0x61f370);
inline constexpr auto lines_of_page = plain<int32_t()>(0x61f9c0);
inline constexpr auto page_accepts = plain<void()>(0x61fc10), page_goes_back = plain<void()>(0x61fd60);
struct PageOfMouse { int32_t line, unknown_350, unknown_354[3], wheel, steps_across; };
inline PageOfMouse& page_of_mouse() { return guest::ref<PageOfMouse>(0x8e034c); }
static_assert(offsetof(PageOfMouse, wheel) == 0x14);
inline int32_t window_width() { return guest::ref<int32_t>(0x838578); }
inline int32_t window_height() { return guest::ref<int32_t>(0x83857c); }
inline uint8_t& prompt_is_drawn() { return guest::ref<uint8_t>(0x8e0400); }
inline constexpr uint32_t kPromptLibrary = 0xd98b474;
inline constexpr OriginalText kPromptLibraryPath{0x7fd168}, kEscapeKey{0x7fb80c}, kReturnKey{0x7fb7f4}, kPauseController{0x7fd138}, kPauseControls{0x7fd128};
inline constexpr OriginalText kSpaceKey{0x7fd224}, kDeleteKey{0x7fd210}, kBackKey{0x7fd1fc}, kEndKey{0x7fd1e8};
inline const char* platform_text(const char* name) { return plain<const char*(addr, const char*)>(0x62cf70)(guest::ref<addr>(0x8e03f4), name); }
} // namespace original
} // namespace xmn::menus
