#include "menus/sidecar_text.h"
#include "menus/original_sidecar.h"
#include <algorithm>
#include <cmath>

namespace xmn::menus::sidecar {
namespace {
constexpr Place kNewElement{original::kListSource, 0x57}, kOldElement{original::kListSource, 0x5d}, kFonts{original::kKerningSource, 0x75}, kNewCopy{original::kKerningSource, 0xf2},
    kOldCopy{original::kKerningSource, 0x110};
constexpr char16_t kSpace = u' ', kEscape = 0x1b;           // up to here everything counts as a space
template <class T> Ptr<T> ptr_to(T* p) { return {guest::to_guest(p)}; }
template <class T> T* make() {
    auto* const e = static_cast<T*>(take(sizeof(T), kNewElement));
    *e = {};
    return e;
}
int32_t ceiling(double v) { return int32_t(std::ceil(v)); }

template <class K, class V> void destroy_all(typename Map<K, V>::Node* n) {
    if (!n) return;
    destroy_all<K, V>(n->less.get());
    destroy_all<K, V>(n->more.get());
    if constexpr (!std::is_arithmetic_v<V>) clear(&n->value);
    release(n, kOldElement);
}
// The value of a key; it is made if there is none.
template <class K, class V> V* value_of(Map<K, V>* m, K key, addr value_table) {
    using Node = typename Map<K, V>::Node;
    if (Node* const n = m->find(key)) return &n->value;
    Node* const made = make<Node>();
    made->key = key;
    if constexpr (!std::is_arithmetic_v<V>) made->value.table = value_table;
    Node* parent = nullptr;
    for (Node* n = m->root.get(); n; n = (key < n->key ? n->less : n->more).get()) parent = n;
    made->parent = ptr_to(parent);
    (!parent ? m->root : key < parent->key ? parent->less : parent->more) = ptr_to(made);
    return &made->value;
}
template <class K, class V> void clear_map(Map<K, V>* m, addr table) {
    m->table = table;
    destroy_all<K, V>(m->root.get());
    m->root = {};
}
} // namespace

// ---- pairs of letters ----------------------------------------------------------------------------------------------------------------
void clear(Distances* m) { clear_map(m, original::kDistancesTable); }
void clear(Pairs* m) { clear_map<int32_t, Distances>(m, original::kPairsTable); }
void clear(Fonts* m) { clear_map(m, original::kFontsTable); }
void Pairs::read(const FontChart* c) {
    if (!c || root) return;
    const auto* const all = c->at<FontChart::Pair>(FontChart::FirstPair);
    for (uint32_t i = 0; i < uint32_t(c->number(FontChart::Pairs)); ++i)
        *value_of<int32_t, int32_t>(value_of<int32_t, Distances>(this, all[i].first, original::kDistancesTable), all[i].second, 0) = all[i].closer;
}
int32_t Pairs::distance(int32_t first, int32_t second) const {
    const Node* const f = find(first);
    const Distances::Node* const s = f ? f->value.find(second) : nullptr;
    return s ? s->value : 0;
}
Pairs* pairs_of(Fonts* all, const FontChart* c) {
    const uint32_t key = guest::to_guest(c);
    if (Fonts::Node* const n = all->find(key)) return &n->value;
    Pairs* const p = value_of(all, key, original::kPairsTable);
    p->read(c);
    return p;
}
AllFonts* make_fonts() {
    auto* const all = static_cast<AllFonts*>(take(sizeof(AllFonts), kFonts));
    if (all) {
        all->table = original::kFontsTable;
        all->root = {};
        all->only_cleared = 0;
    }
    original::at_exit()(all, original::kDestroyFonts);
    return all;
}
void destroy(AllFonts* all) {
    original::fonts() = {};
    clear(static_cast<Fonts*>(all));
    release(all, kFonts);
}

// ---- letters ----------------------------------------------------------------------------------------------------------------------------
const Glyph* FontChart::glyph(uint16_t letter) const {
    const Range* const ranges = at<Range>(FirstRange);
    int32_t before = 0;
    for (uint32_t i = 0; i < uint32_t(number(Ranges)); ++i) {
        // Behind the first range the original is one glyph short, and it does not see gaps in front of a range.
        if (letter <= ranges[i].last) return at<Glyph>(FirstGlyph) + (letter - ranges[i].first - (i ? 1 : 0) + before);
        before += ranges[i].last - ranges[i].first + 1;
    }
    return nullptr;
}
PlacedGlyph* add(List<PlacedGlyph>* to, const Glyph* g, float x) {
    auto* const p = make<PlacedGlyph>();
    p->glyph = ptr_to(g);
    p->x = x;
    to->add(p);
    return p;
}
void clear(List<PlacedGlyph>* all) {
    for (PlacedGlyph* p = all->first.get(); p;) {
        PlacedGlyph* const after = p->next.get();
        release(p, kOldElement);
        p = after;
    }
    *all = {};
}
void remove(List<Line>* all, Line* l) {
    all->unlink(l);
    clear(&l->glyphs);
    release(l, kOldElement);
}
void PlacedGlyph::edges(int32_t* left, int32_t* right) const {
    const x87 from = glyph ? x87(int32_t(glyph->left)) + x - int32_t(glyph->origin) : x87(x);
    *left = int32_t(std::floor(double(from)));
    *right = ceiling(float(from)) + (glyph ? glyph->width : 0);
}
void Line::edges(int32_t* left, int32_t* right) const {
    *left = *right = 0;
    if (!glyphs.first) return;
    glyphs.first->edges(left, right);
    for (const PlacedGlyph* p = glyphs.first->next.get(); p; p = p->next.get()) {
        int32_t l, r;
        p->edges(&l, &r);
        *left = std::min(*left, l);
        *right = std::max(*right, r);
    }
}
x87 Line::end() const {
    if (!glyphs.first || !glyphs.last->glyph) return 0;
    return x87(int32_t(glyphs.last->glyph->advance)) + glyphs.last->x;
}

// ---- layout -----------------------------------------------------------------------------------------------------------------------------
TextLayout* TextLayout::construct() {
    font = 0;
    chart = {};
    pairs = {};
    across = down = width = 0;
    wraps &= ~0xffu;
    space_scale = 1;
    space = 0;
    lines = {};
    return this;
}
void TextLayout::destruct() {
    clear_lines();
    if (font) port::virtual_call<void>(guest::ptr(font), 1);
    font = 0;
    chart = {};
    pairs = {};
}
void TextLayout::clear_lines() {
    for (Line* l = lines.first.get(); l;) {
        Line* const after = l->next.get();
        clear(&l->glyphs);
        release(l, kOldElement);
        l = after;
    }
    lines = {};
}
void TextLayout::set_font(addr f) {
    clear_lines();
    if (f == font) return;
    if (font) port::virtual_call<void>(guest::ptr(font), 1);
    chart = {};
    pairs = {};
    font = f;
    if (f) {
        port::virtual_call<void>(guest::ptr(f), 0);
        chart = {port::virtual_call<addr>(guest::ptr(f), 6)};
        if (!original::fonts()) original::fonts() = ptr_to(make_fonts());
        pairs = ptr_to(pairs_of(original::fonts().get(), chart.get()));
    }
    if (!chart) space = 0;
    else if (const Glyph* const g = chart->glyph(kSpace)) space = g->advance;
    else space = uint32_t(chart->number(FontChart::Height)) / 3;
}
void TextLayout::set_format(int32_t a, int32_t d, uint32_t w, int32_t size, float scale) {
    clear_lines();
    across = a;
    down = d;
    wraps = w;
    width = size;
    space_scale = 0 < scale ? scale : 1;
}
void TextLayout::new_line() {
    const int32_t height = chart->number(FontChart::Height);
    auto* const l = make<Line>();
    l->y = lines.first ? height + lines.last->y : height;
    lines.add(l);
}
void TextLayout::add_glyphs(const Line& word, uint32_t spaces) {
    if (const Line* const l = lines.last.get(); uint8_t(wraps) && l->glyphs.first) {
        const int32_t end = ceiling(double(l->end()));
        if (width < int32_t(space) + ceiling(double(word.end())) + end) new_line();
    }
    Line* const l = lines.last.get();
    auto x = float(l->end());
    if (l->glyphs.first) x = float(std::ceil(double(x87(space) * space_scale * spaces)) + x87(x));
    for (const PlacedGlyph* p = word.glyphs.first.get(); p; p = p->next.get()) add(&l->glyphs, p->glyph.get(), float(x87(p->x) + x));
}
void TextLayout::add_word(const char16_t* from, int32_t* length, uint32_t spaces) {
    const char16_t* end = from;
    while (*end >= kEscape && *end != kSpace) ++end;
    *length = int32_t(end - from);
    Line word{};
    const Glyph* before = nullptr;
    float x = 0;
    for (const char16_t* p = from; p < end; ++p) {
        const Glyph* const g = chart->glyph(*p);
        if (!g) continue;
        float at = 0;
        if (before) at = float(std::ceil(double(x87(pairs->distance(before->letter, g->letter) + before->advance) * space_scale)) + x87(x));
        add(&word.glyphs, g, at);
        before = g;
        x = at;
    }
    add_glyphs(word, spaces);
    clear(&word.glyphs);
}
void TextLayout::align(Line* l) {
    int32_t left, right, count = 0;
    l->edges(&left, &right);
    for (const Line* i = lines.first.get(); i; i = i->next.get()) ++count;
    const int32_t height = chart->number(FontChart::Height) * count, size = right - left;
    const int32_t to_right = across == Start ? -(width / 2) : across == Middle ? -(size / 2) : across == End ? width / 2 - size : 0;
    l->y += down == Middle ? -(height / 2) : down == End ? -height : 0;
    for (PlacedGlyph* p = l->glyphs.first.get(); p; p = p->next.get()) p->x = float(x87(to_right) + p->x);
}
void TextLayout::set_text(const char16_t* text) {
    clear_lines();
    if (!font || !text) return;
    uint32_t length = 0;
    while (text[length]) ++length;
    ++length;
    auto* const copy = static_cast<char16_t*>(take(length * 2, kNewCopy));
    unescape(copy, length, text);
    new_line();
    uint32_t spaces = 0;
    for (const char16_t* p = copy; *p;) {
        int32_t used = 1;
        if (*p == u'\n' || *p == u'\r') new_line(), spaces = 0;
        else if (*p <= kEscape || *p == kSpace) ++spaces;
        else add_word(p, &used, spaces), spaces = 0;
        p += used;
    }
    release(copy, kOldCopy);
    if (Line* const l = lines.last.get(); !l->glyphs.first) remove(&lines, l);
    for (Line* l = lines.first.get(); l; l = l->next.get()) align(l);
}
void TextLayout::edges(int32_t* left, int32_t* right) const {
    *left = *right = 0;
    for (const Line* l = lines.first.get(); l; l = l->next.get()) {
        int32_t from, to;
        l->edges(&from, &to);
        if (from >= to) continue;
        const bool is_first = *left >= *right;
        *left = is_first ? from : std::min(*left, from);
        *right = is_first ? to : std::max(*right, to);
    }
}
void TextLayout::rows(int32_t* top, int32_t* bottom) const {
    *top = *bottom = 0;
    int32_t count = 0;
    for (const Line* l = lines.first.get(); l; l = l->next.get()) ++count;
    if (!count) return;
    const int32_t height = chart->number(FontChart::Height) * count;
    *top = (down == Middle ? -(height / 2) : down == End ? -height : 0) - chart->number(FontChart::Ascent);
    *bottom = *top + height;
}

void unescape(char16_t* to, uint32_t size, const char16_t* from) {
    const auto digit = [](char16_t c) { return c >= u'0' && c <= u'9' ? c - u'0' : c >= u'a' && c <= u'f' ? c - u'a' + 10 : c >= u'A' && c <= u'F' ? c - u'A' + 10 : -1; };
    std::fill_n(to, size, u'\0');
    for (const char16_t* const end = to + size; *from && to + 1 < end; ++to, ++from) {
        if (*from == u'|') { *to = u'\n'; continue; }
        if (*from != u'\\' || !from[1]) { *to = *from; continue; }
        switch (const char16_t c = *++from) {
            case u'a': *to = 7; break;
            case u'b': *to = 8; break;
            case u't': *to = 9; break;
            case u'n': *to = 10; break;
            case u'v': *to = 11; break;
            case u'f': *to = 12; break;
            case u'r': *to = 13; break;
            case u'"': case u'\'': case u'?': case u'\\': *to = c; break;
            case u'x':
                *to = 0;
                for (int d; (d = digit(from[1])) >= 0; ++from) *to = char16_t(*to << 4 | d);
                break;
            case u'0': case u'1': case u'2': case u'3': case u'4': case u'5': case u'6': case u'7':
                *to = char16_t(c - u'0');
                for (; from[1] >= u'0' && from[1] <= u'7'; ++from) *to = char16_t(*to * 8 + from[1] - u'0');
                break;
            default: break;                                 // leaves a 0, at which the text ends
        }
    }
}
} // namespace xmn::menus::sidecar
