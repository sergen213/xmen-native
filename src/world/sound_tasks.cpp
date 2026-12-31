#include "world/sound_tasks.h"
#include "world/loaders.h"
#include "world/original.h"
#include "world/original_sound.h"
#include "world/sound_program.h"
#include "zge/memory.h"
#include "zge/text.h"
#include "zge/runtime_types.h"
#include <limits>
#include <optional>
#include <utility>

namespace xmn::world {
namespace {
namespace old = original;
constexpr float kNoEnd = std::numeric_limits<float>::max();
TaskVoice* voice_of(zge::Link* l) { return guest::ptr<TaskVoice>(guest::to_guest(l) - offsetof(TaskVoice, link)); }
void append(zge::Link& ring, zge::Link& l) {
    l = {to_ptr(&ring), ring.previous};
    ring.previous->next = to_ptr(&l);
    ring.previous = to_ptr(&l);
}
bool is_linked(const zge::Link& l) { return l.next && l.previous && l.next.get() != &l && l.previous.get() != &l; }
uint32_t place_of_task(uint32_t task) {
    const uint32_t count = old::task_count();
    port::Temporary<uint32_t> name;
    *name = task;
    const TaskName* const known = find_task_name(old::task_names().get(), count, &*name);
    return known ? known->index : count;
}
bool plays(const Ptr<VoiceSlot>& v) { return v && v->flags & VoiceSlot::Plays; }
VoiceSlot* speak(TaskSpeaker* s, uint32_t sound, const Vec* where, const Vec* velocity, uint32_t choice, VoiceSlot* speech) {
    return Speech::speak(guest::to_guest(s), sound, where, velocity, kNoEnd, choice, speech);
}

// ---- the readers of all tasks, open while a list is read
struct Reader { const char* element; const char* task; };
constexpr Reader kReaders[] = {
    {"AITask", ""}, {"AITaskDeath", "DeathTask"}, {"AITaskRagdollDeath", "RagdollDeathTask"}, {"AITaskTaunt", "Taunt"}, {"AITaskGetUp", "GetUp"},
    {"AITaskCircleLeft", "CircleLeft"}, {"AITaskCircleRight", "CircleRight"}, {"AITaskReload", "Reload"}, {"AITaskAdvance", "Action_Advance"},
    {"AITaskAmbush", "Action_Ambush"}, {"AITaskBlock", "Action_Block"}, {"AITaskCombatAdjust", "Action_CombatAdjust"}, {"AITaskCombatMove", "Action_CombatMove"},
    {"AITaskPlayDelay", "Action_PlayDelay"}, {"AITaskFallback", "Action_Fallback"}, {"AITaskFlySpline", "Action_FlyOnSpline"}, {"AITaskFlySplineVReg", "Action_FlyOnSplineVReg"},
    {"AITaskJumpToPoint", "Action_JumpToPoint"}, {"AITaskMeleeAttack", "Action_MeleeAttack"}, {"AITaskMeleeAttackContinuous", "Action_MeleeAttackContinuous"},
    {"AITaskMagicAttack", "Action_MagicAttack"}, {"AITaskMoveToPoint", "Action_MoveToPoint"}, {"AITaskPatrol", "Action_Patrol"}, {"AITaskPlayAnim", "Action_PlayAnim"},
    {"AITaskRangedAttack", "Action_RangedAttack"}, {"AITaskSearch", "Action_Search"}, {"AITaskSpawn", "Action_Spawn"}, {"AITaskTakeDamage", "Action_TakeDamage"},
    {"AITaskFlyWaypoints", "Mini_FlyWaypoints"}, {"AITaskFlyThroughAir", "FlyThroughAir"}, {"AITaskTeleport", "Action_Teleport"}, {"AITaskDespawn", "Action_Despawn"},
    {"AITaskFlyDown", "Action_FlyDown"}, {"AITaskFlyUp", "Action_FlyUp"}, {"AITaskIdle", "InfiniteIdle"}};
constexpr int kReaderCount = std::size(kReaders);
addr table_of_reader(int i) { return i ? old::kFirstTaskScopeTable + (i - 1) * 0x10 : old::kTaskScopeTable; }
class TaskReaders {
    struct Scopes { TaskScope each[kReaderCount]; };
    port::Temporary<Scopes> scopes_;
public:
    explicit TaskReaders(TaskVoices* voices) {
        for (int i = 0; i < kReaderCount; ++i) {
            TaskScope& s = scopes_->each[i];
            add_scope(&s, zge::name_hash(0, kReaders[i].element), table_of_reader(i));
            s.voices = to_ptr(voices);
            s.task = zge::name_hash(0, kReaders[i].task);
        }
    }
    ~TaskReaders() {
        for (int i = kReaderCount; i--;) {
            TaskScope& s = scopes_->each[i];
            s.table = old::kScopeTable;
            if (s.flags & 1) zge::remove(&s);
        }
    }
};
}
// ---- names of tasks
TaskName* find_task_name(TaskName* names, uint32_t count, const uint32_t* name) {
    for (uint32_t first = 0, last = count - 1; first <= last;) {
        const uint32_t middle = (first + last) >> 1;
        TaskName& t = names[middle];
        if (*name == t.name) return &t;
        if (*name > t.name) first = middle + 1;
        else if (middle) last = middle - 1;
        else break;
    }
    return nullptr;
}
void sort_task_names(TaskName* names, uint32_t first, uint32_t end) {
    while (end > first + 1) {
        const uint32_t pivot = names[first].name;
        uint32_t i = first + 1, j = end;
        while (i < j) {
            if (names[i].name <= pivot) ++i;
            else std::swap(names[i], names[--j]);
        }
        std::swap(names[i - 1], names[first]);
        sort_task_names(names, first, i - 1);
        first = j;
    }
}
void create_task_names() {
    const uint32_t count = old::task_count();
    auto* const names = static_cast<TaskName*>(zge::operator_new(count * sizeof(TaskName)));
    old::task_names() = to_ptr(names);
    for (uint32_t i = 0; i < count; ++i) names[i] = {i, zge::name_hash(0, old::name_of_task(i))};
    sort_task_names(names, 0, count);
}
void forget_task_names() {
    zge::operator_delete(old::task_names().get());
    old::task_names() = {};
}

// ---- a voice
void TaskVoice::destruct(TaskVoice* v) {
    if (is_linked(v->link)) {
        v->link.next->previous = v->link.previous;
        v->link.previous->next = v->link.next;
        v->link = {to_ptr(&v->link), to_ptr(&v->link)};
    }
    v->table = old::kTaskVoiceBaseTable;
}
TaskVoice* TaskVoice::destroy(TaskVoice* v, uint32_t with_memory) {
    destruct(v);
    if (with_memory & 1) zge::operator_delete(v);
    return v;
}
uint8_t TaskVoice::read(TaskVoice* v, zge::XmlDocument* xml, const char* prefix) {
    v->key = read_sound_name(xml, "BehaviorKey", 0, nullptr, nullptr);
    v->is_speech = uint8_t((v->is_speech & 0xfe) | (read_sound_flag(xml, "Speech", v->is_speech & 1, nullptr) & 1));
    v->starts = read_sound_name(xml, "ActivateSound", 0, nullptr, prefix);
    v->ends = read_sound_name(xml, "DeactivateSound", 0, nullptr, prefix);
    v->goes_on = read_sound_name(xml, "AmbienceSound", 0, nullptr, prefix);
    return 1;
}
void TaskVoice::take(TaskVoice* v, void* other) {
    const auto* const from = static_cast<const TaskVoice*>(zge::dynamic_cast_to(other, old::kSoundSetBaseType, old::kTaskVoiceType));
    v->key = from->key;
    v->is_speech = uint8_t((v->is_speech & 0xfe) | (from->is_speech & 1));
    if (from->starts) v->starts = from->starts;
    if (from->ends) v->ends = from->ends;
    if (from->goes_on) v->goes_on = from->goes_on;
}
void TaskVoice::inherit(TaskVoice* v, void* other) {
    const auto* const from = static_cast<const TaskVoice*>(zge::dynamic_cast_to(other, old::kSoundSetBaseType, old::kTaskVoiceType));
    if (!v->key) v->key = from->key;
    v->is_speech = uint8_t((v->is_speech & 0xfe) | (from->is_speech & 1));
    if (!v->starts) v->starts = from->starts;
    if (!v->ends) v->ends = from->ends;
    if (!v->goes_on) v->goes_on = from->goes_on;
}

// ---- the voices of an enemy
TaskVoices* TaskVoices::construct(TaskVoices* t, const char*, const char*) {
    const uint32_t count = old::task_count() + 1;
    t->table = old::kTaskVoicesTable;
    t->sights = t->loses = 0;
    t->rings = to_ptr(static_cast<zge::Link*>(zge::operator_new(count * sizeof(zge::Link))));
    for (uint32_t i = 0; i < count; ++i) {
        zge::Link& ring = t->rings.get()[i];
        ring = {to_ptr(&ring), to_ptr(&ring)};
    }
    return t;
}
void TaskVoices::destruct(TaskVoices* t) {
    t->table = old::kTaskVoicesTable;
    for (uint32_t i = 0; i < old::task_count() + 1; ++i) {
        zge::Link& ring = t->rings.get()[i];
        while (ring.next.get() != &ring) port::virtual_call<void>(voice_of(ring.next.get()), TaskVoice::Destroy, 1);
    }
    zge::operator_delete(t->rings.get());
    t->rings = {};
    t->table = old::kTaskVoiceBaseTable;
}
TaskVoices* TaskVoices::destroy(TaskVoices* t, uint32_t with_memory) {
    destruct(t);
    if (with_memory & 1) zge::operator_delete(t);
    return t;
}
uint8_t TaskVoices::is_empty(const TaskVoices* t) {
    for (uint32_t i = 0; i < old::task_count() + 1; ++i)
        if (const zge::Link& ring = t->rings.get()[i]; ring.next.get() != &ring) return 0;
    return 1;
}
TaskVoice* TaskVoices::find(const TaskVoices* t, uint32_t task, uint32_t key) {
    zge::Link* const rings = t->rings.get();
    zge::Link& ring = rings[place_of_task(task)];
    zge::Link& any = rings[old::task_count()];
    TaskVoice* otherwise = any.next.get() == &any ? nullptr : voice_of(any.next.get());
    for (zge::Link* l = ring.next.get(); l != &ring; l = l->next.get()) {
        TaskVoice* const v = voice_of(l);
        if (v->key == key) return v;
        if (!v->key) otherwise = v;
    }
    return otherwise;
}
uint8_t TaskVoices::read(TaskVoices* t, zge::XmlDocument* xml, const char* prefix) {
    const TaskReaders readers(t);
    t->sights = read_sound_name(xml, "TargetSightedSound", 0, nullptr, prefix);
    t->loses = read_sound_name(xml, "TargetLostSound", 0, nullptr, prefix);
    return port::virtual_call<uint8_t>(guest::ptr(old::xml_loader()), 3, xml, old::kAllElements, 0, 1, 1);
}
void TaskVoices::take(TaskVoices* t, void* other) {
    const TaskReaders readers(t);
    const auto* const from = static_cast<const TaskVoices*>(zge::dynamic_cast_to(other, old::kSoundSetBaseType, old::kTaskVoicesType));
    for (uint32_t i = 0; i < old::task_count() + 1; ++i) {
        zge::Link& ring = from->rings.get()[i];
        for (zge::Link* l = ring.next.get(); l != &ring; l = l->next.get()) {
            TaskVoice* const theirs = voice_of(l);
            zge::XmlScope* const scope = guest::ptr<zge::XmlScopes>(old::xml_loader())->find(theirs->element);
            TaskVoice* const mine = port::virtual_call<TaskVoice*>(scope, 2, text::kNoText.at);
            port::virtual_call<void>(mine, TaskVoice::Take, theirs);
            append(t->rings.get()[i], mine->link);
        }
    }
    if (from->sights) t->sights = from->sights;
    if (from->loses) t->loses = from->loses;
}
void TaskVoices::inherit(TaskVoices* t, void* other) {
    const TaskReaders readers(t);
    const auto* const from = static_cast<const TaskVoices*>(zge::dynamic_cast_to(other, old::kSoundSetBaseType, old::kTaskVoicesType));
    for (uint32_t i = 0; i < old::task_count() + 1; ++i) {
        zge::Link& ring = from->rings.get()[i];
        for (zge::Link* l = ring.next.get(); l != &ring; l = l->next.get()) {
            TaskVoice* const theirs = voice_of(l);
            zge::XmlScope* const scope = guest::ptr<zge::XmlScopes>(old::xml_loader())->find(theirs->element);
            TaskVoice* mine = find(t, theirs->task, theirs->key);
            if (!mine) mine = port::virtual_call<TaskVoice*>(scope, 2, text::kNoText.at);
            port::virtual_call<void>(mine, TaskVoice::Inherit, theirs);
            if (!is_linked(mine->link)) append(t->rings.get()[i], mine->link);
        }
    }
    if (!t->sights) t->sights = from->sights;
    if (!t->loses) t->loses = from->loses;
}
TaskVoice* TaskScope::create(TaskScope* s, const char*) {
    auto* const v = static_cast<TaskVoice*>(zge::operator_new(sizeof(TaskVoice)));
    if (!v) return nullptr;
    v->table = old::kTaskVoiceTable;
    v->element = s->tag;
    v->task = s->task;
    v->is_speech &= 0xfe;
    v->starts = v->ends = v->goes_on = v->key = 0;
    v->link = {to_ptr(&v->link), to_ptr(&v->link)};
    return v;
}
uint8_t TaskScope::element(TaskScope* s, zge::XmlDocument* xml, uint32_t, uint32_t) {
    auto* const v = port::virtual_call<TaskVoice*>(s, 2, 0);
    append(s->voices->rings.get()[place_of_task(s->task)], v->link);
    return port::virtual_call<uint8_t>(v, TaskVoice::Read, xml, 0);
}

// ---- speaking
void TaskSpeaker::play(TaskSpeaker*, const NamedSound* sound, VoiceSlot* slot, const Vec* where, const Vec* velocity, uint32_t choice, uint8_t once) {
    const bool streams = sound->kind() == NamedSound::Stream;
    if (streams && slot->flags & VoiceSlot::Plays) return;
    VoiceSlot::forget(slot);
    VoiceSlot::play(slot, sound, where, velocity, choice, once, !streams, -1);
}
void TaskSpeaker::switch_to(TaskSpeaker* s, const TaskVoice* task, VoiceSlot* speech, uint8_t on, const Vec* where, const Vec* velocity, uint8_t even_if_same, uint32_t, uint32_t choice) {
    constexpr float kMoment = 0.001f;
    if (old::scene_runs()) return;
    port::virtual_call<void>(s, Update, task, speech, kMoment, where, velocity, choice);
    if (on != (s->is_on & 1) || even_if_same) {
        const uint32_t name = on ? task->starts : task->ends;
        if (task->is_speech & 1) {
            if (!plays(s->voice)) s->voice = to_ptr(speak(s, name, where, velocity, choice, speech));
        } else {
            port::Temporary<NamedSound> sound;
            NamedSound::construct(&*sound, 0);
            NamedSound::set(&*sound, name, 0, 1);
            if (s->voice) play(s, &*sound, s->voice.get(), where, velocity, choice, 1);
            else play_once(&*sound, where, velocity, choice, 1);
            if (on) play(s, &s->ambience, &s->loop, where, velocity, choice, 0);
            else if (s->loop.kind != NamedSound::Stream) VoiceSlot::stop(&s->loop);
            NamedSound::destruct(&*sound);
        }
    }
    s->is_on = uint8_t((s->is_on & 0xfe) | (on & 1));
}
void TaskSpeaker::update(TaskSpeaker* s, const TaskVoice* task, VoiceSlot* speech, float, const Vec* where, const Vec* velocity, uint32_t choice) {
    if (speech && s->voice.get() != speech) {
        if (s->voice) VoiceSlot::forget(s->voice.get());
        s->voice = to_ptr(speech);
    }
    if (s->voice) {
        VoiceSlot::move(s->voice.get(), where, velocity, nullptr);
        if (!plays(s->voice)) s->voice = {};
    }
    if (!(s->is_on & 1)) return;
    if (!(task->is_speech & 1)) VoiceSlot::move(&s->loop, where, velocity, &s->ambience);
    else if (!plays(s->voice)) s->voice = to_ptr(speak(s, task->goes_on, where, velocity, choice, speech));
}
void TaskSpeaker::say_sighted(TaskSpeaker* s, const TaskVoices* voices, VoiceSlot* speech, const Vec* where, const Vec* velocity, uint32_t choice) {
    if (plays(s->voice)) return;
    VoiceSlot* const said = speak(s, voices->sights, where, velocity, choice, speech);
    s->last_said = choice;
    s->voice = to_ptr(said);
}
void TaskSpeaker::say_lost(TaskSpeaker* s, const TaskVoices* voices, VoiceSlot* speech, const Vec* where, const Vec* velocity) {
    if (!s->last_said) return;
    if (!plays(s->voice)) s->voice = to_ptr(speak(s, voices->loses, where, velocity, s->last_said, speech));
    s->last_said = 0;
}
} // namespace xmn::world
