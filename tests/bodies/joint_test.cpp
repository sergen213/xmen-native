// Our joints and ragdolls, made up: each kind of joint data, joints in a world and its queue, a ragdoll made, put in, taken out and deleted, and the
// frame of a body moved to its joint. No original code or data is needed.
#include "bodies/ragdoll_objects.h"
#include "bodies/shape.h"
#include <gtest/gtest.h>
#include <cmath>
#include <memory>
#include <vector>

using namespace xmn;
using namespace xmn::bodies;
using guest::addr, guest::ref;
namespace {
class Joints : public testing::Test {
protected:
    static void SetUpTestSuite() { ASSERT_TRUE(guest::init_memory()); }
    void SetUp() override {
        const auto take = [](uint32_t bytes, uint32_t) { return guest::alloc(bytes); };
        const auto give = [](addr, uint32_t, uint32_t) {};
        use_heap({take, give});
        use_body_heap({take, give});
        use_tell([](addr, uint32_t, addr) {});
    }
    template <class T> static T* value(const T& v) {
        T* const to = guest::ptr<T>(guest::alloc(sizeof(T)));
        *to = v;
        return to;
    }
    static addr counted(uint32_t bytes) {                  // memory as the game hands it to a constructor
        const addr memory = guest::alloc(bytes);
        ref<uint16_t>(memory + 4) = uint16_t(bytes);
        return memory;
    }
    static Body* body(float y, uint8_t motion = kDynamic) {
        BodyInfo* const i = value(BodyInfo{});
        start_body_info(i);
        i->shape = guest::to_guest(make_box(allocate(0x20), value(Vector{0.2f, 0.2f, 0.2f, 0}), 0));
        i->mass = 1, i->motion = motion, i->place = {0, y, 0, 0};
        i->inertia[0] = {0.03f, 0, 0, 0}, i->inertia[1] = {0, 0.03f, 0, 0}, i->inertia[2] = {0, 0, 0.03f, 0};
        return make_body(counted(sizeof(Body)), i);
    }
    static World* world() {
        WorldRecord* const r = value(WorldRecord{});
        r->gravity = {0, -10, 0, 0};
        r->phantoms = r->listeners = kEmptyArray;
        static std::vector<std::unique_ptr<World>> all;
        return all.emplace_back(std::make_unique<World>(guest::to_guest(r), true)).get();
    }
    // The child hangs half a metre below the joint, the parent stands half a metre above it.
    static RagdollJointData* ragdoll_data() {
        RagdollJointData* const d = start_ragdoll_data(counted(0x90));
        d->a = {{0, 0.5f, 0, 0}, {1, 0, 0, 0}, {0, 1, 0, 0}};
        d->b = {{0, -0.5f, 0, 0}, {1, 0, 0, 0}, {0, 1, 0, 0}};
        d->cone = 3, d->tilt_from = -1.5f, d->tilt_to = 1.5f, d->turn_from = -3, d->turn_to = 3;
        return d;
    }
    static LimitedHingeData* limited_data() {
        LimitedHingeData* const d = start_limited_hinge(counted(0x90));
        d->at_a = {0, 0.5f, 0, 0}, d->at_b = {0, -0.5f, 0, 0};
        d->axis_a = d->axis_b = {0, 0, 1, 0};
        d->side_a = d->side_b = {1, 0, 0, 0};
        return d;
    }
    static HingeData* hinge_data() {
        HingeData* const d = start_hinge(counted(0x60));
        place_hinge(d, value(Vector{0, 0.5f, 0, 0}), value(Vector{0, -0.5f, 0, 0}), value(Vector{0, 0, 3, 0}), value(Vector{0, 0, 2, 0}));
        return d;
    }
    static Joint* join(Body* child, Body* parent, JointData* data) {
        Joint* const j = make_joint(counted(0x28), child, parent, data, 1);
        remove_user(data);                                 // as the game does: the joint holds it
        return j;
    }
    // How far the child's end of the joint is from the parent's after a while, when it was pushed aside first.
    static float apart_after_a_swing(World& w, Body* child) {
        physics::World& jolt = *w.jolt();
        jolt.set_velocity(w.jolt_id(child), {2, 0, 0}, {});
        for (int i = 0; i < 90; ++i) jolt.step(1.0f / 60);
        const physics::Place at = jolt.place(w.jolt_id(child));
        const physics::Quat q = at.turn;                   // the child's end: (0, 0.5, 0) turned
        const float x = at.position.x + (q.x * q.y - q.w * q.z), y = at.position.y + 0.5f * (1 - 2 * (q.x * q.x + q.z * q.z)),
                    z = at.position.z + (q.y * q.z + q.w * q.x);
        return std::hypot(x, y + 0.5f, z);                 // the parent stands in the origin
    }
};

TEST_F(Joints, TheDataOfEachKindLieWhereTheOriginalHasThem) {
    const RagdollJointData* const r = start_ragdoll_data(counted(0x90));
    const LimitedHingeData* const l = start_limited_hinge(counted(0x90));
    const HingeData* const h = start_hinge(counted(0x60));
    EXPECT_EQ(kind_of_data(*r), JointKind::Ragdoll);
    EXPECT_EQ(kind_of_data(*l), JointKind::LimitedHinge);
    EXPECT_EQ(kind_of_data(*h), JointKind::Hinge);
    for (const JointData* d : {static_cast<const JointData*>(r), static_cast<const JointData*>(l), static_cast<const JointData*>(h)}) {
        EXPECT_EQ(d->users, 1);
    }
    EXPECT_EQ(r->angles, 1);
    EXPECT_FLOAT_EQ(ref<float>(guest::to_guest(r) + 0x70), 1.0f);       // cone
    EXPECT_FLOAT_EQ(ref<float>(guest::to_guest(r) + 0x7c), -0.5236f);   // turn
    EXPECT_FLOAT_EQ(ref<float>(guest::to_guest(l) + 0x0c), -3.14159274f);
    EXPECT_EQ(guest::to_guest(&l->at_b), guest::to_guest(l) + 0x60);
    EXPECT_EQ(guest::to_guest(&h->at_b), guest::to_guest(h) + 0x40);
    EXPECT_EQ(guest::to_guest(&r->b), guest::to_guest(r) + 0x40);
}
TEST_F(Joints, TheSideOfAHingeWithoutLimitsIsAtRightAnglesToItsAxis) {
    for (const Vector axis : {Vector{3, 1, 2, 0}, Vector{1, 3, 2, 0}, Vector{2, 3, 1, 0}, Vector{1, 1, 0, 0}, Vector{0, 0, 5, 0}, Vector{2, 2, 2, 0}}) {
        HingeData* const d = start_hinge(counted(0x60));
        place_hinge(d, value(Vector{1, 2, 3, 0}), value(Vector{4, 5, 6, 0}), value(axis), value(axis));
        const Vector &s = d->side_a, &t = d->third_a, &b = d->axis_b;
        EXPECT_NEAR(s.x * b.x + s.y * b.y + s.z * b.z, 0, 1e-6f);
        EXPECT_NEAR(s.x * s.x + s.y * s.y + s.z * s.z, 1, 1e-6f);
        const auto jolt = jolt_joint(*d);                  // the axis is only kept as side and third
        ASSERT_TRUE(jolt);
        EXPECT_NEAR(jolt->second.axis.x, b.x, 1e-6f);
        EXPECT_NEAR(jolt->second.axis.y, b.y, 1e-6f);
        EXPECT_NEAR(jolt->second.axis.z, b.z, 1e-6f);
        EXPECT_NEAR(t.x * s.x + t.y * s.y + t.z * s.z, 0, 1e-6f);
        EXPECT_EQ(d->at_b.y, 5);
    }
}
TEST_F(Joints, AJointHoldsItsBodiesAndItsData) {
    Body *const child = body(-1), *const parent = body(0);
    RagdollJointData* const data = ragdoll_data();
    Joint* const j = make_joint(counted(0x28), child, parent, data, 1);
    EXPECT_EQ(child->users, 2);
    EXPECT_EQ(parent->users, 2);
    EXPECT_EQ(data->users, 2);
    EXPECT_EQ(j->owner, 0u);
    remove_user(j);
    EXPECT_EQ(child->users, 1);
    EXPECT_EQ(data->users, 1);
}
TEST_F(Joints, EveryKindKeepsItsBodiesTogether) {
    for (int kind = 0; kind < 3; ++kind) {
        World* const w = world();
        Body *const parent = body(0, kUnmoving), *const child = body(-1);
        w->add(parent, true);
        w->add(child, true);
        JointData* const data = kind == 0 ? static_cast<JointData*>(ragdoll_data()) : kind == 1 ? static_cast<JointData*>(limited_data()) : hinge_data();
        w->add_joint(join(child, parent, data));
        EXPECT_LT(apart_after_a_swing(*w, child), 0.02f) << "kind " << kind;
    }
}
TEST_F(Joints, ABodyMadeAnewInJoltKeepsItsJoints) {
    World* const w = world();
    Body *const parent = body(0, kUnmoving), *const child = body(-1);
    w->add(parent, true);
    w->add(child, true);
    w->add_joint(join(child, parent, ragdoll_data()));
    w->set_motion(child, kLed, true);                      // Jolt's body is made again, twice
    w->set_motion(child, kDynamic, true);
    EXPECT_LT(apart_after_a_swing(*w, child), 0.02f);
}
TEST_F(Joints, InALockedWorldTheyWaitAndABodyThatLeavesTakesThemOut) {
    World* const w = world();
    Body *const parent = body(0), *const child = body(-1);
    w->add(parent, true);
    w->add(child, true);
    Joint* const j = join(child, parent, ragdoll_data());
    w->lock();
    w->add_joint(j);
    EXPECT_EQ(j->owner, 0u);
    EXPECT_EQ(j->users, 2);                                // the queue holds it
    EXPECT_EQ(w->holds(guest::to_guest(child)), 0);
    w->unlock();
    EXPECT_EQ(j->owner, guest::to_guest(&w->record()));
    ASSERT_EQ(w->joints().size(), 1u);
    w->lock();
    EXPECT_FALSE(w->remove_joint(j));
    w->unlock();
    EXPECT_EQ(j->owner, 0u);
    EXPECT_TRUE(w->joints().empty());
    w->add_joint(j);
    w->remove(child);
    EXPECT_TRUE(w->joints().empty());
    EXPECT_EQ(j->owner, 0u);
    EXPECT_EQ(j->users, 1);
}
TEST_F(Joints, ARagdollIsMadePutInTakenOutAndDeleted) {
    World* const w = world();
    std::vector<Body*> bodies{body(0), body(-1), body(-2)};
    std::vector<Joint*> joints{join(bodies[1], bodies[0], ragdoll_data()), join(bodies[2], bodies[1], limited_data())};
    const auto array = [](const auto& of) {
        Array a = kEmptyArray;
        for (auto* one : of) ref<addr>(append(a, 4)) = guest::to_guest(one);
        return a;
    };
    zge::Skeleton* const skeleton = value(zge::Skeleton{});
    skeleton->count = 3;
    RagdollInstance* const r = make_ragdoll(counted(0x24), array(bodies), array(joints), guest::to_guest(skeleton));
    EXPECT_EQ(r->bodies.count, 3);
    EXPECT_EQ(r->joints.count, 2);
    EXPECT_EQ(bodies[1]->users, 4);                        // itself, two joints, the ragdoll
    EXPECT_EQ(joints[0]->users, 2);
    EXPECT_EQ(take_ragdoll(r), 1u);                        // it is in no world
    EXPECT_EQ(put_ragdoll(r, *w, true), 0u);
    EXPECT_EQ(put_ragdoll(r, *w, true), 1u);
    EXPECT_EQ(w->bodies(), (std::vector<addr>{guest::to_guest(bodies[0]), guest::to_guest(bodies[1]), guest::to_guest(bodies[2])}));
    EXPECT_EQ(w->joints().size(), 2u);
    EXPECT_EQ(joints[1]->users, 3);
    EXPECT_EQ(take_ragdoll(r), 0u);
    EXPECT_TRUE(w->bodies().empty());
    EXPECT_TRUE(w->joints().empty());
    EXPECT_EQ(joints[1]->owner, 0u);
    for (Body* const b : bodies) remove_user(b);           // as the game ends a ragdoll: its own users first
    for (Joint* const j : joints) remove_user(j);
    remove_user(r);
    EXPECT_EQ(bodies[1]->users, 0);
    EXPECT_EQ(joints[1]->users, 0);
}
TEST_F(Joints, AFrameMovesWithoutMovingTheShapeInTheWorld) {
    Body* const b = body(1);
    const addr old = b->shape;
    Box before, after;
    const auto box_in_world = [&](Box& to) { bounds(guest::ptr<Shape>(b->shape), &motion_of(*b).sweep.now, 0, &to); };
    box_in_world(before);
    const zge::rotations::BonePlace pivot{{0, 0.5f, 0, 0}, {0, 0, 0, 1}, {1, 1, 1, 1}};
    EXPECT_TRUE(move_frame(b, pivot));
    EXPECT_FLOAT_EQ(motion_of(*b).sweep.now.row[3].y, 1.5f);
    EXPECT_FLOAT_EQ(motion_of(*b).sweep.centre[1].y, 1.0f); // the mass stays where it was
    ASSERT_NE(b->shape, old);
    EXPECT_EQ(kind_of(guest::ptr<Shape>(b->shape)), Kind::Shifted); // a box that is only shifted stays straight
    box_in_world(after);
    EXPECT_NEAR(after.low.y, before.low.y, 1e-6f);
    EXPECT_NEAR(after.high.x, before.high.x, 1e-6f);
    const addr moved = b->shape;
    EXPECT_FALSE(move_frame(b, {{0, 0, 0, 0}, {0, 0, 0, 1}, {1, 1, 1, 0}}));
    EXPECT_EQ(b->shape, moved);
}
TEST_F(Joints, AShapeAndItsPlaceBecomeOneShapeWhereAKindSaysBoth) {
    const auto place = [](float angle, float y) {          // turned round z, then shifted
        alignas(16) Matrix m{{{std::cos(angle), std::sin(angle), 0, 0}, {-std::sin(angle), std::cos(angle), 0, 0}, {0, 0, 1, 0}, {0, y, 0, 0}}};
        return m;
    };
    Shape* const box = make_box(allocate(0x20), value(Vector{1, 2, 3, 0}), 0);
    Shape* const capsule = make_capsule(allocate(0x30), value(Vector{0, 0, 0, 0}), value(Vector{1, 0, 0, 0}), 0.25f);
    Shape* const round = make_sphere(allocate(0x10), 1);
    Shape* const same = placed_shape(place(0, 0), box, &allocate);
    EXPECT_EQ(same, box);
    EXPECT_EQ(box->users, 2);
    EXPECT_EQ(kind_of(placed_shape(place(0, 1), box, &allocate)), Kind::Shifted);
    Shape* const turned = placed_shape(place(1, 1), box, &allocate);
    ASSERT_EQ(kind_of(turned), Kind::Placed);
    EXPECT_EQ(kind_of(placed_shape(place(1, 1), round, &allocate)), Kind::Shifted); // a turned sphere is the same
    const auto* const moved = static_cast<const CapsuleShape*>(placed_shape(place(1.57079633f, 2), capsule, &allocate));
    ASSERT_EQ(kind_of(moved), Kind::Capsule);
    EXPECT_NEAR(moved->to.x, 0, 1e-6f);
    EXPECT_NEAR(moved->to.y, 3, 1e-6f);
    Shape* const twice = placed_shape(place(1, 1), turned, &allocate); // a place around a placed shape: one place
    ASSERT_EQ(kind_of(twice), Kind::Placed);
    EXPECT_EQ(static_cast<const PlacedShape*>(twice)->inner.get(), box);
}
} // namespace
