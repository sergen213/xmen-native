#include "menus/save_workers.h"
#include "core/log.h"
#include "menus/original_save_library.h"
#include "menus/program.h"
#include "zge/original.h"
#include "zge/text.h"
#include "zge/text_table.h"
#include "core/c_library.h"
#include <cstring>

namespace xmn::menus::save_library {
namespace {
namespace old = sidecar::original::save_library;
namespace original = sidecar::original;
using guest::addr;
using guest::ref;
constexpr uint32_t kPath = 0x104, kRead = 0x80000000u, kWrite = 0x40000000u, kShareRead = 1, kCreateAlways = 2, kOpenExisting = 3, kNormalFile = 0x80, kNoFile = ~0u;
constexpr const char* kData = "Data.Dat";
constexpr const char* kPicture = "saveimage.dat";
struct Path { char text[kPath]; };

uint32_t& started() { return ref<uint32_t>(old::kStepStarted); }
uint32_t now() { return ref<uint32_t>(old::kClock); }
void sleep(uint32_t milliseconds) { original::call_windows<void>(old::kSleep, milliseconds); }
void close_file(uint32_t file) { original::call_windows<void>(old::kCloseHandle, file); }
uint32_t open_file(const char* path, uint32_t access, uint32_t disposition) {
    return original::call_windows<uint32_t>(old::kCreateFile, path, access, kShareRead, 0u, disposition, kNormalFile, 0u);
}
int write_bytes(uint32_t file, const void* from, uint32_t bytes, uint32_t* written) {
    return original::call_windows<int>(old::kWriteFile, file, from, bytes, written, 0u);
}
void read_bytes(uint32_t file, void* to, uint32_t bytes, uint32_t* read) { original::call_windows<void>(old::kReadFile, file, to, bytes, read, 0u); }
// The step lasts at least this long, so that its text can be read.
void last_at_least(uint32_t milliseconds) {
    if (const uint32_t at = now(); at - started() < milliseconds) sleep(started() - at + milliseconds);
}
// The functions of the current file type, which the program has registered.
template <class R, class... A> R program(Slot slot, A... args) {
    return port::Original<R(A...)>::call(guest::ref<Functions>(ref<addr>(old::kCurrentType)).at[slot], port::Convention::Cdecl, args...);
}
void show(const char* text) {
    const port::Temporary<uint32_t> none;
    show_text_as_it_is(text, guest::to_guest(&*none));
}
void show(const char* text, uint32_t value) {
    const port::Temporary<uint32_t> values;
    *values = value;
    show_text_as_it_is(text, guest::to_guest(&*values));
}
// With the name that the program has for the saved game.
void show_about_game(const char* text) { show(text, guest::to_guest(program<const char*>(NameOfGame))); }
int32_t ask_choices(addr choices) { return ask(guest::ptr<const char>(choices), 0, 0); }
// The words that the original leaves as its stack had them; nobody reads them.
void send(const Message& message, bool value_is_set) {
    Message* const place = place_in(guest::ptr<Queue>(ref<addr>(old::kEvents)), message);
    if (!place) return;
    if (!value_is_set) port::garbage(&place->value, sizeof place->value);
    port::garbage(&place->second, sizeof place->second);
}
void send_text(uint32_t kind, addr assembled, addr finished, const char* text, addr values) {
    zge::insert_texts(guest::ptr<char>(assembled), text);
    c_library::format(guest::ptr<char>(finished), guest::ptr<const char>(assembled), guest::ptr<const uint32_t>(values));
    if (Message* const place = place_in(guest::ptr<Queue>(ref<addr>(old::kEvents)), {kind, static_cast<int32_t>(finished), 0, 0}))
        port::garbage(&place->second, 2 * sizeof place->second);
}
// The last message of a task and the end of its thread.
void end_task(uint32_t result) {
    if (Message* const place = place_in(guest::ptr<Queue>(ref<addr>(old::kEvents)), {result, 0, 0, 0}))
        port::garbage(&place->value, 3 * sizeof place->value);
    ref<uint32_t>(old::kWorker) = 0;
}
// The saved game as the console's library knows it, or none.
const old::FoundSave* look_for_save() {
    auto* const found = guest::ptr<old::FoundSave>(old::kFound);
    const uint32_t search = old::find_first_save_game(guest::ptr<const char>(old::kRoot), found);
    if (search == kNoFile) return nullptr;
    old::close_find(search);
    return found;
}
void join(char* to, const char* folder, const char* file) { std::strcat(std::strcpy(to, folder), file); }
uint32_t blocks(uint32_t bytes) { return (bytes + 0x3fff) >> 14; }
} // namespace

void show_text_as_it_is(const char* text, addr values) { send_text(TextAsItIs, old::kAssembledAsItIs, old::kShownAsItIs, text, values); }
void show_text(const char* text, addr values) { send_text(Text, old::kAssembled, old::kShown, text, values); }

int32_t ask(const char* choices, uint32_t passed_on, addr goes_on) {
    Queue* const events = guest::ptr<Queue>(ref<addr>(old::kEvents));
    Queue* const answers = guest::ptr<Queue>(ref<addr>(old::kAnswers));
    if (Message* const place = place_in(events, {Question, static_cast<int32_t>(guest::to_guest(choices)), 0, passed_on}))
        port::garbage(&place->second, sizeof place->second);
    int32_t answer = 0;                                    // set before the loop ends
    for (bool answered = false; !answered;) {
        Message message;
        if (goes_on && !port::Original<int()>::call(goes_on, port::Convention::Cdecl)) {
            while (take(answers, &message)) {}
            send({Question, 0, 0, 0}, true);
            return -2;
        }
        if (take(answers, &message)) {
            answer = message.value;
            answered = message.kind == kAnswer;
        }
        sleep(16);
    }
    return answer;
}

void watch_card(addr watcher, addr put_in, addr taken_out) {
    ref<addr>(old::kCardWatcher) = watcher;
    ref<addr>(old::kCardPutIn) = put_in;
    ref<addr>(old::kCardTakenOut) = taken_out;
}
void set_card_is_busy(uint32_t busy) { ref<uint32_t>(old::kCardBusy) = busy; }

void widen(const char* from, char16_t* to) {
    const size_t length = std::strlen(from);
    for (size_t i = 0; i < length; ++i) to[i] = static_cast<char16_t>(static_cast<int8_t>(from[i])); // as the original: the sign spreads
    to[length] = 0;
}

uint32_t free_blocks() {
    struct DiskSpace { uint32_t available[2], total_free[2], total[2]; char folder[0x100]; };
    static_assert(sizeof(DiskSpace) == 0x118);
    const port::Temporary<DiskSpace> space;
    program::folder_of_player("", "", space->folder, sizeof space->folder);
    original::call_windows<void>(old::kGetDiskFreeSpace, static_cast<const char*>(space->folder), static_cast<uint32_t*>(space->available), static_cast<uint32_t*>(space->total), static_cast<uint32_t*>(space->total_free));
    const uint64_t available = space->available[0] | static_cast<uint64_t>(space->available[1]) << 32;
    return static_cast<uint32_t>((available + 0x3fff) >> 14);
}

uint32_t make_room(uint32_t only_if_new) {
    const uint32_t free = free_blocks();
    const uint32_t picture = blocks(program<uint32_t>(ImageBytes)), data = blocks(program<uint32_t>(DataBytes));
    const uint32_t needed = picture + data + 2;
    if (only_if_new && look_for_save()) return Finished;
    if (free >= needed) return Finished;
    for (;;) {
        show("$MEMCARD_LOWSPACE", needed - free);
        if (!ask_choices(old::kContinueWithout)) return WithoutSaving;
    }
}

uint32_t prepare_save() {
    show("$MEMCARD_CHECKING_HDD");
    started() = now();
    const old::FoundSave* const found = look_for_save();
    last_at_least(1);
    if (found) return Finished;
    if (const uint32_t room = make_room(0); room != Finished) return room;
    struct Names { char narrow[kPath]; char16_t wide[0x100]; };
    const port::Temporary<Names> names;
    zge::copy_text(names->narrow, zge::text(zge::name_hash(0, "XBOX_GAME_PROGRESS")));
    widen(names->narrow, names->wide);
    const char* const root = guest::ptr<const char>(old::kRoot);
    // 4: open it if it is there. The path of the new folder goes over the narrow name.
    if (!old::create_save_game(root, names->wide, 4, 1, names->narrow, kPath)) return Finished;
    old::delete_save_game(root, names->wide);
    return Failed;
}

uint32_t find_saved_game(uint32_t may_retry) {
    show("$MEMCARD_CHECKING_HDD");
    started() = now();
    const old::FoundSave* const found = look_for_save();
    last_at_least(1000);
    if (found) return Finished;
    if (!may_retry) {
        show_about_game("$MEMCARD_LOADING_NOTFOUND");
        sleep(1);
        return Declined;
    }
    show_about_game("$MEMCARD_LOADING_RETRY");
    const int32_t answer = ask_choices(old::kRetryOrCancel);
    return !answer ? Retry : answer == 1 || answer == -1 ? Declined : Failed;
}

// The first word of Data.Dat is the console's signature. Its functions are empty on the PC (0x4b9370 returns -1, 0x6d6400 0 and writes
// nothing), so the original writes what its stack held (0x47f830) and reads it into a word that it never looks at (0x47f650). What it held is an
// address on the stack of the saving thread (0x16??fea0 in the campaign's saves, another in each run). We write 0: the two files differ in these
// four bytes only, and each version loads the other's.
int write_data(const char* path) {
    const uint32_t file = open_file(path, kWrite, kCreateAlways);
    if (file == kNoFile) return 0;
    const port::Temporary<uint32_t> signature, written;
    int complete = 0;
    if (write_bytes(file, &*signature, 4, &*written)) {
        const uint32_t bytes = program<uint32_t>(DataBytes);
        const void* const data = program<const void*>(Data);
        complete = write_bytes(file, data, bytes, &*written) != 0;
    }
    close_file(file);                                      // the host puts the new file in the place of the old one now
    return complete;
}

int write_picture(const char* path) {
    const uint32_t file = open_file(path, kWrite, kCreateAlways);
    if (file == kNoFile) return 0;
    const port::Temporary<uint32_t> written;
    const uint32_t bytes = program<uint32_t>(ImageBytes);
    const void* const picture = program<const void*>(Image);
    const int complete = write_bytes(file, picture, bytes, &*written) != 0;
    close_file(file);
    return complete;
}

uint32_t write_saved_game(uint32_t is_deletion) {
    show(is_deletion ? "$MEMCARD_DELETING" : "$MEMCARD_SAVING_SHORT");
    started() = now();
    const old::FoundSave* const found = look_for_save();
    if (!found) return Failed;                             // the folder has just gone; the original makes a path from a null pointer
    const port::Temporary<Path> path;
    // The original deletes Data.Dat here. Without that the host replaces the file in one step, and a complete one exists always.
    join(path->text, found->folder, kData);
    if (!write_data(path->text)) return Failed;
    join(path->text, found->folder, kPicture);
    if (!write_picture(path->text)) return Failed;
    last_at_least(1);
    show(is_deletion ? "$MEMCARD_DELETING_SUCCESS" : "$MEMCARD_SAVING_SUCCESS");
    ask_choices(old::kContinue);
    return Finished;
}

uint32_t read_saved_game() {
    show("$MEMCARD_LOADING_SHORT");
    const old::FoundSave* const found = look_for_save();
    if (!found) return Failed;
    const port::Temporary<Path> path;
    join(path->text, found->folder, kData);
    if (const uint32_t file = open_file(path->text, kRead, kOpenExisting); file != kNoFile) {
        const port::Temporary<uint32_t> high;
        const uint32_t size = original::call_windows<uint32_t>(old::kGetFileSize, file, &*high);
        const uint32_t right = program<uint32_t>(DataBytes) + 4;
        if (size == right) {
            const port::Temporary<uint32_t> signature, read;
            read_bytes(file, &*signature, 4, &*read);
            const uint32_t bytes = program<uint32_t>(DataBytes);
            void* const data = program<void*>(Data);
            read_bytes(file, data, bytes, &*read);
            close_file(file);
            sleep(1);
            show("$MEMCARD_LOADING_SUCCESS");
            return Finished;
        }
        // The original closes the file here, reads from it all the same and says that it has loaded.
        log::error(log::Cat::Saves, "Data.Dat has {} bytes instead of {}; it is not loaded", size, right);
        close_file(file);
    }
    sleep(1);
    show_about_game("$MEMCARD_LOADING_FAILED");
    ask_choices(old::kContinue);
    return Failed;
}

uint32_t find_thread(uint32_t) {
    show("$MEMCARD_STARTUPCHECK");
    sleep(1);
    end_task(make_room(1) == Finished ? Finished : WithoutSaving);
    return 0;
}

uint32_t write_thread(uint32_t) {
    for (;;) {
        uint32_t result = prepare_save();
        if (result == Finished) result = write_saved_game(0);
        if (result == Retry) continue;
        if (result == Failed) {
            show_about_game("$MEMCARD_SAVING_FAILED");
            if (!ask_choices(old::kRetryOrContinue)) continue;
            result = WithoutSaving;
        }
        end_task(result);
        return 0;
    }
}

uint32_t read_thread(uint32_t) {
    if (ref<uint32_t>(old::kAsksBeforeLoading)) {
        show_about_game("$MEMCARD_LOAD_CONFIRM");
        if (ask_choices(old::kOkOrNo)) {
            end_task(Declined);
            return 0;
        }
    }
    uint32_t result;
    do result = find_saved_game(program<uint32_t>(MayBeMissing) == 0);
    while (result == Retry);
    if (result == Finished) result = read_saved_game();
    end_task(result);
    return 0;
}

// The last profile goes with its folder; of the others the rest is written again.
uint32_t delete_thread(uint32_t) {
    uint32_t result;
    do {
        if (ref<uint32_t>(old::kDeletesLast)) {
            show("$MEMCARD_CHECKING_HDD");
            started() = now();
            const old::FoundSave* const found = look_for_save();
            sleep(1);
            show("$MEMCARD_DELETING");
            started() = now();
            // Without a saved game the original takes the name from a null pointer.
            result = found && !old::delete_save_game(guest::ptr<const char>(old::kRoot), found->name) ? Finished : Failed;
            last_at_least(1);
            started() = now();
            show(result == Finished ? "$MEMCARD_DELETING_SUCCESS" : "$MEMCARD_DELETING_FAILED");
            ask_choices(old::kContinue);
        } else {
            result = prepare_save();
            if (result == Finished) result = write_saved_game(1);
            if (result != Finished) {
                show("$MEMCARD_DELETING_FAILED");
                ask_choices(old::kContinue);
            }
        }
    } while (result == Retry);
    end_task(result);
    return 0;
}

uint32_t format_thread(uint32_t word) {
    const port::Temporary<uint32_t> none;
    show_text(program<const char*>(FormatQuestion), guest::to_guest(&*none));
    const char* const choices = program<const char*>(FormatChoices, 0);
    const int32_t answer = ask(choices, 0, 0);
    const uint32_t result = program<uint32_t>(FormatAnswer, answer);
    if (!result) return write_thread(word);
    end_task(result);
    return 0;
}

} // namespace xmn::menus::save_library
