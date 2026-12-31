#include "world/ai_task.h"

namespace xmn::world {
int release_task(TaskData* t) {
    if (--t->references) return 0;
    give(original::task_pool(), t);
    return 1;
}
PlayTask* new_play_task(uint32_t animation, float duration, uint32_t face_target, float blend) {
    PlayTask* const t = new_task<PlayTask>();
    t->animation = animation;
    t->duration = duration;
    t->is_done = 0;
    t->face_target = face_target;
    t->has_place = 0;
    t->blend = blend;
    return t;
}
AttackTask* new_attack_task(uint32_t kind) {
    AttackTask* const t = new_task<AttackTask>();
    t->kind = kind;
    t->detail = t->stance = 0;
    t->number_1c = t->number_20 = t->number_24 = t->number_28 = t->number_2c = t->number_30 = 0;
    return t;
}
MoveTask* new_move_task(const Vec& to, bool to_is_local, const Vec& from, uint32_t animation, float follow_distance, uint32_t follows_target, uint32_t idle_animation) {
    MoveTask* const t = new_task<MoveTask>();
    if (to_is_local) copy_place(t->to, to);
    else t->to = to;
    copy_place(t->from, from);
    t->turn = 0;
    t->animation = animation;
    t->idle_animation = idle_animation;
    t->follows_target = follows_target;
    t->follow_distance = follow_distance;
    return t;
}
MoveTask* construct_move_task(MoveTask* t, const Vec* to, const Vec* from, uint32_t animation, uint32_t follows_target, float follow_distance, uint32_t turn, uint32_t idle_animation) {
    static_cast<TaskData&>(*t) = {0, 1, Status::New, 0};
    t->to = *to;
    t->from = *from;
    t->animation = animation;
    t->idle_animation = idle_animation;
    t->turn = uint16_t(turn);
    t->follows_target = follows_target;
    t->follow_distance = follow_distance;
    return t;
}
ThrownTask* construct_thrown_task(ThrownTask* t, const ThrowOrder* order, uint32_t touches) {
    static_cast<TaskData&>(*t) = {0, 1, Status::New, 0};
    t->velocity = order->velocity;
    t->from = order->from;
    t->unknown_14 = order->unknown_38;
    t->touches = touches;
    t->behaviour = order->behaviour;
    t->unknown_40 = order->unknown_34;
    return t;
}
TeleportTask* new_teleport_task(uint32_t animation, const Vec* to, uint32_t near_target, float time) {
    TeleportTask* const t = new_task<TeleportTask>();
    t->animation = animation;
    if (to) t->to = *to;
    else {
        t->to = {};
        port::garbage(&t->to, sizeof t->to);
    }
    t->near_target = near_target;
    t->time = time;
    t->extra = 0;
    return t;
}
int add_task(TaskRunner* runner, Task task, TaskData* data) {
    if (data) ++data->references;
    runner->next[runner->next_count] = uint32_t(task);
    runner->next_data[runner->next_count] = to_ptr(data);
    ++runner->next_count;
    return 1;
}
void end_event(Event* e) {
    constexpr addr kBrainEventTable = 0x7babe0;
    e->table = kBrainEventTable;
}
int queue_task(TaskRunner* runner, uint32_t task, TaskData* data, addr done) {
    constexpr uint32_t kQueued = 8;
    if (!runner->sequence) runner->sequence = 1;
    TaskRunner::Queued& q = runner->queue()[runner->sequence_end];
    q.task = task;
    q.data = to_ptr(data);
    q.done = done;
    if (++runner->sequence_end >= kQueued) runner->sequence_end = 0;
    return 1;
}
int run_sequence(TaskRunner* runner) {
    constexpr uint32_t kQueued = 8;
    if (!runner->sequence) return 0;
    if (runner->sequence_end == runner->sequence_at) {
        if (runner->sequence == 1) return 0;
    } else if (runner->sequence == 1) runner->finish();    // what runs makes room for the first one
    if (runner->action) return 1;
    if (runner->sequence != 1) {
        const uint32_t before = runner->sequence_at ? runner->sequence_at - 1 : kQueued - 1;
        if (const addr done = runner->queue()[before].done) port::Original<void(AIEntity*)>::call(done, port::Convention::Cdecl, runner->entity.get());
    }
    if (runner->sequence_end == runner->sequence_at) {
        runner->sequence = runner->sequence_end = runner->sequence_at = 0;
        return 1;
    }
    const TaskRunner::Queued& q = runner->queue()[runner->sequence_at];
    add_task(runner, Task(q.task), q.data.get());
    runner->sequence = 2;
    if (++runner->sequence_at >= kQueued) runner->sequence_at = 0;
    return 1;
}
} // namespace xmn::world
