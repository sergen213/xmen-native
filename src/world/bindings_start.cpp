// Objects of the game that are made before WinMain and taken away after it; the tuning values and the rest of them are in zge.
#include "zge/program_exit.h"
#include "world/bindings.h"
#include "world/mission.h"
#include "world/music.h"
#include "world/sound_slot.h"
#include "zge/original.h"

namespace xmn::world {
namespace {
using guest::ptr;
using guest::ref;
using port::function;

// The objects of single missions, with the sounds they own. Their other objects are made by rows of zge's tables.
constexpr addr kAlkali = 0x8cedc8, kAlkaliPointer = 0x8cedc4, kAlkaliTable = 0x7c1964, kAlkaliBase = 0x7c194c;
constexpr addr kAlkaliSounds[] = {0x8cee3c, 0x8cee44};
constexpr addr kChase = 0x8cf370, kChasePointer = 0x8cf36c, kChaseTable = 0x7c28a0, kChaseWord = 0x8cf390, kEndChase = 0x7a03b0;
constexpr addr kMold = 0x8cf528, kMoldPointer = 0x8cf4f8, kMoldBase = 0x7c2b24, kMoldVoice = 0x8cf580;
constexpr addr kMoldSounds[] = {0x8cf558, 0x8cf560, 0x8cf568, 0x8cf570, 0x8cf578};
constexpr addr kEndAlkali = 0x7a01e0;

void construct_alkali_mission() {                          // heroes::AlkNCC
    Mission* const m = Mission::construct(ptr<Mission>(kAlkali));
    ref<addr>(kAlkaliPointer) = kAlkali;
    ref<addr>(guest::to_guest(m)) = kAlkaliTable;
    for (const addr sound : kAlkaliSounds) NamedSound::construct(ptr<NamedSound>(sound), 0);
    zge::at_exit(kEndAlkali);
}
void destruct_alkali_mission() {
    NamedSound::destruct(ptr<NamedSound>(kAlkaliSounds[1]));
    NamedSound::destruct(ptr<NamedSound>(kAlkaliSounds[0]));
    ref<addr>(kAlkali) = kAlkaliBase;
    ref<addr>(kAlkaliPointer) = 0;
    Mission::destruct(ptr<Mission>(kAlkali));
}
void construct_chase_mission() {                           // heroes::ChaseBB
    Mission::construct(ptr<Mission>(kChase));
    ref<addr>(kChasePointer) = kChase;
    ref<addr>(kChase) = kChaseTable;
    ref<uint32_t>(kChaseWord) = 0;
    zge::at_exit(kEndChase);
}
void destruct_mold_mission() {                             // heroes::MMoldNCA
    VoiceSlot::destruct(ptr<VoiceSlot>(kMoldVoice));
    for (uint32_t i = std::size(kMoldSounds); i--;) NamedSound::destruct(ptr<NamedSound>(kMoldSounds[i]));
    ref<addr>(kMold) = kMoldBase;
    ref<addr>(kMoldPointer) = 0;
    Mission::destruct(ptr<Mission>(kMold));
}

constexpr port::Binding kStart[] = {
    function<&construct_alkali_mission>(0x78c5c0, "world::construct_alkali_mission"),
    function<&destruct_alkali_mission>(0x7a01e0, "world::destruct_alkali_mission"),
    function<&construct_chase_mission>(0x78c840, "world::construct_chase_mission"),
    function<&destruct_mold_mission>(0x7a04a0, "world::destruct_mold_mission"),
    function<&construct_music>(0x7953e0, "world::construct_music"),
    function<&destruct_music>(0x7a4670, "world::destruct_music"),
    function<&construct_speech_slots>(0x795480, "world::construct_speech_slots"),
    function<&destruct_speech_slots>(0x7a46d0, "world::destruct_speech_slots"),
};
}
std::vector<std::span<const port::Binding>> start_bindings() { return {kStart}; }
} // namespace xmn::world
