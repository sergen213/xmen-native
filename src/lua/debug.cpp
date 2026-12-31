// ldebug.c and the reserved words of llex.c.
#include "lua/debug.h"
#include "lua/errors.h"
#include "lua/lua.h"
#include "lua/original.h"
#include <cstring>

namespace xmn::lua {
namespace {
constexpr uint32_t kNoRegister = 255;
constexpr int32_t kMaxStack = 250, kShortSource = 60, kFieldsPerFlush = 32;

// luaP_opmodes: bits 0-1 the form, then B is a register, B and C may name constants, sets A, Bx names a constant, is a test.
constexpr uint8_t kModes[35] = {36, 97, 32, 36, 32, 97, 52, 65, 0, 24, 32, 52, 56, 56, 56, 56, 56, 36,
                                36, 52, 2, 152, 152, 152, 164, 0, 0, 0, 2, 128, 2, 1, 1, 0, 33};
enum : uint8_t { kBIsRegister = 1 << 2, kBMayBeConstant = 1 << 3, kCMayBeConstant = 1 << 4, kSetsA = 1 << 5, kBxIsConstant = 1 << 6, kIsTest = 1 << 7 };
enum : uint32_t { kMove = 0, kLoadBool = 2, kLoadNil = 3, kGetUpvalue = 4, kGetGlobal = 5, kGetTable = 6, kSetGlobal = 7, kSetUpvalue = 8,
                  kSelf = 11, kConcatOp = 19, kJump = 20, kCallOp = 25, kTailCall = 26, kReturn = 27, kForLoop = 28, kForInLoop = 29,
                  kSetList = 31, kSetListOpen = 32, kClosure = 34 };

uint32_t opcode(uint32_t i) { return i & 0x3f; }
int32_t arg_a(uint32_t i) { return int32_t(i >> 24); }
int32_t arg_b(uint32_t i) { return int32_t((i >> 15) & 0x1ff); }
int32_t arg_c(uint32_t i) { return int32_t((i >> 6) & 0x1ff); }
int32_t arg_bx(uint32_t i) { return int32_t((i >> 6) & 0x3ffff); }
int32_t arg_sbx(uint32_t i) { return arg_bx(i) - 0x1ffff; }

const char* read(addr s) { return guest::ptr<const char>(s); }

bool is_script_function(const CallInfo* ci) { return !(ci->state & kIsC); }
const Proto* script_proto(const CallInfo* ci) { return guest::ptr<LClosure>(ci->base.get()[-1].object)->proto.get(); }

int32_t current_pc(CallInfo* ci) {
    if (!is_script_function(ci)) return -1;
    if (ci->state & kHasFrame) ci->saved_pc = guest::ref<Ptr<uint32_t>>(ci->pc); // where the running machine is
    return int32_t((ci->saved_pc.value - script_proto(ci)->code.value) >> 2) - 1;
}

addr constant_name(const Proto* p, int32_t c) {            // kname
    c -= kMaxStack;
    return c >= 0 && p->constants.get()[c].type == kString ? guest::to_guest(p->constants.get()[c].string()->text()) : original::kQuestionMark;
}
} // namespace

int32_t current_line(CallInfo* ci) {
    const int32_t pc = current_pc(ci);
    if (pc < 0) return -1;
    const int32_t* lines = script_proto(ci)->lines.get();
    return lines ? lines[pc] : 0;
}

int32_t get_stack(State* l, int32_t level, Info* info) {
    addr at = l->ci.value;
    for (; level > 0 && at > l->base_ci.value; at -= sizeof(CallInfo)) {
        --level;
        const CallInfo& ci = guest::ref<CallInfo>(at);
        if (!(ci.state & kIsC)) level -= ci.tail_calls;    // calls that were given up for a tail call
    }
    if (level > 0 || at == l->base_ci.value) return 0;
    info->ci = level < 0 ? 0 : int32_t(at - l->base_ci.value) / int32_t(sizeof(CallInfo));
    return 1;
}

void function_info(const Value* function, Info* info) {
    const Closure* closure = guest::ptr<Closure>(function->object);
    if (closure->is_c) {
        info->source = original::kSourceOfC;
        info->line_defined = -1;
        info->what = original::kWhatC;
    } else {
        const Proto* p = static_cast<const LClosure*>(closure)->proto.get();
        info->source = guest::to_guest(p->source->text());
        info->line_defined = p->line_defined;
        info->what = p->line_defined == 0 ? original::kWhatMain : original::kWhatLua;
    }
    chunk_name(info->short_source, read(info->source), kShortSource);
}

const char* global_name(const Value* value, State* l) {
    const Table* globals = l->globals.table();
    for (int32_t i = globals->node_count(); i--;) {
        const Node& n = globals->nodes.get()[i];
        if (raw_equal(value, &n.value) && n.key.type == kString) return n.key.string()->text();
    }
    return nullptr;
}

void tail_call_info(Info* info, State* l) {
    info->name = info->name_what = original::kEmptyText;
    info->what = original::kWhatTail;
    info->line_defined = info->current_line = -1;
    info->source = original::kSourceOfTail;
    chunk_name(info->short_source, read(info->source), kShortSource);
    info->upvalue_count = 0;
    l->top->set_nil();
}

addr object_name(int32_t stack_place, CallInfo* ci, addr* name) {
    if (!is_script_function(ci)) return 0;
    const Proto* p = script_proto(ci);
    const int32_t pc = current_pc(ci);
    if (const char* n = local_name(p, stack_place + 1, pc)) {
        *name = guest::to_guest(n);
        return original::kLocal;
    }
    *name = 0;
    const uint32_t i = run_symbolically(p, pc, stack_place);
    switch (opcode(i)) {
    case kGetGlobal: *name = guest::to_guest(p->constants.get()[arg_bx(i)].string()->text()); return original::kGlobal;
    case kMove:
        if (arg_b(i) < arg_a(i)) return object_name(arg_b(i), ci, name);
        return 0;
    case kGetTable:
    case kSelf: *name = constant_name(p, arg_c(i)); return opcode(i) == kGetTable ? original::kField : original::kMethod;
    default: return 0;
    }
}

addr function_name(CallInfo* ci, addr* name) {
    if (is_script_function(ci) && ci->tail_calls > 0) return 0;
    CallInfo* caller = ci - 1;
    if (!is_script_function(caller)) return 0;             // unknown: not called by the language
    const uint32_t i = script_proto(caller)->code.get()[current_pc(caller)];
    if (opcode(i) != kCallOp && opcode(i) != kTailCall) return 0;
    return object_name(arg_a(i), caller, name);
}

int32_t function_details(State* l, const char* what, Info* info, const Value* function, CallInfo* ci) {
    int32_t ok = 1;
    for (; *what; ++what) {
        switch (*what) {
        case 'S': function_info(function, info); break;
        case 'l': info->current_line = ci ? current_line(ci) : -1; break;
        case 'u': info->upvalue_count = guest::ptr<Closure>(function->object)->upvalue_count; break;
        case 'n':
            info->name_what = ci ? function_name(ci, &info->name) : 0;
            if (!info->name_what) {
                info->name = guest::to_guest(global_name(function, l));
                info->name_what = info->name ? original::kGlobal : original::kEmptyText;
            }
            break;
        case 'f': *l->top = *function; break;
        default: ok = 0; break;
        }
    }
    return ok;
}

int32_t get_info(State* l, const char* what, Info* info) {
    int32_t ok = 1;
    if (*what == '>') {                                    // of the function on the stack
        Value* function = l->top.get() - 1;
        if (function->type != kFunction) run_error(l, original::kNotAFunction);
        ok = function_details(l, what + 1, info, function, nullptr);
        l->top.value -= sizeof(Value);
    } else if (info->ci != 0) {
        CallInfo* ci = l->base_ci.get() + info->ci;
        ok = function_details(l, what, info, ci->base.get() - 1, ci);
    } else tail_call_info(info, l);
    if (std::strchr(what, 'f')) {
        check_stack(l, 1);
        l->top.value += sizeof(Value);
    }
    return ok;
}

int32_t check_open_result(const Proto* p, int32_t pc) {
    const uint32_t next = p->code.get()[pc + 1];
    switch (opcode(next)) {
    case kCallOp:
    case kTailCall:
    case kReturn: return arg_b(next) == 0;
    case kSetListOpen: return 1;
    default: return 0;
    }
}

int32_t check_operand(int32_t r, const Proto* p) { return r < p->max_stack || (r >= kMaxStack && r - kMaxStack < p->constant_count); }

// Walks the code to last_pc and returns the instruction that last wrote register `reg`; 0 when the code is no good.
uint32_t run_symbolically(const Proto* p, int32_t last_pc, int32_t reg) {
    const uint32_t* code = p->code.get();
    int32_t last = p->code_count - 1;                      // the final return writes nothing
    // precheck
    if (p->max_stack > kMaxStack || (p->line_count != p->code_count && p->line_count != 0) || opcode(code[p->code_count - 1]) != kReturn) return 0;
    for (int32_t pc = 0; pc < last_pc; ++pc) {
        const uint32_t i = code[pc];
        const uint32_t op = opcode(i);
        const int32_t a = arg_a(i);
        int32_t b = 0, c = 0;
        const uint8_t mode = op < 35 ? kModes[op] : 0;
        if (a >= p->max_stack) return 0;
        switch (mode & 3) {
        case 0:                                            // ABC
            b = arg_b(i);
            c = arg_c(i);
            if (mode & kBIsRegister) {
                if (b >= p->max_stack) return 0;
            } else if ((mode & kBMayBeConstant) && !check_operand(b, p)) return 0;
            if ((mode & kCMayBeConstant) && !check_operand(c, p)) return 0;
            break;
        case 1:                                            // ABx
            b = arg_bx(i);
            if ((mode & kBxIsConstant) && b >= p->constant_count) return 0;
            break;
        case 2: b = arg_sbx(i); break;
        default: break;
        }
        if ((mode & kSetsA) && a == reg) last = pc;
        if ((mode & kIsTest) && (pc + 2 >= p->code_count || opcode(code[pc + 1]) != kJump)) return 0;
        switch (op) {
        case kLoadBool:
            if (c != 0 && pc + 2 >= p->code_count) return 0;
            break;
        case kLoadNil:
            if (a <= reg && reg <= b) last = pc;
            break;
        case kGetUpvalue:
        case kSetUpvalue:
            if (b >= p->upvalue_count) return 0;
            break;
        case kGetGlobal:
        case kSetGlobal:
            if (p->constants.get()[b].type != kString) return 0;
            break;
        case kSelf:
            if (a + 1 >= p->max_stack) return 0;
            if (reg == a + 1) last = pc;
            break;
        case kConcatOp:
            if (c >= kMaxStack || b >= c) return 0;
            break;
        case kForInLoop:
        case kForLoop:
        case kJump: {
            if (op == kForInLoop) {
                if (a + c + 5 >= p->max_stack) return 0;
                if (reg >= a) last = pc;
            }
            if (op != kJump && a + 2 >= p->max_stack) return 0;
            const int32_t to = pc + 1 + b;
            if (to < 0 || to >= p->code_count) return 0;
            if (uint32_t(reg) != kNoRegister && pc < to && to <= last_pc) pc += b; // follow the jump
            break;
        }
        case kCallOp:
        case kTailCall:
            if (b != 0 && a + b - 1 >= p->max_stack) return 0;
            --c;                                           // number of results
            if (c == -1) {
                if (!check_open_result(p, pc)) return 0;
            } else if (c != 0 && a + c - 1 >= p->max_stack) return 0;
            if (reg >= a) last = pc;
            break;
        case kReturn:
            --b;
            if (b > 0 && a + b - 1 >= p->max_stack) return 0;
            break;
        case kSetList:
            if (a + (b & (kFieldsPerFlush - 1)) + 1 >= p->max_stack) return 0;
            break;
        case kClosure: {
            if (b >= p->proto_count) return 0;
            int32_t upvalues = p->protos.get()[b]->upvalue_count;
            if (pc + upvalues >= p->code_count) return 0;
            for (; upvalues > 0; --upvalues) {
                const uint32_t next = opcode(code[pc + upvalues]);
                if (next != kGetUpvalue && next != kMove) return 0;
            }
            break;
        }
        default: break;
        }
    }
    return code[last];
}

int32_t check_code(const Proto* p) { return int32_t(run_symbolically(p, p->code_count, kNoRegister)); }

void create_reserved_words(State* l) {
    static constexpr const char* kWords[] = {"and", "break", "do", "else", "elseif", "end", "false", "for", "function", "if", "in",
                                             "local", "nil", "not", "or", "repeat", "return", "then", "true", "until", "while"};
    uint8_t number = 0;
    for (const char* word : kWords) {
        String* s = new_string(l, word);
        s->marked |= kFixed;
        s->reserved = ++number;
    }
}

// ---- the messages ---------------------------------------------------------------------------------------------------------------------
namespace {
addr type_name(Type t) { return guest::ref<addr>(original::kTypeNames + uint32_t(t) * 4); }

void add_place(State* l, const char* message) {             // addinfo: in front of the message where the running script is
    CallInfo& ci = *l->ci;
    if (!is_script_function(&ci)) return;
    const int32_t line = current_line(&ci);
    const addr source = port::push_stack(kShortSource);
    chunk_name(guest::ptr<char>(source), script_proto(&ci)->source->text(), kShortSource);
    const uint32_t arguments[] = {source, uint32_t(line), guest::to_guest(message)};
    push_formatted_list(l, "%s:%d: %s", arguments);
    port::pop_stack(kShortSource);
}
}

void run_error_list(State* l, const char* format, const uint32_t* arguments) {
    add_place(l, push_formatted_list(l, format, arguments));
    error_message(l);
}

void type_error(State* l, const Value* v, addr operation) {
    const addr type = type_name(v->type);
    CallInfo& ci = *l->ci;
    const addr at = guest::to_guest(v);
    for (addr p = ci.base.value; p < ci.top.value; p += sizeof(Value)) {
        if (p != at) continue;                              // isinstack
        addr name = 0;
        if (const addr kind = object_name(int32_t(at - l->base.value) >> 3, &ci, &name)) {
            const uint32_t arguments[] = {operation, kind, name, type};
            run_error_list(l, "attempt to %s %s `%s' (a %s value)", arguments);
        }
        break;
    }
    const uint32_t arguments[] = {operation, type};
    run_error_list(l, "attempt to %s a %s value", arguments);
}

void concat_error(State* l, const Value* first, const Value* second) {
    type_error(l, first->type == kString ? second : first, original::kConcatenate);
}

void arithmetic_error(State* l, const Value* first, const Value* second) {
    Value converted;
    type_error(l, to_number(first, &converted) ? second : first, original::kPerformArithmeticOn);
}

void order_error(State* l, const Value* first, const Value* second) {
    const uint32_t names[] = {type_name(first->type), type_name(second->type)};
    // The third letters tell the names apart as far as they differ at all.
    if (guest::ptr<const char>(names[0])[2] == guest::ptr<const char>(names[1])[2]) run_error_list(l, "attempt to compare two %s values", names);
    run_error_list(l, "attempt to compare %s with %s", names);
}
}
