#include "havok/containers.h"
#include "havok/memory.h"
#include "zge/physics_memory.h"
#include "zge/physics_world.h"
#include <algorithm>

namespace xmn::havok {
namespace {
struct Property { uint32_t key, unused; uint32_t value[2]; }; // hkProperty
constexpr uint32_t kProperties = 0x44;                     // hkArray in every body and phantom

// hkBaseSystem
constexpr addr kStarted = 0x9b1668, kStreamFactory = 0x9b16bc, kSingletons = 0x9b16c0, kErrorReporter = 0x9b166c;
constexpr addr kSystemThread = 0x9b1664;                   // one of the singletons; it is started after them all
constexpr addr kStreamFactoryTable = 0x7f0c3c, kReporterTable = 0x7f0ccc;
constexpr uint32_t kOfBase = 0x15, kOfArrays = 0x14, kUsersOfMemory = 0x18;
// A class registers how to make its one object; the object's address goes to `object`. `next` is the list of all that registered.
struct Singleton { addr make; addr next; addr object; };
} // namespace
struct ErrorReporter {                                     // hkDefaultError
    Counted head;
    movement::ObjectMap sections_off;                      // the numbers of messages that are turned off
    addr sections;                                         // hkArray of nothing yet
    int32_t section_count;
    uint32_t section_room;
    addr report, context;
};
static_assert(sizeof(ErrorReporter) == 0x28 && offsetof(ErrorReporter, report) == 0x20);
namespace {

addr make(addr singleton) { return port::Original<addr()>::call(ref<Singleton>(singleton).make, port::Convention::Cdecl); }

// A list of singletons for the time of one walk, in a block of Havok's memory as the original's.
struct Waiting {
    const port::Temporary<Array> array;
    Waiting() { *array = {0, 0, 0x80000000}; }
    ~Waiting() {
        if (!(array->room & 0x80000000)) release_chunk(array->items, (array->room & 0x3fffffff) * sizeof(addr), kOfArrays);
    }
    void add(addr node) {
        if (uint32_t(array->count) == (array->room & 0x3fffffff)) zge::grow_array(&*array, sizeof(addr));
        guest::ptr<addr>(array->items)[array->count++] = node;
    }
    addr* items() const { return guest::ptr<addr>(array->items); }
    int32_t& count() const { return array->count; }
};
} // namespace

void set_message_enabled(ErrorReporter* r, uint32_t message, uint8_t enabled) {
    if (enabled) erase_key(&r->sections_off, message);
    else r->sections_off.set(message, 1);
}
uint8_t* is_message_enabled(ErrorReporter* r, uint8_t* answer, uint32_t message) {
    *answer = !value_or(&r->sections_off, message, 0);
    return answer;
}
ErrorReporter* destroy_reporter(ErrorReporter* r, uint8_t with_memory) {
    constexpr addr kBaseTable = 0x7aeaf8;                  // hkReferencedObject
    if (!(r->section_room & 0x80000000)) release_chunk(r->sections, (r->section_room & 0x3fffffff) * sizeof(addr), kOfArrays);
    r->sections_off.free();
    r->head.table = kBaseTable;
    if (with_memory & 1) release_chunk(guest::to_guest(r), r->head.bytes, kOfBase);
    return r;
}

uint32_t value_or(const movement::ObjectMap* map, addr key, uint32_t fallback) {
    map->get(key, &fallback);
    return fallback;
}
uint32_t erase_key(movement::ObjectMap* map, addr key) {
    const int32_t i = map->find(key);
    if (i > map->mask) return 1;
    map->remove(i);
    return 0;
}
int compare_text(const uint8_t* first, const uint8_t* second) {
    while (*first == *second && *first) ++first, ++second;
    return *first == *second ? 0 : *first < *second ? -1 : 1;
}
void insert_into_array(Array* into, int32_t at, const Array* other) {
    const int32_t more = other->count, count = into->count + more, after = into->count - at;
    const auto room = int32_t(into->room & 0x3fffffff);
    if (room < count) zge::reserve_array(into, std::max(2 * room, count), 4);
    uint32_t* const items = guest::ptr<uint32_t>(into->items);
    for (int32_t i = after; i-- > 0;) items[at + more + i] = items[at + i];
    const uint32_t* const from = guest::ptr<uint32_t>(other->items);
    for (int32_t i = more; i-- > 0;) items[at + i] = from[i];
    into->count = count;
}
namespace {
PropertyWatch g_property_watch = [](addr, uint32_t, bool, const uint32_t*, bool) {};
void add_property(addr world_object, uint32_t key, uint32_t first, uint32_t second) {
    Array& all = ref<Array>(world_object + kProperties);
    for (int32_t i = 0; i < all.count; ++i)
        if (ref<Property>(all.items + sizeof(Property) * uint32_t(i)).key == key) return;
    if (uint32_t(all.count) == (all.room & 0x3fffffff)) zge::grow_array(&all, sizeof(Property));
    Property& entry = ref<Property>(all.items + sizeof(Property) * uint32_t(all.count));
    entry = {key, 0, {first, second}};
    port::garbage(&entry.unused, 4);                       // 6fbb08 stores a word of its frame that nothing set
    ++all.count;
}
uint32_t* drop_property(addr world_object, uint32_t* old_value, uint32_t key) {
    Array& all = ref<Array>(world_object + kProperties);
    Property* const entries = guest::ptr<Property>(all.items);
    for (int32_t i = 0; i < all.count; ++i) {
        if (entries[i].key != key) continue;
        const uint32_t first = entries[i].value[0], second = entries[i].value[1];
        --all.count;
        for (int32_t k = i; k < all.count; ++k) entries[k] = entries[k + 1];
        old_value[0] = first, old_value[1] = second;
        return old_value;
    }
    old_value[0] = old_value[1] = 0;
    return old_value;
}
} // namespace
void watch_properties(PropertyWatch watch) { g_property_watch = watch; }
void set_property(addr world_object, uint32_t key, uint32_t first, uint32_t second) {
    const uint32_t value[2]{first, second};
    g_property_watch(world_object, key, false, value, false);
    add_property(world_object, key, first, second);
    g_property_watch(world_object, key, false, value, true);
}
uint32_t* remove_property(addr world_object, uint32_t* old_value, uint32_t key) {
    g_property_watch(world_object, key, true, nullptr, false);
    uint32_t* const to = drop_property(world_object, old_value, key);
    g_property_watch(world_object, key, true, to, true);
    return to;
}

void set_thread_memory(addr memory_object) {
    const addr old = ref<addr>(kMemoryAt);
    if (old && --ref<int32_t>(old + kUsersOfMemory) == 0) port::virtual_call<void>(guest::ptr(old), 11, 1u);
    ref<addr>(kMemoryAt) = memory_object;
}
void set_stream_factory(addr factory) {
    if (const addr old = ref<addr>(kStreamFactory)) drop_user(old);
    ref<addr>(kStreamFactory) = factory;
}
void create_singletons() {
    Waiting waiting;                                       // those that could not be made yet, out of the list
    addr link = kSingletons;                               // where the address of the current one is kept
    for (addr node = ref<addr>(link); node;) {
        Singleton& s = ref<Singleton>(node);
        if (!ref<addr>(s.object)) {
            const addr made = make(node);
            if (!made) {
                waiting.add(node);
                const addr next = s.next;
                ref<Singleton>(ref<addr>(link)).next = 0;
                ref<addr>(link) = next;
                node = next;
                continue;
            }
            ref<addr>(s.object) = made;
        }
        link = node + offsetof(Singleton, next);
        node = s.next;
    }
    // They are asked again, the last first, until each has found what it needs.
    while (waiting.count()) {
        for (int32_t i = waiting.count(); i-- > 0;) {
            const addr node = waiting.items()[i];
            const addr made = make(node);
            if (!made) continue;
            ref<addr>(ref<Singleton>(node).object) = made;
            ref<addr>(link) = node;
            link = node + offsetof(Singleton, next);
            waiting.items()[i] = waiting.items()[--waiting.count()];
        }
    }
    waiting.count() = 0;
}
void destroy_singletons() {
    Waiting all;
    zge::reserve_array(&*all.array, 16, sizeof(addr));
    for (addr node = ref<addr>(kSingletons); node; node = ref<Singleton>(node).next) all.add(node);
    for (int32_t i = all.count(); i-- > 0;) {
        const addr object = ref<Singleton>(all.items()[i]).object;
        drop_user(ref<addr>(object));
        ref<addr>(object) = 0;
    }
}
uint32_t start_library(addr thread_memory, addr report, addr context) {
    if (ref<uint8_t>(kStarted)) return 0;
    if (!thread_memory) __builtin_trap();                  // the original stops here as well
    set_thread_memory(thread_memory);
    const addr factory = allocate_chunk(sizeof(Counted), kOfBase);
    ref<Counted>(factory) = {kStreamFactoryTable, sizeof(Counted), 1};
    set_stream_factory(factory);
    const addr made = allocate_chunk(sizeof(ErrorReporter), kOfBase);
    ErrorReporter& reporter = ref<ErrorReporter>(made);
    reporter.head.bytes = sizeof(ErrorReporter), reporter.head.users = 1, reporter.head.table = kReporterTable;
    reporter.sections_off.construct();
    reporter.sections = 0, reporter.section_count = 0, reporter.section_room = 0x80000000;
    reporter.report = report, reporter.context = context;
    zge::set_error_reporter(guest::ptr<zge::ShapeUser>(made));
    create_singletons();
    port::virtual_call<void>(guest::ptr(ref<addr>(kSystemThread)), 2);
    ref<uint8_t>(kStarted) = 1;
    return 0;
}
uint32_t quit_library() {
    if (ref<uint8_t>(kStarted) != 1) return 0;
    destroy_singletons();
    if (const addr reporter = ref<addr>(kErrorReporter)) drop_user(reporter);
    ref<addr>(kErrorReporter) = 0;
    if (const addr factory = ref<addr>(kStreamFactory)) drop_user(factory);
    ref<addr>(kStreamFactory) = 0;
    set_thread_memory(0);
    ref<uint8_t>(kStarted) = 0;
    return 0;
}
} // namespace xmn::havok
