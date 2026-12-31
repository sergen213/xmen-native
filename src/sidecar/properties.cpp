#include "sidecar/properties.h"
#include "sidecar/ui.h"
#include "zge/memory.h"

namespace xmn::sidecar {
namespace {
constexpr Place kFreeTreeRoot{0x7f6f9c, 0x32}, kNewFolder{0x7f6fac, 0x49}, kNewText{0x7f6fbc, 0x4c}, kNewNumber{0x7f6fcc, 0x4f}, kNewDecimal{0x7f6fdc, 0x52},
    kLoadedFolder{0x7f6fec, 0x8c}, kLoadedText{0x7f6ffc, 0x90}, kLoadedNumber{0x7f701c, 0xa5}, kLoadedDecimal{0x7f702c, 0xb1}, kTextlessValue{0x7f700c, 0x9e},
    kRemovedValue{0x7f703c, 0x178}, kValueText{0x7f70f0, 0xd1}, kOldValueText{0x7f70f0, 0xd6}, kNewValueText{0x7f70f0, 0xd7}, kChildValue{0x7f70f0, 0x76};
uint8_t& popup_closes() { return guest::ref<uint8_t>(0x9b47e0); } // while it closes, only one element hears of the mouse button
constexpr const char* kMouseButton = "Mouse/LeftButtonPressed";
constexpr const char* kClosePopup = "Application/Triggers/ClosePopup";

template <class T> T* make(const Place& place, T* (T::*construct)()) {
    auto* const made = static_cast<T*>(take(sizeof(T), place));
    return made ? (made->*construct)() : nullptr;
}
// A new property of this kind, or nothing for another one.
bool make_of_kind(int32_t kind, const Place (&places)[4], Property** made) {
    switch (kind) {
    case Property::Folder: *made = make(places[0], &Property::construct_folder); return true;
    case Property::Text: *made = make(places[1], &TextProperty::construct); return true;
    case Property::Number: *made = make(places[2], &NumberProperty::construct); return true;
    case Property::Decimal: *made = make(places[3], &DecimalProperty::construct); return true;
    default: return false;
    }
}

// Calls every listener of a set, in order. A listener may change the set; the next one is looked for after the call.
template <class Call> void for_listeners(const Set<addr>& set, Call call) {
    for (Ptr<Set<addr>::Node> n = zge::ptr_to(leftmost(set.root.get())); n; step(&n)) call(guest::ptr<PropertyListener>(n->key));
}
uint32_t children_of(const Property* p) {
    const auto* const root = p->children.root.get();
    return root ? subtree_size(root) : 0;
}
template <class T> T* delete_property(T* p, uint32_t flags) {
    p->destruct();
    if (flags & 1) zge::operator_delete(p);
    return p;
}
} // namespace

Property* Property::construct_folder() {
    table = kFolderTable;
    kind = Folder;
    children = {kChildrenTable, {}};
    elements = {kElementsTable, {}};
    listeners = {kListenersTable, {}};
    parent = {};
    ordinal = 0;
    return this;
}
TextProperty* TextProperty::construct() {
    construct_folder();
    kind = Text;
    table = kTextTable;
    text = {};
    length = 0;
    return this;
}
NumberProperty* NumberProperty::construct() {
    construct_folder();
    kind = Number;
    table = kNumberTable;
    value = 0;
    return this;
}
DecimalProperty* DecimalProperty::construct() {
    construct_folder();
    kind = Decimal;
    table = kDecimalTable;
    value = 0;
    return this;
}

void Property::destruct_folder() {
    table = kFolderTable;
    for (Ptr<Set<addr>::Node> n = zge::ptr_to(leftmost(elements.root.get())); n; step(&n)) port::virtual_call<void>(guest::ptr<Element>(n->key), Element::Unwatch, this);
    for (Ptr<Children::Node> n = zge::ptr_to(leftmost(children.root.get())); n; step(&n)) {
        port::virtual_call<void>(n->value.get(), Delete, 0u);
        release(n->value.get(), kChildValue);
    }
    listeners.table = kListenersTable;
    if (listeners.root) release_subtree(listeners.root.get());
    listeners.root = {};
    elements.table = kElementsTable;
    if (elements.root) release_subtree(elements.root.get());
    elements.root = {};
    children.table = kChildrenTable;
    if (children.root) release_subtree(children.root.get());
    children.root = {};
    table = kInterfaceTable;
}
void TextProperty::destruct() {
    table = kTextTable;
    if (text) release(text.get(), kValueText);
    destruct_folder();
}
void NumberProperty::destruct() {
    table = kNumberTable;
    destruct_folder();
}
void DecimalProperty::destruct() {
    table = kDecimalTable;
    destruct_folder();
}
Property* delete_folder(Property* p, uint32_t flags) {
    p->destruct_folder();
    if (flags & 1) zge::operator_delete(p);
    return p;
}
TextProperty* delete_text(TextProperty* p, uint32_t flags) { return delete_property(p, flags); }
DecimalProperty* delete_decimal(DecimalProperty* p, uint32_t flags) { return delete_property(p, flags); }
NumberProperty* delete_number(NumberProperty* p, uint32_t flags) { return delete_property(p, flags); }

void Property::remove_element(Element* e) {
    const addr key = guest::to_guest(e);
    Ptr<Set<addr>::Node> n = zge::ptr_to(elements.find(key));
    erase_node(&elements.root, &n);
}

void TextProperty::set_text(const char16_t* from, uint32_t count) {
    if (text) release(text.get(), kOldValueText);
    const uint32_t bytes = count * 2 + 2;
    text = {guest::to_guest(take(bytes, kNewValueText))};
    for (uint32_t i = 0; i < bytes; ++i) reinterpret_cast<uint8_t*>(text.get())[i] = reinterpret_cast<const uint8_t*>(from)[i];
    length = count;
}

PropertyTree* PropertyTree::construct() {
    table = kTable;
    root = {};
    listeners = {Property::kListenersTable, {}};
    mounted = {};
    texts = {};
    return this;
}

void PropertyTree::destruct() {
    table = kTable;
    if (Property* const p = root.get()) {
        port::virtual_call<void>(p, Property::Delete, 0u);
        release(root.get(), kFreeTreeRoot);
    }
    mounted.destroy();
    listeners.table = Property::kListenersTable;
    if (listeners.root) release_subtree(listeners.root.get());
    listeners.root = {};
    table = kInterfaceTable;
}

Property* PropertyTree::find_below(const char* path, Property* folder) {
    Property* at = folder;
    while (*path) {
        char segment[0x400]{};
        for (uint32_t i = 0; *path && *path != '/' && i + 1 < sizeof segment; ++i) segment[i] = *path++;
        String name{};
        name.assign(segment);
        const auto* const n = search_name(at->children.root.get(), name.text.get());
        name.destroy();
        if (!n) return nullptr;
        if (!*path) return n->value.get();
        ++path;
        at = n->value.get();
    }
    return at;
}

Property* PropertyTree::find(const char* path) {
    if (!*path) return root.get();
    for (const auto* m = mounted.last.get(); m; m = m->previous.get())
        if (Property* const p = guest::ptr<PropertyTree>(m->value)->find(path)) return p;
    return find_below(path, root.get());
}

int32_t PropertyTree::kind_of(const char* path, int32_t* kind) {
    const Property* const p = find(path);
    if (!p) return 0;
    *kind = p->kind;
    return 1;
}

int32_t PropertyTree::count_children(const char* path, uint32_t* count) {
    const Property* const p = find(path);
    if (!p) return 0;
    *count = children_of(p);
    return 1;
}

const char* PropertyTree::name_of_child(const char* path, uint32_t ordinal) {
    Property* const p = find(path);
    if (!p || ordinal >= children_of(p)) return nullptr;
    Ptr<Property::Children::Node> n = zge::ptr_to(leftmost(p->children.root.get()));
    while (n && n->value->ordinal != ordinal) step(&n);
    return n->key.c_str();
}

int32_t PropertyTree::notify(const char* path, Property* p, uint32_t change) {
    if (!std::strcmp(path, kMouseButton)) popup_closes() = 0;
    if (!std::strcmp(path, kClosePopup)) popup_closes() = 1;
    if (!p->elements.root) return 1;
    port::Temporary<ElementEvent> event;
    event->code = ElementEvent::PropertyChanged;
    event->bytes = 0x10;
    event->property = {{guest::to_guest(path)}, change};
    Set<addr>::Node* n = leftmost(p->elements.root.get());
    while (n) {
        Ptr<Set<addr>::Node> next = zge::ptr_to(n);
        step(&next);
        port::virtual_call<bool>(guest::ptr<Element>(n->key), Element::Send, &*event);
        if (popup_closes() && !std::strcmp(path, kMouseButton)) break;
        n = next.get();
    }
    return 1;
}

int32_t PropertyTree::add(const char* path, const char* name, int32_t kind) {
    Property* const folder = find(path);
    if (!folder) return 0;
    {
        String wanted{};
        wanted.assign(name);
        const bool there = search_name(folder->children.root.get(), wanted.text.get()) != nullptr;
        wanted.destroy();
        if (there) return 0;
    }
    const Place places[4] = {kNewFolder, kNewText, kNewNumber, kNewDecimal};
    Property* made = nullptr;
    if (!make_of_kind(kind, places, &made)) return 0;
    made->ordinal = children_of(folder);
    String key{};
    key.assign(name);
    *entry_of(&folder->children, key) = zge::ptr_to(made);
    key.destroy();
    made->parent = zge::ptr_to(folder);
    const auto added = [&](PropertyListener* l) { port::virtual_call<void>(l, PropertyListener::Added, path, name, kind); };
    for_listeners(listeners, added);
    for_listeners(folder->listeners, added);
    String full{};
    full.assign(path);
    String last{};
    last.assign(name);
    full.append(last);
    last.destroy();
    const int32_t result = notify(full.c_str(), folder, 1);
    full.destroy();
    return result;
}

int32_t PropertyTree::remove(const char* path) {
    Property* const p = find(path);
    if (!p || !p->parent) return 0;
    Property::Children* const siblings = &p->parent->children;
    Ptr<Property::Children::Node> n = zge::ptr_to(leftmost(siblings->root.get()));
    while (n && n->value.get() != p) step(&n);
    if (!n) return 0;
    erase_node(&siblings->root, &n);
    for (Ptr<Property::Children::Node> other = zge::ptr_to(leftmost(p->parent->children.root.get())); other; step(&other))
        if (Property* const sibling = other->value.get(); sibling->ordinal > p->ordinal) --sibling->ordinal;
    const auto removed = [&](PropertyListener* l) { port::virtual_call<void>(l, PropertyListener::Removed, path); };
    for_listeners(listeners, removed);
    for_listeners(p->listeners, removed);
    const int32_t result = notify(path, p->parent.get(), 2);
    port::virtual_call<void>(p, Property::Delete, 0u);
    release(p, kRemovedValue);
    return result;
}

int32_t PropertyTree::set_number(const char* path, int32_t value) {
    Property* const p = find(path);
    if (!p || p->kind != Property::Number) return 0;
    auto* const number = static_cast<NumberProperty*>(p);
    if (value == number->value) return 1;
    number->value = value;
    const auto changed = [&](PropertyListener* l) { port::virtual_call<void>(l, PropertyListener::NumberChanged, path, value); };
    for_listeners(listeners, changed);
    for_listeners(p->listeners, changed);
    return notify(path, p, 0);
}

int32_t PropertyTree::set_decimal(const char* path, float value) {
    Property* const p = find(path);
    if (!p || p->kind != Property::Decimal) return 0;
    auto* const own = static_cast<DecimalProperty*>(p);
    if (value == own->value) return 1;
    own->value = value;
    const auto changed = [&](PropertyListener* l) { port::virtual_call<void>(l, PropertyListener::DecimalChanged, path, value); };
    for_listeners(listeners, changed);
    for_listeners(p->listeners, changed);
    return notify(path, p, 0);
}

int32_t PropertyTree::set_text(const char* path, const char16_t* text, uint32_t length) {
    Property* const p = find(path);
    if (!p || p->kind != Property::Text) return 0;
    auto* const own = static_cast<TextProperty*>(p);
    // Compared as bytes: the first 0 byte of a character ends it.
    if (length == own->length && !std::strcmp(reinterpret_cast<const char*>(text), reinterpret_cast<const char*>(own->text.get()))) return 1;
    own->set_text(text, length);
    const auto changed = [&](PropertyListener* l) { port::virtual_call<void>(l, PropertyListener::TextChanged, path, text, length); };
    for_listeners(listeners, changed);
    for_listeners(p->listeners, changed);
    return notify(path, p, 0);
}

int32_t PropertyTree::number(const char* path, int32_t* value) {
    const Property* const p = find(path);
    if (!p || p->kind != Property::Number) return 0;
    *value = static_cast<const NumberProperty*>(p)->value;
    return 1;
}

int32_t PropertyTree::decimal(const char* path, float* value) {
    const Property* const p = find(path);
    if (!p || p->kind != Property::Decimal) return 0;
    *value = static_cast<const DecimalProperty*>(p)->value;
    return 1;
}

int32_t PropertyTree::text(const char* path, char16_t* to, uint32_t* room) {
    if (!*room) return 0;
    --*room;
    const Property* const p = find(path);
    if (!p || p->kind != Property::Text) return 0;
    const auto* const own = static_cast<const TextProperty*>(p);
    if (own->length < *room) *room = own->length;
    for (uint32_t i = 0; i < *room * 2; ++i) reinterpret_cast<uint8_t*>(to)[i] = reinterpret_cast<const uint8_t*>(own->text.get())[i];
    to[*room] = 0;
    return 1;
}

int32_t PropertyTree::listen(const char* path, PropertyListener* l) {
    Set<addr>* set = &listeners;
    if (path) {
        Property* const p = find(path);
        if (!p) return 0;
        set = &p->listeners;
    }
    const addr key = guest::to_guest(l);
    if (set->find(key)) return 0;
    insert_key(set, &key);
    return 1;
}

int32_t PropertyTree::unlisten(const char* path, PropertyListener* l) {
    Set<addr>* set = &listeners;
    if (path) {
        Property* const p = find(path);
        if (!p) return 0;
        set = &p->listeners;
    }
    const addr key = guest::to_guest(l);
    const Ptr<Set<addr>::Node> n = zge::ptr_to(set->find(key));
    if (!n) return 0;
    erase_node(&set->root, &n);
    return 1;
}

int32_t PropertyTree::attach(const char* path, Element* e) {
    Property* const p = find(path);
    if (!p) return 0;
    const addr key = guest::to_guest(e);
    if (p->elements.find(key)) return 0;
    insert_key(&p->elements, &key);
    port::virtual_call<void>(e, Element::Watch, p);
    return 1;
}

int32_t PropertyTree::detach(const char* path, Element* e) {
    Property* const p = find(path);
    if (!p) return 0;
    const addr key = guest::to_guest(e);
    Ptr<Set<addr>::Node> n = zge::ptr_to(p->elements.find(key));
    if (!n) return 0;
    erase_node(&p->elements.root, &n);
    port::virtual_call<void>(e, Element::Unwatch, p);
    return 1;
}

int32_t PropertyTree::mount(addr tree) {
    for (const auto* m = mounted.first.get(); m; m = m->next.get())
        if (m->value == tree) return 0;
    Ptr<ValueList<addr>::Node> made{};
    mounted.push_back(&made, &tree);
    return 1;
}

int32_t PropertyTree::unmount(addr tree) {
    auto* n = mounted.first.get();
    while (n && n->value != tree) n = n->next.get();
    if (!n) return 0;
    (n->next ? n->next->previous : mounted.last) = n->previous;
    (n->previous ? n->previous->next : mounted.first) = n->next;
    release(n, kOldObject);
    return 1;
}

int32_t PropertyTree::load(const uint8_t* package_data, uint32_t folder_number, Ptr<Property>* made) {
    // The data is a header of places, then tables of places: of the folders and values, and of their names.
    const addr base = guest::to_guest(package_data);
    const auto word = [](addr at) { return guest::ref<uint32_t>(at); };
    const auto entry = [&](uint32_t header_word, uint32_t i) {
        const addr list = base + word(base + header_word * 4) + 8;
        return list + 4 + word(list + 4 + i * 4);
    };
    const addr node = entry(0, folder_number);
    const auto field = [&](uint32_t which) { return node + word(node + which * 4) + 0x14; };
    const int32_t kind = guest::ref<int16_t>(field(1));
    const Place places[4] = {kLoadedFolder, kLoadedText, kLoadedNumber, kLoadedDecimal};
    Property* p = nullptr;
    if (!make_of_kind(kind, places, &p)) return 0;
    *made = zge::ptr_to(p);
    if (kind == Property::Text) {
        const addr text = guest::to_guest(texts->text_of(int32_t(word(field(3)))));
        if (!text) {
            port::virtual_call<void>(made->get(), Property::Delete, 0u);
            release(made->get(), kTextlessValue);
            return 0;
        }
        static_cast<TextProperty*>(made->get())->set_text(guest::ptr<const char16_t>(text + word(text + 4) + 8), word(text + word(text) + 8));
    } else if (kind == Property::Number) {
        static_cast<NumberProperty*>(p)->value = int32_t(word(field(3)));
    } else if (kind == Property::Decimal) {
        static_cast<DecimalProperty*>(p)->value = guest::ref<float>(field(3));
    }
    const auto count = [&] { return uint32_t(guest::ref<uint16_t>(field(2))); };
    for (uint32_t i = 0; i < count(); ++i) {
        Ptr<Property> child{};
        const auto child_number = [&] { return word(field(4) + i * 4); };
        if (load(package_data, child_number(), &child) != 1) return 0;
        const addr data = entry(0, child_number());
        const addr name_entry = entry(1, word(data + word(data) + 0x14));
        const char* const name = guest::ptr<const char>(name_entry + word(name_entry) + 4);
        child->ordinal = children_of(made->get());
        String key{};
        key.assign(name);
        *entry_of(&(*made)->children, key) = child;
        key.destroy();
        child->parent = *made;
    }
    return 1;
}

int32_t PropertyTree::load_from(UserInterface* texts_of, void* resource) {
    texts = zge::ptr_to(texts_of);
    const uint8_t* const data = port::virtual_call<const uint8_t*>(resource, 6u); // Resource::Data
    return load(data, 0, &root);
}
} // namespace xmn::sidecar
