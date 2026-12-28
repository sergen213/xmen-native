// Texts during play: messages about objectives and hints, and subtitles.
#include "menus/displays.h"
#include "menus/original.h"
#include "world/objectives.h"
#include "zge/memory.h"
#include "zge/text.h"

namespace xmn::menus {
namespace {
constexpr float kFadeTime = 0.3f;
constexpr float kLineWidth = 450;
constexpr uint32_t kCutsceneState = 4, kPauseState = 5;     // of the game
constexpr uint32_t kNewText = 0x40d3f75, kFailedText = 0x69e755, kCompleteText = 0x17cd965, kGoOnText = 0x6153505, kCloseText = 0x9166384;
Slot* on_screen(const char* path) { return find(original::displays().screen.get(), path); }
Ptr<Slot> slot_on_screen(const char* path) { return {guest::to_guest(on_screen(path))}; }
template <uint32_t N> struct Characters { char text[N]; };
}

// ---- messages ---------------------------------------------------------------------------------------------------
MessageDisplay* MessageDisplay::construct(MessageDisplay* d) {
    Display::construct(d);
    d->table = original::kMessageDisplayTable;
    d->input_pause = 115;                                  // the original never sets it and mostly finds 115: input waits that many steps
    d->visible = slot_on_screen("HUD.INFOPOPUP.Visible");
    d->enabled = d->visible->whole() != 0;
    d->text = slot_on_screen("HUD.INFOPOPUP.Popup_Text.text");
    d->prompt = slot_on_screen("HUD.INFOPOPUP.Popup_Prompt.text");
    d->frame = slot_on_screen("HUD.INFOPOPUP.Popup_Frame");
    d->text_box = slot_on_screen("HUD.INFOPOPUP.Popup_Text");
    d->prompt_box = slot_on_screen("HUD.INFOPOPUP.Popup_Prompt");
    d->title = slot_on_screen("HUD.INFOPOPUP.Popup_Title");
    d->font = font_of(original::menu_library(), original::kDisplayFont);
    d->letters = d->letters_per_step = d->start_of_page = 0;
    d->message[0] = 0;
    d->is_done = d->is_last_page = d->hid_ally = d->hid_radar = d->radar_waits = 0;
    d->done = 0;
    return d;
}
MessageDisplay* MessageDisplay::destroy(MessageDisplay* d, uint32_t with_memory) {
    for (Ptr<Slot>* s = &d->text; s <= &d->title; ++s) *s = {};
    d->done = 0;
    return static_cast<MessageDisplay*>(Display::destroy(d, with_memory));
}
void MessageDisplay::restart(uint32_t on) {
    Display::restart(on);
    hid_ally = hid_radar = radar_waits = 0;
}

void cut_incomplete_control(char* t) {
    for (; *t; ++t) {
        if (*t != '#') continue;
        char* const start = t;
        while (*++t != '}') if (!*t) { *start = 0; return; }
    }
}
x87 width_of_letter(uint8_t letter, addr font, float scale, float spacing, int32_t tracking) {
    const world::Local<TextStyle> style;
    const port::Temporary<TextBox> box;
    const port::Temporary<Characters<4>> text;
    const float all = application()->pixels_per_unit[0];
    style->scale[0] = scale * all;
    style->scale[1] = style->scale[2] = 1;
    style->colour = kWhite;
    style->spacing = spacing;
    style->tracking = float(tracking);
    text->text[0] = char(letter);
    measure_text(guest::ptr<const Font>(font), &*style, text->text, &*box, nullptr);
    return (x87(box->right) - box->left) / all;
}
void MessageDisplay::break_lines(char* t) {
    Slot* const part = on_screen("HUD.INFOPOPUP.POPUP_Text");
    const float scale = find(part, "scale.x")->number(), spacing = find(part, "spacing")->number();
    const int32_t tracking = find(part, "tracking")->whole();
    const auto width_of = [&](uint8_t letter) { return width_of_letter(letter, font, scale, spacing, tracking); };
    float width = 0;
    for (int32_t i = 0; t[i];) {
        x87 next;
        if (t[i] == '\n') next = 0;
        else if (t[i] == '#') {                             // a control: "#BTN{Jump}" becomes a picture or a word
            while (t[++i] != '}') if (!t[i]) return;
            next = width_of(' ') * 3 + width;
        } else next = width_of(uint8_t(t[i])) + width;
        width = float(next);
        ++i;
        if (!(next > kLineWidth)) continue;
        while (t[i] != ' ' && t[i] != '\t' && t[i] != '\n' && t[i] != '\r') --i;
        t[i] = '\n';
        width = 0;
    }
}
void MessageDisplay::fit_frame(const char* t) {
    struct Fit { float place, height; };
    constexpr Fit kFits[] = {{325, 128}, {315, 135}, {298, 170}, {278, 220}, {258, 270}, {258, 270}};
    uint32_t lines = stops_game ? 1 : 0;                    // the prompt needs one, too
    for (; *t; ++t) lines += *t == '\n';
    if (lines >= std::size(kFits)) return;
    find(text_box.get(), "Position.y")->set_number(kFits[lines].place);
    find(frame.get(), "Height")->set_number(kFits[lines].height);
}
void MessageDisplay::next_page() {
    constexpr uint32_t kLines = 3;
    if (!is_done && !wants_page) return;
    if (!is_last_page) letters = 0;
    uint32_t end = start_of_page, lines = 0;
    for (; message[end]; ++end) if (message[end] == '\n' && ++lines >= kLines) break;
    if (end >= zge::text_length(message)) {
        zge::copy_part(page, message + start_of_page, zge::text_length(message) - start_of_page);
        is_last_page = 1;
    } else {
        zge::copy_part(page, message + start_of_page, end - start_of_page);
        cut_incomplete_control(page);
        start_of_page = end + 1;
    }
    is_done = wants_page = 0;
}
uint32_t MessageDisplay::finish_page() {
    if (letters > zge::text_length(page)) input_pause = 5, is_done = 1;
    return is_last_page && is_done;
}
void MessageDisplay::show_message(const char* words, uint32_t stops, uint32_t time, addr when_done, uint32_t kind, uint32_t centred) {
    text->set_text(original::kNoText);
    prompt->set_text(original::kNoText);
    find(text_box.get(), "Position.y")->set_number(315);
    find(frame.get(), "Height")->set_number(135);
    time_left_of_text = float(x87(time));
    done = when_done;
    letters = 0;
    letters_per_step = 2;
    stops_game = uint8_t(stops);
    start_of_page = 0;
    is_done = is_last_page = 0;
    wants_page = 1;
    is_centred = centred;
    const Colour colour = kind == NewObjective ? Colour{0x3c, 0x5f, 0xa0, 0xff} : kind == FailedObjective ? Colour{0xa0, 0x3c, 0x3c, 0xff}
                        : kind == CompleteObjective ? Colour{0x3c, 0xa0, 0x3c, 0xff} : Colour{0xa0, 0xa0, 0xa0, 0xff};
    find(frame.get(), "Color")->set_colour(colour);
    const char* const heading = kind == NewObjective ? zge::text(kNewText) : kind == FailedObjective ? zge::text(kFailedText) : kind == CompleteObjective ? zge::text(kCompleteText) : "";
    zge::append_text(zge::copy_text(message, heading), words);
    break_lines(message);
    on_screen("HUD.INFOPOPUP.POPUP_Text.alignment")->set(centred != 0);
    on_screen("HUD.INFOPOPUP.POPUP_Text.Position.x")->set(centred ? 300 : 69);
    // It takes the place of the ally and of the radar.
    const Displays& d = original::displays();
    hid_ally = d.ally->asks_shown() || hid_ally;
    if (hid_ally) d.ally->call_show(0);
    hid_radar = d.radar->asks_shown() || hid_radar || radar_waits;
    if (hid_radar) {
        d.radar->call_show(0);
        radar_waits = 0;
    }
    if (stops_game) next_page();
    fit_frame(stops_game ? page : message);
    fade_in(kFadeTime);
}
void MessageDisplay::update() {
    if (original::state_of_game() == kPauseState) return;
    Display::update();
    if (fade != Fade::None) for (const Ptr<Slot>& part : {frame, text_box, prompt_box, title}) fade_colour_of(part.get());
    prompt->set_text(original::kNoText);
    if (--input_pause < 0) input_pause = 0;
    const port::Temporary<Characters<kMostLetters + 1>> shown_part;
    const auto show_more_of = [&](const char* whole) {
        letters += letters_per_step;
        if (letters > kMostLetters) letters = kMostLetters;
        if (stops_game && !wants_page) next_page();
        zge::copy_part(shown_part->text, whole, letters);
        cut_incomplete_control(shown_part->text);
    };
    if (stops_game) {
        if (!zge::text_length(message) || !asks_enabled()) return;
        show_more_of(page);
        if (letters > zge::text_length(page)) {
            prompt->set_text(world::with_controls(zge::text(is_last_page ? kCloseText : kGoOnText)));
            if (player_accepts()) is_done = 1, input_pause = 5;
        } else if (player_accepts() && !is_done && !input_pause) letters = kMostLetters;
        text->set_text(shown_part->text);
        return;
    }
    const x87 left = x87(time_left_of_text) - 33.3f;
    time_left_of_text = float(left);
    if (left < 0 && asks_enabled() && is_done && fade == Fade::None) {
        is_done = 0;
        fade_out(kFadeTime);
    }
    if (!zge::text_length(message) || !asks_enabled() || is_done) return;
    show_more_of(message);
    text->set_text(shown_part->text);
    if (letters > zge::text_length(message)) is_done = 1;
}
void MessageDisplay::closed() {
    const Displays& d = original::displays();
    if (hid_ally) d.ally->call_show(1);
    if (hid_radar) {
        if (static_cast<const world::ObjectiveManager*>(world::original::objective_manager())->texts.count) radar_waits = 1; // the next text follows
        else d.radar->call_show(1);
    }
    if (done) zge::Callback<void()>{done}();
}

// ---- subtitles --------------------------------------------------------------------------------------------------
namespace {
bool wanted(bool in_profile) { return options().subtitles == Subtitles::AsInProfile ? in_profile : options().subtitles == Subtitles::On; }
}
SubtitleDisplay* SubtitleDisplay::construct(SubtitleDisplay* d) {
    Display::construct(d);
    d->table = original::kSubtitleDisplayTable;
    d->visible = slot_on_screen("HUD.SUBTITLES.Visible");
    d->enabled = d->visible->whole() != 0;
    d->text = slot_on_screen("HUD.SUBTITLES.SUB_TEXT.text");
    d->background = slot_on_screen("HUD.SUBTITLES.SUB_BG");
    d->text_box = slot_on_screen("HUD.SUBTITLES.SUB_TEXT");
    d->film_text = {guest::to_guest(find(root(), "PauseMenu.Subtitle.text"))};
    d->only_cleared = 0;
    return d;
}
SubtitleDisplay* SubtitleDisplay::destroy(SubtitleDisplay* d, uint32_t with_memory) {
    d->text = d->film_text = d->background = d->text_box = {};
    return static_cast<SubtitleDisplay*>(Display::destroy(d, with_memory));
}
void SubtitleDisplay::set_text(const char* t) {
    if (original::state_of_game() == kCutsceneState) {
        if (!wanted(original::shows_film_subtitles())) return;
        film_text->set_text(t);
        text->set_text(original::kNoText);
        return;
    }
    text->set_text(t);
    film_text->set_text(original::kNoText);
    fade_in(kFadeTime);
}
void SubtitleDisplay::clear_text() {
    film_text->set_text(original::kNoText);
    if (*text->text()) fade_out(kFadeTime);
}
void SubtitleDisplay::update() {
    Display::update();
    if (original::state_of_game() != kCutsceneState) {      // what a film has left goes on in the game
        const port::Temporary<Characters<1000>> rest;
        zge::copy_text(rest->text, film_text->text());
        if (*rest->text) {
            film_text->set_text(original::kNoText);
            set_text(rest->text);
        }
    }
    if (fade != Fade::None) for (const Ptr<Slot>& part : {background, text_box}) fade_colour_of(part.get());
    if (wanted(original::shows_game_subtitles())) return;
    set_alpha_of_colour(background.get(), 0);
    set_alpha_of_colour(text_box.get(), 0);
}
} // namespace xmn::menus
