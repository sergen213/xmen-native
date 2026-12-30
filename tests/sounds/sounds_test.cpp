// The sound library on made-up banks, tracks and stream files; DirectSound is ours, without a device. No game is needed.
#include "runtime/internal.h"
#include "runtime/sync.h"
#include "sounds/sequences.h"
#include "sounds/streams.h"
#include "win32/host.h"
#include "win32/internal.h"
#include "win32/sound.h"
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <gtest/gtest.h>
#include <initializer_list>
#include <sys/mman.h>
#include <unistd.h>

using namespace xmn;
using namespace xmn::sounds;
namespace fs = std::filesystem;

namespace {
struct TestHost final : win32::Host {
    void set_cursor(uint32_t) override {}
    void warp_mouse(int, int) override {}
    int message_box(std::string_view, std::string_view, uint32_t) override { return 1; }
};
// Stands in for the decoder of stream files: as many bytes of 0x22 as the file still has.
uint32_t decode_stand_in(OpenFile* f, uint8_t* to, uint32_t bytes) {
    const uint32_t made = std::min(bytes, f->bytes - f->read);
    std::memset(to, 0x22, made);
    f->read += made;
    return made;
}
void free_stand_in(void*) {}
constexpr port::Binding kStandIns[] = {
    port::registers<&decode_stand_in, port::At::Eax, port::At::Esi, port::At::Ecx>(0x47d9f0, "test::decode"),
    port::function<&free_stand_in>(0x775a9e, "test::free"),
};
void open_pages(addr first, addr end) {
    ASSERT_EQ(mprotect(guest::ptr(first), end - first, PROT_READ | PROT_WRITE), 0);
}
struct Environment : testing::Environment {
    fs::path root = fs::temp_directory_path() / ("xmn-sounds-" + std::to_string(getpid()));
    static inline TestHost host;
    void SetUp() override {
        fs::create_directories(root / "game/Assets");
        std::ofstream data(root / "game/Assets/stream.zss", std::ios::binary);
        data << std::string(0x8000, 'x');
        data.close();
        win32::Options o;
        o.game_dir = root / "game"; o.overlay_dir = root / "overlay"; o.documents_dir = root / "documents"; o.registry_file = root / "registry.reg";
        win32::set_sound_offline();
        win32::install(o, host);
        guest::init_thunks();
        guest::install_signal_handlers();
        // Where the program keeps the library's state, the engine's memory and the few things that the library calls.
        open_pages(0x47c000, 0x47d000);
        port::provide(kStandIns);
        open_pages(0x7aa000, 0x7ab000);
        open_pages(0x7f8000, 0x7f9000);
        open_pages(0x85c000, 0x85e000);
        open_pages(0x8ba000, 0x8bb000);
        open_pages(0x9b4000, 0x4ac0000);
        open_pages(0x4bdf000, 0x4be0000);
        const auto import = [](addr slot, const char* name) { guest::ref<addr>(slot) = guest::find_export("kernel32", name); };
        import(original::kCreateFile, "CreateFileA");
        import(original::kSetFilePointer, "SetFilePointer");
        import(original::kInitializeLock, "InitializeCriticalSection");
        import(original::kUnlock, "LeaveCriticalSection");
        import(original::kReadFile, "ReadFile");
        import(original::kEnterLock, "EnterCriticalSection");
        import(original::kDeleteLock, "DeleteCriticalSection");
        import(original::kTerminateThread, "TerminateThread");
        import(original::kSetThreadPriority, "SetThreadPriority");
        import(original::kCreateThread, "CreateThread");
        import(original::kCloseHandle, "CloseHandle");
        import(original::kSleep, "Sleep");
        constexpr uint8_t kReturns[] = {0x31, 0xc0, 0xc2, 0x04, 0x00};        // the thread ends at once: the tests fill themselves
        std::memcpy(guest::ptr(original::kFillStreams), kReturns, sizeof(kReturns));
        ASSERT_EQ(mprotect(guest::ptr(0x47c000), 0x1000, PROT_READ | PROT_EXEC), 0);
        const auto guid = [](addr at, std::initializer_list<uint32_t> words) { std::copy(words.begin(), words.end(), guest::ptr<uint32_t>(at)); };
        guid(original::kBuffer3dName, {0x279afa86, 0x11ce4981, 0x200021a5, 0x60e50baf});
        guid(original::kListenerName, {0x279afa84, 0x11ce4981, 0x200021a5, 0x60e50baf});
        guid(original::kNoVirtualization, {0xc241333f, 0x11d21c1b, 0xc000f594, 0xca8ac24f});
        for (int i = -36; i <= 36; ++i) guest::ptr<uint16_t>(original::kPitchOfOctave)[i] = uint16_t(i == 12 ? 8192 : i == -12 ? 2048 : 4096);
        for (int i = 0; i < 100; ++i) guest::ptr<uint16_t>(original::kPitchOfCent)[i] = 4096;
        guest::ref<uint32_t>(0x8ba74c) = 100;                                  // steps per second
        guest::ref<uint32_t>(0x49cf1a0) = 0x20058;                             // the window
    }
    void TearDown() override { std::error_code ec; fs::remove_all(root, ec); }
};
auto* const g_environment = static_cast<Environment*>(testing::AddGlobalTestEnvironment(new Environment));

std::function<void()> g_body;
void run_body() { g_body(); }
void on_guest(std::function<void()> body) {
    static const addr entry = [] {
        const addr f = guest::alloc_code(16), t = guest::stdcall_thunk<run_body>("run_body");
        const uint8_t c[] = {0xb8, uint8_t(t), uint8_t(t >> 8), uint8_t(t >> 16), uint8_t(t >> 24), 0xff, 0xd0, 0xc2, 4, 0}; // mov eax,t; call eax; ret 4
        std::memcpy(guest::ptr(f), c, sizeof c);
        return f;
    }();
    g_body = std::move(body);
    const uint32_t h = guest::create_thread(entry, 0, 0, false, nullptr);
    ASSERT_EQ(guest::wait_objects({&h, 1}, false, 60000), 0u);
    guest::handles().close(h);
}
uint32_t com(addr object, uint32_t slot, std::initializer_list<uint32_t> args = {}) {
    uint32_t a[8] = {object};
    std::copy(args.begin(), args.end(), a + 1);
    const addr fn = guest::ref<uint32_t>(guest::ref<uint32_t>(object) + slot * 4);
    switch (args.size()) {
    case 0: return guest::call(fn, {a[0]});
    case 1: return guest::call(fn, {a[0], a[1]});
    case 2: return guest::call(fn, {a[0], a[1], a[2]});
    case 7: return guest::call(fn, {a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7]});
    default: ADD_FAILURE(); return ~0u;
    }
}
enum { GetVolume = 6, GetFrequency = 8, GetStatus = 9, Lock = 11, Unlock = 19 };
uint32_t ask(addr buffer, uint32_t slot) {
    const port::Temporary<uint32_t> answer;
    EXPECT_EQ(com(buffer, slot, {guest::to_guest(&*answer)}), 0u);
    return *answer;
}
struct Locked { uint32_t memory, bytes; };
// The byte at a place of the buffer.
uint8_t byte_at(addr buffer, uint32_t at) {
    const port::Temporary<Locked> locked;
    EXPECT_EQ(com(buffer, Lock, {at, 1, guest::to_guest(&locked->memory), guest::to_guest(&locked->bytes), 0, 0, 0}), 0u);
    const uint8_t byte = *guest::ptr<uint8_t>(locked->memory);
    com(buffer, Unlock, {locked->memory, locked->bytes});
    return byte;
}
template <class T> T* make(uint32_t count = 1) { return static_cast<T*>(guest::ptr(guest::alloc(count * sizeof(T), true))); }

// A bank at number 0 with `count` tones of one mono sample each, the samples in memory.
Tables* tone_bank(uint32_t count) {
    Tables* const t = make<Tables>();
    t->tone_count = t->sample_count = t->file_count = count;
    t->tones = keep(make<Tone>(count));
    t->samples = keep(make<Sample>(count));
    t->files = keep(make<SampleFile>(count));
    for (uint32_t i = 0; i < count; ++i) {
        SampleData* const d = make<SampleData>();
        *d = {64, guest::alloc(64, true)};
        std::memset(guest::ptr(d->memory), int(i + 1), 64);
        t->samples.get()[i] = {.file = uint16_t(i), .flags = 0, .rate = 32000, .data = keep(d), .unknown_0c = {}, .channels = 1, .unknown_19 = 0, .bank = 0};
        t->tones.get()[i] = {.sample = uint16_t(i), .pitch = 4096, .volume = 127, .pan = 0, .reach = 0, .unknown_07 = {}, .bank = 0};
    }
    bank(0).flags = Bank::Used | Bank::HasSamples;
    bank(0).tables = keep(t);
    return t;
}
void open_library() {
    struct Settings { addr window, flags; };
    const port::Temporary<Settings> settings;
    guest::ref<uint32_t>(original::kIn3d) = 1;
    ASSERT_EQ(open_sound_library(&settings->window), 0);
}
Slot* slots() { return guest::ptr<Slot>(original::kSlots); }
uint8_t slot_of(uint8_t tone) { return guest::ptr<const uint8_t>(original::kSlotOfTone)[tone * 2 + 1]; }
} // namespace

TEST(Sounds, AToneGetsABufferWithItsSamplesAndLeavesItForTheNextOfTheSameSample) {
    on_guest([] {
        open_library();
        Tables* const t = tone_bank(2);
        const Tone* const tone = t->tones.get();
        const uint8_t first = new_tone(tone, 10);
        ASSERT_NE(first, kNoTone);
        Slot& s = slots()[slot_of(first)];
        const addr buffer = s.buffer;
        ASSERT_NE(buffer, 0u);
        ASSERT_NE(s.buffer_3d, 0u);                                             // mono in three dimensions can be placed
        EXPECT_EQ(byte_at(buffer, 63), 1);
        start_tone(first);
        EXPECT_EQ(ask(buffer, GetStatus) & 1, 1u);
        set_volume(first, 0.5f);
        EXPECT_EQ(int32_t(ask(buffer, GetVolume)), decibels(0.5f));
        set_pitch(first, 1200);                                                 // an octave up in the made-up table
        EXPECT_EQ(ask(buffer, GetFrequency), 64000u);
        stop_tone(first);
        EXPECT_EQ(slot_of(first), 0xff);
        const uint8_t second = new_tone(tone, 10);
        EXPECT_EQ(slots()[slot_of(second)].buffer, buffer);                     // the waiting buffer
        count_slots();
        EXPECT_EQ(guest::ref<uint32_t>(original::kSoundingSlots), 1u);
        stop_slots_of(tone);
        EXPECT_EQ(slot_of(second), 0xff);
        EXPECT_EQ(idle_buffer_of(&t->samples.get()[0])->buffer, buffer);
        guest::ref<uint32_t>(0x49cf1fc) = 20000;                                // milliseconds
        forget_old_buffers();
        EXPECT_EQ(idle_buffer_of(&t->samples.get()[0]), nullptr);
        close_sound_library();
    });
}

TEST(Sounds, WhenAllSlotsPlayTheNewToneTakesTheLeastImportantOneOrNone) {
    on_guest([] {
        open_library();
        Tables* const t = tone_bank(2);
        uint8_t numbers[24];
        for (uint32_t i = 0; i < 24; ++i) numbers[i] = new_tone(t->tones.get(), uint8_t(i == 7 ? 3 : 10));
        EXPECT_EQ(new_tone(t->tones.get() + 1, 2), kNoTone);
        const uint8_t taken = slot_of(numbers[7]);
        const uint8_t loud = new_tone(t->tones.get() + 1, 3);
        ASSERT_NE(loud, kNoTone);
        EXPECT_EQ(slot_of(loud), taken);
        EXPECT_EQ(slot_of(numbers[7]), 0xff);
        reset_sound_library();
        release_cached();
        for (const Cached* c = guest::ptr<const Cached>(original::kCached); c < guest::ptr<const Cached>(original::kCached) + 256; ++c) ASSERT_EQ(c->buffer, 0u);
        close_sound_library();
    });
}

TEST(Sounds, AStreamFillsItsRingAndEndsInSilence) {
    on_guest([] {
        open_library();
        ASSERT_EQ(open_streams(), 0);
        char* const path = make<char>(64);
        std::strcpy(path, "Assets\\stream.zss");
        FileInfo* const info = make<FileInfo>();
        *info = {keep<const char>(path), 0, 0x1800};
        Sample* const sample = make<Sample>();
        sample->rate = 22050;
        sample->channels = 2;
        addr* const out = make<addr>();
        ASSERT_EQ(open_player(out, info, 0x1000, 0, sample), 0u);
        Player& p = *guest::ptr<Player>(*out);
        EXPECT_EQ(p.chunk, 0x800u);
        EXPECT_EQ(p.part.file->read, 0x1000u);
        EXPECT_FALSE(p.flags & Player::Ends);
        uint32_t end = 0;
        EXPECT_EQ(fill_ring(&p, 0x1000, &end), 0x800u);                         // the file has this much left
        EXPECT_EQ(end, 0x800u);
        EXPECT_EQ(byte_at(p.buffer, 0x7ff), 0x22);
        EXPECT_EQ(byte_at(p.buffer, 0x800), 0);
        p.flags |= Player::Ends;
        p.end = 0x800;
        set_repeats(&p, -1);                                                     // for ever: the silence is filled with the file again
        EXPECT_FALSE(p.flags & Player::Ends);
        EXPECT_EQ(byte_at(p.buffer, 0xfff), 0x22);
        start_player(&p);
        EXPECT_EQ(p.state, Player::Playing);
        EXPECT_EQ(ask(p.buffer, GetStatus), 5u);                                // playing and looping
        set_loudness(&p, 0.25f, -1);
        EXPECT_EQ(int32_t(ask(p.buffer, GetVolume)), decibels(0.25f));
        halt_player(&p);
        EXPECT_EQ(p.state, Player::Stopped);
        FileInfo* const other = make<FileInfo>();
        *other = {keep<const char>(path), 0x100, 0x200};
        sample->rate = 11025;
        p.info = keep<const FileInfo>(other);                                    // the program has one of these for all
        p.part.repeats = 0;
        ASSERT_EQ(change_file(&p, other, 0, sample), 0u);
        EXPECT_EQ(p.state, Player::Ready);
        EXPECT_EQ(ask(p.buffer, GetFrequency), 11025u);
        EXPECT_TRUE(p.flags & Player::Ends);
        OpenFile* const file = p.part.file.get();
        close_player(&p);
        EXPECT_EQ(p.flags, 0);
        EXPECT_EQ(file->bytes, 0u);
        close_streams();
        close_sound_library();
    });
}

TEST(Sounds, ABankGetsPlacesForItsOffsetsAndIsCountedWhileItIsLoaded) {
    on_guest([] {
        // A file: the head, then what the offsets in it name.
        const addr base = guest::alloc(0x1000, true);
        auto& t = guest::ref<Tables>(base);
        t.tone_count = 1; t.sample_count = 2; t.file_count = 3; t.track_count = 1; t.cue_count = 2; t.map_count = 1; t.settings_count = 1; t.stream_count = 2; t.bus_count = 1;
        t.tones.value = 0x100; t.cues.value = 0x200; t.tracks.value = 0x300; t.maps.value = 0x310; t.settings.value = 0x320; t.streams.value = 0x400; t.elements.value = 0x600; t.buses.value = 0x700;
        guest::ref<uint32_t>(base + 0x300) = 0x340;                            // the track, with a table of its own
        guest::ref<uint8_t>(base + 0x340) = 1;
        guest::ref<uint8_t>(base + 0x341) = 1;
        guest::ref<uint32_t>(base + 0x350) = 0x360;
        guest::ref<uint32_t>(base + 0x208) = 0x340;                            // track of the first cue
        guest::ref<uint32_t>(base + 0x310) = 0x380;                            // the map
        guest::ref<uint32_t>(base + 0x320) = 1;                                // settings of the second cue
        guest::ref<uint32_t>(base + 0x400 + 0x38) = 2;                         // two elements, then three
        guest::ref<uint32_t>(base + 0x400 + 0x54 + 0x38) = 3;
        for (uint32_t i = 0; i < Bank::kMost; ++i) bank(i).flags = 0;
        for (uint32_t i = 0; i < 10; ++i) guest::ref<uint32_t>(original::kCounts + i * 4) = 0;
        const uint32_t number = take_bank_number(1);
        ASSERT_EQ(number, 0u);
        EXPECT_EQ(bank(0).flags, uint32_t(Bank::Used | Bank::HasSamples));
        bank(0).tables = keep(&t);
        link_bank_tables(0);
        EXPECT_EQ(t.tones.value, base + 0x100);
        EXPECT_EQ(t.tracks.get()[0].value, base + 0x340);
        EXPECT_EQ(guest::ref<uint32_t>(base + 0x350), base + 0x360);
        EXPECT_EQ(t.cues.get()[0].track.value, base + 0x340);
        EXPECT_EQ(t.maps.get()[0].value, base + 0x380);
        EXPECT_EQ(t.settings.get()[0].cue.value, base + 0x200 + sizeof(Cue));
        EXPECT_EQ(t.streams.get()[1].elements.value, base + 0x600 + 2 * sizeof(Element));
        EXPECT_EQ(t.streams.get()[1].last, -1);
        EXPECT_EQ(guest::ref<uint32_t>(original::kCounts + 4), 2u);            // samples
        for (uint32_t i = 1; i < Bank::kMost; ++i) EXPECT_EQ(take_bank_number(0), i);
        EXPECT_EQ(take_bank_number(0), 0xffffu);
        t.tone_count = 0;                                                      // nothing plays from it
        t.sample_count = 0;
        guest::ref<uint32_t>(original::kCounts + 4) = 0;
        guest::ref<uint32_t>(original::kCounts) = 0;
        close_loaded_bank(0);
        EXPECT_EQ(bank(0).flags, 0u);
        EXPECT_EQ(guest::ref<uint32_t>(original::kCounts + 8), 0u);            // the files
        EXPECT_EQ(guest::ref<uint32_t>(original::kCounts + 6 * 4), 1u);        // sic: maps stay counted
    });
}

TEST(Sounds, AUsedBusMakesItsNeighbourQuieterUntilTheLastUseEnds) {
    on_guest([] {
        for (uint32_t i = 0; i < Bank::kMost; ++i) bank(i).flags = 0;
        guest::ref<uint32_t>(original::kBusesAreConnected) = 0;
        guest::ref<BusData>(original::kMasterBusData) = {1, 0, 1, 0, 0, 0, 0};
        BusData* const data = make<BusData>(2);
        data[0] = {3, 1, 1, 0, 0, 0, 0};                                        // music; a bus that is quieted comes first
        data[1] = {2, 1, 1, 3, 0.75f, 0, 2};                                    // speech quiets it
        Tables* const t = make<Tables>();
        t->bus_count = 2;
        t->buses = keep(data);
        bank(0).flags = Bank::Used;
        bank(0).tables = keep(t);
        connect_buses();
        Bus* const speech = find_bus(2, master_bus());
        Bus* const music = find_bus(3, master_bus());
        ASSERT_TRUE(speech && music);
        ASSERT_EQ(speech->quieted.get(), music);
        begin_use(speech);
        begin_use(speech);
        EXPECT_EQ(music->quieters, 1);
        update_buses(1);
        EXPECT_FLOAT_EQ(music->level, 0.25f);
        end_use(speech);
        EXPECT_EQ(music->quieters, 1);
        end_use(speech);
        update_buses(1);
        EXPECT_FLOAT_EQ(music->level, 0.625f);                                  // half of the two seconds back up
        forget_buses();
    });
}

TEST(Sounds, ATrackIsReadCommandByCommandAndItsHandlersChangeTheSequence) {
    on_guest([] {
        const uint8_t track[] = {
            0x01, 5, 67, 127,                                                   // play note 67 at full volume for 5
            0x08, 60,                                                           // and 60 as loud
            0x10, 2, 0xfd,                                                      // bend by -3
            0x31, 9, 0x40, 0x01, 0, 0,                                          // jump to 0x140 after 9
            0xa0, 2, 3, 10, 200, 255,                                           // skip up to 3 times 2 commands, by chance
            0xf8, 0x98, 0x01, 42,                                               // long form: priority 42
        };
        uint8_t* const bytes = make<uint8_t>(sizeof track);
        std::memcpy(bytes, track, sizeof track);
        Sequence* const s = make<Sequence>();
        s->start = s->at = keep<const uint8_t>(bytes);
        Command c{};
        ASSERT_EQ(read_command(s, &c), 1u);
        EXPECT_EQ(c.handler, original::kPlayNote);
        EXPECT_EQ(c.time, 5u);
        EXPECT_EQ(c.byte[0], 67);
        EXPECT_FLOAT_EQ(c.volume, 1);
        s->note_volume = 0.5f;
        ASSERT_EQ(read_command(s, &c), 1u);
        EXPECT_EQ(c.byte[0], 60);
        EXPECT_FLOAT_EQ(c.volume, 0.5f);
        ASSERT_EQ(read_command(s, &c), 1u);
        EXPECT_EQ(set_value(&c), 1u);
        EXPECT_EQ(s->bend, -3);
        ASSERT_EQ(read_command(s, &c), 1u);
        EXPECT_EQ(c.time, 9u);
        jump(&c);
        EXPECT_EQ(s->at.value, s->start.value + 0x140);
        set_continue(&c);
        EXPECT_EQ(s->continue_at.value, s->start.value + 0x140);
        s->at = keep<const uint8_t>(bytes + 15);
        ASSERT_EQ(read_command(s, &c), 1u);
        EXPECT_EQ(c.handler, original::kSkipByChance);
        EXPECT_EQ(c.byte[0], 3);
        EXPECT_EQ(c.byte[2], 2);
        EXPECT_EQ(s->at.get(), bytes + 21);
        ASSERT_EQ(read_command(s, &c), 1u);
        set_priority(&c);
        EXPECT_EQ(s->priority, 42);
        EXPECT_EQ(s->at.get(), bytes + sizeof track);
        c.byte[0] = 7;
        EXPECT_EQ(set_value(&c), 0u);
    });
}

TEST(Sounds, NotesAreKeptByTheTimeTheyEndAfterEachOther) {
    on_guest([] {
        const Tone* const tone = make<Tone>();
        Sequence* const s = make<Sequence>();
        s->flags = Sequence::IsSilent;                                          // no tone is taken
        s->tone = keep(tone);
        s->beat = 4096;
        s->tick = 4096;
        std::memset(guest::ptr(original::kNotes), 0, 256 * sizeof(Note));
        guest::ref<uint32_t>(original::kNextNote) = 254;
        Command c{};
        c.sequence = keep(s);
        c.byte[0] = 72;
        for (const uint32_t time : {10u, 4u, 0u, 7u}) {
            c.time = time;
            ASSERT_EQ(play_note(&c), 1u);
        }
        const Note* n = s->notes.get();
        for (const uint32_t after : {4u, 3u, 3u, kForever}) {
            ASSERT_NE(n, nullptr);
            EXPECT_EQ(n->time, after);
            EXPECT_EQ(n->steps, 1200);
            n = n->next.get();
        }
        EXPECT_EQ(n, nullptr);
        EXPECT_EQ(guest::ref<uint32_t>(original::kNextNote), 2u);
        s->wait = 100;
        c.offset = 6;
        s->start = keep<const uint8_t>(guest::ptr<uint8_t>(guest::alloc(16, true)));
        repeat(&c);
        EXPECT_EQ(s->wait, 4196u);
        EXPECT_EQ(s->at.value, s->start.value + 6);
        for (Note* note = s->notes.get(); note; note = note->next.get()) forget_note(note);
        s->notes = {};
        repeat(&c);
        EXPECT_EQ(s->wait, 4196u);                                              // nothing left to wait for
    });
}
