#include "world/sound_tasks.h"
#include "world/anim_object.h"
#include "world/entity_life.h"
#include "world/sights.h"

namespace xmn::world {
using zge::name_hash;
namespace {
const Vec* voice_place(AIEntity* e) { return world::voice_place(e, e->voice_bone); }
void play_voice(AIEntity* e, int on) {
    port::virtual_call<void>(&e->speaker, 0, e->voice, guest::to_guest(e->speech.get()), on, voice_place(e), 0, on, 1, e->voice_about);
}
uint32_t name_about(Entity* who, const char* what) { return name_hash(port::virtual_call<uint32_t>(who, 10), what); }
}
void speak(AIEntity* e, uint32_t task, uint32_t detail, uint32_t about) {
    const addr voices = e->definition->voices;
    if (!voices || e->voice_task == task || !e->speech || port::virtual_call<int>(&e->damage_interface, 5)) return;
    const uint32_t voice = original::voice_for(voices, task, detail);
    e->voice_task = task;
    if (!voice || (e->voice == voice && e->voice_about == about)) return;
    e->voice = voice;
    e->voice_about = about;
    play_voice(e, 1);
}
void stop_speaking(AIEntity* e) {
    if (!e->voice || !e->speech) return;
    play_voice(e, 0);
    e->voice_task = e->voice_about = e->voice = 0;
}
void say(AIEntity* e, uint32_t name) {
    if (const addr voices = e->definition->voices; voices && e->speech) xmn::world::TaskSpeaker::say_sighted(reinterpret_cast<world::TaskSpeaker*>(&e->speaker), guest::ptr<const world::TaskVoices>(voices), guest::ptr<world::VoiceSlot>(e->speech.value), voice_place(e), 0, name);
}
void say_target_lost(AIEntity* e) {
    if (const addr voices = e->definition->voices; voices && e->speech) xmn::world::TaskSpeaker::say_lost(reinterpret_cast<world::TaskSpeaker*>(&e->speaker), guest::ptr<const world::TaskVoices>(voices), guest::ptr<world::VoiceSlot>(e->speech.value), voice_place(e), 0);
}
int hears_teleport(AIEntity* e, Entity* who) {
    say(e, name_about(who, e->target.get() == who ? ".bamf" : ".bamfHeard"));
    return 1;
}
// Somebody arrives by teleport: who is near gets a fright.
int hears_arrival(AIEntity* e, Entity* who) {
    SightManager* const sights = target_manager();
    const float distance = target_info(sights, e, who)->distance;
    if (distance < 3) {
        const uint32_t animation = name_hash(e->definition->animation_set, ".startle");
        if (original::find_animation(animation)) {
            Ptr<PlayTask> task = to_ptr(new_play_task(animation, 0, 0));
            task->is_done = 0;
            add_task(e->tasks.get(), Task::Evade, task.get());
            release(task);
        }
        say(e, name_about(who, ".deBamfStartle"));
    } else if (distance < 5) say(e, name_about(who, e->target.get() == who ? ".deBamf" : ".deBamfHeard"));
    else say_target_lost(e);
    if (original::teleport_distance() > original::short_teleport()) {
        e->call<void>(66, 1);
        set_alertness(sights, e, 0x19);
    }
    return 1;
}
} // namespace xmn::world
