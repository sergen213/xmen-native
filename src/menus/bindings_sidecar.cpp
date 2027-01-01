#include "image/start.h"
#include "menus/original.h"
#include "zge/files.h"
#include "sidecar/package.h"
#include "sidecar/runtime.h"
#include "sidecar/services.h"
#include "menus/bindings.h"
#include "menus/front_end.h"
#include "menus/original_sidecar.h"
#include "menus/save_library.h"
#include "menus/sidecar_behavior.h"
#include "menus/sidecar_library.h"
#include "menus/sidecar_map.h"
#include "menus/sidecar_text.h"
#include "zge/bind.h"
#include "zge/math.h"
#include "zge/memory.h"
#include "zge/renderer.h"
#include "zge/text.h"
#include "zge/text_table.h"
#include <array>
#include <bit>
#include <cmath>

namespace xmn::menus {
namespace sidecar {
namespace {
namespace old = original;
using port::function;
using port::method;
using zge::pick;
using zge::plain;
using zge::ptr_to;

// ---- the same functions in the form that callers of the original expect
// The mode is on the stack, 32 bytes; a parameter takes at most 8 of them.
int32_t push_screen_mode(ScreenModes* to, uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
    return to->push(std::bit_cast<ScreenMode>(std::array<uint64_t, 4>{a, b, c, d}));
}
int has_font(const TextLayout* t) { return t->has_font(); }
void clear_glyphs(List<PlacedGlyph>* l) { clear(l); }
void clear_all_lines(List<Line>* l) { clear(l); }
void add_glyph(List<PlacedGlyph>* to, Ptr<PlacedGlyph>* made, const PlacedGlyph* from) { *made = ptr_to(add(to, from->glyph.get(), from->x)); }
void remove_line(List<Line>* l, const Ptr<Line>* i) { remove(l, i->get()); }
template <class M, void (*Clear)(M*)> void clear_map(M* m) { Clear(m); }
template <class M, void (*Clear)(M*)> M* destroy_map(M* m, uint32_t with_memory) {
    Clear(m);
    if (with_memory & 1) zge::operator_delete(m);
    return m;
}
AllFonts* original_fonts() { return old::fonts().get(); }
void set_fonts(AllFonts* f) { old::fonts() = ptr_to(f); }

const Glyph* glyph_of(const TextLayout* t, uint16_t letter) { return t->chart->glyph(letter); }

// The end of the empty screen mode that ScreenModes::mode() hands out: its text is emptied.
void end_empty_screen_mode() { guest::ref<uint8_t>(0x8ddaf8) = 0; }

constexpr port::Binding kMaps[] = {
    method<&glyph_of>(0x60c120, "sidecar::TextLayout::glyph"),
    method<&destroy_nodes<int32_t, int32_t>>(0x60c2a0, "sidecar::Distances::destroy_nodes"),
    method<&insert_node<int32_t, int32_t>>(0x60c360, "sidecar::Distances::insert_node"),
    method<&insert_new<int32_t, int32_t>>(0x60c4c0, "sidecar::Distances::insert_new"),
    method<&add_line>(0x60c680, "sidecar::add_line"),
    method<&entry<int32_t, int32_t>>(0x60c700, "sidecar::Distances::entry"),
    method<&insert_node<int32_t, Distances>>(0x60cad0, "sidecar::Pairs::insert_node"),
    method<&destroy_nodes<int32_t, Distances>>(0x60cb40, "sidecar::Pairs::destroy_nodes"),
    method<&insert_new<int32_t, Distances>>(0x60cd10, "sidecar::Pairs::insert_new"),
    method<&entry<int32_t, Distances>>(0x60cfe0, "sidecar::Pairs::entry"),
    method<&insert_node<uint32_t, Pairs>>(0x60d140, "sidecar::Fonts::insert_node"),
    method<&insert_new<uint32_t, Pairs>>(0x60d1c0, "sidecar::Fonts::insert_new"),
    method<&destroy_nodes<uint32_t, Pairs>>(0x60d290, "sidecar::Fonts::destroy_nodes"),
    method<&entry<uint32_t, Pairs>>(0x60d300, "sidecar::Fonts::entry"),
};
constexpr port::Binding kText[] = {
    function<&unescape>(0x60bea0, "sidecar::unescape"),
    function<&original_fonts>(0x60c0f0, "sidecar::fonts"),
    function<&set_fonts>(0x60c100, "sidecar::set_fonts"),
    method<&has_font>(0x60c110, "sidecar::TextLayout::has_font"),
    method<plain<&TextLayout::clear_lines>>(0x60cb90, "sidecar::TextLayout::clear_lines"),
    method<plain<&PlacedGlyph::edges>>(0x60c1b0, "sidecar::PlacedGlyph::edges"),
    method<&clear_glyphs>(0x60c250, "sidecar::clear_glyphs"),
    method<plain<&TextLayout::rows>>(0x60c2f0, "sidecar::TextLayout::rows"),
    method<&add_glyph>(0x60c3c0, "sidecar::add_glyph"),
    method<&clear_map<Distances, &clear>>(0x60c440, "sidecar::Distances::clear"),
    method<&destroy_map<Distances, &clear>>(0x60c4a0, "sidecar::Distances::destroy"),
    method<plain<&Pairs::distance>>(0x60c540, "sidecar::Pairs::distance"),
    method<plain<&Line::edges>>(0x60c5a0, "sidecar::Line::edges"),
    method<plain<&TextLayout::edges>>(0x60c610, "sidecar::TextLayout::edges"),
    method<plain<&TextLayout::new_line>>(0x60c770, "sidecar::TextLayout::new_line"),
    method<plain<&TextLayout::add_glyphs>>(0x60c7d0, "sidecar::TextLayout::add_glyphs"),
    method<plain<&TextLayout::align>>(0x60c940, "sidecar::TextLayout::align"),
    method<&remove_line>(0x60ca20, "sidecar::remove_line"),
    method<&clear_all_lines>(0x60ca80, "sidecar::clear_all_lines"),
    method<plain<&TextLayout::set_format>>(0x60cba0, "sidecar::TextLayout::set_format"),
    method<plain<&TextLayout::add_word>>(0x60cbf0, "sidecar::TextLayout::add_word"),
    method<plain<&TextLayout::construct>>(0x60cdd0, "sidecar::TextLayout::construct"),
    method<plain<&TextLayout::destruct>>(0x60ce00, "sidecar::TextLayout::destruct"),
    method<plain<&TextLayout::set_text>>(0x60ce40, "sidecar::TextLayout::set_text"),
    method<&destroy_map<Pairs, &clear>>(0x60d080, "sidecar::Pairs::destroy"),
    method<plain<&Pairs::read>>(0x60d0c0, "sidecar::Pairs::read"),
    method<&pairs_of>(0x60d3b0, "sidecar::pairs_of"),
    method<&destroy_map<Fonts, &clear>>(0x60d400, "sidecar::Fonts::destroy"),
    function<pick<void(AllFonts*)>(&destroy)>(0x60d440, "sidecar::destroy_fonts"),
    function<&make_fonts>(0x60d490, "sidecar::make_fonts"),
    method<plain<&TextLayout::set_font>>(0x60d4e0, "sidecar::TextLayout::set_font"),
};

// ---- memory card. The library asks for some of its variables through functions.
Card& card() { return old::card(); }
void set_card_messages(decltype(Card::show) show, addr context) { card().show = show, card().show_context = context; }
int card_is(int32_t state) { return card().state == state; }
template <uint32_t Which> int run_card_hook() { return card().hooks[Which] ? card().hooks[Which]() : 0; }
void stop_card() { card().stop(); }
template <Card::State S> void begin(Card::Call done, Saves* s) { card().begin(S, done, s); }
void begin_deleting(uint32_t is_last, Card::Call done, Saves* s) {
    card().is_last = is_last;
    card().begin(Card::ShallDelete, done, s);
}
void find_card(Card::Call done, Saves* s) { card().find(done, s); }
bool is_card_memory(const void* p) { return p != nullptr; }
uint32_t card_bytes() { return sizeof(SavedGames); }
SavedGames* card_memory() { return card().memory.get(); }
const char* card_game() { return card().name_of_game(); }
const char* card_save_name() { return old::kSaveName; }
uint32_t icon_bytes() { return card().icon_bytes; }
void* icon() { return card().icon.get(); }
void finish_card(int32_t result) { card().finish(result); }
void card_library_is_done(int32_t result) { card().library_is_done(result); }
void say_as_it_is(const char* t) { card().say_as_it_is(t); }
void say(const char* t) { card().say(t); }
void ask(const char* choices, uint32_t passed_on) { card().ask(choices, passed_on); }
void choose_first_card_file() { save_library::answer(0); }
void choose(int32_t c) { card().choose(c); }
void set_brightness(int32_t percent) { zge::set_picture(float(x87(percent) * 0.02f), 1, 1); }
void update_card() { card().update(); }
const char* progress_text() { return zge::text(zge::name_hash(0, old::kProgressText)); }
void start_card() { card().start(); }
void reset_profile(Profile* p, uint32_t keeps_rest) { p->reset(keeps_rest); }

constexpr port::Binding kCard[] = {
    function<&set_card_messages>(0x60d590, "sidecar::set_card_messages"),
    function<&card_is>(0x60d5b0, "sidecar::card_is"),
    function<&run_card_hook<0>>(0x60d5d0, "sidecar::run_card_hook_0"),
    function<&run_card_hook<1>>(0x60d5e0, "sidecar::run_card_hook_1"),
    function<&run_card_hook<2>>(0x60d5f0, "sidecar::run_card_hook_2"),
    function<&stop_card>(0x60d600, "sidecar::Card::stop"),
    function<&begin<Card::ShallSave>>(0x60d640, "sidecar::Card::begin_saving"),
    function<&begin<Card::ShallRead>>(0x60d670, "sidecar::Card::begin_reading"),
    function<&begin_deleting>(0x60d6a0, "sidecar::Card::begin_deleting"),
    function<&find_card>(0x60d6e0, "sidecar::Card::find"),
    function<&is_card_memory>(0x60d720, "sidecar::is_card_memory"),
    function<&card_bytes>(0x60d730, "sidecar::card_bytes"),
    function<&card_memory>(0x60d740, "sidecar::card_memory"),
    function<&card_game>(0x60d750, "sidecar::Card::name_of_game"),
    function<&card_save_name>(0x60d780, "sidecar::card_save_name"),
    function<&icon_bytes>(0x60d790, "sidecar::icon_bytes"),
    function<&icon>(0x60d7a0, "sidecar::icon"),
    function<&finish_card>(0x60d7b0, "sidecar::Card::finish"),
    function<&card_library_is_done>(0x60d7f0, "sidecar::Card::library_is_done"),
    function<&split>(0x60d8a0, "sidecar::split"),
    function<&say_as_it_is>(0x60d920, "sidecar::Card::say_as_it_is"),
    function<&say>(0x60d960, "sidecar::Card::say"),
    function<&ask>(0x60d990, "sidecar::Card::ask"),
    function<&choose_first_card_file>(0x60da10, "sidecar::choose_first_card_file"),
    function<&choose>(0x60da20, "sidecar::Card::choose"),
    function<&set_brightness>(0x60db50, "sidecar::set_brightness"),
    function<&update_card>(0x60db80, "sidecar::Card::update"),
    function<&progress_text>(0x60de40, "sidecar::progress_text"),
    function<&reset_profile>(0x60de60, "sidecar::Profile::reset"),
    function<&start_card>(0x60dfc0, "sidecar::Card::start"),
};

// ---- behaviors and their factories
template <const Kind& K> Factory* make_factory(Factory* f, uint32_t) { *f = {K.factory_table, 0}; return f; }
template <const Kind& K> Factory* copy_factory(Factory* f, const Factory* from) { *f = {K.factory_table, from->users}; return f; }
Factory* assign_factory(Factory* f, const Factory* from) { f->users = from->users; return f; }
template <const Kind& K> void release_factory(Factory* f) { if (!--f->users) sidecar::release(f, {K.source, K.made_at}); }
void* construct(Text* t, addr, void* s) { return t->construct(static_cast<const TextStyle*>(s)); }
template <class B, const Kind& K> B* construct_behavior(B* b, addr, void* s) {
    b->table = K.table;
    if constexpr (requires { b->style.value; }) b->style.value = guest::to_guest(s);
    if constexpr (requires { b->never_set; }) b->never_set = 0;
    return b;
}
template <class B, const Kind& K> void* create(Factory*, addr unused, void* style) {
    auto* const b = static_cast<B*>(sidecar::take(sizeof(B), {K.source, K.made_at}));
    if (!b) return nullptr;
    if constexpr (std::is_same_v<B, Text>) return construct(b, unused, style);
    else return construct_behavior<B, K>(b, unused, style);
}
template <const Kind& K> void destroy_behavior(addr* b) {
    *b = old::kNoBehaviorTable;
    sidecar::release(b, {K.source, K.deleted_at});
}
void destruct_behavior(addr* b) { *b = old::kNoBehaviorTable; }
void destroy_text(Text* t) {
    t->destruct();
    sidecar::release(t, {old::kText.source, old::kText.deleted_at});
}
void* memory_service() { return xmn::sidecar::memory_service_instance().get(); }

constexpr port::Binding kBehaviors[] = {
    method<&destruct_behavior>(0x60b920, "sidecar::Behavior::destruct"),
    function<&memory_service>(0x60bb70, "sidecar::memory_service"),
    function<&register_behaviors>(0x60f850, "sidecar::register_behaviors"),
    method<&assign_factory>(0x60be60, "sidecar::Factory::assign"),
    method<&release_factory<old::kCanvas>>(0x60b930, "sidecar::release_canvas_factory"),
    method<plain<&Canvas::hear>>(0x60b960, "sidecar::Canvas::hear"),
    method<&make_factory<old::kCanvas>>(0x60bac0, "sidecar::make_canvas_factory"),
    method<&create<Canvas, old::kCanvas>>(0x60bae0, "sidecar::create_canvas"),
    method<&copy_factory<old::kCanvas>>(0x60bb20, "sidecar::copy_canvas_factory"),
    method<&destroy_behavior<old::kCanvas>>(0x60bb40, "sidecar::Canvas::destroy"),
    method<&release_factory<old::kFullFilm>>(0x60bb90, "sidecar::release_full_film_factory"),
    method<plain<&FullFilm::hear>>(0x60bbc0, "sidecar::FullFilm::hear"),
    method<&make_factory<old::kFullFilm>>(0x60bbe0, "sidecar::make_full_film_factory"),
    method<&create<FullFilm, old::kFullFilm>>(0x60bc00, "sidecar::create_full_film"),
    method<&copy_factory<old::kFullFilm>>(0x60bc40, "sidecar::copy_full_film_factory"),
    method<&destroy_behavior<old::kFullFilm>>(0x60bc60, "sidecar::FullFilm::destroy"),
    method<&release_factory<old::kImage>>(0x60bc90, "sidecar::release_image_factory"),
    method<plain<&Image::hear>>(0x60bcc0, "sidecar::Image::hear"),
    method<&make_factory<old::kImage>>(0x60bde0, "sidecar::make_image_factory"),
    method<&create<Image, old::kImage>>(0x60be00, "sidecar::create_image"),
    method<&copy_factory<old::kImage>>(0x60be40, "sidecar::copy_image_factory"),
    method<&destroy_behavior<old::kImage>>(0x60be70, "sidecar::Image::destroy"),
    method<&release_factory<old::kModel>>(0x60e0e0, "sidecar::release_model_factory"),
    method<plain<&Model::hear>>(0x60e110, "sidecar::Model::hear"),
    method<&make_factory<old::kModel>>(0x60e150, "sidecar::make_model_factory"),
    method<&create<Model, old::kModel>>(0x60e170, "sidecar::create_model"),
    method<&copy_factory<old::kModel>>(0x60e1b0, "sidecar::copy_model_factory"),
    method<&destroy_behavior<old::kModel>>(0x60e1d0, "sidecar::Model::destroy"),
    method<&release_factory<old::kText>>(0x60e2b0, "sidecar::release_text_factory"),
    method<&make_factory<old::kTransform>>(0x60e2e0, "sidecar::make_transform_factory"),
    method<&release_factory<old::kTransform>>(0x60e300, "sidecar::release_transform_factory"),
    method<&copy_factory<old::kTransform>>(0x60e330, "sidecar::copy_transform_factory"),
    method<&make_factory<old::kWindowFilm>>(0x60e350, "sidecar::make_window_film_factory"),
    method<&release_factory<old::kWindowFilm>>(0x60e370, "sidecar::release_window_film_factory"),
    method<&copy_factory<old::kWindowFilm>>(0x60e3a0, "sidecar::copy_window_film_factory"),
    method<&make_factory<old::kScene>>(0x60e3c0, "sidecar::make_scene_factory"),
    method<&release_factory<old::kScene>>(0x60e3e0, "sidecar::release_scene_factory"),
    method<&copy_factory<old::kScene>>(0x60e410, "sidecar::copy_scene_factory"),
    method<&make_factory<old::kMesh>>(0x60e430, "sidecar::make_mesh_factory"),
    method<&release_factory<old::kMesh>>(0x60e450, "sidecar::release_mesh_factory"),
    method<&copy_factory<old::kMesh>>(0x60e480, "sidecar::copy_mesh_factory"),
    method<&make_factory<old::kNothing>>(0x60e6b0, "sidecar::make_nothing_factory"),
    method<&release_factory<old::kNothing>>(0x60e6d0, "sidecar::release_nothing_factory"),
    method<plain<&Nothing::hear>>(0x60e700, "sidecar::Nothing::hear"),
    method<&copy_factory<old::kNothing>>(0x60e710, "sidecar::copy_nothing_factory"),
    method<&make_factory<old::kText>>(0x60e730, "sidecar::make_text_factory"),
    method<&create<Text, old::kText>>(0x60e750, "sidecar::create_text"),
    method<&copy_factory<old::kText>>(0x60e780, "sidecar::copy_text_factory"),
    method<&create<Transform, old::kTransform>>(0x60e7a0, "sidecar::create_transform"),
    method<&create<WindowFilm, old::kWindowFilm>>(0x60e7d0, "sidecar::create_window_film"),
    method<&create<Scene, old::kScene>>(0x60e800, "sidecar::create_scene"),
    method<&create<Mesh, old::kMesh>>(0x60e830, "sidecar::create_mesh"),
    method<&create<Nothing, old::kNothing>>(0x60f7d0, "sidecar::create_nothing"),
    method<&destroy_behavior<old::kNothing>>(0x60f810, "sidecar::Nothing::destroy"),
    method<&construct_behavior<Scene, old::kScene>>(0x610d00, "sidecar::Scene::construct"),
    method<plain<&Scene::hear>>(0x610d20, "sidecar::Scene::hear"),
    method<&destroy_behavior<old::kScene>>(0x610db0, "sidecar::Scene::destroy"),
    method<&construct>(0x613300, "sidecar::Text::construct"),
    method<plain<&Text::set_font>>(0x6133e0, "sidecar::Text::set_font"),
    method<plain<&Text::prepare>>(0x613420, "sidecar::Text::prepare"),
    method<plain<&Text::destruct>>(0x613490, "sidecar::Text::destruct"),
    method<plain<&Text::text>>(0x6134f0, "sidecar::Text::text"),
    method<&destroy_text>(0x613540, "sidecar::Text::destroy"),
    method<plain<&Text::draw>>(0x613580, "sidecar::Text::draw"),
    method<plain<&Text::hear>>(0x613740, "sidecar::Text::hear"),
    method<&construct_behavior<Transform, old::kTransform>>(0x6139f0, "sidecar::Transform::construct"),
    method<plain<&Transform::hear>>(0x613a10, "sidecar::Transform::hear"),
    method<&destroy_behavior<old::kTransform>>(0x613c40, "sidecar::Transform::destroy"),
    method<&construct_behavior<WindowFilm, old::kWindowFilm>>(0x613c70, "sidecar::WindowFilm::construct"),
    method<plain<&WindowFilm::hear>>(0x613c90, "sidecar::WindowFilm::hear"),
    method<&destroy_behavior<old::kWindowFilm>>(0x613cb0, "sidecar::WindowFilm::destroy"),
    method<&construct_behavior<Mesh, old::kMesh>>(0x613cf0, "sidecar::Mesh::construct"),
    method<plain<&Mesh::hear>>(0x613d10, "sidecar::Mesh::hear"),
    method<&destroy_behavior<old::kMesh>>(0x613df0, "sidecar::Mesh::destroy"),
};

// ---- drawing
Matrix* multiply(const Matrix* a, Matrix* to, const Matrix* b) { *to = product(*a, *b); return to; }
void multiply_tint(RenderContext* c, float red, float green, float blue, float alpha) { c->multiply_tint({red, green, blue, alpha}); }
void fill(RenderContext* c, float left, float top, float right, float bottom, uint32_t) { c->fill(left, top, right, bottom); }
void draw_part(RenderContext* c, float left, float top, float right, float bottom, uint32_t, float part_left, float part_top, float part_right, float part_bottom, uint32_t is_turned) {
    c->draw_part({left, top, right, bottom}, {part_left, part_top, part_right, part_bottom}, is_turned != 0);
}
void insert_texture(Textures* t, Ptr<Textures::Node>* made, const uint32_t* key, const Texture* v) { *made = ptr_to(t->insert(*key, *v)); }
Texture* texture_at(Textures* t, const uint32_t* key) {
    if (Textures::Node* const n = t->find(*key)) return &n->value;
    Texture* const made = &t->insert(*key, {})->value;
    port::garbage(made, sizeof *made);                      // 0x610212 passes four words of its stack, which the caller overwrites
    return made;
}
void link_texture(Textures::Node* n, Textures::Node* root) { Textures t{{0, ptr_to(root)}}; t.link(n); }
void remove_texture(Textures* t, const Ptr<Textures::Node>* n) { t->remove(n->get()); }
void give_back_textures(Textures*, Textures::Node* n) { Textures t{{0, ptr_to(n)}}; t.clear(); }
Textures* destroy_textures(Textures* t, uint32_t with_memory) {
    t->table = old::kTexturesTable;
    t->clear();
    if (with_memory & 1) zge::operator_delete(t);
    return t;
}
RenderContext* of_loader(addr* loader) { return reinterpret_cast<RenderContext*>(loader - 1); }
int load_texture(addr* loader, Resource* r) { return of_loader(loader)->load(r); }
void unload_texture(addr* loader, Resource* r) { of_loader(loader)->unload(r); }
int load_picture_of(RenderContext* c, Resource* r) { return c->load(r); }
int begin_picture(RenderContext* c, void* p) { return c->begin(p); }
int attach_context(RenderContext* c) { return c->attach(); }
int detach_context(RenderContext* c) { return c->detach(); }
RenderContext* destroy_context(RenderContext* c, uint32_t with_memory) {
    c->destruct();
    if (with_memory & 1) zge::operator_delete(c);
    return c;
}

constexpr port::Binding kDrawing[] = {
    method<&multiply>(0x60e4a0, "sidecar::product"),
    method<plain<&RenderContext::move>>(0x60e560, "sidecar::RenderContext::move"),
    method<plain<&RenderContext::scale>>(0x60e5e0, "sidecar::RenderContext::scale"),
    method<&multiply_tint>(0x60e660, "sidecar::RenderContext::multiply_tint"),
    method<&detach_context>(0x60e860, "sidecar::RenderContext::detach"),
    method<plain<&RenderContext::push_matrix>>(0x60e8a0, "sidecar::RenderContext::push_matrix"),
    method<plain<&RenderContext::pop_matrix>>(0x60e8d0, "sidecar::RenderContext::pop_matrix"),
    method<plain<&RenderContext::push_area>>(0x60e900, "sidecar::RenderContext::push_area"),
    method<plain<&RenderContext::pop_area>>(0x60eba0, "sidecar::RenderContext::pop_area"),
    method<plain<&RenderContext::push_tint>>(0x60ec20, "sidecar::RenderContext::push_tint"),
    method<plain<&RenderContext::pop_tint>>(0x60ec60, "sidecar::RenderContext::pop_tint"),
    method<&fill>(0x60eca0, "sidecar::RenderContext::fill"),
    method<&draw_part>(0x60f0c0, "sidecar::RenderContext::draw_part"),
    method<&remove_texture>(0x60ff00, "sidecar::Textures::remove"),
    port::function_std<&link_texture>(0x610010, "sidecar::Textures::link"),
    method<&give_back_textures>(0x610070, "sidecar::Textures::give_back_all"),
    method<&attach_context>(0x6100b0, "sidecar::RenderContext::attach"),
    method<&insert_texture>(0x610130, "sidecar::Textures::insert"),
    method<&texture_at>(0x6101d0, "sidecar::Textures::at"),
    method<&load_picture_of>(0x610240, "sidecar::RenderContext::load"),
    method<plain<&RenderContext::unload>>(0x610480, "sidecar::RenderContext::unload"),
    method<&load_texture>(0x610510, "sidecar::load_texture"),
    method<&unload_texture>(0x610530, "sidecar::unload_texture"),
    method<&begin_picture>(0x610540, "sidecar::RenderContext::begin"),
    method<plain<&RenderContext::use>>(0x610740, "sidecar::RenderContext::use"),
    method<plain<&RenderContext::draw>>(0x6107b0, "sidecar::RenderContext::draw"),
    method<&destroy_textures>(0x610a10, "sidecar::Textures::destroy"),
    method<plain<&RenderContext::construct>>(0x610a70, "sidecar::RenderContext::construct"),
    method<plain<&RenderContext::destruct>>(0x610ac0, "sidecar::RenderContext::destruct"),
    method<&destroy_context>(0x610c10, "sidecar::RenderContext::destroy"),
    method<plain<&TextureNodes::fill>>(0x611270, "sidecar::TextureNodes::fill"),
};

// ---- the host of the library
Allocator* construct_allocator(Allocator* a) { *a = {old::kAllocatorTable, 0}; return a; }
template <class A> void* take_from(A* a, uint32_t bytes, uint32_t alignment, addr, uint32_t) { return a->take(bytes, alignment); }
template <class A> void* resize_in(A* a, void* p, uint32_t bytes, uint32_t alignment, addr, uint32_t) { return a->resize(p, bytes, alignment); }
template <class A> void release_in(A* a, void* p, addr, uint32_t) { a->release(p); }
void start_script_allocator(ScriptAllocator* a, const char*) { a->start(); }
void end_script_allocator(ScriptAllocator* a, const char*) { a->end(); }
addr take_windows_memory(void*, uint32_t bytes, uint32_t, addr, uint32_t) { return old::call_windows<addr>(old::kTakeWindowsMemory, 0u, bytes); }
addr resize_windows_memory(void*, addr, uint32_t, uint32_t, addr, uint32_t) { return 0; }
void release_windows_memory(void*, addr p, addr, uint32_t) { old::call_windows<addr>(old::kReleaseWindowsMemory, p); }
void write_log(void*, const char*) {}                       // the original looks for some words in it and does nothing with the answer
void* destroy_log(addr* log, uint32_t with_memory) {
    *log = old::kNoLogTable;
    if (with_memory & 1) zge::operator_delete(log);
    return log;
}
int resolve_path(Host*, char* scheme, addr, char* path, addr) {
    zge::copy_text(scheme, old::kScheme);
    zge::copy_text(path, old::joined_path(old::kPackageFolder, path));
    return 1;
}
Host* destroy_host(Host* h, uint32_t with_memory) {
    h->destruct();
    if (with_memory & 1) zge::operator_delete(h);
    return h;
}
void* log_service() { return xmn::sidecar::log_service(); }
void* package_service() { return xmn::sidecar::package_manager(); }
int draw_host(Host* h) { return h->draw(); }
void use_first_pad_of(Host*) { use_first_pad(); }
void use_pad_that_starts_of(Host*) { use_pad_that_starts(); }

// Mathematics of the scripts, on the x87 stack in the original
x87 split_number(float v, int32_t* power) { int p; const double part = std::frexp(double(v), &p); *power = p; return part; }
x87 join_number(float v, int32_t power) { return std::ldexp(double(v), power); }
x87 remainder(float v, float by) { return std::fmod(double(v), double(by)); }
x87 power_of_e(float v) { return zge::exponential(v); }
x87 logarithm(float v) { return zge::natural_logarithm(v); }

int seek_storage(Storage* s, uint32_t, int32_t to, void* done) {
    zge::seek(s->file.get(), to);
    if (done) port::virtual_call<void>(done, 0, s, 1u, 1u);
    return 1;
}
int read_storage(Storage* s, char* to, uint32_t bytes, void* done) {
    constexpr uint32_t kPiece = 0x200000;
    do {
        const uint32_t now = std::min(bytes, kPiece);
        zge::read(s->file.get(), to, now);
        to += now;
        bytes -= now;
    } while (bytes);
    if (done) port::virtual_call<void>(done, 0, s, 0u, 1u);
    return 1;
}
int close_storage(Storage* s, void* done) {
    if (done) port::virtual_call<void>(done, 0, s, 2u, 1u);
    return 1;
}
template <auto Ask> int ask_storage(Storage* s, uint32_t* to) {
    const port::Temporary<uint32_t> answer;
    Ask(s->file.get(), &*answer, 0);
    *to = *answer;
    return 1;
}
int place_in_storage(zge::File* f, uint32_t* to, addr done) { return zge::position(f, to, done); }
void add_storage_user(Storage* s) { ++s->users; }
int open_storage(Storage* s, const char* path) { return s->open(path); }

constexpr port::Binding kHost[] = {
    method<&construct_allocator>(0x610c30, "sidecar::Allocator::construct"),
    method<&take_from<Allocator>>(0x610c40, "sidecar::Allocator::take"),
    method<&release_in<Allocator>>(0x610c70, "sidecar::Allocator::release"),
    method<&resize_in<Allocator>>(0x610c90, "sidecar::Allocator::resize"),
    method<&end_script_allocator>(0x610de0, "sidecar::ScriptAllocator::end"),
    method<plain<&ScriptAllocator::count_pictures>>(0x610e20, "sidecar::ScriptAllocator::count_pictures"),
    method<&take_from<ScriptAllocator>>(0x610e40, "sidecar::ScriptAllocator::take"),
    method<&start_script_allocator>(0x610ea0, "sidecar::ScriptAllocator::start"),
    method<&release_in<ScriptAllocator>>(0x610f30, "sidecar::ScriptAllocator::release"),
    method<&resize_in<ScriptAllocator>>(0x610f80, "sidecar::ScriptAllocator::resize"),
    method<&resize_windows_memory>(0x611070, "sidecar::resize_windows_memory"),
    method<&release_windows_memory>(0x611080, "sidecar::release_windows_memory"),
    method<&write_log>(0x611090, "sidecar::write_log"),
    method<&destroy_log>(0x6110e0, "sidecar::destroy_log"),
    function<&split_number>(0x611100, "sidecar::split_number"),
    function<&join_number>(0x611120, "sidecar::join_number"),
    function<&power_of_e>(0x611140, "sidecar::power_of_e"),
    function<&remainder>(0x611160, "sidecar::remainder"),
    function<&logarithm>(0x611170, "sidecar::logarithm"),
    function<&widen>(0x611180, "sidecar::widen"),
    function<&narrow>(0x6111b0, "sidecar::narrow"),
    method<plain<&Host::destruct>>(0x6111e0, "sidecar::Host::destruct"),
    method<&use_first_pad_of>(0x611210, "sidecar::use_first_pad"),
    method<&resolve_path>(0x611230, "sidecar::resolve_path"),
    function<&log_service>(0x6112c0, "sidecar::log_service"),
    function<&package_service>(0x6112e0, "sidecar::package_service"),
    function<&draw_host>(0x611300, "sidecar::Host::draw"),
    method<plain<&ScriptAllocator::construct>>(0x611340, "sidecar::ScriptAllocator::construct"),
    method<&use_pad_that_starts_of>(0x611390, "sidecar::use_pad_that_starts"),
    method<plain<&Host::open>>(0x6113f0, "sidecar::Host::open"),
    method<plain<&Host::construct>>(0x611530, "sidecar::Host::construct"),
    method<&destroy_host>(0x611580, "sidecar::Host::destroy"),
    method<plain<&Host::start>>(0x6115c0, "sidecar::Host::start"),
    method<plain<&Host::end>>(0x6117d0, "sidecar::Host::end"),
    method<plain<&Host::update>>(0x611910, "sidecar::Host::update"),
    method<&take_windows_memory>(0x613ce0, "sidecar::take_windows_memory"),
    method<plain<&PackageFactory::create>>(0x616aa0, "sidecar::PackageFactory::create"),
    method<plain<&Storage::construct>>(0x616b70, "sidecar::Storage::construct"),
    method<&open_storage>(0x616b90, "sidecar::Storage::open"),
    method<&seek_storage>(0x616bc0, "sidecar::Storage::seek"),
    method<&read_storage>(0x616c00, "sidecar::Storage::read"),
    method<&close_storage>(0x616c60, "sidecar::Storage::close"),
    method<&ask_storage<&place_in_storage>>(0x616c80, "sidecar::Storage::place"),
    method<&ask_storage<&zge::size>>(0x616cb0, "sidecar::Storage::size"),
    method<&add_storage_user>(0x616ce0, "sidecar::Storage::add_user"),
    method<plain<&Storage::remove_user>>(0x616cf0, "sidecar::Storage::remove_user"),
};

// ---- profiles and the front end itself
Progress* progress() { return &old::progress(); }
Progress* checkpoint() { return &old::checkpoint(); }
template <class T, T StartValues::*Value> T start_value() { return old::start_values().*Value; }
template <class T, T StartValues::*Value> void set_start_value(T v) { old::start_values().*Value = v; }
uint32_t saving_failed() { return old::saving_failed(); }
void set_saving_failed(uint32_t v) { old::saving_failed() = v; }
bool add_value(Listener* l, const char* path, int32_t kind, uint32_t) { return l->add(path, kind); }
int32_t number_of_value(Listener* l, const char* name, int32_t otherwise) { return l->number(name, otherwise); }
int start_front_end(FrontEnd* f) { return f->start(); }
int update_whole_front_end(FrontEnd* f, float seconds) { return f->update(seconds); }
void text_changed(FrontEnd* f, const char* name, const char16_t* text, uint32_t) { f->text_changed(name, text); }
void add_level(FrontEnd* f, int32_t number, const char* title, const Ptr<const char>* stages, int32_t count) { f->add_level(number, title, stages, count); }
Script* destroy_script_listener(char* listener, uint32_t with_memory) { return reinterpret_cast<Script*>(listener - offsetof(Script, listener_table))->destroy(with_memory); }
int attach_hardware(Hardware* h, Tree* t) { return h->attach(t); }
int attach_settings(SettingsMenu* m, Tree* t) { return m->attach(t); }
int attach_saves(Saves* s, Tree* t) { return s->attach(t); }
int attach_unused(Listener* l, Tree* t) { l->tree = ptr_to(t); return 1; }
void set_much_later(FrontEnd* f, const char* name, int32_t value, uint32_t pictures) { f->set_much_later(name, value, pictures); }
void find_profiles(Saves* s, uint32_t) { s->find_profiles(); }

constexpr port::Binding kFrontEnd[] = {
    function<&progress>(0x611bf0, "sidecar::progress"),
    function<&checkpoint>(0x611c00, "sidecar::checkpoint"),
    function<&sidecar::saved_games>(0x611c10, "sidecar::saved_games"),
    function<&profile>(0x611c20, "sidecar::profile"),
    function<&profile_look>(0x611c40, "sidecar::profile_look"),
    function<&settings>(0x611c70, "sidecar::settings"),
    function<&set_first_screen>(0x611ca0, "sidecar::set_first_screen"),
    function<&start_value<int32_t, &StartValues::first_screen>>(0x611cc0, "sidecar::first_screen"),
    function<&set_start_value<uint32_t, &StartValues::debug_is_on>>(0x611cd0, "sidecar::set_debug"),
    function<&start_value<uint32_t, &StartValues::debug_is_on>>(0x611ce0, "sidecar::debug_is_on"),
    function<&set_start_value<uint32_t, &StartValues::has_scenes>>(0x611cf0, "sidecar::set_scenes"),
    function<&start_value<uint32_t, &StartValues::has_scenes>>(0x611d00, "sidecar::has_scenes"),
    function<&take_fresh_start>(0x611d10, "sidecar::take_fresh_start"),
    function<&start_value<uint8_t, &StartValues::mission_is_won>>(0x611d30, "sidecar::mission_is_won"),
    function<&set_checkpoint>(0x611d40, "sidecar::set_checkpoint"),
    function<&clear_checkpoint>(0x611d70, "sidecar::clear_checkpoint"),
    function<&saving_failed>(0x611d90, "sidecar::saving_failed"),
    function<&set_saving_failed>(0x611da0, "sidecar::set_saving_failed"),
    function<&result_of_mission>(0x611db0, "sidecar::result_of_mission"),
    function<&prepare_first_start>(0x611df0, "sidecar::prepare_first_start"),
    function<&end_mission>(0x611e20, "sidecar::end_mission"),
    method<&add_value>(0x611e80, "sidecar::Listener::add"),
    method<plain<&Listener::text>>(0x611ef0, "sidecar::Listener::text"),
    method<&number_of_value>(0x611fb0, "sidecar::Listener::number"),
    port::registers<&language_of_tree, port::At::Eax, port::At::Eax>(0x611fe0, "sidecar::language_of_tree"),
    method<&add_level>(0x612030, "sidecar::FrontEnd::add_level"),
    method<plain<&FrontEnd::list_levels>>(0x6122a0, "sidecar::FrontEnd::list_levels"),
    method<&update_whole_front_end>(0x612360, "sidecar::FrontEnd::update"),
    method<plain<&Script::construct>>(0x6123d0, "sidecar::Script::construct"),
    method<&destroy_script_listener>(0x612400, "sidecar::Script::destroy_listener"),
    method<plain<&FrontEnd::construct>>(0x612410, "sidecar::FrontEnd::construct"),
    method<plain<&FrontEnd::destruct>>(0x612520, "sidecar::FrontEnd::destruct"),
    function<&update_front_end>(0x612590, "sidecar::update_front_end"),
    method<plain<&FrontEnd::run_script>>(0x612610, "sidecar::FrontEnd::run_script"),
    function<&leave_front_end>(0x612730, "sidecar::leave_front_end"),
    method<&start_front_end>(0x612770, "sidecar::FrontEnd::start"),
    method<&text_changed>(0x612bd0, "sidecar::FrontEnd::text_changed"),
    method<plain<&FrontEnd::number_changed>>(0x612fd0, "sidecar::FrontEnd::number_changed"),
    method<plain<&Script::destroy>>(0x613220, "sidecar::Script::destroy"),
    method<plain<&Script::destruct>>(0x613250, "sidecar::Script::destruct"),
    function<&enter_front_end>(0x613290, "sidecar::enter_front_end"),
    method<&attach_hardware>(0x613e20, "sidecar::Hardware::attach"),
    method<plain<&Hardware::changed>>(0x613e40, "sidecar::Hardware::changed"),
    method<plain<&Hardware::update>>(0x613ff0, "sidecar::Hardware::update"),
    method<&set_much_later>(0x6144d0, "sidecar::FrontEnd::set_much_later"),
    method<&attach_saves>(0x614500, "sidecar::Saves::attach"),
    function<&read_back>(0x614620, "sidecar::read_back"),
    function<&show_missions>(0x614bc0, "sidecar::show_missions"),
    function<&show_samplings>(0x614c40, "sidecar::show_samplings"),
    function<&card_put_in>(0x614d10, "sidecar::card_put_in"),
    function<&card_taken_out>(0x614d50, "sidecar::card_taken_out"),
    function<&show_profile>(0x614da0, "sidecar::show_profile"),
    method<plain<&ScreenModes::mode>>(0x6151f0, "sidecar::ScreenModes::mode"),
    function<&end_empty_screen_mode>(0x7a4700, "sidecar::end_empty_screen_mode"),
    method<&push_screen_mode>(0x61f3a0, "sidecar::ScreenModes::push"),
    function<&saved>(0x615240, "sidecar::saved"),
    method<plain<&Saves::save>>(0x615290, "sidecar::Saves::save"),
    function<&show_resolutions>(0x6152e0, "sidecar::show_resolutions"),
    function<&sidecar::show>(0x615510, "sidecar::show"),
    method<plain<&Saves::replace_damaged>>(0x6156c0, "sidecar::Saves::replace_damaged"),
    function<&loaded>(0x6157d0, "sidecar::loaded"),
    method<plain<&Saves::start_empty>>(0x6158b0, "sidecar::Saves::start_empty"),
    function<&found>(0x615960, "sidecar::found"),
    method<&find_profiles>(0x615990, "sidecar::Saves::find_profiles"),
    function<&deleted>(0x6159c0, "sidecar::deleted"),
    method<plain<&Saves::update>>(0x615bc0, "sidecar::Saves::update"),
    method<plain<&Saves::load>>(0x615de0, "sidecar::Saves::load"),
    method<plain<&Saves::delete_chosen>>(0x615e40, "sidecar::Saves::delete_chosen"),
    method<plain<&Saves::changed>>(0x615ef0, "sidecar::Saves::changed"),
    method<&attach_unused>(0x616160, "sidecar::Listener::attach"),
    method<&attach_settings>(0x616170, "sidecar::SettingsMenu::attach"),
    method<plain<&SettingsMenu::changed>>(0x616370, "sidecar::SettingsMenu::changed"),
};
std::vector<std::span<const port::Binding>> tables() { return {kText, kMaps, kCard, kBehaviors, kDrawing, kHost, kFrontEnd}; }
} // namespace
} // namespace sidecar
std::vector<std::span<const port::Binding>> bindings_of_front_end() { return sidecar::tables(); }
} // namespace xmn::menus

// ---- class tables (image/start.h): where the code expects them, their classes, and what each entry runs, by name
namespace xmn::menus {
namespace {
const image::Type SidecarSDK_CRenderContext_type{".?AVCRenderContext@SidecarSDK@@"};
const image::Table context_table{sidecar::original::kContextTable, &SidecarSDK_CRenderContext_type, {image::bound("sidecar::RenderContext::begin"), image::bound("sidecar::RenderContext::destroy")}};
} // namespace
} // namespace xmn::menus
