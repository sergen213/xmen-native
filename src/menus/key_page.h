#pragma once
// The page where the player chooses his keys, and the pointer of the mouse. The main program draws them with a small library of its own.
#include "menus/settings.h"

namespace xmn::menus::keys {
using guest::addr, guest::Ptr, zge::x87;
struct Window;
struct Vertex { float x, y, z, w; uint32_t colour; float u, v; };
static_assert(sizeof(Vertex) == 0x1c);
struct Area { int32_t left, top, right, bottom; };           // the last pixel belongs to it
struct TextScale { float x, y; };

enum Message : uint32_t { Paint = 0xf, KeyDown = 0x100, KeyUp = 0x101, Character = 0x102, SystemKeyDown = 0x104, MouseMove = 0x200, LeftDown = 0x201, LeftUp = 0x202, RightDown = 0x204, RightUp = 0x205,
    MouseWheel = 0x20a };                                   // of Windows
enum Event : uint32_t { Changed = 1, Clicked = 2, Entered = 3, Left = 4 };
constexpr uint32_t kLeftButton = 1;                         // in the keys of a message

struct Item {                                               // "BXIGItem"
    enum Method : uint32_t { Tell, Build, Method2, Light, Unlight, Enable, Draw, Update, Place, SetText, SetTextScale, SetColour, SetAlignment, Hear, Destroy };
    using Callback = void(Item*, uint32_t event, void* context);
    addr table;
    Area area;
    addr picture, corners;                                  // texture and vertices
    Ptr<Window> window;
    uint8_t is_enabled, is_lit, unknown_22[2];
    Ptr<char> text;
    uint32_t kind, alignment, colour;
    float size;                                             // of the text, with the two of its scale
    zge::Callback<Callback> callback;
    zge::AnyPtr context;
    TextScale scale;

    Item* construct(Window*, uint32_t kind_);
    void destruct();
    Item* destroy(uint32_t with_memory);
    void tell(uint32_t event);
    void place(int32_t x, int32_t y, int32_t width, int32_t height);
    void set_text(const char*);
    void draw_text_in(const char*, const Area&, uint32_t colour_, uint32_t alignment_, TextScale) const;
    void place_again();
};
static_assert(sizeof(Item) == 0x48 && offsetof(Item, callback) == 0x38);

struct Button : Item {                                      // "BXIGButton"
    addr corners_of_light;
    uint8_t is_under_mouse, is_pressed, stays_pressed, unknown_4f;

    Button* construct(Window*, uint32_t kind_, const char* picture_);
    void destruct();
    void build();
    void light();
    void unlight();
    void press();
    void release();
    void enable(uint8_t);
    void draw();
    bool hear(uint32_t message, uint32_t keys, uint32_t place);
};
static_assert(sizeof(Button) == 0x50);

struct ScrollBar : Item {                                   // "BXIGScrollBar"
    addr corners_of_thumb, corners_of_down, corners_of_up;
    float position, part;                                   // what the thumb shows of the whole
    uint32_t picture_width, picture_height;                 // of one of its four and three parts
    int32_t arrow;                                          // height in pixels
    float step, page, time;
    int32_t held_at;                                        // of the thumb, -1: not held
    uint8_t up_is_held, down_is_held, unknown_7a[2];

    ScrollBar* construct(Window*, uint32_t kind_, const char* picture_);
    void destruct();
    void build();
    void draw();
    void update(float seconds);
    void set_position(float);
    void set_part(float);
    void hold(uint8_t up, uint8_t down);
    bool hear(uint32_t message, uint32_t keys, uint32_t place);
    x87 pages(int32_t n) const { return n < 0 ? x87(position) - page : x87(page) + position; }
    int32_t way() const { return area.bottom - 2 * arrow - area.top + 1; } // that the thumb moves on
};
static_assert(sizeof(ScrollBar) == 0x7c && offsetof(ScrollBar, up_is_held) == 0x78);

struct ControlList : Item {                                 // "BXIGControlList"
    static constexpr uint32_t kNone = 0xffff, kSets = 4, kPlaces = 3;
    struct Place { uint32_t device, code; uint8_t is_fixed, unknown_09[3]; };
    struct Row {
        int32_t number, needed;                             // needed: another action that gets the opposite direction
        char text[200];
        Place places[kSets][kPlaces];
        Ptr<Row> next;

        Place& place(int32_t set, int32_t column) { return *(places[0] + set * int32_t(kPlaces) + column); } // column -1 is what lies in front of it, as in the original
    };
    static_assert(sizeof(Row) == 0x164);
    addr device_pictures[5];                                // mouse, four pads
    Ptr<Row> rows;
    int32_t chosen_row, chosen_column, first, count, columns;
    char titles[4][200];
    float parts[4];                                         // of the width
    int32_t title_height, row_height, margin;
    uint32_t only_cleared;                                  // nothing here reads it
    uint8_t is_chosen_with_mouse, unknown_3b5[3];
    uint32_t title_alignment, row_alignment, key_alignment, title_colour, row_colour, key_colour, none_colour;
    int32_t pad_row, pad_column, vertex_room, vertex_count;
    Ptr<ScrollBar> bar;
    int32_t set;
    Ptr<input::Devices> devices;
    uint8_t unknown_3f0[0x190];

    ControlList* construct(Window*, uint32_t kind_, const char* picture_, const char* mouse, const char* pad1, const char* pad2, const char* pad3, const char* pad4);
    void destruct();
    void build();
    void draw();
    bool hear(uint32_t message, uint32_t keys, uint32_t place);
    void set_actions(const input::Action*, int32_t count_);
    void store(input::Action*) const;                       // in the order of the rows
    void set_text_of(int32_t row, const char*);
    void set_titles(const char* action, const char* first_, const char* second, const char* third);
    void set_columns(uint32_t);
    void set_heights(int32_t title, int32_t row);           // in units of the page
    void set_bar(ScrollBar*);
    void add(int32_t number, int32_t needed, const char* name);
    void forget(uint32_t device, uint32_t code);            // wherever it is
    void forget_set(int32_t set_, uint32_t device);
    void forget_other_sets(uint32_t device);
    bool is_fixed(uint32_t key) const;
    void cell_at(int32_t x, int32_t y, int32_t* row, int32_t* column) const; // -1: none
    Row* row_that_waits() const;                            // for a key
    Row* row_with(int32_t number) const;
    void choose(int32_t row, int32_t column);               // it waits for a key now
    void go_to(int32_t row, int32_t column, int32_t moved_by_bar);
    void end_choice();
    void listen();
    void update_bar();
    int32_t shown() const { return (area.bottom - title_height - area.top + 1) / row_height; }

private:
    void give(Row*, uint32_t device, uint32_t code);
    void give_direction(Row*, uint32_t device, uint32_t code); // and the opposite one to the row that needs it
    void clear_rows();
};
static_assert(offsetof(ControlList, parts) == 0x394 && offsetof(ControlList, devices) == 0x3ec && sizeof(ControlList) == 0x580);

struct Pointer {                                            // "BXIGMouse"
    addr table;
    Area area;
    addr picture, corners;
    Ptr<Window> window;

    Pointer* construct(Window*, addr picture_);
    Pointer* destroy(uint32_t with_memory);
    void make_corners();
    void place(int32_t x, int32_t y, int32_t width, int32_t height);
    void set_picture(addr p) { picture = p; }
    void draw();
};
struct Window {                                             // "XmenIGWindow"
    static constexpr int32_t kRoom = 100;
    addr table, window, device;
    Ptr<Item> focused, captured;
    Ptr<Ptr<Item>> items;
    Ptr<Pointer> pointer;
    int32_t count, room;
    uint32_t unknown_24;
    float time, repeated, scale_x, scale_y, x, y;           // seconds
    uint8_t is_closed, unknown_41[0xb];
    uint8_t font[0x58];

    Window* construct(addr window_, addr device_);
    void construct_base(addr window_, addr device_);
    void destruct();
    void add(Item*);
    bool show();                                            // one picture; false when it is closed
    void draw();
    void draw_text(const char*, Area, uint32_t colour, uint32_t alignment, float scale_x_, float scale_y_);
    void draw_picture(addr picture, Area, float depth);
    void set_pointer(Pointer*);
    void move_pointer(int32_t x_, int32_t y_);              // to a place in the window
    bool hear(uint32_t message, uint32_t keys, uint32_t place);      // everything
    void hear_devices(uint32_t message, uint32_t keys, uint32_t place);
    bool hear_menus(uint32_t message, uint32_t keys, uint32_t place); // the pointer, while no page for keys is open
    void close(uint8_t);
    void use_pad();
};
static_assert(sizeof(Window) == 0xa4 && offsetof(Window, font) == 0x4c);

struct KeyMenu {                                            // "BxIGMain"
    enum Method : uint32_t { Open, Remove, Method2, Close, Run };
    addr table;
    Ptr<Window> window;
    zge::AnyPtr owned;                                      // goes with the page; nothing here sets it
    Ptr<ControlList> list;
    uint8_t is_over;

    KeyMenu* construct();
    void destruct();
    void open(uint8_t in_mission);
    void remove();
    void close();
    void run();
    bool show() { return window->show(); }
    void fill();
    void name_keys();
};
void open_page(uint8_t in_mission);
void leave_page();                                          // the controls of before are used again
void wait(uint32_t milliseconds);                           // until the pad is heard again
bool waits();
bool was_just_closed();
void note_closed();                                     // the pause does, so that was_just_closed() is true
input::Action* actions_of_page();                           // null if none is open
int32_t action_count_of_page();

// ---- drawing without the renderer
void place_on_screen(Vertex&);
void forget_areas();                                        // where the prompts of the menus take the mouse, until they are drawn again

// ---- the mouse in the menus of the game
uint8_t area_holds(const Area*, int32_t x, int32_t y);
uint8_t area_holds_scaled(const Area*, int32_t x, int32_t y); // the area is for a picture of 640x480, the place is one of the window
int32_t pips_at(const Area* slider, int32_t x, int32_t y);  // 0 to 21: how far along the slider
void forget_buttons();                                      // the mouse is over none
void look_for_buttons(int32_t x, int32_t y);                // what lies under it: a line, a place of a line, a button
void click_buttons();                                       // a button goes down: presses A or B, or left or right
void turn_lines();                                          // up or down, to the line under the mouse
void click_places(int32_t x, int32_t y);
void use_picture(addr picture, bool is_smooth, bool ends_stages);
void bar_moved(Item* bar, uint32_t event, void* list);
void button_clicked(Item*, uint32_t event, void*);
} // namespace xmn::menus::keys
