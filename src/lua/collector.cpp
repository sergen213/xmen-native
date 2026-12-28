// lgc.c of Lua 5.0 (not 5.0.2: the threshold after a collection is simply twice what is in use).
// marktmu has no function of its own in the program; it is part of mark_all.
#include "lua/lua.h"
#include "lua/original.h"
#include <cstring>

namespace xmn::lua {
namespace {
bool is_marked(const Object* o) { return o->marked & (kMarked | kFixed); }
void mark_if_new(Object* o, Collection* c) {               // markvalue
    if (!is_marked(o)) mark_object(o, c);
}
void mark_value(const Value& v, Collection* c) {           // markobject
    if (v.is_collectable()) mark_if_new(v.gc(), c);
}
void mark_string(const Ptr<String>& s) { s->marked |= kMarked; }
template <class T> Object* object_of(T* p) { return reinterpret_cast<Object*>(p); }

// A key or value of a weak table that nothing else reaches. Strings are values: they stay.
bool is_kept(const Value& v) {
    if (v.type == kString) v.string()->marked |= kMarked;
    return !v.is_collectable() || (v.gc()->marked & kMarked);
}
void remove_entry(Node& n) {
    n.value.set_nil();
    if (n.key.is_collectable()) n.key.type = kNone;        // dead: the node stays in its chain
}
} // namespace

void link_object(State* l, Object* o, Type type) {
    Global* g = l->global.get();
    o->next = g->objects;
    g->objects = {guest::to_guest(o)};
    o->marked = 0;
    o->type = uint8_t(type);
}

void mark_object(Object* o, Collection* c) {
    for (;;) {
        o->marked |= kMarked;
        Ptr<Object>* gray;
        switch (o->type) {
        case kTable: gray = &reinterpret_cast<Table*>(o)->gray; break;
        case kFunction: gray = &reinterpret_cast<Closure*>(o)->gray; break;
        case kThread: gray = &reinterpret_cast<State*>(o)->gray; break;
        case kProto: gray = &reinterpret_cast<Proto*>(o)->gray; break;
        case kUserdata: {                                  // only its metatable is to mark
            o = object_of(reinterpret_cast<Userdata*>(o)->metatable.get());
            if (is_marked(o)) return;
            continue;
        }
        default: return;                                   // strings have nothing
        }
        *gray = c->to_traverse;
        c->to_traverse = {guest::to_guest(o)};
        return;
    }
}

void separate_userdata(State* l) {
    Global* g = l->global.get();
    Ptr<Object> collected;                                 // those whose __gc has to run, in their order
    Ptr<Object>* end = &collected;
    Ptr<Object>* link = &g->userdata;
    while (Object* o = link->get()) {
        Userdata* u = reinterpret_cast<Userdata*>(o);
        if (is_marked(o) || !(u->marked & kUnfinalized)) link = &u->next;
        else if (!fast_tag_method(l->global.get(), u->metatable.get(), kGc)) {
            u->marked &= uint8_t(~kUnfinalized);           // it needs none
            link = &u->next;
        } else {
            *link = u->next;
            u->next = {};
            *end = {guest::to_guest(o)};
            end = &u->next;
        }
    }
    *end = l->global->to_finalize;
    l->global->to_finalize = collected;
}

void traverse_table(Table* t, Collection* c) {
    mark_if_new(object_of(t->metatable.get()), c);
    bool weak_keys = false, weak_values = false;
    const Value* mode = fast_tag_method(c->global.get(), t->metatable.get(), kMode);
    if (mode && mode->type == kString) {
        weak_keys = std::strchr(mode->string()->text(), 'k') != nullptr;
        weak_values = std::strchr(mode->string()->text(), 'v') != nullptr;
        if (weak_keys || weak_values) {
            t->marked = uint8_t((t->marked & ~(kWeakKeys | kWeakValues)) | (weak_keys ? kWeakKeys : 0) | (weak_values ? kWeakValues : 0));
            Ptr<Object>& list = weak_keys && weak_values ? c->weak_both : weak_keys ? c->weak_keys : c->weak_values;
            t->gray = list;                                // cleared when all is marked
            list = {guest::to_guest(t)};
        }
    }
    if (!weak_values)
        for (int32_t i = t->array_size; i--;) mark_value(t->array.get()[i], c);
    for (int32_t i = t->node_count(); i--;) {
        const Node& n = t->nodes.get()[i];
        if (n.value.is_nil()) continue;
        if (n.key.is_collectable() && !is_marked(n.key.gc()) && !weak_keys) mark_object(n.key.gc(), c);
        if (n.value.is_collectable() && !is_marked(n.value.gc()) && !weak_values) mark_object(n.value.gc(), c);
    }
}

void traverse_proto(Proto* f, Collection* c) {
    mark_string(f->source);
    for (int32_t i = 0; i < f->constant_count; ++i) {
        const Value& k = f->constants.get()[i];
        if (k.type == kString) k.string()->marked |= kMarked;
    }
    for (int32_t i = 0; i < f->upvalue_name_count; ++i) mark_string(f->upvalue_names.get()[i]);
    for (int32_t i = 0; i < f->proto_count; ++i) mark_if_new(object_of(f->protos.get()[i].get()), c);
    for (int32_t i = 0; i < f->local_count; ++i) mark_string(f->locals.get()[i].name);
}

void traverse_closure(Closure* closure, Collection* c) {
    if (closure->is_c) {
        CClosure* f = static_cast<CClosure*>(closure);
        for (int32_t i = 0; i < f->upvalue_count; ++i) mark_value(f->upvalues()[i], c);
    } else {
        LClosure* f = static_cast<LClosure*>(closure);
        mark_if_new(f->globals.gc(), c);
        mark_if_new(object_of(f->proto.get()), c);
        for (int32_t i = 0; i < f->upvalue_count; ++i) {
            UpValue* up = f->upvalues()[i].get();
            if (!up->marked) {
                mark_value(up->closed, c);
                up->marked = 1;
            }
        }
    }
}

void traverse_stack(State* thread, Collection* c) {
    mark_value(thread->globals, c);
    addr limit = thread->top.value;                        // the highest place a running function may use
    for (addr at = thread->base_ci.value; at <= thread->ci.value; at += sizeof(CallInfo)) {
        const CallInfo& ci = guest::ref<CallInfo>(at);
        if (!(ci.state & kIsC) && limit < ci.top.value) limit = ci.top.value;
    }
    addr at = thread->stack.value;
    for (; at < thread->top.value; at += sizeof(Value)) mark_value(guest::ref<Value>(at), c);
    for (; at <= limit; at += sizeof(Value)) guest::ref<Value>(at).set_nil();
    // checkstacksizes: halve what is used to less than a quarter.
    const int32_t calls = int32_t(thread->ci.value - thread->base_ci.value) / int32_t(sizeof(CallInfo));
    if (4 * calls < thread->size_ci && 2 * kFirstCalls < thread->size_ci) resize_call_list(thread, thread->size_ci / 2);
    const int32_t places = int32_t(limit - thread->stack.value) / int32_t(sizeof(Value));
    if (4 * places < thread->stack_size && 2 * (kFirstStack + kExtraStack) < thread->stack_size) resize_stack(thread, thread->stack_size / 2);
}

void propagate_marks(Collection* c) {
    while (Object* o = c->to_traverse.get()) {
        switch (o->type) {
        case kTable: {
            Table* t = reinterpret_cast<Table*>(o);
            c->to_traverse = t->gray;
            traverse_table(t, c);
            break;
        }
        case kFunction: {
            Closure* f = reinterpret_cast<Closure*>(o);
            c->to_traverse = f->gray;
            traverse_closure(f, c);
            break;
        }
        case kThread: {
            State* thread = reinterpret_cast<State*>(o);
            c->to_traverse = thread->gray;
            traverse_stack(thread, c);
            break;
        }
        case kProto: {
            Proto* f = reinterpret_cast<Proto*>(o);
            c->to_traverse = f->gray;
            traverse_proto(f, c);
            break;
        }
        default: break;
        }
    }
}

void clear_keys(Object* list) {
    for (Object* o = list; o;) {
        Table* t = reinterpret_cast<Table*>(o);
        for (int32_t i = t->node_count(); i--;) {
            Node& n = t->nodes.get()[i];
            if (!is_kept(n.key)) remove_entry(n);
        }
        o = t->gray.get();
    }
}

void clear_values(Object* list) {
    for (Object* o = list; o;) {
        Table* t = reinterpret_cast<Table*>(o);
        for (int32_t i = t->array_size; i--;) {
            Value& v = t->array.get()[i];
            if (!is_kept(v)) v.set_nil();
        }
        for (int32_t i = t->node_count(); i--;) {
            Node& n = t->nodes.get()[i];
            if (!is_kept(n.value)) remove_entry(n);
        }
        o = t->gray.get();
    }
}

void free_object(Object* o, State* l) {
    switch (o->type) {
    case kProto: free_proto(l, reinterpret_cast<Proto*>(o)); break;
    case kFunction: free_closure(l, reinterpret_cast<Closure*>(o)); break;
    case kUpValue: free_block(l, o, sizeof(UpValue)); break;
    case kTable: free_table(l, reinterpret_cast<Table*>(o)); break;
    case kThread: free_thread(l, reinterpret_cast<State*>(o)); break;
    case kString: free_block(l, o, reinterpret_cast<String*>(o)->length + uint32_t(sizeof(String)) + 1); break;
    case kUserdata: free_block(l, o, reinterpret_cast<Userdata*>(o)->length + uint32_t(sizeof(Userdata))); break;
    default: break;
    }
}

int32_t sweep_list(Ptr<Object>* link, State* l, int32_t limit) {
    int32_t freed = 0;
    while (Object* o = link->get()) {
        if (int32_t(o->marked) > limit) {
            o->marked &= uint8_t(~kMarked);
            link = &o->next;
        } else {
            ++freed;
            *link = o->next;
            free_object(o, l);
        }
    }
    return freed;
}

void sweep_strings(State* l, int32_t limit) {
    for (int32_t i = 0; i < l->global->strings.size; ++i) {
        const int32_t freed = sweep_list(&l->global->strings.buckets.get()[i], l, limit);
        l->global->strings.count -= uint32_t(freed);
    }
}

void shrink_buffers(State* l) {
    Global* g = l->global.get();
    if (int32_t(g->strings.count) < g->strings.size / 4 && g->strings.size > 2 * 32) resize_string_table(l, g->strings.size / 2);
    if (g->buffer.size > 2 * 32) {                         // LUA_MINBUFFER
        const uint32_t size = g->buffer.size;
        g->buffer.text = guest::to_guest(reallocate(l, guest::ptr(g->buffer.text), size, size / 2));
        g->buffer.size = size / 2;
    }
    g->threshold = 2 * g->bytes;
}

void call_finalizers(State* l) {
    const uint8_t allowed = l->allow_hook;
    l->allow_hook = 0;                                     // no debug hooks inside __gc
    l->top.value += sizeof(Value);                         // a place that keeps the userdata meanwhile
    while (Object* o = l->global->to_finalize.get()) {
        Userdata* u = reinterpret_cast<Userdata*>(o);
        l->global->to_finalize = u->next;
        u->next = l->global->userdata;                     // back to the others
        l->global->userdata = {guest::to_guest(o)};
        l->top.get()[-1].set_object(kUserdata, u);
        o->marked &= uint8_t(~(kMarked | kUnfinalized));
        const Value* method = fast_tag_method(l->global.get(), u->metatable.get(), kGc);
        if (!method) continue;
        l->top.get()[0] = *method;
        l->top.get()[1].set_object(kUserdata, u);
        l->top.value += 2 * sizeof(Value);
        original::call_function(l, l->top.get() - 2, 0);
    }
    l->top.value -= sizeof(Value);
    l->allow_hook = allowed;
}

void sweep(State* l, int32_t all) {
    const int32_t limit = all ? 256 : 0;                   // above any mark
    sweep_list(&l->global->userdata, l, limit);
    sweep_strings(l, limit);
    sweep_list(&l->global->objects, l, limit);
}

void mark_roots(State* l, Collection* c) {
    Global* g = c->global.get();
    mark_value(l->global->default_metatable, c);
    mark_value(l->global->registry, c);
    traverse_stack(g->main_thread.get(), c);
    if (guest::to_guest(l) != g->main_thread.value) mark_if_new(object_of(l), c); // the running thread stays
}

void mark_all(State* l) {
    Collection c{};
    c.global = l->global;
    mark_roots(l, &c);
    propagate_marks(&c);
    clear_values(c.weak_both.get());
    clear_values(c.weak_values.get());
    const Ptr<Object> both = c.weak_both;                  // their keys go after the userdata were kept
    c.weak_both = {};
    c.weak_values = {};
    separate_userdata(l);
    for (Object* o = c.global->to_finalize.get(); o; o = o->next.get()) { // marktmu: they live until __gc ran
        o->marked &= uint8_t(~kMarked);
        mark_object(o, &c);
    }
    propagate_marks(&c);
    clear_keys(both.get());
    // The marking may have met weak tables again.
    clear_keys(c.weak_keys.get());
    clear_values(c.weak_values.get());
    clear_keys(c.weak_both.get());
    clear_values(c.weak_both.get());
}

void collect_garbage(State* l) {
    mark_all(l);
    sweep(l, 0);
    shrink_buffers(l);
    call_finalizers(l);
}
}
