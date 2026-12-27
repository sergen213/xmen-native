#pragma once
// Functions, variables and texts of the original program that the front end still uses. Its library ("Sidecar") is original code.
#include "menus/front_end.h"
#include "menus/original.h"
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
struct Service { addr get, make, set; };                    // set takes what make returns
inline constexpr Service kMemoryService{0x72ed80, 0x72eda0, 0x72ed90}, kViewService{0x72efc0, 0x72efe0, 0x72efd0}, kPackageService{0x730c30, 0x7315a0, 0x730c40}, kLogService{0x730760, 0x730a40, 0x730770},
    kInputService{0x731da0, 0x732130, 0x731db0};
enum ViewFunction : uint32_t { UpdateViews = 2, Show = 3, RegisterFactory = 5, AddLoader = 6, RemoveLoader = 7 };
enum PackageFunction : uint32_t { LoadPackage = 0, ForgetPackages = 2, EndPackages = 3, FinishPackages = 5, AddScheme = 7, SetHost = 8, SetAllocator = 9 };
enum LogFunction : uint32_t { AddLog = 3, RemoveLog = 4 };
enum InputFunction : uint32_t { StartInput = 0, InputOfPlayer = 2 };
inline void* service(const Service& s) {
    if (!plain<addr()>(s.get)()) plain<void(addr)>(s.set)(plain<addr()>(s.make)());
    return guest::ptr(plain<addr()>(s.get)());
}
// ---- texts
inline constexpr OriginalText kListSource{0x7d02b0}, kKerningSource{0x7d0310};
inline constexpr addr kDistancesTable = 0x7d030c, kPairsTable = 0x7d0304, kFontsTable = 0x7d02fc, kDestroyFonts = 0x60d440;
inline Ptr<AllFonts>& fonts() { return guest::ref<Ptr<AllFonts>>(0x8dc8c0); }
inline auto at_exit() { return zge::Callback<void(AllFonts*, addr destroy)>{guest::ref<addr>(0x800c98)}; }

// ---- names of values in the tree
namespace names {
inline constexpr OriginalText kDebug{0x7d0cac}, kLevels{0x7d0c9c}, kLevel{0x7d0c80}, kLevelName{0x7d0c60}, kStages{0x7d0c40}, kStage{0x7d0c18}, kStageName{0x7d0be8}, kStageDescription{0x7d0bb4},
    kDebugOn{0x7d0cb4}, kStageToLaunch{0x7d0cc4}, kMissionToLaunch{0x7d0ea0};
inline constexpr OriginalText kScript{0x7d0dcc}, kScriptIsDone{0x7d0cdc}, kScriptTells{0x7d0e28}, kSkipScript{0x7d0e04}, kGameVersion{0x7d0e88}, kPressStart{0x7d0e68}, kLaunchMission{0x7d0e4c},
    kKillSound{0x7d0dbc}, kActiveScreen{0x7d0da0}, kSwitchScreen{0x7b5c74}, kPreUi{0x7b5bdc}, kLanguage{0x7b5cb0}, kDialogResponse{0x7b5bb8}, kQuitGame{0x7d1670}, kStopVibration{0x7d16e4},
    kCorruptProfile{0x7d15c8}, kAllowCheats{0x7d1018}, kActivePopup{0x7d0fac}, kKeyPressed{0x7d0f8c}, kControllerFocus{0x7d1618}, kControllerPort{0x7d0ff0}, kControllerIsThere{0x7d0fc4};
inline constexpr OriginalText kLeftButton{0x7d1658}, kMouseX{0x7d164c}, kMouseY{0x7d1640}, kMouseIsOver{0x7d1608};
inline constexpr OriginalText kCurrentProfile{0x7d0dec}, kNewProfile{0x7d10f4}, kUpdateProfile{0x7d107c}, kSaving{0x7d10e0}, kLoading{0x7d10c8}, kDeleting{0x7d10b0}, kLoadingProfiles{0x7d1108},
    kCheckCard{0x7d1094};
inline constexpr OriginalText kProfileName{0x7d1428}, kProfileIsValid{0x7d140c}, kProfileMission{0x7d13ec}, kChosenMission{0x7d0eb8}, kProfileDangerRoom{0x7d13d0}, kProfilePoints{0x7d125c};
inline constexpr OriginalText kSpeechVolume{0x7d13b4}, kMusicVolume{0x7d1398}, kEffectsVolume{0x7d137c}, kSoundMode{0x7d1360}, kQuietMusicVolume{0x7d1754}, kQuietEffectsVolume{0x7d1730},
    kQuietSpeechVolume{0x7d1708};
inline constexpr OriginalText kBrightness{0x7d1344}, kDarkest{0x7d16a8}, kBrightest{0x7d1688}, kGameSubtitles{0x7d1324}, kFilmSubtitles{0x7d1304}, kWideScreen{0x7d12e8};
inline constexpr OriginalText kDefaultDifficulty{0x7d14e8}, kDifficulty{0x7d16c8}, kVibration{0x7d12cc}, kInvertX{0x7d12b0}, kInvertY{0x7d1294}, kInvertPitch{0x7d1274}, kMouseSensitivity{0x7d1578};
inline constexpr OriginalText kResolutions{0x7d1550}, kResolutionOfList{0x7d1528}, kResolution{0x7d150c}, kSampling{0x7d1464}, kSamplingOfList{0x7d1484}, kShadows{0x7d159c};
inline constexpr OriginalText kMutationsAtStart{0x7d1058}, kShowBonus{0x7d103c}, kUnlockedMission{0x7d1448}, kMissionIsLocked{0x7d14b4}, kMissionTechnology{0x7d1230}, kMissionDossiers{0x7d1204},
    kMissionMutations{0x7d11e4}, kMissionTime{0x7d14d0}, kMutationsAvailable{0x7d177c}, kChosenLevel{0x7d17a8};
inline constexpr OriginalText kCostume{0x7d11b8}, kUpgrade{0x7d1180}, kCostumeIsLocked{0x7d1148}, kBonusIsLocked{0x7d1128};
inline const Ptr<const char>* sounds() { return guest::ptr<const Ptr<const char>>(0x830d5c); } // 10
} // namespace names
inline constexpr OriginalText kHeroNames[] = {{0x7ab260}, {0x8007bc}, {0x7ab250}}; // as in the names of values
inline constexpr OriginalText kNoName{0x7d15c4}, kAttractFilm{0x7ae924}, kIntroFilm{0x7aeed4}, kBlankCamera{0x7d0d90}, kLastProfile{0x7d15b8};

// ---- saved games
inline SavedGames& saved_games() { return guest::ref<SavedGames>(0x8dd258); }
inline Profile& profile_without_save() { return guest::ref<Profile>(0x8dd050); }
inline Progress& progress() { return guest::ref<Progress>(0x8dda88); }
inline Progress& checkpoint() { return guest::ref<Progress>(0x8dda80); }
inline StartValues& start_values() { return guest::ref<StartValues>(0x8dd034); }
inline uint8_t& shows_bonus_prompt() { return guest::ref<uint8_t>(0x8dda90); }
inline uint32_t& saving_failed() { return guest::ref<uint32_t>(0x8dda94); }
inline uint32_t& forgets_profiles() { return guest::ref<uint32_t>(0x830f70); } // when the card is looked for
inline constexpr auto store_number = method<void(addr settings, const char* name, uint32_t)>(0x62d580); // in the registry
inline addr registry_settings() { return guest::ref<addr>(0x8e0b28); }
inline constexpr auto read_keys = plain<void()>(0x61f5e0), store_settings = plain<void()>(0x61f8a0), store_keys = plain<void()>(0x61f000);
inline constexpr OriginalText kCompany{0x7fe254}, kGameKey{0x7fe238};
inline constexpr addr kOpenKey = 0x7aa014, kDeleteKey = 0x7aa320, kCloseKey = 0x7aa000; // pointers to functions of Windows
template <class R, class... A> R call_windows(addr import, A... args) { return port::Original<R(A...)>::call(guest::ref<addr>(import), port::Convention::Stdcall, args...); }

// ---- memory card of the console. The library below it writes files.
inline Card& card() { return guest::ref<Card>(0x8dc8c8); }
inline char* card_text() { return guest::ptr<char>(0x8dcc18); }
inline constexpr OriginalText kIconFile{0x7d0414}, kCardMemory{0x7d0428}, kSaveName{0x7fb770}, kProgressText{0x7fb6e4}, kGameName{0x7d0340}, kNewLine{0x7d0350}, kYesOrNo{0x7d03a0}, kContinue{0x7fb5a8},
    kAskSaving{0x7d03c8}, kAskCancelling{0x7d03e4}, kAskDeleting{0x7d0384}, kAskLoading{0x7d0354}, kCardRemoved{0x7d0370}, kEuropeFile{0x7d0408}, kFrenchFile{0x7d03fc};
struct CardFunctions { addr at[22]; };                      // "ZSaveApi_RegisterFileType": what the library asks this program
inline constexpr CardFunctions kCardFunctions{{0, 0, 0x60d730, 0x60d740, 0x60d750, 0x60d780, 0x60d790, 0x60d7a0, 0x594ff0, 0x60de40, 0x60d5d0, 0x60d5e0, 0x60d5f0, 0x564780, 0x60d7f0, 0, 0x60d920, 0x60d960,
    0x60d990, 0x564780, 0x60da10, 0x564780}};
inline constexpr auto register_card = plain<uint32_t(const CardFunctions*)>(0x47e860);
inline constexpr auto start_card_library = plain<void()>(0x47eaf0), stop_card_library = plain<void()>(0x47e900), destroy_card_library = plain<void()>(0x47ec00);
inline constexpr auto card_library_runs = plain<uint32_t()>(0x47ebf0);
inline constexpr auto choose_card_file = plain<void(int32_t)>(0x47ea90);
inline constexpr auto choose_no_card_file = plain<void()>(0x47eac0);
struct CardMessages { uint32_t room, next; struct { uint32_t kind; int32_t value; uint32_t unknown_8[2]; } all[20]; }; // for the library
inline CardMessages& card_messages() { return *guest::ref<Ptr<CardMessages>>(0x4bdf15c); }
inline constexpr auto find_card = plain<void(uint32_t card, uint32_t)>(0x47ee30), write_card = plain<void(uint32_t card, uint32_t)>(0x47ee80), format_card = plain<void(uint32_t card, uint32_t)>(0x47efa0);
inline constexpr auto delete_card_file = plain<void(uint32_t card, uint32_t, uint32_t is_last)>(0x47eed0), read_card = plain<void(uint32_t card, uint32_t, uint32_t)>(0x47ef40);
inline constexpr auto watch_card = plain<void(Saves*, addr put_in, addr taken_out)>(0x47f1e0);
inline constexpr auto set_card_is_busy = plain<void(uint32_t)>(0x47fc10);
// for watch_card and the card
inline constexpr addr kCardPutIn = 0x614d10, kCardTakenOut = 0x614d50, kSaved = 0x615240, kLoaded = 0x6157d0, kFound = 0x615960, kDeleted = 0x6159c0;

// ---- options
inline uint32_t* pad_flags(uint32_t pad) { return &guest::ref<uint32_t>(0x8bdad4 + pad * 0xcc); } // 0x20: it may vibrate
inline uint8_t& inverts_x() { return guest::ref<uint8_t>(0x8d6344); }
inline uint8_t& inverts_y() { return guest::ref<uint8_t>(0x8d6350); }
inline constexpr auto vibrate = plain<void(uint32_t pad, uint32_t, uint32_t strength, uint32_t milliseconds, uint32_t)>(0x41f960);
inline uint32_t menu_pad_number() { return guest::ref<uint32_t>(0x8bda10); }
inline constexpr auto set_audition = plain<void(uint32_t is_on)>(0x5ff5f0); // changed volumes are heard at once
inline constexpr auto set_music_volume = plain<void(float, uint32_t is_audition)>(0x5ff600), set_effects_volume = plain<void(float, uint32_t is_audition)>(0x5ff680),
    set_speech_volume = plain<void(float, uint32_t is_audition)>(0x5ff630);
inline constexpr auto set_surround = plain<void(uint32_t)>(0x47b220);
inline ScreenModes& screen_modes() { return guest::ref<ScreenModes>(0x838580); }
inline WindowState& window_state() { return guest::ref<WindowState>(0x8e02ac); }
inline int32_t& window_width() { return guest::ref<int32_t>(0x838578); }
inline int32_t& window_height() { return guest::ref<int32_t>(0x83857c); }
inline uint8_t& device_is_outdated() { return guest::ref<uint8_t>(0x8e0304); }
inline uint8_t& views_are_outdated() { return guest::ref<uint8_t>(0x8e0305); }
inline Sampling* samplings() { return guest::ptr<Sampling>(0x8dfee0); } // 3
inline int32_t& mouse_sensitivity() { return guest::ref<int32_t>(0x83859c); }
inline uint32_t& game_ends() { return guest::ref<uint32_t>(0x85cd94); }
inline uint32_t& sounds_end() { return guest::ref<uint32_t>(0x49cf32c); }
inline ScreenMode* no_screen_mode() {
    enum : uint32_t { IsMade = 1 };
    uint32_t& state = guest::ref<uint32_t>(0x8ddb18);
    if (!(state & IsMade)) {
        state |= IsMade;
        zge::original::c_atexit(0x7a4700);
    }
    return guest::ptr<ScreenMode>(0x8ddaf8);
}
inline constexpr auto allocate = plain<void*(uint32_t bytes, uint32_t line, const char* file)>(0x405ba0);
inline constexpr auto release = plain<void(void*)>(0x405ca0);

// ---- pads, keys and the mouse
struct Input { static constexpr uint32_t kDevices = 10; };
inline Input* input() { return guest::ref<Ptr<Input>>(0x8e0470).get(); }
inline constexpr auto device_count = method<uint32_t(Input*)>(0x62a7d0);
inline constexpr auto device = method<addr(Input*, uint32_t)>(0x62a430); // IDirectInputDevice8
inline constexpr auto key_is_down = method<uint32_t(Input*, uint32_t key)>(0x62a570), key_was_down = method<uint32_t(Input*, uint32_t key)>(0x62a590);
inline constexpr addr kReadKeyboard = 0x7aa32c, kLetterOfKey = 0x7aa328; // pointers to functions of Windows
inline int32_t* lost_devices() { return guest::ptr<int32_t>(0x830f48); }
inline uint8_t& any_device_is_lost() { return guest::ref<uint8_t>(0x8ddaf4); }
inline constexpr auto pressed_buttons = plain<uint32_t()>(0x4d31c0);
inline constexpr auto number_of_pad = plain<int32_t(const world::PadInput*)>(0x41f900);
inline constexpr auto pad_of_menus = plain<world::PadInput*(uint32_t)>(0x41f8d0);
inline constexpr auto use_pad = plain<void(uint32_t player, world::PadInput*)>(0x4cdae0);
inline uint32_t& key_page_is_open() { return guest::ref<uint32_t>(0x8e0308); }
inline addr key_page() { return guest::ref<addr>(0x8dfe30); }
inline constexpr auto close_key_page = method<void(addr, uint32_t)>(0x626120);
inline addr pressed_part_of_key_page() { return guest::ref<addr>(0x8dfe38); }
inline constexpr auto takes_click = method<uint32_t(addr part)>(0x627e70);
inline uint8_t& pad_has_focus() { return guest::ref<uint8_t>(0x8e030c); }
inline uint8_t& focus_is_new() { return guest::ref<uint8_t>(0x8e030d); }
inline bool pointer_is_hidden() { return guest::ref<uint32_t>(0x8e0340) != 0; }
inline uint32_t& pointer_kind() { return guest::ref<uint32_t>(0x8e02e0); }
inline addr pointer() { return guest::ref<addr>(0x8dfefc); }
inline const addr* pointer_pictures() { return guest::ptr<const addr>(0x8e01d4); }
inline constexpr auto set_pointer_picture = method<void(addr pointer, addr picture)>(0x624870);

// ---- the class of the front end, its base included
inline constexpr addr kFrontEndTable = 0x7d0d7c, kHardwareTable = 0x7d0d64, kSettingsMenuTable = 0x7d0b1c, kSavesTable = 0x7d0b34, kUnusedListenerTable = 0x7d0b4c, kUnusedListenerTable2 = 0x7d0b64,
    kListenerTable = 0x7b5c08, kScriptTable = 0x7d0d14, kScriptListenerTable = 0x7d0d04;
inline constexpr OriginalText kNew{0x7f7d68}, kMainPackage{0x7b5bf0}, kEnglishPackage{0x7b5bfc}, kFrenchPackage{0x7d0ba8}, kItalianPackage{0x7d0b9c}, kGermanPackage{0x7d0b90}, kSpanishPackage{0x7d0b84},
    kDutchPackage{0x7d0b78}, kFrontEndLibrary{0x7ab1f4};
inline constexpr auto construct_front_end_base = method<void(FrontEnd*)>(0x4e3360), destruct_front_end_base = method<void(FrontEnd*)>(0x4e2d90);
inline constexpr auto open_packages = method<uint32_t(FrontEnd*, const char* main, const char* of_language)>(0x4e2fc0);
inline constexpr auto close_packages = method<void(FrontEnd*)>(0x4e31c0), load_scenes = method<void(FrontEnd*)>(0x4e30a0), prepare_camera = method<void(FrontEnd*)>(0x4e3480),
    reset_camera = method<void(FrontEnd*)>(0x4e3190);
inline constexpr auto update_front_end_base = method<uint32_t(FrontEnd*, float seconds)>(0x4e33d0);
inline constexpr auto set_later = method<void(FrontEnd*, const char* name, int32_t value)>(0x4e2e70);
inline constexpr auto set_level = plain<void(FrontEnd*)>(0x4cde10);
inline constexpr auto the_level = plain<FrontEnd*()>(0x4cde30);
using world::original::levels, world::original::stop_vibrating;
inline constexpr auto scene_of_library = plain<const void*(uint32_t library, uint32_t name)>(0x4313d0);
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
inline constexpr auto level_named = method<int32_t(addr levels, const char* mission, const char* stage)>(0x4d6940);
inline const Ptr<const char>* level_name_table() { return guest::ptr<const Ptr<const char>>(guest::to_guest(world::original::level_name_table())); }
inline constexpr auto enter_state = plain<void(uint32_t)>(0x4cea00);
inline constexpr auto show_film_or_enter = plain<void(const char* film, uint32_t state, uint32_t, uint32_t, uint32_t, uint32_t)>(0x4d85e0);
inline constexpr auto play_film_by_itself = plain<bool(const char* film)>(0x4d8cc0);
inline constexpr auto film_runs = plain<uint32_t()>(0x4d8690);
inline constexpr auto update_film = plain<uint32_t(float seconds)>(0x4d8d90);
inline constexpr auto end_film = plain<void()>(0x4d8f90);
inline uint32_t& film_is_over() { return guest::ref<uint32_t>(0x8c3a34); }

// ---- sounds
struct Music { uint8_t unknown_00[0x10]; float volumes[3]; uint32_t unknown_1c; float unknown_20; uint32_t unknown_24; float unknown_28; uint32_t unknown_2c; };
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
namespace names { inline constexpr OriginalText kTextureBytes{0x7d0868}; }
inline TextureNodes& texture_nodes() { return guest::ref<TextureNodes>(0x8dd020); }
inline int32_t& loaded_textures() { return guest::ref<int32_t>(0x8dd018); }
inline int32_t& freed_textures() { return guest::ref<int32_t>(0x8dd01c); }
inline uint32_t screen_pixels_across() { return guest::ref<uint32_t>(0x85cd9c); }
inline uint32_t screen_pixels_down() { return guest::ref<uint32_t>(0x85cda0); }
inline constexpr auto make_plain_texture = plain<addr(addr pixels, uint32_t width, uint32_t height, uint32_t, uint32_t)>(0x481810);
inline constexpr auto new_texture = plain<addr()>(0x480320);
inline constexpr auto prepare_texture = plain<void(addr texture, uint32_t width, uint32_t height, uint32_t bits, uint32_t name_hash, uint32_t, const char* name, uint32_t)>(0x480070);
inline constexpr auto fill_texture = plain<void(addr texture, addr image)>(0x4804e0);

// ---- behaviors
inline constexpr addr kNoBehaviorTable = 0x7d0198;
inline constexpr Kind kCanvas{0x7d01e4, 0x7d01f0, {0x7d01a0}, 0xf, 0x1c}, kFullFilm{0x7d0240, 0x7d024c, {0x7d01fc}, 0xf, 0x1c}, kImage{0x7d0298, 0x7d02a4, {0x7d0258}, 0xf, 0x1c},
    kModel{0x7d047c, 0x7d0488, {0x7d043c}, 0xf, 0x1c}, kText{0x7d0ef8, 0x7d0674, {0x7d04a8}, 0x11, 0x1f}, kTransform{0x7d0f40, 0x7d04e8, {0x7d04f8}, 0xf, 0x1c},
    kWindowFilm{0x7d0f4c, 0x7d053c, {0x7d0548}, 0xf, 0x1c}, kScene{0x7d090c, 0x7d0588, {0x7d0594}, 0xf, 0x1c}, kMesh{0x7d0f58, 0x7d05d4, {0x7d05e0}, 0x10, 0x1d},
    kNothing{0x7d0660, 0x7d061c, {0x7d0628}, 0x342, 0x34f};
struct BehaviorName { OriginalText guid; addr factory_table; };
inline constexpr BehaviorName kBehaviors[] = {{{0x7d0840}, 0x7d0674}, {{0x7d0818}, 0x7d02a4}, {{0x7d07f0}, 0x7d04e8}, {{0x7d07c8}, 0x7d05d4}, {{0x7d07a0}, 0x7d061c}, {{0x7d0778}, 0x7d061c},
    {{0x7d0750}, 0x7d061c}, {{0x7d0728}, 0x7d061c}, {{0x7d0700}, 0x7d01f0}, {{0x7d06d8}, 0x7d061c}, {{0x7d06b0}, 0x7d061c}, {{0x7d0688}, 0x7d061c}};
inline constexpr OriginalText kContextSource{0x7d0628}, kTextSource{0x7d0f00};
inline constexpr uint32_t kFirstFactoryLine = 0x357;
inline constexpr Place kOwnTextAtEnd{kTextSource, 0xb1}, kOwnTextForNumber{kTextSource, 0x140}, kOwnTextForText{kTextSource, 0x161}, kOwnText{kTextSource, 0x174};
inline constexpr addr kKeyPages = 0x8dfe2c;
inline constexpr auto show_page_of_keys = method<void(addr)>(0x61e670);

// ---- the host of the library
inline constexpr addr kHostTable = 0x7d0a08, kNoHostTable = 0x7d0950, kPackageFactoryTable = 0x7d0998, kNoPackageFactoryTable = 0x7d0944, kLogTable = 0x7d0968, kNoLogTable = 0x7d0958, kAllocatorTable = 0x7d08c4,
    kScriptAllocatorTable = 0x7d09bc, kSystemAllocatorTable = 0x7d0930, kNoAllocatorTable = 0x7d08b0, kStorageTable = 0x7d182c, kNoStorageTable = 0x7d1804;
inline constexpr OriginalText kAllocatorTakes{0x7d08d8}, kAllocatorResizes{0x7d08f0}, kPoolMemory{0x7d0914}, kNodeMemory{0x7d09dc}, kHostSource{0x7d0a10}, kScheme{0x7d09b0}, kPackagePath{0x7d09d0},
    kPackageFolder{0x7d09a0};
inline constexpr auto allocate_aligned = plain<void*(uint32_t alignment, uint32_t bytes, uint32_t zone, const char* name)>(0x405c20);
inline constexpr auto resize = plain<void*(void*, uint32_t bytes, uint32_t zone, const char* name)>(0x405c60);
inline int32_t& pictures_of_allocator() { return guest::ref<int32_t>(0x8dd030); }
inline constexpr auto start_objects = plain<void(ScriptAllocator*)>(0x72f7b0), start_scripts = plain<void(ScriptAllocator*)>(0x71bca0);
inline constexpr auto end_objects = plain<void()>(0x72f9c0);
inline constexpr addr kDrawHost = 0x611300, kDoNothing = 0x594ff0;
inline constexpr addr kTakeWindowsMemory = 0x7aa134, kReleaseWindowsMemory = 0x7aa138; // pointers to functions of Windows
enum StorageFunction : uint32_t { StorageRemoveUser = 8 };
inline int32_t& open_storages() { return guest::ref<int32_t>(0x8ddb1c); }
inline constexpr Place kNewStorage{{0x7d17c0}, 0xd}, kStorageAtEnd{{0x7d1850}, 0x72};
inline constexpr auto make_package = plain<addr()>(0x733250);
inline constexpr auto place_in_file = plain<int(zge::File*, uint32_t* to, addr done)>(0x406b20);
inline constexpr auto joined_path = plain<const char*(const char* folder, const char* name)>(0x406e00);
} // namespace xmn::menus::sidecar::original
