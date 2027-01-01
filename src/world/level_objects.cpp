#include "world/level_objects.h"
#include "world/original.h"
#include "zge/chunk_file.h"
#include "zge/memory.h"
#include <array>
#include <cstring>

namespace xmn::world {
struct PathScope { Ptr<zge::ChunkReader> reader; uint8_t entered; };
struct PathContext { Ptr<PathScope> scope; Ptr<LevelObjects> objects; };
namespace {
using NodeGroup = movement::Array<Ptr<PathNode>>;
struct NpitValue {
    uint32_t name;
    movement::Array<uint32_t> lists;                    // of the groups, each a NodeGroup
    uint8_t open_group;                                 // +10, the one that was opened last
    float time_left;                                    // +14
};
constexpr uint32_t kGroupBytes = sizeof(NodeGroup);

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

void set_closed(const NodeGroup& group, uint8_t closed) {
    for (int32_t i = 0; i < group.count; ++i) group.items.get()[i]->closed = closed;
}
namespace {
// The reads of the file go through the memory of the game.
template <class T> T read_value(zge::ChunkReader* r) {
    const port::Temporary<T> to;
    *to = {};
    r->read(&*to);
    return *to;
}
uint32_t read_word(zge::ChunkReader* r) { return read_value<uint32_t>(r); }
template <class T> T* new_value() { return static_cast<T*>(zge::engine_heap().allocate(16, sizeof(T))); }
PathNode* node_named(movement::ObjectMap& nodes, uint32_t name) {
    const int32_t i = nodes.find(name);
    bool there;
    return *nodes.has(&there, i) ? guest::ptr<PathNode>(nodes.value(i)) : nullptr;
}
} // namespace

int read_fast_paths(zge::ChunkReader* reader, void*) {
    const port::Temporary<PathScope> scope;
    *scope = {to_ptr(reader), 0};
    const port::Temporary<PathContext> context;
    *context = {to_ptr(&*scope), to_ptr(level_objects())};
    if (zge::enter_chunk(reader)) {
        zge::read_chunks(reader, &*context);
        zge::leave_chunk(reader);
    }
    if (scope->entered) zge::leave_chunk(scope->reader.get()); // nothing sets it
    return 1;
}
int read_path_node(zge::ChunkReader*, PathContext* context) {
    zge::ChunkReader* const r = context->scope->reader.get();
    const uint32_t name = read_word(r);
    const auto [x, y, z] = read_value<std::array<float, 3>>(r);
    const auto rest = read_value<std::array<float, 4>>(r);
    PathNode* const node = new_value<PathNode>();
    if (node) {
        node->arriving = node->leaving = {{}, 0, NodeGroup::kForeign};
        node->closed = 0;
    }
    // NOLINTNEXTLINE(clang-analyzer-core.CallAndMessage): the original writes on, too, when there is no memory
    node->place = {x, y, z, 0};
    port::garbage(&node->place.w, 4);                     // the fourth number is what the original's stack held
    node->name = name;
    std::memcpy(node->unknown_30, rest.data(), sizeof rest);
    context->objects->npnx.set(name, guest::to_guest(node));
    return 1;
}
int read_fast_path(zge::ChunkReader*, PathContext* context) {
    zge::ChunkReader* const r = context->scope->reader.get();
    const uint32_t name = read_word(r);
    FastPath* const path = new_value<FastPath>();
    if (path) {
        path->points = {{}, 0, NodeGroup::kForeign};
        path->list = {to_ptr(path->list_room), 0, NodeGroup::kForeign | 5};
    }
    // NOLINTNEXTLINE(clang-analyzer-core.NullDereference): the original writes on, too, when there is no memory
    path->name = name;
    const uint32_t from_name = read_word(r), to_name = read_word(r), points = read_word(r);
    movement::ObjectMap& nodes = context->objects->npnx;
    PathNode* const to = node_named(nodes, to_name);
    PathNode* const from = node_named(nodes, from_name);
    path->from = to_ptr(from);
    path->to = to_ptr(to);
    if (from) from->leaving.add(to_ptr(path));
    if (path->to) path->to->arriving.add(to_ptr(path));
    const port::Temporary<std::array<float, 6>> read;        // keeps the last ones when the chunk is too short
    *read = {};
    for (uint32_t i = 0; i < points; ++i) {
        r->read(&*read);
        const auto& numbers = *read;
        FastPathPoint& p = path->points.add();
        p = {{numbers[0], numbers[1], numbers[2], 0}, {numbers[3], numbers[4], numbers[5], 0}};
        port::garbage(&p.place.w, 4);                        // not set by the original
        port::garbage(&p.unknown_10.w, 4);
    }
    path->askers = read_word(r);
    path->unknown_44 = read_value<uint8_t>(r);
    path->values = 0;
    path->value_bytes = 0;
    if (const uint32_t bytes = read_word(r)) {
        void* const values = zge::engine_heap().allocate(16, bytes);
        r->read(values, bytes);
        path->values = guest::to_guest(values);
        path->value_bytes = bytes;
    }
    context->objects->npsp.set(name, guest::to_guest(path));
    return 1;
}
int read_node_groups(zge::ChunkReader*, PathContext* context) {
    zge::ChunkReader* const r = context->scope->reader.get();
    const uint32_t name = read_word(r);
    NpitValue* const value = new_value<NpitValue>();
    if (value) {
        value->lists = {{}, 0, NodeGroup::kForeign};
        value->open_group = 0;
        value->time_left = 0;
    }
    // NOLINTNEXTLINE(clang-analyzer-core.NullDereference): the original writes on, too, when there is no memory
    value->name = name;
    const uint32_t groups = read_word(r);
    for (uint32_t i = 0; i < groups; ++i) {
        const uint32_t count = read_word(r);
        auto* const group = guest::ptr<NodeGroup>(original::allocate_physics(kGroupBytes));
        if (group) *group = {{}, 0, NodeGroup::kForeign};
        value->lists.add(guest::to_guest(group));
        for (uint32_t j = 0; j < count; ++j) {
            const uint32_t node = read_word(r);
            guest::ptr<NodeGroup>(value->lists[int32_t(i)])->add(to_ptr(node_named(context->objects->npnx, node)));
        }
    }
    context->objects->npit.set(name, guest::to_guest(value));
    return 1;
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
        set_closed(*guest::ptr<const NodeGroup>(v.lists[before]), 1); // left behind
        set_closed(*guest::ptr<const NodeGroup>(v.lists[now]), 0);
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
void empty_fast_path(FastPath* path) {
    path->list.count = 0;
    path->points.count = 0;
    if (!path->values) return;
    zge::engine_heap().release(guest::ptr(path->values));
    path->values = 0;
}
void release_node_groups(addr value) {
    NpitValue& v = *guest::ptr<NpitValue>(value);
    for (int32_t i = 0, groups = int32_t(v.lists.count); i < groups; ++i) {
        auto* const group = guest::ptr<NodeGroup>(v.lists[i]);
        group->count = 0;
        group->free();
        zge::free_block(group, kGroupBytes, NodeGroup::kMemoryKind);
    }
    v.lists.count = 0;
}
void release_level_objects(LevelObjects* o) {
    release_all_of<PathNode>(o->npnx, [](PathNode& v) {
        v.arriving.count = v.leaving.count = 0;
        v.leaving.free();
        v.arriving.free();
    });
    release_all_of<FastPath>(o->npsp, [](FastPath& v) {
        empty_fast_path(&v);
        v.list.free();
        v.points.free();
    });
    release_all_of<NpitValue>(o->npit, [](NpitValue& v) {
        release_node_groups(guest::to_guest(&v));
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
