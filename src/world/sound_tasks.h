#pragma once
// What enemies say or let hear while they do something: a list of voices for each task, by the state that is on (its key).
#include "world/sound_play.h"
#include "zge/containers.h"
#include "zge/xml_loader.h"

namespace xmn::world {
struct TaskVoice {                                         // Sound::SetAITask
    enum Slot : uint32_t { Destroy, Read, Take, Inherit };
    addr table;
    uint32_t starts, ends, goes_on;                        // names of sounds
    zge::Link link;                                        // in the ring of its task
    uint32_t task, element;                                // names
    uint32_t key;                                          // 0: for every state that has no voice of its own
    uint8_t is_speech, unknown_25[3];

    static TaskVoice* destroy(TaskVoice*, uint32_t with_memory);
    static void destruct(TaskVoice*);
    static uint8_t read(TaskVoice*, zge::XmlDocument*, const char* prefix);
    static void take(TaskVoice*, void* other);             // all that the other one has
    static void inherit(TaskVoice*, void* other);
};
static_assert(sizeof(TaskVoice) == 0x28 && offsetof(TaskVoice, link) == 0x10 && offsetof(TaskVoice, key) == 0x20);
struct TaskVoices {                                        // Sound::SetAITaskList
    addr table;
    uint32_t sights, loses;                                // the target
    Ptr<zge::Link> rings;                                  // one for each task and one for voices of no task

    static TaskVoices* construct(TaskVoices*, const char* name, const char* kind);
    static void destruct(TaskVoices*);
    static TaskVoices* destroy(TaskVoices*, uint32_t with_memory);
    static uint8_t is_empty(const TaskVoices*);
    static TaskVoice* find(const TaskVoices*, uint32_t task, uint32_t key);
    static uint8_t read(TaskVoices*, zge::XmlDocument*, const char* prefix);
    static void take(TaskVoices*, void* other);            // a copy of each voice of the other one, after those it has
    static void inherit(TaskVoices*, void* other);
};
struct TaskScope : zge::XmlScope {                         // reads the elements with one name
    Ptr<TaskVoices> voices;
    uint32_t task;

    static uint8_t element(TaskScope*, zge::XmlDocument*, uint32_t, uint32_t);
    static TaskVoice* create(TaskScope*, const char*);
};
static_assert(sizeof(TaskScope) == 0x1c && offsetof(TaskScope, task) == 0x18);
struct TaskSpeaker {                                       // Sound::SetAITaskInst, one for each enemy
    enum Slot : uint32_t { Switch, Update };
    addr table;
    Ptr<VoiceSlot> voice;
    NamedSound ambience;
    VoiceSlot loop;
    uint32_t last_said;                                    // the choice when it saw its target
    uint8_t is_on, unknown_1d[3];

    static void switch_to(TaskSpeaker*, const TaskVoice*, VoiceSlot* speech, uint8_t on, const Vec* where, const Vec* velocity, uint8_t even_if_same, uint32_t, uint32_t choice);
    static void update(TaskSpeaker*, const TaskVoice*, VoiceSlot* speech, float dt, const Vec* where, const Vec* velocity, uint32_t choice);
    static void say_sighted(TaskSpeaker*, const TaskVoices*, VoiceSlot* speech, const Vec* where, const Vec* velocity, uint32_t choice);
    static void say_lost(TaskSpeaker*, const TaskVoices*, VoiceSlot* speech, const Vec* where, const Vec* velocity);
    // A stream that plays already goes on.
    static void play(TaskSpeaker*, const NamedSound*, VoiceSlot*, const Vec* where, const Vec* velocity, uint32_t choice, uint8_t once);
};
static_assert(sizeof(TaskSpeaker) == 0x20 && offsetof(TaskSpeaker, last_said) == 0x18);
struct TaskName { uint32_t index, name; };                 // sorted by name
void create_task_names();
void forget_task_names();
TaskName* find_task_name(TaskName*, uint32_t count, const uint32_t* name);
void sort_task_names(TaskName*, uint32_t first, uint32_t end);
} // namespace xmn::world
