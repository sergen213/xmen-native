#include "sidecar/ui.h"
#include "sidecar/package.h"
#include "sidecar/runtime.h"
#include "sidecar/services.h"
#include "sidecar/element.h"
#include "zge/text.h"
#include "zge/memory.h"

namespace xmn::sidecar {
namespace {
constexpr Place kNewElement{0x7f68ac, 0x66}, kElementFailed{0x7f68bc, 0x6a}, kNewEvent{0x7f6998, 0xfe}, kOldEvent{0x7f69bc, 0x11d}, kOldElement{0x7f69e8, 0x137},
    kOldInterface{0x7f6aa0, 0x74};
constexpr addr kNoParent = 0x7f6904 /* "failed to mount parent UI" */, kNoFactory = 0x7f6920 /* the kind's name in hex */;

// A block of texts: the number of the first one, then the places of the texts.
const uint8_t* text_in(const uint8_t* block, int32_t number) {
    const int32_t at = number - int32_t(word(part(block, 0, 8), 0));
    const uint8_t* const texts = part(block, 1, 8);
    if (at < 0 || at >= int32_t(word(texts, 0))) return nullptr;
    return part(texts, uint32_t(at) + 1, 4);
}
} // namespace

UserInterface* UserInterface::construct() {
    table = kTable;
    timer_listener_table = kTimerListenerTable;
    picture = {};
    root = {};
    strings = {};
    context = 0;
    data = {};
    timers.construct();
    discarded = {};
    values.construct();
    posted = {};
    mounted = {};
    is_ticked = 1;
    return this;
}
void UserInterface::destruct() {
    table = kTable;
    timer_listener_table = kTimerListenerTable;
    if (root) {
        root->destroy();
        root = {};
    }
    while (mounted.first) unmount(guest::ptr<UserInterface>(mounted.first->value));
    collect_garbage();
    if (picture) picture->remove_user();
    if (strings) strings->remove_user();
    runtime()->ticker.remove_listener(guest::to_guest(&timer_listener_table));
    runtime()->remove_ui(this);
    mounted.destroy();
    posted.destroy();
    values.destruct();
    discarded.destroy();
    timers.destruct();
    timer_listener_table = kDeadListenerTable;
    table = kInterfaceTable;
}
void UserInterface::release_self() {
    destruct();
    release(this, kOldInterface);
}

int32_t UserInterface::initialize(addr of_context, Resource* from, Element* parent) {
    context = of_context;
    picture = zge::ptr_to(from);
    from->add_user();
    data = zge::ptr_to(from->data());
    // The picture's block: 2 its texts, 3 its values, 4 how many kinds of behaviors, 5 the kinds, 6 the descriptions of the elements.
    const auto part_of_picture = [&](uint32_t number) { return static_cast<Resource*>(picture->part(word(part(data.get(), number, 0x1c), 0))); };
    Resource* const texts = part_of_picture(2);
    set_strings(texts);
    texts->remove_user();
    Resource* const named = part_of_picture(3);
    if (values.load_from(this, named) != 1) {
        named->remove_user();
        return 0;
    }
    named->remove_user();
    if (parent && mount(parent->owner()) != 1) {
        log_message(Log::Error, guest::ptr<const char>(kNoParent));
        return 0;
    }
    for (uint32_t i = 0; i < word(part(data.get(), 4, 0x1c), 0); ++i) {
        // A kind: its name as a GUID, then room for its factory.
        const auto entry = [&] { return const_cast<uint8_t*>(part(data.get(), 5, 0x1c)) + i * 20; };
        const addr factory = runtime()->factory_of(reinterpret_cast<const Guid*>(entry()));
        if (!factory) {
            const uint8_t* const b = entry();
            log_message(Log::Warning, guest::ptr<const char>(kNoFactory), uint32_t(b[0]), uint32_t(b[1]), uint32_t(b[2]), uint32_t(b[3]), uint32_t(b[4]), uint32_t(b[5]),
                uint32_t(b[6]), uint32_t(b[7]), uint32_t(b[8]), uint32_t(b[9]), uint32_t(b[10]), uint32_t(b[11]), uint32_t(b[12]), uint32_t(b[13]), uint32_t(b[14]), uint32_t(b[15]));
        }
        *reinterpret_cast<addr*>(entry() + 0x10) = factory;
    }
    create_element(parent, 0, 1);
    if (!root) return 0;
    runtime()->ticker.add_listener(guest::to_guest(&timer_listener_table));
    return 1;
}

int32_t UserInterface::set_strings(Resource* to) {
    if (strings) strings->remove_user();
    strings = zge::ptr_to(to);
    to->add_user();
    return 1;
}
const uint8_t* UserInterface::text_of(int32_t number) const {
    for (auto* n = mounted.last.get(); n; n = n->previous.get())
        if (const uint8_t* const text = text_in(guest::ptr<UserInterface>(n->value)->strings->data(), number)) return text;
    return text_in(strings->data(), number);
}
Resource* UserInterface::resource_of(uint32_t at) const { return static_cast<Resource*>(picture->part(at)); }

int32_t UserInterface::mount(UserInterface* other) {
    const addr seen = guest::to_guest(other);
    for (auto* n = mounted.first.get(); n; n = n->next.get())
        if (n->value == seen) return 0;
    values.mount(guest::to_guest(&other->values));
    Ptr<decltype(mounted)::Node> made{};
    mounted.push_back(&made, &seen);
    return 1;
}
int32_t UserInterface::unmount(UserInterface* other) {
    const addr seen = guest::to_guest(other);
    auto* n = mounted.first.get();
    while (n && n->value != seen) n = n->next.get();
    if (!n) return 0;
    values.unmount(guest::to_guest(&guest::ptr<UserInterface>(n->value)->values));
    (n->next ? n->next->previous : mounted.last) = n->previous;
    (n->previous ? n->previous->next : mounted.first) = n->next;
    release(n, kOldObject);
    return 1;
}
int32_t UserInterface::forget_packages() { return package_manager()->forget_unused(); }

Element* UserInterface::create_element(Element* in, uint32_t id, uint32_t is_detached) {
    const uint8_t* const descriptions = part(data.get(), 6, 0x1c);
    if (id >= word(descriptions, 0)) return nullptr;
    auto* const room = static_cast<Element*>(take(sizeof(Element), kNewElement));
    Element* const made = room->construct(in, id, is_detached != 0); // the original does not ask either
    if (!made->create(this, part(part(data.get(), 6, 0x1c), id + 1, 4))) {
        made->destruct();
        release(made, kElementFailed);
        return nullptr;
    }
    return made;
}
ElementBehavior* UserInterface::create_behavior(uint32_t kind, const uint8_t* entry, uint8_t* block) {
    if (kind >= word(part(data.get(), 4, 0x1c), 0)) return nullptr;
    const addr factory = word(part(data.get(), 5, 0x1c), kind * 20 + 0x10);
    return port::virtual_call<ElementBehavior*>(guest::ptr(factory), 2 /* Create */, entry, block);
}

void UserInterface::post(Element* e, const ElementEvent* event) {
    auto* const copy = static_cast<uint8_t*>(take(event->bytes, kNewEvent));
    for (uint32_t i = 0; i < event->bytes; ++i) copy[i] = reinterpret_cast<const uint8_t*>(event)[i];
    const PostedEvent kept{zge::ptr_to(e), zge::ptr_to(reinterpret_cast<ElementEvent*>(copy))};
    Ptr<decltype(posted)::Node> made{};
    posted.push_back(&made, &kept);
}
void UserInterface::tick(addr, float seconds, float) {
    timers.tick(seconds);
    while (auto* const n = posted.first.get()) {
        Element* const e = n->value.element.get();
        ElementEvent* const event = n->value.event.get();
        (n->next ? n->next->previous : posted.last) = n->previous;
        (n->previous ? n->previous->next : posted.first) = n->next;
        release(n, kOldObject);
        if (e->created()) e->send(event);
        release(event, kOldEvent);
    }
    collect_garbage();
}
void UserInterface::discard(Element* e) {
    if (e == root.get()) root = {};
    const addr gone = guest::to_guest(e);
    Ptr<decltype(discarded)::Node> made{};
    discarded.push_back(&made, &gone);
}
int32_t UserInterface::collect_garbage() {
    for (auto* n = discarded.first.get(); n; n = n->next.get()) {
        guest::ptr<Element>(n->value)->destruct();
        release(guest::ptr(n->value), kOldElement);
    }
    discarded.destroy();
    return 1;
}

Resource* UserInterface::picture_of() {
    port::virtual_call<void>(picture.get(), Resource::AddUser);
    return picture.get();
}

void UserInterface::reload() {
    if (root) {
        port::virtual_call<void>(root.get(), Element::Destroy);
        root = {};
    }
    port::virtual_call<void>(this, CollectGarbage);
    create_element(nullptr, 0, 0);
}

void UserInterface::print_packages() { port::virtual_call<void>(package_manager(), PackageManager::Print); }

bool UserInterface::set_package(const char* name) {
    struct Event { uint32_t code, bytes; Ptr<char> text; };
    const port::Temporary<Event> event;
    *event = {ElementEvent::SetPackage, sizeof(Event), zge::ptr_to(static_cast<char*>(zge::operator_new(zge::text_length(name) + 2)))};
    zge::copy_text(event->text.get(), name);                // sic: never released
    const bool ended = port::virtual_call<uint8_t>(root.get(), Element::Send, &*event) != 0;
    port::virtual_call<void>(this, ForgetPackages);
    return ended;
}
} // namespace xmn::sidecar
