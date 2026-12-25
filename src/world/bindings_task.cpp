// The task runner, and what tasks and behaviours share: directions, turning.
#include "world/bindings.h"
#include "world/behavior.h"
#include "world/task_runner.h"

namespace xmn::world {
namespace {
using port::function;
using port::method;

void push_mover(TaskRunner* r, Action* a) { r->push(a); }
void pop_mover(TaskRunner* r) { r->pop(); }
void clear_movers(TaskRunner* r) { r->clear_movers(); }
Action* own_mover(TaskRunner* r) { return r->own_mover(); }
uint32_t mover_count(TaskRunner* r) { return r->mover_count; }
void slow_down(TaskRunner* r, float seconds) { r->slow_down(seconds); }
void stop_looking(TaskRunner* r, float after) { r->stop_looking(after); }
void forget_target(TaskRunner* r) { r->forget_target(); }
void look_at_target(TaskRunner* r, uint32_t kind) { r->look_at_target(kind); }
void follow_with_eyes(TaskRunner* r, AIEntity* e) { r->follow_with_eyes(e); }
void aim(TaskRunner* r, AIEntity* e) { r->aim(e); }
int finish(TaskRunner* r) { return r->finish(); }
uint32_t name_of_task(uint32_t task) { return original::task_kind(task).name; }
void set_look_point(AIEntity* e, const Vec* p) { e->look_at[0] = p->x, e->look_at[1] = p->y, e->look_at[2] = p->z; }
void set_next_corner(AIEntity* e, const Vec* p) { e->next_corner[0] = p->x, e->next_corner[1] = p->y, e->next_corner[2] = p->z; }
int is_running(TaskRunner* r, Behavior* b) { return b->task.value == r->data.value; }
void reach_of(uint32_t, uint32_t direction, float* degrees, float* distance) {
    const auto& r = original::reach(direction);
    *degrees = r.degrees;
    *distance = r.distance;
}

constexpr port::Binding kRunner[] = {
    method<&construct_runner>(0x50dab0, "world::construct_runner"),
    method<&destruct_runner>(0x50e040, "world::destruct_runner"),
    method<&push_mover>(0x50db20, "world::TaskRunner::push"),
    method<&pop_mover>(0x50e280, "world::TaskRunner::pop"),
    method<&clear_movers>(0x50e300, "world::TaskRunner::clear_movers"),
    method<&own_mover>(0x50db60, "world::TaskRunner::own_mover"),
    method<&mover_count>(0x50db70, "world::TaskRunner::mover_count"),
    method<&slow_down>(0x50db80, "world::TaskRunner::slow_down"),
    method<&stop_looking>(0x50dbe0, "world::TaskRunner::stop_looking"),
    function<&name_of_task>(0x50dc80, "world::name_of_task"),
    method<&set_look_point>(0x50dc90, "world::set_look_point"),
    method<&is_running>(0x50dcf0, "world::is_running"),
    method<&add_mover>(0x50dd10, "world::add_mover"),
    method<&forget_target>(0x50dda0, "world::TaskRunner::forget_target"),
    method<&look_at_target>(0x50ddd0, "world::TaskRunner::look_at_target"),
    method<&aim>(0x50df00, "world::TaskRunner::aim"),
    method<&follow_with_eyes>(0x50df60, "world::TaskRunner::follow_with_eyes"),
    method<&choose_task>(0x50e0f0, "world::choose_task"),
    method<&finish>(0x50e200, "world::TaskRunner::finish"),
    method<&runner_event>(0x50e330, "world::runner_event"),
    method<&update_look_and_speed>(0x50e4b0, "world::update_look_and_speed"),
    method<&update_tasks>(0x50e650, "world::update_tasks"),
};
constexpr port::Binding kTurning[] = {
    function<&across>(0x4ec200, "world::across"),
    function<&basis_along>(0x4dfec0, "world::basis_along"),
    method<&turn_to>(0x5212a0, "world::turn_to"),
    method<&face_target>(0x523e10, "world::face_target"),
    method<&set_direction>(0x5211d0, "world::set_direction"),
    method<&set_next_corner>(0x531260, "world::set_next_corner"),
    function<&step_is_free>(0x52bb90, "world::step_is_free"),
    function<&turn_toward_target>(0x52bc70, "world::turn_toward_target"),
    function<&turn_toward_place>(0x52bf20, "world::turn_toward_place"),
    function<&reach_of>(0x536850, "world::reach_of"),
};
} // namespace
std::vector<std::span<const port::Binding>> task_bindings() { return {kRunner, kTurning}; }
} // namespace xmn::world
