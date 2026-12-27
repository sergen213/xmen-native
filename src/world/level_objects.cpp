#include "world/level_objects.h"
#include "world/original.h"
#include "zge/memory.h"

namespace xmn::world {
namespace {
struct NpnxValue { uint32_t unknown_00; movement::Array<uint32_t> lists[2]; };
struct NpspValue { uint32_t unknown_00; movement::Array<uint8_t[32]> records; movement::Array<uint32_t> list; };
struct NpitValue { uint32_t unknown_00; movement::Array<uint32_t> lists; };

// As the original: always the first entry, until the map is empty.
template <class T, class Release> void release_all_of(movement::ObjectMap& map, Release release) {
    bool more;
    for (int32_t i = map.first(); *map.has(&more, i); map.remove(i), i = map.first()) {
        T* const value = guest::ptr<T>(map.value(i));
        release(*value);
        zge::operator_delete(value);
    }
}
} // namespace

LevelObjects* level_objects() { return original::level_objects_memory().get(); }
int start_level_objects() {
    if (auto* const o = static_cast<LevelObjects*>(zge::engine_heap().allocate(16, sizeof(LevelObjects)))) {
        o->npnx.construct();
        o->npsp.construct();
        o->npit.construct();
        original::level_objects_memory() = to_ptr(o);
    }
    return original::register_level_object_readers();
}
void release_level_objects(LevelObjects* o) {
    release_all_of<NpnxValue>(o->npnx, [](NpnxValue& v) {
        v.lists[0].count = v.lists[1].count = 0;
        v.lists[1].free();
        v.lists[0].free();
    });
    release_all_of<NpspValue>(o->npsp, [](NpspValue& v) {
        original::release_npsp_value(&v);               // empties both arrays and frees its buffer
        v.list.free();
        v.records.free();
    });
    release_all_of<NpitValue>(o->npit, [](NpitValue& v) {
        original::release_npit_value(guest::to_guest(&v)); // frees the arrays in the list
        v.lists.free();
    });
}
int end_level_objects() {
    release_level_objects(level_objects());
    if (LevelObjects* const o = level_objects()) {
        o->npit.free();
        o->npsp.free();
        o->npnx.free();
        zge::operator_delete(o);
    }
    return 1;
}
} // namespace xmn::world
