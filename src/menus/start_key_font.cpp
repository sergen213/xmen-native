// The font of the key window. The original carries it inside the program as a picture and a table of letters. The table is the
// letters' places and widths, which we keep so that no text moves. The picture we draw ourselves, from the game's own font
// Fonts/Arial_16 (the user's copy), stretched into those places; signs that font lacks are composed from its letters.
// The visible difference is in docs/parity.md.
#include "core/log.h"
#include "core/paths.h"
#include "image/writer.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <vector>

namespace xmn::menus {
namespace {
using guest::addr;
constexpr addr kLetters = 0x85ebe8, kPicture = 0x860320;                    // original_key_page.h
constexpr uint32_t kSize = 256, kHeight = 18, kPlaces = 225;

// Where a letter stands in the picture (its row is kHeight high), how far it is drawn from the pen, how wide, and how far the pen goes.
struct Glyph { uint16_t x, y; int16_t offset, width, advance; };
// Place 0 is for signs without one; then every sign from the space (32) to 255.
constexpr Glyph kGlyphs[kPlaces] = {
    {2, 1, 1, 11, 12}, {14, 1, 0, 1, 4}, {16, 1, 0, 3, 4}, {20, 1, 0, 7, 7}, {28, 1, 0, 8, 8}, {37, 1, 0, 8, 8}, {46, 1, 0, 12, 13},
    {59, 1, 0, 11, 11}, {71, 1, 0, 3, 4}, {75, 1, 0, 5, 5}, {81, 1, 0, 5, 5}, {87, 1, 0, 6, 6}, {94, 1, 0, 9, 9}, {104, 1, 0, 3, 4},
    {108, 1, 0, 5, 5}, {115, 1, 1, 2, 3}, {118, 1, 0, 4, 4}, {123, 1, 0, 8, 8}, {133, 1, 1, 5, 7}, {139, 1, 0, 8, 8},
    {148, 1, 0, 8, 8}, {157, 1, 0, 8, 8}, {166, 1, 0, 8, 8}, {175, 1, 0, 8, 8}, {184, 1, 0, 8, 8}, {193, 1, 0, 8, 8},
    {202, 1, 0, 8, 8}, {212, 1, 1, 2, 3}, {216, 1, 1, 2, 3}, {219, 1, 0, 8, 9}, {228, 1, 0, 9, 9}, {238, 1, 0, 8, 9},
    {1, 20, 0, 9, 9}, {11, 20, 0, 15, 15}, {27, 20, 0, 10, 9}, {39, 20, 1, 10, 10}, {50, 20, 0, 11, 11}, {63, 20, 1, 10, 10},
    {75, 20, 1, 9, 9}, {86, 20, 1, 8, 8}, {95, 20, 0, 11, 12}, {108, 20, 1, 9, 10}, {119, 20, 1, 2, 3}, {122, 20, 0, 8, 8},
    {132, 20, 1, 10, 10}, {144, 20, 1, 8, 8}, {154, 20, 1, 11, 12}, {167, 20, 1, 9, 10}, {177, 20, 0, 12, 12}, {191, 20, 1, 9, 9},
    {201, 20, 0, 12, 12}, {215, 20, 1, 10, 10}, {227, 20, 1, 9, 9}, {238, 20, 1, 10, 9}, {2, 39, 1, 9, 10}, {12, 39, -1, 11, 10},
    {24, 39, 0, 13, 13}, {38, 39, 0, 10, 10}, {49, 39, 0, 10, 10}, {60, 39, 0, 8, 8}, {70, 39, 1, 4, 4}, {75, 39, 0, 4, 4},
    {80, 39, 0, 4, 5}, {85, 39, 0, 8, 9}, {94, 39, -1, 10, 9}, {105, 39, 0, 4, 5}, {110, 39, 0, 8, 8}, {120, 39, 1, 8, 8},
    {129, 39, 0, 8, 8}, {138, 39, 0, 9, 9}, {148, 39, 0, 9, 9}, {158, 39, 0, 6, 5}, {165, 39, 0, 9, 9}, {176, 39, 1, 7, 8},
    {185, 39, 1, 3, 3}, {189, 39, -1, 4, 5}, {195, 39, 1, 7, 7}, {204, 39, 1, 3, 3}, {208, 39, 0, 11, 12}, {221, 39, 1, 7, 8},
    {229, 39, 0, 9, 9}, {240, 39, 1, 8, 8}, {1, 58, 0, 9, 9}, {12, 58, 1, 6, 5}, {19, 58, 0, 8, 8}, {28, 58, 0, 5, 5},
    {35, 58, 1, 7, 8}, {43, 58, 0, 9, 9}, {53, 58, 0, 11, 11}, {65, 58, 0, 8, 8}, {74, 58, 0, 7, 7}, {82, 58, 0, 8, 8},
    {91, 58, 0, 6, 6}, {99, 58, 1, 2, 3}, {102, 58, 0, 6, 6}, {109, 58, 0, 9, 9}, {120, 58, 1, 9, 10}, {131, 58, 1, 9, 10},
    {142, 58, 1, 9, 10}, {153, 58, 1, 9, 10}, {164, 58, 1, 9, 10}, {175, 58, 1, 9, 10}, {186, 58, 1, 9, 10}, {197, 58, 1, 9, 10},
    {208, 58, 1, 9, 10}, {219, 58, 1, 9, 10}, {230, 58, 1, 9, 10}, {241, 58, 1, 9, 10}, {2, 77, 1, 9, 10}, {13, 77, 1, 9, 10},
    {24, 77, 1, 9, 10}, {35, 77, 1, 9, 10}, {46, 77, 1, 9, 10}, {57, 77, 1, 9, 10}, {68, 77, 1, 9, 10}, {79, 77, 1, 9, 10},
    {90, 77, 1, 9, 10}, {101, 77, 1, 9, 10}, {112, 77, 1, 9, 10}, {123, 77, 1, 9, 10}, {134, 77, 1, 9, 10}, {145, 77, 1, 9, 10},
    {156, 77, 1, 9, 10}, {167, 77, 1, 9, 10}, {178, 77, 1, 9, 10}, {189, 77, 1, 9, 10}, {200, 77, 1, 9, 10}, {211, 77, 1, 9, 10},
    {222, 77, 1, 9, 10}, {232, 77, 0, 1, 4}, {235, 77, 1, 2, 3}, {238, 77, 0, 8, 8}, {1, 96, 0, 8, 8}, {10, 96, 0, 8, 8},
    {19, 96, -1, 9, 9}, {30, 96, 1, 2, 3}, {33, 96, 0, 8, 8}, {42, 96, 0, 5, 5}, {48, 96, 0, 12, 11}, {61, 96, 0, 6, 6},
    {68, 96, 0, 8, 8}, {77, 96, 0, 9, 9}, {87, 96, 0, 5, 5}, {93, 96, 0, 12, 11}, {106, 96, 0, 9, 8}, {116, 96, 0, 6, 6},
    {123, 96, 0, 8, 8}, {132, 96, 0, 5, 5}, {138, 96, 0, 5, 5}, {145, 96, 1, 4, 4}, {150, 96, 0, 9, 9}, {160, 96, 0, 8, 8},
    {170, 96, 1, 2, 3}, {173, 96, 0, 5, 5}, {179, 96, 0, 4, 5}, {184, 96, 0, 5, 5}, {190, 96, 0, 8, 8}, {199, 96, 0, 13, 13},
    {213, 96, 0, 13, 13}, {227, 96, 0, 13, 13}, {241, 96, 0, 9, 9}, {1, 115, 0, 10, 9}, {12, 115, 0, 10, 9}, {23, 115, 0, 10, 9},
    {34, 115, 0, 10, 9}, {45, 115, 0, 10, 9}, {56, 115, 0, 10, 9}, {67, 115, -1, 17, 17}, {85, 115, 0, 11, 11}, {98, 115, 1, 9, 9},
    {109, 115, 1, 9, 9}, {120, 115, 1, 9, 9}, {131, 115, 1, 9, 9}, {141, 115, 0, 4, 4}, {146, 115, 0, 4, 4}, {151, 115, 0, 5, 4},
    {157, 115, 0, 5, 4}, {163, 115, -1, 12, 12}, {177, 115, 1, 9, 10}, {187, 115, 0, 12, 12}, {200, 115, 0, 12, 12},
    {213, 115, 0, 12, 12}, {226, 115, 0, 12, 12}, {239, 115, 0, 12, 12}, {1, 134, 0, 8, 9}, {10, 134, 0, 12, 12}, {24, 134, 1, 9, 10},
    {35, 134, 1, 9, 10}, {46, 134, 1, 9, 10}, {57, 134, 1, 9, 10}, {67, 134, 0, 10, 10}, {79, 134, 1, 9, 9}, {90, 134, 1, 8, 8},
    {99, 134, 0, 8, 8}, {108, 134, 0, 8, 8}, {117, 134, 0, 8, 8}, {126, 134, 0, 8, 8}, {135, 134, 0, 8, 8}, {144, 134, 0, 8, 8},
    {153, 134, 0, 13, 13}, {167, 134, 0, 8, 8}, {176, 134, 0, 9, 9}, {186, 134, 0, 9, 9}, {196, 134, 0, 9, 9}, {206, 134, 0, 9, 9},
    {216, 134, 0, 4, 4}, {221, 134, 0, 4, 4}, {226, 134, -1, 5, 5}, {232, 134, -1, 5, 5}, {238, 134, 0, 9, 9}, {2, 153, 1, 7, 8},
    {10, 153, 0, 9, 9}, {20, 153, 0, 9, 9}, {30, 153, 0, 9, 9}, {40, 153, 0, 9, 9}, {50, 153, 0, 9, 9}, {60, 153, 0, 8, 8},
    {69, 153, 0, 9, 9}, {80, 153, 1, 7, 8}, {89, 153, 1, 7, 8}, {98, 153, 1, 7, 8}, {107, 153, 1, 7, 8}, {115, 153, 0, 7, 7},
    {124, 153, 1, 8, 8}, {133, 153, 0, 7, 7}
};

#pragma pack(push, 2)
struct LetterTable {                                                        // zge::BitmapFont::Letters, version 5
    uint32_t version;
    float height, above, below, line;
    uint16_t last, place_of[256];
    uint32_t places;
    struct Place { float left, top, right, bottom; int16_t offset, width, advance, unused; } place[kPlaces];
};
#pragma pack(pop)
static_assert(sizeof(LetterTable) == 5938);

// Coverage of the source font, one byte a pixel.
struct Source {
    uint32_t width = 0, height = 0, cell = 0;
    std::vector<uint8_t> alpha;
    struct Letter { float left, top, right, bottom; int16_t offset, width, advance; uint16_t unused; };
    std::vector<Letter> letters;                                            // from the space
};

std::vector<char> read(const std::filesystem::path& game, const char* name) {
    const auto path = resolve_nocase(game, name);
    if (!path) return {};
    std::ifstream in(*path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
// Fonts/Arial_16: letters of version 4 (the format of the font library the game was made with) and a 32-bit TGA.
Source load(const std::filesystem::path& game) {
    const std::vector<char> abc = read(game, "Fonts/Arial_16.Abc"), tga = read(game, "Fonts/Arial_16.Tga");
    Source s;
    constexpr size_t kHeader = 28, kTgaHeader = 18;
    if (abc.size() < kHeader || tga.size() < kTgaHeader) return s;
    uint32_t cell, count;
    uint16_t width, height;
    std::memcpy(&cell, &abc[4], 4);
    std::memcpy(&count, &abc[24], 4);
    std::memcpy(&width, &tga[12], 2);
    std::memcpy(&height, &tga[14], 2);
    if (count > 256 || abc.size() < kHeader + count * sizeof(Source::Letter) || tga.size() < kTgaHeader + size_t(width) * height * 4 || tga[16] != 32) return s;
    s.width = width, s.height = height, s.cell = cell;
    s.letters.resize(count);
    std::memcpy(s.letters.data(), &abc[kHeader], count * sizeof(Source::Letter));
    const bool from_top = tga[17] & 0x20;
    s.alpha.resize(size_t(width) * height);
    for (uint32_t y = 0; y < height; ++y)
        for (uint32_t x = 0; x < width; ++x)
            s.alpha[y * width + x] = uint8_t(tga[kTgaHeader + 4 * (size_t(from_top ? y : height - 1 - y) * width + x) + 3]);
    return s;
}

// The average coverage of a rectangle of the source.
float coverage(const Source& s, float left, float top, float right, float bottom) {
    float sum = 0;
    for (int y = int(top); y < int(std::ceil(bottom)); ++y)
        for (int x = int(left); x < int(std::ceil(right)); ++x) {
            if (x < 0 || y < 0 || x >= int(s.width) || y >= int(s.height)) continue;
            const float part = (std::min(right, float(x + 1)) - std::max(left, float(x))) * (std::min(bottom, float(y + 1)) - std::max(top, float(y)));
            sum += part * float(s.alpha[y * s.width + x]);
        }
    return sum / ((right - left) * (bottom - top));
}
// The letter of a sign stretched into the box [x, x + width) x [y, y + height) of the picture, turned by half a turn if asked.
void draw(const Source& s, uint8_t* pixels, char sign, float x, float y, float width, float height, bool turned = false) {
    const auto index = size_t(uint8_t(sign)) - ' ';
    if (index >= s.letters.size() || width <= 0 || height <= 0) return;
    const Source::Letter& l = s.letters[index];
    const float left = l.left * float(s.width), right = l.right * float(s.width), top = l.top * float(s.height), bottom = l.bottom * float(s.height);
    for (int py = int(y); py < int(std::ceil(y + height)); ++py)
        for (int px = int(x); px < int(std::ceil(x + width)); ++px) {
            if (px < 0 || py < 0 || px >= int(kSize) || py >= int(kSize)) continue;
            float u0 = (float(px) - x) / width, u1 = (float(px + 1) - x) / width, v0 = (float(py) - y) / height, v1 = (float(py + 1) - y) / height;
            if (turned) std::tie(u0, u1, v0, v1) = std::tuple(1 - u1, 1 - u0, 1 - v1, 1 - v0);
            u0 = std::max(u0, 0.0f), v0 = std::max(v0, 0.0f), u1 = std::min(u1, 1.0f), v1 = std::min(v1, 1.0f);
            if (u1 <= u0 || v1 <= v0) continue;
            const float a = coverage(s, left + u0 * (right - left), top + v0 * (bottom - top), left + u1 * (right - left), top + v1 * (bottom - top));
            uint8_t& alpha = pixels[4 * (size_t(py) * kSize + px) + 3];
            alpha = uint8_t(std::clamp(std::max(float(alpha), a), 0.0f, 255.0f));
        }
}

// What stands for a sign of the Western code page beyond ASCII: a letter, and a mark over or under it.
struct Composed { char letter, mark; };
Composed composed(uint8_t sign) {
    // 0xc0 to 0xff; the second half repeats in small letters.
    static constexpr std::string_view kLetters = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYPBaaaaaaaceeeeiiiidnooooo-ouuuuypy";
    static constexpr std::string_view kMarks = "`'^~\"o ,`'^\"`'^\" ~`'^~\"  `'^\"'  `'^~\"o ,`'^\"`'^\" ~`'^~\"  `'^\"' \"";
    static_assert(kLetters.size() == 64 && kMarks.size() == 64);
    if (sign >= 0xc0) return {kLetters[sign - 0xc0], kMarks[sign - 0xc0]};
    switch (sign) {
    case 0x8a: return {'S', 'v'};
    case 0x9a: return {'s', 'v'};
    case 0x8e: return {'Z', 'v'};
    case 0x9e: return {'z', 'v'};
    case 0x9f: return {'Y', '"'};
    case 0x82: return {',', 0};
    case 0x84: case 0x93: case 0x94: case 0xa8: return {'"', 0};
    case 0x85: case 0xb7: return {'.', 0};
    case 0x8b: case 0xab: return {'<', 0};
    case 0x9b: case 0xbb: return {'>', 0};
    case 0x91: case 0x92: case 0xb4: return {'\'', 0};
    case 0x95: return {'*', 0};
    case 0x96: case 0x97: case 0xac: case 0xad: case 0xaf: return {'-', 0};
    case 0x98: return {'~', 0};
    case 0xa0: return {' ', 0};
    case 0xa6: return {'|', 0};
    case 0xa7: return {'S', 0};
    case 0xa9: return {'C', 0};
    case 0xae: return {'R', 0};
    case 0xb0: case 0xba: return {'o', 0};
    case 0xb2: return {'2', 0};
    case 0xb3: return {'3', 0};
    case 0xb9: return {'1', 0};
    case 0xb5: return {'u', 0};
    default: return {'?', 0};
    }
}
void draw_glyph(const Source& s, uint8_t* pixels, uint32_t sign, const Glyph& g) {
    const float x = g.x, y = g.y, width = g.width, height = kHeight;
    if (sign < 0x7f) return draw(s, pixels, char(sign), x, y, width, height);
    if (sign == 0xa1 || sign == 0xbf) return draw(s, pixels, sign == 0xa1 ? '!' : '?', x, y, width, height, true);
    const Composed c = composed(uint8_t(sign));
    const bool small = sign == 0xb0 || sign == 0xba || sign == 0xb2 || sign == 0xb3 || sign == 0xb9;
    if (small) return draw(s, pixels, c.letter, x, y, width, height * 0.6f);
    const bool above = c.mark && c.mark != ',';
    const bool capital = c.letter >= 'A' && c.letter <= 'Z';
    // A capital leaves the top quarter to its mark.
    draw(s, pixels, c.letter, x, above && capital ? y + 4 : y, width, above && capital ? height - 4 : height);
    if (!c.mark) return;
    const float mark = std::min(width, 6.0f), at = x + (width - mark) / 2;
    if (above) draw(s, pixels, c.mark, at, y + (capital ? 0 : 1), mark, capital ? 9.0f : 11.0f);
    else draw(s, pixels, c.mark, at, y + 8, mark, 10);
}
} // namespace

void start_key_font(image::Writer& w, const std::filesystem::path& game) {
    LetterTable table{.version = 5, .height = kHeight, .above = 0, .below = 0, .line = kHeight, .last = 255, .place_of = {},
                      .places = kPlaces, .place = {}};
    for (uint32_t sign = 0; sign < 256; ++sign) table.place_of[sign] = uint16_t(sign < ' ' ? 0 : sign - ' ' + 1);
    for (uint32_t i = 0; i < kPlaces; ++i) {
        const Glyph& g = kGlyphs[i];
        table.place[i] = {float(g.x) / kSize, float(g.y) / kSize, float(g.x + g.width) / kSize, float(g.y + kHeight) / kSize,
                          g.offset, g.width, g.advance, 0};
    }
    std::memcpy(w.block(kLetters, sizeof table).data(), &table, sizeof table);

    // A TGA of 32 bits a pixel, rows from the top: white, the letters in the coverage.
    constexpr uint32_t kHeader = 18;
    const std::span<uint8_t> tga = w.block(kPicture, kHeader + kSize * kSize * 4);
    w.differs(kPicture, uint32_t(tga.size()), "the key window's font picture is our own drawing");
    std::ranges::fill(tga, 0);
    tga[2] = 2;                                                             // not compressed, colours
    tga[13] = tga[15] = kSize >> 8;
    tga[16] = 32, tga[17] = 0x28;                                           // bits; from the top, 8 of coverage
    uint8_t* const pixels = tga.data() + kHeader;
    for (uint32_t i = 0; i < kSize * kSize; ++i) pixels[4 * i] = pixels[4 * i + 1] = pixels[4 * i + 2] = 255;
    const Source source = load(game);
    if (source.letters.empty()) {
        log::error(log::Cat::App, "Fonts/Arial_16 of the game is missing or damaged; the key window has no letters");
        return;
    }
    for (uint32_t sign = ' ' + 1; sign < 256; ++sign) draw_glyph(source, pixels, sign, kGlyphs[sign - ' ' + 1]);
}
} // namespace xmn::menus
