// Our bodies, motions and world, made up: the kinds of motion, what impulses and changes of kind do, properties, listeners, the queue of a locked world
// and sleep. No original code or data is needed.
#include "bodies/body.h"
#include "bodies/shape.h"
#include "bodies/world.h"
#include <gtest/gtest.h>
#include <cfloat>
#include <cmath>
#include <memory>
#include <vector>

using namespace xmn;
using namespace xmn::bodies;
using guest::addr, guest::ref;
namespace {
struct Told { addr listener; uint32_t slot; addr about; bool operator==(const Told&) const = default; };
std::vector<Told> g_told;
Array* g_leaving;                                          // a listener that takes itself off while it is told
class Bodies : public testing::Test {
protected:
    static void SetUpTestSuite() { ASSERT_TRUE(guest::init_memory()); }
    void SetUp() override {
        const auto take = [](uint32_t bytes, uint32_t) { return guest::alloc(bytes); };
        const auto give = [](addr, uint32_t, uint32_t) {};
        use_heap({take, give});
        use_body_heap({take, give});
        use_tell([](addr listener, uint32_t slot, addr about) {
            g_told.push_back({listener, slot, about});
            if (g_leaving) remove_listener(*g_leaving, listener);
        });
        g_told.clear();
        g_leaving = nullptr;
    }
    template <class T> static T* value(const T& v) {
        T* const to = guest::ptr<T>(guest::alloc(sizeof(T)));
        *to = v;
        return to;
    }
    static Shape* box(float x, float y, float z) { return make_box(allocate(0x20), value(Vector{x, y, z, 0}), 0); }
    static BodyInfo* info(Shape* shape, float mass = 2, uint8_t motion = kDynamic, Vector diagonal = {1, 1, 1, 0}) {
        BodyInfo* const i = value(BodyInfo{});
        start_body_info(i);
        i->shape = shape ? guest::to_guest(shape) : 0;
        i->mass = mass, i->motion = motion;
        i->inertia[0] = {diagonal.x, 0, 0, 0}, i->inertia[1] = {0, diagonal.y, 0, 0}, i->inertia[2] = {0, 0, diagonal.z, 0};
        return i;
    }
    static Body* body(const BodyInfo* i) {
        const addr memory = guest::alloc(sizeof(Body));
        ref<uint16_t>(memory + 4) = sizeof(Body);
        return make_body(memory, i);
    }
    static World* world() {
        WorldRecord* const r = value(WorldRecord{});
        r->gravity = {0, -10, 0, 0};
        r->phantoms = r->listeners = kEmptyArray;
        r->wake_moved = 1;
        static std::vector<std::unique_ptr<World>> all;
        return all.emplace_back(std::make_unique<World>(guest::to_guest(r), true)).get();
    }
};

TEST_F(Bodies, TheInertiaDecidesTheKindOfAFallingBodyAndTheShapeItsSize) {
    Body* const round = body(info(box(0.1f, 0.2f, 0.3f), 2, kDynamic, {1, 1.05f, 1, 0}));
    Body* const long_one = body(info(box(2, 2, 2), 2, kDynamic, {1, 4, 4, 0}));
    Body* const fixed = body(info(box(1, 1, 1), 0, kUnmoving));
    EXPECT_EQ(motion_kind(*round), MotionKind::Sphere);
    EXPECT_EQ(motion_kind(*long_one), MotionKind::Box);
    EXPECT_EQ(motion_kind(*fixed), MotionKind::Fixed);
    EXPECT_FLOAT_EQ(round->penetration, 0.2f * 0.2f);      // a fifth of the shortest side
    EXPECT_FLOAT_EQ(long_one->penetration, 0.1f);
    EXPECT_EQ(fixed->penetration, FLT_MAX);
    EXPECT_FLOAT_EQ(motion_of(*long_one).sweep.radius, std::sqrt(48.0f) / 2);
    EXPECT_EQ(round->users, 1);
    EXPECT_EQ(mass_of(motion_of(*round)), 2);
    EXPECT_EQ(round->moved, 0);
    EXPECT_EQ(fixed->moved, 1);
}
TEST_F(Bodies, ImpulsesSpeedAndSpin) {
    Body* const b = body(info(nullptr, 2, kDynamic, {4, 8, 16, 0}));
    push(motion_of(*b), motion_kind(*b), value(Vector{6, 0, 0, 0}));
    EXPECT_EQ(motion_of(*b).speed.x, 3);
    push_at(motion_of(*b), motion_kind(*b), value(Vector{0, 16, 0, 0}), value(Vector{1, 0, 0, 0})); // turns about z
    EXPECT_EQ(motion_of(*b).speed.y, 8);
    EXPECT_EQ(motion_of(*b).spin.z, 1);
    Body* const fixed = body(info(nullptr, 2, kUnmoving));
    push(motion_of(*fixed), motion_kind(*fixed), value(Vector{6, 0, 0, 0}));
    EXPECT_EQ(motion_of(*fixed).speed.x, 0);
}
TEST_F(Bodies, InertiaInTheWorldTurnsWithTheBody) {
    Body* const b = body(info(nullptr, 1, kBoxInertia, {2, 4, 8, 0}));
    const float half = std::sqrt(0.5f);
    set_turn(motion_of(*b), value(Quaternion{0, 0, half, half}));  // a quarter about z: x and y change places
    Matrix* const out = value(Matrix{});
    get_inertia_inverse_world(motion_of(*b), motion_kind(*b), out);
    EXPECT_NEAR(out->row[0].x, 0.25f, 1e-6f);
    EXPECT_NEAR(out->row[1].y, 0.5f, 1e-6f);
    EXPECT_NEAR(out->row[2].z, 0.125f, 1e-6f);
    EXPECT_NEAR(out->row[0].y, 0, 1e-6f);
}
TEST_F(Bodies, TheCentreOfMassFollowsPlaceAndTurn) {
    BodyInfo* const i = info(nullptr);
    i->centre = {1, 0, 0, 0};
    Body* const b = body(i);
    set_place_of(b, value(Vector{0, 5, 0, 0}));
    EXPECT_EQ(motion_of(*b).sweep.centre[1].x, 1);
    EXPECT_EQ(motion_of(*b).sweep.centre[1].y, 5);
    const float half = std::sqrt(0.5f);
    set_turn(motion_of(*b), value(Quaternion{0, 0, half, half}));
    EXPECT_NEAR(motion_of(*b).sweep.centre[1].x, 0, 1e-6f);
    EXPECT_NEAR(motion_of(*b).sweep.centre[1].y, 6, 1e-6f);
}
TEST_F(Bodies, AChangeOfKindKeepsTheMassForLater) {
    Body* const b = body(info(nullptr, 2, kDynamic, {4, 8, 16, 0}));
    const addr falling = b->motion;
    set_motion_of(b, kUnmoving, true);
    EXPECT_EQ(motion_kind(*b), MotionKind::Fixed);
    EXPECT_EQ(b->fixed, 1);
    EXPECT_EQ(b->moved, 1);
    EXPECT_EQ(b->transform, b->motion + 0x10);
    EXPECT_EQ(mass_of(motion_of(*b)), 0);
    set_motion_of(b, kLed, true);                          // from one that does not fall to another
    EXPECT_EQ(motion_kind(*b), MotionKind::Keyframed);
    set_motion_of(b, kDynamic, true);
    EXPECT_EQ(b->motion, falling);
    EXPECT_EQ(motion_kind(*b), MotionKind::Box);
    EXPECT_EQ(mass_of(motion_of(*b)), 2);
    EXPECT_EQ(b->fixed, 0);
    Body* const made_fixed = body(info(nullptr, 2, kUnmoving));
    set_motion_of(made_fixed, kDynamic, true);             // never had a mass: stays
    EXPECT_EQ(motion_kind(*made_fixed), MotionKind::Fixed);
}
TEST_F(Bodies, APropertyKeepsItsFirstValue) {
    Body* const b = body(info(nullptr));
    set_property(b, 1, 10, 11);
    set_property(b, 7, 70, 71);
    set_property(b, 1, 99, 99);
    set_property(b, 9, 90, 91);
    ASSERT_EQ(b->properties.count, 3);
    EXPECT_EQ(property_of(b, 1)->value[0], 10u);
    uint32_t value[2];
    take_property(b, value, 7);
    EXPECT_EQ(value[0], 70u);
    EXPECT_EQ(value[1], 71u);
    EXPECT_EQ(b->properties.count, 2);
    EXPECT_EQ(property_of(b, 9)->value[1], 91u);
    take_property(b, value, 7);
    EXPECT_EQ(value[0], 0u);
}
TEST_F(Bodies, ListenersAreToldLastFirstAndLeaveTheirPlace) {
    Array list = kEmptyArray;
    for (const addr l : {10u, 20u, 30u}) add_listener(list, l);
    remove_listener(list, 20);
    add_listener(list, 40);                                // takes the empty place
    g_leaving = &list;
    tell_listeners(list, kRemoved, 5, teller());
    EXPECT_EQ(g_told, (std::vector<Told>{{30, kRemoved, 5}, {40, kRemoved, 5}, {10, kRemoved, 5}}));
    EXPECT_EQ(list.count, 3);
    g_told.clear();
    tell_listeners(list, kRemoved, 5, teller());
    EXPECT_TRUE(g_told.empty());
}
TEST_F(Bodies, ALockedWorldMakesItsChangesAfterwardsInOrder) {
    World& w = *world();
    Body *const a = body(info(box(1, 1, 1))), *const b = body(info(box(1, 1, 1)));
    const addr wa = guest::to_guest(a), wb = guest::to_guest(b);
    add_listener(a->entity_listeners, 100);
    w.lock();
    w.add(a, true);
    w.add(b, true);
    EXPECT_FALSE(w.remove(a));
    w.add_phantom(guest::alloc(16));
    EXPECT_TRUE(w.bodies().empty());
    EXPECT_EQ(w.record().pending, 4);
    EXPECT_EQ(a->users, 3);                                // its maker and two that wait
    w.unlock();
    EXPECT_EQ(w.bodies(), std::vector<addr>{wb});
    EXPECT_EQ(g_told, (std::vector<Told>{{100, kAdded, wa}, {100, kRemoved, wa}}));
    EXPECT_EQ(a->users, 1);
    EXPECT_EQ(b->users, 2);
    EXPECT_EQ(a->world, 0u);
    EXPECT_EQ(w.record().phantoms.count, 1);
    g_told.clear();
    remove_user(a);
    EXPECT_EQ(g_told, (std::vector<Told>{{100, kDeleted, wa}}));
}
TEST_F(Bodies, TheLastPhantomTakesThePlaceOfOneThatLeaves) {
    World& w = *world();
    const addr p[] = {guest::alloc(16), guest::alloc(16), guest::alloc(16)};
    for (const addr a : p) w.add_phantom(a);
    w.remove_phantom(p[0]);
    ASSERT_EQ(w.record().phantoms.count, 2);
    EXPECT_EQ(ref<addr>(w.record().phantoms.items), p[2]);
    EXPECT_EQ(ref<addr>(w.record().phantoms.items + 4), p[1]);
}
TEST_F(Bodies, OnlyWakingAndMovingWakeASleepingBody) {
    World& w = *world();
    Body* const b = body(info(box(0.5f, 0.5f, 0.5f)));
    w.add(b, false);
    ASSERT_NE(w.jolt_id(b), physics::kNoBody);
    EXPECT_TRUE(w.sleeping(b));
    set_speed(motion_of(*b), value(Vector{1, 0, 0, 0}));
    w.speeds_changed(b->motion);
    EXPECT_TRUE(w.sleeping(b));
    EXPECT_TRUE(w.jolt()->sleeping(w.jolt_id(b)));
    w.wake(b);
    EXPECT_FALSE(w.jolt()->sleeping(w.jolt_id(b)));
    w.sleep(b);
    set_place_of(b, value(Vector{3, 0, 0, 0}));
    w.moved(b);
    EXPECT_FALSE(w.sleeping(b));
    EXPECT_EQ(w.jolt()->place(w.jolt_id(b)).position.x, 3);
    w.set_motion(b, kUnmoving, true);
    EXPECT_EQ(w.jolt()->mass(w.jolt_id(b)), 0);
    w.set_motion(b, kDynamic, true);
    EXPECT_NEAR(w.jolt()->mass(w.jolt_id(b)), 2, 1e-5f);
    EXPECT_TRUE(w.remove(b));
    EXPECT_EQ(w.jolt_id(b), physics::kNoBody);
}
} // namespace
