#include "menus/actions.h"
#include "menus/components.h"
#include "menus/memory.h"
#include "menus/original.h"
#include "menus/parts.h"
#include <cmath>
#include <cstddef>

namespace xmn::menus {
namespace {
constexpr std::tuple kAction{part(&Action::start_delay, name::startDelay, 0), part(&Action::on_start, name::OnStart), part(&Action::on_update, name::OnUpdate), part(&Action::on_end, name::OnEnd)};
constexpr std::tuple kInterpolate{part(&ActionInterpolate::loop_mode, name::loopMode, 0), part(&ActionInterpolate::interval_mode, name::intervalMode, 1),
    part(&ActionInterpolate::interval_value, name::intervalValue, 60), part(&ActionInterpolate::ratio, name::ratio_, 0)};

ActionSystem& the_actions() { return *original::action_system(); }
ActionInstance* instance_of(zge::Link* l) { return l ? reinterpret_cast<ActionInstance*>(reinterpret_cast<char*>(l) - offsetof(ActionInstance, link)) : nullptr; }
// What a script does may end other instances, but not the next one.
template <class F> void for_each_instance(F visit) {
    for (ActionInstance* i = instance_of(the_actions().running.first.get()); i;) {
        ActionInstance* const next = instance_of(i->link.next.get());
        visit(i);
        i = next;
    }
}
void remove(ActionInstance* i) { port::virtual_call<void>(i, 0, 1u); }
void begin(ActionInstance* i) { port::virtual_call<void>(i, 1); }
int advance(ActionInstance* i, float seconds) { return port::virtual_call<int>(i, 2, seconds); }
void end(ActionInstance* i) { port::virtual_call<void>(i, 3); }
} // namespace

// ---- actions -------------------------------------------------------------------------------------------------------------------
Action* Action::construct(const char* name) {
    Slot::construct(name, AsAction);
    table = original::kActionTable;
    construct_parts(this, kAction);
    return this;
}
void Action::destruct() {
    table = original::kActionTable;
    for_each_instance([&](ActionInstance* i) { if (i->action.get() == this) end(i); });
    destruct_parts(this, kAction);
    Slot::destruct();
}
Action* Action::destroy(uint32_t with_memory) {
    destruct();
    if (with_memory & 1) release(this);
    return this;
}
ActionInstance* Action::create_instance(Slot* caller) {
    auto* const i = static_cast<ActionInstance*>(zge::take(the_actions().instances.get()));
    i->flags |= ActionInstance::FromPool;
    return i->construct(this, caller);
}
ActionScript* ActionScript::create(const char* name) {
    auto* const a = static_cast<ActionScript*>(take(sizeof(ActionScript)));
    if (!a) return nullptr;
    a->construct(name);
    a->table = original::kActionScriptTable;
    a->on_start.detach();
    a->on_end.detach();
    a->on_update.set_name("Script");
    return a;
}
ActionInterpolate* ActionInterpolate::construct(const char* name) {
    Action::construct(name);
    table = original::kInterpolateTable;
    construct_parts(this, kInterpolate);
    return this;
}
ActionInterpolate* ActionInterpolate::destroy(uint32_t with_memory) {
    destruct_parts(this, kInterpolate);
    destruct();
    if (with_memory & 1) release(this);
    return this;
}
ActionInstance* ActionInterpolate::create_instance(Slot* caller) {
    auto* const i = static_cast<InterpolateInstance*>(zge::take(the_actions().instances.get()));
    i->flags |= ActionInstance::FromPool;
    return i->construct(this, caller);
}
ActionInterpolate* ActionInterpolate::create(const char* name) {
    auto* const a = static_cast<ActionInterpolate*>(take(sizeof(ActionInterpolate)));
    return a ? a->construct(name) : nullptr;
}

// ---- instances -----------------------------------------------------------------------------------------------------------------
ActionInstance* ActionInstance::construct(Action* a, Slot* for_whom) {
    table = original::kInstanceTable;
    action = {guest::to_guest(a)};
    caller = {guest::to_guest(for_whom)};
    waited = 0;
    flags = (flags & ~uint32_t(Started)) | Dead;            // until start()
    zge::push_back(&the_actions().running, &link);
    return this;
}
InterpolateInstance* InterpolateInstance::construct(ActionInterpolate* a, Slot* for_whom) {
    ActionInstance::construct(a, for_whom);
    table = original::kInterpolateInstanceTable;
    return this;
}
ActionInstance* ActionInstance::destroy(uint32_t with_memory) {
    table = original::kInstanceTable;
    zge::remove(&the_actions().running, &link);
    if (with_memory & 1) give_back();
    return this;
}
void ActionInstance::give_back() {
    if (flags & FromPool) zge::give_back(the_actions().instances.get(), this);
    else release(this);
}
int ActionInstance::start() {
    flags &= ~uint32_t(Dead | Started);
    if (!(waited >= action->start_delay.value)) return 1;
    menus::begin(this);
    if (menus::advance(this, 0)) return 1;
    if (flags & Started) menus::end(this);
    menus::remove(this);
    return 0;
}
void ActionInstance::begin() {
    flags |= Started;
    action->on_start.run_now(caller.get(), 1);
}
int ActionInstance::advance(float) {
    action->on_update.run_now(caller.get(), 1);
    return 0;
}
void ActionInstance::end() {
    action->on_end.run_now(caller.get(), 1);
    flags = (flags & ~uint32_t(Started)) | Dead;
    waited = 0;
}
void InterpolateInstance::begin() {
    ActionInstance::begin();
    ratio = done = 0;
    is_backwards = 0;
}
int InterpolateInstance::advance(float seconds) {
    auto& a = static_cast<ActionInterpolate&>(*action);
    const int32_t whole = a.interval_value.value;
    if (!whole) {
        ratio = a.ratio.value = 0;
        return 0;
    }
    int result = 1;
    if (a.interval_mode.value == ActionInterpolate::Milliseconds) {
        static const float kThousand = 1000;
        const x87 step = uint32_t(int32_t(float(x87(seconds) * kThousand)));
        done = float(is_backwards ? done - step : done + step);
    } else if (a.interval_mode.value == ActionInterpolate::Steps || a.interval_mode.value == ActionInterpolate::StepsToo) done += is_backwards ? -1.0f : 1.0f;
    const auto end = float(whole);
    switch (a.loop_mode.value) {
        case ActionInterpolate::Once:
            if (done > end) done = end, result = 0;
            break;
        case ActionInterpolate::Repeated:
            if (done > end) done -= end;
            break;
        case ActionInterpolate::BackAndForth:
            if (done > end) is_backwards = 1, done = end - (done - end);
            if (0 > done) done = 0 - done, is_backwards = 0;
            break;
        default: break;
    }
    ratio = a.ratio.value = done / end;
    a.on_update.run_now(caller.get(), 1);
    return result;
}

// ---- system --------------------------------------------------------------------------------------------------------------------
ActionSystem* ActionSystem::construct() {
    constexpr uint32_t kInstanceBytes = 0x38, kPerChunk = 10;
    Slot::construct(name::ActionSystem, AsProperty);
    table = original::kActionSystemTable;
    running = {};
    instances = {guest::to_guest(zge::create_pool(kInstanceBytes, kPerChunk, 0, 0, 0))};
    waiting = 0;
    register_class(&original::slot_classes(), "Script", original::kCreateActionScript, 1);
    register_class(&original::slot_classes(), "Interpolate", original::kCreateInterpolate, 1);
    return this;
}
void ActionSystem::destruct() {
    table = original::kActionSystemTable;
    while (ActionInstance* const i = instance_of(running.first.get())) menus::remove(i);
    zge::destroy(instances.get());
    Slot::destruct();
}
ActionSystem* ActionSystem::destroy(uint32_t with_memory) {
    destruct();
    if (with_memory & 1) release(this);
    return this;
}
void ActionSystem::update(float seconds) {
    constexpr float kLeast = 0.03f;
    waiting += seconds;
    if (!(waiting > kLeast)) return;
    for (ActionInstance* i = instance_of(running.first.get()); i;) {
        ActionInstance* const next = instance_of(i->link.next.get());
        // Only the last of the frames that were waited for counts.
        if (i->flags & ActionInstance::Dead) menus::remove(i);
        else if (!(i->flags & ActionInstance::Started)) {
            i->waited += seconds;
            if (i->waited >= i->action->start_delay.value) menus::begin(i);
        } else if (!menus::advance(i, seconds)) menus::end(i);
        i = next;
    }
    waiting = 0;
}
int play(Action* a, Slot* caller) {
    constexpr float kNoDelay = 1e-6f;
    if (!caller) caller = a->parent.get();
    if (a->table == original::kActionScriptTable && std::fabs(a->start_delay.value) < kNoDelay) {
        a->on_update.run_now(caller);
        return 1;
    }
    for (ActionInstance* i = instance_of(the_actions().running.first.get()); i; i = instance_of(i->link.next.get()))
        if (i->action.get() == a && i->caller.get() == caller) {
            if (i->flags & ActionInstance::Dead) i->start();
            return 1;
        }
    port::virtual_call<ActionInstance*>(a, 15, caller)->start();
    return 1;
}
int stop(Action* a, Slot* caller) {
    for_each_instance([&](ActionInstance* i) { if (i->action.get() == a && (!caller || i->caller.get() == caller)) end(i); });
    return 1;
}
} // namespace xmn::menus
