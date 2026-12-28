// ldo.c: calls of functions, protected calls, the loading of a chunk.
#include "lua/errors.h"
#include "lua/loader.h"
#include "lua/lua.h"
#include "lua/original.h"

namespace xmn::lua {
namespace {
constexpr uint32_t kValue = sizeof(Value);
constexpr int32_t kMaxCalls = 4096;                        // LUAI_MAXCALLS
constexpr int32_t kMaxCCalls = 200;                        // LUAI_MAXCCALLS
constexpr uint8_t kHookCall = 1 << 0, kHookReturn = 1 << 1;

void push_nil_up_to(State* l, addr end) {
    while (l->top.value < end) {
        l->top->set_nil();
        l->top.value += kValue;
    }
}

LClosure* closure_at(addr place) { return guest::ptr<LClosure>(guest::ref<Value>(place).object); }

// A value that is no function is called through its __call.
addr call_through_metamethod(State* l, Value* function) {
    const Value* method = tag_method_of(l, function, kCall);
    const addr place = guest::to_guest(function) - l->stack.value;
    if (method->type != kFunction) guarded_call(original::kTypeError, {guest::to_guest(l), guest::to_guest(function), original::kCallText});
    for (addr at = l->top.value; at > guest::to_guest(function); at -= kValue) guest::ref<Value>(at) = guest::ref<Value>(at - kValue);
    check_stack(l, 1);
    l->top.value += kValue;
    const addr moved = l->stack.value + place;             // the stack may lie elsewhere now
    guest::ref<Value>(moved) = *method;
    return moved;
}

void call_hook(State* l, int32_t event) { guarded_call(original::kCallHook, {guest::to_guest(l), uint32_t(event), 0xffffffffu}); }

} // namespace

// The arguments beyond the fixed ones, from the place `base` of the first, go into the table `arg`, with their number as "n".
void adjust_varargs(State* l, addr base, int32_t fixed) {
    int32_t actual = int32_t(l->top.value - base) / int32_t(kValue);
    if (actual < fixed) {
        check_stack(l, fixed - actual);
        for (; actual < fixed; ++actual) {
            l->top->set_nil();
            l->top.value += kValue;
        }
    }
    actual -= fixed;
    Table* extra = new_table(l, actual, 1);
    for (int32_t i = 0; i < actual; ++i) *number_slot(l, extra, i + 1) = l->top.get()[i - actual];
    Value n;
    n.set_object(kString, new_string(l, "n", 1));
    table_slot(l, extra, &n)->set_number(Number(actual));
    l->top.value -= uint32_t(actual) * kValue;
    l->top->set_object(kTable, extra);
    check_stack(l, 1);
    l->top.value += kValue;
}

// Restores the room that a stack overflow used beyond the limit.
void restore_stack_limit(State* l) {
    l->stack_last = {l->stack.value + uint32_t(l->stack_size - 1) * kValue};
    if (l->size_ci > kMaxCalls) {                          // there was one
        const int32_t in_use = int32_t(l->ci.value - l->base_ci.value) / int32_t(sizeof(CallInfo));
        if (in_use + 1 < kMaxCalls) resize_call_list(l, kMaxCalls);
    }
}

void set_error_object(int32_t status, Value* old_top, State* l) { // seterrorobj
    switch (status) {
    case kMemoryError: old_top->set_object(kString, new_string(l, "not enough memory", 17)); break;
    case kHandlerError: old_top->set_object(kString, new_string(l, "error in error handling", 23)); break;
    case kRunError:
    case kSyntaxError: *old_top = l->top.get()[-1]; break; // the message is on top
    default: break;
    }
    l->top = {guest::to_guest(old_top) + kValue};
}

Value* precall(State* l, Value* function) {
    addr place = guest::to_guest(function) - l->stack.value;
    if (function->type != kFunction) place = call_through_metamethod(l, function) - l->stack.value;
    if (l->ci.value + sizeof(CallInfo) == l->end_ci.value) { // luaD_growCI
        if (l->size_ci > kMaxCalls) throw_status(l, kHandlerError);
        resize_call_list(l, 2 * l->size_ci);
        if (l->size_ci > kMaxCalls) run_error(l, original::kStackOverflow);
    }
    LClosure* closure = closure_at(l->stack.value + place);
    if (!closure->is_c) {
        const Proto* p = closure->proto.get();
        if (p->is_vararg) adjust_varargs(l, l->stack.value + place + kValue, p->parameter_count);
        check_stack(l, p->max_stack);
        l->ci.value += sizeof(CallInfo);
        CallInfo& ci = *l->ci;
        ci.base = {l->stack.value + place + kValue};
        l->base = ci.base;
        ci.top = {l->base.value + p->max_stack * kValue};
        ci.saved_pc = {p->code.value};
        ci.tail_calls = 0;
        ci.state = kSavedPc;
        push_nil_up_to(l, ci.top.value);
        l->top = ci.top;
        return nullptr;
    }
    check_stack(l, kMinStack);
    l->ci.value += sizeof(CallInfo);
    CallInfo& ci = *l->ci;
    ci.base = {l->stack.value + place + kValue};
    l->base = ci.base;
    ci.top = {l->top.value + kMinStack * kValue};
    ci.state = kIsC;
    if (l->hook_mask & kHookCall) call_hook(l, 0);
    const addr f = guest::ref<CClosure>(guest::ref<Value>(l->base.value - kValue).object).function;
    const int32_t results = int32_t(guarded_call(f, {guest::to_guest(l)}));
    return l->top.get() - results;
}

void postcall(State* l, int32_t wanted, Value* first) {
    if (l->hook_mask & kHookReturn) {                      // callrethooks
        const addr place = guest::to_guest(first) - l->stack.value;
        call_hook(l, 1);
        if (!(l->ci->state & kIsC))
            while (l->ci->tail_calls--) call_hook(l, 4);
        first = guest::ptr<Value>(l->stack.value + place);
    }
    addr result = l->base.value - kValue;                  // where the first result goes
    l->ci.value -= sizeof(CallInfo);
    l->base = l->ci->base;
    addr from = guest::to_guest(first);
    if (wanted != 0) {
        do {
            if (l->top.value <= from) break;
            guest::ref<Value>(result) = guest::ref<Value>(from);
            result += kValue;
            from += kValue;
        } while (--wanted != 0);
        for (; wanted > 0; --wanted, result += kValue) guest::ref<Value>(result).set_nil();
    }
    l->top = {result};
}

void call(State* l, Value* function, int32_t wanted) {
    if (++l->c_calls >= kMaxCCalls) {
        if (l->c_calls == kMaxCCalls) run_error(l, original::kCStackOverflow);
        else if (l->c_calls >= kMaxCCalls + (kMaxCCalls >> 3)) throw_status(l, kHandlerError); // while handling one
    }
    Value* first = precall(l, function);
    if (!first) first = execute(l);                        // a function of the language
    postcall(l, wanted, first);
    --l->c_calls;
    if (l->global->bytes >= l->global->threshold) collect_garbage(l);
}

int32_t protected_call(State* l, addr function, void* data, int32_t old_top, int32_t handler) {
    const uint16_t c_calls = l->c_calls;
    const int32_t ci = int32_t(l->ci.value - l->base_ci.value);
    const uint8_t allow_hook = l->allow_hook;
    const int32_t outer_handler = l->error_function;
    l->error_function = handler;
    const int32_t status = run_protected(l, function, data);
    if (status != kOk) {
        Value* top = guest::ptr<Value>(l->stack.value + uint32_t(old_top));
        close_upvalues(l, top);
        set_error_object(status, guest::ptr<Value>(l->stack.value + uint32_t(old_top)), l);
        l->c_calls = c_calls;
        l->ci = {l->base_ci.value + uint32_t(ci)};
        l->base = l->ci->base;
        l->allow_hook = allow_hook;
        restore_stack_limit(l);
    }
    l->error_function = outer_handler;
    return status;
}

void parse_chunk(State* l, void* data) {                   // f_parser
    const Parse& parse = *static_cast<Parse*>(data);
    if (l->global->bytes >= l->global->threshold) collect_garbage(l);
    Proto* proto = parse.binary ? undump(l, guest::ptr<Input>(parse.input), const_cast<Buffer*>(&parse.buffer))
                                : guest::ptr<Proto>(guarded_call(original::kParser, {guest::to_guest(l), parse.input, guest::to_guest(&parse.buffer)}));
    LClosure* closure = new_lua_closure(l, 0, &l->globals);
    closure->proto = ptr_to(proto);
    l->top->set_object(kFunction, closure);
    check_stack(l, 1);
    l->top.value += kValue;
}

int32_t protected_parser(State* l, addr input, int32_t binary) {
    const addr old_top = l->top.value - l->stack.value;
    Parse& parse = *static_cast<Parse*>(guest::ptr(port::push_stack(sizeof(Parse))));
    parse.input = input;
    parse.buffer = {};
    parse.binary = binary;
    static constexpr addr kParseChunk = 0x723570;
    const int32_t status = run_protected(l, kParseChunk, &parse);
    parse.buffer.text = guest::to_guest(reallocate(l, guest::ptr(parse.buffer.text), parse.buffer.size, 0));
    parse.buffer.size = 0;
    port::pop_stack(sizeof(Parse));
    if (status != kOk) set_error_object(status, guest::ptr<Value>(l->stack.value + old_top), l);
    return status;
}
}
