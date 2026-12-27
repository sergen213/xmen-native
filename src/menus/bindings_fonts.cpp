#include "menus/bindings.h"
#include "menus/fonts.h"
#include "zge/bind.h"

namespace xmn::menus {
namespace {
using port::function;
using port::registers;
using zge::plain;
using At = port::At;

// ---- the same functions in the form that callers of the original expect
void draw(Font* f, TextStyle* s, const char* text) { draw_text(f, s, text, nullptr); }
void lines(const char* text, Font* f, TextStyle* s, float width, float height, int32_t first_line, int32_t* count, uint32_t draws) { draw_lines_of_text(text, f, s, width, height, first_line, count, draws != 0); }
int32_t obey_(const char* command, TextStyle* s, uint32_t changes_style) { return obey(command, s, changes_style != 0); }

constexpr port::Binding kFonts[] = {
    function<&use_button_font>(0x481a80, "menus::use_button_font"),
    function<&name_button>(0x481a90, "menus::name_button"),
    function<&make_font>(0x481b10, "menus::make_font"),
    function<&release_font>(0x481ca0, "menus::release_font"),
    registers<plain<&Font::find_materials>, At::None, At::Edi>(0x481e10, "menus::Font::find_materials"),
    registers<plain<&Font::glyph>, At::Eax, At::Esi, At::Ecx>(0x481e60, "menus::Font::glyph"),
    registers<&obey_, At::Eax, At::Eax>(0x481eb0, "menus::obey_command_in_text"),
    function<&measure_text>(0x482210, "menus::measure_text"),
    registers<plain<&Font::space>, At::Xmm0, At::Ecx>(0x482600, "menus::Font::space"),
    function<&draw>(0x482660, "menus::draw_text_now"),
    registers<&lines, At::None, At::Edx>(0x482680, "menus::draw_lines_of_text"),
    function<&draw_letters>(0x482bf0, "menus::draw_letters"),
    registers<&add_letter, At::None, At::Stack, At::Stack, At::Edi, At::Esi>(0x482c30, "menus::add_letter"),
    function<zge::pick<void(Font*, TextStyle*, const char*, Ptr<TextQuad>*)>(&draw_text)>(0x483220, "menus::draw_text"),
    function<&read_texts_of_scene>(0x433050, "menus::read_texts_of_scene"),
};
} // namespace
std::vector<std::span<const port::Binding>> bindings_of_fonts() { return {kFonts}; }
} // namespace xmn::menus
