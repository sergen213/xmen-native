#include "zge/chunk_file.h"
#include "world/loading_screen.h"
#include "world/pads.h"
#include "zge/screen.h"
#include "zge/text.h"
#include "zge/text_table.h"
#include <algorithm>
#include <cstdio>

namespace xmn::world {
namespace {
namespace old = original;
constexpr uint32_t kHints = 10;
void* screen_property(const char* path) { return old::gui_property(old::screen_gui(), path); }
struct HintText { char letters[0x400]; };
void show_hint(LoadingScreen* s, uint32_t name) {
    Local<HintText> text;
    zge::copy_text(text->letters, zge::text(name));
    port::virtual_call<void>(old::gui_property(guest::ptr<Gui>(s->gui), text::kHintText), 6, &*text);
}
// General hints alternate with one that stays the same: until 8 seconds before the end.
void change_hint(LoadingScreen* s, uint32_t time) {
    uint8_t& is_changed = old::hint_is_changed();
    if (s->length - time < 8000) {
        is_changed = 1;
        return;
    }
    if (time > 20000) {
        if (is_changed) return;
        is_changed = 1;
        show_hint(s, choose_hint(0));
    } else if (time > 10000 && time < 15000) {
        if (is_changed) return;
        is_changed = 1;
        for (uint32_t i = 0; i < kHints; ++i) {
            const uint32_t hint = choose_hint(int32_t(i));
            if (hint == old::last_hint()) continue;
            old::last_hint() = hint;
            break;
        }
        show_hint(s, old::last_hint());
    } else if (time > 15000 && time < 20000) is_changed = 0;
}
}
LoadingScreen* LoadingScreen::construct(LoadingScreen* s) {
    old::construct_gui_root(s);
    s->gui = 0;
    return s;
}
void LoadingScreen::destruct(LoadingScreen* s) { old::destruct_gui_root(s); }
int LoadingScreen::end(LoadingScreen* s) {
    xmn::zge::set_progress(0, 0, 0);
    if (s->gui) {
        port::virtual_call<void>(guest::ptr(s->gui), 0, 1);
        old::destruct_gui_root(s);
        s->gui = 0;
    }
    old::screen()->width = old::usual_screen_width();
    old::screen()->height = old::usual_screen_height();
    old::loading_is_shown() = 0;
    return 1;
}
uint8_t is_loading() { return old::loading_is_shown(); }
int32_t loading_clock(uint32_t restarts) {
    struct Counter { uint32_t low, high; };
    port::Temporary<Counter> counter;
    port::Original<int(Counter*)>{"xmen", old::query_counter(), port::Convention::Stdcall}(&*counter);
    const auto now = std::bit_cast<uint64_t>(*counter);
    uint64_t& start = old::loading_start();
    if (restarts) start = now;
    return int32_t(float(x87(now - start) * 1000.0f / x87(old::counter_frequency())));
}
uint32_t hint_hero(uint32_t level) {
    enum : uint8_t { Wolverine = 0, Nightcrawler = 2, Iceman = 7, None = 9 };
    static constexpr uint8_t W = Wolverine, N = Nightcrawler, I = Iceman;
    static constexpr uint8_t kHeroes[] = {N, N, N, N, W, W, W, W, N, N, I, I, I, I, N, W, I, N, N, W, W, I, I, I, W, W, W, W, W, I, W};
    return level - 1 < std::size(kHeroes) ? kHeroes[level - 1] : uint32_t(None);
}
void name_hints() {
    struct Group { uint32_t* names; const char* hero; };
    for (const auto& [names, hero] : {Group{old::general_hints(), "General"}, {old::iceman_hints(), "Iceman"}, {old::wolverine_hints(), "Wolverine"}, {old::nightcrawler_hints(), "Nightcrawler"}})
        for (uint32_t i = 0; i < kHints; ++i) {
            char name[0x40];
            std::snprintf(name, sizeof name, "KSTR_Frontend_Hint_%s%u", hero, i + 1);
            names[i] = zge::name_hash(0, name);
        }
}
uint32_t choose_hint(int32_t number) {
    const int32_t seed = loading_clock(0) + number * 1000;
    const uint32_t before = zge::random_state();
    zge::set_random_state(uint32_t(seed));
    const uint32_t random = next_random();
    zge::set_random_state(before);                         // the game's own numbers go on as if nothing had been
    const uint32_t* hints = old::general_hints();
    if (random % 20 >= kHints) switch (hint_hero(old::level_kind())) {
    case 0: hints = old::wolverine_hints(); break;
    case 2: hints = old::nightcrawler_hints(); break;
    case 7: hints = old::iceman_hints(); break;
    }
    return hints[random % kHints];
}
void LoadingScreen::show(LoadingScreen* s, uint32_t is_done, uint32_t seldom) {
    constexpr float kStep = 0.0166999996f;
    if (!s->length) return;
    const uint32_t time = is_done ? s->length : uint32_t(loading_clock(0)) - s->start;
    if (seldom && time - s->last < 400) return;
    s->last = time;
    update_pads(kStep);
    float part = x87(time) / x87(s->length);
    if (s->has_hints) change_hint(s, time);
    if (part > 1) part = 1;
    const int32_t width = int32_t(float(x87(uint32_t(s->bar_width)) * part));
    port::virtual_call<void>(screen_property(text::kLoadingBarWidth), 2, width);
    zge::draw_single_picture(old::kDrawGui, guest::to_guest(old::screen_gui()));
}
LoadingOptions& loading_options() {
    static LoadingOptions options;
    return options;
}
int LoadingScreen::begin(LoadingScreen* s, const char* file, const char*, uint32_t milliseconds, uint32_t has_hints, uint32_t takes_time_of_level) {
    loading_options().has_begun = true;
    old::screen()->width = old::usual_screen_width();
    old::screen()->height = old::usual_screen_height();
    old::begin_gui_pictures();
    s->has_hints = uint8_t(has_hints);
    old::loading_is_shown() = 1;
    old::hint_is_changed() = 0;
    if (file) {
        old::begin_gui_pictures();
        s->gui = old::load_gui(old::screen(), s, old::gui_pack(), file);
        old::end_gui_pictures();
    }
    old::end_gui_pictures();
    const auto property = [s](const char* path) { return old::gui_property(guest::ptr<Gui>(s->gui), path); };
    const auto show = [&property](const char* path, uint32_t on) { port::virtual_call<void>(property(path), 2, on); };
    if (old::picture_is_wide()) {
        const float x = port::virtual_call<float>(property(text::kPositionX), 11);
        port::virtual_call<void>(property(text::kPositionX), 3, float(x + x87(loading_options().shift)));
    }
    if (milliseconds) {
        s->start = s->last = uint32_t(loading_clock(0));
        s->bar_width = port::virtual_call<int32_t>(screen_property(text::kBarMostWidth), 10);
        port::virtual_call<void>(screen_property(text::kLoadingBarWidth), 2, 0);
        zge::draw_single_picture(old::kDrawGui, guest::to_guest(old::screen_gui()));
    }
    name_hints();
    old::last_hint() = choose_hint(0);
    const auto time_of_level = [](float old::LoadingTime::*which) {
        constexpr float kUsual = 20;
        const auto all = old::loading_times();
        const auto it = std::ranges::find(all, old::level_kind(), &old::LoadingTime::level);
        return uint32_t(int32_t(float((it == all.end() ? kUsual : (*it).*which) * x87(1000))));
    };
    if (s->has_hints) {
        Local<HintText> hint;
        zge::copy_text(hint->letters, zge::text(old::last_hint()));
        s->length = time_of_level(&old::LoadingTime::with_hints);
        show(text::kHintFrameVisible, 0);
        show(text::kHintsVisible, 1);
        void* const words = property(text::kHintText);
        show(text::kHintFrameVisible, 0);
        port::virtual_call<void>(words, 6, &*hint);
    } else {
        s->length = uint8_t(takes_time_of_level) ? time_of_level(&old::LoadingTime::without) : 4000;
        show(text::kHintsVisible, 0);
    }
    show(text::kBarBottomVisible, 1);
    show(text::kBarTopVisible, 1);
    xmn::zge::set_progress(old::kShowLoading, guest::ptr<void>(guest::to_guest(s)), 0);
    return 1;
}
void show_loading(addr, uint32_t, uint32_t, LoadingScreen* s) { LoadingScreen::show(s, 0, 1); }
} // namespace xmn::world
