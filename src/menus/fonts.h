#pragma once
// Fonts of the menus and displays: letters are parts of a few pictures. A text may hold commands: #BTN{name} a button of the pad,
// #RGBA{r g b a} and #RGB{r g b} a colour, #SCALE{x y z w} a size.
#include "zge/math.h"
#include "zge/chunk_file.h"
#include "zge/memory.h"
#include "menus/property.h"
#include <cstddef>

namespace xmn::menus {
struct TextStyle {
    enum Alignment : uint32_t { Across = 0xf, FromLeft = 0, Centred = 1, FromRight = 2, Along = 0xf0, FromTop = 0, Middle = 0x10, FromBottom = 0x20 };
    enum Flag : uint32_t { Monospaced = 0x10 };              // all letters are equally wide
    float x, y, z, w;                                       // nothing here reads w
    float scale[3];
    uint32_t scale_w;                                       // the fourth number of a #SCALE; nothing here reads it
    Colour colour;
    float spacing, tracking;                                // between lines, in heights; between letters, in hundredths of a space
    uint32_t alignment, flags;
    float angle;                                            // degrees
    float width, height;                                    // in pixels: the answer of draw_text
};
static_assert(sizeof(TextStyle) == 0x40);
struct TextBox { float left, top, right, bottom; };

struct Glyph { uint8_t letter, page; int16_t y; uint16_t u, v, width, height; };
static_assert(sizeof(Glyph) == 12);
struct FontPage { uint16_t width, height; char name[32]; addr material; };
static_assert(sizeof(FontPage) == 0x28);
struct Font {                                               // pages and letters follow
    uint8_t height, spare;                                  // spare: from the file, nothing reads it
    uint16_t glyph_count, page_count, unknown_06;
    Ptr<FontPage> pages;
    Ptr<Glyph> glyphs;
    Ptr<Glyph> by_letter[256];

    const Glyph* glyph(uint8_t letter) const;               // also in the other case; null
    float space() const;                                    // width of one
    void find_materials();
};
static_assert(sizeof(Font) == 0x410);
Font* make_font(const void* data);
void release_font(Font*);

struct TextQuad { zge::Vector corners[4]; addr material; float u[4], v[4]; Colour colour; uint32_t unknown_68[2]; }; // material ~0 ends a list
static_assert(sizeof(TextQuad) == 0x70);
struct ButtonName { Ptr<ButtonName> next, previous; uint32_t name; int32_t number; };
void use_button_font(Font*);
void name_button(const char* name, int32_t number);

// `commands`: the text behind #. Returns how much of the text it takes together with that, 0 if it is none.
int32_t obey(const char* command, TextStyle*, bool changes_style);
int32_t measure_text(const Font*, const TextStyle*, const char*, TextBox*, int32_t* widths); // number of letters; widths of the lines, then -1
void draw_text(Font*, TextStyle*, const char*, Ptr<TextQuad>* instead); // instead: only makes a list, which the caller releases
// Breaks lines that are wider than `width`. Below 0 the height is free, else what is too much is left out.
void draw_lines_of_text(const char*, Font*, TextStyle*, float width, float height, int32_t first_line, int32_t* lines, bool draws);
void add_letter(const Font*, float space, const TextStyle*, const Glyph*);
int read_texts_of_scene(zge::ChunkReader*);                 // always 1
void draw_letters();                                        // those that are collected
} // namespace xmn::menus
