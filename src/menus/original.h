#pragma once
// Functions and variables of the original program that the menus still use. Entries disappear with their rewrite.
#include "zge/program_exit.h"
#include "menus/actions.h"
#include "menus/components.h"
#include "menus/fonts.h"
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
inline constexpr OriginalText kStateSmall{image::text<0x7d1e38, "INGAME.IG_StencilSmall">()}, kStateInvisible{image::text<0x7d1e20, "INGAME.HUD_StateNCInvis">()}, kStateInvisibleHealing{image::text<0x7d1e04, "INGAME.HUD_StateNCInvHeal">()}, kStateIcemanHeals{image::text<0x7d1dec, "INGAME.HUD_StateIceHeal">()}, kStateFury{image::text<0x7d1dd4, "INGAME.HUD_StateWolFury">()}, kStateBoost{image::text<0x7d1db8, "INGAME.HUD_StateIceBoost">()};
inline constexpr OriginalText kPowerFury{image::text<0x7d1d48, "InGame.HUD_PlayerPWR_FURY">()}, kPowerTeleport{image::text<0x7d1d64, "InGame.HUD_PlayerPWR_BAMF1">()}, kPowerIce{image::text<0x7d1d80, "InGame.HUD_PlayerPWR_ICE">()};
inline constexpr OriginalText kBossWithPower{image::text<0x7d1ea4, "INGAME.HUD_BossBGpwr">()}, kBossWithoutPower{image::text<0x7d1e70, "INGAME.HUD_BossBGnop">()}, kAllyWithPower{image::text<0x7d1f18, "INGAME.HUD_AllyBGpwr">()}, kAllyWithout{image::text<0x7d1f50, "INGAME.HUD_AllyBGnop">()}, kAllyHealthEnd{image::text<0x7d1fa4, "INGAME.HUD_AllyHealthEnd">()};
inline constexpr OriginalText kObjectiveOpen{image::text<0x7d1cf8, "PAUSEMENU.HUD_MOStatINC">()}, kObjectiveDone{image::text<0x7d1d10, "PAUSEMENU.HUD_MOStatCOM">()}, kObjectiveFailed{image::text<0x7d1cdc, "PAUSEMENU.HUD_MOStatFAIL">()};
inline constexpr OriginalText kNoHeroName{image::text<0x7abfe8, "INVALID">()};
inline constexpr OriginalText kCountOfFive{image::text<0x7aecb0, "%d/5">()}, kCountOfOne{image::text<0x7aecc4, "%d/1">()}, kClockTime{image::text<0x7d2070, "%d:%02d:%03d">()}, kClockChange{image::text<0x7d2080, "%02d:%03d">()}, kClockLoss{image::text<0x7d208c, "-%02d:%03d">()}; // "%d/5", "%d/1", "%d:%02d:%03d", "%02d:%03d", "-%02d:%03d"
inline constexpr OriginalText kDisplayFont{image::text<0x7fd154, "HUDFONT.AdvSub_30OL">()}, kButtonFont{image::text<0x7d2a5c, "Buttons.buttonFont">()};
inline constexpr auto format_two_numbers = plain<const char*(const char* format, uint32_t, uint32_t)>(0x407610);
inline constexpr auto format_three_numbers = plain<const char*(const char* format, uint32_t, uint32_t, uint32_t)>(0x407610);
inline constexpr auto profile_options = plain<addr()>(0x611c70);
inline bool shows_film_subtitles() { return guest::ref<uint32_t>(profile_options() + 0x14) != 0; }
inline bool shows_game_subtitles() { return guest::ref<uint32_t>(profile_options() + 0x18) != 0; }

// ---- fonts
inline constexpr addr kCollectedLetters = 0x4a9cf00;
inline int32_t* widths_of_lines() { return guest::ptr<int32_t>(0x4abff40); }
inline constexpr OriginalText kTextSource{image::text<0x7fb7b8, "zfontCharsetDrawEx">()};
inline uint32_t level_number() { return guest::ref<uint32_t>(0x49cdea8); }
inline uint32_t wanted_languages() { return guest::ref<uint32_t>(0x49ce0d8); }  // a bit for each
inline addr* texts_of_scenes() { return guest::ptr<addr>(0x49ce038); }          // two languages for each level

// ---- the page for keys, and the state of the game
struct KeyPage {                                            // variables of the main program
    addr bindings_of_page, kept_bindings;                   // 8e032c
};
inline KeyPage& key_page() { return guest::ref<KeyPage>(0x8e032c); }
inline uint8_t& page_takes_input() { return guest::ref<uint8_t>(0x8e02d6); }
inline uint32_t state_of_game() { return guest::ref<uint32_t>(guest::ref<uint32_t>(world::original::game_registries() + 8)); }

// ---- radar
struct RadarPicture { addr material; Ptr<const char> path; };
struct MarkKind { Ptr<const char> name; float size; Colour colour; uint32_t picture; uint32_t unknown_10[4]; float far_size; uint32_t unknown_24[3]; };
static_assert(sizeof(MarkKind) == 0x30);
// The pictures of the radar; their materials are loaded with the menus.
inline const image::Start<std::array<RadarPicture, 8>> kRadarPictures{0x831138, {{{0, {}},
    {0, {image::text<0x7d2bc4, "assets/UI/HUD/Radar/diskBlip.zmp">()}}, {0, {image::text<0x7d2b9c, "assets/UI/HUD/Radar/diskEdgeBlip.zmp">()}},
    {0, {image::text<0x7d2b7c, "assets/UI/HUD/Radar/overlay.zmp">()}}, {0, {image::text<0x7d2b58, "assets/UI/HUD/Radar/underlay.zmp">()}},
    {0, {image::text<0x7d2b34, "assets/UI/HUD/Radar/dScenePt.zmp">()}}, {0, {image::text<0x7d2b14, "assets/UI/HUD/Radar/flatTex.zmp">()}},
    {0, {image::text<0x7d2af0, "assets/UI/HUD/Radar/diskAlpha.zmp">()}}}}};
// name, size, colour, picture, four words, size when far, three words
inline const image::Start<std::array<MarkKind, 6>> kMarkKinds{0x831178, {{
    {{image::text<0x7d2d78, "kxmenRadarBlipPlayer">()}, 0.016667f, {0x01, 0xe7, 0xf5, 0xff}, 1, {0x3c88893b, 0x3c88893b, 0xff00c800, 0}, 0.016667f, {0x42c80000, 0xff00c800, 0}},
    {{image::text<0x7d2d64, "kxmenRadarBlipEnemy">()}, 0.016667f, {0xff, 0x32, 0x32, 0xff}, 1, {0x3c88893b, 0x3c88893b, 0x9bffffff, 0}, 0.016667f, {0x42c80000, 0x9b00009b, 0}},
    {{image::text<0x7d2d48, "kxmenRadarBlipEnemyLocked">()}, 0.016667f, {0xff, 0x32, 0x32, 0xff}, 1, {0x3c88893b, 0x3c88893b, 0xffffffff, 0}, 0.016667f, {0x42c80000, 0xff00009b, 0}},
    {{image::text<0x7d2d2c, "kxmenRadarBlipScenePoint">()}, 0.016667f, {0xc8, 0xc8, 0xc8, 0xff}, 5, {0x3cf5c28f, 0x3f000000, 0xffffffff, 0}, 0.05f, {0x461c4000, 0x80ffffff, 0}},
    {{image::text<0x7d2d10, "kxmenRadarBlipHealingSpot">()}, 0.016667f, {0x00, 0x00, 0xff, 0xff}, 5, {0x3cf5c28f, 0x3f000000, 0xffffffff, 0}, 0.05f, {0x461c4000, 0x80ffffff, 0}},
    {{image::text<0x7d2cf8, "kxmenRadarBlipFriend">()}, 0.016667f, {0x46, 0xff, 0x46, 0xff}, 1, {0x3cf5c28f, 0x3c88893b, 0xffffffff, 0}, 0.05f, {0x461c4000, 0xff00ff00, 0}}}}};
inline RadarPicture* radar_pictures() { return guest::ptr<RadarPicture>(kRadarPictures.at); }
inline MarkKind* mark_kinds() { return guest::ptr<MarkKind>(kMarkKinds.at); }
inline const image::Start<std::array<float, 3>> kZoomRanges{0x831298, {130.0f, 130.0f, 130.0f}};
inline float (&ranges_of_zoom())[3] { return guest::ref<float[3]>(kZoomRanges.at); }
inline const image::Start<float> kPictureDepth{0x831130, 0.1f};
inline float picture_depth() { return *kPictureDepth; }
inline const image::Start<Colour> kWhiteAtStart{0x85d28c, {255, 255, 255, 255}};
inline Colour white() { return *kWhiteAtStart; }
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
        zge::at_exit(end);                    // atexit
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
inline constexpr auto set_material_state = plain<void(addr material, uint32_t stage, uint32_t state, uint32_t value)>(0x46c7a0);
template <class... A> void call_device(uint32_t method, A... args) { // Direct3D 9, without what the renderer remembers of its state
    const addr device = guest::ref<addr>(0x49cf1a8);
    port::Original<int(addr, A...)>::call(guest::ref<addr>(guest::ref<addr>(device) + method * 4), port::Convention::Stdcall, device, args...);
}
// ---- pictures
inline constexpr auto create_material = plain<addr()>(0x46c330);
inline constexpr auto release_material = plain<int(addr)>(0x46c410);
inline constexpr auto add_texture = plain<void(addr material, addr texture)>(0x46c720);

// ---- start of the menus
inline constexpr OriginalText kLibraryPath{image::text<0x7d2a0c, "assets\\uilib.zal">()}, kCommonScript{image::text<0x7d2a98, "common.zsc">()};
// The file of texts of each language, by the language's number.
inline const image::Start<std::array<addr, 12>> kLanguageFiles{0x831100, {image::text<0x7d29d0, "assets\\Strings\\english.zst">(), 0,
    image::text<0x7d29b4, "assets\\Strings\\french.zst">(), image::text<0x7d2998, "assets\\Strings\\spanish.zst">(), image::text<0x7d297c, "assets\\Strings\\german.zst">(),
    image::text<0x7d2960, "assets\\Strings\\italian.zst">(), image::text<0x7d2944, "assets\\Strings\\dutch.zst">()}};
inline ScriptReader* common_reader() { return guest::ptr<ScriptReader>(0x8dddd4); }
inline constexpr OriginalText kLanguages[] = {{image::text<0x7fa3e0, "ENGLISH">()}, {0}, {image::text<0x7d2a04, "FRENCH">()}, {image::text<0x7d29fc, "SPANISH">()}, {image::text<0x7d29f4, "GERMAN">()}, {image::text<0x7d29ec, "ITALIAN">()}};
struct Menus {                                              // variables of src/menus/start.cpp in the original
    Ptr<Slot> assertion, console;                           // of the developers
    Ptr<zge::TextTable> texts;                              // 8dddcc
    uint32_t pack_users;
};
inline Menus& menus() { return guest::ref<Menus>(0x8dddc4); }
inline uint32_t language() { return guest::ref<uint32_t>(0x8bdd5c); }
inline constexpr auto allocate_texts = plain<void*(uint32_t bytes)>(0x407190);
struct ButtonName { OriginalText name; uint32_t number; };
inline constexpr OriginalText kStartButton{image::text<0x7fa428, "Start">()}, kSelectButton{image::text<0x7fa420, "Select">()}, kCancelButton{image::text<0x7fa418, "Cancel">()}, kOptionsButton{image::text<0x7fa410, "Options">()}, kOptions2Button{image::text<0x7fa404, "Options2">()};
inline constexpr ButtonName kButtonNames[] = {{{image::text<0x7d2a54, "Cross">()}, 3}, {kStartButton, 4}, {kSelectButton, 5}, {{image::text<0x7d2a4c, "DPad">()}, 6}, {{image::text<0x7b9150, "LeftStick">()}, 7}, {{image::text<0x7b9168, "RightStick">()}, 8}, {{image::text<0x7c414c, "L1">()}, 9}, {{image::text<0x7c4144, "R1">()}, 10},
    {{image::text<0x7c4148, "L2">()}, 11}, {{image::text<0x7c4140, "R2">()}, 12}, {{image::text<0x7d2a44, "L3Press">()}, 21}, {{image::text<0x7d2a3c, "R3Press">()}, 22}, {{image::text<0x7d2a34, "Circle">()}, 1}, {{image::text<0x7d2a2c, "Square">()}, 2}, {{image::text<0x7d2a20, "Triangle">()}, 0}}; // Cross, Start, Select, DPad, both sticks, L1, R1, L2, R2, L3Press, R3Press, Circle, Square, Triangle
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
// The commands of the scripts and what runs each; 0x564780 does nothing. Their hashes are made at the start (hash_commands).
inline const image::Start<std::array<Command, 37>> kCommands{0x8a6c50, {{
    {"SET", 0, {0x4a4c20}}, {"IF", 0, {0x4a4cf0}}, {"PLAY", 0, {0x4a5660}}, {"PLAYFROM", 0, {0x4a5610}}, {"COMMAND", 0, {0x4a57f0}}, {"ADD", 0, {0x4a4c70}},
    {"SUB", 0, {0x4a4c90}}, {"MULT", 0, {0x4a4cb0}}, {"DIV", 0, {0x4a4cd0}}, {"ROUND", 0, {0x564780}}, {"GOTO", 0, {0x4a3af0}}, {"LINEAR", 0, {0x4a55e0}},
    {"RAND", 0, {0x564780}}, {"DECLARE", 0, {0x4a3bb0}}, {"UNDECLARE", 0, {0x4a3df0}}, {"STRCAT", 0, {0x564780}}, {"STRCMP", 0, {0x564780}}, {"STREXTRACT", 0, {0x564780}},
    {"STRTOKEN", 0, {0x564780}}, {"REFRESH", 0, {0x4a5d00}}, {"EXIT", 0, {0x564780}}, {"STOP", 0, {0x4a5710}}, {"ABORT", 0, {0x564780}}, {"CALL", 0, {0x4a5860}},
    {"SETFOCUS", 0, {0x4a5b10}}, {"KILLFOCUS", 0, {0x4a5ca0}}, {"DESTROY", 0, {0x564780}}, {"LOADLIB", 0, {0x4a5d40}}, {"LOAD", 0, {0x4a4c40}},
    {"UNLOADLIB", 0, {0x4a5df0}}, {"DEBUG_PRINT", 0, {0x4a56d0}}, {"REPORTLIB", 0, {0x564780}}, {"FORMAT", 0, {0x4a5b50}}, {"LOADIMAGE", 0, {0x4a5d90}},
    {"PLAYSOUND", 0, {0x564780}}, {"SORT", 0, {0x564780}}, {"REGCOLOR", 0, {0x4a5750}}}}};
inline Command (&commands())[37] { return guest::ref<Command[37]>(kCommands.at); }
inline constexpr uint32_t kEventCount = 55;
inline Event (&events())[kEventCount] { return guest::ref<Event[kEventCount]>(0x4aa96e0); }
inline Ptr<Slot> running_object() { const addr state = guest::ref<addr>(0x4aa96d8); return state ? guest::ref<Ptr<Slot>>(state + 0x1614) : Ptr<Slot>{}; }
inline zge::Tree& native_functions() { return application()->native_functions; }
inline Ptr<ActionSystem>& action_system() { return guest::ref<Ptr<ActionSystem>>(0x4aa9974); }
// ---- texts ----
inline constexpr OriginalText kWhole{image::text<0x7f92ec, "%d">()}, kNumber{image::text<0x7f9538, "%f">()}, kFourWholes{image::text<0x7fc800, "%d %d %d %d">()}, kThreeNumbers{image::text<0x7fc7f4, "%f %f %f">()}, kOnlyHash{image::text<0x7f7dac, "(null:hashname)">()}, kNothing{0x4ab6b0c}, kLetters{image::text<0x7fd338, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz1234567890:<>,!@#$%&*()?'~|">()};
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
inline uint16_t page_count(addr font) { return guest::ref<uint16_t>(font + 4); }
inline addr page_of_font(addr font, uint32_t page) { return guest::ref<addr>(font + 8) + page * 0x28; }
inline addr& material_of_page(addr font, uint32_t page) { return guest::ref<addr>(page_of_font(font, page) + 0x24); }
inline const char* file_of_font(addr font) { return guest::ptr<const char>(page_of_font(font, 0) + 4); }
inline uint16_t& users_of_material(addr material) { return guest::ref<uint16_t>(material + 6); }
inline constexpr auto set_state_of_material = port::OriginalAt<void(uint32_t value, uint32_t state, addr material, uint32_t stage), port::At::None, port::At::Eax, port::At::Edx, port::At::Ecx>{0x46ce30};
// ---- drawing ----
// ---- frame ----
inline constexpr addr kKeyLess = 0x4043d0;                  // order of a tree
inline int32_t* screen_size() { return guest::ptr<int32_t>(0x85cd9c); }
inline zge::FrameList* list_of_drawn() { return guest::ptr<zge::FrameList>(0x49c5624); }
inline zge::FrameList* list_of_updates() { return guest::ptr<zge::FrameList>(0x49c5664); }
inline constexpr addr kDrawMenus = 0x41eef0, kUpdateMenus = 0x41ef90;
inline constexpr OriginalText kApplicationSource{0x7fa344};
inline uint32_t milliseconds() { return guest::ref<uint32_t>(0x49cf1fc); }
inline uint32_t& last_update() { return guest::ref<uint32_t>(0x4ab6b10); }
inline Ptr<Component>& waiting_sniffer() { return guest::ref<Ptr<Component>>(0x4aaf69c); }
inline uint8_t& sniffer_may_work() { return guest::ref<uint8_t>(0x4aaf3b4); }
// ---- the page for keys ----
inline uint32_t& page_of_keys() { return guest::ref<uint32_t>(0x8e0308); }
struct PageOfMouse {
    int32_t line, line_under_mouse;                         // the chosen line, from 1; 0: under no line
    int32_t unknown_354, place_under_mouse, pips_under_mouse; // of a line: left and right choices, or the slider
    int32_t lines_to_turn, steps_across;                    // presses that are still to be given
    int32_t came_from;                                      // line of the second page that led to this one, 0: none
};
inline PageOfMouse& page_of_mouse() { return guest::ref<PageOfMouse>(0x8e034c); }
static_assert(offsetof(PageOfMouse, lines_to_turn) == 0x14);
inline int32_t window_width() { return guest::ref<int32_t>(0x838578); }
inline int32_t window_height() { return guest::ref<int32_t>(0x83857c); }
inline uint8_t& prompt_is_drawn() { return guest::ref<uint8_t>(0x8e0400); }
inline constexpr uint32_t kPromptLibrary = 0xd98b474;
inline constexpr OriginalText kPromptLibraryPath{image::text<0x7fd168, "uilib:HUDFont.zif">()}, kEscapeKey{image::text<0x7fb80c, "ESC_KEY">()}, kReturnKey{image::text<0x7fb7f4, "RETURN_KEY">()}, kPauseController{image::text<0x7fd138, "PAUSE_CONTROLLER">()}, kPauseControls{image::text<0x7fd128, "PAUSE_CONTROLS">()};
inline constexpr OriginalText kSpaceKey{image::text<0x7fd224, "$KTR_KEYBOARD_SPC">()}, kDeleteKey{image::text<0x7fd210, "$KTR_KEYBOARD_DEL">()}, kBackKey{image::text<0x7fd1fc, "$KTR_KEYBOARD_BACK">()}, kEndKey{image::text<0x7fd1e8, "$KTR_KEYBOARD_END">()};
} // namespace original
} // namespace xmn::menus
