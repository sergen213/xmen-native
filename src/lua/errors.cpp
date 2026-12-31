// ldo.c and ldebug.c, the part that raises and catches.
#include "zge/program_exit.h"
#include "lua/errors.h"
#include "core/log.h"
#include "lua/lua.h"
#include "lua/original.h"
#include <cstdlib>

namespace xmn::lua {
namespace {
struct Barrier {                                           // one guarded_call of the calling thread
    uint64_t level;                                        // of the host when the call was made
    uint32_t handlers;                                     // head of the chain of exception handlers then
    int32_t status;
    Barrier* outer;
};
thread_local Barrier* t_barrier;

uint32_t& handler_chain() { return guest::ref<uint32_t>(guest::current_teb()); } // fs:0
} // namespace

uint32_t guarded_call(addr function, std::initializer_list<uint32_t> args) {
    Barrier barrier{0, handler_chain(), kOk, t_barrier};
    t_barrier = &barrier;
    const uint32_t result = guest::call_landing(function, args, barrier.level);
    t_barrier = barrier.outer;
    if (barrier.status != kOk) throw Failure{barrier.status};
    return result;
}

void hand_over(int32_t status) {
    Barrier* barrier = t_barrier;
    if (!barrier) {                                        // every protected call enters its function through guarded_call
        log::error(log::Cat::Compat, "Lua error {} with no call to return to", status);
        std::abort();
    }
    barrier->status = status;
    if (handler_chain() != barrier->handlers) {            // as longjmp does: destructors of the program's frames run
        static const addr unwind = guest::find_export("kernel32", "RtlUnwind");
        guest::call(unwind, {barrier->handlers, 0, 0, 0});
    }
    guest::end_host_level(barrier->level);
}

int32_t run_protected(State* l, addr function, void* data) {
    const addr outer = l->error_jump;
    l->error_jump = 1;                                     // somebody catches
    int32_t status = kOk;
    try {
        guarded_call(function, {guest::to_guest(l), guest::to_guest(data)});
    } catch (const Failure& failure) {
        status = failure.status;
    }
    l->error_jump = outer;
    return status;
}

void throw_status(State* l, int32_t status) {
    if (l->error_jump) {
        if (l->top.value > l->base.value && l->top.get()[-1].type == kString) log::debug(log::Cat::Compat, "Lua error {}: {}", status, l->top.get()[-1].string()->text());
        else log::debug(log::Cat::Compat, "Lua error {}", status);
        throw Failure{status};
    }
    guest::call(l->global->panic, {guest::to_guest(l)});   // nobody catches: the program ends
    zge::exit_program(1);
    std::abort();
}

void run_error(State* l, addr text) { run_error_list(l, guest::ptr<const char>(text), nullptr); }

void error_message(State* l) {
    if (l->error_function != 0) {
        Value* handler = guest::ptr<Value>(l->stack.value + uint32_t(l->error_function));
        if (handler->type != kFunction) throw_status(l, kHandlerError);
        Value* top = l->top.get();
        top[0] = top[-1];                                  // the message is the argument
        top[-1] = *handler;
        check_stack(l, 1);
        l->top.value += sizeof(Value);
        call(l, l->top.get() - 2, 1);
    }
    throw_status(l, kRunError);
}
}
