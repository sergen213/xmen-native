#pragma once
// The world of the physics, ours: the object that the game holds (its record), and beside it the bodies in it in the order in which they came, the
// queue of changes while it is locked, sleep, and the same bodies in Jolt. Phantoms are only listed; what they notice is the areas'.
#include "bodies/body.h"
#include "bodies/joint.h"
#include "physics/physics.h"
#include <memory>
#include <span>
#include <unordered_map>
#include <vector>

namespace xmn::bodies {
struct WorldRecord {                                       // hkWorld
    addr table;
    uint16_t bytes, users;
    uint32_t unknown_08;
    float time;                                            // +0c: of the step
    uint8_t unknown_10[0x10];
    Vector gravity;                                        // +20
    uint8_t unknown_30[0x34];
    addr broad_phase, pair_listeners;                      // +64
    uint8_t unknown_6c[8];
    addr collision_input, filter;                          // +74, +78
    uint32_t unknown_7c;
    addr queue;                                            // +80
    int32_t pending, locked, locked_for_areas;             // +84, +88, +8c
    uint8_t held;                                          // +90: the queue waits even when unlocked
    uint8_t unknown_91[0xd];
    uint8_t wake_moved;                                    // +9e: setting the place of a body wakes it
    uint8_t unknown_9f[0x11];
    Array phantoms;                                        // +b0
    uint8_t unknown_bc[0xc];
    Array listeners;                                       // +c8: hear of bodies that come and go
    uint8_t unknown_d4[0x7c];
    float step_time;                                       // +150
    uint8_t unknown_154[0x11c];
    Vector low, high;                                      // +270: the ends of the world
};
static_assert(sizeof(WorldRecord) == 0x290 && offsetof(WorldRecord, gravity) == 0x20 && offsetof(WorldRecord, broad_phase) == 0x64 &&
              offsetof(WorldRecord, filter) == 0x78 && offsetof(WorldRecord, held) == 0x90 && offsetof(WorldRecord, wake_moved) == 0x9e &&
              offsetof(WorldRecord, phantoms) == 0xb0 && offsetof(WorldRecord, listeners) == 0xc8 && offsetof(WorldRecord, step_time) == 0x150);

class World;
// What the areas and the step hear when the bodies are ours for good (own.h). `left` comes while the body is still in the world.
struct WorldHooks {
    void (*entered)(World&, Body*);
    void (*left)(World&, Body*);
    void (*moved)(World&, Body*);                          // its box: a new place or shape
    void (*refiltered)(World&, Body*);
    void (*in_jolt)(World&, Body*, physics::BodyId);       // it has this body in Jolt now
    void (*waited)(World&);                                // what waited has been done
};
void use_world_hooks(const WorldHooks*);                   // null: none

class World {
public:
    // The record lies in the program's memory; the caller has set gravity, filter and ends. Jolt: whether the bodies also live there.
    World(addr record, bool jolt);
    ~World();                                              // the bodies leave without a word to anybody
    World(const World&) = delete;
    World& operator=(const World&) = delete;
    static World* of(addr record);                         // null: none of ours

    WorldRecord& record() const { return *guest::ptr<WorldRecord>(record_); }
    bool locked() const { return record().locked != 0; }
    void lock() { ++record().locked; }
    void unlock();                                         // the last one does what waited

    void add(Body*, bool activate);                        // 0x6f6040
    bool remove(Body*);                                    // 0x6f61e0; false: it waits
    void add(std::span<const addr> bodies, bool activate); // 0x6f7ef0: all are in the world before the first listener hears of one
    void remove(std::span<const addr> bodies);             // 0x6f8400
    void add_phantom(addr phantom);                        // 0x6f6870
    void remove_phantom(addr phantom);                     // 0x6f6450
    void set_motion(Body*, uint32_t type, bool activate);  // 0x700720; also for a body that is in no world: see set_motion_of
    void moved(Body*);                                     // after its place or turn was set (0x6face0)
    void set_shape(Body*, addr shape);                     // 0x6faae0; also for a body that is in no world: see set_shape
    void refilter(Body*);                                  // after its filter word changed (0x6f7ae0)
    void wake(Body*);                                      // 0x6f4ed0
    void sleep(Body*);                                     // 0x6f4f00

    // Joints (joint_world.cpp). A body that leaves takes its joints out first.
    void add_joint(Joint*);                                // 0x6f6390
    bool remove_joint(Joint*);                             // 0x6f63f0; false: it waits
    struct Bond { addr joint; physics::JointId id; };      // id: in Jolt
    const std::vector<Bond>& joints() const { return joints_; } // in the order in which they came

    bool sleeping(const Body*) const;
    void note_sleep(const Body*, bool sleeping);           // what the step decided
    const std::vector<addr>& bodies() const { return bodies_; }
    size_t waiting() const { return queue_.size(); }
    int32_t holds(addr body) const;                        // references to it that waiting changes keep
    physics::World* jolt() { return jolt_.get(); }
    physics::BodyId jolt_id(const Body*) const;            // kNoBody: not in Jolt
    void speeds_changed(addr motion);                      // of one of its bodies
    void follow(const Body*);                              // Jolt takes place, speeds and sleep from the record
    void run_waiting();                                    // what waited, now

private:
    enum class Op : uint8_t { Add, Remove, Motion, Moved, Shape, AddPhantom, RemovePhantom, Join, Part };
    struct Waiting { Op op; std::vector<addr> things; uint32_t type; bool activate; };
    // order: when it came, which keeps its place among the touches when Jolt's body is made again.
    struct Entry { physics::BodyId id = physics::kNoBody; bool sleeping = false; addr motion = 0; uint64_t order = 0; };
    static bool holds_bodies(Op op) { return op != Op::AddPhantom && op != Op::RemovePhantom && op != Op::Join && op != Op::Part; }
    void join_in_jolt(Bond&);
    void rejoin(addr body);                                // its joints, after Jolt's body was made again
    void drop_joints(addr body);
    void wait(Op, std::span<const addr> things, uint32_t type = 0, bool activate = false);
    void put_in_jolt(Body&, Entry&);
    void take_from_jolt(Entry&);
    void match_touching();

    addr record_;
    std::unique_ptr<physics::World> jolt_;
    std::vector<addr> bodies_;
    std::unordered_map<addr, Entry> entries_;
    std::unordered_map<addr, addr> by_motion_;
    std::vector<Waiting> queue_;
    std::vector<Bond> joints_;
    uint64_t arrivals_ = 0;
    uint32_t touched_[32];                                 // the filter's table as Jolt has it
};
// 0x6faa70 for any body: one in a world asks its world.
void set_motion_of(Body*, uint32_t type, bool activate);

inline physics::Filter filter_of(uint32_t word) {
    return {uint8_t(word & 31), uint16_t(word >> 16), uint8_t(word >> 5 & 31), uint8_t(word >> 10 & 31)};
}
} // namespace xmn::bodies
