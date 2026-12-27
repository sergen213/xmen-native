// The memory card of the console. On a PC the library behind it writes a file, and nobody is asked.
#include "menus/original_sidecar.h"
#include "menus/saves.h"
#include "zge/files.h"
#include "zge/memory.h"
#include "zge/text.h"
#include "zge/text_table.h"
#include <algorithm>
#include <cstring>

namespace xmn::menus::sidecar {
namespace {
constexpr uint32_t kFileKind = 8;                           // first word of the memory for the file
constexpr uint32_t kZone = 0x207, kChoices = 16;
constexpr uint32_t kChoice = 12;                           // kind of message to the library
uint32_t word(const void* p) { return guest::to_guest(p); }
}

void Card::start() {
    auto* const file = static_cast<SavedGames*>(original::allocate(sizeof(SavedGames), kZone, original::kCardMemory));
    memory = {word(file)};
    file->unknown_00 = kFileKind;
    asks_before_saving = asks_before_deleting = 1;
    asks_before_loading = 0;
    const port::Temporary<original::CardFunctions> functions;
    *functions = original::kCardFunctions;
    id = original::register_card(&*functions);
    unknown_00 = 0;
    icon = {word(zge::load_file(original::kIconFile, &icon_bytes))};
    original::start_card_library();
}
void Card::stop() {
    if (original::card_library_runs()) {
        original::stop_card_library();
        original::destroy_card_library();
    }
    if (icon) original::release(icon.get());
    original::release(memory.get());
    memory = {};
}
void Card::begin(State s, Call done, Saves* of) {
    when_done = done;
    user = {word(of)};
    state = s;
    pictures_to_wait = 1;
}
void Card::find(Call done, Saves* of) {
    state = Finding;
    when_done = done;
    user = {word(of)};
    original::find_card(id, 0);
}
void Card::finish(int32_t r) {
    original::set_card_is_busy(0);
    state = Idle;
    pictures_to_wait = -1;
    if (when_done) when_done(user.get(), r);
}
void Card::library_is_done(int32_t r) {
    if (r == Aborted || state != Saving || !asks_before_saving || r == Done || r == Damaged) return finish(r);
    result = r;
    state = ShallSave;                                      // once more
    pictures_to_wait = 1;
}
void Card::choose(int32_t choice) {
    if (choice == Abort && (state == ShallSave || state == ShallAskToCancel || state == ShallLoad || state == ShallDelete || state == WasRemoved)) return finish(Aborted);
    switch (state) {
    case ShallSave: state = choice == Yes ? ShallWrite : HasCancelled; break;
    case ShallAskToCancel:
        if (choice == Yes) return finish(result);
        state = ShallSave;
        break;
    case ShallLoad: state = choice == Yes ? ShallRead : HasRefused; break;
    case ShallDelete: state = choice == IsGone ? WasRemoved : choice == Yes ? ShallErase : HasKept; break;
    case WasRemoved: return finish(Removed);
    default:
        if (choice == IsGone) original::choose_no_card_file();
        else original::choose_card_file(choice);
        // The message has two more words, which 0x47ea90 and 0x47eac0 take unset from their stack.
        for (auto& m : original::card_messages().all)
            if (m.kind == kChoice && m.value == choice) port::garbage(m.unknown_8, sizeof m.unknown_8);
        return;
    }
    pictures_to_wait = 1;
}
void Card::update() {
    if (pictures_to_wait == -1 || pictures_to_wait-- != 0) return;
    const port::Temporary<std::array<char, 0x100>> text;
    switch (state) {
    case ShallSave:
        if (asks_before_saving) {
            say(original::kAskSaving);
            ask(original::kYesOrNo, 0);
            result = Cancelled;
            return;
        }
        [[fallthrough]];
    case ShallWrite:
        state = Saving;
        return original::write_card(id, 0);
    case ShallAskToCancel: say(original::kAskCancelling); return ask(original::kYesOrNo, 0);
    case ShallLoad:
        if (asks_before_loading) {
            say(original::kAskLoading);
            return ask(original::kYesOrNo, 0);
        }
        [[fallthrough]];
    case ShallRead:
        zge::fill_bytes(memory.get(), 0, sizeof(SavedGames));
        state = Loading;
        return original::read_card(id, 0, 0);
    case ShallDelete:
        if (!asks_before_deleting) return;
        zge::insert_texts(text->data(), original::kAskDeleting);
        say(original::format_two_numbers(text->data(), word(name_of_game()), 0));
        return ask(original::kYesOrNo, 0);
    case ShallErase:
        state = Deleting;
        return original::delete_card_file(id, 0, is_last);
    case WasRemoved:
        zge::insert_texts(text->data(), original::kCardRemoved);
        say(original::format_two_numbers(text->data(), 1, 0));
        ask(original::kContinue, 0);
        result = Removed;
        return;
    case ShallFormat:
        state = Formatting;
        return original::format_card(id, 0);
    case HasCancelled: case HasRefused: case HasKept: return finish(Cancelled);
    default: return;
    }
}
void Card::say_as_it_is(const char* text) {
    if (show) show(show_context, text, nullptr, 0);
    std::strncpy(message, text, sizeof message);
    message[sizeof message - 1] = 0;
}
void Card::say(const char* text) {
    zge::copy_text(original::card_text(), text);
    std::strncpy(message, original::card_text(), sizeof message);
    message[sizeof message - 1] = 0;
}
int32_t split(Ptr<char>* to, int32_t room, char* text, const char* between) {
    const size_t length = std::strlen(between);
    if (!text || !*text || room <= 0) return 0;
    std::fill_n(to, room, Ptr<char>{});
    int32_t count = 0;
    do {
        to[count++] = {word(text)};
        char* const end = std::strstr(text, between);
        if (!end || !*end) break;
        *end = 0;
        if (!*between) break;
        text = end + length;
    } while (count < room);
    return count;
}
void Card::ask(const char* choices, uint32_t unknown) {
    if (!choices) return;
    const port::Temporary<std::array<char, 0x400>> text;
    const port::Temporary<std::array<Ptr<char>, kChoices>> parts;
    split(parts->data(), kChoices, zge::copy_text(text->data(), choices), original::kNewLine);
    if (show) show(show_context, message, parts->data(), unknown);
}
const char* Card::name_of_game() {
    if (!game[0]) zge::insert_texts(game, original::kGameName);
    return game;
}
} // namespace xmn::menus::sidecar
