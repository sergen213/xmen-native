#pragma once
// The menus outside of levels: a film that shows them and asks through named variables, the level behind it, and dialogs.
#include "world/original.h"

namespace xmn::world {
struct FrontEnd {                                          // what the mode Menu gives as its objects
    enum Screen : uint32_t { Dialog = 0x163 };
    enum DialogKind : uint32_t { TwoButtons = 0x3d, OneButton, NoButton = 0x40, Unknown45 = 0x45 };
    addr table, player;                                    // player: of the film; it holds the variables
    addr pictures, pictures_of_level, animations;
    uint32_t film[29];
    uint32_t unknown_88, has_level;
    uint32_t rests;                                        // steps until a dialog may change
    uint32_t is_changing, dialog_was_shown;
    char answer[0x100];                                    // variable that is set once the dialog is closed, and its value
    uint32_t answer_value, closes_dialog;
    char prompt[0x400], button_1[0x80], button_2[0x80];
    uint32_t dialog_kind, opens_dialog;
    char later[0x100];                                     // variable that is set some steps later
    uint32_t later_value, later_steps;

    static FrontEnd* construct(FrontEnd*);
    static void destruct(FrontEnd*);
    static int start(FrontEnd*, uint32_t, uint32_t);
    static void open_level(FrontEnd*);
    static void close_level(FrontEnd*);
    static int step(FrontEnd*, float dt);
    static void set_camera(FrontEnd*);
    static void set_has_level(FrontEnd*, uint32_t);
    static void switch_screen(FrontEnd*, uint32_t);
    static uint8_t set_text(FrontEnd*, const char* variable, const char* text);
    static uint32_t show(FrontEnd*, void*);                // INFERENCE
    static void ask(FrontEnd*, const char* prompt, const Ptr<const char>* buttons, uint32_t kind);
    static void close_dialog(FrontEnd*, const char* variable, uint32_t value);
    static uint8_t open_asked(FrontEnd*);
    static uint8_t close_asked(FrontEnd*);
    static uint32_t kind_of_dialog(FrontEnd*);
    void set(const char* variable, uint32_t value) { port::virtual_call<void>(guest::ptr(player), 6, variable, value); }
};
static_assert(offsetof(FrontEnd, film) == 0x14 && offsetof(FrontEnd, unknown_88) == 0x88 && offsetof(FrontEnd, answer) == 0x9c && offsetof(FrontEnd, prompt) == 0x1a4);
static_assert(offsetof(FrontEnd, button_1) == 0x5a4 && offsetof(FrontEnd, dialog_kind) == 0x6a4 && offsetof(FrontEnd, later) == 0x6ac && offsetof(FrontEnd, later_steps) == 0x7b0);
void ask_dialog(FrontEnd*, const char* prompt, const Ptr<const char>* buttons, uint32_t kind);
uint32_t is_same_text(const char*, const char*);
uint32_t name_of_menu_level();
} // namespace xmn::world
