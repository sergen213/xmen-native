#pragma once
// Functions, variables and texts of the original program that the front end still uses. Its library ("Sidecar") is original code.
#include "zge/program_exit.h"
#include "menus/front_end.h"
#include "menus/input.h"
#include "menus/key_page.h"
#include "menus/original.h"
#include "menus/save_library.h"
#include "menus/saves.h"
#include "menus/sidecar_behavior.h"
#include "menus/sidecar_text.h"
#include "world/anim_object.h"
#include "zge/director.h"
#include "zge/memory.h"
#include "zge/original.h"

namespace xmn::menus::sidecar::original {
using namespace menus::original;
// ---- library
// ---- texts
inline constexpr OriginalText kListSource{0x7d02b0}, kKerningSource{0x7d0310};
inline constexpr addr kDistancesTable = 0x7d030c, kPairsTable = 0x7d0304, kFontsTable = 0x7d02fc, kDestroyFonts = 0x60d440;
inline Ptr<AllFonts>& fonts() { return guest::ref<Ptr<AllFonts>>(0x8dc8c0); }
// The one-entry table that takes the fonts' end: 0x800c98.
inline const image::Table kAtExitOfFonts{0x800c98, nullptr, {image::bound("sidecar::register_singleton")}};
inline auto at_exit() { return zge::Callback<void(AllFonts*, addr destroy)>{guest::ref<addr>(kAtExitOfFonts.at)}; }

// ---- names of values in the tree
namespace names {
inline constexpr OriginalText kDebug{image::text<0x7d0cac, "Debug">()}, kLevels{image::text<0x7d0c9c, "Debug/Missions">()}, kLevel{image::text<0x7d0c80, "Debug/Missions/Mission%i">()}, kLevelName{image::text<0x7d0c60, "Debug/Missions/Mission%i/Name">()}, kStages{image::text<0x7d0c40, "Debug/Missions/Mission%i/Stages">()}, kStage{image::text<0x7d0c18, "Debug/Missions/Mission%i/Stages/Stage%i">()}, kStageName{image::text<0x7d0be8, "Debug/Missions/Mission%i/Stages/Stage%i/Name">()}, kStageDescription{image::text<0x7d0bb4, "Debug/Missions/Mission%i/Stages/Stage%i/Description">()},
    kDebugOn{image::text<0x7d0cb4, "Debug/Debug_On">()}, kStageToLaunch{image::text<0x7d0cc4, "Debug/Stage_To_Launch">()}, kMissionToLaunch{image::text<0x7d0ea0, "Debug/Mission_To_Launch">()};
inline constexpr OriginalText kScript{image::text<0x7d0dcc, "Application/RunDirectorScript">()}, kScriptIsDone{image::text<0x7d0cdc, "Application/RunDirectorScriptDone">()}, kScriptTells{image::text<0x7d0e28, "Application/RunDirectorScriptNotify">()}, kSkipScript{image::text<0x7d0e04, "Application/RunDirectorScriptBypass">()}, kGameVersion{image::text<0x7d0e88, "Application/GameVersion">()}, kPressStart{image::text<0x7d0e68, "Application/Triggers/PressStart">()}, kLaunchMission{image::text<0x7d0e4c, "Application/LaunchMission">()},
    kKillSound{image::text<0x7d0dbc, "Sound/KillSound">()}, kActiveScreen{image::text<0x7d0da0, "Application/ActiveScreen">()}, kSwitchScreen{image::text<0x7b5c74, "Application/SwitchScreen">()}, kPreUi{image::text<0x7b5bdc, "Application/PreUI">()}, kLanguage{image::text<0x7b5cb0, "Languages/Language">()}, kDialogResponse{image::text<0x7b5bb8, "Application/Triggers/DialogResponse">()}, kQuitGame{image::text<0x7d1670, "Application/QuitGame">()}, kStopVibration{image::text<0x7d16e4, "Application/Triggers/StopVibration">()},
    kCorruptProfile{image::text<0x7d15c8, "Application/Triggers/CorruptProfile">()}, kAllowCheats{image::text<0x7d1018, "Application/Triggers/AllowCheats">()}, kActivePopup{image::text<0x7d0fac, "Application/ActivePopup">()}, kKeyPressed{image::text<0x7d0f8c, "Application/Keyboard/KeyPressed">()}, kControllerFocus{image::text<0x7d1618, "Application/Triggers/ControllerFocus">()}, kControllerPort{image::text<0x7d0ff0, "Application/Hardware/Controller_Port">()}, kControllerIsThere{image::text<0x7d0fc4, "Application/Hardware/Controller_Is_There">()};
inline constexpr OriginalText kLeftButton{image::text<0x7d1658, "Mouse/LeftButtonPressed">()}, kMouseX{image::text<0x7d164c, "Mouse/PosX">()}, kMouseY{image::text<0x7d1640, "Mouse/PosY">()}, kMouseIsOver{image::text<0x7d1608, "Mouse/Rollover">()};
inline constexpr OriginalText kCurrentProfile{image::text<0x7d0dec, "Saves/Current_Profile">()}, kNewProfile{image::text<0x7d10f4, "Saves/New_Profile">()}, kUpdateProfile{image::text<0x7d107c, "Saves/Update_Profile">()}, kSaving{image::text<0x7d10e0, "Saves/Saving_Status">()}, kLoading{image::text<0x7d10c8, "Saves/Loading_Status">()}, kDeleting{image::text<0x7d10b0, "Saves/Deleting_Status">()}, kLoadingProfiles{image::text<0x7d1108, "Saves/LoadingProfiles_Status">()},
    kCheckCard{image::text<0x7d1094, "Saves/CheckForMemoryCard">()};
inline constexpr OriginalText kProfileName{image::text<0x7d1428, "Saves/Profile%i/Profile_Name">()}, kProfileIsValid{image::text<0x7d140c, "Saves/Profile%i/Is_Valid">()}, kProfileMission{image::text<0x7d13ec, "Saves/Profile%i/Current_Mission">()}, kChosenMission{image::text<0x7d0eb8, "Saves/Profile%d/Current_Mission">()}, kProfileDangerRoom{image::text<0x7d13d0, "Saves/Profile%i/Danger_Room">()}, kProfilePoints{image::text<0x7d125c, "Saves/Profile%i/Points">()};
inline constexpr OriginalText kSpeechVolume{image::text<0x7d13b4, "Options/Audio/Dialog_Volume">()}, kMusicVolume{image::text<0x7d1398, "Options/Audio/Music_Volume">()}, kEffectsVolume{image::text<0x7d137c, "Options/Audio/SFX_Volume">()}, kSoundMode{image::text<0x7d1360, "Options/Audio/Sound_Mode">()}, kQuietMusicVolume{image::text<0x7d1754, "Options/Audio/Music_Volume_NoAudition">()}, kQuietEffectsVolume{image::text<0x7d1730, "Options/Audio/SFX_Volume_NoAudition">()},
    kQuietSpeechVolume{image::text<0x7d1708, "Options/Audio/Dialog_Volume_NoAudition">()};
inline constexpr OriginalText kBrightness{image::text<0x7d1344, "Options/Video/Brightness">()}, kDarkest{image::text<0x7d16a8, "Options/Video/Brightness_MIN">()}, kBrightest{image::text<0x7d1688, "Options/Video/Brightness_MAX">()}, kGameSubtitles{image::text<0x7d1324, "Options/Video/Game_Subtitles">()}, kFilmSubtitles{image::text<0x7d1304, "Options/Video/Movie_Subtitles">()}, kWideScreen{image::text<0x7d12e8, "Options/Video/Widescreen">()};
inline constexpr OriginalText kDefaultDifficulty{image::text<0x7d14e8, "Options/GamePlay/Default_Difficulty">()}, kDifficulty{image::text<0x7d16c8, "Options/GamePlay/Difficulty">()}, kVibration{image::text<0x7d12cc, "Options/GamePlay/Dual_Shock">()}, kInvertX{image::text<0x7d12b0, "Options/GamePlay/Invert_X">()}, kInvertY{image::text<0x7d1294, "Options/GamePlay/Invert_Y">()}, kInvertPitch{image::text<0x7d1274, "Options/GamePlay/Invert_Pitch">()}, kMouseSensitivity{image::text<0x7d1578, "Options/GamePlay/Mouse_Sensitivity">()};
inline constexpr OriginalText kResolutions{image::text<0x7d1550, "Options/Advanced/Resolutions">()}, kResolutionOfList{image::text<0x7d1528, "Options/Advanced/Resolutions/Resolution">()}, kResolution{image::text<0x7d150c, "Options/Advanced/Resolution">()}, kSampling{image::text<0x7d1464, "Options/Advanced/MultiSampling">()}, kSamplingOfList{image::text<0x7d1484, "Options/Advanced/MultiSamplings/MultiSampling">()}, kShadows{image::text<0x7d159c, "Options/Advanced/Shadows">()};
inline constexpr OriginalText kMutationsAtStart{image::text<0x7d1058, "Missions/MissionMutationsAtStart">()}, kShowBonus{image::text<0x7d103c, "Bonus_Features/Show_Prompt">()}, kUnlockedMission{image::text<0x7d1448, "Missions/UnlockedMission%i">()}, kMissionIsLocked{image::text<0x7d14b4, "Missions/Mission%d/Locked">()}, kMissionTechnology{image::text<0x7d1230, "Missions/Mission%i/Sentinel_Tech_Collected">()}, kMissionDossiers{image::text<0x7d1204, "Missions/Mission%i/WeaponX_Files_Collected">()},
    kMissionMutations{image::text<0x7d11e4, "Missions/Mission%i/Mutations">()}, kMissionTime{image::text<0x7d14d0, "Missions/Mission%i/Time">()}, kMutationsAvailable{image::text<0x7d177c, "Missions/Mission%i/Mutations_Available%i">()}, kChosenLevel{image::text<0x7d17a8, "Missions/Temp_Mission">()};
inline constexpr OriginalText kCostume{image::text<0x7d11b8, "Character_Customization/%s/Selected_Costume">()}, kUpgrade{image::text<0x7d1180, "Character_Customization/%s/Mutations/Mutation%i/Level">()}, kCostumeIsLocked{image::text<0x7d1148, "Character_Customization/%s/Costumes/Costume%i/Locked">()}, kBonusIsLocked{image::text<0x7d1128, "Bonus_Features/Item%i/Locked">()};
// The names of the ten sounds that the front end's scripts play.
inline const image::Start<std::array<addr, 10>> kSoundNames{0x830d5c, {image::text<0x7d0b08, "Sound/PlaySound">(), image::text<0x7d0af4, "Sound/PlaySound1">(),
    image::text<0x7d0ae0, "Sound/PlaySound2">(), image::text<0x7d0acc, "Sound/PlaySound3">(), image::text<0x7d0ab8, "Sound/PlaySound4">(), image::text<0x7d0aa4, "Sound/PlaySound5">(),
    image::text<0x7d0a90, "Sound/PlaySound6">(), image::text<0x7d0a7c, "Sound/PlaySound7">(), image::text<0x7d0a68, "Sound/PlaySound8">(), image::text<0x7d0a54, "Sound/PlaySound9">()}};
inline const Ptr<const char>* sounds() { return guest::ptr<const Ptr<const char>>(kSoundNames.at); }
} // namespace names
inline constexpr OriginalText kHeroNames[] = {{image::text<0x7ab260, "Wolverine">()}, {image::text<0x8007bc, "Iceman">()}, {image::text<0x7ab250, "Nightcrawler">()}}; // as in the names of values
inline constexpr OriginalText kNoName{image::text<0x7d15c4, "X">()}, kAttractFilm{image::text<0x7ae924, "attract">()}, kIntroFilm{image::text<0x7aeed4, "intro">()}, kBlankCamera{image::text<0x7d0d90, "Blank_Camera">()}, kLastProfile{image::text<0x7d15b8, "LastProfile">()};

// ---- saved games
inline SavedGames& saved_games() { return guest::ref<SavedGames>(0x8dd258); }
inline Profile& profile_without_save() { return guest::ref<Profile>(0x8dd050); }
inline Progress& progress() { return guest::ref<Progress>(0x8dda88); }
inline Progress& checkpoint() { return guest::ref<Progress>(0x8dda80); }
inline StartValues& start_values() { return guest::ref<StartValues>(0x8dd034); }
inline uint8_t& shows_bonus_prompt() { return guest::ref<uint8_t>(0x8dda90); }
inline uint32_t& saving_failed() { return guest::ref<uint32_t>(0x8dda94); }
inline const image::Start<uint32_t> kForgetsProfiles{0x830f70, 1};
inline uint32_t& forgets_profiles() { return *kForgetsProfiles; }          // when the card is looked for
inline constexpr OriginalText kCompany{image::text<0x7fe254, "Activision">()}, kGameKey{image::text<0x7fe238, "X-Men The Official Game">()};
// pointers to functions of Windows
inline const image::Import kOpenKey{0x7aa014, "advapi32", "RegOpenKeyExA"};
inline const image::Import kDeleteKey{0x7aa320, "shlwapi", "SHDeleteKeyA"};
inline const image::Import kCloseKey{0x7aa000, "advapi32", "RegCloseKey"};
template <class R, class... A> R call_windows(addr import, A... args) { return port::Original<R(A...)>::call(guest::ref<addr>(import), port::Convention::Stdcall, args...); }

// ---- memory card of the console. The library below it writes files.
inline Card& card() { return guest::ref<Card>(0x8dc8c8); }
inline char* card_text() { return guest::ptr<char>(0x8dcc18); }
inline constexpr OriginalText kIconFile{image::text<0x7d0414, "assets\\SaveIcon.XPR">()}, kCardMemory{image::text<0x7d0428, "Memcard_Initialize">()}, kSaveName{image::text<0x7fb770, "Save">()}, kProgressText{image::text<0x7fb6e4, "XBOX_GAME_PROGRESS">()}, kGameName{image::text<0x7d0340, "$XMEN_GAMENAME">()}, kNewLine{image::text<0x7d0350, "\\n">()}, kYesOrNo{image::text<0x7d03a0, "$MEMCARD_YES_OPTION\\n$MEMCARD_NO_OPTION">()}, kContinue{image::text<0x7fb5a8, "$MEMCARD_CONTINUE_OPTION">()},
    kAskSaving{image::text<0x7d03c8, "$MEMCARD_START_SAVING_REQ">()}, kAskCancelling{image::text<0x7d03e4, "$MEMCARD_SAVING_CANCEL">()}, kAskDeleting{image::text<0x7d0384, "$MEMCARD_START_DELETING_REQ">()}, kAskLoading{image::text<0x7d0354, "$MEMCARD_START_LOADING_REQ">()}, kCardRemoved{image::text<0x7d0370, "$MEMCARD_REMOVED">()}, kEuropeFile{image::text<0x7d0408, "europe.fil">()}, kFrenchFile{image::text<0x7d03fc, "french.fil">()};
// "ZSaveApi_RegisterFileType": what the library asks this program, by save_library::Slot
inline constexpr save_library::Functions kCardFunctions{{0, 0, 0x60d730, 0x60d740, 0x60d750, 0x60d780, 0x60d790, 0x60d7a0, 0x594ff0, 0x60de40, 0x60d5d0, 0x60d5e0, 0x60d5f0, 0x564780, 0x60d7f0, 0, 0x60d920, 0x60d960,
    0x60d990, 0x564780, 0x60da10, 0x564780}};
// for watch_card and the card
inline constexpr addr kCardPutIn = 0x614d10, kCardTakenOut = 0x614d50, kSaved = 0x615240, kLoaded = 0x6157d0, kFound = 0x615960, kDeleted = 0x6159c0;

// ---- options
inline uint32_t* pad_flags(uint32_t pad) { return &guest::ref<uint32_t>(0x8bdad4 + pad * 0xcc); } // 0x20: it may vibrate
inline uint8_t& inverts_x() { return guest::ref<uint8_t>(0x8d6344); }
inline uint8_t& inverts_y() { return guest::ref<uint8_t>(0x8d6350); }
inline input::PlayerPad* menu_pad() { return guest::ref<Ptr<input::PlayerPad>>(0x8bda10).get(); }
inline constexpr auto set_audition = plain<void(uint32_t is_on)>(0x5ff5f0); // changed volumes are heard at once
inline constexpr auto set_music_volume = plain<void(float, uint32_t is_audition)>(0x5ff600), set_effects_volume = plain<void(float, uint32_t is_audition)>(0x5ff680),
    set_speech_volume = plain<void(float, uint32_t is_audition)>(0x5ff630);
inline constexpr auto set_surround = plain<void(uint32_t)>(0x47b220);
inline const image::Start<std::array<uint32_t, 3>> kNoScreenModes{0x838580, {0, 0, 16}};  // empty; it grows by 16
inline ScreenModes& screen_modes() { return guest::ref<ScreenModes>(kNoScreenModes.at); }
inline WindowState& window_state() { return guest::ref<WindowState>(0x8e02ac); }
inline int32_t& window_width() { return guest::ref<int32_t>(0x838578); }
inline int32_t& window_height() { return guest::ref<int32_t>(0x83857c); }
inline uint8_t& device_is_outdated() { return guest::ref<uint8_t>(0x8e0304); }
inline uint8_t& views_are_outdated() { return guest::ref<uint8_t>(0x8e0305); }
inline Sampling* samplings() { return guest::ptr<Sampling>(0x8dfee0); } // 3
inline const image::Start<int32_t> kMouseSensitivityAtStart{0x83859c, 5};
inline int32_t& mouse_sensitivity() { return *kMouseSensitivityAtStart; }
inline uint32_t& game_ends() { return guest::ref<uint32_t>(0x85cd94); }
inline uint32_t& sounds_end() { return guest::ref<uint32_t>(0x49cf32c); }
inline ScreenMode* no_screen_mode() {
    enum : uint32_t { IsMade = 1 };
    uint32_t& state = guest::ref<uint32_t>(0x8ddb18);
    if (!(state & IsMade)) {
        state |= IsMade;
        zge::at_exit(0x7a4700);
    }
    return guest::ptr<ScreenMode>(0x8ddaf8);
}
inline constexpr auto allocate = plain<void*(uint32_t bytes, uint32_t line, const char* file)>(0x405ba0);
inline constexpr auto release = plain<void(void*)>(0x405ca0);

// ---- pads, keys and the mouse
// pointers to functions of Windows
inline const image::Import kReadKeyboard{0x7aa32c, "user32", "GetKeyboardState"};
inline const image::Import kLetterOfKey{0x7aa328, "user32", "ToUnicode"};
inline const image::Start<std::array<int32_t, 4>> kLostDevices{0x830f48, {-1, -1, -1, -1}};   // one for each pad
inline int32_t* lost_devices() { return guest::ptr<int32_t>(kLostDevices.at); }
inline uint8_t& any_device_is_lost() { return guest::ref<uint8_t>(0x8ddaf4); }
inline constexpr auto use_pad = plain<void(uint32_t player, world::PadInput*)>(0x4cdae0);
inline uint32_t& key_page_is_open() { return guest::ref<uint32_t>(0x8e0308); }
inline keys::KeyMenu& key_menu() { return guest::ref<keys::KeyMenu>(0x8dfe2c); }
inline uint8_t& pad_has_focus() { return guest::ref<uint8_t>(0x8e030c); }
inline uint8_t& focus_is_new() { return guest::ref<uint8_t>(0x8e030d); }
inline bool pointer_is_hidden() { return guest::ref<uint32_t>(0x8e0340) != 0; }
inline uint32_t& pointer_kind() { return guest::ref<uint32_t>(0x8e02e0); }
inline keys::Pointer* pointer() { return guest::ref<Ptr<keys::Pointer>>(0x8dfefc).get(); }
inline const addr* pointer_pictures() { return guest::ptr<const addr>(0x8e01d4); }

// ---- the class of the front end, its base included
inline constexpr addr kFrontEndTable = 0x7d0d7c, kHardwareTable = 0x7d0d64, kSettingsMenuTable = 0x7d0b1c, kSavesTable = 0x7d0b34, kUnusedListenerTable = 0x7d0b4c, kUnusedListenerTable2 = 0x7d0b64,
    kListenerTable = 0x7b5c08, kScriptTable = 0x7d0d14, kScriptListenerTable = 0x7d0d04;
inline constexpr OriginalText kNew{image::text<0x7f7d68, "new">()}, kMainPackage{image::text<0x7b5bf0, "Master.pkg">()}, kEnglishPackage{image::text<0x7b5bfc, "US.pkg">()}, kFrenchPackage{image::text<0x7d0ba8, "French.pkg">()}, kItalianPackage{image::text<0x7d0b9c, "Italian.pkg">()}, kGermanPackage{image::text<0x7d0b90, "German.pkg">()}, kSpanishPackage{image::text<0x7d0b84, "Spanish.pkg">()},
    kDutchPackage{image::text<0x7d0b78, "Dutch.pkg">()}, kFrontEndLibrary{image::text<0x7ab1f4, "FES">()};
inline constexpr auto construct_front_end_base = method<void(FrontEnd*)>(0x4e3360), destruct_front_end_base = method<void(FrontEnd*)>(0x4e2d90);
inline constexpr auto open_packages = method<uint32_t(FrontEnd*, const char* main, const char* of_language)>(0x4e2fc0);
inline constexpr auto close_packages = method<void(FrontEnd*)>(0x4e31c0), load_scenes = method<void(FrontEnd*)>(0x4e30a0), prepare_camera = method<void(FrontEnd*)>(0x4e3480);
inline constexpr auto update_front_end_base = method<uint32_t(FrontEnd*, float seconds)>(0x4e33d0);
inline constexpr auto set_later = method<void(FrontEnd*, const char* name, int32_t value)>(0x4e2e70);
inline constexpr auto set_level = plain<void(FrontEnd*)>(0x4cde10);
inline constexpr auto the_level = plain<FrontEnd*()>(0x4cde30);
using world::original::levels;
inline zge::ClassPool& scripts() { return guest::ref<zge::ClassPool>(0x8ddad0); }
inline constexpr auto new_scene = plain<void*(uint32_t)>(0x5e5440);
inline uint32_t language() { return guest::ref<uint32_t>(0x8bdd5c); }
inline constexpr auto game_version = plain<const char*()>(0x4d35d0);
inline addr loading_screen() { return 0x8c15e8; }
inline constexpr auto show_loading = method<void(addr, uint32_t, uint32_t)>(0x4d77e0);
inline constexpr auto end_loading = method<uint32_t(addr)>(0x4d73c0);
inline uint8_t& front_end_runs() { return guest::ref<uint8_t>(0x8dfe0c); }
inline void* missions() { return guest::ptr(0x8c3bcc); }
inline uint32_t& next_level() { return guest::ref<uint32_t>(0x8bd9fc); }
inline uint32_t& next_hero() { return guest::ref<uint32_t>(0x8bda00); }
inline const Ptr<const char>* level_name_table() { return guest::ptr<const Ptr<const char>>(guest::to_guest(world::original::level_name_table())); }
inline constexpr auto enter_state = plain<void(uint32_t)>(0x4cea00);
inline constexpr auto show_film_or_enter = plain<void(const char* film, uint32_t state, uint32_t, uint32_t, uint32_t, uint32_t)>(0x4d85e0);
inline constexpr auto play_film_by_itself = plain<bool(const char* film)>(0x4d8cc0);
inline constexpr auto film_runs = plain<uint32_t()>(0x4d8690);
inline constexpr auto update_film = plain<uint32_t(float seconds)>(0x4d8d90);
inline constexpr auto end_film = plain<void()>(0x4d8f90);
inline uint32_t& film_is_over() { return guest::ref<uint32_t>(0x8c3a34); }

// ---- sounds
struct Music { uint8_t unknown_00[0x10]; float volumes[3]; uint32_t unknown_1c; float first_limit; uint32_t cleared_first; float second_limit; uint32_t cleared_last; }; // limits: the largest number for the menus, meaning not known
inline constexpr uint32_t kMenuMusic = 0x9156fdc;
inline constexpr auto take_music = plain<addr(uint32_t name)>(0x6024b0);
inline constexpr auto play_music = method<void(addr)>(0x5eafa0);
inline constexpr auto set_music = method<void(addr, const world::SoundSlot*)>(0x60ac20);
inline constexpr auto make_sound = method<void(world::SoundSlot*, uint32_t)>(0x60a150);
inline constexpr auto name_sound = method<void(world::SoundSlot*, uint32_t name, uint32_t, uint32_t)>(0x60abf0);
inline constexpr auto name_sound_by_text = method<void(world::SoundSlot*, const char*, uint32_t, uint32_t)>(0x60ae80);
inline constexpr auto destroy_sound = method<void(world::SoundSlot*)>(0x60ae30);
inline constexpr auto is_same_sound = method<bool(world::SoundSlot*, const world::SoundSlot*)>(0x60a640);
inline constexpr auto make_slot = method<void(world::SoundSlot*)>(0x60a1c0), destroy_slot = method<void(world::SoundSlot*)>(0x60a6e0), release_slot = method<void(world::SoundSlot*)>(0x60a1e0),
    stop_slot = method<void(world::SoundSlot*)>(0x60a3c0);
inline constexpr auto play_in_slot = method<uint32_t(world::SoundSlot*, const world::SoundSlot*, const void* where, uint32_t, uint32_t, uint32_t, uint32_t, int32_t)>(0x60a6f0);

// ---- drawing
inline constexpr addr kContextTable = 0x7d08a4, kContextLoaderTable = 0x7d0898, kNoLoaderTable = 0x7d04a0, kNoContextTable = 0x7d0498, kTexturesTable = 0x7d066c;
enum ContextFunction : uint32_t { BeginPicture = 0, DestroyContext = 1 };
namespace names { inline constexpr OriginalText kTextureBytes{image::text<0x7d0868, "Application/Hardware/LastFrameTextureUsage">()}; }
inline TextureNodes& texture_nodes() { return guest::ref<TextureNodes>(0x8dd020); }
inline int32_t& loaded_textures() { return guest::ref<int32_t>(0x8dd018); }
inline int32_t& freed_textures() { return guest::ref<int32_t>(0x8dd01c); }
inline uint32_t screen_pixels_across() { return guest::ref<uint32_t>(0x85cd9c); }
inline uint32_t screen_pixels_down() { return guest::ref<uint32_t>(0x85cda0); }

// ---- behaviors
inline constexpr addr kNoBehaviorTable = 0x7d0198;
inline constexpr Kind kCanvas{0x7d01e4, 0x7d01f0, {0x7d01a0}, 0xf, 0x1c}, kFullFilm{0x7d0240, 0x7d024c, {0x7d01fc}, 0xf, 0x1c}, kImage{0x7d0298, 0x7d02a4, {0x7d0258}, 0xf, 0x1c},
    kModel{0x7d047c, 0x7d0488, {0x7d043c}, 0xf, 0x1c}, kText{0x7d0ef8, 0x7d0674, {0x7d04a8}, 0x11, 0x1f}, kTransform{0x7d0f40, 0x7d04e8, {0x7d04f8}, 0xf, 0x1c},
    kWindowFilm{0x7d0f4c, 0x7d053c, {0x7d0548}, 0xf, 0x1c}, kScene{0x7d090c, 0x7d0588, {0x7d0594}, 0xf, 0x1c}, kMesh{0x7d0f58, 0x7d05d4, {0x7d05e0}, 0x10, 0x1d},
    kNothing{0x7d0660, 0x7d061c, {0x7d0628}, 0x342, 0x34f};
struct BehaviorName { OriginalText guid; addr factory_table; };
inline constexpr BehaviorName kBehaviors[] = {{{image::text<0x7d0840, "{834F4F07-0075-4a2d-9CB1-2D6656FC4A95}">()}, 0x7d0674}, {{image::text<0x7d0818, "{FE077161-AF6F-4311-9C6D-8F24566B3AF7}">()}, 0x7d02a4}, {{image::text<0x7d07f0, "{84262F31-29B2-400e-9782-A81A7FC086CF}">()}, 0x7d04e8}, {{image::text<0x7d07c8, "{382BB268-D954-4447-B5C0-E59248D3BE17}">()}, 0x7d05d4}, {{image::text<0x7d07a0, "{6e86a37c-ab4d-4e4c-a3dc-b528ec5150f1}">()}, 0x7d061c}, {{image::text<0x7d0778, "{85951a14-5951-4ebf-9dea-a4013a75bba3}">()}, 0x7d061c},
    {{image::text<0x7d0750, "{69FEE3DF-5376-4341-B98D-A41B218543B5}">()}, 0x7d061c}, {{image::text<0x7d0728, "{96B10E2B-794A-4432-A19A-FD348E2986D9}">()}, 0x7d061c}, {{image::text<0x7d0700, "{39CFD795-E667-484c-A771-CD7D65A65CEB}">()}, 0x7d01f0}, {{image::text<0x7d06d8, "{AD4C5A7B-3DB9-4acb-8FFF-031C3C486D15}">()}, 0x7d061c}, {{image::text<0x7d06b0, "{5CA739AC-7A59-475b-8CAE-305D45FF68BD}">()}, 0x7d061c}, {{image::text<0x7d0688, "{CF614FEE-0E1A-4a4a-B420-36338CBAC23D}">()}, 0x7d061c}};
inline constexpr OriginalText kContextSource{0x7d0628}, kTextSource{0x7d0f00};
inline constexpr uint32_t kFirstFactoryLine = 0x357;
inline constexpr Place kOwnTextAtEnd{kTextSource, 0xb1}, kOwnTextForNumber{kTextSource, 0x140}, kOwnTextForText{kTextSource, 0x161}, kOwnText{kTextSource, 0x174};

// ---- the host of the library
inline constexpr addr kHostTable = 0x7d0a08, kNoHostTable = 0x7d0950, kPackageFactoryTable = 0x7d0998, kNoPackageFactoryTable = 0x7d0944, kLogTable = 0x7d0968, kNoLogTable = 0x7d0958, kAllocatorTable = 0x7d08c4,
    kScriptAllocatorTable = 0x7d09bc, kSystemAllocatorTable = 0x7d0930, kNoAllocatorTable = 0x7d08b0, kStorageTable = 0x7d182c, kNoStorageTable = 0x7d1804;
inline constexpr OriginalText kAllocatorTakes{image::text<0x7d08d8, "scAllocator::Allocate">()}, kAllocatorResizes{image::text<0x7d08f0, "scAllocator::Reallocate">()}, kPoolMemory{image::text<0x7d0914, "scLuaAllocator::Create">()}, kNodeMemory{image::text<0x7d09dc, "SidecarSDK::DefaultAllocator::Create">()}, kHostSource{0x7d0a10}, kScheme{image::text<0x7d09b0, "fzge">()}, kPackagePath{image::text<0x7d09d0, "fzge://%s">()},
    kPackageFolder{image::text<0x7d09a0, "assets/Sidecar/">()};
inline constexpr auto allocate_aligned = plain<void*(uint32_t alignment, uint32_t bytes, uint32_t zone, const char* name)>(0x405c20);
inline constexpr auto resize = plain<void*(void*, uint32_t bytes, uint32_t zone, const char* name)>(0x405c60);
inline int32_t& pictures_of_allocator() { return guest::ref<int32_t>(0x8dd030); }
inline constexpr addr kDrawHost = 0x611300, kDoNothing = 0x594ff0;
// pointers to functions of Windows
inline const image::Import kTakeWindowsMemory{0x7aa134, "kernel32", "GlobalAlloc"};
inline const image::Import kReleaseWindowsMemory{0x7aa138, "kernel32", "GlobalFree"};
enum StorageFunction : uint32_t { StorageRemoveUser = 8 };
inline int32_t& open_storages() { return guest::ref<int32_t>(0x8ddb1c); }
inline constexpr Place kNewStorage{0x7d17c0, 0xd}, kStorageAtEnd{0x7d1850, 0x72};
inline constexpr auto joined_path = plain<const char*(const char* folder, const char* name)>(0x406e00);
} // namespace xmn::menus::sidecar::original
