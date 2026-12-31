#include "sounds/stream_voices.h"
#include "sounds/banks.h"
#include "world/sound_files.h"
#include "world/loaders.h"
#include "world/loading_screen.h"
#include "world/sound_program.h"
#include "world/subtitles.h"
#include "zge/files.h"
#include "zge/text.h"
#include <cstring>

namespace xmn::world {
namespace {
namespace old = original;
enum Stop : uint32_t { AtOnce = 1, Fades = 2, EndingToo = 4 };
constexpr uint32_t kLink = 2;                              // where the links are in a file
addr head() { return guest::to_guest(&old::sound_files()); }
SoundFile& file_at(addr link) { return guest::ref<SoundFile>(link - kLink); }
addr first() { return guest::ref<addr>(head()); }
// A link is two words: next, previous.
void leave_ring(SoundFile* f) {
    guest::ref<addr>(f->next + 4) = f->previous;
    guest::ref<addr>(f->previous) = f->next;
}
void visit_playing(addr visit, uint32_t argument) {
    for (addr at = first(); at != head(); at = guest::ref<addr>(at))
        if (const uint16_t cue = file_at(at).cue; cue != SoundFile::kNone) xmn::sounds::visit_voices(cue, visit, argument);
}
}
void start_sound_files() { old::sound_files() = {to_ptr(&old::sound_files()), to_ptr(&old::sound_files())}; }
uint8_t create_sound_loaders() {
    constexpr uint32_t kNames[] = {zge::name_hash(0, "SoundZSD"), zge::name_hash(0, "SoundZSS"), zge::name_hash(0, "SoundZSSSubtitles")};
    for (uint32_t i = 0; i < 3; ++i) {
        auto* const loader = guest::ptr<Loader>(old::allocate(sizeof(Loader)));
        if (loader) {
            Loader::construct(loader, kNames[i], 1);
            loader->table = old::kSoundLoaderTables[i];
        }
        old::sound_loaders()[i] = guest::to_guest(loader);
    }
    (&old::find_file_hook())[1] = 0;
    old::find_file_hook() = old::kFindSoundFile;
    return 1;
}
void delete_sound_loaders() {
    for (uint32_t i = 0; i < 3; ++i)
        if (const addr loader = old::sound_loaders()[i]) port::virtual_call<void>(guest::ptr(loader), 0, 1);
    for (uint32_t i = 0; i < 3; ++i) old::sound_loaders()[i] = 0;
    (&old::find_file_hook())[0] = (&old::find_file_hook())[1] = 0;
}
void close_sound_files() {
    while (first() != head()) {
        SoundFile* const f = &file_at(first());
        if (!f->opened_by) {
            xmn::sounds::close_bank(f->bank);
            if (f->cue != SoundFile::kNone) old::on_cue_change(f->cue, 0, nullptr);
        }
        f->opened_by = 0;
        f->bank = 0;
        f->name = 0;
        f->cue = SoundFile::kNone;
        f->flags &= ~3u;
        leave_ring(f);
        f->next = f->previous = 0;
        release_sound(f);
    }
}
uint32_t hash_of_file_name(const char* path) {
    const char* name = std::strrchr(path, '\\');
    if (!name) name = std::strrchr(path, '/');
    return zge::name_hash(0, name ? name + 1 : path);
}
uint8_t SoundFile::open_bank(SoundFile* f, const char* path, uint32_t with_samples) {
    constexpr char kAudio[] = "audio";
    struct Path { char text[0x100]; };
    Local<Path> chosen;
    zge::copy_text(chosen->text, path);
    if (!with_samples) {                                   // speech: audio\<language>\... if there is such a file
        Local<Path> spoken;
        zge::copy_text(spoken->text, path);
        char* at = std::strstr(spoken->text, kAudio) + sizeof kAudio;
        const auto rest = uint16_t(at - spoken->text);
        const char* const language = old::language_directory(old::language_of_program());
        zge::copy_text(at, language);
        at += std::strlen(language);
        *at++ = '\\';
        zge::copy_text(at, chosen->text + rest);
        port::Temporary<int32_t> there;
        if (zge::exists(spoken->text, &*there) == 1 && *there) zge::copy_text(chosen->text, spoken->text);
    }
    const int result = xmn::sounds::open_bank(chosen->text, with_samples, reinterpret_cast<uint16_t*>(f));
    if (result == 1 || result == 2) return 0;
    f->flags &= ~Streams;
    f->name = hash_of_file_name(chosen->text);
    return 1;
}
SoundFile* load_sound_file(const char* path, uint32_t with_samples, uint32_t has_subtitles) {
    auto* const f = guest::ptr<SoundFile>(allocate_sound(sizeof(SoundFile)));
    if (!f) return nullptr;
    f->bank = f->cue = SoundFile::kNone;
    f->name = 0;
    f->opened_by = 0;
    f->flags &= ~3u;
    const addr link = guest::to_guest(f) + kLink;
    f->previous = head();
    f->next = first();
    guest::ref<addr>(f->next + 4) = link;
    guest::ref<addr>(head()) = link;
    f->empty_ring[0] = f->empty_ring[1] = guest::to_guest(f) + offsetof(SoundFile, empty_ring);

    const uint32_t name = hash_of_file_name(path);
    const uint32_t subtitles = has_subtitles & 1 ? SoundFile::HasSubtitles : 0u;
    for (addr at = first(); at != head(); at = guest::ref<addr>(at)) {
        const SoundFile& other = file_at(at);
        if (other.name != name) continue;
        f->bank = other.bank;
        f->name = 0;
        f->opened_by = guest::to_guest(&other);
        f->flags = (f->flags & ~3u) | (other.flags & SoundFile::Streams) | subtitles;
        f->cue = SoundFile::kNone;
        return f;
    }
    if (!SoundFile::open_bank(f, path, with_samples)) {
        leave_ring(f);
        f->next = f->previous = 0;
        release_sound(f);
        return nullptr;
    }
    if (!with_samples) {
        f->cue = SoundFile::kNone;
        f->flags = (f->flags & ~uint32_t(SoundFile::HasSubtitles)) | subtitles | SoundFile::Streams;
    }
    return f;
}
void start_cues() {
    constexpr uint32_t kStreams = 0x40000;
    for (addr at = first(); at != head(); at = guest::ref<addr>(at)) {
        SoundFile& f = file_at(at);
        if (!(f.flags & SoundFile::Streams) || f.cue != SoundFile::kNone) continue;
        f.cue = uint16_t(old::start_cue(f.bank, 0, 0, f.opened_by ? guest::ref<SoundFile>(f.opened_by).name : f.name, kStreams));
        if (f.flags & SoundFile::HasSubtitles) old::on_cue_change(f.cue, old::kCueChanged, &f);
    }
}
void forget_play_times_of_files() {
    for (addr at = first(); at != head(); at = guest::ref<addr>(at)) xmn::sounds::forget_play_times(file_at(at).bank);
}
void show_loading_while_searched() { LoadingScreen::show(old::loading_screen(), 0, 0); }
void resume_files(uint32_t keep) { visit_playing(old::kResumeVoice, keep); }
void stop_files(uint32_t at_once, uint32_t fades, uint32_t ending_too) { visit_playing(old::kStopVoice, (at_once ? AtOnce : 0u) | (fades ? Fades : 0u) | (ending_too ? EndingToo : 0u)); }

// ---- called by the library
void show_subtitle_of_cue(uint32_t cue, uint32_t, const SoundFile* f, uint32_t time) {
    if (f) say_subtitle(xmn::sounds::name_of_sample(old::number_in_bank(cue), f->bank), time);
}
int resume_voice(uint32_t voice, uint32_t keep) {
    enum State : uint32_t { Ended = 1, Held, Plays };
    xmn::sounds::set_stream_state(voice, keep ? Held : xmn::sounds::stream_stays(voice) ? Ended : Plays);
    return 1;
}
int stop_voice(uint32_t voice, uint32_t flags) {
    constexpr float kFade = 4;
    if (xmn::sounds::stream_stays(voice) || (!(flags & EndingToo) && xmn::sounds::ends_with_scene(voice))) return 1;
    if (flags & Fades) xmn::sounds::stop_stream_in(voice, flags & AtOnce ? 0 : kFade);
    else if (flags & AtOnce) xmn::sounds::stop_stream(voice);
    return 1;
}
} // namespace xmn::world
