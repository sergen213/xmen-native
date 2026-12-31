#pragma once
// Layout of texts in the front end ("Kerning.cpp"): words go to the next line when they do not fit, and pairs of letters move closer together.
#include "menus/sidecar.h"
#include <cstddef>

namespace xmn::menus::sidecar {
struct Glyph {                                              // of a font
    int32_t letter;                                         // as the table of pairs knows it
    uint16_t page, advance, width, height, left, top;       // where it is on this page of the font
    int16_t origin, origin_down;
};
static_assert(sizeof(Glyph) == 0x14 && offsetof(Glyph, origin) == 0x10);
struct FontChart {                                          // "UFontChartDefinition", in the resource of a font
    enum Part { Height, Ascent, Ranges, FirstRange, unknown_4, FirstGlyph, Pairs, FirstPair };
    struct Range { int16_t first, last; };                  // letters without a gap
    struct Pair { int16_t first, second, closer; };
    uint32_t parts[8];                                      // where each part begins, from the end of this table
    template <class T> const T* at(Part p) const { return reinterpret_cast<const T*>(reinterpret_cast<const char*>(this + 1) + parts[p]); }
    int32_t number(Part p) const { return *at<int32_t>(p); }
    const Glyph* glyph(uint16_t letter) const;              // 0 if the font has none
};
static_assert(sizeof(FontChart) == 0x20);

using Distances = Map<int32_t, int32_t>;
struct Pairs : Map<int32_t, Distances> {                    // "CKerningInfo": how much closer the second letter stands to the first
    void read(const FontChart*);                            // once
    int32_t distance(int32_t first, int32_t second) const;
};
using Fonts = Map<uint32_t, Pairs>;                         // by the address of the chart
struct AllFonts : Fonts { uint32_t only_cleared; };
Pairs* pairs_of(Fonts*, const FontChart*);                  // reads them the first time
AllFonts* make_fonts();
void destroy(AllFonts*);                                    // at the end of the program
void clear(Distances*);
void clear(Pairs*);
void clear(Fonts*);

struct PlacedGlyph {
    Ptr<const Glyph> glyph;
    float x;
    Ptr<PlacedGlyph> next, previous;
    void edges(int32_t* left, int32_t* right) const;        // of its picture
};
struct Line {
    int32_t y;
    List<PlacedGlyph> glyphs;
    Ptr<Line> next, previous;
    void edges(int32_t* left, int32_t* right) const;        // 0, 0 without letters
    x87 end() const;                                        // where the next letter would go
};
static_assert(sizeof(PlacedGlyph) == 0x10 && sizeof(Line) == 0x14);

struct TextLayout {
    enum Alignment : int32_t { Start, Middle, End };
    addr font;                                              // an object of the library, which this holds
    Ptr<const FontChart> chart;
    Ptr<Pairs> pairs;
    int32_t across, down;
    uint32_t wraps;                                         // only the lowest byte counts
    int32_t width;
    float space_scale;
    uint32_t space;                                         // width of a space
    List<Line> lines;

    TextLayout* construct();
    void destruct();
    bool has_font() const { return font != 0; }
    void set_font(addr);
    void set_format(int32_t across, int32_t down, uint32_t wraps, int32_t width, float space_scale);
    void set_text(const char16_t*);
    void clear_lines();
    void edges(int32_t* left, int32_t* right) const;        // of all lines together
    void rows(int32_t* top, int32_t* bottom) const;

    void new_line();
    void add_word(const char16_t* from, int32_t* length, uint32_t spaces); // spaces stand in front of it
    void add_glyphs(const Line& word, uint32_t spaces);
    void align(Line*);
};
static_assert(sizeof(TextLayout) == 0x2c && offsetof(TextLayout, lines) == 0x24);
void clear(List<PlacedGlyph>*), clear(List<Line>*);
void remove(List<Line>*, Line*);
PlacedGlyph* add(List<PlacedGlyph>*, const Glyph*, float x);
// "|" and "\\n" begin a line; the other marks behind "\\" are those of C. size: of `to`, which is filled with 0 first.
void unescape(char16_t* to, uint32_t size, const char16_t* from);
} // namespace xmn::menus::sidecar
