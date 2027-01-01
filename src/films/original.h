#pragma once
// What the film code uses of the rest of the program.
#include "image/start.h"
#include "port/port.h"
#include "zge/material.h"
#include "zge/memory.h"

namespace xmn::films::original {
using port::addr;
template <class F> constexpr port::Original<F> plain(addr at) { return {"xmen", at, port::Convention::Cdecl}; }
template <class F> constexpr port::Original<F> method(addr at) { return {"xmen", at, port::Convention::Thiscall}; }
template <class T> T& at(addr a) { return guest::ref<T>(a); }

// ---- state of the film (0x8c3a00)
struct FilmState {
    addr camera;                                   // the behaviour that stands still during films
    uint32_t switched_off;                         // the option -noMovies
    addr name;
    uint32_t next_state;                           // entered when the film is over
    uint32_t unused_10[4];                         // further arguments of play_or_enter()
    uint32_t unused_20, repeats;
    uint32_t unknown_28[2];
    uint32_t runs, is_over, has_ended;             // 30
    uint32_t movie;                                // 3c: 0: none
    addr material;                                 // 40: with the newest picture; 0: none yet
    uint32_t gui_root[12];                         // 44: of the menus
    addr gui, subtitle;                            // 74: "PauseMenu.zsc", its text
    addr frame_call;                               // 7c
    uint32_t unknown_80[2];
    char path[128];                                // 88
};
static_assert(offsetof(FilmState, runs) == 0x30 && offsetof(FilmState, gui_root) == 0x44 && offsetof(FilmState, gui) == 0x74 && offsetof(FilmState, path) == 0x88);
inline FilmState& film() { return at<FilmState>(0x8c3a00); }

// ---- textures and materials
inline addr device() { return at<addr>(0x49cf1a8); }
inline addr texture_pool() { return at<addr>(0x4a9cea4); }
inline uint32_t& textures_made() { return at<uint32_t>(0x4aaf60c); }
inline constexpr auto create_material = plain<addr()>(0x46c330);
inline constexpr auto set_material_state = port::OriginalAt<void(uint32_t value, uint32_t state, addr material, uint32_t stage), port::At::None, port::At::Eax, port::At::Edx, port::At::Ecx>{0x46ce30};
inline constexpr auto add_texture = plain<void(addr material, addr texture)>(0x46c720);
inline constexpr auto take = plain<void*(addr pool)>(0x462910);
inline constexpr auto give_back = plain<void(addr pool, void*)>(0x462990);
inline constexpr auto hash_of = plain<uint32_t(uint32_t, const char*)>(0x407690);
inline addr thrown_things() { return at<addr>(0x49c5698 + at<uint32_t>(0x49c56a0) * 4); } // released when the renderer has done with them
struct Thrown { addr what; uint32_t kind; static constexpr uint32_t kMaterial = 1; };

// ---- drawing
struct ScreenPoint { float x, y, z; uint32_t unused_0c; float u, v; uint8_t color[4]; uint32_t unused_1c; };
struct ScreenQuad { addr material; port::Ptr<ScreenPoint> points[4]; };
static_assert(sizeof(ScreenPoint) == 0x20 && sizeof(ScreenQuad) == 0x14);
inline constexpr uint32_t kOverEverything = 0x2000000;
inline int32_t window_width() { return at<int32_t>(0x838578); }
inline int32_t window_height() { return at<int32_t>(0x83857c); }
inline constexpr auto add_frame_call = plain<addr(uint32_t order, addr code, addr context, uint32_t kinds, addr file, uint32_t line)>(0x422e50);
inline constexpr auto remove_frame_call = plain<void(addr)>(0x422ea0);
inline constexpr addr kDrawFilm = 0x4d86e0;
inline constexpr addr kFile = 0x7ae92c;                // a source path of the original: the frame list keeps its address, nothing reads it

// ---- states of the game, buttons, options
inline constexpr auto enter_state = plain<void(uint32_t)>(0x4cea00);
inline constexpr auto change_mode = plain<void(uint32_t)>(0x4ce340);
inline constexpr addr kFilmNames = 0x824df8;                // 44 names and their sizes
inline constexpr auto file_exists = plain<uint32_t(const char* path, uint32_t* bytes, uint32_t)>(0x406670);
inline constexpr auto buttons_held = plain<uint32_t()>(0x4d3180), buttons_changed = plain<uint32_t()>(0x4d3200);
inline const image::Start<uint8_t> kEndsFrontEnd{0x82fe94, 1};
inline uint8_t& ends_front_end() { return at<uint8_t>(kEndsFrontEnd); }
inline uint32_t language() { return at<uint32_t>(0x8bdd5c); }
struct ProfileOptions { uint8_t unknown_00[0x14]; uint32_t movie_subtitles; };
inline constexpr auto profile_options = plain<const ProfileOptions*()>(0x611c70);
inline constexpr auto film_volume = plain<zge::x87()>(0x5ff6d0); // 0 to 1
inline constexpr auto set_first_screen = plain<void(int32_t)>(0x611ca0);
inline uint8_t& page_takes_input() { return at<uint8_t>(0x8e02d6); }
inline uint8_t& film_takes_input() { return at<uint8_t>(0x8e02d7); } // another button skips, too, and the clock of the front end stands still
inline uint32_t is_wide() { return at<uint32_t>(0x85cdb0); }

// ---- menus
struct MenuScreen { uint8_t unknown_000[0x3cc]; addr pack; uint8_t unknown_3d0[0x10]; float width, height; }; // 3e0
inline MenuScreen* menu_screen() { return at<port::Ptr<MenuScreen>>(0x4aaf3ac).get(); }
inline constexpr auto usual_width = plain<zge::x87()>(0x41f6c0), usual_height = plain<zge::x87()>(0x41f6e0);
inline constexpr auto begin_gui_pictures = plain<void()>(0x61b970), end_gui_pictures = plain<void()>(0x61b9b0);
inline constexpr auto load_gui = method<addr(MenuScreen*, void* root, addr pack, addr file)>(0x433e80);
inline constexpr auto gui_property = method<void*(addr gui, addr name)>(0x4338d0);
inline constexpr auto forget_gui_changes = method<void(void* screen)>(0x41f540);
inline constexpr addr kEmpty = 0x7f7c8a;
inline const image::Text kPauseMenu{0x7ac18c, "PauseMenu.zsc"};
inline const image::Text kSubtitleText{0x7ae90c, "PauseMenu.Subtitle.text"};
inline const image::Text kSubtitleX{0x7ae8f8, "Subtitle.Position.x"};
struct PropertySlot { enum : uint32_t { Destroy = 0, SetNumber = 3, SetText = 6, Number = 11 }; };

// ---- camera
inline addr game_camera() { return at<addr>(0x8bdd48); }
inline constexpr auto construct_still_camera = method<addr(void* room, addr camera)>(0x4d6a20);
inline constexpr auto set_axes = method<void(addr behaviour, addr axes)>(0x4d1d40);
inline constexpr auto use_camera = method<void(addr camera, addr behaviour, uint32_t)>(0x5c1bb0);
inline constexpr auto leave_camera = method<void(addr camera)>(0x5c13b0);
inline constexpr auto forget_scene = plain<void()>(0x424dc0);
// The axes of the space, a matrix without a turn, for the camera that stands still behind a film.
inline const image::Start<std::array<float, 16>> kAxes{0x85cee0, {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
inline constexpr addr kOrigin = 0x4aaf480;
} // namespace xmn::films::original
