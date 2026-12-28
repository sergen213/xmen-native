// lstate.c, and the stacks of ldo.c. The order of the allocations is behaviour: objects are hashed by their addresses.
#include "lua/lua.h"
#include "lua/original.h"

namespace xmn::lua {
void move_stack_pointers(State* l, addr old_stack) {
    const auto moved = [&](Ptr<Value> p) { return Ptr<Value>{p.value - old_stack + l->stack.value}; };
    l->top = moved(l->top);
    for (Object* o = l->open_upvalues.get(); o; o = o->next.get()) {
        UpValue* up = reinterpret_cast<UpValue*>(o);
        up->value = moved(up->value);
    }
    for (addr at = l->base_ci.value; at <= l->ci.value; at += sizeof(CallInfo)) {
        CallInfo& ci = guest::ref<CallInfo>(at);
        ci.top = moved(ci.top);
        ci.base = moved(ci.base);
    }
    l->base = l->ci->base;
}

void resize_stack(State* l, int32_t size) {
    const addr old = l->stack.value;
    l->stack = ptr_to(static_cast<Value*>(reallocate(l, l->stack.get(), uint32_t(l->stack_size) * 8, uint32_t(size) * 8)));
    l->stack_size = size;
    l->stack_last = {l->stack.value + uint32_t(size - 1 - kExtraStack) * 8};
    move_stack_pointers(l, old);
}

void resize_call_list(State* l, int32_t size) {
    const addr old = l->base_ci.value;
    l->base_ci = ptr_to(static_cast<CallInfo*>(reallocate(l, l->base_ci.get(), uint32_t(l->size_ci) * uint32_t(sizeof(CallInfo)), uint32_t(size) * uint32_t(sizeof(CallInfo)))));
    l->size_ci = uint16_t(size);
    l->ci = {l->ci.value - old + l->base_ci.value};
    l->end_ci = {l->base_ci.value + uint32_t(l->size_ci) * uint32_t(sizeof(CallInfo))};
}

void grow_stack(State* l, int32_t needed) {
    if (needed <= l->stack_size) resize_stack(l, 2 * l->stack_size);
    else resize_stack(l, l->stack_size + needed + kExtraStack);
}

void check_stack(State* l, int32_t needed) {
    if (int32_t(l->stack_last.value - l->top.value) <= needed * int32_t(sizeof(Value))) grow_stack(l, needed);
}

void create_stack(State* thread, State* allocator) {
    constexpr int32_t kPlaces = kFirstStack + kExtraStack;
    thread->stack = ptr_to(new_array<Value>(allocator, kPlaces));
    thread->top = thread->stack;
    thread->stack_size = kPlaces;
    thread->stack_last = {thread->stack.value + (kPlaces - 1 - kExtraStack) * 8};
    thread->base_ci = ptr_to(new_array<CallInfo>(allocator, kFirstCalls));
    thread->ci = thread->base_ci;
    thread->ci->state = kIsC;                              // the outermost "function" is the program
    thread->top->set_nil();
    thread->top.value += sizeof(Value);
    thread->ci->base = thread->top;
    thread->base = thread->ci->base;
    thread->ci->top = {thread->top.value + kMinStack * uint32_t(sizeof(Value))};
    thread->size_ci = kFirstCalls;
    thread->end_ci = {thread->base_ci.value + kFirstCalls * uint32_t(sizeof(CallInfo))};
}

void open_parts(State* l, void*) {
    Global* g = static_cast<Global*>(reallocate(nullptr, nullptr, 0, sizeof(Global)));
    if (!g) return original::throw_status(l, 4);           // LUA_ERRMEM; does not come back
    l->global = ptr_to(g);
    g->main_thread = ptr_to(l);
    g->threshold = 0;                                      // marks a state that is not finished
    g->strings.size = 0;
    g->strings.count = 0;
    g->strings.buckets = {};
    g->default_metatable.set_nil();
    g->registry.set_nil();
    g->buffer.text = 0;
    g->buffer.size = 0;
    g->panic = original::kPanic;
    g->objects = {};
    g->userdata = {};
    g->to_finalize = {};
    g->empty_node.key.set_nil();
    g->empty_node.value.set_nil();
    g->empty_node.next = {};
    g->bytes = uint32_t(sizeof(State) + sizeof(Global));
    create_stack(l, l);
    // The type is written before the table is made: the collector may see the place.
    const auto set_new_table = [l](Value& to, int32_t array, int32_t log_size) {
        to.type = kTable;
        to.object = guest::to_guest(new_table(l, array, log_size));
    };
    // The default metatable is a table that is its own metatable.
    set_new_table(g->default_metatable, 0, 0);
    g->default_metatable.table()->metatable = {g->default_metatable.object};
    set_new_table(l->globals, 0, 4);
    set_new_table(g->registry, 4, 4);
    resize_string_table(l, 32);                            // MINSTRTABSIZE
    create_tag_method_names(l);
    original::create_reserved_words(l);
    new_string(l, "not enough memory")->marked |= kFixed;
    g->threshold = 4 * g->bytes;
}

State* new_state() {
    State* l = static_cast<State*>(reallocate(nullptr, nullptr, 0, sizeof(State)));
    if (!l) return nullptr;
    l->type = kThread;
    l->marked = 0;
    l->gray = {};
    l->next = {};
    l->stack = {};
    l->stack_size = 0;
    l->error_jump = 0;
    l->hook = 0;
    l->hook_init = 0;
    l->hook_mask = 0;
    l->base_hook_count = 0;
    l->allow_hook = 1;
    l->hook_count = 0;
    l->open_upvalues = {};
    l->size_ci = 0;
    l->c_calls = 0;
    l->ci = {};
    l->base_ci = {};
    l->error_function = 0;
    l->globals.set_nil();
    l->global = {};
    static constexpr addr kOpenParts = 0x7201a0;
    if (original::run_protected(l, kOpenParts, nullptr) != 0) {
        free_parts(l);
        return nullptr;
    }
    return l;
}

void free_parts(State* l) {
    close_upvalues(l, l->stack.get());
    if (l->global) {
        sweep(l, 1);
        free_string_table(l);
        Buffer& buffer = l->global->buffer;
        buffer.text = guest::to_guest(reallocate(l, guest::ptr(buffer.text), buffer.size, 0));
        l->global->buffer.size = 0;
    }
    free_block(l, l->base_ci.get(), uint32_t(l->size_ci) * uint32_t(sizeof(CallInfo)));
    free_block(l, l->stack.get(), uint32_t(l->stack_size) * 8);
    if (l->global) reallocate(nullptr, l->global.get(), sizeof(Global), 0);
    reallocate(nullptr, l, sizeof(State), 0);
}

void free_thread(State* l, State* thread) {
    close_upvalues(thread, thread->stack.get());
    free_block(l, thread->base_ci.get(), uint32_t(thread->size_ci) * uint32_t(sizeof(CallInfo)));
    free_block(l, thread->stack.get(), uint32_t(thread->stack_size) * 8);
    free_block(l, thread, sizeof(State));
}

void call_finalizers_protected(State* l, void*) { call_finalizers(l); }

void close_state(State* l) {
    l = l->global->main_thread.get();                      // only the main thread can be closed
    close_upvalues(l, l->stack.get());
    separate_userdata(l);                                  // those with __gc
    l->error_function = 0;
    static constexpr addr kCallFinalizers = 0x720420;
    do {                                                   // until no __gc raises an error
        l->ci = l->base_ci;
        l->top = l->ci->base;
        l->base = l->top;
        l->c_calls = 0;
    } while (original::run_protected(l, kCallFinalizers, nullptr) != 0);
    free_parts(l);
}
}
