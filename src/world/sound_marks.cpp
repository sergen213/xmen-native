#include "world/sound_play.h"
#include "world/sound_slot.h"
#include "world/sound_files.h"
#include "world/sound_program.h"
#include "world/sound_marks.h"
#include "world/original.h"
#include "zge/animation.h"

namespace xmn::world {
namespace {
namespace old = original;
struct Sound { uint32_t words[2]; };
void load_sound(const zge::AnimationEvent* mark, uint32_t field) {
    auto* const at = static_cast<uint32_t*>(zge::event_field(mark, field, nullptr));
    if (!at || !*at) return;
    const uint32_t name = *at;
    auto* const sound = guest::ptr<Sound>(allocate_sound(sizeof(Sound)));
    if (sound) xmn::world::NamedSound::construct(guest::ptr<world::NamedSound>(guest::to_guest(sound)), 0);
    *at = guest::to_guest(sound);
    old::name_sound(sound, name, 1, 1);
}
}
int load_marked_sounds(const zge::Animation* animation) {
    constexpr uint32_t kSound = 0x584a24, kNameOfSound = 0x84a2884; // SOUND
    constexpr uint32_t kOther = 0x8eb2e90, kNameOfOther = 0xedcc594, kThird = 0xf431a44; // INFERENCE: steps and the like
    for (const zge::AnimationEvent* mark = animation->events.get(); mark; mark = mark->next.get())
        switch (zge::event_name(mark)) {
        case kSound: load_sound(mark, kNameOfSound); break;
        case kOther: load_sound(mark, kNameOfOther); break;
        case kThird: load_sound(mark, kSound); break;
        default: break;
        }
    return 1;
}
void SoundLoop::change(SoundLoop* s, addr sounds, const Vec* place, uint32_t velocity) {
    constexpr uint32_t kEnding = 0x20;                     // of the sounds
    const addr settings = sounds + kEnding;
    const auto update = [&] { xmn::world::FadingPlayer::update(reinterpret_cast<world::FadingPlayer*>(s), guest::ptr<const world::FadingSoundSet>(settings), 0, place, guest::ptr<const world::Vec>(velocity), 1, 0, 1, 0, 1); };
    update();
    Local<SoundEnding> ending;
    *ending = guest::ref<SoundEnding>(settings);
    s->rest = s->flags & 2 ? ending->after_loop : ending->at_once;
    for (uint32_t i = 5; i--;) xmn::world::NamedSound::destruct(guest::ptr<world::NamedSound>(guest::to_guest(&ending->voices[i])));
    update();
}
} // namespace xmn::world
