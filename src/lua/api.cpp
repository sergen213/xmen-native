// lapi.c.
#include "lua/api.h"
#include "lua/errors.h"
#include "lua/lua.h"
#include "lua/original.h"
#include <cstring>

namespace xmn::lua::api {
namespace {
constexpr uint32_t kValue = sizeof(Value);
}

// A place that is no stack index: the registry, the globals, or an upvalue of the running C function (negindex).
Value* pseudo(State* l, int32_t index) {
    if (index > kRegistry) return l->top.get() + index;
    if (index == kRegistry) return &l->global->registry;
    if (index == kGlobals) return &l->globals;
    CClosure* f = guest::ptr<CClosure>(l->base.get()[-1].object);
    const int32_t n = kGlobals - index;
    return n <= f->upvalue_count ? f->upvalues() + (n - 1) : nullptr;
}
namespace {
Value* at(State* l, int32_t index) { return index > 0 ? l->base.get() + (index - 1) : pseudo(l, index); }
// nullptr where there is no value (luaA_indexAcceptable).
Value* acceptable(State* l, int32_t index) {
    if (index <= 0) return pseudo(l, index);
    Value* v = l->base.get() + (index - 1);
    return guest::to_guest(v) < l->top.value ? v : nullptr;
}
void grow(State* l) { l->top.value += kValue; }
void push(State* l, const Value& v) {
    *l->top = v;
    grow(l);
}
void collect_if_due(State* l) {                            // luaC_checkGC
    if (l->global->bytes >= l->global->threshold) collect_garbage(l);
}
} // namespace

int32_t get_top(State* l) { return int32_t(l->top.value - l->base.value) >> 3; }

void set_top(State* l, int32_t index) {
    if (index < 0) {
        l->top.value += uint32_t(index + 1) * kValue;
        return;
    }
    const addr wanted = l->base.value + uint32_t(index) * kValue;
    while (l->top.value < wanted) push_nil(l);
    l->top = {wanted};
}

void insert(State* l, int32_t index) {
    const Value* place = at(l, index);
    for (Value* v = l->top.get(); v > place; --v) *v = v[-1];
    *const_cast<Value*>(place) = *l->top;
}

void push_value(State* l, int32_t index) { push(l, *at(l, index)); }

int32_t type_of(State* l, int32_t index) {
    const Value* v = acceptable(l, index);
    return v ? v->type : kNone;
}

int32_t is_number(State* l, int32_t index) {
    const Value* v = acceptable(l, index);
    Value converted;
    return v && lua::to_number(v, &converted) != nullptr;
}

int32_t is_string(State* l, int32_t index) {
    const Value* v = acceptable(l, index);
    return v && (v->type == kString || v->type == kNumber);
}

Number to_number(State* l, int32_t index) {
    const Value* v = acceptable(l, index);
    Value converted;
    if (v) v = lua::to_number(v, &converted);
    return v ? v->number : 0.0f;
}

int32_t to_boolean(State* l, int32_t index) {
    const Value* v = acceptable(l, index);
    return v && v->type != kNil && !(v->type == kBoolean && v->boolean == 0);
}

const char* to_string(State* l, int32_t index) {           // a number is turned into text in place
    Value* v = acceptable(l, index);
    if (!v) return nullptr;
    if (v->type == kString) return v->string()->text();
    const char* text = to_text(l, v) ? v->string()->text() : nullptr;
    collect_if_due(l);
    return text;
}

uint32_t string_length(State* l, int32_t index) {
    Value* v = acceptable(l, index);
    if (!v) return 0;
    if (v->type != kString && !to_text(l, v)) return 0;
    return v->string()->length;
}

void* to_userdata(State* l, int32_t index) {
    const Value* v = acceptable(l, index);
    if (!v) return nullptr;
    if (v->type == kLightUserdata) return guest::ptr(v->pointer);
    if (v->type == kUserdata) return v->userdata() + 1;
    return nullptr;
}

void push_nil(State* l) {
    l->top->set_nil();
    grow(l);
}

void push_number(State* l, Number n) {
    l->top->set_number(n);
    grow(l);
}

void push_lstring(State* l, const char* text, uint32_t length) {
    collect_if_due(l);
    Value* top = l->top.get();
    top->type = kString;
    top->object = guest::to_guest(new_string(l, text, length));
    grow(l);
}

void push_string(State* l, const char* text) {
    if (!text) return push_nil(l);
    push_lstring(l, text, uint32_t(std::strlen(text)));
}

const char* push_formatted_list(State* l, const char* format, const uint32_t* arguments) {
    collect_if_due(l);
    return lua::push_formatted_list(l, format, arguments);
}

void push_closure(State* l, addr function, int32_t upvalues) {
    collect_if_due(l);
    CClosure* f = new_c_closure(l, upvalues);
    f->function = function;
    l->top.value -= uint32_t(upvalues) * kValue;
    while (upvalues--) f->upvalues()[upvalues] = l->top.get()[upvalues];
    l->top->set_object(kFunction, f);
    grow(l);
}

void push_boolean(State* l, int32_t value) {
    l->top->type = kBoolean;
    l->top->boolean = value != 0;
    grow(l);
}

void push_light_userdata(State* l, addr pointer) {
    l->top->type = kLightUserdata;
    l->top->pointer = pointer;
    grow(l);
}

void get_table(State* l, int32_t index) {                  // the key on top becomes the value
    Value* t = at(l, index);
    const Value* v = get_index(l, t, l->top.get() - 1, 0);
    l->top.get()[-1] = *v;
}

void raw_get(State* l, int32_t index) {
    const Value* t = at(l, index);
    const Value* v = find_in_table(t->table(), l->top.get() - 1);
    l->top.get()[-1] = *v;
}

void raw_get_at(State* l, int32_t index, int32_t key) {
    const Value* t = at(l, index);
    push(l, *find_number(t->table(), key));
}

void new_table(State* l) {
    collect_if_due(l);
    Value* top = l->top.get();
    top->type = kTable;
    top->object = guest::to_guest(lua::new_table(l, 0, 0));
    grow(l);
}

void get_environment(State* l, int32_t index) {            // lua_getfenv: the globals of a function of the language
    const Value* v = at(l, index);
    if (v->type == kFunction && !guest::ptr<Closure>(v->object)->is_c) push(l, guest::ptr<LClosure>(v->object)->globals);
    else push(l, l->globals);
}

void set_table(State* l, int32_t index) {
    Value* t = at(l, index);
    set_index(l, t, l->top.get() - 2, l->top.get() - 1);
    l->top.value -= 2 * kValue;
}

void raw_set(State* l, int32_t index) {
    const Value* t = at(l, index);
    const addr top = l->top.value;
    Value* slot = table_slot(l, t->table(), guest::ptr<Value>(top - 2 * kValue));
    *slot = guest::ref<Value>(top - kValue);
    l->top.value -= 2 * kValue;
}

void raw_set_at(State* l, int32_t index, int32_t key) {
    const Value* t = at(l, index);
    const addr top = l->top.value;
    Value* slot = number_slot(l, t->table(), key);
    *slot = guest::ref<Value>(top - kValue);
    l->top.value -= kValue;
}

int32_t set_metatable(State* l, int32_t index) {
    Value* object = at(l, index);
    const Value* metatable = l->top.get() - 1;
    if (metatable->type == kNil) metatable = &l->global->default_metatable;
    int32_t done = 1;
    if (object->type == kTable) object->table()->metatable = {metatable->object};
    else if (object->type == kUserdata) object->userdata()->metatable = {metatable->object};
    else done = 0;
    l->top.value -= kValue;
    return done;
}

namespace {
struct ProtectedCall {                                     // CallS, on the program's stack
    Ptr<Value> function;
    int32_t results;
};
} // namespace

void call(State* l, int32_t arguments, int32_t results) {
    lua::call(l, l->top.get() - (arguments + 1), results);
}

int32_t less_than(State* l, int32_t a, int32_t b) {
    const Value* x = acceptable(l, a);
    const Value* y = acceptable(l, b);
    return x && y ? lua::less_than(l, x, y) : 0;
}

int32_t next(State* l, int32_t index) {
    const int32_t more = next_entry(l, at(l, index)->table(), l->top.get() - 1);
    if (more) grow(l);
    else l->top.value -= kValue;                           // no key is left behind
    return more;
}

void replace(State* l, int32_t index) {
    *at(l, index) = l->top.get()[-1];
    l->top.value -= kValue;
}

int32_t reserve_stack(State* l, int32_t needed) {
    constexpr int32_t kMostForC = 2048;                    // LUAI_MAXCSTACK
    if (get_top(l) + needed > kMostForC) return 0;
    if (needed > 0) {
        lua::check_stack(l, needed);
        const addr end = l->top.value + uint32_t(needed) * kValue;
        if (l->ci->top.value < end) l->ci->top = {end};
    }
    return 1;
}

void call_protected(State* l, void* data) {
    const ProtectedCall& c = *static_cast<ProtectedCall*>(data);
    call(l, c.function.get(), c.results);
}

int32_t protected_call(State* l, int32_t arguments, int32_t results, int32_t handler) {
    const int32_t handler_place = handler == 0 ? 0 : int32_t(guest::to_guest(at(l, handler)) - l->stack.value);
    ProtectedCall& c = *static_cast<ProtectedCall*>(guest::ptr(port::push_stack(16)));
    c.function = {l->top.value - uint32_t(arguments + 1) * kValue};
    c.results = results;
    static constexpr addr kCallProtected = 0x71f390;
    const int32_t status = lua::protected_call(l, kCallProtected, &c, int32_t(c.function.value - l->stack.value), handler_place);
    port::pop_stack(16);
    return status;
}

int32_t load(State* l, addr reader, addr data, addr name) {
    if (!name) name = original::kQuestionMark;
    const addr input = port::push_stack(32);
    Input* z = guest::ptr<Input>(input);
    init_input(z, reader, data, name);
    const int32_t first = look_ahead(z);
    const int32_t status = protected_parser(l, input, first == 0x1b); // \x1b begins binary code
    port::pop_stack(32);
    return status;
}

void set_collect_threshold(State* l, uint32_t kilobytes) {
    l->global->threshold = kilobytes < 0x400000 ? kilobytes << 10 : 0xffffffffu;
    collect_if_due(l);
}

void error(State* l) { error_message(l); }

void concat_top(State* l, int32_t count) {
    collect_if_due(l);
    if (count >= 2) {
        concat(l, count, int32_t((l->top.value - l->base.value) >> 3) - 1);
        l->top.value -= uint32_t(count - 1) * kValue;
    } else if (count == 0) {
        Value* top = l->top.get();
        top->type = kString;
        top->object = guest::to_guest(new_string(l, "", 0));
        grow(l);
    }
}

void* new_userdata_block(State* l, uint32_t size) {
    collect_if_due(l);
    Userdata* u = lua::new_userdata(l, size);
    l->top->set_object(kUserdata, u);
    grow(l);
    return u + 1;
}
}
