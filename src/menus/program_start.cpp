// Start and end of the program.
#include "zge/program_exit.h"
#include "menus/original_program.h"
#include "world/engine_hooks.h"
#include "zge/engine.h"
#include "zge/memory.h"
#include "zge/render_buffers.h"
#include <array>
#include <cstdio>
#include <cstring>

namespace xmn::menus::program {
namespace {
constexpr uint32_t kArguments = 16;                         // more would not fit
const char* text(const char* name) { return original::texts()->find(name); }
uint32_t show_message(const char* what, uint32_t buttons = 0) {
    return original::call_windows<uint32_t>(original::kMessageBox, 0u, text(what), text("ERROR"), buttons);
}
template <class T> T* new_object() { return static_cast<T*>(zge::c_malloc(sizeof(T))); }
bool runs_already() {
    constexpr uint32_t kExists = 183, kDenied = 5;
    original::call_windows<addr>(original::kCreateMutex, 0u, 0u, static_cast<const char*>(original::kInstanceName));
    const uint32_t error = original::call_windows<uint32_t>(original::kLastError);
    return error == kExists || error == kDenied;
}
void open_window(addr instance) {
    using Name = std::array<char16_t, 256>;
    const port::Temporary<std::array<char16_t, 6>> class_name;
    *class_name = {'X', 'M', 'E', 'N', '3', 0};
    const port::Temporary<Name> title;
    *title = {};
    const char* const name = text("BX_TASKBAR_NAME");
    for (uint32_t i = 0; name[i]; ++i) (*title)[i] = char16_t(int16_t(name[i]));
    constexpr uint32_t kTrademark = 5;                      // the place of the sign, which the file has in another way
    (*title)[kTrademark] = u'\u2122';
    replace_window(guest::to_guest(class_name->data()), guest::to_guest(title->data()), 0, 0, original::window_width(), original::window_height(), original::kHear, instance, original::kIcon,
        original::is_full_screen(), true);
}
void make_devices() {
    constexpr float kDeadZone = 0.25f;
    input::Devices* const d = new_object<input::Devices>()->construct();
    original::devices_of_program() = zge::ptr_to(d);
    d->players = 1;
    d->smooths_mouse = 1;
    d->set_dead_zone(kDeadZone);
    d->least_strength = kDeadZone;
    input::set_mouse_speed();
    original::ControlSets& c = original::controls();
    for (auto* const set : {&c.menus, &c.name_entry, &c.nightcrawler, &c.wolverine, &c.iceman, &c.none, &c.never_used, &c.messages}) input::make_controls(set);
}
void make_pointer() {
    load_pointer_pictures();
    keys::Window* const w = new_object<keys::Window>()->construct(original::window(), original::device());
    original::pointer_window() = zge::ptr_to(w);
    original::pointer_of_menus() = zge::ptr_to(new_object<keys::Pointer>()->construct(w, original::pictures_of_pointer()[0]));
}
void end_controls() {                                       // the set for messages is forgotten, as in the original
    original::ControlSets& c = original::controls();
    for (auto* const set : {&c.menus, &c.name_entry, &c.nightcrawler, &c.wolverine, &c.iceman, &c.none, &c.never_used}) zge::c_free(set->get());
}
} // namespace

int start_texts() {
    original::program_is_over() = 0;
    original::texts() = zge::ptr_to(input::open_text_file("dict_en.txt", nullptr));
    if (has_direct3d()) return 0;
    show_message("D3DERROR");
    zge::exit_program(0);
    return 0;
}
bool has_direct3d() {
    char folder[0x1f0];
    const port::Temporary<std::array<char, 0x200>> path;
    if (!original::call_windows<uint32_t>(original::kSystemFolder, path->data(), uint32_t(sizeof folder))) return false;
    std::strcpy(folder, path->data());
    for (const char* const file : {"d3d9.dll", "dinput8.dll"}) {
        struct Found { uint8_t bytes[0x140]; };
        const port::Temporary<Found> found;
        std::strcpy(path->data(), folder);
        std::strcat(std::strcat(path->data(), "\\"), file);
        constexpr uint32_t kNone = ~0u;
        const auto search = original::call_windows<uint32_t>(original::kFindFile, path->data(), &*found);
        if (search == kNone) return false;
        original::call_windows<int32_t>(original::kEndFind, search);
    }
    return true;
}
void name_keys() {
    constexpr struct { uint8_t key; const char* name; } kNames[] = {
        {0x01, "ESC_KEY"}, {0x0e, "BACKSPACE_KEY"}, {0x0f, "TAB_KEY"}, {0x1c, "RETURN_KEY"}, {0x9d, "RCTRL_KEY"}, {0x1d, "LCTRL_KEY"}, {0x2a, "LSHIFT_KEY"},
        {0x36, "RSHIFT_KEY"}, {0x39, "SPACE_KEY"}, {0x3a, "CAPSLOCK_KEY"}, {0x46, "SCROLLLOCK_KEY"}, {0x38, "LALT_KEY"}, {0xb8, "RALT_KEY"}, {0xc5, "PAUSE_KEY"},
        {0xc7, "HOME_KEY"}, {0xc9, "PAGEUP_KEY"}, {0xd1, "PAGEDOWN_KEY"}, {0xc8, "UP_KEY"}, {0xcb, "LEFT_KEY"}, {0xd0, "DOWN_KEY"}, {0xcd, "RIGHT_KEY"},
        {0xd3, "DELETE_KEY"}, {0xd2, "INSERT_KEY"}, {0xcf, "END_KEY"}, {0xb3, "KPCOMMA_KEY"}, {0x53, "KPDOT_KEY"}, {0x9c, "KPENTER_KEY"}, {0x45, "NUMLOCK_KEY"},
        {0xb5, "KPSLASH_KEY"}, {0x4a, "KPMINUS_KEY"}, {0x4e, "KPPLUS_KEY"}, {0x37, "KPMUL_KEY"}, {0x52, "KP0_KEY"}, {0x4f, "KP1_KEY"}, {0x50, "KP2_KEY"},
        {0x51, "KP3_KEY"}, {0x4b, "KP4_KEY"}, {0x4c, "KP5_KEY"}, {0x4d, "KP6_KEY"}, {0x47, "KP7_KEY"}, {0x48, "KP8_KEY"}, {0x49, "KP9_KEY"}, {0x3b, "F1"}, {0x3c, "F2"},
        {0x3d, "F3"}, {0x3e, "F4"}, {0x3f, "F5"}, {0x40, "F6"}, {0x41, "F7"}, {0x42, "F8"}, {0x43, "F9"}, {0x44, "F10"}, {0x57, "F11"}, {0x58, "F12"}, {0x64, "F13"},
        {0x65, "F14"}, {0x66, "F15"}};
    for (const auto& n : kNames) original::devices()->name_key(n.key, text(n.name));
}
void set_default_controls() {
    using input::Keyboard, input::FirstPad;
    enum Row : uint32_t { Accept = 4, Refuse, Delete, Details, Start = 0xc, Back, Up = 0x18, Down, Left, Right };
    enum Key : uint32_t { Escape = 1, Backspace = 0xe, Tab = 0xf, Return = 0x1c, UpKey = 0xc8, LeftKey = 0xcb, RightKey = 0xcd, DownKey = 0xd0, DeleteKey = 0xd3 };
    struct Control { uint32_t row, device, code; };
    constexpr Control kDirections[] = {{Up, Keyboard, UpKey}, {Down, Keyboard, DownKey}, {Left, Keyboard, LeftKey}, {Right, Keyboard, RightKey}, {Up, FirstPad, 20}, {Down, FirstPad, 19},
        {Left, FirstPad, 18}, {Right, FirstPad, 17}, {Up, FirstPad, 4}, {Down, FirstPad, 3}, {Left, FirstPad, 2}, {Right, FirstPad, 1}};
    const auto add = [](const Ptr<input::Controls>& to, const auto& all) { for (const Control& c : all) to->table.add(c.row, c.device, c.code); };
    const original::ControlSets& sets = original::controls();
    const bool is_xbox = input::first_pad_is_xbox();        // its buttons have other numbers than those of most pads

    add(sets.menus, kDirections);
    add(sets.menus, std::to_array<Control>({{Accept, Keyboard, Return}, {Refuse, Keyboard, Escape}, {Details, Keyboard, Tab}, {Delete, Keyboard, DeleteKey}, {Back, Keyboard, Escape}}));
    if (is_xbox) add(sets.menus, std::to_array<Control>({{Accept, FirstPad, 21}, {Refuse, FirstPad, 22}, {Details, FirstPad, 24}, {Delete, FirstPad, 23}, {Start, FirstPad, 28}, {Back, FirstPad, 27}}));
    else add(sets.menus, std::to_array<Control>({{Accept, FirstPad, 22}, {Refuse, FirstPad, 21}, {Details, FirstPad, 21}, {Delete, FirstPad, 23}, {Start, FirstPad, 23}, {Back, FirstPad, 24}}));

    add(sets.name_entry, kDirections);
    add(sets.name_entry, std::to_array<Control>({{Accept, Keyboard, Return}, {Refuse, Keyboard, Escape}, {Back, Keyboard, Backspace}}));
    if (is_xbox) add(sets.name_entry, std::to_array<Control>({{Accept, FirstPad, 21}, {Refuse, FirstPad, 22}, {Start, FirstPad, 28}, {Back, FirstPad, 27}}));
    else add(sets.name_entry, std::to_array<Control>({{Accept, FirstPad, 22}, {Refuse, FirstPad, 21}, {Back, FirstPad, 21}}));

    add(sets.messages, std::to_array<Control>({{Accept, Keyboard, Return}, {Refuse, Keyboard, Escape}, {Accept, FirstPad, is_xbox ? 21u : 22u}, {Refuse, FirstPad, is_xbox ? 22u : 21u}}));
    original::devices()->use(0, sets.menus.get());
}
void start_sound(addr window) {
    enum SoundMethod : uint32_t { SetLevel = 6 };
    constexpr uint32_t kPriority = 2;
    addr& sound = original::sound();
    if (!sound) original::create_sound(0, &sound, 0);
    if (sound) original::call_object(sound, SetLevel, window, kPriority);
}
void end_devices() {
    input::Devices* const d = original::devices();
    if (!d) return;
    d->release();
    zge::c_free(d);
    original::devices_of_program() = {};
}

// ---- engine -----------------------------------------------------------------------------------------------------------------------------
int32_t start_state() {
    original::EngineState& e = original::engine();
    e = {};
    e.draws = 1, e.width = uint32_t(original::window_width()), e.height = uint32_t(original::window_height());
    original::call_windows<int32_t>(original::kCounterFrequency, &e.frequency);
    return 1;
}
int split_arguments(char (*to)[128], uint32_t* count, char* text) {
    constexpr const char* kBetween = " ,\t\n";
    std::strcpy(to[0], "default.xbe");                       // the program itself, as on the console
    *count = 1;
    char* rest = nullptr;
    for (char* part = strtok_r(text, kBetween, &rest); part; part = strtok_r(nullptr, kBetween, &rest)) std::strcpy(to[(*count)++], part);
    return 1;
}
// The original also names the kinds of the console's devices here, which the devices of a PC do not need.
int start_input() {
    input::start_devices();
    return 1;
}
int start_engine(const char*, uint32_t width, uint32_t height, uint32_t of_host) {
    original::first_matrix() = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    world::install_memory_hooks();
    start_state();
    original::EngineState& e = original::engine();
    e.wanted_width = width, e.wanted_height = height, e.wanted_unknown = of_host, e.window = original::window();
    const port::Temporary<std::array<char[128], kArguments>> arguments;
    const port::Temporary<std::array<Ptr<const char>, kArguments>> list;
    char line[256] = {};
    if (host_options().arguments) std::snprintf(line, sizeof line, "%s", host_options().arguments());
    uint32_t count = 0;
    split_arguments(arguments->data(), &count, line);
    for (uint32_t i = 0; i < kArguments; ++i) (*list)[i] = zge::ptr_to<const char>((*arguments)[i]);
    start_input();
    const auto give_up = [] {
        release_device();
        return 0;
    };
    if (create_device() <= 0) return 0;                     // the original goes on after 0 and stops with an error
    if (!zge::start_engine(count, list->data())) {
        zge::end_engine();
        return give_up();
    }
    if (!original::start_films()) return give_up();
    e.pictures = 0;
    if (world::begin_program(count, guest::to_guest(list->data()))) return 1;
    world::finish_program();
    return give_up();
}
void end_engine() {
    if (host_options().before_end) host_options().before_end();
    world::finish_program();
    original::end_films();
    zge::end_engine();
    release_device();
}

// ---- the program ------------------------------------------------------------------------------------------------------------------------
int32_t start_and_end(addr instance, addr previous, addr command, int32_t shown) {
    const int32_t code = start(instance, previous, command, shown);
    zge::run_exit_functions();
    return code;
}
int32_t start(addr, addr, addr, int32_t) {
    constexpr uint32_t kShown = 10;
    if (runs_already()) {
        show_message("APP_ALREADY_RUNNING");
        return -1;
    }
    start_shortcuts();                                      // the original asks for SSE before; every processor that runs this has it
    original::registry_of_program() = zge::ptr_to(new_object<input::Registry>()->construct(original::kCompany, original::kGameKey));
    make_devices();
    original::saved_games().chosen = sidecar::SavedGames::kNone;
    input::read_settings();
    open_window(original::call_windows<addr>(original::kModule, 0u));
    start_sound(original::window());
    if (!original::devices()->start(original::window())) original::call_windows<void>(original::kDebugText, static_cast<const char*>(original::kNoDevices));
    name_keys();
    original::devices()->use(0, original::controls().none.get());
    input::prepare_settings();
    if (!start_engine(nullptr, uint32_t(original::window_width()), uint32_t(original::window_height()), 0)) {
        show_message("UNABLE_TO_INIT_D3D");
        zge::exit_program(0);
    }
    make_pointer();
    original::call_windows<int32_t>(original::kShowWindow, original::window(), kShown);
    set_default_controls();
    input::reset_actions();
    input::use_actions();
    input::read_keys();

    run();

    original::program_is_over() = 1;
    release_pointer_pictures();
    end_engine();
    input::close_text_file(original::texts().get());
    zge::c_free(original::registry_of_program().get());
    original::registry_of_program() = {};
    end_controls();
    zge::end_render_buffers();
    end_devices();
    end_window();
    input::end_settings();
    if (const addr m = original::shadow_memory()) zge::c_free(guest::ptr(m));
    return 0;
}
} // namespace xmn::menus::program
