#pragma once
// What a screen is made of. A script makes the components; the game changes their properties by path.
#include "menus/library.h"
#include "menus/memory.h"
#include "menus/property.h"
#include "zge/frame.h"
#include "zge/text_table.h"

namespace xmn::menus {
struct Component : Slot {                                   // "CZguiComponent"
    ScriptProperty on_create, on_destroy;
    BoolProperty visible;
    VectorProperty position;                                // from the anchor

    void construct(const char* name, uint32_t kind = AsChild);
    void destruct();
    Component* destroy(uint32_t with_memory);
    void rebuild(uint32_t);                                 // looks for pictures and fonts again, here and below; 0: does nothing
    void draw(const zge::Vector* at);                       // what is in it
    static void place_child(const Component* child, zge::Vector* to, const zge::Vector* at);

    // The class decides.
    void rebuild_as_class(uint32_t a) { port::virtual_call<void>(this, 15, a); }
    void after_children() { port::virtual_call<void>(this, 16); }
    void draw_as_class(const zge::Vector* at) { port::virtual_call<void>(this, 17, at); }
    void take_input(uint32_t held, uint32_t changed) { port::virtual_call<void>(this, 18, held, changed); }
    void get_focus() { port::virtual_call<void>(this, 19); }
    void lose_focus() { port::virtual_call<void>(this, 20); }
    float width() { return port::virtual_call<float>(this, 21); }
    float height() { return port::virtual_call<float>(this, 22); }
    uint32_t alignment_of_children() { return port::virtual_call<uint32_t>(this, 23); }
};
static_assert(offsetof(Component, visible) == 0x100 && offsetof(Component, position) == 0x150 && sizeof(Component) == 0x1b0);

// Low four bits: left, centre, right; the next four: top, middle, bottom.
struct Alignment {
    enum Part : uint32_t { Start, Middle, End };
    uint32_t bits;
    uint32_t across() const { return bits & 15; }
    uint32_t down() const { return bits >> 4 & 15; }
};

// Keys are bits, with the numbers that the game gives the buttons of a controller. `held` are all, `changed` those that have just changed.
enum Key : uint32_t { Up = 1, Down = 2, Left = 4, Right = 8, KeyTriangle = 0x10, KeyCircle = 0x20, KeySquare = 0x40, KeyCross = 0x80, L1 = 0x100, R1 = 0x200, L2 = 0x400, R2 = 0x800,
    L3 = 0x1000, R3 = 0x2000, StartKey = 0x4000, SelectKey = 0x8000 };
struct Input {
    uint32_t held, changed;
    bool pressed(uint32_t key) const { return held & key && changed & key; }
};

struct ScreenSpace : Component {                            // "CZguiScreenSpace": a whole screen
    ScriptProperty palette_entries;
    NumberProperty own_width, own_height;                   // of the window
    void rebuild(uint32_t);
    void prepare() { rebuild(0); }                          // after the constructor
};
struct Group : Component {                                  // "CZguiGroup"
    NumberProperty own_width, own_height;
};
struct Image : Component {                                  // "CZguiImage"
    VectorProperty scale;
    WholeProperty alignment;
    AssetProperty material;
    ColourProperty top_left, top_right, bottom_left, bottom_right;
    NumberProperty u_scale, v_scale, angle, own_width, own_height;
    void rebuild(uint32_t);
    void draw(const zge::Vector* at);
};
struct Frame : Component {                                  // "CZguiFrame": corners, edges and a middle
    VectorProperty scale;
    WholeProperty alignment;
    AssetProperty top_left, top, top_right, left, centre, right, bottom_left, bottom, bottom_right;
    ColourProperty colour;
    BoolProperty repeats_across, repeats_down;              // the pictures of edges and middle, instead of being stretched
    NumberProperty own_width, own_height;
    void rebuild(uint32_t);
    void draw(const zge::Vector* at);
};
struct Label : Component {                                  // "CZguiLabel": one line
    VectorProperty scale;
    WholeProperty alignment;
    AssetProperty font;
    ColourProperty colour;
    TextProperty text;
    NumberProperty spacing, tracking;
    BoolProperty monospace;
    NumberProperty angle, own_width, own_height;
    void rebuild(uint32_t);
    void draw(const zge::Vector* at);
};
struct TextArea : Component {                               // "CZguiTextBox"
    VectorProperty scale;
    WholeProperty alignment;
    AssetProperty font;
    ColourProperty colour;
    TextProperty text;
    NumberProperty spacing, tracking;
    BoolProperty monospace;
    NumberProperty angle;
    WholeProperty line_offset, line_count;
    NumberProperty own_width;
    BoolProperty auto_height;
    NumberProperty own_height;
    void rebuild(uint32_t);
    void draw(const zge::Vector* at);
    void draw_lines(const zge::Vector& at, uint32_t draws); // draws 0: only measures them
};
struct PieTimer : Component {                               // "CZguiPieTimer": a disk that loses its quarters
    VectorProperty scale;
    AssetProperty outer, inner;
    NumberProperty radius;
    WholeProperty time, most_time;
    ColourProperty inner_colour, outer_colour;
    void rebuild(uint32_t);
    void draw(const zge::Vector* at);
};

// ---- with input ------------------------------------------------------------------------------------------------------------
struct KeySniffer : Component {                             // "CZguiKeySniffer": gives keys to scripts, whoever has the focus
    BoolProperty active;
    WholeProperty connected, players, current;              // players: bits of the controllers it listens to, which nobody asks for
    BoolProperty uses_sticks, repeats;
    VectorProperty left_axis, right_axis;
    ScriptProperty on_get_focus, on_lost_focus, on_accept, on_cancel, on_option, on_option_2, on_start, on_select, on_l1, on_l2, on_l3, on_r1, on_r2, on_r3, on_up, on_down, on_right, on_left,
        on_left_move, on_right_move, on_special;
    void draw(const zge::Vector* at);                       // does its work when the application asks for it at the end of its update
};
// The pages for keys with a mouse, of the PC version.
int32_t lines_of_mouse_page();
void accept_on_mouse_page(), back_on_mouse_page();          // where the chosen line leads, and the way back
struct Button : Component {                                 // "CZguiButton"
    ScriptProperty on_get_focus, on_lost_focus, on_accept, on_cancel, on_option_1, on_option_2, on_start, on_select, on_l1, on_l2, on_l3, on_r1, on_r2, on_r3;
    void take_input(uint32_t held, uint32_t changed);
};
struct Toggler : Component {                                // "CZguiToggler": a number to choose
    uint32_t tried_too_far;                                 // the sound for that comes once
    BoolProperty wraps;
    NumberProperty least, most, step, value, direction;
    ScriptProperty on_get_focus, on_lost_focus, on_accept, on_option_1, on_option_2, on_cancel, on_change;
    void prepare() { tried_too_far = 0; }
    void take_input(uint32_t held, uint32_t changed);
    void get_focus();
};
struct InputGroup : Component {                             // "CZguiInputGroup": gives the input to one of its children
    int32_t shown;                                          // index that current stands for
    BoolProperty horizontal;
    TextProperty component_list;
    WholeProperty selected;
    ReferenceProperty current;
    BoolProperty wraps;
    ScriptProperty on_get_focus, on_lost_focus, on_accept, on_cancel;
    void prepare() { shown = -1; }
    void draw(const zge::Vector* at);
    void take_input(uint32_t held, uint32_t changed);
    void get_focus();
    void find_current();
};
struct Menu : Component {                                   // "CZguiMenu": lines to choose from. "!" in front of one: it is disabled, "!!": it is not shown
    float start_arrow_fades, end_arrow_fades;               // 1 to 0
    int32_t last_selected, unknown_1bc;
    uint32_t tried_too_far;                                 // the sound for that comes once
    VectorProperty scale;
    WholeProperty alignment;
    AssetProperty font;
    ColourProperty colour, selected_colour, disabled_colour;
    TextListProperty items;
    NumberProperty spacing, tracking;
    WholeProperty visible_count;
    BoolProperty wraps, horizontal;
    NumberProperty horizontal_spacing;
    WholeProperty scroll_offset, selected;
    TextProperty selected_text;
    VectorProperty selected_place;
    ScriptProperty on_get_focus;
    BoolProperty hides_selection;                           // without the focus
    ScriptProperty on_lost_focus, on_item_select, on_cancel, on_change, on_move, on_item_focus, on_item_unfocus, on_first_left, on_last_left;
    ReferenceProperty start_arrow, end_arrow;
    NumberProperty own_width, own_height;
    uint32_t unknown_c54[3];

    struct Range { int32_t first, last, before, after; };   // of the lines that are shown; before and after the selected one
    void prepare() { tried_too_far = 0, last_selected = -1, start_arrow_fades = end_arrow_fades = 0; }
    void rebuild(uint32_t);
    void draw(const zge::Vector* at);
    void take_input(uint32_t held, uint32_t changed);
    void get_focus();
    void lose_focus();
    Range range() const;
    void give_text_of_selected();
};
struct MenuPlus : Menu {                                    // "CZguiMenuPlus"
    BoolProperty allows_disabled;
    ScriptProperty on_option_1, on_option_2, on_left, on_right, on_start, on_select, on_l1, on_l2, on_l3, on_r1, on_r2, on_r3;
    void take_input(uint32_t held, uint32_t changed);
};
struct Keyboard : Component {                               // "CZguiKeyboard": letters to choose for a name
    enum Special : uint8_t { Space = 0xfc, Delete, Cancel, Done };
    VectorProperty scale;
    AssetProperty font;
    ColourProperty colour, selected_colour;
    TextProperty letters;
    WholeProperty per_row;
    NumberProperty across, down;
    TextProperty text;
    WholeProperty most_letters;
    BoolProperty has_delete_key, shows_end, shows_delete, shows_space, shows_cancel;
    VectorProperty selected_place;
    WholeProperty selected;
    TextProperty selected_letter;
    ScriptProperty on_get_focus, on_lost_focus, on_change, on_cancel, on_select, on_ok, on_item_focus, on_item_unfocus;
    NumberProperty own_width, own_height;
    void rebuild(uint32_t);
    void draw(const zge::Vector* at);
    void take_input(uint32_t held, uint32_t changed);
    int32_t all_letters(char (&to)[256]) const;             // with those for delete and so on; how many
};
static_assert(sizeof(ScreenSpace) == 0x2b0 && sizeof(Group) == 0x250 && sizeof(Image) == 0x570 && sizeof(Frame) == 0x6d0 && sizeof(Label) == 0x520 && sizeof(TextArea) == 0x600 && sizeof(PieTimer) == 0x440);
static_assert(sizeof(KeySniffer) == 0xbd0 && sizeof(Button) == 0x6c0 && sizeof(Toggler) == 0x600 && sizeof(InputGroup) == 0x4b0 && sizeof(Menu) == 0xc60 && sizeof(MenuPlus) == 0x1100 && sizeof(Keyboard) == 0xad0);

template <class C> C* construct(C*, const char* name);
template <class C> void destruct(C*);
template <class C> C* destroy(C*, uint32_t with_memory);
template <class C> C* create(const char* name) {            // for the scripts; 0 without memory
    auto* const c = static_cast<C*>(take(sizeof(C)));
    return c ? construct(c, name) : nullptr;
}
void register_components();

void set_opacity(Slot*, float);                             // of all four corners of a picture
// Sounds of the menus, for components only.
void play_accept(const Slot*);
void play_back(const Slot*);
void play_move(const Slot*);
void play_change(const Slot*);
void play_refused(const Slot*);

// ---- application -----------------------------------------------------------------------------------------------------------------
struct Pad {                                                // state of a controller, filled by the main program
    enum Flag : uint8_t { Connected = 1 };
    uint32_t unknown_00;
    uint8_t flags, unknown_05[3];
    uint32_t held, changed, released;
    uint32_t mask;                                          // of keys that count
    float axes[4];                                          // left x, y, right x, y
    uint32_t unknown_28[19];
    uint32_t axes_there;                                    // bits
    float axis(uint32_t i) const { return axes_there & 1u << i ? axes[i] : 0; }
};
static_assert(offsetof(Pad, axes_there) == 0x74);
struct PlayerInput {
    Ptr<Pad> pad;
    float repeats_in[32];                                   // seconds, for each key
    uint32_t held, changed;
    uint32_t stick_held, stick_changed;                     // the left stick as direction keys
    float last_x, last_y;                                   // where it was when it began to count
    void clear();                                           // all but the pad
};
static_assert(sizeof(PlayerInput) == 0x9c);
struct ToRemove : zge::Link { Ptr<Slot> slot; };
struct NativeFunction : zge::TreeNode {
    zge::Callback<void(Ptr<Slot>*)> run;
    uint32_t unknown_18;
};

struct Application : Component {                            // "CZguiApplication"
    static constexpr int32_t kEverybody = -1;               // one focus for all players
    static constexpr uint32_t kPlayers = 4;
    TextProperty platform, language;
    BoolProperty uses_sticks, focus_per_player;
    WholeProperty connected;
    WholePointerProperty screen_width, screen_height;
    Ptr<zge::Pack> pack;
    float pixels_per_unit[4];
    float canvas_width, canvas_height;
    uint32_t start_keys, accept_keys, option_keys, option_2_keys, cancel_keys;
    addr play_accept, play_back, play_move, play_change, play_refused;
    uint32_t only_cleared;                                  // nothing here reads it
    PlayerInput inputs[kPlayers];
    Ptr<Component> focus[kPlayers];                         // [0] is the one for everybody
    AssetItem default_material;
    Ptr<zge::TextTable> texts;
    zge::List to_remove;                                    // at the end of the update
    zge::Tree native_functions;                             // for the command CALL
    Ptr<PaletteEntry> first_colour, last_colour;
    uint32_t colours;
    Ptr<zge::FrameCall> draw_call, update_call;
    uint32_t frames_without_keys;
    uint32_t focus_changed;                                 // the keys of this frame do not count for the new one

    Application* construct();
    void destruct();
    Application* destroy(uint32_t with_memory);
    void set_focus(int32_t player, Component*);
    void set_pad(uint32_t player, Pad*);
    void name_buttons();
    void remove_marked();
    void add_function(const char* name, addr run);          // for scripts, which start it with CALL. The first one of a name counts
    void remove_function(const char* name);
    int update();                                           // always 1
    addr material_for_all() const { return default_material.object_of(AssetItem::Material); }
    const char* expanded(const char* text);                 // with the texts for $NAME, in static memory; "" for 0
};
static_assert(offsetof(Application, pack) == 0x3cc && offsetof(Application, inputs) == 0x414 && offsetof(Application, focus) == 0x684 && offsetof(Application, default_material) == 0x694);
static_assert(offsetof(Application, texts) == 0x768 && offsetof(Application, first_colour) == 0x784 && offsetof(Application, focus_changed) == 0x79c && sizeof(Application) == 0x7a0);
int draw_menus(Application*);                               // in every frame. Always 1
int update_menus(Application*);
int32_t compare_texts(const char* a, const char* b);        // of the first word only; 0 if they are equal
int skip_chunk(zge::ChunkReader*, void*);
} // namespace xmn::menus
