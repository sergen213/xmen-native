#pragma once
// Where the sound library of the engine ("ZSND") keeps its things.
#include "zge/containers.h"
#include "zge/math.h"
#include "zge/memory.h"
#include "zge/random.h"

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

// ---- the program
inline uint32_t milliseconds() { return ref<uint32_t>(0x49cf1fc); }
inline addr window() { return ref<addr>(0x49cf1a0); }
inline uint32_t steps_per_second() { return ref<uint32_t>(0x8ba74c); }
inline constexpr auto c_free = plain<void(addr)>(0x775a9e);

// ---- buses
inline constexpr addr kMasterBus = 0x4a923d8, kMasterBusData = 0x85d368, kBusesAreConnected = 0x4aaf53c;
// ---- banks
inline constexpr addr kBanks = 0x4a9b968, kCounts = 0x4aaf58c, kFileInfo = 0x4abf9a0, kToneShape = 0x85d6dc;
inline constexpr auto prepare_bank = port::OriginalAt<uint32_t(uint16_t* number, uint32_t with_samples, void* tables), port::At::Eax, port::At::Eax, port::At::Ecx, port::At::Stack>{0x47e320}; // zge::add_bank
inline constexpr auto shrink_block = plain<void(void*, uint32_t bytes)>(0x462480);
// ---- channels: what DirectSound plays from memory
inline constexpr addr kSlotOfTone = 0x4a92428, kSlots = 0x4a92638, kCached = 0x4a92968, kLibraryRuns = 0x4aaf550, kInUse = 0x4aaf554, kNextSlot = 0x4aaf558, kNextTone = 0x4aaf55c;
inline constexpr addr kPrimaryBuffer = 0x4aaf560, kListener = 0x4aaf564, kUpdates = 0x4aaf568, kDirectSound = 0x4aaf56c, kIn3d = 0x85d384, kSoundingSlots = 0x4aaf544;
inline constexpr addr kPitchOfOctave = 0x85d3d0, kPitchOfCent = 0x85d420, kLoudnessOfVolume = 0x85d4e8, kNoVirtualization = 0x7f8f20, kBuffer3dName = 0x7f8f30, kListenerName = 0x7f8f40;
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
inline constexpr addr kEars = 0x4a4c0a0, kActiveEars = 0x85d03c, kEarsCount = 0x4aaf4ec, kDoppler = 0x85d044, kVoices = 0x4a4c2a0, kPlaying = 0x85d058, kFreeVoices = 0x85d060, kVoicesRun = 0x4aaf4e4, kVoiceCount = 0x4aaf4e8;
inline constexpr addr kSoundingVoices = 0x4aaf4f0, kVoiceClock = 0x4aaf4f4, kLogarithms = 0x85d068;
// ---- voices of streams
inline constexpr addr kStreamVoices = 0x4a55430, kFiles = 0x4a552b0, kStreamSlots = 0x4a56630, kActiveFiles = 0x85d1e4, kFreeFiles = 0x85d1ec, kFreeStreamVoices = 0x85d1f4, kFreeStreamSlots = 0x85d1dc;
inline constexpr addr kTakeZoneLink = 0x4aaf4f8, kGiveZoneLink = 0x4aaf4fc, kStreamClock = 0x4aaf500, kStreamVoicesRun = 0x4aaf504, kAllocateLink = 0x404ec0, kReleaseLink = 0x405ca0;
// ---- imports
inline constexpr addr kCreateFile = 0x7aa034, kSetFilePointer = 0x7aa038, kInitializeLock = 0x7aa03c, kUnlock = 0x7aa040, kReadFile = 0x7aa044, kEnterLock = 0x7aa048, kDeleteLock = 0x7aa04c, kTerminateThread = 0x7aa07c, kSetThreadPriority = 0x7aa080;
inline constexpr addr kCreateThread = 0x7aa0f0, kCloseHandle = 0x7aa114, kSleep = 0x7aa130;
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
