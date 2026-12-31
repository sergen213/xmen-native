#pragma once
// Streams: sounds that a second thread reads from the file into a ring buffer while they play.
#include "sounds/channels.h"

namespace xmn::sounds {
struct OpenFile {
    addr handle;
    uint32_t bytes;                                        // 0: this place is free
    uint16_t rate;
    uint8_t bits, channels;
    uint32_t offset, read, flags;                          // 0c
    uint32_t decoder[4], unknown_28[2];                    // 18
};
static_assert(sizeof(OpenFile) == 0x30);
struct Part { int32_t repeats; Ptr<OpenFile> file; Ptr<Part> next; }; // repeats: below 0 for ever
struct Player {
    enum State : uint8_t { Stopped = 1, Playing, Paused, Ready };
    enum Flag : uint16_t { ClosesItself = 0x40, Ends = 0x2000, IsFilled = 0x4000, Used = 0x8000 }; // Ends: what is still to come lies in the buffer
    uint16_t flags;
    uint8_t state, pauses;
    uint32_t bytes, chunk;                                 // 04: of the ring buffer; what is read at once
    uint32_t to, position, end, passed;                    // 0c: where the next chunk goes, where it played last time
    Part part;                                             // 1c
    uint32_t unknown_28, unknown_2c[3];
    addr buffer, notify;                                   // 38: IDirectSoundBuffer
    uint8_t unknown_40, unknown_41, unknown_42[2];
    uint32_t left;                                         // 44: until the end
    Ptr<const FileInfo> info;
};
static_assert(sizeof(Player) == 0x4c && offsetof(Player, buffer) == 0x38);
int open_streams();
void close_streams();
void update_streams();
void fill_streams();                                       // the work of the thread
void stream_thread();                                      // does it every 10 ms until it is terminated
OpenFile* open_file(const FileInfo*, const Sample*);       // at the start of the samples, or nullptr
void rewind_file(OpenFile*);
uint32_t fill_ring(Player*, uint32_t bytes, uint32_t* end); // reads into the buffer from `to` on; how many bytes were sound
uint32_t open_player(addr* player, const FileInfo*, uint32_t bytes, uint32_t flags, const Sample*); // 0, or what went wrong
void close_player(Player*);
uint32_t change_file(Player*, const FileInfo*, uint32_t flags, const Sample*); // it plays or waits at once
void set_repeats(Player*, int32_t);
void start_player(Player*);
void halt_player(Player*);
void set_loudness(Player*, float volume, float pan);
void pause_player(Player*);
void go_on(Player*);                                       // at the second call: the first one only counts down
} // namespace xmn::sounds
