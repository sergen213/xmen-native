#include "menus/fonts.h"
#include "menus/original_key_page.h"
#include "zge/renderer.h"
#include "zge/shapes.h"
#include "zge/text.h"
#include <algorithm>
#include <cctype>
#include <cstring>

namespace xmn::menus {
using zge::x87;
namespace {
constexpr uint32_t kLetters = 64;
struct Corner { float x, y, z, unset, u, v; Colour colour; uint32_t padding; };
struct Quad { addr material; Ptr<Corner> corners[4]; };
struct Letters {                                            // that are drawn together
    Ptr<TextQuad> instead;
    Quad quads[kLetters];
    uint32_t unknown_504[3];
    Corner corners[kLetters][4];
    uint32_t count, was_command;
    float x, y;                                             // of the next letter, from the place of the text
    addr material;
    uint32_t unknown_2524[7];
    zge::Matrix place;
    uint32_t unknown_2580;
    Ptr<ButtonName> first_name, last_name;
    int32_t names;
    Ptr<Font> buttons;
};
static_assert(offsetof(Letters, corners) == 0x510 && offsetof(Letters, count) == 0x2510 && offsetof(Letters, place) == 0x2540 && offsetof(Letters, buttons) == 0x2590);
static_assert(offsetof(Application, pixels_per_unit) == 0x3d0);
Letters& letters() { return guest::ref<Letters>(original::kCollectedLetters); }
bool ends_line(char c) { return c == '\r' || !c || c == '\n'; }
bool is_command(const char* t) { return t[0] == '#' && t[1]; }
constexpr float kHundredth = 0.01f;
} // namespace

// ---- fonts ------------------------------------------------------------------------------------------------------------------------------
Font* make_font(const void* data) {
    const auto* from = static_cast<const uint8_t*>(data);
    const auto next = [&from]<class T>(T& to) {
        std::memcpy(&to, from, sizeof to);
        from += sizeof to;
    };
    struct { uint8_t height, spare; uint16_t glyphs, pages; } head;
    next(head);
    auto* const f = static_cast<Font*>(zge::engine_heap().allocate(16, uint32_t(sizeof(Font) + head.pages * sizeof(FontPage) + head.glyphs * sizeof(Glyph))));
    f->height = head.height, f->spare = head.spare, f->glyph_count = head.glyphs, f->page_count = head.pages;
    auto* const pages = reinterpret_cast<FontPage*>(f + 1);
    auto* const glyphs = reinterpret_cast<Glyph*>(pages + head.pages);
    f->pages = zge::ptr_to(pages), f->glyphs = zge::ptr_to(glyphs);
    std::ranges::fill(f->by_letter, Ptr<Glyph>{});
    for (FontPage& p : std::span(pages, head.pages)) next(p);
    for (Glyph& g : std::span(glyphs, head.glyphs)) {
        next(g);
        f->by_letter[g.letter] = zge::ptr_to(&g);
    }
    return f;
}
void release_font(Font* f) {
    for (const FontPage& p : std::span(f->pages.get(), f->page_count)) {
        if (!p.material) continue;
        uint16_t& users = guest::ref<uint16_t>(p.material + 6);
        if (!--users) zge::throw_away(guest::ptr(p.material), zge::Thrown::Material);
    }
    zge::engine_heap().release(f);
}
void Font::find_materials() {
    for (FontPage& p : std::span(pages.get(), page_count))
        if (!p.material) p.material = world::original::material_named(zge::name_hash(0, p.name), 0);
}
const Glyph* Font::glyph(uint8_t letter) const {
    if (const Glyph* const g = by_letter[letter].get()) return g;
    // The functions of the C library that the original asks know only the letters of ASCII here.
    const auto is_between = [letter](uint8_t a, uint8_t z) { return letter >= a && letter <= z; };
    constexpr uint8_t kCase = 'a' - 'A';
    const uint8_t upper = is_between('a', 'z') ? letter - kCase : letter;
    if (const Glyph* const g = by_letter[upper].get()) return g;
    return by_letter[is_between('A', 'Z') ? letter + kCase : letter].get();
}
float Font::space() const {
    if (const Glyph* const g = by_letter[' '].get()) return g->width;
    for (const char c : {'a', 'A', '0'})
        if (const Glyph* const g = by_letter[uint8_t(c)].get()) return float(g->width) * 0.75f;
    return float(height) * 0.35f;
}

// ---- buttons in a text ------------------------------------------------------------------------------------------------------------------
void use_button_font(Font* f) { letters().buttons = zge::ptr_to(f); }
void name_button(const char* name, int32_t number) {
    Letters& l = letters();
    auto* const b = static_cast<ButtonName*>(zge::engine_heap().allocate(16, sizeof(ButtonName)));
    *b = {{}, l.last_name, zge::name_hash(0, name), number};
    l.last_name = zge::ptr_to(b);
    if (!l.first_name) l.first_name = l.last_name;
    if (b->previous) b->previous->next = l.last_name;
    ++l.names;
}
namespace {
int32_t end_of_command(const char* command, int32_t at) {   // with the # and the last bracket
    while (command[at] && command[at] != '}') ++at;
    return at + 2;
}
int32_t draw_button(const char* command, TextStyle* s) {
    constexpr int32_t kName = 4, kWithoutColour = 0xd;      // the others are white
    const auto length = int32_t(std::strcspn(command + kName, "}"));
    char name[0x20];
    std::snprintf(name, sizeof name, "%.*s", int(length), command + kName);
    const uint32_t wanted = zge::name_hash(0, name);
    const ButtonName* b = letters().first_name.get();
    while (b && b->name != wanted) b = b->next.get();
    if (!b) return 0;
    if (const Font* const font = letters().buttons.get()) {
        const TextStyle before = *s;
        if (b->number < kWithoutColour) s->colour.red = s->colour.green = s->colour.blue = 0xff;
        s->scale_w = 0;
        s->scale[0] = s->scale[1] = s->scale[2] = 1;
        auto* const g = const_cast<Glyph*>(font->glyph(uint8_t('a' + b->number)));
        g->y = 0;
        add_letter(font, font->space() * application()->pixels_per_unit[0], s, g);
        s->colour = before.colour;
        std::ranges::copy(before.scale, s->scale);
    }
    return length + kName + 2;
}
} // namespace
int32_t obey(const char* command, TextStyle* s, bool changes_style) {
    const auto starts = [command](const char* with) { return std::strncmp(command, with, std::strlen(with)) == 0; };
    if (starts("BTN{")) return draw_button(command, s);
    for (const char* const kind : {"RGBA{", "RGB{"}) {
        if (!starts(kind)) continue;
        const auto length = int32_t(std::strlen(kind));
        const uint32_t numbers = kind[3] == 'A' ? 4 : 3;
        uint8_t parts[] = {0, 0, 0, s->colour.alpha};
        const char* from = command + length;
        int32_t v = 0;
        for (uint32_t i = 0; i < numbers; ++i) {
            from = read_whole(from, &v);
            parts[i] = uint8_t(v);
        }
        if (changes_style) s->colour = {parts[0], parts[1], parts[2], parts[3]};
        return end_of_command(command, length);
    }
    if (!starts("SCALE{")) return 0;
    constexpr int32_t kNumbers = 6;
    float parts[4];
    const char* from = command + kNumbers;
    float v = 0;
    for (float& p : parts) {
        from = read_number(from, &v);
        p = v;
    }
    if (changes_style) {
        std::copy_n(parts, 3, s->scale);
        s->scale_w = std::bit_cast<uint32_t>(parts[3]);
    }
    return end_of_command(command, kNumbers);
}

// ---- measuring --------------------------------------------------------------------------------------------------------------------------
int32_t measure_text(const Font* f, const TextStyle* style, const char* t, TextBox* box, int32_t* widths) {
    if (!t) return 0;
    TextStyle s = *style;
    const float space = f->space(), tracking = s.tracking * kHundredth;
    const bool is_monospaced = (style->flags & TextStyle::Monospaced) != 0;
    *box = {};
    int32_t count = 0;
    uint32_t lines = 0;
    float width = 0;
    for (;; ++t) {
        if (!ends_line(*t)) {
            if (is_command(t)) {
                t += obey(t + 1, &s, true);
                if (ends_line(*t)) {
                    --t;                                    // look at it again
                    continue;
                }
            }
            if (const Glyph* const g = f->glyph(uint8_t(*t))) {
                ++count;
                width = is_monospaced ? float(f->height) * tracking + width : space * tracking + float(g->width) + width;
            } else if (*t == ' ') width = is_monospaced ? float(f->height) * tracking + width : (tracking + 1) * space + width;
            else if (const Glyph* const other = f->by_letter['|'].get()) width = float(other->width) + width;
            continue;
        }
        if (width > box->right) box->right = width;
        if (widths) widths[lines] = int32_t(width);
        ++lines;
        width = 0;
        if (t[0] == '\r' && t[1] == '\n') ++t;
        if (!*t) break;
    }
    if (widths) widths[lines] = -1;
    const x87 high = uint32_t(f->height) * lines;
    switch (s.alignment & TextStyle::Along) {
    case TextStyle::FromTop:
        box->top = s.y;
        box->bottom = float(high * s.scale[1] * s.spacing + s.y);
        break;
    case TextStyle::Middle:
        box->top = float(s.y - high * s.scale[1] * s.spacing * 0.5f);
        box->bottom = float(high * s.scale[1] * s.spacing * 0.5f + s.y);
        break;
    case TextStyle::FromBottom:
        box->bottom = s.y;
        box->top = float(s.y - high * s.scale[1] * s.spacing);
        break;
    default: break;
    }
    switch (s.alignment & TextStyle::Across) {
    case TextStyle::FromLeft:
        box->left = s.x;
        box->right = box->right * s.scale[0] + s.x;
        break;
        case TextStyle::Centred: {
            const int32_t whole_half = int32_t(box->right * s.scale[0]) / 2;
            const auto half = float(whole_half);
        box->left = s.x - half;
        box->right = half + s.x;
        break;
    }
    case TextStyle::FromRight:
        box->left = s.x - box->right * s.scale[0];
        box->right = s.x;
        break;
    default: break;
    }
    return count;
}

// ---- drawing ----------------------------------------------------------------------------------------------------------------------------
void draw_letters() {
    Letters& l = letters();
    constexpr uint32_t kHow = 0xa000004;
    if (l.count || l.was_command) zge::draw_quads(&l.place, kHow, reinterpret_cast<zge::QuadShape*>(l.quads), l.count);
    l.count = 0;
    l.was_command = 0;
}
void add_letter(const Font* f, float space, const TextStyle* s, const Glyph* g) {
    Letters& l = letters();
    const FontPage& page = f->pages.get()[g->page];
    const float tracking = s->tracking * kHundredth;
    if (!l.instead) {
        if (page.material != l.material || l.count == kLetters) {
            draw_letters();
            l.material = page.material;
        }
        Quad& q = l.quads[l.count];
        for (uint32_t i = 0; i < 4; ++i) q.corners[i] = zge::ptr_to(&l.corners[l.count][3 - i]);
        q.material = page.material;
    }
    const bool is_monospaced = (s->flags & TextStyle::Monospaced) != 0;
    const float shift = is_monospaced ? float(int32_t(f->height) - g->width) * s->scale[0] * 0.5f : 0;
    constexpr float kHalf = 0.5f;
    const float left = l.x + shift - kHalf, right = float(g->width) * s->scale[0] + l.x + shift - kHalf;
    const float top = float(g->y) * s->scale[1] + l.y - kHalf, bottom = (float(g->y) + float(g->height)) * s->scale[1] + l.y - kHalf;
    const float across = 1 / float(page.width), down = 1 / float(page.height);
    const float u0 = float(g->u) * across, u1 = float(g->u + g->width) * across, v0 = float(g->v) * down, v1 = float(g->v + g->height) * down;
    Corner (&c)[4] = l.corners[l.count];
    const float xs[] = {left, right, right, left}, ys[] = {top, top, bottom, bottom}, us[] = {u0, u1, u1, u0}, vs[] = {v0, v0, v1, v1};
    for (uint32_t i = 0; i < 4; ++i) c[i].x = xs[i], c[i].y = ys[i], c[i].z = 0, c[i].u = us[i], c[i].v = vs[i], c[i].colour = s->colour;
    if (TextQuad* const q = l.instead.get()) {
        q->material = page.material;
        for (uint32_t i = 0; i < 4; ++i) q->corners[i].x = xs[i], q->corners[i].y = ys[i], q->corners[i].z = 0, q->u[i] = us[i], q->v[i] = vs[i];
        q->colour = s->colour;
        l.instead = zge::ptr_to(q + 1);
    } else ++l.count;
    l.x = (is_monospaced ? float(f->height) * tracking : tracking * space + float(g->width)) * s->scale[0] + l.x;
}
namespace {
// The mouse can press the names of the keys that stand below a page.
void note_place_of_prompt(const char* text, const TextBox& box) {
    namespace old = keys::original;
    struct Prompt { const char *key, *text; keys::Area* area; };
    const auto look = [&](std::initializer_list<Prompt> all, bool is_low) {
        const float limit = float(old::window_height()) * 0.75f;
        for (const Prompt& p : all) {
            if (std::strcmp(text, input::platform_text(p.key)) != 0 && std::strcmp(text, p.text) != 0) continue;
            if (!(is_low ? box.top > limit : limit > box.top)) continue;
            constexpr float kEdge = 7;
            keys::Area& a = *p.area;
            const auto before = [](float v) { return int32_t(v) - int32_t(kEdge); };
            if (float(a.left) > box.left + kEdge) a.left = before(box.left);
            if (box.right - kEdge > float(a.right)) a.right = before(box.right);
            if (float(a.top) > box.top + kEdge) a.top = before(box.top);
            if (box.bottom - kEdge > float(a.bottom)) a.bottom = before(box.bottom);
            return;
        }
    };
    constexpr const char *kEscape = "ESC_KEY", *kReturn = "RETURN_KEY";
    switch (old::mode_of_main_program()) {
    case 1: return look({{kEscape, "CONTINUE", &old::pause_areas().all[4]}, {kReturn, "SELECT", &old::pause_areas().all[5]}}, true);
    case 2: return look({{kEscape, "BACK", &old::more_pause_areas().all[4]}, {kReturn, "SELECT", &old::more_pause_areas().all[5]}}, true);
    case 3: return look({{kEscape, "CANCEL", &old::areas_11().all[9]}, {kReturn, "CONFIRM", &old::areas_11().all[10]}}, true);
    case 4: return look({{kEscape, "BACK", &old::options_areas().all[0]}}, true);
    case 5: return look({{kEscape, "CANCEL", &old::options_areas().all[7]}, {kReturn, "CONFIRM", &old::options_areas().all[8]}}, true);
    case 6: return look({{kEscape, "CANCEL", &old::areas_8().all[6]}, {kReturn, "CONFIRM", &old::areas_8().all[7]}}, true);
    case 7: return look({{kReturn, "Yes", &old::areas_after_11()[0]}, {kEscape, "No", &old::areas_after_11()[1]}}, false);
    case 8: return look({{kReturn, "Yes", &old::areas_after_8()[0]}, {kEscape, "No", &old::areas_after_8()[1]}}, false);
    default: return;
    }
}
} // namespace
void draw_text(Font* f, TextStyle* s, const char* text, Ptr<TextQuad>* instead) {
    const float space = application()->pixels_per_unit[0] * f->space(), tracking = s->tracking * kHundredth;
    if (!text) return;
    Letters& l = letters();
    l.x = l.y = 0;
    l.count = l.was_command = 0;
    l.instead = {};
    f->find_materials();
    int32_t* const widths = original::widths_of_lines();
    TextBox box{};
    const int32_t count = measure_text(f, s, text, &box, widths);
    note_place_of_prompt(text, box);
    s->width = box.right - box.left;
    s->height = box.bottom - box.top;
    l.count = l.was_command = 0;
    if (instead) {
        constexpr uint32_t kLine = 0x801;
        l.instead = zge::ptr_to(static_cast<TextQuad*>(world::original::allocate_with_line(uint32_t(count + 1) * sizeof(TextQuad), kLine, original::kTextSource)));
        *instead = l.instead;
    }
    l.place = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    zge::turn_axes_z(&l.place, &l.place, int16_t(int32_t(s->angle * 182.044448853f)));
    l.place.row[3].x = s->x, l.place.row[3].y = s->y, l.place.row[3].z = s->z;
    uint32_t lines = 0;
    while (widths[lines] >= 0) ++lines;
    const x87 high = x87(uint32_t(f->height) * lines) * s->spacing * s->scale[1];
    if (const uint32_t along = s->alignment & TextStyle::Along; along == TextStyle::FromTop) l.y = 0;
    else if (along == TextStyle::Middle) l.y = float(-(high * 0.5f));
    else if (along == TextStyle::FromBottom) l.y = float(-high);

    const auto is_monospaced = [s] { return (s->flags & TextStyle::Monospaced) != 0; };
    const char* t = text;
    for (const int32_t* width = widths; *width >= 0; ++width) {
        if (const uint32_t across = s->alignment & TextStyle::Across; across == TextStyle::FromLeft) l.x = 0;
        else if (across == TextStyle::Centred) l.x = 0 - float(*width) * s->scale[0] * 0.5f;
        else if (across == TextStyle::FromRight) l.x = 0 - float(*width) * s->scale[0];
        while (*t) {
            if (*t == ' ' && (t == text || t[-1] == '\r')) ++t;
            if (is_command(t)) {
                const int32_t taken = obey(t + 1, s, true);
                t += taken;
                l.was_command = taken != 0;
                if (!*t) break;
            }
            if (*t == '\r' || *t == '\n') {
                t += t[0] == '\r' && t[1] == '\n' ? 2 : 1;
                break;
            }
            const Glyph* g = f->glyph(uint8_t(*t));
            if (!g && *t == ' ')
                l.x = is_monospaced() ? float(f->height) * tracking * s->scale[0] + l.x : (tracking + 1) * f->space() * s->scale[0] + l.x;
            else if (!g) g = f->by_letter['|'].get();
            if (g) add_letter(f, space, s, g);
            ++t;
        }
        l.y = float(int32_t(float(f->height) * s->spacing * s->scale[1])) + l.y;
    }
    constexpr addr kEnd = ~0u;
    if (l.instead) l.instead->material = kEnd;
    else draw_letters();
}
void draw_lines_of_text(const char* text, Font* f, TextStyle* style, float width, float height, int32_t first_line, int32_t* lines, bool draws) {
    if (!text || !*text) return;
    constexpr size_t kRoom = 0x2000;
    char copy[kRoom];
    std::strncpy(copy, text, kRoom - 2);
    copy[kRoom - 1] = 0;
    copy[kRoom - 2] = 0;
    TextStyle s = *style;
    const float unit = application()->pixels_per_unit[0], space = unit * f->space(), tracking = s.tracking * kHundredth;
    const bool is_free = 0 > height, is_monospaced = (style->flags & TextStyle::Monospaced) != 0;
    // gap: where the line can be broken. Before the first word that is at a blank: the original has no place there and writes through
    // address 0 when a text begins with blanks that do not fit in its box.
    char *start = copy, *line = copy, *gap = copy, *t = copy;
    bool has_word = false;
    int32_t count = 0;
    float used = 0;
    // One more line ends. What does not fit in the height is cut off at `end`.
    const auto count_line = [&](char* end) {
        if (count >= first_line) {
            if (count == first_line) start = line;
            if (!is_free) {
                const float step = style->spacing * style->scale[1] * float(f->height);
                height = height - float(int32_t(step));
                if (step > height) *end = 0;
            }
        }
        ++count;
    };
    for (;;) {
        if (is_command(t)) t += obey(t + 1, &s, true);
        if (ends_line(*t)) {
            count_line(t);
            used = 0;
            if (t[0] == '\r' && t[1] == '\n') ++t;
            if (!*t) break;
            line = ++t;
            continue;
        }
        if (*t == '\t' || *t == ' ') {
            used = (is_monospaced ? float(f->height) * tracking : (tracking + 1) * space) + used;
            if (!has_word) gap = t;
            if (used > width) {
                *t = '\r';
                count_line(t);
                line = ++gap;
                used = 0;
                if (*gap == '#') gap += obey(gap + 1, &s, false);
            }
            ++t;
            continue;
        }
        float word = 0;
        do {
            if (*t == '\n' || *t == '\t' || !*t || *t == ' ') break;
            if (*t == '#')
                if (const int32_t taken = obey(t + 1, &s, false)) {
                    t += taken;
                    continue;
                }
            if (const Glyph* const g = f->glyph(uint8_t(*t))) word = (is_monospaced ? float(f->height) * unit * tracking : float(g->width) * unit + tracking * space) + word;
            ++t;
        } while (*t != '\r');
        if (width >= word) {
            if (width >= word + used) used = word + used;
            else {
                *gap = '\r';
                count_line(gap);
                line = ++gap;
                used = word;
            }
        } else {
            if (used != 0) {
                *gap = '\r';
                count_line(t);
                line = ++gap;
            }
            used = width;                                   // the next word starts a new line
        }
        gap = t;
        has_word = true;
    }
    if (lines) *lines = count;
    if (draws) {
        draw_text(f, style, start, nullptr);
        return;
    }
    TextBox box{};
    int32_t widths[kRoom];
    measure_text(f, style, start, &box, widths);
    style->width = box.right - box.left;
    style->height = box.bottom - box.top;
}

// ---- texts of a scene -------------------------------------------------------------------------------------------------------------------
int read_texts_of_scene(zge::ChunkReader* r) {              // one chunk for each language; only the wanted ones are kept
    const uint32_t level = original::level_number();
    uint32_t language = 0;
    {
        const port::Temporary<uint32_t> number;
        *number = guest::to_guest(r);                       // the original reads into its own argument, so a short chunk would leave that
        r->read(&*number, sizeof language);
        language = *number;
    }
    if (!(original::wanted_languages() & 1u << (language & 31))) return 1;
    const uint32_t bytes = r->level->child_bytes - 4;
    void* const texts = bytes ? zge::engine_heap().allocate(16, bytes) : nullptr;
    original::texts_of_scenes()[level * 2 + language] = guest::to_guest(texts);
    r->read(texts, bytes);
    return 1;
}
} // namespace xmn::menus
