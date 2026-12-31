#include "zge/components.h"
#include "zge/properties.h"
#include "zge/emitter.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/text.h"
#include "zge/containers.h"
#include <cstdio>
#include <cstring>
#include <new>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
struct Removal : Link { uint32_t revision; Ptr<ComponentClass> of; Ptr<ComponentEntry> entry; };
struct Message : Link { uint32_t id; AnyPtr data; };
constexpr auto kFirstWord = original::kFirstWord;       // the key of classes and entries
template <class T> T* find_in(PointerArray* a, uint32_t key) { return static_cast<T*>(find_sorted(a, original::kByFirstWord, key, {kFirstWord})); }
uint32_t class_name(Component* c) { return port::virtual_call<uint32_t>(c, Component::ClassName); }
Ptr<Pool> pool(uint32_t bytes, uint32_t count) { return ptr_to(create_pool(bytes, count, 0, 0, 0)); }
void drop_pool(Ptr<Pool>* p) {
    if (*p) zge::destroy(p->get());
    *p = {};
}
template <class T> T* take_zeroed(const Ptr<Pool>& p) { return ::new (take(p.get())) T{}; }

bool linked(const Link& l) { return l.next && l.previous && l.next.get() != &l && l.previous.get() != &l; }
Component* listener(Link* l) { return ptr<Component>(guest::to_guest(l) - offsetof(Component, listeners)); }
} // namespace

// ---- visitors that the hub hands to PointerArray::for_each --------------------------------------------------------------------
struct ComponentVisit { addr visit; AnyPtr context; int32_t last; };
struct ComponentSearch { Ptr<Component> component; Ptr<ComponentClass> of; uint8_t found; };
struct NumberSearch { uint32_t number; Ptr<ComponentEntry> entry; };
struct Delivery { uint32_t message; AnyPtr data; };
int by_first_word(const Ptr<uint32_t>* a, const Ptr<uint32_t>* b) { return **b > **a ? -1 : **b < **a; }
int visit_entry(ComponentEntry* e, ComponentVisit* v) {
    if (!e || !e->component) return 1;
    return v->last = VisitComponent{v->visit}(e->component.get(), v->context.get());
}
int visit_class(ComponentClass* c, ComponentVisit* v) {
    v->last = 1;
    for_each(c->entries.get(), {original::kVisitEntry}, v);
    return v->last;
}
int sort_class(ComponentClass* c) {
    PointerArray& a = *c->entries;
    if (a.flags & PointerArray::Unsorted) {
        sort_elements(a.items.get(), a.count, 4, original::kByFirstWord);
        a.flags &= uint16_t(~PointerArray::Unsorted);
    }
    return 1;
}
int search_number(ComponentClass* c, NumberSearch* s) {
    auto* const e = find_in<ComponentEntry>(c->entries.get(), s->number);
    if (!e || !e->component) return 1;
    s->entry = ptr_to(e);
    return 0;
}
int search_class(ComponentClass* c, ComponentSearch* s) {
    s->of = ptr_to(c);
    for_each(c->entries.get(), {original::kSearchEntry}, s);
    return !s->found;
}
// 0 when the class holds the component itself, not only one of its number.
int search_entry(ComponentEntry* e, ComponentSearch* s) {
    if (e && e->component) s->found = e->component.value == s->component.value;
    return !s->found;
}
int deliver(Component* c, const Delivery* d) {
    port::virtual_call<int>(c, Component::Receive, d->message, d->data.get());
    return 1;
}

// ---- hub --------------------------------------------------------------------------------------------------------------------------
ComponentHub* ComponentHub::create() {
    class_pool = pool(sizeof(ComponentClass), 16);
    entry_pool = pool(sizeof(ComponentEntry), 32);
    walks = 0;
    removal_pool = pool(sizeof(Removal), 4);
    clear(&removals);
    addition_pool = pool(sizeof(ComponentLink), 4);
    clear(&additions);
    message_pool = pool(sizeof(Message), 4);
    clear(&messages);
    classes = ptr_to(create_array(16));
    listener_count = 0;
    sending = 0;
    listeners = {ptr_to(&listeners), ptr_to(&listeners)};
    may_drop = 1;
    for_listeners = ~0u;
    last_number = 0x10000000;
    return this;
}
void ComponentHub::destroy() {
    if (classes->count) visit_all(original::kNothing, nullptr);
    zge::destroy(classes.get());
    for (Ptr<Pool>* const p : {&class_pool, &entry_pool, &removal_pool, &addition_pool, &message_pool}) drop_pool(p);
}
ComponentClass* ComponentHub::find_class(uint32_t name) const { return find_in<ComponentClass>(classes.get(), name); }
void ComponentHub::listen(Component* c) {
    if (linked(c->listeners)) return;
    ++listener_count;
    may_drop = 1;
    c->listeners = {ptr_to(&listeners), listeners.previous};
    listeners.previous->next = ptr_to(&c->listeners);
    listeners.previous = ptr_to(&c->listeners);
}
void ComponentHub::leave(Component* c) {
    Link& l = c->listeners;
    if (!linked(l)) return;
    --listener_count;
    l.next->previous = l.previous;
    l.previous->next = l.next;
    l = {ptr_to(&l), ptr_to(&l)};
}
bool ComponentHub::listens(const Component* c) const { return linked(c->listeners); }
void ComponentHub::wait_to_add(Component* c) {
    auto* const l = take_zeroed<ComponentLink>(addition_pool);
    l->component = ptr_to(c);
    push_back(&additions, l);
}
void ComponentHub::add(Component* c) {
    if (walks) {
        wait_to_add(c);
        return;
    }
    const uint32_t number = c->number, name = class_name(c);
    ComponentClass* of = find_class(name);
    if (!of) {
        of = static_cast<ComponentClass*>(take(class_pool.get()));
        of->name = name;
        of->entries = ptr_to(create_array_of_blocks(32));
        append(classes.get(), of);
    }
    if (auto* const e = find_in<ComponentEntry>(of->entries.get(), number)) { // it takes the place of the other one
        e->component = ptr_to(c);
        e->revision = c->revision;
    } else {
        auto* const fresh = static_cast<ComponentEntry*>(take(entry_pool.get()));
        *fresh = {number, ptr_to(c), c->revision};
        append(of->entries.get(), fresh);
    }
    listen(c);
}
// Its class may have changed since it was added, so the usual place is only the first guess.
std::pair<ComponentClass*, ComponentEntry*> ComponentHub::find_entry(Component* c) {
    const uint32_t name = class_name(c);
    const auto entry_in = [c](ComponentClass* of) {
        auto* const e = find_in<ComponentEntry>(of->entries.get(), c->number);
        return e && e->revision == c->revision ? e : nullptr;
    };
    if (ComponentClass* const of = find_class(name)) if (ComponentEntry* const e = entry_in(of)) return {of, e};
    const port::Temporary<ComponentSearch> s;
    s->component = ptr_to(c);
    search_classes(&*s);
    if (!s->found) return {nullptr, nullptr};
    return {s->of.get(), entry_in(s->of.get())};
}
void ComponentHub::search_classes(ComponentSearch* s) {
    s->of = {};
    s->found = 0;
    ++walks;
    for_each(classes.get(), {original::kSearchClass}, s);
    walk_ended();
    if (!s->found) s->component = {}, s->of = {};
}
void ComponentHub::drop_if_empty(ComponentClass* of) {
    if (of->entries->count) return;
    zge::destroy(of->entries.get());
    zge::remove(classes.get(), of);
    give_back(class_pool.get(), of);
}
void ComponentHub::remove(Component* c) {
    leave(c);
    const auto [of, e] = find_entry(c);
    if (walks) {
        if (!e) return;
        e->component = {};
        auto* const r = take_zeroed<Removal>(removal_pool);
        r->entry = ptr_to(e);
        r->of = ptr_to(of);
        r->revision = c->revision;
        push_back(&removals, r);
        return;
    }
    if (e) {
        zge::remove(of->entries.get(), e);
        give_back(entry_pool.get(), e);
    }
    if (of) drop_if_empty(of);
}
void ComponentHub::walk_ended() {
    if (--walks) return;
    apply_removals();
    apply_additions();
}
void ComponentHub::apply_removals() {
    while (auto* const r = static_cast<Removal*>(removals.first.get())) {
        ComponentEntry* const e = r->entry.get();
        PointerArray* const entries = r->of->entries.get();
        auto* const found = find_in<ComponentEntry>(entries, e->number);
        if (!e->component && found && found->revision == r->revision) { // else another one has taken the place
            zge::remove(entries, e);
            give_back(entry_pool.get(), found);
            r->entry = {};
            if (!entries->count) {                      // the original forgets to give the array back
                zge::remove(classes.get(), r->of.get());
                give_back(class_pool.get(), r->of.get());
                r->of = {};
            }
        }
        zge::remove(&removals, r);
        give_back(removal_pool.get(), r);
    }
}
void ComponentHub::apply_additions() {
    while (auto* const l = static_cast<ComponentLink*>(additions.first.get())) {
        add(l->component.get());
        zge::remove(&additions, l);
        give_back(addition_pool.get(), l);
    }
}
Component* ComponentHub::find_waiting(uint32_t number) const {
    for (Link* l = additions.first.get(); l; l = l->next.get()) if (Component* const c = static_cast<ComponentLink*>(l)->component.get(); c->number == number) return c;
    return nullptr;
}
Component* ComponentHub::find(uint32_t name, uint32_t number) const {
    if (const ComponentClass* const of = find_class(name)) {
        const auto* const e = find_in<ComponentEntry>(of->entries.get(), number);
        if (e && e->component) return e->component.get();
    }
    return find_waiting(number);
}
Component* ComponentHub::find(uint32_t number) const {
    const port::Temporary<NumberSearch> s;
    s->number = number;
    for_each(classes.get(), {original::kSearchNumber}, &*s);
    return s->entry ? s->entry->component.get() : find_waiting(number);
}
// The visitors lead to any part of the game, so all of this lies on the stack as in the original: see port::call_at_depth.
void ComponentHub::visit_entries(PointerArray* of_class, addr f, void* context) {
    ComponentVisit& v = port::AlignedFrame(4, 8).at<ComponentVisit>(0);
    v = {f, {guest::to_guest(context)}, 1};
    ++walks;
    {
        const port::Deeper inner(32);
        for_each(of_class, {original::kVisitEntry}, &v);
    }
    walk_ended();
}
void ComponentHub::visit(uint32_t name, addr f, void* context) {
    ComponentClass* const of = find_class(name);
    const port::Deeper inner(16);
    if (of) visit_entries(of->entries.get(), f, context);
}
void ComponentHub::visit_all(addr f, void* context) {
    PointerArray& a = *classes;
    if (a.flags & PointerArray::Unsorted) {
        sort_elements(a.items.get(), a.count, 4, original::kByFirstWord);
        a.flags &= uint16_t(~PointerArray::Unsorted);
    }
    {
        const port::Deeper inner(36);
        for_each(&a, {original::kSortClass}, nullptr);
    }
    ComponentVisit& v = port::AlignedFrame(4, 8).at<ComponentVisit>(0);
    v = {f, {guest::to_guest(context)}, 1};
    ++walks;
    {
        const port::Deeper inner(48);
        for_each(&a, {original::kVisitClass}, &v);
    }
    walk_ended();
}
void ComponentHub::send_to(uint32_t name, uint32_t message, void* data) {
    ComponentClass* const of = find_class(name);
    if (!of) return;
    Delivery& d = port::AlignedFrame(4, 4).at<Delivery>(0);
    d = {message, {guest::to_guest(data)}};
    const port::Deeper inner(24);
    visit_entries(of->entries.get(), original::kDeliver, &d);
}
void ComponentHub::send(uint32_t message, void* data) {
    if (sending) {
        auto* const m = take_zeroed<Message>(message_pool);
        m->id = message;
        m->data = {guest::to_guest(data)};
        push_back(&messages, m);
        return;
    }
    sending = 1;
    if (message == for_listeners) {
        const bool drop = may_drop;
        ++walks;
        for (Link* l = listeners.next.get(); l != &listeners;) {
            Component* const c = listener(l);
            l = l->next.get();
            port::call_at_depth(36);
            if (!port::virtual_call<int>(c, Component::Receive, message, data) && drop) leave(c);
        }
        if (drop) may_drop = 0;
        walk_ended();
    } else {
        Delivery& d = port::AlignedFrame(4, 12).at<Delivery>(8);
        d = {message, {guest::to_guest(data)}};
        const port::Deeper inner(32);
        visit_all(original::kDeliver, &d);
    }
    registry->collect();
    sending = 0;
    if (auto* const m = static_cast<Message*>(messages.first.get())) { // it sends the one behind it, and so on
        zge::remove(&messages, m);
        send(m->id, m->data.get());
        give_back(message_pool.get(), m);
    }
}

// ---- registry ------------------------------------------------------------------------------------------------------------------------
ComponentRegistry* ComponentRegistry::create(bool remember) {
    hub.create();
    remembers = remember;
    starts = 1;
    made_pool = remember ? pool(sizeof(ComponentLink), 128) : Ptr<Pool>{};
    clear(&made());
    maker_pool = pool(sizeof(ComponentMaker), 16);
    ended_pool = pool(sizeof(ComponentLink), 16);
    zge::create(&makers, original::kKeyLess, 0);
    clear(&ended);
    hub.registry = ptr_to(this);
    return this;
}
void ComponentRegistry::destroy() {
    for (Ptr<Pool>* const p : {&maker_pool, &made_pool, &ended_pool}) drop_pool(p);
    hub.destroy();
}
void ComponentRegistry::add_class(const char* name, addr create, addr destroy) {
    auto* const m = static_cast<ComponentMaker*>(take(maker_pool.get()));
    m->key = name_hash(0, name);
    std::memset(m->name, 0, sizeof m->name);
    std::strncpy(m->name, name, sizeof m->name - 1);
    m->create = {create};
    m->destroy = {destroy};
    insert(&makers, m);
}
void ComponentRegistry::remove_class(const char* name) {
    if (auto* const m = zge::find<ComponentMaker>(makers, name_hash(0, name))) {
        erase(&makers, m);
        give_back(maker_pool.get(), m);
    }
}
Component* ComponentRegistry::make(uint32_t name_of_class, const char* name, const ComponentSource* source, uint32_t number) {
    const auto* const m = zge::find<ComponentMaker>(makers, name_of_class);
    if (!m) return nullptr;
    Component* const c = m->create.at_depth(20, name, source);
    if (number) c->number = number == ~0u ? ++hub.last_number : number;
    hub.add(c);
    if (starts) port::virtual_call<void>(c, Component::Start);
    return c;
}
void ComponentRegistry::remember(Component* c) {
    if (!remembers || !c) return;
    auto* const l = static_cast<ComponentLink*>(take(made_pool.get()));
    l->component = ptr_to(c);
    push_back(&made(), l);
}
namespace {
ComponentLink* link_of(const List& list, const Component* c) {
    Link* l = list.first.get();
    while (l && static_cast<ComponentLink*>(l)->component.get() != c) l = l->next.get();
    return static_cast<ComponentLink*>(l);
}
} // namespace
void ComponentRegistry::forget(Component* c) {
    ComponentLink* const l = link_of(made(), c);
    if (!l) return;
    zge::remove(&made(), l);
    give_back(made_pool.get(), l);
}
void ComponentRegistry::end(Component* c) {
    if (link_of(ended, c)) return;
    auto* const l = static_cast<ComponentLink*>(take(ended_pool.get()));
    l->component = ptr_to(c);
    push_back(&ended, l);
}
void ComponentRegistry::cancel_end(Component* c, ComponentLink* l) {
    if (!l && !(l = link_of(ended, c))) return;
    zge::remove(&ended, l);
    give_back(ended_pool.get(), l);
}
void ComponentRegistry::collect() {
    while (auto* const l = static_cast<ComponentLink*>(ended.first.get())) {
        Component* const c = l->component.get();
        const auto* const m = zge::find<ComponentMaker>(makers, class_name(c));
        forget(c);
        hub.remove(c);
        m->destroy(c);
        cancel_end(c, l);
    }
}
void ComponentRegistry::end_made() {
    while (auto* const l = static_cast<ComponentLink*>(made().first.get())) {
        end(l->component.get());
        collect();
    }
}
void ComponentRegistry::end_all() {
    hub.visit_all(original::kEndComponent, this);
    collect();
}

// ---- components of a level -----------------------------------------------------------------------------------------------------------
struct Extra { uint32_t unknown_00[2], class_name; };   // what a file adds to an object for the game
struct ModelWithExtra {
    uint32_t unknown_00[36];
    AnyPtr owner;                                       // +90; its name is at +1d4
    uint32_t number;
    uint32_t unknown_98[2];
    Ptr<Extra> extra;
};
struct LightWithExtra { uint32_t unknown_00[4], name; uint32_t unknown_14, class_name; };
namespace {
struct NameRoom { char text[64]; };
// The names of a loaded file lie in one block; the upper 8 bits of a name are the number of the file.
const char* loaded_name(uint32_t name, uint32_t kind) {
    const addr block = ref<addr>(original::kLoadedNames + (name >> 24) * 8 + kind * 4);
    return block ? ptr<char>(block + (name & 0xffffff)) : nullptr;
}
void copy_name(NameRoom* to, const char* from) {
    std::strncpy(to->text, from, sizeof to->text);
    to->text[sizeof to->text - 1] = 0;
}
} // namespace
int make_for_object(GraphicObject* o, ComponentRegistry* r) {
    const addr object = guest::to_guest(o);
    if (const auto extra = ref<Ptr<Extra>>(object + 0x180)) r->remember(r->make(extra->class_name, ptr<char>(object + 0x110), SourceOf(&ComponentSource::object, o)));
    return 1;
}
int make_for_model(ModelWithExtra* m, ComponentRegistry* r) {
    if (!m->extra || !m->owner) return 1;               // without an owner the original crashes
    const char* const name = ptr<char>(m->owner.value + 0x1d4);
    uint32_t number = m->number == name_hash(0, name) ? 0 : m->number;
    if (number && r->hub.find(number)) {                // several models with one name
        struct Room { char text[256]; };
        const port::Temporary<Room> text;
        std::snprintf(text->text, sizeof text->text, "%s_0x%08x", name, guest::to_guest(m));
        number = name_hash(0, text->text);
    }
    r->remember(r->make(m->extra->class_name, name, SourceOf(&ComponentSource::model, m), number));
    return 1;
}
int make_for_light(LightWithExtra* l, ComponentRegistry* r) {
    const port::Temporary<NameRoom> name;
    copy_name(&*name, loaded_name(l->name, 1));
    r->remember(r->make(l->class_name, name->text, SourceOf(&ComponentSource::light, l)));
    return 1;
}
int end_component(Component* c, ComponentRegistry* r) { r->end(c); return 1; }
void ComponentRegistry::make_for_level() {
    original::visit_graphic_objects(original::kMakeForObject, this);
    const Pool* const models = ptr<Pool>(ref<addr>(original::kEmitters));
    for (Link* l = models ? models->used.first.get() : nullptr; l;) {
        Link* const next = l->next.get();
        make_for_model(reinterpret_cast<ModelWithExtra*>(static_cast<PoolLink*>(l) + 1), this);
        l = next;
    }
    for (addr l = ref<addr>(original::kLightsWithExtra); l; l = ref<addr>(l)) make_for_light(ptr<LightWithExtra>(l), this);
    const port::Temporary<List> bodies;
    collect_objects(&*bodies, 0, 0);
    for (Link* l = bodies->first.get(); l; l = l->next.get()) {
        ScenePoint* const b = static_cast<ScenePointItem*>(l)->point.get();
        const uint32_t name_of_class = b->class_name;
        const port::Temporary<NameRoom> name;
        copy_name(&*name, loaded_name(b->label, 0));
        remember(make(name_of_class, name->text, SourceOf(&ComponentSource::emitter, b)));
    }
    forget_objects(&*bodies);
}
} // namespace xmn::zge
