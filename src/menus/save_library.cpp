#include "menus/save_library.h"
#include "menus/original_save_library.h"
#include "menus/program.h"
#include "menus/save_workers.h"
#include "zge/frame.h"
#include "zge/memory.h"
#include <atomic>
#include <cstring>

namespace xmn::menus::save_library {
namespace {
namespace old = sidecar::original::save_library;
namespace original = sidecar::original;
using guest::addr;
using guest::ref;
constexpr uint32_t kPlaces = 20, kStackOfThread = 0x4000, kListOrder = 0x3f, kSourceLine = 0xe9;
zge::List& file_types() { return ref<zge::List>(old::kFileTypes); }
Queue* queue(addr variable) { return guest::ptr<Queue>(ref<addr>(variable)); }
Queue* create_queue() {
    auto* const q = static_cast<Queue*>(zge::engine_heap().allocate(16, sizeof(Queue)));
    q->room = kPlaces;
    q->next = 0;
    for (Message& m : q->all) m.kind = 0;
    return q;
}
void release_queue(addr variable) {
    if (!ref<addr>(variable)) return;
    zge::engine_heap().release(queue(variable));
    ref<addr>(variable) = 0;
}
// The functions of the file type of this number become the current ones, and hear that something begins.
void use_type(uint32_t number) {
    for (zge::Link* l = file_types().first.get(); l; l = l->next.get()) {
        auto* const type = static_cast<FileType*>(l);
        if (type->id != number) continue;
        ref<addr>(old::kCurrentType) = guest::to_guest(&type->functions);
        if (const addr begins = type->functions.at[Begins]) port::Original<void()>::call(begins, port::Convention::Cdecl);
        return;
    }
}
void start_thread(addr run) {
    ref<uint32_t>(old::kWorker) = original::call_windows<uint32_t>(old::kCreateThread, 0u, kStackOfThread, run, 0u, 0u, 0u);
}
template <class... A> void call(addr function, A... args) { port::Original<void(A...)>::call(function, port::Convention::Cdecl, args...); }
}

// Into the first free place from the one that the reader takes next. Waits while all are taken; 0 if the queue has none.
Message* place_in(Queue* q, const Message& message) {
    if (!q->room) return nullptr;
    for (uint32_t at = q->next;;) {
        Message& place = q->all[at];
        if (!std::atomic_ref(place.kind).load(std::memory_order_acquire)) {
            // The kind goes in last, so that the reader on the other thread finds the whole message.
            place.value = message.value;
            place.second = message.second;
            place.third = message.third;
            std::atomic_ref(place.kind).store(message.kind, std::memory_order_release);
            return &place;
        }
        if (++at >= q->room) at = 0;
    }
}
bool take(Queue* q, Message* to) {
    Message& place = q->all[q->next];
    if (!std::atomic_ref(place.kind).load(std::memory_order_acquire)) return false;
    *to = place;
    std::atomic_ref(place.kind).store(0, std::memory_order_release);
    if (++q->next >= q->room) q->next = 0;
    return true;
}

uint32_t register_file_type(const Functions* functions) {
    if (ref<uint32_t>(old::kNotYetInitialized)) {
        file_types() = {};
        ref<uint32_t>(old::kNotYetInitialized) = 0;
    }
    auto* const type = static_cast<FileType*>(zge::engine_heap().allocate(16, sizeof(FileType)));
    type->id = ref<uint32_t>(old::kNextTypeNumber)++;
    type->functions = *functions;
    zge::push_back(&file_types(), type);
    return type->id;
}
void unregister_file_types() {
    while (zge::Link* const l = file_types().first.get()) {
        zge::remove(&file_types(), l);
        zge::engine_heap().release(l);
    }
    ref<addr>(old::kCurrentType) = 0;
}
void start() {
    zge::engine_heap();                                    // it may have to be made first
    ref<addr>(old::kCurrentType) = 0;
    ref<addr>(old::kEvents) = guest::to_guest(create_queue());
    ref<addr>(old::kAnswers) = guest::to_guest(create_queue());
    zge::FrameCall* const reader = zge::add_to(guest::ptr<zge::FrameList>(old::kUpdateList), kListOrder, old::kProcessEvents, nullptr,
                                               guest::ptr<const char>(old::kSourceFile), kSourceLine);
    ref<addr>(old::kFrameCall) = guest::to_guest(reader);
    program::set_save_folders(guest::ptr<const char>(old::kSaveFolder), guest::ptr<const char>(original::kSaveName.at));
    ref<uint32_t>(old::kRuns) = 1;
}
uint32_t runs() { return ref<uint32_t>(old::kRuns); }
void destroy() {
    if (!runs()) return;
    zge::remove_frame_call(guest::ptr<zge::FrameCall>(ref<addr>(old::kFrameCall)));
    release_queue(old::kEvents);
    release_queue(old::kAnswers);
    ref<uint32_t>(old::kRuns) = 0;
}

int process_events() {
    if (ref<uint32_t>(old::kWorker)) original::call_windows<void>(old::kSleep, 1u);
    for (Message m; take(queue(old::kEvents), &m);) {
        const addr current = ref<addr>(old::kCurrentType);
        const auto function = [&](Slot slot) { return current ? guest::ref<Functions>(current).at[slot] : 0; };
        switch (m.kind) {
        case 0xb: if (const addr f = function(OnEvent11)) call(f, m.value, m.second); break;
        case TextAsItIs: if (const addr f = function(SayAsItIs)) call(f, m.value); break;
        case Question: if (const addr f = function(Ask)) call(f, m.value, m.third, 1); break;
        case Text: if (const addr f = function(Say)) call(f, m.value); break;
        case 0x11: if (const addr f = function(Ask)) call(f, m.value, m.third, 0); break;
        case 0x12: if (const addr f = function(OnEvent18)) call(f, m.value); break;
        case 0x13: if (const addr f = function(ChooseFile)) call(f, m.value); break;
        case 0x14: if (const addr f = function(OnEvent20)) call(f, m.value); break;
        default:                                            // the task is over; what follows waits for the next frame
            if (const addr f = function(Done)) call(f, m.kind);
            return 1;
        }
    }
    return 1;
}

void find_file(uint32_t type, uint32_t) {
    use_type(type);
    start_thread(old::kFindThread);
}
void write_file(uint32_t type, uint32_t) {
    use_type(type);
    start_thread(old::kWriteThread);
}
void delete_file(uint32_t type, uint32_t, uint32_t is_last) {
    use_type(type);
    ref<uint32_t>(old::kDeletesLast) = is_last;
    ref<uint32_t>(old::kAsksBeforeLoading) = 0;
    start_thread(old::kDeleteThread);
}
void read_file(uint32_t type, uint32_t, uint32_t asks_first) {
    use_type(type);
    ref<uint32_t>(old::kAsksBeforeLoading) = asks_first;
    start_thread(old::kReadThread);
}
void format_card(uint32_t, uint32_t) { start_thread(old::kFormatThread); }

int post(Queue* q, const Message* message) { return place_in(q, *message) ? 1 : 0; }
// The original leaves the two other words of the message as its stack had them; nobody reads them.
void answer(int32_t choice) {
    if (Message* const place = place_in(queue(old::kAnswers), {kAnswer, choice, 0, 0})) port::garbage(&place->second, 2 * sizeof place->second);
}
void answer_gone() { answer(-1); }
} // namespace xmn::menus::save_library
