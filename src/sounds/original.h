#pragma once
// Where the sound library of the engine ("ZSND") keeps its things.
#include "zge/containers.h"
#include "zge/math.h"
#include "zge/memory.h"
#include "image/start.h"
#include "zge/random.h"
#include <cmath>

namespace xmn::sounds {
using guest::addr;
using guest::ref;
using port::Ptr;
using zge::Link;
using zge::x87;
template <class T> Ptr<T> keep(T* p) { return {guest::to_guest(p)}; }
struct Place { float x, y, z; };

namespace original {
template <class S> constexpr port::Original<S> plain(addr at) { return {"xmen", at, port::Convention::Cdecl}; }
template <class R, class... A> R call_system(addr import, A... args) { return port::Original<R(A...)>::call(ref<addr>(import), port::Convention::Stdcall, args...); }
template <class R = int32_t, class... A> R call_object(addr object, uint32_t slot, A... args) { return port::Original<R(addr, A...)>::call(ref<addr>(ref<addr>(object) + slot * 4), port::Convention::Stdcall, object, args...); }

// ---- start values (image/start.h)
inline const image::EmptyList kActiveEars{0x85d03c}, kPlaying{0x85d058}, kFreeVoices{0x85d060}, kFreeStreamSlots{0x85d1dc}, kActiveFiles{0x85d1e4},
    kFreeFiles{0x85d1ec}, kFreeStreamVoices{0x85d1f4};
// Doppler factor, speed of sound, side and front pan, the longest move of a steady sound.
inline const image::Start<std::array<float, 5>> kDoppler{0x85d044, {1.0f, 1720.0f, 1.0f, 1.0f, 5.0f}};
// A tone without its own shape: how far it can be heard (sounds::Falloff).
inline const image::Start<std::array<float, 7>> kToneShape{0x85d6dc, {0.0f, 0.0f, 0.0f, 64.0f, 64.0f, 0.0f, 1.0f}};
// The master bus: its two identifiers and its level.
inline const image::Start<std::array<uint32_t, 3>> kMasterBusData{0x85d368, {0x57444, 0x57444, std::bit_cast<uint32_t>(1.0f)}};
inline const image::Start<uint32_t> kIn3d{0x85d384, 1}, kStepsPerSecond{0x8ba74c, 30};
// DirectSound's identifiers: no virtualization of a 3D buffer, the 3D buffer's interface, the listener's.
inline const image::Start<std::array<uint32_t, 4>> kNoVirtualization{0x7f8f20, {0xc241333f, 0x11d21c1b, 0xc000f594, 0xca8ac24f}},
    kBuffer3dName{0x7f8f30, {0x279afa86, 0x11ce4981, 0x200021a5, 0x60e50baf}}, kListenerName{0x7f8f40, {0x279afa84, 0x11ce4981, 0x200021a5, 0x60e50baf}};
// The natural logarithms of 1/20 to 80/20, to six places.
inline const image::Start<std::array<float, 80>> kLogarithms{0x85d068, [] {
    std::array<float, 80> out;
    for (int i = 0; i < 80; ++i) out[size_t(i)] = float(std::round(std::log((i + 1) / 20.0) * 1e6) / 1e6);
    return out;
}()};
// How much faster a sound plays: by semitones and by hundredths of one, in 4096ths.
template <size_t N> std::array<uint16_t, N> pitches(double steps_per_octave) {
    std::array<uint16_t, N> out;
    for (size_t i = 0; i < N; ++i) out[i] = uint16_t(4096 * std::pow(2.0, double(i) / steps_per_octave));
    return out;
}
inline const image::Start<std::array<uint16_t, 13>> kPitchOfOctave{0x85d3d0, pitches<13>(12)};
inline const image::Start<std::array<uint16_t, 100>> kPitchOfCent{0x85d420, pitches<100>(1200)};
// The volume of DirectSound, in hundredths of a decibel, for a volume of 0 to 127.
inline const image::Start<std::array<int16_t, 128>> kLoudnessOfVolume{0x85d4e8, {
    -10000, -4200, -4083, -4025, -3967, -3909, -3851, -3793, -3735, -3677, -3619, -3561, -3503, -3445, -3387, -3329, -3270, -3212, -3154,
    -3096, -3038, -2980, -2922, -2864, -2806, -2748, -2690, -2632, -2574, -2516, -2458, -2400, -2350, -2297, -2246, -2197, -2149, -2102,
    -2057, -2013, -1969, -1927, -1886, -1846, -1807, -1769, -1731, -1694, -1658, -1623, -1589, -1555, -1522, -1490, -1458, -1426, -1396,
    -1365, -1336, -1307, -1278, -1250, -1222, -1195, -1168, -1142, -1116, -1090, -1065, -1040, -1015, -991, -967, -944, -920, -898, -875,
    -853, -831, -809, -788, -766, -745, -725, -704, -684, -664, -644, -625, -606, -587, -568, -549, -531, -513, -494, -477, -459, -441,
    -424, -407, -390, -373, -357, -340, -324, -308, -292, -276, -260, -245, -229, -214, -199, -184, -169, -154, -139, -125, -110, -96, -82,
    -68, -54, -40, -27, -13, 0
}};

// ---- the program
inline uint32_t milliseconds() { return ref<uint32_t>(0x49cf1fc); }
inline addr window() { return ref<addr>(0x49cf1a0); }
inline uint32_t steps_per_second() { return ref<uint32_t>(kStepsPerSecond); }

// ---- buses
inline constexpr addr kMasterBus = 0x4a923d8, kBusesAreConnected = 0x4aaf53c;
// ---- banks
inline constexpr addr kBanks = 0x4a9b968, kCounts = 0x4aaf58c, kFileInfo = 0x4abf9a0;
inline constexpr auto prepare_bank = port::OriginalAt<uint32_t(uint16_t* number, uint32_t with_samples, void* tables), port::At::Eax, port::At::Eax, port::At::Ecx, port::At::Stack>{0x47e320}; // zge::add_bank
// ---- channels: what DirectSound plays from memory
inline constexpr addr kSlotOfTone = 0x4a92428, kSlots = 0x4a92638, kCached = 0x4a92968, kLibraryRuns = 0x4aaf550, kInUse = 0x4aaf554, kNextSlot = 0x4aaf558, kNextTone = 0x4aaf55c;
inline constexpr addr kPrimaryBuffer = 0x4aaf560, kListener = 0x4aaf564, kUpdates = 0x4aaf568, kDirectSound = 0x4aaf56c, kSoundingSlots = 0x4aaf544;
// DirectSoundCreate8, which the original calls through a jump of its own.
inline int32_t create_direct_sound(addr device, addr* object, addr outer) {
    return port::Original<int32_t(addr, addr*, addr)>::call(guest::find_export("dsound", "DirectSoundCreate8"), port::Convention::Stdcall, device, object, outer);
}
// ---- sequences
inline constexpr addr kSequences = 0x4a96580, kNotes = 0x4a93d70, kNextNote = 0x4a93d6c, kNoNotes = 0x4a93d68, kSequenceCount = 0x4a96570, kNextSequence = 0x4a96574, kSequencesStarted = 0x4aaf570, kSequencesInUse = 0x4aaf574;
// What handles each command of a track: the reading of a command writes one of these places into it.
inline constexpr addr kPlayNote = 0x47c230, kSetValue = 0x47c4a0, kMark = 0x47c660, kSetRegister = 0x47c6b0, kJump = 0x47c6d0, kSetContinue = 0x47c6f0, kWaitMore = 0x47c710, kSkipSome = 0x47c730,
                      kSkipByChance = 0x47c7c0, kLimitCount = 0x47c860, kSetRange = 0x47c950, kSetSide = 0x47c970, kRepeat = 0x47c9a0, kPlayCue = 0x47c9d0, kStopNotes = 0x47ca60, kSetPriority = 0x47ca90;
// ---- streams
inline constexpr addr kStreams = 0x4a9a580, kStreamFiles = 0x4a9ad48, kStreamQueue = 0x4a9aa48, kNextStream = 0x4a9b960, kNextFile = 0x4a9aa44, kNextInQueue = 0x4a9aa40, kLock = 0x4a9b948;
inline constexpr addr kStreamsRun = 0x4aaf57c, kStreamCounter = 0x4aaf580, kRestarts = 0x4aaf588, kThread = 0x4ab12dc, kThreadNumber = 0x4ab12e0, kFillStreams = 0x47cd60;
inline constexpr auto decode = port::OriginalAt<uint32_t(void* file, void* to, uint32_t bytes), port::At::Eax, port::At::Esi, port::At::Ecx, port::At::Stack>{0x47d9f0}; // zge::read_stream; how many bytes it made
// The sound thread reaches its work through the program's address, so that check mode compares it there, too.
inline constexpr auto fill_streams_in_place = plain<void()>(0x47cd80);
// ---- voices of cues
inline constexpr addr kEars = 0x4a4c0a0, kEarsCount = 0x4aaf4ec, kVoices = 0x4a4c2a0, kVoicesRun = 0x4aaf4e4, kVoiceCount = 0x4aaf4e8;
inline constexpr addr kSoundingVoices = 0x4aaf4f0, kVoiceClock = 0x4aaf4f4;
// ---- voices of streams
inline constexpr addr kStreamVoices = 0x4a55430, kFiles = 0x4a552b0, kStreamSlots = 0x4a56630;
inline constexpr addr kTakeZoneLink = 0x4aaf4f8, kGiveZoneLink = 0x4aaf4fc, kStreamClock = 0x4aaf500, kStreamVoicesRun = 0x4aaf504, kAllocateLink = 0x404ec0, kReleaseLink = 0x405ca0;
// ---- imports
inline const image::Import kCreateFile{0x7aa034, "kernel32", "CreateFileA"};
inline const image::Import kSetFilePointer{0x7aa038, "kernel32", "SetFilePointer"};
inline const image::Import kInitializeLock{0x7aa03c, "kernel32", "InitializeCriticalSection"};
inline const image::Import kUnlock{0x7aa040, "kernel32", "LeaveCriticalSection"};
inline const image::Import kReadFile{0x7aa044, "kernel32", "ReadFile"};
inline const image::Import kEnterLock{0x7aa048, "kernel32", "EnterCriticalSection"};
inline const image::Import kDeleteLock{0x7aa04c, "kernel32", "DeleteCriticalSection"};
inline const image::Import kTerminateThread{0x7aa07c, "kernel32", "TerminateThread"};
inline const image::Import kSetThreadPriority{0x7aa080, "kernel32", "SetThreadPriority"};
inline const image::Import kCreateThread{0x7aa0f0, "kernel32", "CreateThread"};
inline const image::Import kCloseHandle{0x7aa114, "kernel32", "CloseHandle"};
inline const image::Import kSleep{0x7aa130, "kernel32", "Sleep"};
} // namespace original

// The lists of the library are rings: the head is an element without content.
inline void unlink(Link* l) {
    l->next->previous = l->previous;
    l->previous->next = l->next;
}
inline void link_after(Link* place, Link* l) {
    l->previous = keep(place);
    l->next = place->next;
    place->next->previous = keep(l);
    place->next = keep(l);
}
inline void link_before(Link* place, Link* l) { link_after(place->previous.get(), l); }
inline Link* ring(addr head) { return guest::ptr<Link>(head); }
inline void empty(Link* head) { head->next = head->previous = keep(head); }
template <class T> uint32_t number_of(const T* object, addr all) { return (guest::to_guest(object) - all) / sizeof(T); }

inline float fraction() { return float(int32_t(zge::next_random() & 0x7fffffff)) * 0x1p-31f; } // [0, 1]
inline float random_around(float centre, float half) { // evenly between both ends
    const float high = centre + half, low = centre - half;
    return fraction() * (high - low) + low;
}
inline int32_t whole(float v) { return int32_t(v); }
inline float between_0_and_1(float v) { return v < 1 ? v > 0 ? v : 0 : 1; }
inline constexpr float kFar = 3.40282347e+38f;
} // namespace xmn::sounds
