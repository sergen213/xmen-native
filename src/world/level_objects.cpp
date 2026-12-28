#include "world/level_objects.h"
#include "world/original.h"
#include "zge/chunk_file.h"
#include "zge/memory.h"

namespace xmn::world {
namespace {
struct NpnxValue { uint32_t unknown_00; movement::Array<uint32_t> lists[2]; };
struct NpspValue { uint32_t unknown_00; movement::Array<uint8_t[32]> records; movement::Array<uint32_t> list; };
// A node of NPNX (0x50 bytes). The search of 0x435dc0 takes the word at +40 as the askers that may use it: 0 anyone, else
// only the askers whose numbers have their bit in it (number 1: bit 0). Only its low byte is written.
struct PathNode { uint8_t unknown_00[0x40]; uint8_t askers; };
struct NodeGroup { Ptr<Ptr<PathNode>> nodes; int32_t count; };
struct NpitValue {
    uint32_t unknown_00;
    movement::Array<uint32_t> lists;                    // of the groups, each a NodeGroup
    uint8_t open_group;                                 // +10, the one that was opened last
    float time_left;                                    // +14
};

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

void set_askers(const NodeGroup& group, uint8_t askers) {
    for (int32_t i = 0; i < group.count; ++i) group.nodes.get()[i]->askers = askers;
}

uint8_t register_level_object_readers() {
    zge::add_chunk_handler(0x4854504e, 0x435670);        // "NPTH"
    zge::add_chunk_handler(0x584e504e, 0x4356d0);        // "NPNX"
    zge::add_chunk_handler(0x5053504e, 0x435830);        // "NPSP"
    zge::add_chunk_handler(0x5449504e, 0x435b50);        // "NPIT"
    return 1;
}
void open_next_node_groups(LevelObjects* o) {
    movement::ObjectMap& map = o->npit;
    bool more;
    for (int32_t i = map.first(); *map.has(&more, i); i = map.next(i)) {
        NpitValue& v = *guest::ptr<NpitValue>(map.value(i));
        v.time_left -= 0.2f;
        if (!(0.0f > v.time_left)) continue;
        const uint8_t before = v.open_group;
        v.open_group = uint8_t(before + 1);
        if (int32_t(v.open_group) > int32_t(v.lists.count) - 1) v.open_group = 0;
        v.time_left = 100.0f;
        const uint8_t now = v.open_group;
        set_askers(*guest::ptr<const NodeGroup>(v.lists[before]), 1); // left behind: asker number 1 only
        set_askers(*guest::ptr<const NodeGroup>(v.lists[now]), 0);
    }
}
int finish_level_objects_frame(int) {
    open_next_node_groups(level_objects());
    return 1;
}
LevelObjects* level_objects() { return original::level_objects_memory().get(); }
int start_level_objects() {
    if (auto* const o = static_cast<LevelObjects*>(zge::engine_heap().allocate(16, sizeof(LevelObjects)))) {
        o->npnx.construct();
        o->npsp.construct();
        o->npit.construct();
        original::level_objects_memory() = to_ptr(o);
    }
    return register_level_object_readers();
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
