#include "zge/physics_world.h"
#include "zge/frame.h"
#include "zge/geometry.h"
#include "zge/level.h"
#include "zge/level_grid.h"
#include "zge/memory.h"
#include "zge/original.h"
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
using namespace original;
namespace {
struct WorldInfo {                                       // hkpWorldCinfo
    addr table;
    uint32_t unknown_04[3];
    Vector gravity;                                      // +10
    uint32_t unknown_20[2];
    uint8_t simulation, unknown_29[7];                   // +28
    Vector low, high;                                    // +30: what goes out of this box is noticed
    float tolerance;                                     // +50
    addr filter;                                         // +54
    uint32_t unknown_58[18];
};
static_assert(offsetof(WorldInfo, low) == 0x30 && offsetof(WorldInfo, filter) == 0x54 && sizeof(WorldInfo) == 0xa0);
struct Island {                                          // hkSimulationIsland: bodies that can touch each other
    uint8_t unknown_00[0x34];
    PhysicsArray<Ptr<RigidBody>> bodies;
};
struct ErrorReporter {                                   // zhkError, over hkDefaultError
    ShapeUser head;                                      // table, bytes and users; data begins the map of switched off messages
    uint32_t unknown_0c[2];
    PhysicsArray<uint32_t> sections;                     // +14
    addr report;                                         // +20
    AnyPtr context;
};
static_assert(offsetof(ErrorReporter, sections) == 0x14 && sizeof(ErrorReporter) == 0x28);
struct FrameMemory { addr stack; };

constexpr uint32_t kStepListeners = 0x4aaf698, kStepRuns = 0x4aaf3a8, kFrameCall = 0x4aaf394, kLeftOver = 0x4aaf398, kStackMemory = 0x4aaf39c;
constexpr addr kStepSeconds = 0x85cd20, kShortestStep = 0x85cd24, kStepSlack = 0x85cd28, kUpdateList = 0x49c5674;
constexpr addr kHeapHooks = 0x85af20, kAllocateHook = 0x41d230, kReleaseHook = 0x405ca0;
constexpr addr kWorldAt = 0x4aaf3a0, kFilterAt = 0x4aaf3a4, kErrorReporterAt = 0x9b166c;
constexpr addr kFreeListMemoryTable = 0x7fb014, kDefaultErrorTable = 0x7f0ccc, kErrorTable = 0x7fc654, kReportNothing = 0x564780;
constexpr addr kStepPhysics = 0x41d470, kCreateBodies = 0x456a90, kSourceFile = 0x7fa10c;
constexpr uint32_t kStackBytes = 0x18000, kVersion = 0x7595;

StepListeners* step_listeners() { return ref<Ptr<StepListeners>>(kStepListeners).get(); }
void release_user(addr at) {
    if (void* const o = ptr(ref<addr>(at))) {
        remove_user(o);
        ref<addr>(at) = 0;
    }
}
} // namespace

struct StepListeners {
    static constexpr addr kTable = 0x7fc6cc;
    enum Slot : uint32_t { Before = 2, After = 3 };
    addr table;
    PhysicsArray<AnyPtr> all;
};
uint32_t create_step_listeners() {
    if (!step_listeners()) {
        auto* const l = static_cast<StepListeners*>(engine_heap().allocate(16, sizeof(StepListeners)));
        if (l) *l = {StepListeners::kTable, {{}, 0, PhysicsArray<AnyPtr>::kForeign}};
        ref<Ptr<StepListeners>>(kStepListeners) = {guest::to_guest(l)};
    }
    return step_listeners() != nullptr;
}
StepListeners* destroy(StepListeners* l, uint32_t release) {
    l->table = StepListeners::kTable;
    l->all.count = 0;
    l->all.free();
    if (release & 1) operator_delete(l);
    return l;
}
void tell_before_step(float seconds) {
    for (int32_t i = 0; i < step_listeners()->all.count; ++i) {
        port::call_at_depth(16);
        port::virtual_call<void>(step_listeners()->all[i].get(), StepListeners::Before, seconds);
    }
}
void move_objects_to_bodies() {
    constexpr uint32_t kIslands = 0x38;
    const auto& islands = ref<PhysicsArray<Ptr<Island>>>(ref<addr>(kWorldAt) + kIslands);
    for (int32_t i = 0; i < islands.count; ++i) {
        const auto& bodies = islands[i]->bodies;
        for (int32_t j = 0; j < bodies.count; ++j) {
            const RigidBodyFields& b = fields(bodies[j].get());
            if (b.stays) continue;
            for (int32_t k = 0; k < b.properties.count; ++k) {
                if (b.properties[k].key != kOwner) continue;
                auto* const owner = static_cast<BodyLink*>(b.properties[k].value.get());
                if (owner && !owner->is_ragdoll() && owner->leads) {
                    port::call_at_depth(36);
                    port::virtual_call<void>(owner, BodyLink::Lead);
                }
                break;
            }
        }
    }
}

PhysicsMemory* memory_of_physics() { return physics_memory(); }
void* physics_world() { return ptr(ref<addr>(kWorldAt)); }
addr collision_filter() { return ref<addr>(kFilterAt); }
void stop_physics() { ref<uint32_t>(kStepRuns) = 0; }
void go_on_with_physics() { ref<uint32_t>(kStepRuns) = 1; }
uint32_t physics_runs() { return ref<uint32_t>(kStepRuns); }
uint32_t flag_of(const uint8_t* flag) { return *flag != 0; }
uint8_t* set_flag(uint8_t* flag, uint8_t value) {
    *flag = value;
    return flag;
}
void copy_to_physics(Vector* to, const Vector* from) {
    std::memcpy(to, from, 3 * sizeof(float));
    to->w = 0;
}
uint32_t is_inside_world(const Vector* p) {
    const addr world = ref<addr>(kWorldAt);
    if (!world) return 0;
    const Vector& low = ref<Vector>(world + 0x270);
    const Vector& high = ref<Vector>(world + 0x280);
    return !(p->x < low.x || p->y < low.y || p->z < low.z || high.x < p->x || high.y < p->y || high.z < p->z);
}
void set_error_reporter(ShapeUser* reporter) {
    if (void* const old = ptr(ref<addr>(kErrorReporterAt))) remove_user(old);
    ref<addr>(kErrorReporterAt) = guest::to_guest(reporter);
}

int start_physics() {
    ref<addr>(kHeapHooks) = kAllocateHook;
    ref<addr>(kHeapHooks + 4) = kReleaseHook;
    auto* memory = static_cast<FreeListMemory*>(engine_heap().allocate(16, 0xc0));
    if (memory) {
        memory->head.construct();
        memory->head.table = kFreeListMemoryTable;
        memory->large = ptr_to(create_array(0x20));
        for (Ptr<Pool>& p : memory->pools) p = {};
    }
    start_library(&memory->head, kReportNothing, 0);

    const addr made = allocate_counted(sizeof(ErrorReporter), kErrorReporters);
    auto* const reporter = ptr<ErrorReporter>(made);
    reporter->head.users = 1;
    reporter->head.table = kDefaultErrorTable;
    construct_pointer_map(&reporter->head.data);
    reporter->sections = {{}, 0, PhysicsArray<uint32_t>::kForeign};
    reporter->report = kReportNothing;
    reporter->context = {};
    reporter->head.table = kErrorTable;
    set_error_reporter(&reporter->head);

    ref<addr>(kStackMemory) = port::virtual_call<addr>(physics_memory(), 0, kStackBytes, 1u);
    port::virtual_call<void>(physics_memory(), 6, ref<addr>(kStackMemory), kStackBytes);
    start_pictures();
    create_step_listeners();

    // How far behind a step may be before an extra one is made. With 25 steps in a second this is always the larger value.
    const float per_second = 1.0f / ref<float>(kStepSeconds);
    constexpr float kFrames = 60, kNone = 1e-05f, kSlack = 0.02f;
    const x87 apart = float_absolute(kFrames - per_second);
    ref<float>(kStepSlack) = x87(kNone) > apart ? 0.0f : kSlack;
    return 1;
}
void end_physics() {
    if (StepListeners* const listeners = step_listeners()) {
        port::virtual_call<void>(listeners, 0, 1u);
        ref<addr>(kStepListeners) = 0;
    }
    end_pictures();
    port::virtual_call<void>(physics_memory(), 6, 0u, 0u);
    port::virtual_call<void>(physics_memory(), 1, ref<addr>(kStackMemory));
    ref<addr>(kStackMemory) = 0;
    quit_library();
}

int create_physics_world(addr choose_collisions) {
    const addr filter_memory = allocate_counted(0x9c, kShapes);
    const addr filter = construct_group_filter(ptr(filter_memory));
    ref<addr>(kFilterAt) = filter;
    if (choose_collisions) Callback<void(addr)>{choose_collisions}(filter);

    void* world;
    {
        const AlignedTemporary<WorldInfo> info;
        construct_world_info(info.get());
        info->gravity = {0, 9.8f, 0, 0};                 // y points down
        const LevelGrid* const grid = level_grid();
        constexpr float kBorder = 10;                    // the fourth numbers get it as well
        info->low = {grid->low.x - kBorder, grid->low.y - kBorder, grid->low.z - kBorder, 0 - kBorder};
        info->high = {grid->high.x + kBorder, grid->high.y + kBorder, grid->high.z + kBorder, 0 + kBorder};
        info->filter = ref<addr>(kFilterAt);
        info->tolerance = ref<float>(0x800c2c);
        info->simulation = 2;
        world = construct_world(ptr(allocate_counted(0x2a0, kWorlds)), info.get(), kVersion);
        info->table = kCountedTable;
    }
    const addr dispatcher = ref<addr>(guest::to_guest(world) + 0x7c);
    ref<addr>(kWorldAt) = guest::to_guest(world);
    register_agents(dispatcher);
    visit_objects(VisitItem{kCreateBodies}, nullptr);
    FrameCall* const call = add_to(ptr<FrameList>(kUpdateList), 0x1f, kStepPhysics, nullptr, ptr<const char>(kSourceFile), 0x20b);
    ref<addr>(kFrameCall) = guest::to_guest(call);
    ref<float>(kStepSeconds) = ref<float>(0x800c2c);
    ref<float>(kShortestStep) = ref<float>(0x800bb8);
    ref<float>(kLeftOver) = 0;
    ref<uint32_t>(kStepRuns) = 1;
    return ref<addr>(kWorldAt) != 0;
}
void destroy_physics_world() {
    ref<uint32_t>(kStepRuns) = 0;
    if (const addr call = ref<addr>(kFrameCall)) {
        remove_frame_call(ptr<FrameCall>(call));
        ref<addr>(kFrameCall) = 0;
    }
    release_user(kWorldAt);
    release_user(kFilterAt);
}

int step_physics(void*) {
    if (!ref<uint32_t>(kStepRuns)) return 1;
    float& frame = ref<float>(original::kFrameTime);
    if (0.0f >= frame) frame = 0;
    const float total = frame + ref<float>(kLeftOver);
    const float step = ref<float>(kStepSeconds);
    int32_t count = int32_t(total / step);
    float rest = 0, each = 0;
    if (count) {
        const float over = total - float(count) * step;
        if (over > ref<float>(kStepSlack) + ref<float>(0x800a40)) each = total / float(++count);
        else { each = step; rest = over; }
    } else if (total > ref<float>(0x800bb8)) {
        each = total;
        count = 1;
    } else rest = total;
    ref<float>(kLeftOver) = rest;
    tell_before_step(float(count) * each);
    for (int32_t i = 0; i < count; ++i) step_world(physics_world(), each);
    for (int32_t i = 0; i < step_listeners()->all.count; ++i) port::virtual_call<void>(step_listeners()->all[i].get(), StepListeners::After);
    move_objects_to_bodies();
    return 1;
}
} // namespace xmn::zge
