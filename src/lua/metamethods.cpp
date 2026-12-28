// ltm.c
#include "lua/lua.h"
#include "lua/original.h"

namespace xmn::lua {
void create_tag_method_names(State* l) {
    static constexpr const char* kNames[kTagMethods] = {"__index", "__newindex", "__gc", "__mode", "__eq", "__add", "__sub", "__mul",
                                                        "__div", "__pow", "__unm", "__lt", "__le", "__concat", "__call"};
    for (int32_t i = 0; i < kTagMethods; ++i) {
        l->global->tag_method_names[i] = ptr_to(new_string(l, kNames[i]));
        l->global->tag_method_names[i]->marked |= kFixed;  // never collected
    }
}

const Value* tag_method(Table* events, TagMethod event, const String* name) {
    const Value* method = find_string(events, name);
    if (!method->is_nil()) return method;
    events->flags |= uint8_t(1u << (event & 31));          // asked no more
    return nullptr;
}

const Value* tag_method_of(State* l, const Value* v, TagMethod event) {
    const String* name = l->global->tag_method_names[event].get();
    switch (v->type) {
    case kTable: return find_string(v->table()->metatable.get(), name);
    case kUserdata: return find_string(v->userdata()->metatable.get(), name);
    default: return original::nil_value();
    }
}
}
