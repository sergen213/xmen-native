#include "physics/jolt.h"

#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <algorithm>
#include <array>

namespace xmn::physics {
namespace {
// Jolt's layer of a body holds the whole filter: bits 0 to 4 layer, 5 to 9 part, 10 to 14 avoided part, 15 "never moves", 16 to 31 group.
constexpr JPH::ObjectLayer kFixed = 1u << 15;
JPH::ObjectLayer pack(Filter f, bool fixed) {
    return (f.layer & 31u) | (f.part & 31u) << 5 | (f.avoids & 31u) << 10 | (fixed ? kFixed : 0) | JPH::ObjectLayer(f.group) << 16;
}

struct Touching final : JPH::ObjectLayerPairFilter {
    std::array<uint32_t, 32> table;
    Touching() { table.fill(~0u); }
    bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override {
        if (a & b & kFixed) return false;
        if (a >> 16 && a >> 16 == b >> 16) return (a >> 5 & 31) != (b >> 10 & 31) && (b >> 5 & 31) != (a >> 10 & 31);
        return table[a & 31] >> (b & 31) & 1;
    }
};
struct Phases final : JPH::BroadPhaseLayerInterface {
    uint32_t GetNumBroadPhaseLayers() const override { return 2; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer layer) const override { return JPH::BroadPhaseLayer(layer & kFixed ? 0 : 1); }
};
struct PhasePairs final : JPH::ObjectVsBroadPhaseLayerFilter {
    bool ShouldCollide(JPH::ObjectLayer layer, JPH::BroadPhaseLayer phase) const override { return !(layer & kFixed) || phase != JPH::BroadPhaseLayer(0); }
};

struct Wanted final : JPH::ObjectLayerFilter {
    const Touching& touching;
    JPH::ObjectLayer own;
    Wanted(const Touching& t, Filter f) : touching(t), own(pack(f, false)) {}
    bool ShouldCollide(JPH::ObjectLayer other) const override { return touching.ShouldCollide(own, other); }
};
struct Accepted final : JPH::BodyFilter {
    const World::Accept& accept;
    explicit Accepted(const World::Accept& a) : accept(a) {}
    bool ShouldCollideLocked(const JPH::Body& body) const override {
        return !body.IsSensor() && (!accept || accept(body.GetID().GetIndexAndSequenceNumber()));
    }
};

// Runs inside a step, on the thread of the step.
struct Contacts final : JPH::ContactListener {
    std::vector<Contact> list;
    void note(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m, bool begins) {
        const JPH::Vec3 at = m.GetWorldSpaceContactPointOn1(0);
        const float speed = (a.GetPointVelocity(at) - b.GetPointVelocity(at)).Dot(m.mWorldSpaceNormal);
        list.push_back({a.GetID().GetIndexAndSequenceNumber(), b.GetID().GetIndexAndSequenceNumber(), from_jolt(at), from_jolt(m.mWorldSpaceNormal),
            speed, begins});
    }
    void OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m, JPH::ContactSettings&) override { note(a, b, m, true); }
    void OnContactPersisted(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m, JPH::ContactSettings&) override {
        note(a, b, m, false);
    }
};

JPH::EMotionType motion_type(Motion m) {
    return m == Motion::Fixed ? JPH::EMotionType::Static : m == Motion::Moved ? JPH::EMotionType::Kinematic : JPH::EMotionType::Dynamic;
}
uint32_t part_of(const JPH::Shape& shape, JPH::SubShapeID at) {
    JPH::SubShapeID rest;
    const JPH::Shape* leaf = shape.GetLeafShape(at, rest);
    return leaf && leaf->GetSubType() == JPH::EShapeSubType::Mesh ? static_cast<const JPH::MeshShape*>(leaf)->GetTriangleUserData(rest) : 0;
}
} // namespace

struct World::Impl {
    Touching touching;
    Phases phases;
    PhasePairs pairs;
    Contacts contacts;
    std::function<void(const Contact&)> listener;
    JPH::TempAllocatorImplWithMallocFallback memory{16 << 20};
    JPH::JobSystemSingleThreaded jobs{JPH::cMaxPhysicsJobs}; // one thread: contacts come in the same order in every run
    JPH::PhysicsSystem system;

    // The locks of Jolt are left out: the world belongs to one thread at a time.
    JPH::BodyInterface& bodies() { return system.GetBodyInterfaceNoLock(); }
    const JPH::BodyInterface& bodies() const { return system.GetBodyInterfaceNoLock(); }
    bool moves(BodyId id) const { return bodies().GetMotionType(JPH::BodyID(id)) != JPH::EMotionType::Static; }
    Hit ray_hit(const JPH::RRayCast& ray, const JPH::RayCastResult& r) const {
        const JPH::Vec3 at = ray.GetPointOnRay(r.mFraction);
        const JPH::Body& body = *system.GetBodyLockInterfaceNoLock().TryGetBody(r.mBodyID);
        JPH::Vec3 normal = body.GetWorldSpaceSurfaceNormal(r.mSubShapeID2, at);
        if (normal.Dot(ray.mDirection) > 0) normal = -normal; // the back of a triangle
        return {r.mBodyID.GetIndexAndSequenceNumber(), r.mFraction, from_jolt(at), from_jolt(normal), part_of(*body.GetShape(), r.mSubShapeID2)};
    }
    void cast_ray(const JPH::RRayCast& ray, JPH::CastRayCollector& found, Filter filter, const Accept& accept) const {
        JPH::RayCastSettings settings;
        settings.mBackFaceModeTriangles = JPH::EBackFaceMode::CollideWithBackFaces;
        settings.mTreatConvexAsSolid = false;              // a ray that starts inside a body does not hit that body
        system.GetNarrowPhaseQueryNoLock().CastRay(ray, settings, found, {}, Wanted(touching, filter), Accepted(accept));
    }
};

World::World(const Settings& settings) {
    start_jolt();
    impl_ = std::make_unique<Impl>();
    impl_->system.Init(settings.most_bodies, 0, 65536, 16384, impl_->phases, impl_->pairs, impl_->touching);
    impl_->system.SetGravity(to_jolt(settings.gravity));
    impl_->system.SetContactListener(&impl_->contacts);
}
World::~World() {
    JPH::BodyIDVector all;
    impl_->system.GetBodies(all);
    for (const JPH::BodyID id : all) remove(id.GetIndexAndSequenceNumber());
}

void World::set_touching(uint8_t layer, uint8_t other, bool touch) {
    const auto set = [&](uint32_t a, uint32_t b) {
        uint32_t& row = impl_->touching.table[a & 31];
        row = touch ? row | 1u << (b & 31) : row & ~(1u << (b & 31));
    };
    set(layer, other);
    set(other, layer);
}

BodyId World::add(const BodySettings& s) {
    if (!s.shape || (s.motion == Motion::Free && s.shape->jolt->MustBeStatic())) return kNoBody;
    JPH::BodyCreationSettings b(s.shape->jolt.GetPtr(), to_jolt(s.place.position), to_jolt(s.place.turn), motion_type(s.motion),
        pack(s.filter, s.motion == Motion::Fixed));
    b.mAllowDynamicOrKinematic = true;                     // set_motion
    if (s.shape->jolt->MustBeStatic()) {                   // a mesh has no mass of its own; as a Moved body it needs none
        b.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
        b.mMassPropertiesOverride.SetMassAndInertiaOfSolidBox(JPH::Vec3::sOne(), 1);
    } else {
        b.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
        b.mMassPropertiesOverride.mMass = std::max(s.mass, 1e-3f);
    }
    b.mFriction = s.friction;
    b.mRestitution = s.bounce;
    b.mLinearDamping = s.linear_damping;
    b.mAngularDamping = s.angular_damping;
    b.mGravityFactor = s.gravity;
    b.mIsSensor = s.area;
    b.mCollideKinematicVsNonDynamic = s.area;
    b.mUserData = s.owner;
    const JPH::BodyID id = impl_->bodies().CreateAndAddBody(b, s.motion == Motion::Fixed ? JPH::EActivation::DontActivate : JPH::EActivation::Activate);
    return id.GetIndexAndSequenceNumber();
}
void World::remove(BodyId body) {
    const JPH::BodyID id(body);
    if (!impl_->bodies().IsAdded(id)) return;
    impl_->bodies().RemoveBody(id);
    impl_->bodies().DestroyBody(id);
}
uint64_t World::owner(BodyId id) const { return impl_->bodies().GetUserData(JPH::BodyID(id)); }

Place World::place(BodyId id) const {
    JPH::RVec3 position;
    JPH::Quat turn;
    impl_->bodies().GetPositionAndRotation(JPH::BodyID(id), position, turn);
    return {from_jolt(position), from_jolt(turn)};
}
void World::set_place(BodyId id, Place to) {
    impl_->bodies().SetPositionAndRotation(JPH::BodyID(id), to_jolt(to.position), to_jolt(to.turn),
        impl_->moves(id) ? JPH::EActivation::Activate : JPH::EActivation::DontActivate);
}
void World::move_to(BodyId id, Place to, float seconds) {
    if (seconds > 0 && impl_->moves(id)) impl_->bodies().MoveKinematic(JPH::BodyID(id), to_jolt(to.position), to_jolt(to.turn), seconds);
    else set_place(id, to);
}
Vec3 World::velocity(BodyId id) const { return from_jolt(impl_->bodies().GetLinearVelocity(JPH::BodyID(id))); }
Vec3 World::angular_velocity(BodyId id) const { return from_jolt(impl_->bodies().GetAngularVelocity(JPH::BodyID(id))); }
void World::set_velocity(BodyId id, Vec3 linear, Vec3 angular) {
    impl_->bodies().SetLinearAndAngularVelocity(JPH::BodyID(id), to_jolt(linear), to_jolt(angular));
}
void World::push(BodyId id, Vec3 impulse, Vec3 at) { impl_->bodies().AddImpulse(JPH::BodyID(id), to_jolt(impulse), to_jolt(at)); }
void World::set_motion(BodyId body, Motion motion) {
    const JPH::BodyID id(body);
    const JPH::Body* b = impl_->system.GetBodyLockInterfaceNoLock().TryGetBody(id);
    if (!b || (motion == Motion::Free && b->GetShape()->MustBeStatic())) return;
    const JPH::ObjectLayer layer = b->GetObjectLayer();
    impl_->bodies().SetObjectLayer(id, motion == Motion::Fixed ? layer | kFixed : layer & ~kFixed);
    impl_->bodies().SetMotionType(id, motion_type(motion), motion == Motion::Fixed ? JPH::EActivation::DontActivate : JPH::EActivation::Activate);
}
void World::set_filter(BodyId id, Filter filter) { impl_->bodies().SetObjectLayer(JPH::BodyID(id), pack(filter, !impl_->moves(id))); }
void World::wake(BodyId id) {
    if (impl_->moves(id)) impl_->bodies().ActivateBody(JPH::BodyID(id));
}

bool World::step(float seconds) {
    if (seconds <= 0) return true;
    impl_->contacts.list.clear();
    const auto error = impl_->system.Update(seconds, 1, &impl_->memory, &impl_->jobs);
    if (impl_->listener) {
        const auto list = std::move(impl_->contacts.list); // a listener may add and remove bodies
        for (const Contact& c : list) impl_->listener(c);
    }
    return error == JPH::EPhysicsUpdateError::None;
}
void World::on_contact(std::function<void(const Contact&)> listener) { impl_->listener = std::move(listener); }

std::optional<Hit> World::cast_ray(Vec3 from, Vec3 to, Filter filter, const Accept& accept) const {
    const JPH::RRayCast ray(to_jolt(from), to_jolt(to) - to_jolt(from));
    JPH::ClosestHitCollisionCollector<JPH::CastRayCollector> found;
    impl_->cast_ray(ray, found, filter, accept);
    return found.HadHit() ? std::optional(impl_->ray_hit(ray, found.mHit)) : std::nullopt;
}
std::vector<Hit> World::cast_ray_all(Vec3 from, Vec3 to, Filter filter, const Accept& accept) const {
    const JPH::RRayCast ray(to_jolt(from), to_jolt(to) - to_jolt(from));
    JPH::ClosestHitPerBodyCollisionCollector<JPH::CastRayCollector> found;
    impl_->cast_ray(ray, found, filter, accept);
    std::vector<Hit> hits;
    for (const auto& r : found.mHits) hits.push_back(impl_->ray_hit(ray, r));
    std::ranges::sort(hits, [](const Hit& a, const Hit& b) { return a.fraction != b.fraction ? a.fraction < b.fraction : a.body < b.body; });
    return hits;
}
std::optional<Hit> World::cast_shape(const ShapeRef& shape, Place from, Vec3 to, Filter filter, const Accept& accept) const {
    if (!shape) return {};
    const auto cast = JPH::RShapeCast::sFromWorldTransform(shape->jolt.GetPtr(), JPH::Vec3::sOne(),
        JPH::RMat44::sRotationTranslation(to_jolt(from.turn), to_jolt(from.position)), to_jolt(to) - to_jolt(from.position));
    JPH::ShapeCastSettings settings;
    settings.mReturnDeepestPoint = true;                   // a start inside a body gives fraction 0 and a useful normal
    JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector> found;
    impl_->system.GetNarrowPhaseQueryNoLock().CastShape(cast, settings, JPH::RVec3::sZero(), found, {}, Wanted(impl_->touching, filter), Accepted(accept));
    if (!found.HadHit()) return {};
    const auto& r = found.mHit;
    const JPH::Body& body = *impl_->system.GetBodyLockInterfaceNoLock().TryGetBody(r.mBodyID2);
    return Hit{r.mBodyID2.GetIndexAndSequenceNumber(), r.mFraction, from_jolt(r.mContactPointOn2),
        from_jolt(-r.mPenetrationAxis.NormalizedOr(cast.mDirection.NormalizedOr(JPH::Vec3::sAxisY()))), part_of(*body.GetShape(), r.mSubShapeID2)};
}
std::vector<BodyId> World::overlaps(const ShapeRef& shape, Place at, Filter filter, const Accept& accept) const {
    std::vector<BodyId> list;
    if (!shape) return list;
    const JPH::RMat44 middle = JPH::RMat44::sRotationTranslation(to_jolt(at.turn), to_jolt(at.position)).PreTranslated(shape->jolt->GetCenterOfMass());
    JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> found;
    impl_->system.GetNarrowPhaseQueryNoLock().CollideShape(shape->jolt.GetPtr(), JPH::Vec3::sOne(), middle, {}, JPH::RVec3::sZero(), found, {},
        Wanted(impl_->touching, filter), Accepted(accept));
    for (const auto& r : found.mHits) list.push_back(r.mBodyID2.GetIndexAndSequenceNumber());
    std::ranges::sort(list);
    list.erase(std::ranges::unique(list).begin(), list.end());
    return list;
}
} // namespace xmn::physics
