#include "sidecar/element.h"
#include "sidecar/original.h"

namespace xmn::sidecar {
namespace {
constexpr addr kCreatedName = 0x7f6de8, kDestructName = 0x7f6e00, kDestructCountName = 0x7f6e14, kCreateName = 0x7f6e4c, kDrawName = 0x7f6ed0, kSendName = 0x7f6ee8,
    kDuplicateText = 0x7f6ea4;
constexpr Place kBehaviorsAtEnd{0x7f6e2c, 0x51}, kBlockAtEnd{0x7f6e3c, 0x5a}, kNewBehaviors{0x7f6e64, 0x6e}, kNewBlock{0x7f6e74, 0x7b}, kBlockUnused{0x7f6e84, 0x8b},
    kBlockTwice{0x7f6e94, 0x9a};

bool hear(ElementBehavior* b, Element* e, ElementEvent* event) { return port::virtual_call<bool>(b, ElementBehavior::Hear, e, event); }

// The block of the package that describes an element, or one of its behaviors, is a list of places counted from its end.
uint32_t word(const uint8_t* data, uint32_t at) { return guest::ref<uint32_t>(guest::to_guest(data) + at); }
const uint8_t* part(const uint8_t* data, uint32_t number, uint32_t header) { return data + word(data, number * 4) + header; }

void tell_all(Element* e, ElementEvent* event) {
    for (uint32_t i = 0; i < e->behavior_count; ++i) hear(e->behaviors.get()[i].get(), e, event);
}
} // namespace

Element* Element::construct(Element* in, uint32_t element_id, bool is_detached) {
    table = kTable;
    behavior_count = 0;
    behaviors = {};
    data = {kDataTable, {}};
    children = {};
    ui = {};
    parent = zge::ptr_to(in);
    id = element_id;
    is_visible = 1;
    is_created = 0;
    watched = {kWatchedTable, {}};
    if (!is_detached && in) {
        index = in->children.count;
        in->children.push_back(zge::ptr_to(this));
    } else {
        index = 0;
    }
    original::count(kCreatedName, 1);
    return this;
}

void Element::destruct() {
    table = kTable;
    {
        original::Timer timer;
        timer.start(kDestructName);
        original::count(kDestructCountName, -1);
        for (uint32_t i = 0; i < behavior_count; ++i) port::virtual_call<void>(behaviors.get()[i].get(), ElementBehavior::Release);
        release(behaviors.get(), kBehaviorsAtEnd);
        for (Ptr<decltype(data)::Node> n = zge::ptr_to(leftmost(data.root.get())); n; step(&n))
            if (n->value) release(n->value.get(), kBlockAtEnd);
        timer.stop();
    }
    watched.table = kWatchedTable;
    if (watched.root) release_subtree(watched.root.get());
    watched.root = {};
    if (children.items) release(children.items.get(), kOldObject);
    children = {};
    data.table = kDataTable;
    if (data.root) release_subtree(data.root.get());
    data.root = {};
    table = kInterfaceTable;
}

int32_t Element::create(UserInterface* owner_of, const uint8_t* element_data) {
    ui = zge::ptr_to(owner_of);
    if (!port::virtual_call<Element*>(owner_of, UserInterface::Root)) owner_of->root = zge::ptr_to(this);
    original::Timer timer;
    timer.start(kCreateName);
    behavior_count = 0;
    const auto behaviors_of = [&] { return part(element_data, 2, 0xc); }; // count, then the places of the descriptions
    behaviors = {guest::to_guest(take(word(behaviors_of(), 0) * 4, kNewBehaviors))};
    for (uint32_t i = 0; i < word(behaviors_of(), 0); ++i) {
        const uint8_t* const entry = behaviors_of() + 4 + word(behaviors_of(), 4 + i * 4);
        const auto block_bytes = [&] { return word(part(entry, 2, 0xc), 0); };
        uint8_t* block = nullptr;
        if (block_bytes()) {
            block = static_cast<uint8_t*>(take(block_bytes(), kNewBlock));
            if (!block) {
                timer.stop();
                return 0;
            }
            for (uint32_t k = 0; k < block_bytes(); ++k) block[k] = part(entry, 1, 0xc)[k];
        }
        const auto kind = [&] { return word(part(entry, 0, 0xc), 0); };
        ElementBehavior* const made = original::create_behavior(ui.get(), kind(), entry, block);
        if (!made) {
            if (block) release(block, kBlockUnused);
            timer.stop();
            return 0;
        }
        behaviors.get()[behavior_count] = zge::ptr_to(made);
        ++behavior_count;
        const uint32_t number = kind();
        if (data.find(number)) {
            if (block) release(block, kBlockTwice);
            void* const log = original::kLog();
            const addr warn = guest::ref<addr>(guest::ref<addr>(guest::to_guest(log)) + original::Warning * 4);
            const uint32_t own_id = port::virtual_call<uint32_t>(this, Element::Id);
            port::Original<void(void*, const char*, uint32_t)>::call(warn, port::Convention::Cdecl, log, guest::ptr<const char>(kDuplicateText), own_id);
        } else {
            *entry_of(&data, number) = zge::ptr_to(block);
        }
    }
    is_created = 1;
    {
        port::Temporary<ElementEvent> event;
        event->code = ElementEvent::Created;
        event->bytes = 0xc;
        event->element = zge::ptr_to(this);
        tell_all(this, &*event);
    }
    timer.pause();                                          // the children count for themselves
    const auto child_count_of = [&] { return word(part(element_data, 0, 0xc), 0); };
    if (child_count_of()) children.reserve(child_count_of());
    for (uint32_t i = 0; i < child_count_of(); ++i)
        if (!original::create_element(owner_of, this, word(part(element_data, 1, 0xc), i * 4), 0u)) {
            timer.stop();
            return 0;
        }
    timer.resume();
    {
        port::Temporary<ElementEvent> event;
        event->code = ElementEvent::Loaded;
        event->bytes = 8;
        tell_all(this, &*event);
    }
    timer.stop();
    return 1;
}

void Element::destroy() {
    while (port::virtual_call<uint32_t>(this, ChildCount)) port::virtual_call<void>(port::virtual_call<Element*>(this, Child, 0u), Destroy);
    {
        port::Temporary<ElementEvent> event;
        event->code = ElementEvent::Destroy;
        event->bytes = 8;
        tell_all(this, &*event);
    }
    for (Ptr<decltype(watched)::Node> n = zge::ptr_to(leftmost(watched.root.get())); n; step(&n))
        port::virtual_call<void>(guest::ptr<Property>(n->key), Property::RemoveElement, this);
    if (Element* const in = parent.get(); in && port::virtual_call<Element*>(ui.get(), UserInterface::Root) != this) {
        Ptr<Element>* const first = in->children.begin();
        if (in->children.count) {
            Ptr<Ptr<Element>> at = zge::ptr_to(first);
            const addr end = guest::to_guest(first + in->children.count);
            while (at->value != guest::to_guest(this)) {
                at.value += 4;
                if (at.value == end) break;
            }
            if (at.value != end) {
                parent = {};
                in->children.erase(&at);
            }
        }
    }
    original::discard_element(ui.get(), this);
    is_created = 0;
}

void Element::draw() {
    if (!is_visible) return;
    original::Timer timer;
    timer.start(kDrawName);
    port::Temporary<ElementEvent> event;
    event->code = ElementEvent::Draw;
    event->bytes = 8;
    bool handled = false;
    for (uint32_t i = 0; i < behavior_count && !handled; ++i) handled = hear(behaviors.get()[i].get(), this, &*event);
    if (!handled) {
        timer.stop();                                       // the original stops it once more below
        for (uint32_t i = 0; i < children.count; ++i) port::virtual_call<void>(children.items.get()[i].get(), Draw);
    }
    timer.stop();
}

bool Element::send(ElementEvent* event) {
    original::count(kSendName, 1);
    if (event->code == ElementEvent::Destroy) {
        port::virtual_call<void>(this, Destroy);
        return true;
    }
    if (event->code == ElementEvent::MoveInParent) {
        Element* const in = port::virtual_call<Element*>(this, Parent);
        const int32_t places = event->places;
        const auto to = int32_t(uint32_t(places) + index);
        if (!places || to < 0 || to >= int32_t(in->children.count)) return true;
        const auto items = [&] { return in->children.items.get(); };
        if (to > int32_t(index)) {
            for (uint32_t i = index; i < uint32_t(to); ++i) {
                items()[i] = items()[i + 1];
                items()[i]->index = i;
            }
        } else {
            // Kept as in the original: going back, every place up to the old one gets the element that was at the new one.
            for (uint32_t i = uint32_t(to) + 1; i <= index; ++i) {
                items()[i] = items()[i - 1];
                items()[i]->index = i;
            }
        }
        items()[to] = zge::ptr_to(this);
        index = uint32_t(to);
        return true;
    }
    for (uint32_t i = 0; i < behavior_count; ++i)
        if (hear(behaviors.get()[i].get(), this, event)) return true;
    for (uint32_t i = 0; i < children.count; ++i)
        if (port::virtual_call<bool>(children.items.get()[i].get(), Send, event)) return true;
    return false;
}

void Element::post(ElementEvent* event) { original::post_event(ui.get(), this, event); }
Element* Element::create_child(uint32_t child_id) { return original::create_element(ui.get(), this, child_id, 0u); }
Element* Element::child(uint32_t at) const { return at < children.count ? children.items.get()[at].get() : nullptr; }

Element* Element::child_by_id(uint32_t child_id) {
    for (uint32_t i = 0; i < children.count; ++i) {
        Element* const c = children.items.get()[i].get();
        if (port::virtual_call<uint32_t>(c, Id) == child_id) return children.items.get()[i].get();
    }
    return nullptr;
}

void* Element::follow(const ElementPath* path) {
    void* at = this;
    for (uint32_t i = 0; i < path->count; ++i) {
        const int32_t s = path->steps[i];
        at = s < 0 ? port::virtual_call<void*>(at, ChildById, uint32_t(-1 - s)) : port::virtual_call<void*>(at, Child, uint32_t(s));
        if (!at) break;
    }
    return at;
}

uint8_t* Element::data_of(uint32_t number) const {
    const auto* const n = data.find(number);
    return n ? n->value.get() : nullptr;
}

int32_t Element::watch(addr property) {
    if (watched.find(property)) return 0;
    insert_key(&watched, &property);
    return 1;
}

int32_t Element::unwatch(addr property) {
    Ptr<decltype(watched)::Node> n = zge::ptr_to(watched.find(property));
    if (!n) return 0;
    erase_node(&watched.root, &n);
    return 1;
}
} // namespace xmn::sidecar
