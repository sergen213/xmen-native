#pragma once
#include "world/ai_task.h"

namespace xmn::world {
TaskRunner* construct_runner(TaskRunner*, AIEntity*);
void destruct_runner(TaskRunner*);
int choose_task(TaskRunner*, uint32_t* task, Ptr<TaskData>* data);
int update_tasks(TaskRunner*, float dt);
void update_look_and_speed(TaskRunner*, float dt);
int add_mover(TaskRunner*, uint32_t task, TaskData*);
int runner_event(TaskRunner*, AIEntity*, Event*);
} // namespace xmn::world
