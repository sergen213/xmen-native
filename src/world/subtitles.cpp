#include "world/loaders.h"
#include "world/subtitles.h"
#include "zge/string.h"
#include "zge/text.h"
#include "zge/text_table.h"
#include <algorithm>

namespace xmn::world {
namespace {
namespace old = original;
using zge::Link, zge::name_hash;
constexpr uint32_t kLines = 8;
constexpr float kNoTime = 3.40282347e+38f;                 // display: until the sound has ended
Link& active() { return old::active_subtitles(); }
Link& unused() { return old::unused_subtitles(); }
SubtitleLine* line_at(Link* link) { return reinterpret_cast<SubtitleLine*>(reinterpret_cast<char*>(link) - offsetof(SubtitleLine, link)); }
bool is_empty(Link& ring) { return ring.next.get() == &ring; }
void put_last(Link& ring, SubtitleLine* line) {
    line->link.previous = ring.previous;
    line->link.next = to_ptr(&ring);
    ring.previous->next = to_ptr(&line->link);
    ring.previous = to_ptr(&line->link);
}
void take_out(SubtitleLine* line) {
    line->link.next->previous = line->link.previous;
    line->link.previous->next = line->link.next;
    line->link = {};
}
void hide() {
    if (addr const display = old::subtitle_display()) old::hide_subtitle(display);
    old::subtitle_is_shown() = 0;
}
bool is_on_screen(const SubtitleLine* line) { return line->state == SubtitleLine::Shown || line->state == SubtitleLine::Fades; }
}
const char* next_word(const char* p, Ptr<const char>* end) {
    const char* start = p;
    bool is_inside = false;
    for (;; ++p) {
        switch (*p) {
        case 0:
            if (!is_inside) *end = to_ptr(start = p);
            return start;
        case '\r':
            ++p;
            if (*p == '\n') ++p;                           // and one letter more, below: so it was
            [[fallthrough]];
        case ' ': case '\t': case '\n': case '\f':
            if (is_inside) return start;
            break;
        default:
            if (!is_inside) start = p;
            is_inside = true;
            *end = to_ptr(p + 1);
        }
    }
}
void make_subtitle_lines() { for (uint32_t i = 0; i < kLines; ++i) put_last(unused(), &old::subtitle_lines()[i]); }
void forget_subtitle_lines() { for (Link* ring : {&unused(), &active()}) ring->next = ring->previous = to_ptr(ring); }
SubtitleStyle* find_style(SubtitleStyle* styles, uint32_t count, const uint32_t* name) {
    SubtitleStyle* const end = styles + count;
    SubtitleStyle* const s = std::lower_bound(styles, end, *name, [](const SubtitleStyle& a, uint32_t b) { return a.name < b; });
    return s != end && s->name == *name ? s : nullptr;
}
void sort_styles(SubtitleStyle* styles, uint32_t first, uint32_t end) {
    if (end > first + 1) std::sort(styles + first, styles + end, [](const SubtitleStyle& a, const SubtitleStyle& b) { return a.name < b.name; });
}
void SubtitleLine::leave(SubtitleLine* line, uint32_t stays_active) {
    take_out(line);
    if (stays_active) return put_last(active(), line);
    if (is_on_screen(line)) hide();
    put_last(unused(), line);
}
void update_subtitles(float dt) {
    if (!old::subtitles_are_on()) return;
    for (Link *link = active().next.get(), *next; link != &active(); link = next) {
        next = link->next.get();
        SubtitleLine* const line = line_at(link);
        const float limits[] = {line->style.delay, line->style.display, line->style.release};
        if (!(line->time < limits[line->state - 1])) {
            switch (line->state) {
            case SubtitleLine::Waits:
                if (old::subtitle_is_shown()) break;
                old::show_subtitle(old::subtitle_display(), line);
                line->state = SubtitleLine::Shown;
                old::subtitle_is_shown() = 1;
                line->time = 0;
                break;
            case SubtitleLine::Shown:
                line->state = SubtitleLine::Fades;
                line->time = 0;
                break;
            case SubtitleLine::Fades:
                hide();
                SubtitleLine::leave(line, 0);
                break;
            }
        }
        line->time = dt + x87(line->time);
    }
}
void say_subtitle(uint32_t name, uint32_t begins) {
    if (!begins) {
        for (Link* link = active().next.get(); link != &active(); link = link->next.get()) {
            SubtitleLine* const line = line_at(link);
            if (line->name != name || line->style.display != kNoTime) continue;
            if (line->state == SubtitleLine::Shown) {
                line->time = 0;
                line->state = SubtitleLine::Fades;
            } else line->style.display = line->by_words;
        }
        return;
    }
    constexpr float kSecondsOfWord = 0.342857152f;
    const char* rest = zge::text(name);
    if (!rest || !*rest) return;
    uint32_t count = 0;
    do {
        if (is_empty(unused())) return;
        int32_t words = 0;
        const char* const start = rest;
        Ptr<const char> behind = to_ptr(rest);
        const char* word = next_word(start, &behind);
        while (*behind && behind.get() - start <= int32_t(SubtitleLine::kLetters)) {
            ++words;
            word = next_word(behind.get(), &behind);
        }
        const char* const end = behind.get();
        if (end - start <= int32_t(SubtitleLine::kLetters)) word = end; // else the last word belongs to the next line
        SubtitleLine* const line = line_at(unused().next.get());
        const uint32_t length = uint32_t(word - start);
        old::copy_some_text(line->letters, start, std::min(length, SubtitleLine::kLetters));
        line->letters[length] = 0;
        line->name = name;
        const auto styles = uint32_t(old::subtitle_style_count());
        const SubtitleStyle* const style = styles ? find_style(old::subtitle_styles(), styles, &name) : nullptr;
        line->style = style ? *style : *old::usual_subtitle_style();
        const x87 by_words = std::max(x87(1), words * x87(kSecondsOfWord));
        const bool is_whole = !*end && !count;
        line->by_words = by_words;
        if (!((is_whole || line->style.display != kNoTime) && by_words < line->style.display)) line->style.display = by_words;
        line->time = 0;
        line->state = SubtitleLine::Waits;
        take_out(line);
        put_last(active(), line);
        ++count;
        rest = word;
    } while (*rest);
}
void end_subtitles() {
    while (!is_empty(active())) {
        SubtitleLine* const line = line_at(active().next.get());
        take_out(line);
        if (is_on_screen(line)) hide();
        put_last(unused(), line);
    }
    old::subtitles_are_on() = 1;
}
void reset_subtitles() {
    end_subtitles();
    old::subtitle_style_count() = 0;
    old::subtitles_are_on() = 1;
}
uint8_t read_subtitle_style(zge::XmlScope*, zge::XmlDocument* xml, void*, uint32_t) {
    SubtitleStyle& style = old::subtitle_styles()[old::subtitle_style_count()];
    style = *old::usual_subtitle_style();
    const auto read = [xml](const char* name, auto use) {
        Local<zge::String> text;
        xml->attribute(&*text, name);
        if (text->length >= 1) use(text->text.get());
        text->destroy();
    };
    const auto number = [&read](const char* name, float& to) { read(name, [&to](const char* text) { to = float(old::to_double(text)); }); };
    read("name", [&style](const char* text) { style.name = name_hash(0, text); });
    number("delayTime", style.delay);
    number("displayTime", style.display);
    number("releaseTime", style.release);
    if (style.name) ++old::subtitle_style_count();
    return 1;
}
void create_subtitle_loader() {
    auto* const s = guest::ptr<zge::XmlScope>(allocate_scope(sizeof(zge::XmlScope)));
    if (s) {
        s->table = old::kScopeTable;
        s->tag = name_hash(0, "SUBTITLE");
        s->flags &= ~Loader::IsKnown;
        guest::ptr<zge::XmlScopes>(old::xml_loader())->add(s);
        s->table = old::kSubtitleLoaderTable;
    }
    old::subtitle_loader() = guest::to_guest(s);
}
void delete_subtitle_loader() {
    if (const addr s = old::subtitle_loader()) port::virtual_call<void>(guest::ptr(s), 0, 1);
    old::subtitle_loader() = 0;
    sort_styles(old::subtitle_styles(), 0, uint32_t(old::subtitle_style_count()));
}
} // namespace xmn::world
