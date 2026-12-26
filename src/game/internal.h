#pragma once
// Shared by the parts of src/game. All of it runs on the game's main thread unless noted.
#include "game/code.h"
#include "game/game.h"
#include "game/rules.h"
#include "runtime/guest.h"
#include <array>
#include <atomic>

namespace xmn::d3d9 { struct Frame; }
namespace xmn::game {
// ---- places in Xmen.exe; docs/engine.md ----
namespace at {
inline constexpr guest::addr state = 0x8bdd3c, state_table = 0x822e30, state_time = 0x8bdd60, level = 0x8bd9fc, character = 0x8bda00;
inline constexpr guest::addr window_width = 0x838578, window_height = 0x83857c;
inline constexpr guest::addr camera = 0x8bdd48, interface = 0x4aaf3ac, wide_layout = 0x85cdb0, one = 0x800944;
} // namespace at
template <class T> T& global(guest::addr a) { return guest::ref<T>(a); }

// Numbers of ours that patched instructions read; one block of guest memory.
struct Cells {
    float material_rate;                          // replaces 0x4bdf174 in 0x43e0e6
    float detail_scale;                           // factor on the distance that chooses the level of detail
    float canvas_width, canvas_height, canvas_ratio;
    float centre_shift, right_shift;              // of the interface, against the 600 units of the original
    float key_at_x[4], key_at_y[2], key_x[4];     // names of keys in the pause screens; see plan_interface
    uint32_t zero;
    uint32_t subtitles[8];                        // stands in for the options of a profile; 0x14 films, 0x18 game
};
Cells& cells();
template <class T> uint32_t address(T& cell) { return guest::to_guest(&cell); }

// A value of Tuning.xml that a setting multiplies.
struct Tuning {
    guest::addr where;
    float original = 0, written = 0;
    void scale(float factor) {
        float& value = global<float>(where);
        if (value != written) original = value;   // the game has (re)loaded the file
        value = written = original * factor;
    }
};

struct Options {                                  // what the hooks need of Settings
    Settings::Fov fov;
    double camera_distance = 1, draw_distance = 1, hud_scale = 1;
    int screen_shake = 100;
    bool draw_once = false, skip_intro = false, reduced_flashing = false;
    Subtitles subtitles = Subtitles::Game;
};
const Options& options();                         // as of the last pass of the main loop

// Each part adds its changes to the plan and may be called once per pass, step or picture.
void plan_loop(Plan&);
void plan_view(Plan&);
void plan_interface(Plan&);
void plan_menus(Plan&);
void plan_films(Plan&);
void plan_state(Plan&);
void plan_guards(Plan&);

struct ViewForPicture {
    explicit ViewForPicture(double elapsed_ms);   // since the last picture
    ~ViewForPicture();
    guest::addr view = 0;
    uint16_t fov = 0, scaled = 0;
    float far_plane = 0;
    std::array<float, 3> place{};
    bool moved = false;
};
void frame_hook_install();
void place_menu_draws(d3d9::Frame&);
void interface_update();                          // the window or a setting may have changed
void state_step();
void physics_probe_step();                        // measures Jolt against Havok; does nothing without XMN_PHYSICS_PROBE
uint32_t sub_state();                             // of state 0: 1 play, 2 debug menu, 3 message, 4 cutscene, 5 pause, 7 failed; else 0
void set_arguments(std::string);
} // namespace xmn::game
