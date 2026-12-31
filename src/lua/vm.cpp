// lvm.c: the virtual machine. Numbers are computed in float with SSE, as in the program.
#include "lua/errors.h"
#include "lua/lua.h"
#include "lua/original.h"
#include "core/c_library.h"
#include <cstring>

namespace xmn::lua {
namespace {
constexpr uint32_t kValue = sizeof(Value);
constexpr int32_t kMaxTagLoop = 100;
constexpr uint32_t kMaxStack = 250;                        // operands from here on name constants (MAXSTACK)
constexpr uint32_t kFieldsPerFlush = 32;
constexpr uint8_t kHookCall = 1 << 0, kHookLines = 1 << 2, kHookCount = 1 << 3;

bool is_false(const Value& v) { return v.type == kNil || (v.type == kBoolean && v.boolean == 0); }
void set_boolean(Value& to, bool v) {
    to.type = kBoolean;
    to.boolean = v;
}
Value& value_at(addr place) { return guest::ref<Value>(place); }
void collect_if_due(State* l) {                            // luaC_checkGC
    if (l->global->bytes >= l->global->threshold) collect_garbage(l);
}
void type_error(State* l, const Value* v) { guarded_call(original::kTypeError, {guest::to_guest(l), guest::to_guest(v), original::kIndexText}); }

// callTMres: the result is left above the top.
void call_for_result(State* l, const Value* f, const Value* a, const Value* b) {
    Value* top = l->top.get();
    top[0] = *f;
    top[1] = *a;
    top[2] = *b;
    check_stack(l, 3);
    l->top.value += 3 * kValue;
    call(l, l->top.get() - 3, 1);
    l->top.value -= kValue;
}
void call_without_result(State* l, const Value* f, const Value* a, const Value* b, const Value* c) {
    Value* top = l->top.get();
    top[0] = *f;
    top[1] = *a;
    top[2] = *b;
    top[3] = *c;
    check_stack(l, 4);
    l->top.value += 4 * kValue;
    call(l, l->top.get() - 4, 0);
}

// The metamethod `event` of either operand; the result goes to `result`.
bool call_binary_method(State* l, const Value* a, const Value* b, Value* result, TagMethod event) {
    const addr place = guest::to_guest(result) - l->stack.value;
    const Value* method = tag_method_of(l, a, event);
    if (method->is_nil()) method = tag_method_of(l, b, event);
    if (method->type != kFunction) return false;
    call_for_result(l, method, a, b);
    value_at(l->stack.value + place) = l->top.get()[0];
    return true;
}
const Value* comparison_method(State* l, Table* a, Table* b, TagMethod event) { // get_compTM
    const Value* first = fast_tag_method(l->global.get(), a, event);
    if (!first) return nullptr;
    if (a == b) return first;
    const Value* second = fast_tag_method(l->global.get(), b, event);
    return second && raw_equal(first, second) ? first : nullptr;
}
int32_t call_order_method(State* l, const Value* a, const Value* b, TagMethod event) { // -1 without one
    const Value* first = tag_method_of(l, a, event);
    if (first->is_nil()) return -1;
    if (!raw_equal(first, tag_method_of(l, b, event))) return -1;
    call_for_result(l, first, a, b);
    return !is_false(l->top.get()[0]);
}
int32_t order_error(State* l, const Value* a, const Value* b) {
    guarded_call(original::kOrderError, {guest::to_guest(l), guest::to_guest(a), guest::to_guest(b)});
    return 0;
}

int32_t compare_strings(const String* a, const String* b) { // luaV_strcmp: as the C library collates, past zeros
    const char* left = a->text();
    const char* right = b->text();
    size_t left_length = a->length, right_length = b->length;
    for (;;) {
        if (const int32_t order = std::strcmp(left, right); order != 0) return order;
        size_t length = std::strlen(left);
        if (length == right_length) return length == left_length ? 0 : 1;
        if (length == left_length) return -1;
        ++length;
        left += length;
        left_length -= length;
        right += length;
        right_length -= length;
    }
}

const Value* index_other(State* l, const Value* t, Value* key, int32_t loop) { // luaV_getnotable
    const Value* method = tag_method_of(l, t, kIndex);
    if (method->is_nil()) type_error(l, t);
    if (method->type == kFunction) {
        call_for_result(l, method, t, key);
        return l->top.get();
    }
    return get_index(l, method, key, loop);
}

// Arithmetic of operands that are not both numbers (Arith).
void arithmetic(State* l, Value* result, const Value* b, const Value* c, TagMethod event) {
    Value converted_b, converted_c;
    const Value* x = to_number(b, &converted_b);
    const Value* y = x ? to_number(c, &converted_c) : nullptr;
    if (!x || !y) {
        if (!call_binary_method(l, b, c, result, event))
            guarded_call(original::kArithmeticError, {guest::to_guest(l), guest::to_guest(b), guest::to_guest(c)});
        return;
    }
    switch (event) {
    case kAdd: result->set_number(x->number + y->number); break;
    case kSub: result->set_number(x->number - y->number); break;
    case kMul: result->set_number(x->number * y->number); break;
    case kDiv: result->set_number(x->number / y->number); break;
    case kPow: {                                           // the global __pow does it
        const Value* f = find_string(l->globals.table(), l->global->tag_method_names[kPow].get());
        const addr place = guest::to_guest(result) - l->stack.value;
        if (f->type != kFunction) run_error(l, original::kPowIsNoFunction);
        call_for_result(l, f, x, y);                       // converted operands go to the stack at once
        value_at(l->stack.value + place) = l->top.get()[0];
        break;
    }
    default: break;
    }
}

// The number at a `for` loop's limit or step, converted in place.
void loop_number(State* l, Value& v, addr message) {
    if (v.type == kNumber) return;
    Number n;
    if (v.type == kString && text_to_number(v.string()->text(), &n)) v.set_number(n);
    else run_error(l, message);
}
} // namespace

// __index of a table that does not have the key.
const Value* index_table(State* l, const Value* t, Value* key, int32_t loop) {
    const Value* method = fast_tag_method(l->global.get(), t->table()->metatable.get(), kIndex);
    if (!method) return original::nil_value();
    if (method->type == kFunction) {
        call_for_result(l, method, t, key);
        return l->top.get();
    }
    return get_index(l, method, key, loop);
}
const Value* get_index(State* l, const Value* t, Value* key, int32_t loop) { // luaV_gettable
    if (loop > kMaxTagLoop) run_error(l, original::kLoopInGet);
    if (t->type != kTable) return index_other(l, t, key, loop + 1);
    const Value* v = find_in_table(t->table(), key);
    return v->is_nil() ? index_table(l, t, key, loop + 1) : v;
}

void set_index(State* l, const Value* t, Value* key, const Value* v) { // luaV_settable
    int32_t loop = 0;
    do {
        const Value* method;
        if (t->type == kTable) {
            Table* h = t->table();
            Value* slot = table_slot(l, h, key);
            if (!slot->is_nil() || !(method = fast_tag_method(l->global.get(), h->metatable.get(), kNewIndex))) {
                *slot = *v;
                return;
            }
        } else {
            method = tag_method_of(l, t, kNewIndex);
            if (method->is_nil()) type_error(l, t);
        }
        if (method->type == kFunction) {
            call_without_result(l, method, t, key, v);
            return;
        }
        t = method;                                        // goes on with the value that __newindex names
    } while (++loop <= kMaxTagLoop);
    run_error(l, original::kLoopInSet);
}

int32_t less_than(State* l, const Value* a, const Value* b) {
    if (a->type != b->type) return order_error(l, a, b);
    if (a->type == kNumber) return a->number < b->number;
    if (a->type == kString) return compare_strings(a->string(), b->string()) < 0;
    if (const int32_t r = call_order_method(l, a, b, kLt); r != -1) return r;
    return order_error(l, a, b);
}

int32_t less_equal(const Value* a, const Value* b, State* l) {
    if (a->type != b->type) return order_error(l, a, b);
    if (a->type == kNumber) return a->number <= b->number;
    if (a->type == kString) return compare_strings(a->string(), b->string()) <= 0;
    if (const int32_t r = call_order_method(l, a, b, kLe); r != -1) return r;
    if (const int32_t r = call_order_method(l, b, a, kLt); r != -1) return !r;
    return order_error(l, a, b);
}

int32_t equal_values(State* l, const Value* a, const Value* b) { // luaV_equalval: the types are equal
    const Value* method;
    switch (a->type) {
    case kNil: return 1;
    case kNumber: return a->number == b->number;
    case kUserdata:
        if (a->object == b->object) return 1;
        method = comparison_method(l, a->userdata()->metatable.get(), b->userdata()->metatable.get(), kEq);
        break;
    case kTable:
        if (a->object == b->object) return 1;
        method = comparison_method(l, a->table()->metatable.get(), b->table()->metatable.get(), kEq);
        break;
    default: return a->object == b->object;
    }
    if (!method) return 0;
    call_for_result(l, method, a, b);
    return !is_false(l->top.get()[0]);
}

void concat(State* l, int32_t total, int32_t last) {
    do {
        Value* top = guest::ptr<Value>(l->base.value + uint32_t(last + 1) * kValue);
        int32_t n = 2;                                     // values joined in this pass
        if ((top[-2].type != kString && !to_text(l, &top[-2])) || (top[-1].type != kString && !to_text(l, &top[-1]))) {
            if (!call_binary_method(l, &top[-2], &top[-1], &top[-2], kConcat))
                guarded_call(original::kConcatError, {guest::to_guest(l), guest::to_guest(&top[-2]), guest::to_guest(&top[-1])});
        } else if (top[-1].string()->length > 0) {
            uint32_t length = top[-1].string()->length + top[-2].string()->length;
            while (n < total && (top[-n - 1].type == kString || to_text(l, &top[-n - 1]))) {
                length += top[-n - 1].string()->length;
                ++n;
            }
            if (length >= 0xfffffffeu) run_error(l, original::kStringTooLong);
            Buffer& buffer = l->global->buffer;            // luaZ_openspace
            if (length > buffer.size) {
                const uint32_t size = length < 32 ? 32 : length;
                buffer.text = guest::to_guest(reallocate(l, guest::ptr(buffer.text), buffer.size, size));
                buffer.size = size;
            }
            char* text = guest::ptr<char>(buffer.text);
            uint32_t at = 0;
            for (int32_t i = n; i > 0; --i) {
                const String* part = top[-i].string();
                std::memcpy(text + at, part->text(), part->length);
                at += part->length;
            }
            top[-n].type = kString;
            top[-n].object = guest::to_guest(new_string(l, text, at));
        }
        total -= n - 1;
        last -= n - 1;
    } while (total > 1);
}

Value* execute(State* l) {
    // ci->pc points at this place while the function runs: the debug functions of the program read it.
    const addr pc_place = port::push_stack(16);
    Ptr<uint32_t>& pc = guest::ref<Ptr<uint32_t>>(pc_place);
    const auto finish = [](Value* result) {
        port::pop_stack(16);
        return result;
    };
    for (;;) {                                             // entry of a called function
        l->ci->pc = pc_place;
        if (l->hook_mask & kHookCall) guarded_call(original::kCallHook, {guest::to_guest(l), 0, 0xffffffffu});
        for (bool entered = false; !entered;) {            // entry and every return into a function
            l->ci->state = kHasFrame;
            pc = l->ci->saved_pc;
            LClosure* cl = guest::ptr<LClosure>(value_at(l->base.value - kValue).object);
            Value* k = cl->proto->constants.get();
            for (;;) {
                const uint32_t i = *pc;
                pc.value += 4;
                if (l->hook_mask & (kHookLines | kHookCount)) {
                    if (--l->hook_count == 0 || (l->hook_mask & kHookLines)) {
                        original::trace_execution(l);      // hooks: none are ever set
                        if (l->ci->state & kYield) {
                            l->ci->saved_pc = {pc.value - 4};
                            l->ci->state = kYield | kSavedPc;
                            return finish(nullptr);
                        }
                    }
                }
                const addr base = l->base.value;
                const uint32_t op = i & 0x3f, a = i >> 24, b = (i >> 15) & 0x1ff, c = (i >> 6) & 0x1ff, bx = (i >> 6) & 0x3ffff;
                const int32_t sbx = int32_t(bx) - 0x1ffff;
                const auto reg = [base](uint32_t n) { return &value_at(base + n * kValue); };
                const auto rk = [&](uint32_t n) { return n < kMaxStack ? reg(n) : k + (n - kMaxStack); };
                const auto put = [l, a](const Value* v) { value_at(l->base.value + a * kValue) = *v; }; // after a call: the stack may have moved
                const auto jump_after = [&pc](bool take) {
                    if (take) pc.value += uint32_t(int32_t((*pc >> 6) & 0x3ffff) - 0x1ffff + 1) * 4;
                    else pc.value += 4;
                };
                Value* ra = reg(a);
                switch (op) {
                case 0: *ra = *reg(b); break;              // MOVE
                case 1: *ra = k[bx]; break;                // LOADK
                case 2:                                    // LOADBOOL
                    ra->type = kBoolean;
                    ra->boolean = b;
                    if (c) pc.value += 4;
                    break;
                case 3:                                    // LOADNIL
                    for (Value* v = reg(b); v >= ra; --v) v->set_nil();
                    break;
                case 4: *ra = *cl->upvalues()[b]->value; break; // GETUPVAL
                case 5: {                                  // GETGLOBAL
                    Value* key = k + bx;
                    const Value* v = find_string(cl->globals.table(), key->string());
                    if (!v->is_nil()) *ra = *v;
                    else put(index_table(l, &cl->globals, key, 0));
                    break;
                }
                case 6: {                                  // GETTABLE
                    Value* t = reg(b);
                    Value* key = rk(c);
                    if (t->type == kTable) {
                        const Value* v = find_in_table(t->table(), key);
                        if (!v->is_nil()) *ra = *v;
                        else put(index_table(l, t, key, 0));
                    } else put(index_other(l, t, key, 0));
                    break;
                }
                case 7: set_index(l, &cl->globals, k + bx, ra); break; // SETGLOBAL
                case 8: *cl->upvalues()[b]->value = *ra; break;        // SETUPVAL
                case 9: set_index(l, ra, rk(b), rk(c)); break;         // SETTABLE
                case 10: {                                             // NEWTABLE
                    ra->type = kTable;
                    ra->object = guest::to_guest(new_table(l, int32_t((b & 7) << ((b >> 3) & 31)), int32_t(c)));
                    collect_if_due(l);
                    break;
                }
                case 11: {                                             // SELF
                    Value* t = reg(b);
                    Value* key = rk(c);
                    if (key->type != kString) return finish(nullptr);
                    ra[1] = *t;
                    if (t->type == kTable) {
                        const Value* v = find_string(t->table(), key->string());
                        if (!v->is_nil()) *ra = *v;
                        else put(index_table(l, t, key, 0));
                    } else put(index_other(l, t, key, 0));
                    break;
                }
                case 12: case 13: case 14: case 15: {                  // ADD SUB MUL DIV
                    const Value* x = rk(b);
                    const Value* y = rk(c);
                    if (x->type == kNumber && y->type == kNumber) {
                        const Number n = x->number, m = y->number;
                        ra->set_number(op == 12 ? n + m : op == 13 ? n - m : op == 14 ? n * m : n / m);
                    } else arithmetic(l, ra, x, y, TagMethod(kAdd + (op - 12)));
                    break;
                }
                case 16: arithmetic(l, ra, rk(b), rk(c), kPow); break; // POW
                case 17: {                                             // UNM
                    const Value* v = reg(b);
                    Value converted;
                    if (const Value* n = to_number(v, &converted)) ra->set_number(0.0f - n->number); // 0 - 0 is +0
                    else {
                        converted.set_nil();
                        if (!call_binary_method(l, v, &converted, ra, kUnm)) // the error blames the operand, which is no number
                            guarded_call(original::kArithmeticError, {guest::to_guest(l), guest::to_guest(v), guest::to_guest(v)});
                    }
                    break;
                }
                case 18: set_boolean(*ra, is_false(*reg(b))); break;   // NOT
                case 19: {                                             // CONCAT
                    concat(l, int32_t(c) - int32_t(b) + 1, int32_t(c));
                    value_at(l->base.value + a * kValue) = value_at(l->base.value + b * kValue);
                    collect_if_due(l);
                    break;
                }
                case 20: pc.value += uint32_t(sbx) * 4; break;         // JMP
                case 21: {                                             // EQ
                    const Value* x = rk(b);
                    const Value* y = rk(c);
                    jump_after(int32_t(x->type == y->type && equal_values(l, x, y) != 0) == int32_t(a));
                    break;
                }
                case 22: jump_after(less_than(l, rk(b), rk(c)) == int32_t(a)); break; // LT
                case 23: jump_after(less_equal(rk(b), rk(c), l) == int32_t(a)); break; // LE
                case 24: {                                             // TEST
                    const Value* v = reg(b);
                    const bool take = uint32_t(is_false(*v)) != c;
                    if (take) *ra = *v;
                    jump_after(take);
                    break;
                }
                case 25: case 26: {                                    // CALL TAILCALL
                    if (b != 0) l->top = {base + (a + b) * kValue};
                    const int32_t wanted = int32_t(c) - 1;
                    Value* first = precall(l, ra);
                    if (first) {                                       // a C function has run
                        if (guest::to_guest(first) > l->top.value) {   // it yielded
                            CallInfo& ci = *guest::ptr<CallInfo>(l->ci.value - sizeof(CallInfo));
                            ci.saved_pc = pc;
                            ci.state = kSavedPc;
                            return finish(nullptr);
                        }
                        postcall(l, wanted, first);
                        if (wanted >= 0) l->top = l->ci->top;
                        break;
                    }
                    CallInfo* ci = l->ci.get();
                    CallInfo* caller = ci - 1;
                    if (op == 25) {
                        caller->saved_pc = pc;
                        caller->state = kSavedPc | kCalling;
                    } else {                                           // the new frame takes the place of this one
                        const addr down = caller->base.value;
                        const addr from = down + a * kValue;
                        if (l->open_upvalues) close_upvalues(l, guest::ptr<Value>(down));
                        uint32_t moved = 0;
                        for (; from + moved < l->top.value; moved += kValue) value_at(down + moved - kValue) = value_at(from + moved);
                        caller = l->ci.get() - 1;
                        ci = l->ci.get();
                        l->top = {down + moved};
                        caller->top = l->top;
                        caller->saved_pc = ci->saved_pc;
                        ++caller->tail_calls;
                        caller->state = kSavedPc;
                        l->ci.value -= sizeof(CallInfo);
                        l->base = l->ci->base;
                    }
                    entered = true;                                    // callentry
                    goto next_frame;
                }
                case 27: {                                             // RETURN
                    const CallInfo* caller = l->ci.get() - 1;
                    if (b != 0) l->top = {guest::to_guest(ra) + (b - 1) * kValue};
                    if (l->open_upvalues) close_upvalues(l, guest::ptr<Value>(base));
                    l->ci->state = kSavedPc;
                    l->ci->saved_pc = pc;
                    if (!(caller->state & kCalling)) return finish(ra);
                    const int32_t wanted = int32_t((guest::ref<uint32_t>(caller->saved_pc.value - 4) >> 6) & 0x1ff) - 1;
                    postcall(l, wanted, ra);
                    if (wanted >= 0) l->top = l->ci->top;
                    goto next_frame;                                   // retentry
                }
                case 28: {                                             // FORLOOP
                    if (ra->type != kNumber) run_error(l, original::kForStart);
                    loop_number(l, ra[1], original::kForLimit);
                    loop_number(l, ra[2], original::kForStep);
                    const Number step = ra[2].number;
                    const Number index = ra->number + step;
                    const Number limit = ra[1].number;
                    if (step > 0 ? index <= limit : index >= limit) {
                        pc.value += uint32_t(sbx) * 4;
                        ra->number = index;
                    }
                    break;
                }
                case 29: {                                             // TFORLOOP
                    int32_t variables = int32_t(c) + 1;
                    Value* frame = ra + variables + 2;
                    frame[0] = ra[0];
                    frame[1] = ra[1];
                    frame[2] = ra[2];
                    l->top = {guest::to_guest(frame + 3)};
                    call(l, frame, variables);
                    l->top = l->ci->top;
                    ra = guest::ptr<Value>(l->base.value + a * kValue) + 2; // where the first result ends
                    frame = ra + variables;
                    do {
                        --variables;
                        ra[variables] = frame[variables];
                    } while (variables > 0);
                    jump_after(!ra->is_nil());
                    break;
                }
                case 30:                                               // TFORPREP: tables, for code of old
                    if (ra->type == kTable) {
                        ra[1] = *ra;
                        *ra = *find_string(l->globals.table(), new_string(l, "next", 4));
                    }
                    pc.value += uint32_t(sbx) * 4;
                    break;
                case 31: case 32: {                                    // SETLIST SETLISTO
                    if (ra->type != kTable) return finish(nullptr);
                    Table* h = ra->table();
                    int32_t n;
                    if (op == 31) n = int32_t(bx & (kFieldsPerFlush - 1)) + 1;
                    else {
                        n = int32_t(l->top.value - guest::to_guest(ra)) / int32_t(kValue) - 1;
                        l->top = l->ci->top;
                    }
                    const int32_t first = int32_t(bx & ~(kFieldsPerFlush - 1));
                    for (; n > 0; --n) {
                        Value* slot = number_slot(l, h, first + n);
                        *slot = ra[n];
                    }
                    break;
                }
                case 33: close_upvalues(l, ra); break;                 // CLOSE
                case 34: {                                             // CLOSURE
                    Proto* p = cl->proto->protos.get()[bx].get();
                    const int32_t count = p->upvalue_count;
                    LClosure* made = new_lua_closure(l, count, &cl->globals);
                    made->proto = ptr_to(p);
                    for (int32_t j = 0; j < count; ++j, pc.value += 4) {
                        const uint32_t from = *pc;
                        const uint32_t n = (from >> 15) & 0x1ff;
                        made->upvalues()[j] = (from & 0x3f) == 4 ? cl->upvalues()[n] : ptr_to(find_upvalue(l, reg(n)));
                    }
                    ra->set_object(kFunction, made);
                    collect_if_due(l);
                    break;
                }
                default: break;
                }
            }
        next_frame:;
        }
    }
}
}
