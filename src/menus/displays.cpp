#include "menus/displays.h"
#include "menus/original_input.h"
#include "world/objectives.h"
#include "world/sound_program.h"
#include "zge/memory.h"
#include "zge/text.h"
#include <cstdio>
#include <initializer_list>

namespace xmn::menus {
using world::near_zero;
namespace {
constexpr float kStep = 1 / 30.f, kFadeTime = 0.3f, kPercent = 0.01f;
constexpr const char* kCorners[] = {"TopLeftColor", "TopRightColor", "BottomLeftColor", "BottomRightColor"};
uint8_t to_byte(x87 v) { return uint8_t(_mm_cvttss_si32(_mm_set_ss(float(v)))); }
void set_corners(Slot* part, Colour c) { for (const char* corner : kCorners) find(part, corner)->set_colour(c); }
void set_visible(Slot* part, bool on) { find(part, "Visible")->set(on); }
void set_text_of(Slot* part, const char* text) { find(part, "text")->set_text(text); }
Slot* on_screen(const char* path) { return find(original::displays().screen.get(), path); }
void delete_display(void* d, uint32_t with_memory) { if (with_memory & 1) zge::operator_delete(d); }
template <class T> T* make(T* (*construct)(T*)) { void* const room = zge::operator_new(sizeof(T)); return room ? construct(static_cast<T*>(room)) : nullptr; }
using zge::ptr_to;
// The picture of the power is cut by an animation: full at its frame 6.
float time_of_power(x87 part) { constexpr float kWay = 41, kFull = 6; return float(kWay - part * kWay + kFull); }
}

// ---- fades ------------------------------------------------------------------------------------------------------
Display* Display::construct(Display* d) {
    d->table = original::kHudElementTable;
    const Ptr<Display> entry = ptr_to(d);
    original::displays().manager->list.add(&entry);
    d->visible = {};
    original::displays().screen = ptr_to(component(find(root(), "InGame")));
    d->fade = Fade::None;
    d->time_left = 0;
    d->enabled = d->shown = 1;
    const bool seen = d->asks_shown() && d->asks_enabled();
    if (d->visible) d->visible->set(seen);
    return d;
}
Display* Display::destroy(Display* d, uint32_t with_memory) {
    d->visible = {};
    d->table = original::kHudElementTable;
    original::displays().screen = {};
    delete_display(d, with_memory);
    return d;
}
void Display::restart(uint32_t on) {
    call_show(1);
    fade = Fade::None;
    call_enable(on);
    if (visible) visible->set(asks_enabled());
}
void Display::show(uint8_t on) {
    shown = on;
    const bool seen = asks_shown() && asks_enabled();
    if (visible) visible->set(seen);
}
void Display::enable(uint8_t on) { enabled = on; }
void Display::fade_in(float seconds) {
    if (!asks_shown()) return;
    fade = Fade::In;
    time_left = fade_time = seconds;
    alpha = 0;
}
void Display::fade_out(float seconds) {
    fade = Fade::Out;
    time_left = fade_time = seconds;
    alpha = 0xff;
}
bool Display::step_fade(void (*at_end)()) {
    time_left -= kStep;
    if (near_zero(fade_time)) time_left = 0, fade_time = 1;
    if (fade == Fade::In) {
        if (visible) visible->set(1);
        alpha = to_byte(255 - x87(time_left) / fade_time * 255);
        if (time_left <= 0) { fade = Fade::None; call_enable(1); }
    } else if (fade == Fade::Out) {
        alpha = to_byte(x87(time_left) / fade_time * 255);
        if (time_left <= 0) {
            fade = Fade::None;
            call_enable(0);
            if (at_end) at_end();
            if (visible) visible->set(0);
            return true;
        }
    }
    return false;
}
void Display::update() {
    if (asks_shown() && fade != Fade::None && step_fade(nullptr)) call_closed();
}
void Display::set_alpha_of_colour(Slot* part, uint32_t to) {
    Colour c = find(part, "Color")->colour();
    c.alpha = uint8_t(to);
    find(part, "Color")->set_colour(c);
}
void Display::set_alpha_of_corners(Slot* part, uint32_t to) {
    for (const char* corner : kCorners) {
        Colour c = find(part, corner)->colour();
        c.alpha = uint8_t(to);
        find(part, corner)->set_colour(c);
    }
}
void Display::fade_corners_of(Slot* part) { set_alpha_of_corners(part, alpha); }
void Display::fade_colour_of(Slot* part) { set_alpha_of_colour(part, alpha); }
void Display::mix_corners(Slot* part, const Colour* from, const Colour* to, float share) {
    const auto mix = [share](uint8_t a, uint8_t b) { return to_byte((x87(b) - a) * share + a); };
    set_corners(part, {mix(from->red, to->red), mix(from->green, to->green), mix(from->blue, to->blue), mix(from->alpha, to->alpha)});
}

void advance_pulse(float* value, float step, uint8_t* rising) {
    const x87 next = *rising ? x87(step) + *value : x87(*value) - step;
    *value = float(next);
    if (*rising) { if (next > 1) *value = 1, *rising = 0; }
    else if (next < 0) *value = 0, *rising = 1;
}
void Pulse::advance() { advance_pulse(&value, step, &rising); }
bool Pulse::blinks_on() {
    was_rising = rising;
    advance();
    if (was_rising != rising) ++turns;
    if (turns <= 1) return true;
    on = 0;
    return false;
}

// ---- the hero ---------------------------------------------------------------------------------------------------
HeroDisplay* HeroDisplay::construct(HeroDisplay* d) {
    Display::construct(d);
    d->table = original::kHeroDisplayTable;
    d->visible = ptr_to(on_screen("HUD.Player.Visible"));
    d->enabled = d->visible->whole() != 0;
    d->health_scale = ptr_to(on_screen("HUD.Player.PlyrHealth_CUR.Scale.x"));
    d->potential_scale = ptr_to(on_screen("HUD.Player.PlyrHealth_POT.Scale.x"));
    d->power_time = ptr_to(on_screen("HUD.Player.PlyrPWR_CUTTER.TimeCurrent"));
    d->state_material = ptr_to(on_screen("HUD.PLAYER.Plyr_STATE.Material"));
    d->background = ptr_to(on_screen("HUD.Player.PLAYER_BG"));
    d->health = ptr_to(on_screen("HUD.Player.PlyrHealth_CUR"));
    d->potential = ptr_to(on_screen("HUD.Player.PlyrHealth_POT"));
    d->health_middle = ptr_to(on_screen("HUD.Player.PLAYER_HealthMid"));
    d->health_end = ptr_to(on_screen("HUD.Player.PLAYER_HealthEnd"));
    d->power_preview = ptr_to(on_screen("HUD.Player.PlyrPWR_PREV"));
    d->power = ptr_to(on_screen("HUD.Player.PlyrPWR"));
    d->state = ptr_to(on_screen("HUD.Player.Plyr_STATE"));
    d->power_pulse = ptr_to(on_screen("HUD.Player.PlyrPWR_Pulse"));
    d->shown_health = d->shown_potential = d->shown_power = 0;
    d->has_power_picture = 0;
    d->healing.on = d->low.on = d->fury.on = 0;
    d->power_colour = find(d->power.get(), "TopLeftColor")->colour();
    d->health_colour = find(d->health.get(), "TopLeftColor")->colour();
    d->potential_colour = find(d->potential.get(), "TopLeftColor")->colour();
    d->pulse_colour = {0xff, 0xff, 0xff, 0};
    d->middle_width = find(d->health_middle.get(), "Width")->number();
    d->end_place = find(d->health_end.get(), "Position.x")->number();
    d->potential_width = find(d->potential.get(), "Width")->number();
    d->health_width = find(d->health.get(), "Width")->number();
    return d;
}
HeroDisplay* HeroDisplay::destroy(HeroDisplay* d, uint32_t with_memory) { // power_time keeps its value
    for (Ptr<Slot>* s : {&d->health_scale, &d->potential_scale, &d->state_material, &d->background, &d->health, &d->potential, &d->health_middle, &d->health_end, &d->power_preview,
                         &d->power, &d->state, &d->power_pulse}) *s = {};
    return static_cast<HeroDisplay*>(Display::destroy(d, with_memory));
}
void HeroDisplay::choose_power_picture() {
    constexpr uint32_t kWolverine = 0, kNightcrawler = 2, kIceman = 7;
    const uint32_t hero = world::original::hero_kind();
    if (hero == kWolverine || hero == kNightcrawler || hero == kIceman) {
        on_screen("HUD.PLAYER.PlyrPWR.Material")->set_text(hero == kWolverine ? original::kPowerFury : hero == kIceman ? original::kPowerIce : original::kPowerTeleport);
        on_screen("HUD.PLAYER.PlyrPWR_PREV.Visible")->set(0);
    }
    has_power_picture = 1;
}
void HeroDisplay::show_state(uint32_t to) {
    if (to <= 9) {
        const auto& picture = to == 1 ? original::kStateInvisible : to == 2 ? original::kStateInvisibleHealing : to == 5 ? original::kStateIcemanHeals : to == 7 ? original::kStateFury
                            : to == 9 ? original::kStateBoost : original::kStateSmall;
        state_material->set_text(picture);
    }
    original::displays().manager->shown_for = 5;
}
void HeroDisplay::set_length_of_health(float factor) {
    if (factor < 1) factor = 1;
    const x87 whole = uint32_t(_mm_cvttss_si32(_mm_set_ss(float((x87(factor) - 1) * health_width))));
    const float more = float(whole);
    find(health_middle.get(), "Width")->set_number(float(whole + middle_width));
    find(health_end.get(), "Position.x")->set_number(float(x87(more) + end_place));
    find(potential.get(), "Width")->set_number(float(x87(more) + potential_width));
    find(health.get(), "Width")->set_number(float(x87(more) + health_width));
}
void HeroDisplay::stop_low() {
    low.stop();
    set_corners(health.get(), health_colour);
    set_corners(potential.get(), potential_colour);
}
void HeroDisplay::start_healing() { healing.start(0.2f); }
void HeroDisplay::stop_healing() {
    healing.stop();
    set_corners(health.get(), health_colour);
    set_corners(potential.get(), potential_colour);
}
void HeroDisplay::stop_fury() {
    fury.stop();
    set_corners(power.get(), power_colour);
}
void HeroDisplay::start_shadow() {
    shadow.start(0.2f);
    set_visible(power_pulse.get(), true);
}
void HeroDisplay::stop_shadow() {
    shadow.stop();
    set_visible(power_pulse.get(), false);
}
void HeroDisplay::show_teleport_ready(uint32_t is_ready) {
    if (fury.on || shadow.on || ready.on) return;
    teleport_ready = is_ready;
    ready.start(0.2f);
    ready.turns = 0;
    set_visible(power_pulse.get(), true);
}
void HeroDisplay::set_health(float now, float possible) {
    now = now < 0 ? 0 : now;
    possible = possible < 0 ? 0 : possible;
    now = now > 1 ? 1 : now;
    possible = possible > 1 ? 1 : possible;
    if (!has_power_picture) choose_power_picture();
    if (!near_zero(shown_health - now) || !near_zero(shown_potential - possible)) {
        if ((shown_health > now || shown_potential > possible) && !low.on) {
            hurt.start(0.15f);
            hurt.turns = 0;
        }
        shown_health = now;
        shown_potential = possible;
        original::displays().manager->shown_for = 5;
    }
    health_scale->set_number(now);
    potential_scale->set_number(possible);
    constexpr float kLow = 0.3f;
    if (!low.on && now <= kLow) low.start(0.2f);
    if (low.on && now > kLow) stop_low();
}
void HeroDisplay::set_power(float part) {
    if (!near_zero(shown_power - part)) {
        shown_power = part;
        original::displays().manager->shown_for = 5;
    }
    power_time->set_number(time_of_power(part));
    addr hero = world::original::player_object(0);
    if (!hero) return;
    void* const character = guest::ptr(guest::ref<addr>(hero + 0xd4));
    const auto invisible = [character] { return port::virtual_call<uint32_t>(character, 93) != 0; };
    if (!shadow.on && invisible()) start_shadow();
    if (shadow.on && !invisible()) stop_shadow();
}
void HeroDisplay::mix_health(Colour to, float part) {
    const port::Temporary<Colour> given;
    *given = to;
    mix_corners(health.get(), &health_colour, &*given, part);
    mix_corners(potential.get(), &potential_colour, &*given, part);
}
void HeroDisplay::update() {
    Display::update();
    if (fade != Fade::None)
        for (const Ptr<Slot>& part : {background, health, potential, health_middle, health_end, power_preview, power, state}) fade_corners_of(part.get());
    constexpr Colour kLight{0xc8, 0xc8, 0xc8, 0xff}, kRed{0xff, 0x32, 0x32, 0xff}, kGrey{0x64, 0x64, 0x64, 0xff};
    if (healing.on) {
        low.on = 0;
        healing.advance();
        mix_health(kLight, healing.value);
    }
    if (low.on) {
        hurt.on = 0;
        low.advance();
        mix_health(kRed, low.value);
        original::displays().manager->shown_for = 5;
    }
    if (hurt.on && hurt.blinks_on()) mix_health(kRed, hurt.value);
    const port::Temporary<Colour> to;
    if (fury.on) {
        ready.on = 0;
        fury.advance();
        *to = kGrey;
        mix_corners(power.get(), &power_colour, &*to, fury.value);
    }
    if (shadow.on) {
        ready.on = 0;
        shadow.advance();
        constexpr uint32_t kNightcrawler = 2;
        *to = {0xff, 0xff, 0xff, uint8_t(world::original::hero_kind() == kNightcrawler ? 0x28 : 0xff)};
        mix_corners(power_pulse.get(), &pulse_colour, &*to, shadow.value);
    }
    if (!ready.on) return;
    if (!ready.blinks_on()) return set_visible(power_pulse.get(), false);
    *to = teleport_ready ? Colour{0xff, 0xff, 0xff, 0x3c} : Colour{0xff, 0x1e, 0x1e, 0x3c};
    mix_corners(power_pulse.get(), &pulse_colour, &*to, ready.value);
}

// ---- boss, ally -------------------------------------------------------------------------------------------------
BossDisplay* BossDisplay::construct(BossDisplay* d) {
    Display::construct(d);
    d->table = original::kBossDisplayTable;
    d->visible = ptr_to(on_screen("HUD.BOSS.Visible"));
    d->enabled = d->visible->whole() != 0;
    d->health_scale = ptr_to(on_screen("HUD.BOSS.BOSSHealth_CUR.Scale.x"));
    d->potential_scale = ptr_to(on_screen("HUD.BOSS.BOSSHealth_POT.Scale.x"));
    d->power_time = ptr_to(on_screen("HUD.BOSS.BossPWR_CUTTER.TimeCurrent"));
    d->background = ptr_to(on_screen("HUD.BOSS.Boss_BG"));
    d->health = ptr_to(on_screen("HUD.BOSS.BossHealth_CUR"));
    d->potential = ptr_to(on_screen("HUD.BOSS.BossHealth_POT"));
    d->power = ptr_to(on_screen("HUD.BOSS.BossPWR"));
    d->picture = ptr_to(on_screen("HUD.BOSS.Boss_IMAGE"));
    return d;
}
BossDisplay* BossDisplay::destroy(BossDisplay* d, uint32_t with_memory) {
    for (Ptr<Slot>* s = &d->health_scale; s <= &d->picture; ++s) *s = {};
    return static_cast<BossDisplay*>(Display::destroy(d, with_memory));
}
void BossDisplay::set_health(float now, float possible) {
    health_scale->set_number(-(now < 0 ? 0 : now));         // the bar begins at its right end
    potential_scale->set_number(-(possible < 0 ? 0 : possible));
}
void BossDisplay::update() {
    Display::update();
    if (fade != Fade::None) for (const Ptr<Slot>& part : {health, health, potential, power, picture}) fade_corners_of(part.get());
}
void show_bars_of_boss(uint32_t, uint32_t has_power) {
    on_screen("HUD.BOSS.Boss_PWRBG.Material")->set_text(has_power ? original::kBossWithPower : original::kBossWithoutPower);
    on_screen("HUD.BOSS.BossPWR.Visible")->set(has_power != 0);
}
AllyDisplay* AllyDisplay::construct(AllyDisplay* d) {
    Display::construct(d);
    d->table = original::kAllyDisplayTable;
    d->visible = ptr_to(on_screen("HUD.ALLY.Visible"));
    d->enabled = d->visible->whole() != 0;
    d->health_scale = ptr_to(on_screen("HUD.ALLY.ALLYHealthCUR.Scale.x"));
    d->power_time = ptr_to(on_screen("HUD.ALLY.AllyPWR_CUTTER.TimeCurrent"));
    return d;
}
AllyDisplay* AllyDisplay::destroy(AllyDisplay* d, uint32_t with_memory) {
    d->health_scale = d->power_time = {};
    return static_cast<AllyDisplay*>(Display::destroy(d, with_memory));
}
void show_bars_of_ally(uint32_t has_health, uint32_t has_power) {
    on_screen("HUD.ALLY.ALLY_HealthEnd.Material")->set_text(has_health ? original::kAllyHealthEnd : original::kAllyWithout);
    on_screen("HUD.ALLY.ALLYHealthCUR.Visible")->set(has_health != 0);
    on_screen("HUD.ALLY.ALLY_BG.Visible")->set(has_health != 0);
    on_screen("HUD.ALLY.ALLY_PWRBG.Material")->set_text(has_power ? original::kAllyWithPower : original::kAllyWithout);
    on_screen("HUD.ALLY.ALLYPWR.Visible")->set(has_power != 0);
}

// ---- radar ------------------------------------------------------------------------------------------------------
void RadarDisplay::restart(uint32_t on) {
    Display::restart(on);
    original::radar_is_on() = asks_enabled();
}
void RadarDisplay::enable(uint8_t on) {
    enabled = on;
    original::radar_is_on() = asks_shown() && asks_enabled();
}
void RadarDisplay::show(uint8_t on) {
    Display::show(on);
    original::radar_is_on() = asks_shown() && asks_enabled();
}
void RadarDisplay::update() {                               // not over texts, in the dark or in other screens
    const auto& m = *static_cast<const world::ObjectiveManager*>(world::original::objective_manager());
    const bool screen_is_there = original::displays().screen_of_level->visible.value != 0;
    if (!asks_enabled() || !asks_shown() || m.texts.count || m.is_dark || !screen_is_there) original::radar_is_on() = 0;
}

// ---- things found, time -----------------------------------------------------------------------------------------
PickupDisplay* PickupDisplay::construct(PickupDisplay* d) {
    Display::construct(d);
    d->table = original::kPickupDisplayTable;
    d->visible = ptr_to(on_screen("HUD.PICKUPS.Visible"));
    d->enabled = d->visible->whole() != 0;
    d->dossier_background = ptr_to(on_screen("HUD.PICKUPS.pickUpST_BG"));
    d->technology_background = ptr_to(on_screen("HUD.PICKUPS.pickUpWX_BG"));
    d->dossier = ptr_to(on_screen("HUD.PICKUPS.pickUpST"));
    d->technology = ptr_to(on_screen("HUD.PICKUPS.pickUpWX"));
    d->count = ptr_to(on_screen("HUD.PICKUPS.pickUpText"));
    d->runs = 0;
    return d;
}
PickupDisplay* PickupDisplay::destroy(PickupDisplay* d, uint32_t with_memory) {
    d->dossier_background = d->technology_background = d->dossier = d->technology = d->count = {};
    return static_cast<PickupDisplay*>(Display::destroy(d, with_memory));
}
void PickupDisplay::show_count(uint32_t what, uint32_t number) {
    time = 2;
    runs = 1;
    kind = what;
    scale = 1;
    scale_alpha = 150;
    if (what == Dossier || what == Technology) {
        set_visible(dossier.get(), what == Dossier);
        set_visible(dossier_background.get(), what == Dossier);
        set_visible(technology.get(), what == Technology);
        set_visible(technology_background.get(), what == Technology);
        set_visible(count.get(), true);
        set_text_of(count.get(), world::original::format_text(what == Dossier ? original::kCountOfFive : original::kCountOfOne, number));
    }
    fade_in(kFadeTime);
}
void PickupDisplay::update() {
    Display::update();
    if (fade != Fade::None) {
        for (const Ptr<Slot>& part : {dossier_background, technology_background, dossier, technology}) fade_corners_of(part.get());
        fade_colour_of(count.get());
    }
    scale += 0.1f;
    if (scale_alpha) scale_alpha -= 5;
    for (const Ptr<Slot>& part : {dossier_background, technology_background}) {
        find(part.get(), "Scale.x")->set_number(scale);
        find(part.get(), "Scale.y")->set_number(scale);
        set_alpha_of_corners(part.get(), scale_alpha);
    }
    const x87 left = x87(time) - kStep;
    time = float(left);
    if (left < 0 && runs) {
        fade_out(kFadeTime);
        runs = 0;
    }
}

ClockDisplay* ClockDisplay::construct(ClockDisplay* d) {
    Display::construct(d);
    d->table = original::kClockDisplayTable;
    d->visible = ptr_to(on_screen("HUD.TIMER.Visible"));
    d->enabled = d->visible->whole() != 0;
    d->background = ptr_to(on_screen("HUD.TIMER.TimerBG"));
    d->change_background = ptr_to(on_screen("HUD.TIMER.ModifierBG"));
    d->time = ptr_to(on_screen("HUD.TIMER.Timer"));
    d->change = ptr_to(on_screen("HUD.TIMER.Modifier"));
    set_visible(d->time.get(), true);
    set_visible(d->background.get(), false);
    set_visible(d->change.get(), false);
    set_visible(d->change_background.get(), false);
    return d;
}
ClockDisplay* ClockDisplay::destroy(ClockDisplay* d, uint32_t with_memory) {
    d->background = d->change_background = d->time = d->change = {};
    return static_cast<ClockDisplay*>(Display::destroy(d, with_memory));
}
constexpr uint32_t kMinute = 60000, kSecond = 1000;         // milliseconds
void ClockDisplay::set_time(uint32_t t) {
    const uint32_t rest = t % kMinute;
    set_text_of(time.get(), original::format_three_numbers(original::kClockTime, t / kMinute, rest / kSecond, rest % kSecond));
    set_visible(time.get(), true);
    set_visible(background.get(), false);
}
void ClockDisplay::show_change(int32_t t) {
    scale = change_time = 1;
    scale_alpha = 120;
    change_alpha = 0xff;
    const int32_t rest = t % int32_t(kMinute), seconds = rest / int32_t(kSecond), thousandths = rest % int32_t(kSecond);
    const char* const text = original::format_two_numbers(thousandths < 0 ? original::kClockLoss : original::kClockChange, uint32_t(seconds), uint32_t(thousandths < 0 ? -thousandths : thousandths));
    set_text_of(change.get(), text);
    set_text_of(change_background.get(), text);
    set_visible(change.get(), true);
    set_visible(change_background.get(), true);
}
void ClockDisplay::update() {
    Display::update();
    if (fade != Fade::None) for (const Ptr<Slot>& part : {background, change_background, time, change}) fade_colour_of(part.get());
    scale += 0.05f;
    if (scale_alpha) scale_alpha -= 10;
    find(change_background.get(), "Scale.x")->set_number(scale);
    find(change_background.get(), "Scale.y")->set_number(scale);
    set_alpha_of_colour(change_background.get(), scale_alpha);
    set_alpha_of_colour(change.get(), change_alpha);
    const x87 left = x87(change_time) - kStep;
    change_time = float(left);
    if (left > 0 || !find(change.get(), "Visible")->whole()) return;
    change_alpha -= 15;
    if (!change_alpha) set_visible(change.get(), false);
    set_visible(change_background.get(), false);
}

uint8_t HelpDisplay::get_control(uint32_t* to) {
    if (!is_active) return 0;
    *to = control;
    return 1;
}

// ---- the end of a mission ---------------------------------------------------------------------------------------
namespace {
constexpr uint32_t kEndState = 3, kPlayState = 1;           // of the game
constexpr uint32_t kRetryText = 0xeab808e, kLostText = 0xeaae924, kWonText = 0xd2eb405;
void take_back_bindings() {
    auto& page = original::key_page();
    if (!page.kept_bindings) return;
    input::original::devices()->use(0, guest::ptr<input::Controls>(page.kept_bindings));
    page.kept_bindings = 0;
    original::page_takes_input() = 0;
}
}
ResultDisplay* ResultDisplay::construct(ResultDisplay* d) {
    Display::construct(d);
    d->table = original::kResultDisplayTable;
    d->visible = ptr_to(on_screen("HudElementsFore.Miss_Finish.Visible"));
    d->enabled = 0;
    d->frame = ptr_to(on_screen("HudElementsFore.Miss_Finish.Popup_Frame"));
    d->status = ptr_to(on_screen("HudElementsFore.Miss_Finish.Status_Label"));
    d->retry = ptr_to(on_screen("HudElementsFore.Miss_Finish.Retry_Label"));
    set_text_of(d->retry.get(), zge::text(kRetryText));
    d->waits = 0;
    d->answer = None;
    d->is_lost = 1;
    return d;
}
void ResultDisplay::show_result(uint32_t lost) {
    is_lost = lost;
    Slot* const screen = original::displays().screen_of_level.get();
    const char* const text = zge::text(lost ? kLostText : kWonText);
    find(screen, "HudElementsFore.Miss_Finish.Status_Label.text")->set_text(text);
    find(screen, "HUDELEMENTSFORE.MISS_FINISH.Retry_Label.VISIBLE")->set(lost != 0);
    find(screen, "HudElementsFore.Miss_Finish.Visible")->set(1);
    find(screen, "HUDELEMENTSFORE.MISS_FINISH.POPUP_FRAME.VISIBLE")->set(1);
    find(screen, "HUDELEMENTSFORE.MISS_FINISH.STATUS_LABEL.VISIBLE")->set(1);
    fade_in(kFadeTime);
    if (lost != 1) return;
    auto& page = original::key_page();
    page.kept_bindings = world::original::key_bindings();
    input::original::devices()->use(0, guest::ptr<input::Controls>(page.bindings_of_page));
    input::original::mode_of_main_program() = 9;
    original::page_takes_input() = 1;
    world::original::enter_game_state(kEndState);
    waits = 1;
    answer = None;
}
void ResultDisplay::take_answer(Answer a) {
    static_cast<world::ObjectiveManager*>(world::original::objective_manager())->fade_is_over = 0;
    fade_out(kFadeTime);
    answer = a;
    waits = 0;
}
void ResultDisplay::update() {
    if (is_lost == 1 && original::state_of_game() != kEndState) return;
    if (waits) {
        if (player_accepts()) take_answer(Again);
        if (player_goes_back()) take_answer(Leave);
    }
    if (!shown && asks_enabled()) fade_out(0);
    if (fade == Fade::None) return;
    if (step_fade(&take_back_bindings)) world::original::enter_game_state(kPlayState);
    if (fade == Fade::None) return;
    for (const Ptr<Slot>& part : {frame, status, retry}) fade_colour_of(part.get());
}
void ResultDisplay::close() {
    alpha = 0;
    fade = Fade::None;
    call_enable(0);
    if (visible) visible->set(0);
    for (const Ptr<Slot>& part : {frame, status, retry}) fade_colour_of(part.get());
}

// ---- all of them ------------------------------------------------------------------------------------------------
DisplayManager* DisplayManager::destroy(DisplayManager* m, uint32_t with_memory) {
    m->table = original::kHudManagerTable;
    delete_display(m, with_memory);
    return m;
}
namespace {
struct PadOfMenu { uint32_t unknown_00[2], pressed, changed, unknown_10, allowed; };
bool any_input(uint32_t keys) {
    const Displays& d = original::displays();
    for (uint32_t i = 0; i < d.inputs; ++i) if (keys & d.changed[i] & d.pressed[i]) return true;
    return false;
}
}
bool player_accepts() {
    if (!any_input(application()->accept_keys)) return false;
    world::play_accept();
    return true;
}
bool player_goes_back() {
    if (!any_input(application()->cancel_keys)) return false;
    world::play_back();
    return true;
}
void DisplayManager::update(float seconds) {
    Displays& d = original::displays();
    d.time += seconds;
    if (seconds > 0) {
        const auto* input = world::original::input_of_menu<const PadOfMenu>();
        d.pressed[d.inputs] = input->allowed & input->pressed;
        d.changed[d.inputs++] = input->allowed & input->changed;
    }
    if (d.time > 0.03f) {
        shown_for = 1;
        if (d.hero->fade == Display::Fade::None) {
            if (d.hero->asks_enabled() && shown_for < 0) d.hero->fade_out(kFadeTime);
            if (!d.hero->asks_enabled() && shown_for > 0) d.hero->fade_in(kFadeTime);
        }
        for (uint32_t i = 0; i < list.count; ++i) list.items[i]->call_update();
        d.time = 0;
        d.inputs = 0;
    }
    d.runs = 1;
}

void create_displays() {
    Displays& d = original::displays();
    auto* const m = static_cast<DisplayManager*>(zge::operator_new(sizeof(DisplayManager)));
    if (m) {
        m->table = original::kHudManagerTable;
        m->list.count = 0;
        m->list.is_sorted = 1;
        m->shown_for = 5;
    }
    d.manager = ptr_to(m);
    d.hero = ptr_to(make(&HeroDisplay::construct));
    d.boss = ptr_to(make(&BossDisplay::construct));
    d.ally = ptr_to(make(&AllyDisplay::construct));
    d.radar = ptr_to(make<RadarDisplay>([](RadarDisplay* r) { Display::construct(r); r->table = original::kRadarDisplayTable; return r; }));
    d.message = ptr_to(make(&MessageDisplay::construct));
    d.subtitles = ptr_to(make(&SubtitleDisplay::construct));
    d.pickups = ptr_to(make(&PickupDisplay::construct));
    d.clock = ptr_to(make(&ClockDisplay::construct));
    d.help = ptr_to(make<HelpDisplay>([](HelpDisplay* h) { Display::construct(h); h->table = original::kHelpDisplayTable; h->control = 0; h->is_active = 0; return h; }));
    d.result = ptr_to(make(&ResultDisplay::construct));
    place_displays();
    d.runs = 0;
    original::radar_is_on() = 0;
    d.time = 1.03f;                                         // the first step comes at once
}
void destroy_displays() {
    Displays& d = original::displays();
    const auto end = [](auto& p) { if (p) port::virtual_call<void>(p.get(), 0, 1u); p = {}; };
    end(d.hero), end(d.boss), end(d.ally), end(d.radar), end(d.message), end(d.subtitles), end(d.pickups), end(d.clock), end(d.help), end(d.result), end(d.manager);
}
void begin_displays() {
    application()->canvas_width = options().canvas.width;
    application()->canvas_height = options().canvas.height;
    original::displays().screen_of_level = ptr_to(component(find(root(), "InGame")));
    restart_displays();
}
void restart_displays() {
    Displays& d = original::displays();
    for (Display* const each : std::initializer_list<Display*>{d.boss.get(), d.ally.get(), d.message.get(), d.help.get(), d.clock.get(), d.pickups.get(), d.radar.get(), d.subtitles.get()}) each->call_restart(0);
    d.objectives_page = ptr_to(component(find(root(), "Pause.Pause.MissObjs")));
    d.hero->show_state(0);
    cover_screen(false);
}

// ---- what missions and heroes call ------------------------------------------------------------------------------
void cover_screen(bool on) { set_visible(find(root(), "InGame.HUDElementsFore.ScreenFade"), on); }
void show_all_displays(bool on) {
    if (Slot* const all = find(root(), "InGame.HUD")) set_visible(all, on);
    original::displays().radar->call_enable(on);
}
namespace {
void show_or_hide(Display* d, uint32_t on) { on == 1 ? d->fade_in(kFadeTime) : d->fade_out(kFadeTime); }
}
void show_boss(uint32_t on) { show_or_hide(original::displays().boss.get(), on); }
void show_ally(uint32_t on) { show_or_hide(original::displays().ally.get(), on); }
void show_health_of_boss(float now, float possible) { original::displays().boss->set_health(now * kPercent, possible * kPercent); }
void show_power_of_boss(float percent) { original::displays().boss->power_time->set_number(time_of_power(x87(percent) * kPercent)); }
void show_health_of_ally(float percent) {
    const float part = percent * kPercent;
    original::displays().ally->health_scale->set_number(part < 0 ? 0 : part);
}
void show_power_of_ally(float percent) { original::displays().ally->power_time->set_number(time_of_power(x87(percent) * kPercent)); }
void show_picture_of_boss(const char* material) { on_screen("HUD.BOSS.Boss_IMAGE.Material")->set_text(material); }
void show_picture_of_ally(const char* material) { on_screen("HUD.ALLY.ALLY_IMAGE.Material")->set_text(material); }
void show_health_of_hero(uint8_t what, float percent, float possible) {
    HeroDisplay* const d = original::displays().hero.get();
    if (what == 0) d->set_health(percent * kPercent, possible * kPercent);
    else if (what == 1) d->set_power(percent * kPercent);
}
void show_fury(uint8_t on) {
    HeroDisplay* const d = original::displays().hero.get();
    on ? d->fury.start(0.2f) : d->stop_fury();
}
void show_radar(bool on) { original::displays().radar->call_enable(on); }

// ---- list of objectives in the pause menu -----------------------------------------------------------------------
namespace {
constexpr const char* kRows[] = {"Prim%s01", "Prim%s02", "Prim%s03", "Sec%s01", "Sec%s02"};
struct PathOfRow {                                          // to a property of "Stat" (its picture) or "Objs" (its text)
    char text[80];
    PathOfRow(uint32_t row, const char* part, const char* property) {
        char name[16];
        std::snprintf(name, sizeof name, kRows[row], part);
        std::snprintf(text, sizeof text, "Assembly.MissObjsTRAY.TextFields.%s.%s", name, property);
    }
};
Slot* of_row(uint32_t row, const char* part, const char* property) { return find(original::displays().objectives_page.get(), PathOfRow(row, part, property).text); }
}
void show_objective(uint32_t row, uint32_t status, const char* text) {
    const char* const picture = status == world::objective::Active || status == world::objective::Inactive ? original::kObjectiveOpen : status == world::objective::Complete ? original::kObjectiveDone
                              : status == world::objective::Failed ? original::kObjectiveFailed : original::kNoText;
    if (row >= std::size(kRows)) return;
    of_row(row, "Stat", "Visible")->set(1);
    of_row(row, "Objs", "Visible")->set(1);
    of_row(row, "Stat", "Material")->set_text(picture);
    of_row(row, "Objs", "text")->set_text(text);
}
void clear_objectives() {
    for (uint32_t row = 0; row < std::size(kRows); ++row) {
        of_row(row, "Stat", "Material")->set_text(original::kNoText);
        of_row(row, "Objs", "text")->set_text(original::kNoText);
        of_row(row, "Stat", "Visible")->set(0);
        of_row(row, "Objs", "Visible")->set(0);
    }
}
} // namespace xmn::menus
