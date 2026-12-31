#pragma once
// The files with sounds, loaded for a mode of the program: banks of samples, and cues without samples that stream.
#include "world/original_sound.h"

namespace xmn::world {
struct [[gnu::packed]] SoundFile {
    enum Flag : uint32_t { Streams = 1, HasSubtitles = 2 };
    static constexpr uint16_t kNone = 0xffff;
    uint16_t bank;
    addr next, previous;                                   // links to the links of others; not at a multiple of four
    uint8_t padding_0a[2];
    uint32_t name;                                         // hash of the file's name; 0 if another one opened it
    addr empty_ring[2];                                     // nobody puts anything in
    addr opened_by;                                        // another SoundFile
    uint16_t cue, padding_1e;
    uint32_t flags;

    static uint8_t open_bank(SoundFile*, const char* path, uint32_t with_samples);
};
static_assert(sizeof(SoundFile) == 0x24);
void start_sound_files();
uint8_t create_sound_loaders();
void delete_sound_loaders();
void close_sound_files();
SoundFile* load_sound_file(const char* path, uint32_t with_samples, uint32_t has_subtitles);
template <uint32_t WithSamples, uint32_t HasSubtitles> uint32_t load_sounds(void*, const char* path, void*) { return load_sound_file(path, WithSamples, HasSubtitles) != nullptr; }
uint32_t hash_of_file_name(const char* path);
void start_cues();
void forget_play_times_of_files();                         // of the banks of all files that are loaded
void show_loading_while_searched();                        // the hook of the library that looks for a file of sounds
void resume_files(uint32_t stops_ended);
void stop_files(uint32_t at_once, uint32_t fades, uint32_t stops_ending);
// Called by the library:
void show_subtitle_of_cue(uint32_t cue, uint32_t, const SoundFile*, uint32_t time);
int resume_voice(uint32_t voice, uint32_t keep);
int stop_voice(uint32_t voice, uint32_t flags);
} // namespace xmn::world
