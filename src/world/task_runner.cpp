#include "world/program.h"
#include "world/behavior.h"
#include "world/entity_life.h"
#include "world/task_runner.h"
#include "world/places.h"
#include "world/sights.h"
#include "world/teams.h"
#include "zge/runtime_types.h"

namespace xmn::world {
namespace {
constexpr uint32_t kWhereToAim = 0x17b87cc;                // question to a target

// The class name of a task: looked up for messages for developers, and the C library remembers it.
void name_class(Action* action) { zge::type_name(zge::type_of(action)); }
Action* new_action(uint32_t task) {
    return original::create_task(guest::ref<addr>(xmn::world::objects_of_mode() + 0xc) + 0x9c, original::task_kind(task).name, 0);
}
bool aim_point(AIEntity* entity, Vec& to) {
    Local<Vec> place;
    if (port::virtual_call<uint32_t>(entity->target.get(), 8, kWhereToAim, &*place) != 1) return false;
    to = *place;
    return true;
}
bool look_point(void* target, Vec& to) {
    Local<Vec> place;
    if (void* const character = original::cast<void>(target, original::kCharacterType)) original::skeleton_point(character, zge::name_hash(0, "Neck"), &*place);
    else if (void* const other = original::cast<void>(target, original::kTargetType)) port::virtual_call<void>(other, 25, &*place);
    else return false;
    to = *place;
    return true;
}
void set_point(float (&to)[3], const Vec& from) { to[0] = from.x, to[1] = from.y, to[2] = from.z; }
}
// ---- the running task
int TaskRunner::finish() {
    if (!action) return 0;
    name_class(action.get());
    action->end(entity.get());
    if (action) action->destroy();
    action = {};
    if (data && data->status == Status::Running) data->status = Status::Done;
    release(data);
    current = 0;
    return 1;
}
// The most important of the tasks that wait and the running one; of equals the first. Answers whether that is another than the running one.
int choose_task(TaskRunner* runner, uint32_t* task, Ptr<TaskData>* data) {
    runner->next[runner->next_count] = *task;
    runner->next_data[runner->next_count] = *data;
    const uint32_t count = ++runner->next_count;
    uint32_t best = runner->next[0], at = 0;
    for (uint32_t i = 1; i < count; ++i)
        if (original::task_kind(runner->next[i]).priority > original::task_kind(best).priority) best = runner->next[i], at = i;
    for (uint32_t i = 0; i < count; ++i) {
        if (i == at || !runner->next_data[i]) continue;
        runner->next_data[i]->status = Status::Interrupted;
        release(runner->next_data[i]);
    }
    runner->next_count = 0;
    if (at == count - 1) return 0;
    *task = best;
    *data = runner->next_data[at];
    if (*data) (*data)->status = Status::Running;
    return 1;
}
static void update_look(TaskRunner* runner, float dt) {
    if (runner->look_time > 0) {
        runner->look_time = runner->look_time - x87(dt);
        if (runner->look_time <= 0) {
            if (runner->looks) runner->forget_target();
            else runner->look_at_target(runner->look_kind);
        }
    }
    if (runner->slow_time <= 0) return;
    runner->slow_time = runner->slow_time - x87(dt);
    if (runner->slow_time <= 0) original::set_animation_speed(runner->entity->model(), runner->usual_speed);
}
void update_look_and_speed(TaskRunner* runner, float dt) { update_look(runner, dt); }
int TaskRunner::queue(uint32_t task, TaskData* data_, addr then) {
    if (!sequence) sequence = 1;
    queued[sequence_end] = {task, to_ptr(data_), then};
    if (++sequence_end >= 8) sequence_end = 0;
    return 1;
}
int update_tasks(TaskRunner* runner, float dt) {
    if (dt == 0) return 0;
    update_look(runner, dt);
    if (runner->sequence) original::run_sequence(runner);
    uint32_t task = runner->current;
    Ptr<TaskData> chosen = runner->data;
    if (choose_task(runner, &task, &chosen)) {
        AIEntity* const entity = runner->entity.get();
        runner->data = {};
        if (runner->action) {
            runner->action->end(entity);
            if (runner->action) runner->action->destroy();
            runner->action = {};
            runner->current = 0;
        }
        while (runner->mover_count && runner->mode & TaskRunner::Inner) runner->pop();
        Action* const action = new_action(task);
        runner->action = to_ptr(action);
        name_class(action);
        runner->data = chosen;
        runner->current = task;
        runner->action->start(runner->entity.get(), chosen.get());
    } else if (runner->action && runner->action->update(runner->entity.get(), dt)) runner->finish();
    const uint32_t movers = runner->mover_count;
    for (uint32_t i = movers; i-- > 0;)
        if (runner->movers[i]->update(runner->entity.get(), dt)) runner->pop();
    return 1;
}
// ---- movers
void TaskRunner::push(Action* mover) {
    if (mode == OwnMover) {
        waiting_mover = movers[0];
        waiting_data = mover_data[0];
        mode = OwnMover | MoverWaits;
        movers[0] = to_ptr(mover);
    } else movers[mover_count++] = to_ptr(mover);
}
void TaskRunner::pop() {
    --mover_count;
    if (movers[mover_count]) movers[mover_count]->destroy();
    movers[mover_count] = {};
    release(mover_data[mover_count]);
    if (!(mode & MoverWaits) || mover_count) return;
    mode = OwnMover;
    movers[0] = waiting_mover;
    mover_data[0] = waiting_data;
    waiting_data = {};
    waiting_mover = {};
    mover_count = 1;
}
int add_mover(TaskRunner* runner, uint32_t task, TaskData* data) {
    if (runner->next_count || runner->mode & TaskRunner::OwnMover) {
        if (data) data->status = Status::Interrupted;
        return 1;
    }
    if (data) ++data->references;
    runner->mode = TaskRunner::OwnMover;
    runner->movers[runner->mover_count] = to_ptr(new_action(task));
    runner->movers[runner->mover_count]->start(runner->entity.get(), data);
    runner->mover_data[runner->mover_count] = to_ptr(data);
    ++runner->mover_count;
    return 1;
}
// ---- where it looks
void TaskRunner::forget_target() {
    looks = 0;
    entity->flags_510 &= ~AIEntity::AimsAtTarget;
    entity->flags_510 &= ~AIEntity::LooksAtTarget;
    look_time = 0;
    look_kind = 0;
}
void TaskRunner::look_at_target(uint32_t kind) {
    if (void* const target = entity->target.get()) {
        look_kind = kind;
        Vec place;
        if (kind == 2 && aim_point(entity.get(), place)) {
            looks = 1;
            entity->flags_510 |= AIEntity::AimsAtTarget;
            set_point(entity->aim_at, place);
        } else if (kind == 1 && look_point(target, place)) {
            looks = 1;
            entity->flags_510 |= AIEntity::LooksAtTarget;
            set_point(entity->look_at, place);
        }
    }
    look_time = 0;
}
void TaskRunner::aim(AIEntity* of) {
    Vec place;
    if (!aim_point(of, place)) return;
    set_point(of->aim_at, place);
    of->flags_510 |= AIEntity::AimsAtTarget;
}
void TaskRunner::follow_with_eyes(AIEntity* of) {
    Vec place;
    if (!look_point(of->target.get(), place)) return;
    set_point(of->look_at, place);
    of->flags_510 |= AIEntity::LooksAtTarget;
}
void TaskRunner::slow_down(float seconds) {
    if (slow_time <= 0) {
        const addr model = entity->model();
        usual_speed = original::animation_speed(model);
        original::set_animation_speed(model, 0.25f);
        slow_time = seconds;
    } else if (slow_time < seconds) slow_time = seconds;
}
// ---- events
int runner_event(TaskRunner* runner, AIEntity* entity, Event* e) {
    switch (e->name()) {
    case zge::name_hash(0, "AnimAttackCheck"):
    case zge::name_hash(0, "ContinueCombo"):
    case zge::name_hash(0, "DEATH"):
    case zge::name_hash(0, "Collision"):
    case zge::name_hash(0, "AnimVulnerableCheck"):
    case zge::name_hash(0, "AttackCollision"):
    case zge::name_hash(0, "ReadyToTeleport"):
    case zge::name_hash(0, "AttackCancelled"):
        if (Action* const action = entity->tasks->action.get()) action->event(entity, e);
        break;
    case zge::name_hash(0, "LostSightOfPlayer"): say_target_lost(entity); break;
    case zge::name_hash(0, "SightedPlayer"): {
        xmn::world::set_alarm(xmn::world::ai_places(), 1);
        void* const seen = static_cast<EntityEvent*>(e)->other.get();
        if (target_distance(target_manager(), entity, seen) < original::startle_distance()) {
            const uint32_t startle = zge::name_hash(entity->definition->animation_set, ".startle");
            if (original::find_animation(startle)) {
                PlayTask* const t = new_play_task(startle, 0, 1);
                add_task(runner, Task::Evade, t);
                release_task(t);
            }
            say(entity, zge::name_hash(port::virtual_call<uint32_t>(seen, 10), ".startle"));
        } else say(entity, port::virtual_call<uint32_t>(seen, 10));
        break;
    }
    default: break;
    }
    return 1;
}
// ---- life
TaskRunner* construct_runner(TaskRunner* runner, AIEntity* entity) {
    runner->entity = to_ptr(entity);
    runner->current = 0;
    runner->data = {};
    runner->next_count = 0;
    runner->action = {};
    for (auto& m : runner->movers) m = {};
    for (auto& d : runner->mover_data) d = {};
    runner->mover_count = 0;
    runner->mode = TaskRunner::Inner;
    runner->waiting_mover = {};
    runner->waiting_data = {};
    runner->slow_time = 0;
    runner->usual_speed = 1;
    runner->look_time = 0;
    runner->looks = runner->look_kind = 0;
    runner->sequence = runner->sequence_at = runner->sequence_end = 0;
    return runner;
}
void destruct_runner(TaskRunner* runner) {
    for (uint32_t i = 0; i < runner->next_count; ++i)
        if (runner->next_data[i].value != runner->data.value) release(runner->next_data[i]);
    release(runner->data);
    if (runner->action) runner->action->destroy();
    for (auto& m : runner->movers) if (m) m->destroy();
    if (runner->waiting_mover) runner->waiting_mover->destroy();
    release(runner->waiting_data);
}
uint32_t name_of_task(uint32_t task) { return original::task_kind(task).name; }
int is_running(TaskRunner* r, const Behavior* b) { return b->task.value == r->data.value; }
} // namespace xmn::world
