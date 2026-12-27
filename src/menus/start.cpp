#include "menus/start.h"
#include "menus/actions.h"
#include "menus/components.h"
#include "menus/original.h"
#include "menus/script.h"
#include "zge/files.h"
#include <algorithm>

namespace xmn::menus {
namespace {
const char* file_of_language(uint32_t l) { return guest::ref<Ptr<const char>>(original::kLanguageFiles + l * 4).get(); }
constexpr uint32_t kLanguageFiles = 12;
}

void open_library() {
    auto& m = original::menus();
    if (!m.pack_users) application()->pack = {guest::to_guest(zge::open_pack(original::kLibraryPath))};
    ++m.pack_users;
}
void close_library() {
    auto& m = original::menus();
    if (m.pack_users == 1) {
        zge::close(application()->pack.get());
        application()->pack = {};
    }
    --m.pack_users;
}
void set_language(uint32_t l) {
    if (l < std::size(original::kLanguages) && original::kLanguages[l].at) application()->language.Slot::set_text(original::kLanguages[l]);
}
void load_language() {
    int32_t most = 0;
    for (uint32_t i = 0; i < kLanguageFiles; ++i) if (const char* const file = file_of_language(i)) most = std::max(uint32_t(most), uint32_t(zge::number_in_header(file)));
    auto* const texts = static_cast<zge::TextTable*>(original::allocate_texts(uint32_t(most)));
    original::menus().texts = {guest::to_guest(texts)};
    zge::load_texts(texts, file_of_language(original::language()));
    zge::use_texts(original::menus().texts.get());
}
void change_language(uint32_t l) {
    zge::use_texts(nullptr);
    zge::load_texts(original::menus().texts.get(), file_of_language(l));
    zge::use_texts(original::menus().texts.get());
    set_language(l);
    application()->texts = original::menus().texts;
}
void start_menus() {
    load_language();
    original::menu_memory_place() = {guest::to_guest(create_memory(0x100000, nullptr))};
    auto* const room = static_cast<Application*>(take(sizeof(Application)));
    Application* const app = room ? room->construct() : nullptr;
    original::application() = {guest::to_guest(app)};
    original::root_of_menus() = {guest::to_guest(app)};
    app->play_accept = original::kSoundCallbacks[0];
    app->play_back = original::kSoundCallbacks[1];
    app->play_move = original::kSoundCallbacks[2];
    app->play_change = original::kSoundCallbacks[3];
    app->play_refused = original::kSoundCallbacks[4];
    app->texts = original::menus().texts;
    open_library();
    set_language(original::language());
    root()->load(original::common_reader(), app->pack.get(), original::kCommonScript);
    original::menus().console = {guest::to_guest(find(root(), "UI_Common.Console"))};
    original::menus().assertion = {guest::to_guest(find(root(), "UI_Common.Assert"))};
    use_button_font(guest::ptr<Font>(font_of(original::menu_library(), original::kButtonFont)));
    close_library();
    for (const auto& b : original::kButtonNames) name_button(b.name, int32_t(b.number));
}
void end_menus() {
    zge::use_texts(nullptr);
    zge::release_texts(original::menus().texts.get());
    original::menus().texts = {};
    if (Slot* const app = root()) port::virtual_call<void>(app, 0, 1u);
    original::menus().console = original::menus().assertion = {};
}
void raise_assertion() {
    Slot* s = original::menus().assertion.get();
    if (!s || !find(s, "Visible")->whole()) return;
    for (Slot* in = s->parent.get(); in; s = in, in = in->parent.get()) while (in->raise(s)) {}
}
void play_menu_sound(uint32_t name) {
    struct Sound { uint32_t unknown_00[2]; };
    const port::Temporary<Sound> sound;
    const addr at = guest::to_guest(&*sound);
    world::original::construct_speech_sound(at, 0);
    world::original::name_sound(&*sound, name, 0, 1);
    world::original::play_sound(&*sound, nullptr, 0, 0, 1);
    world::original::destruct_speech_sound(at);
}
} // namespace xmn::menus
