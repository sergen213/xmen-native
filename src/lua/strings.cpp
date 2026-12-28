// lstring.c
#include "lua/lua.h"
#include <cstring>

namespace xmn::lua {
void resize_string_table(State* l, int32_t size) {
    Ptr<Object>* buckets = new_array<Ptr<Object>>(l, uint32_t(size));
    StringTable& strings = l->global->strings;
    for (int32_t i = 0; i < size; ++i) buckets[i] = {};
    for (int32_t i = 0; i < strings.size; ++i) {
        for (Object* o = strings.buckets.get()[i].get(); o;) {
            Object* next = o->next.get();
            const uint32_t at = reinterpret_cast<String*>(o)->hash & uint32_t(size - 1);
            o->next = buckets[at];
            buckets[at] = ptr_to(o);
            o = next;
        }
    }
    free_block(l, strings.buckets.get(), uint32_t(strings.size) * 4);
    strings.size = size;
    strings.buckets = ptr_to(buckets);
}

void free_string_table(State* l) {
    const StringTable& strings = l->global->strings;
    free_block(l, strings.buckets.get(), uint32_t(strings.size) * 4);
}

String* make_string(uint32_t hash, State* l, const char* text, uint32_t length) {
    String* s = static_cast<String*>(reallocate(l, nullptr, 0, length + uint32_t(sizeof(String)) + 1));
    s->length = length;
    s->hash = hash;
    s->marked = 0;
    s->type = kString;
    s->reserved = 0;
    std::memcpy(s->text(), text, length);
    s->text()[length] = '\0';
    StringTable& strings = l->global->strings;
    Ptr<Object>& bucket = strings.buckets.get()[hash & uint32_t(strings.size - 1)];
    s->next = bucket;
    bucket = {guest::to_guest(s)};
    ++strings.count;
    if (strings.count > uint32_t(strings.size) && strings.size < 0x3fffffff) resize_string_table(l, strings.size * 2);
    return s;
}

String* new_string(State* l, const char* text, uint32_t length) {
    uint32_t hash = length;
    const uint32_t step = (length >> 5) + 1;               // a long text is not hashed as a whole
    for (uint32_t i = length; i >= step; i -= step) hash ^= (hash << 5) + (hash >> 2) + uint8_t(text[i - 1]);
    const StringTable& strings = l->global->strings;
    for (Object* o = strings.buckets.get()[hash & uint32_t(strings.size - 1)].get(); o; o = o->next.get()) {
        String* s = reinterpret_cast<String*>(o);
        if (s->length == length && std::memcmp(text, s->text(), length) == 0) return s;
    }
    return make_string(hash, l, text, length);
}

String* new_string(State* l, const char* text) { return new_string(l, text, uint32_t(std::strlen(text))); }

Userdata* new_userdata(State* l, uint32_t size) {
    Userdata* u = static_cast<Userdata*>(reallocate(l, nullptr, 0, size + uint32_t(sizeof(Userdata))));
    u->marked = kUnfinalized;
    u->type = kUserdata;
    u->length = size;
    Global* g = l->global.get();
    u->metatable = {g->default_metatable.object};
    u->next = g->userdata;
    g->userdata = {guest::to_guest(u)};
    return u;
}
}
