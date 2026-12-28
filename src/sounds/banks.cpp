#include "sounds/banks.h"
#include "sounds/channels.h"
#include <cstring>
#include <limits>

namespace xmn::sounds {
using namespace original;
namespace {
template <class T> void place(Ptr<T>& p, addr base) { p.value += base; }
uint32_t& counted(uint32_t kind) { return ref<uint32_t>(kCounts + kind * 4); } // of everything that is loaded
void count_all(const Tables& t, bool more) {
    const auto add = [&](uint32_t kind, uint32_t n) { counted(kind) += more ? n : 0u - n; };
    add(0, t.tone_count);
    add(1, t.sample_count);
    if (!more) add(2, t.file_count);                       // the files are added when their samples are
    add(4, t.track_count);
    add(5, t.cue_count);
    add(7, t.settings_count);
    add(8, t.stream_count);
    add(9, t.bus_count);
}
const Named* find_name(const Named* first, uint32_t count, uint32_t name) {
    while (count) {
        const Named* const middle = first + count / 2;
        if (middle->name == name) return middle;
        if (name > middle->name) { first = middle + 1; --count; }
        count /= 2;
    }
    return nullptr;
}
template <class T> T* find_in(Ptr<Named> names, uint32_t count, Ptr<T> all, uint32_t name) {
    const Named* const n = find_name(names.get(), count, name);
    return n && n->index != ~0u ? all.get() + n->index : nullptr;
}
template <class T> T* checked(T* t, Ptr<T> all, uint32_t count) {
    const addr at = guest::to_guest(t);
    return at >= all.value && at < all.value + count * sizeof(T) && (at - all.value) % sizeof(T) == 0 ? t : nullptr;
}
void close_one(uint32_t number) {
    Bank& b = bank(number);
    Tables& t = *b.tables;
    for (int32_t i = int32_t(t.tone_count); i-- > 0;) stop_slots_of(t.tones.get() + i);
    release_cached();
    for (int32_t i = int32_t(t.sample_count); i-- > 0;) {
        const SampleData* const d = t.samples.get()[i].data.get();
        if (!d) continue;
        if (d->memory) c_free(d->memory);
        c_free(guest::to_guest(t.samples.get()[i].data.get()));
    }
    if (b.flags & Bank::OwnsMemory) zge::engine_heap().release(b.tables.get());
    count_all(t, false);
    b.flags = 0;
}
}
FileInfo* file_info(const Sample& s, uint32_t number) {
    auto* const info = guest::ptr<FileInfo>(kFileInfo);
    const SampleFile& f = tables_of(number).files.get()[s.file];
    *info = {keep<const char>(bank(number).path), f.offset, f.bytes};
    return info;
}
const Sample* sample_of(const Tone& t) { return t.sample == 0xffff ? nullptr : tables_of(t.bank).samples.get() + t.sample; }

uint32_t open_bank(const char* path, uint32_t with_samples, uint16_t* number) {
    enum : uint32_t { NoFile = 1, Unreadable, Empty };
    constexpr uint32_t kRead = 0x80000000, kShared = 1, kExisting = 3, kNormal = 0x80, kFromEnd = 2;
    struct Start { uint32_t magic, platform, reserved, end, rest[29]; };
    static_assert(sizeof(Start) == 0x84);
    *number = 0xffff;
    const addr file = call_system<addr>(kCreateFile, path, kRead, kShared, 0u, kExisting, kNormal, 0u);
    if (file == ~0u) return NoFile;
    const port::Temporary<uint32_t> done;
    uint32_t bytes;
    if (with_samples) bytes = call_system<uint32_t>(kSetFilePointer, file, 0u, 0u, kFromEnd);
    else {
        const port::Temporary<Start> start;
        call_system<uint32_t>(kReadFile, file, &*start, uint32_t(sizeof(Start)), &*done, 0u);
        bytes = start->end;
    }
    call_system<uint32_t>(kSetFilePointer, file, 0u, 0u, 0u);
    void* const memory = bytes ? zge::engine_heap().allocate(16, bytes) : nullptr;
    uint32_t failure = memory ? 0u : uint32_t(Empty);
    if (memory) {
        call_system<uint32_t>(kReadFile, file, memory, bytes, &*done, 0u);
        failure = *done == bytes ? prepare_bank(number, with_samples, memory) : uint32_t(Unreadable);
        if (failure) zge::engine_heap().release(memory);
    }
    if (!failure) {
        Bank& b = bank(*number);
        b.flags |= Bank::OwnsMemory;
        auto* const t = static_cast<Tables*>(memory);
        if (with_samples) shrink_block(memory, t->end);    // the samples have been decoded into memory of their own
        else std::strcpy(b.path, path);
    }
    call_system<uint32_t>(kCloseHandle, file);
    return failure;
}
void close_bank(uint32_t number) {
    if (uint16_t(number) != Bank::kAll) return close_one(uint16_t(number));
    for (uint32_t i = 0; i < Bank::kMost; ++i) if (bank(i).flags & Bank::Used) close_one(i);
}
Stream* find_stream(uint32_t number, uint32_t name) { const Tables& t = tables_of(uint16_t(number)); return find_in(t.stream_names, t.stream_count, t.streams, name); }
Tone* find_tone(uint32_t number, uint32_t name) { const Tables& t = tables_of(uint16_t(number)); return find_in(t.tone_names, t.tone_count, t.tones, name); }
Cue* find_cue(uint32_t number, uint32_t name) { const Tables& t = tables_of(uint16_t(number)); return find_in(t.cue_names, t.cue_count, t.cues, name); }
uint32_t name_of_sample(uint32_t number, uint32_t index) {
    const Tables& t = tables_of(uint16_t(number));
    for (uint32_t i = 0; i < t.sample_count; ++i) if (t.sample_names.get()[i].index == index) return t.sample_names.get()[i].name;
    return 0;
}
Tone* checked_tone(uint32_t number, Tone* tone) { const Tables& t = tables_of(uint16_t(number)); return checked(tone, t.tones, t.tone_count); }
Cue* checked_cue(uint32_t number, Cue* cue) { const Tables& t = tables_of(uint16_t(number)); return checked(cue, t.cues, t.cue_count); }
Stream* checked_stream(uint32_t number, Stream* stream) { const Tables& t = tables_of(uint16_t(number)); return checked(stream, t.streams, t.stream_count); }
Settings* settings_of(const Cue* cue) {
    const Tables& t = tables_of(cue->bank);
    return t.settings.get() + (cue - t.cues.get());
}
const Falloff* falloff_of(uint32_t sound) {
    if ((sound & 3) != 1) return &settings_of(guest::ptr<const Cue>(sound & ~3u))->falloff;
    auto* const shape = guest::ptr<Falloff>(kToneShape);   // a tone only knows how far it can be heard
    shape->far = shape->far_end = guest::ptr<const Tone>(sound & ~3u)->unknown_06[0];
    return shape;
}

// ---- buses ---------------------------------------------------------------------------------------------------------------------------
namespace {
uint32_t& are_connected() { return ref<uint32_t>(kBusesAreConnected); }
void connect(Bus* b, BusData* data) {
    if (b != master_bus()) {
        Bus* const parent = find_bus(data->parent, master_bus());
        if (b->link.next) {
            if (b->link.previous && b->link.next.get() != &b->link && b->link.previous.get() != &b->link) unlink(&b->link);
            if (b->link.previous) b->link = {};
        }
        b->parent = keep(parent);
        link_before(&parent->children, &b->link);
    }
    b->quieted = keep(find_bus(data->quiets, master_bus()));
    b->data = keep(data);
}
void prepare(Bus* b) {
    b->volume = 1;
    b->data = {};
    b->parent = b->quieted = {};
    b->users = b->quieters = 0;
    b->fade = b->quiet = {1, 1, 0, 0};
    empty(&b->link);
    empty(&b->children);
}
void create(BusData* data) {
    Bus* const b = static_cast<Bus*>(zge::engine_heap().allocate(16, sizeof(Bus)));
    prepare(b);
    // The original reads the level before the first update sets it and finds a stale pointer there: nearly silent, but not the
    // 0 that means inaudible.
    b->level = std::numeric_limits<float>::min();
    connect(b, data);
}
}
float Fade::level() const {
    if (seconds == 0) return to;
    const float part = time / seconds;
    return 1 > part ? (1 - part) * from + to * part : to;
}
void Fade::begin(float to_, float seconds_) {
    from = level();
    to = to_;
    seconds = seconds_;
    time = 0;
}
float level_of_fade(const Fade* f) { return f->level(); }
Bus* master_bus() { return guest::ptr<Bus>(kMasterBus); }
Bus* find_bus(uint32_t name, Bus* within) {
    if (!name) return nullptr;
    if (within->data->name == name) return within;
    for (Link* l = within->children.next.get(); l != &within->children; l = l->next.get()) if (Bus* const b = find_bus(name, Bus::of(l))) return b;
    return nullptr;
}
void connect_buses() {
    if (are_connected()) return;
    Bus* const master = master_bus();
    prepare(master);
    master->data = {kMasterBusData};
    for (uint32_t i = 0; i < Bank::kMost; ++i) {
        if (!(bank(i).flags & Bank::Used)) continue;
        const Tables& t = tables_of(i);
        for (uint32_t k = 0; k < t.bus_count; ++k) {
            BusData* const d = t.buses.get() + k;
            if (Bus* const known = find_bus(d->name, master)) connect(known, d);
            else create(d);
        }
    }
    const auto look_up = [&](Ptr<Bus>& b) { b = keep(find_bus(b.value, master)); }; // it was a name so far
    for (uint32_t i = 0; i < Bank::kMost; ++i) {
        if (!(bank(i).flags & Bank::Used)) continue;
        const Tables& t = tables_of(i);
        for (uint32_t k = 0; k < t.settings_count; ++k) look_up(t.settings.get()[k].bus);
        for (uint32_t k = 0; k < t.stream_count; ++k) look_up(t.streams.get()[k].bus);
    }
    are_connected() = 1;
}
void release_bus(Bus* b, uint32_t with_memory) {
    while (b->children.next.get() != &b->children) release_bus(Bus::of(b->children.next.get()), 1);
    unlink(&b->link);
    b->link = {};
    if (with_memory) zge::engine_heap().release(b);
}
void forget_buses() {
    if (!are_connected()) return;
    release_bus(master_bus(), 0);
    are_connected() = 0;
}
void update_bus(Bus* b, float seconds) {
    b->quiet.time = seconds + b->quiet.time;
    b->fade.time = seconds + b->fade.time;
    const float fade = b->fade.level();
    b->level = b->volume * b->quiet.level() * fade;
    if (b->data) b->level = b->data->volume * b->level;
    if (b->parent) b->level = b->parent->level * b->level;
    for (Link* l = b->children.next.get(); l != &b->children; l = l->next.get()) update_bus(Bus::of(l), seconds);
}
void update_buses(float seconds) { if (are_connected()) update_bus(master_bus(), seconds); }
void begin_use(Bus* b) {
    connect_buses();
    if (b->users++ || !b->data || !b->data->quiets) return;
    b->quieted->quiet.begin(1 - b->data->amount, b->data->seconds_down);
    ++b->quieted->quieters;
}
void end_use(Bus* b) {
    connect_buses();
    if (--b->users || !b->data || !b->data->quiets || --b->quieted->quieters) return;
    b->quieted->quiet.begin(1, b->data->seconds_up);
}
} // namespace xmn::sounds
