#include "physics/jolt.h"

#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/Shape/SubShapeIDPair.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/CompoundShape.h>
#include <Jolt/Physics/Collision/Shape/DecoratedShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/OffsetCenterOfMassShape.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <algorithm>
#include <array>
#include <map>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

namespace xmn::physics {
namespace {
// Jolt's layer of a body holds the whole filter: bits 0 to 4 layer, 5 to 9 part, 10 to 14 avoided part, 15 "never moves", 16 to 31 group.
constexpr JPH::ObjectLayer kFixed = 1u << 15;
JPH::ObjectLayer pack(Filter f, bool fixed) {
    return (f.layer & 31u) | (f.part & 31u) << 5 | (f.avoids & 31u) << 10 | (fixed ? kFixed : 0) | JPH::ObjectLayer(f.group) << 16;
}

Filter unpack(JPH::ObjectLayer l) { return {uint8_t(l & 31), uint16_t(l >> 16), uint8_t(l >> 5 & 31), uint8_t(l >> 10 & 31)}; }

struct Touching final : JPH::ObjectLayerPairFilter {
    std::array<uint32_t, 32> table;
    Touching() { table.fill(~0u); }
    bool ShouldCollide(JPH::ObjectLayer a, JPH::ObjectLayer b) const override {
        if (a & b & kFixed) return false;
        return touches(table, unpack(a), unpack(b));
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
    bool all;
    Wanted(const Touching& t, Filter f) : touching(t), own(pack(f, false)), all(f.all) {}
    bool ShouldCollide(JPH::ObjectLayer other) const override { return all || touching.ShouldCollide(own, other); }
};
struct Accepted final : JPH::BodyFilter {
    const World::Accept& accept;
    explicit Accepted(const World::Accept& a) : accept(a) {}
    bool ShouldCollideLocked(const JPH::Body& body) const override {
        return !body.IsSensor() && (!accept || accept(body.GetID().GetIndexAndSequenceNumber()));
    }
};

} // namespace

uint32_t part_of(const JPH::Shape& whole, JPH::SubShapeID at) {
    uint32_t part = kNoPart;
    for (const JPH::Shape* s = &whole;;) switch (s->GetSubType()) {
    case JPH::EShapeSubType::Mesh: return static_cast<const JPH::MeshShape*>(s)->GetTriangleUserData(at);
    case JPH::EShapeSubType::StaticCompound: {
        const auto& list = static_cast<const JPH::CompoundShape&>(*s);
        JPH::SubShapeID rest;
        const uint32_t n = list.GetSubShapeIndexFromID(at, rest);
        part = list.GetCompoundUserData(n);
        s = list.GetSubShape(n).mShape;
        at = rest;
        break;
    }
    case JPH::EShapeSubType::OffsetCenterOfMass: s = static_cast<const JPH::DecoratedShape*>(s)->GetInnerShape(); break;
    case JPH::EShapeSubType::RotatedTranslated:
        if (const uint64_t n = s->GetUserData()) part = uint32_t(n - 1); // together() with one shape
        s = static_cast<const JPH::DecoratedShape*>(s)->GetInnerShape();
        break;
    default: return part;
    }
}
namespace {

// ---- slice 3: touches that begin, last and end -----------------------------------------------------------------------------------------
struct Touches {
    struct Live {
        Touch touch;
        uint64_t first_order = 0, second_order = 0;        // when the two came into the world
        uint32_t seen = 0;                                 // the step that last found it
        bool refused = false, gone = false, asleep = false;
    };
    struct Event { TouchPhase what; Live live; };
    bool wanted = false;
    std::function<void(TouchPhase, const Touch&)> listener;
    std::function<bool(const Touch&)> ask;
    std::unordered_map<JPH::SubShapeIDPair, Live> live;
    std::unordered_map<BodyId, uint64_t> order;
    std::vector<Event> events;
    uint64_t last_order = 0;
    uint32_t step = 0;
    JPH::Vec3 gravity = JPH::Vec3::sZero();               // of the step under way
    float seconds = 0;

    // The points of the manifold, the deepest first, with the speed towards each other that they have without what gravity has added in this step.
    void take_points(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m, Touch& t) const {
        struct Point { float depth, speed; JPH::Vec3 place; };
        std::array<Point, 4> points;
        const uint32_t n = std::min<uint32_t>(uint32_t(m.mRelativeContactPointsOn1.size()), uint32_t(points.size()));
        const auto fall = [this](const JPH::Body& body) {
            return body.IsDynamic() ? gravity * (body.GetMotionProperties()->GetGravityFactor() * seconds) : JPH::Vec3::sZero();
        };
        const JPH::Vec3 added = fall(a) - fall(b);
        for (uint32_t i = 0; i < n; ++i) {
            const JPH::Vec3 place = m.GetWorldSpaceContactPointOn1(i);
            points[i] = {(place - m.GetWorldSpaceContactPointOn2(i)).Dot(m.mWorldSpaceNormal),
                (a.GetPointVelocity(place) - b.GetPointVelocity(place) - added).Dot(m.mWorldSpaceNormal), place};
        }
        std::stable_sort(points.begin(), points.begin() + n, [](const Point& x, const Point& y) { return x.depth > y.depth; });
        t.points = uint8_t(n);
        for (uint32_t i = 0; i < n; ++i) t.places[i] = from_jolt(points[i].place), t.speeds[i] = points[i].speed;
        t.place = t.places[0], t.speed = t.speeds[0];
    }
    void found(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m, JPH::ContactSettings& settings) {
        const JPH::SubShapeIDPair key(a.GetID(), m.mSubShapeID1, b.GetID(), m.mSubShapeID2);
        const auto [at, fresh] = live.try_emplace(key);
        Live& l = at->second;
        BodyId first = a.GetID().GetIndexAndSequenceNumber(), second = b.GetID().GetIndexAndSequenceNumber();
        Touch t{first, second, part_of(*a.GetShape(), m.mSubShapeID1), part_of(*b.GetShape(), m.mSubShapeID2), {}, from_jolt(m.mWorldSpaceNormal)};
        take_points(a, b, m, t);
        uint64_t first_order = order[first], second_order = order[second];
        if (second_order < first_order) {
            std::swap(t.first, t.second), std::swap(t.first_part, t.second_part), std::swap(first_order, second_order);
            t.normal = {-t.normal.x, -t.normal.y, -t.normal.z};
        }
        const bool asked = fresh || l.refused;
        t.before = asked ? 0 : l.touch.points;
        l.touch = t, l.first_order = first_order, l.second_order = second_order, l.seen = step, l.gone = l.asleep = false;
        if (asked) l.refused = ask && !ask(t);
        if (l.refused) settings.mIsSensor = true;
        else events.push_back({asked ? TouchPhase::Begins : TouchPhase::Lasts, l});
    }
    void lost(const JPH::SubShapeIDPair& key) {
        if (const auto at = live.find(key); at != live.end()) at->second.gone = true;
    }
    // After the step: what was lost ends, unless both bodies only went to sleep.
    void finish(const std::function<bool(BodyId)>& awake) {
        for (auto at = live.begin(); at != live.end();) {
            Live& l = at->second;
            const bool moving = awake(l.touch.first) || awake(l.touch.second);
            if (l.gone && !moving) l.gone = false, l.asleep = true;
            if (l.gone || (l.asleep && l.seen != step && moving)) {
                ended(l);
                at = live.erase(at);
            } else ++at;
        }
    }
    void ended(Live& l) {
        if (l.refused) return;
        l.touch.before = l.touch.points, l.touch.points = 0;
        events.push_back({TouchPhase::Ends, l});
    }
    void end_all_of(BodyId body) {
        for (auto at = live.begin(); at != live.end();) {
            Live& l = at->second;
            if (l.touch.first != body && l.touch.second != body) { ++at; continue; }
            ended(l);
            at = live.erase(at);
        }
        order.erase(body);
    }
    void tell() {
        std::vector<Event> now;
        now.swap(events);                                  // a listener may remove bodies
        std::ranges::sort(now, {}, [](const Event& e) {
            return std::tuple(e.live.first_order, e.live.second_order, e.live.touch.first_part, e.live.touch.second_part, e.what);
        });
        if (listener)
            for (const Event& e : now) listener(e.what, e.live.touch);
    }
};
// ---- end of slice 3 ----------------------------------------------------------------------------------------------------------------------

// Runs inside a step, on the thread of the step.
struct Contacts final : JPH::ContactListener {
    std::vector<Contact> list;
    std::unordered_set<BodyId> ghosts;
    Touches touches;
    JPH::ValidateResult OnContactValidate(const JPH::Body& a, const JPH::Body& b, JPH::RVec3Arg, const JPH::CollideShapeResult&) override {
        return !ghosts.empty() && (ghosts.contains(a.GetID().GetIndexAndSequenceNumber()) || ghosts.contains(b.GetID().GetIndexAndSequenceNumber()))
            ? JPH::ValidateResult::RejectAllContactsForThisBodyPair : JPH::ValidateResult::AcceptAllContactsForThisBodyPair;
    }
    void note(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m, bool begins) {
        const JPH::Vec3 at = m.GetWorldSpaceContactPointOn1(0);
        const float speed = (a.GetPointVelocity(at) - b.GetPointVelocity(at)).Dot(m.mWorldSpaceNormal);
        list.push_back({a.GetID().GetIndexAndSequenceNumber(), b.GetID().GetIndexAndSequenceNumber(), from_jolt(at), from_jolt(m.mWorldSpaceNormal),
            speed, begins});
    }
    void OnContactAdded(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m, JPH::ContactSettings& s) override {
        note(a, b, m, true);
        if (touches.wanted) touches.found(a, b, m, s);
    }
    void OnContactPersisted(const JPH::Body& a, const JPH::Body& b, const JPH::ContactManifold& m, JPH::ContactSettings& s) override {
        note(a, b, m, false);
        if (touches.wanted) touches.found(a, b, m, s);
    }
    void OnContactRemoved(const JPH::SubShapeIDPair& pair) override { touches.lost(pair); }
};

JPH::EMotionType motion_type(Motion m) {
    return m == Motion::Fixed ? JPH::EMotionType::Static : m == Motion::Moved ? JPH::EMotionType::Kinematic : JPH::EMotionType::Dynamic;
}
JPH::RMat44 middle_of(const ShapeRef& shape, Place at) {
    return JPH::RMat44::sRotationTranslation(to_jolt(at.turn), to_jolt(at.position)).PreTranslated(shape->jolt->GetCenterOfMass());
}
JPH::RShapeCast cast_of(const ShapeRef& shape, Place from, Vec3 to) {
    return JPH::RShapeCast::sFromWorldTransform(shape->jolt.GetPtr(), JPH::Vec3::sOne(), JPH::RMat44::sRotationTranslation(to_jolt(from.turn), to_jolt(from.position)),
        to_jolt(to) - to_jolt(from.position));
}
} // namespace

namespace {
// ---- rest by samples (0x705050, 0x709910, 0x709a10) ----------------------------------------------------------------------------------------
struct Look { JPH::Vec3 place; JPH::Quat turn; uint8_t passed = 0; bool seen = false; };
struct LookKind { float every, most_move, most_turn; };   // most_turn: of the quaternion, times the radius of the body
constexpr LookKind kOften{0.2f, 0.01f, 0.005f}, kSeldom{10.f, 0.1f, 0.2f};
constexpr uint8_t kLooksToRest = 5;
struct Resting {
    float often = 0, seldom = 0;                           // since the last look
    struct Both { Look often, seldom; };
    std::unordered_map<BodyId, Both> bodies;               // the falling ones that are awake
};

constexpr float kMostSkin = 0.06f;                         // of one body, for the search of pairs
// Moves the surfaces of both bodies outwards by their skin.
class Thicker final : public JPH::CollideShapeCollector {
public:
    Thicker(JPH::CollideShapeCollector& to, float first, float second) : to_(to), first_(first), second_(second) { ResetEarlyOutFraction(to.GetEarlyOutFraction() + first + second); }
    void AddHit(const JPH::CollideShapeResult& hit) override {
        JPH::CollideShapeResult h = hit;
        const JPH::Vec3 n = h.mPenetrationAxis.NormalizedOr(JPH::Vec3::sAxisY()), out = n * first_, back = n * second_; // from the first to the second
        h.mContactPointOn1 += out;
        h.mContactPointOn2 -= back;
        h.mPenetrationDepth += first_ + second_;
        for (JPH::Vec3& v : h.mShape1Face) v += out;
        for (JPH::Vec3& v : h.mShape2Face) v -= back;
        to_.SetContext(GetContext());
        to_.AddHit(h);
        if (to_.ShouldEarlyOut()) ForceEarlyOut(); else UpdateEarlyOutFraction(to_.GetEarlyOutFraction() + first_ + second_);
    }
private:
    JPH::CollideShapeCollector& to_;
    float first_, second_;
};
} // namespace

struct World::Impl {
    using Accept = World::Accept;
    Touching touching;
    Phases phases;
    PhasePairs pairs;
    Contacts contacts;
    std::function<void(const Contact&)> listener;
    std::map<float, uint32_t> skins{{0.f, 1}};             // how many bodies have which; 0 is always asked for
    std::unordered_map<BodyId, float> skin_of;
    Resting resting;
    bool rest_by_samples = false;
    struct Held { JPH::Ref<JPH::TwoBodyConstraint> joint; BodyId first, second; };
    std::map<JointId, Held> joints;
    JointId last_joint = kNoJoint;
    JPH::TempAllocatorImplWithMallocFallback memory{16 << 20};
    JPH::JobSystemSingleThreaded jobs{JPH::cMaxPhysicsJobs}; // one thread: contacts come in the same order in every run
    JPH::PhysicsSystem system;

    // Looks whether the falling bodies lie still, and lets those groups sleep that have long enough. After a step, with its contacts.
    void rest(float seconds) {
        resting.often += seconds, resting.seldom += seconds;
        const bool often = resting.often > kOften.every, seldom = !often && resting.seldom > kSeldom.every;
        if (!often && !seldom) return;
        const LookKind& kind = often ? kOften : kSeldom;
        (often ? resting.often : resting.seldom) -= kind.every;
        JPH::BodyIDVector active;
        system.GetActiveBodies(JPH::EBodyType::RigidBody, active);
        std::ranges::sort(active, {}, [](JPH::BodyID id) { return id.GetIndexAndSequenceNumber(); });
        active.erase(std::remove_if(active.begin(), active.end(), [this](JPH::BodyID id) { return bodies().GetMotionType(id) != JPH::EMotionType::Dynamic; }), active.end());
        const auto place_in = [&active](BodyId id) -> int32_t {
            const auto at = std::ranges::lower_bound(active, id, {}, [](JPH::BodyID i) { return i.GetIndexAndSequenceNumber(); });
            return at != active.end() && at->GetIndexAndSequenceNumber() == id ? int32_t(at - active.begin()) : -1;
        };
        std::erase_if(resting.bodies, [&](const auto& entry) { return place_in(entry.first) < 0; });
        std::vector<uint32_t> group(active.size());        // union and find over what touches and what is joined
        for (uint32_t i = 0; i < group.size(); ++i) group[i] = i;
        const auto root = [&group](uint32_t i) {
            while (group[i] != i) i = group[i] = group[group[i]];
            return i;
        };
        const auto link = [&](BodyId a, BodyId b) {
            const int32_t i = place_in(a), j = place_in(b);
            if (i >= 0 && j >= 0) group[root(uint32_t(i))] = root(uint32_t(j));
        };
        for (const Contact& c : contacts.list) link(c.first, c.second);
        for (const auto& [id, held] : joints) link(held.first, held.second);
        std::vector<bool> still(active.size(), true);
        for (uint32_t i = 0; i < active.size(); ++i) {
            const JPH::Body& body = *system.GetBodyLockInterfaceNoLock().TryGetBody(active[i]);
            Resting::Both& both = resting.bodies[active[i].GetIndexAndSequenceNumber()];
            Look& look = often ? both.often : both.seldom;
            const JPH::Vec3 place(body.GetCenterOfMassPosition());
            const JPH::Quat turn = body.GetRotation();
            const float radius = body.GetShape()->GetLocalBounds().GetExtent().Length();
            const JPH::Vec4 off = turn.GetXYZW() - (turn.Dot(look.turn) < 0 ? -1.f : 1.f) * look.turn.GetXYZW();
            if (look.seen && (place - look.place).LengthSq() < kind.most_move * kind.most_move && off.LengthSq() * radius * radius < kind.most_turn * kind.most_turn)
                look.passed = std::min<uint8_t>(look.passed + 1, kLooksToRest);
            else
                look = {place, turn, 0, true};
            if (look.passed < kLooksToRest) still[root(i)] = false;
        }
        JPH::BodyIDVector sleeping;
        for (uint32_t i = 0; i < active.size(); ++i)
            if (still[root(i)]) sleeping.push_back(active[i]);
        if (!sleeping.empty()) bodies().DeactivateBodies(sleeping.data(), int(sleeping.size()));
    }

    void for_each_skin(auto&& f) const { for (const auto& [skin, count] : skins) f(skin); }
    Accept with_skin(float skin, const Accept& accept) const {
        if (skins.size() == 1) return accept;
        return [this, skin, &accept](BodyId id) {
            const auto at = skin_of.find(id);
            return (at == skin_of.end() ? 0.f : at->second) == skin && (!accept || accept(id));
        };
    }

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
    std::vector<Hit> sorted(const JPH::RRayCast& ray, std::span<const JPH::RayCastResult> found) const {
        std::vector<Hit> hits;
        hits.reserve(found.size());
        for (const auto& r : found) hits.push_back(ray_hit(ray, r));
        std::ranges::sort(hits, {}, [](const Hit& h) { return std::tuple(h.fraction, h.body, h.part); });
        return hits;
    }
    uint32_t part_at(JPH::BodyID id, JPH::SubShapeID at) const { return part_of(*system.GetBodyLockInterfaceNoLock().TryGetBody(id)->GetShape(), at); }
    Hit shape_hit(const JPH::RShapeCast& cast, const JPH::ShapeCastResult& r) const {
        return {r.mBodyID2.GetIndexAndSequenceNumber(), r.mFraction, from_jolt(r.mContactPointOn2),
            from_jolt(-r.mPenetrationAxis.NormalizedOr(cast.mDirection.NormalizedOr(JPH::Vec3::sAxisY()))), part_at(r.mBodyID2, r.mSubShapeID2),
            from_jolt(r.mContactPointOn1)};
    }
    void cast_shape(const JPH::RShapeCast& cast, JPH::CastShapeCollector& found, Filter filter, const Accept& accept) const {
        JPH::ShapeCastSettings settings;
        settings.mReturnDeepestPoint = true;               // a start inside a body gives fraction 0 and a useful normal
        settings.mBackFaceModeTriangles = settings.mBackFaceModeConvex = JPH::EBackFaceMode::CollideWithBackFaces;
        settings.mActiveEdgeMode = JPH::EActiveEdgeMode::CollideWithAll;
        system.GetNarrowPhaseQueryNoLock().CastShape(cast, settings, JPH::RVec3::sZero(), found, {}, Wanted(touching, filter), Accepted(accept));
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
    JPH::PhysicsSettings how = impl_->system.GetPhysicsSettings();
    how.mSpeculativeContactDistance = settings.look_ahead + 2 * kMostSkin;
    impl_->system.SetPhysicsSettings(how);
    impl_->rest_by_samples = settings.as_original;
    // As the original combines them (0x704620): the middle of the two, also of the bounces (Jolt takes the larger).
    impl_->system.SetCombineRestitution([](const JPH::Body& a, const JPH::SubShapeID&, const JPH::Body& b, const JPH::SubShapeID&) {
        return std::sqrt(a.GetRestitution() * b.GetRestitution());
    });
    impl_->system.SetSimCollideBodyVsBody([impl = impl_.get(), ahead = settings.look_ahead](const JPH::Body& a, const JPH::Body& b, JPH::Mat44Arg at, JPH::Mat44Arg bt, JPH::CollideShapeSettings& s,
        JPH::CollideShapeCollector& found, const JPH::ShapeFilter& filter) {
        if (a.IsSensor() || b.IsSensor()) return JPH::PhysicsSystem::sDefaultSimCollideBodyVsBody(a, b, at, bt, s, found, filter); // as things are, not as they will be
        const auto skin = [impl](const JPH::Body& body) { const auto i = impl->skin_of.find(body.GetID().GetIndexAndSequenceNumber()); return i == impl->skin_of.end() ? 0.f : i->second; };
        const float first = skin(a), second = skin(b);
        s.mMaxSeparationDistance = ahead + first + second;
        Thicker thicker(found, first, second);
        JPH::PhysicsSystem::sDefaultSimCollideBodyVsBody(a, b, at, bt, s, thicker, filter);
    });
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
    JPH::ShapeRefC shape = s.shape->jolt;
    if (s.weight) {                                        // Jolt puts the centre of the mass where the shape has it
        const JPH::Vec3 off = to_jolt(s.weight->centre) - shape->GetCenterOfMass();
        if (!off.IsNearZero(1e-10f)) shape = new JPH::OffsetCenterOfMassShape(shape, off);
    }
    JPH::BodyCreationSettings b(shape, to_jolt(s.place.position), to_jolt(s.place.turn), motion_type(s.motion),
        pack(s.filter, s.motion == Motion::Fixed));
    b.mAllowDynamicOrKinematic = true;                     // set_motion
    if (s.shape->jolt->MustBeStatic()) {                   // a mesh has no mass of its own; as a Moved body it needs none
        b.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
        b.mMassPropertiesOverride.SetMassAndInertiaOfSolidBox(JPH::Vec3::sOne(), 1);
    } else if (s.weight) {
        b.mOverrideMassProperties = JPH::EOverrideMassProperties::MassAndInertiaProvided;
        b.mMassPropertiesOverride.mMass = s.weight->mass;
        b.mMassPropertiesOverride.mInertia = JPH::Mat44::sScale(to_jolt(s.weight->inertia));
        b.mMaxLinearVelocity = s.weight->most_speed;
        b.mMaxAngularVelocity = s.weight->most_spin;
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
    b.mAllowSleeping = !impl_->rest_by_samples || s.motion != Motion::Free; // a led one that stands still sleeps as ever
    b.mCollideKinematicVsNonDynamic = s.area;
    b.mUserData = s.owner;
    const JPH::BodyID id = impl_->bodies().CreateAndAddBody(b, s.motion == Motion::Fixed ? JPH::EActivation::DontActivate : JPH::EActivation::Activate);
    const BodyId body = id.GetIndexAndSequenceNumber();
    if (body != kNoBody) impl_->contacts.touches.order[body] = s.order ? s.order : ++impl_->contacts.touches.last_order;
    if (body != kNoBody && s.ghost) impl_->contacts.ghosts.insert(body);
    if (body != kNoBody && s.skin > 0) impl_->skin_of[body] = s.skin, ++impl_->skins[s.skin];
    return body;
}
void World::remove(BodyId body) {
    const JPH::BodyID id(body);
    if (!impl_->bodies().IsAdded(id)) return;
    std::erase_if(impl_->joints, [&](const auto& entry) {
        const Impl::Held& h = entry.second;
        if (h.first != body && h.second != body) return false;
        impl_->system.RemoveConstraint(h.joint);
        return true;
    });
    impl_->contacts.ghosts.erase(body);
    if (const auto at = impl_->skin_of.find(body); at != impl_->skin_of.end()) {
        if (const auto s = impl_->skins.find(at->second); --s->second == 0) impl_->skins.erase(s);
        impl_->skin_of.erase(at);
    }
    impl_->bodies().RemoveBody(id);
    impl_->bodies().DestroyBody(id);
    impl_->contacts.touches.end_all_of(body);
    impl_->contacts.touches.tell();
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
JointId World::join(const Joint& j) {
    const JPH::BodyLockInterface& all = impl_->system.GetBodyLockInterfaceNoLock();
    JPH::Body* const first = all.TryGetBody(JPH::BodyID(j.first.body));
    JPH::Body* const second = all.TryGetBody(JPH::BodyID(j.second.body));
    if (!first || !second || first == second) return kNoJoint;
    struct Frame { JPH::Vec3 at, axis, side; };
    const auto frame = [](const JPH::Body& body, const JointEnd& e) {
        const JPH::Vec3 axis = to_jolt(e.axis).NormalizedOr(JPH::Vec3::sAxisX()), side = to_jolt(e.side);
        return Frame{to_jolt(e.at) - body.GetShape()->GetCenterOfMass(), axis, (side - axis * axis.Dot(side)).NormalizedOr(axis.GetNormalizedPerpendicular())};
    };
    Frame a = frame(*first, j.first);
    const Frame b = frame(*second, j.second);
    // Jolt wants limits on both sides of 0. Where they are not, the first frame is turned to the middle of them.
    Range turn = j.turn;
    if (turn.from > 0 || turn.to < 0) {
        const float middle = (turn.from + turn.to) / 2;
        a.side = JPH::Quat::sRotation(a.axis, middle) * a.side;
        turn = {turn.from - middle, turn.to - middle};
    }
    const float least = std::max(turn.from, -JPH::JPH_PI), most = std::min(turn.to, JPH::JPH_PI);
    JPH::Ref<JPH::TwoBodyConstraint> joint;
    if (j.hinge) {
        JPH::HingeConstraintSettings s;
        s.mSpace = JPH::EConstraintSpace::LocalToBodyCOM;
        s.mPoint1 = a.at, s.mHingeAxis1 = a.axis, s.mNormalAxis1 = a.side;
        s.mPoint2 = b.at, s.mHingeAxis2 = b.axis, s.mNormalAxis2 = b.side;
        s.mLimitsMin = least, s.mLimitsMax = most, s.mMaxFrictionTorque = j.friction;
        joint = s.Create(*first, *second);
    } else {
        const JPH::Quat tilted = JPH::Quat::sRotation(a.axis.Cross(a.side), (j.tilt.from + j.tilt.to) / 2);
        JPH::SwingTwistConstraintSettings s;
        s.mSpace = JPH::EConstraintSpace::LocalToBodyCOM;
        s.mPosition1 = a.at, s.mTwistAxis1 = tilted * a.axis, s.mPlaneAxis1 = tilted * a.side;
        s.mPosition2 = b.at, s.mTwistAxis2 = b.axis, s.mPlaneAxis2 = b.side;
        s.mNormalHalfConeAngle = std::clamp(j.cone, 0.f, JPH::JPH_PI);
        s.mPlaneHalfConeAngle = std::clamp((j.tilt.to - j.tilt.from) / 2, 0.f, s.mNormalHalfConeAngle); // towards the plane axis
        s.mTwistMinAngle = least, s.mTwistMaxAngle = most, s.mMaxFrictionTorque = j.friction;
        joint = s.Create(*first, *second);
    }
    impl_->system.AddConstraint(joint);
    impl_->joints[++impl_->last_joint] = {joint, j.first.body, j.second.body};
    return impl_->last_joint;
}
void World::part(JointId id) {
    const auto at = impl_->joints.find(id);
    if (at == impl_->joints.end()) return;
    impl_->system.RemoveConstraint(at->second.joint);
    impl_->joints.erase(at);
}
void World::set_motion(BodyId body, Motion motion) {
    const JPH::BodyID id(body);
    JPH::Body* b = impl_->system.GetBodyLockInterfaceNoLock().TryGetBody(id);
    if (!b || (motion == Motion::Free && b->GetShape()->MustBeStatic())) return;
    if (impl_->rest_by_samples && motion != Motion::Fixed) b->SetAllowSleeping(motion != Motion::Free);
    const JPH::ObjectLayer layer = b->GetObjectLayer();
    impl_->bodies().SetObjectLayer(id, motion == Motion::Fixed ? layer | kFixed : layer & ~kFixed);
    impl_->bodies().SetMotionType(id, motion_type(motion), motion == Motion::Fixed ? JPH::EActivation::DontActivate : JPH::EActivation::Activate);
}
void World::set_filter(BodyId id, Filter filter) { impl_->bodies().SetObjectLayer(JPH::BodyID(id), pack(filter, !impl_->moves(id))); }
void World::wake(BodyId id) {
    if (impl_->moves(id)) impl_->bodies().ActivateBody(JPH::BodyID(id));
}
void World::tidy() { impl_->system.OptimizeBroadPhase(); }

bool World::step(float seconds) {
    if (seconds <= 0) return true;
    impl_->contacts.list.clear();
    ++impl_->contacts.touches.step;
    impl_->contacts.touches.gravity = impl_->system.GetGravity(), impl_->contacts.touches.seconds = seconds;
    const auto error = impl_->system.Update(seconds, 1, &impl_->memory, &impl_->jobs);
    if (impl_->rest_by_samples) impl_->rest(seconds);
    if (impl_->listener) {
        const auto list = std::move(impl_->contacts.list); // a listener may add and remove bodies
        for (const Contact& c : list) impl_->listener(c);
    }
    if (Touches& t = impl_->contacts.touches; t.wanted) {
        t.finish([&](BodyId b) { return impl_->bodies().IsActive(JPH::BodyID(b)); });
        t.tell();
    }
    return error == JPH::EPhysicsUpdateError::None;
}
void World::on_contact(std::function<void(const Contact&)> listener) { impl_->listener = std::move(listener); }

// ---- slice 3: what the game's bodies need ----
bool World::sleeping(BodyId id) const { return impl_->moves(id) && !impl_->bodies().IsActive(JPH::BodyID(id)); }
void World::put_to_sleep(BodyId id) {
    if (impl_->moves(id)) impl_->bodies().DeactivateBody(JPH::BodyID(id));
}
Bounds World::bounds(BodyId id) const {
    const JPH::AABox box = impl_->system.GetBodyLockInterfaceNoLock().TryGetBody(JPH::BodyID(id))->GetWorldSpaceBounds();
    return {from_jolt(box.mMin), from_jolt(box.mMax)};
}
Vec3 World::centre_of_mass(BodyId id) const { return from_jolt(impl_->bodies().GetCenterOfMassPosition(JPH::BodyID(id))); }
float World::mass(BodyId id) const {
    const JPH::Body& body = *impl_->system.GetBodyLockInterfaceNoLock().TryGetBody(JPH::BodyID(id));
    const float inverse = body.IsDynamic() ? body.GetMotionProperties()->GetInverseMass() : 0;
    return inverse > 0 ? 1 / inverse : 0;
}
void World::on_touch(std::function<void(TouchPhase, const Touch&)> listener) {
    impl_->contacts.touches.listener = std::move(listener);
    impl_->contacts.touches.wanted = true;
}
void World::on_ask(std::function<bool(const Touch&)> ask) {
    impl_->contacts.touches.ask = std::move(ask);
    impl_->contacts.touches.wanted = true;
}
// ---- end of slice 3 ----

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
    return impl_->sorted(ray, found.mHits);
}
std::vector<Hit> World::cast_ray_surfaces(Vec3 from, Vec3 to, Filter filter, const Accept& accept) const {
    const JPH::RRayCast ray(to_jolt(from), to_jolt(to) - to_jolt(from));
    JPH::AllHitCollisionCollector<JPH::CastRayCollector> found;
    impl_->cast_ray(ray, found, filter, accept);
    return impl_->sorted(ray, found.mHits);
}
std::optional<Hit> World::cast_shape(const ShapeRef& shape, Place from, Vec3 to, Filter filter, const Accept& accept, float deeper) const {
    const auto hits = cast_shape_surfaces(shape, from, to, filter, accept, deeper);
    return hits.empty() ? std::nullopt : std::optional(hits[0]);
}
std::vector<Hit> World::cast_shape_surfaces(const ShapeRef& shape, Place from, Vec3 to, Filter filter, const Accept& accept, float deeper) const {
    std::vector<Hit> hits;
    if (!shape) return hits;
    impl_->for_each_skin([&](float skin) {
        const ShapeRef thick = grown(shape, skin);
        const auto cast = cast_of(thick, from, to);
        JPH::AllHitCollisionCollector<JPH::CastShapeCollector> found;
        impl_->cast_shape(cast, found, filter, impl_->with_skin(skin, accept));
        for (const auto& r : found.mHits) {
            Hit hit = impl_->shape_hit(cast, r);
            if (r.mFraction <= 0 && -cast.mDirection.Dot(to_jolt(hit.normal)) <= deeper) continue;
            hit.place = from_jolt(to_jolt(hit.place) + skin * to_jolt(hit.normal));
            hit.own = from_jolt(to_jolt(hit.own) + skin * to_jolt(hit.normal)); // `thick` is larger than the shape that asks
            hits.push_back(hit);
        }
    });
    std::ranges::sort(hits, {}, [](const Hit& h) { return std::tuple(h.fraction, h.body, h.part); });
    return hits;
}
std::vector<Near> World::near(const ShapeRef& shape, Place at, float within, Filter filter, const Accept& accept) const {
    std::vector<Near> list;
    if (!shape) return list;
    JPH::CollideShapeSettings settings;
    settings.mBackFaceMode = JPH::EBackFaceMode::CollideWithBackFaces;
    settings.mActiveEdgeMode = JPH::EActiveEdgeMode::CollideWithAll;
    impl_->for_each_skin([&](float skin) {
        settings.mMaxSeparationDistance = within + skin;
        JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> found;
        const Accept only = impl_->with_skin(skin, accept);
        impl_->system.GetNarrowPhaseQueryNoLock().CollideShape(shape->jolt.GetPtr(), JPH::Vec3::sOne(), middle_of(shape, at), settings, JPH::RVec3::sZero(), found, {},
            Wanted(impl_->touching, filter), Accepted(only));
        for (const auto& r : found.mHits) {
            const JPH::Vec3 normal = -r.mPenetrationAxis.NormalizedOr(JPH::Vec3::sAxisY());
            list.push_back({r.mBodyID2.GetIndexAndSequenceNumber(), from_jolt(r.mContactPointOn2 + skin * normal), from_jolt(normal), -r.mPenetrationDepth - skin,
                impl_->part_at(r.mBodyID2, r.mSubShapeID2)});
        }
    });
    std::ranges::sort(list, {}, [](const Near& n) { return std::tuple(n.distance, n.body, n.part); });
    return list;
}
std::vector<BodyId> World::overlaps(const ShapeRef& shape, Place at, Filter filter, const Accept& accept) const {
    std::vector<BodyId> list;
    if (!shape) return list;
    JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> found;
    impl_->system.GetNarrowPhaseQueryNoLock().CollideShape(shape->jolt.GetPtr(), JPH::Vec3::sOne(), middle_of(shape, at), {}, JPH::RVec3::sZero(), found, {},
        Wanted(impl_->touching, filter), Accepted(accept));
    for (const auto& r : found.mHits) list.push_back(r.mBodyID2.GetIndexAndSequenceNumber());
    std::ranges::sort(list);
    list.erase(std::ranges::unique(list).begin(), list.end());
    return list;
}
} // namespace xmn::physics
