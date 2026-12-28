// lfunc.c
#include "lua/lua.h"

namespace xmn::lua {
CClosure* new_c_closure(State* l, int32_t upvalues) {
    CClosure* c = static_cast<CClosure*>(reallocate(l, nullptr, 0, uint32_t(upvalues) * 8 + uint32_t(sizeof(CClosure))));
    link_object(l, reinterpret_cast<Object*>(c), kFunction);
    c->upvalue_count = uint8_t(upvalues);
    c->is_c = 1;
    return c;
}

LClosure* new_lua_closure(State* l, int32_t upvalues, const Value* globals) {
    LClosure* c = static_cast<LClosure*>(reallocate(l, nullptr, 0, uint32_t(upvalues) * 4 + uint32_t(sizeof(LClosure))));
    link_object(l, reinterpret_cast<Object*>(c), kFunction);
    c->is_c = 0;
    c->globals = *globals;
    c->upvalue_count = uint8_t(upvalues);
    return c;
}

UpValue* find_upvalue(State* l, Value* level) {
    const addr place = guest::to_guest(level);
    Ptr<Object>* link = &l->open_upvalues;
    while (Object* o = link->get()) {                      // highest stack place first
        UpValue* up = reinterpret_cast<UpValue*>(o);
        if (up->value.value < place) break;
        if (up->value.value == place) return up;
        link = &up->next;
    }
    UpValue* up = static_cast<UpValue*>(reallocate(l, nullptr, 0, sizeof(UpValue)));
    up->type = kUpValue;
    up->marked = 1;                                        // an open one is never collected
    up->value = {place};
    up->next = *link;
    *link = {guest::to_guest(up)};
    return up;
}

void close_upvalues(State* l, Value* level) {
    const addr place = guest::to_guest(level);
    while (Object* o = l->open_upvalues.get()) {
        UpValue* up = reinterpret_cast<UpValue*>(o);
        if (up->value.value < place) break;
        up->closed = *up->value;
        up->value = ptr_to(&up->closed);
        l->open_upvalues = up->next;
        link_object(l, o, kUpValue);
    }
}

Proto* new_proto(State* l) {
    Proto* f = static_cast<Proto*>(reallocate(l, nullptr, 0, sizeof(Proto)));
    link_object(l, reinterpret_cast<Object*>(f), kProto);
    f->constants = {};
    f->constant_count = 0;
    f->protos = {};
    f->proto_count = 0;
    f->code = {};
    f->code_count = 0;
    f->line_count = 0;
    f->upvalue_name_count = 0;
    f->upvalue_count = 0;
    f->upvalue_names = {};
    f->parameter_count = 0;
    f->is_vararg = 0;
    f->max_stack = 0;
    f->lines = {};
    f->local_count = 0;
    f->locals = {};
    f->line_defined = 0;
    f->source = {};
    return f;                                              // gray is left as it was
}

void free_proto(State* l, Proto* f) {
    free_block(l, f->code.get(), uint32_t(f->code_count) * 4);
    free_block(l, f->protos.get(), uint32_t(f->proto_count) * 4);
    free_block(l, f->constants.get(), uint32_t(f->constant_count) * 8);
    free_block(l, f->lines.get(), uint32_t(f->line_count) * 4);
    free_block(l, f->locals.get(), uint32_t(f->local_count) * uint32_t(sizeof(LocalName)));
    free_block(l, f->upvalue_names.get(), uint32_t(f->upvalue_name_count) * 4);
    free_block(l, f, sizeof(Proto));
}

void free_closure(State* l, Closure* c) {
    free_block(l, c, c->is_c ? uint32_t(c->upvalue_count) * 8 + uint32_t(sizeof(CClosure)) : uint32_t(c->upvalue_count) * 4 + uint32_t(sizeof(LClosure)));
}

const char* local_name(const Proto* f, int32_t number, int32_t pc) {
    for (int32_t i = 0; i < f->local_count; ++i) {
        const LocalName& v = f->locals.get()[i];
        if (v.start > pc) break;
        if (pc < v.end && --number == 0) return v.name->text(); // alive here
    }
    return nullptr;
}
}
