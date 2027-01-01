#pragma once
// State 5 of the game: the pause menu, the screen "Pause" over "InGame", and the commands that its scripts CALL. Their values are the
// words after the CALL: the first takes an answer, the others are given.
#include "menus/slot.h"

namespace xmn::menus::pause {
int begin();                                                // always 1
void end();
int step(float dt);                                         // always 1
void get_hero(Ptr<Slot>* values);                           // the name of the hero, "INVALID" without one
void restart_level(Ptr<Slot>* values);
void resume(Ptr<Slot>* values);
void quit(Ptr<Slot>* values);
void advance(Ptr<Slot>* values);
void get_option(Ptr<Slot>* values);                         // answer, name of the setting
void set_option(Ptr<Slot>* values);                         // value, name of the setting
void play_sound(Ptr<Slot>* values);                         // name
} // namespace xmn::menus::pause
