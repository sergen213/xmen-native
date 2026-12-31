#include "physics/jolt.h"

#include <Jolt/Core/Factory.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/RegisterTypes.h>
#include <algorithm>
#include <mutex>

namespace xmn::physics {
void start_jolt() {
    static std::once_flag once;
    std::call_once(once, [] {
        JPH::RegisterDefaultAllocator();
        JPH::Factory::sInstance = new JPH::Factory;        // for the whole life of the process
        JPH::RegisterTypes();
    });
}
namespace {
ShapeRef finish(const JPH::ShapeSettings& settings) {
    const auto result = settings.Create();
    return result.HasError() ? nullptr : std::make_shared<const Shape>(Shape{result.Get()});
}
template <class Settings> ShapeRef make(auto&&... arguments) {
    start_jolt();
    Settings settings(arguments...);
    settings.SetEmbedded();
    return finish(settings);
}
// Jolt's capsules and cylinders stand on y around the middle.
ShapeRef between(Vec3 from, Vec3 to, auto&& standing) {
    const JPH::Vec3 a = to_jolt(from), b = to_jolt(to), way = b - a;
    const float length = way.Length();
    const ShapeRef shape = standing(length / 2);
    if (!shape) return nullptr;
    const JPH::Quat turn = length > 1e-6f ? JPH::Quat::sFromTo(JPH::Vec3::sAxisY(), way / length) : JPH::Quat::sIdentity();
    return placed(shape, {from_jolt((a + b) / 2), from_jolt(turn)});
}
} // namespace

ShapeRef sphere(float radius) { return make<JPH::SphereShapeSettings>(radius); }
ShapeRef capsule(Vec3 from, Vec3 to, float radius) {
    return between(from, to, [&](float half) { return half > 1e-6f ? make<JPH::CapsuleShapeSettings>(half, radius) : sphere(radius); });
}
ShapeRef cylinder(Vec3 from, Vec3 to, float radius) {
    return between(from, to, [&](float half) { return make<JPH::CylinderShapeSettings>(half, radius, std::min({JPH::cDefaultConvexRadius, half, radius})); });
}
ShapeRef box(Vec3 half) { return make<JPH::BoxShapeSettings>(to_jolt(half), std::min({JPH::cDefaultConvexRadius, half.x, half.y, half.z})); }
ShapeRef convex(std::span<const Vec3> points) {
    start_jolt();                                          // its arrays take their memory from it
    JPH::Array<JPH::Vec3> list;
    for (const Vec3& p : points) list.push_back(to_jolt(p));
    return make<JPH::ConvexHullShapeSettings>(list);
}
ShapeRef mesh(std::span<const Vec3> points, std::span<const Triangle> triangles) {
    if (triangles.empty()) return nullptr;
    start_jolt();                                          // its arrays take their memory from it
    JPH::VertexList list;
    for (const Vec3& p : points) list.push_back({p.x, p.y, p.z});
    JPH::IndexedTriangleList faces;
    for (const Triangle& t : triangles) {
        if (std::max({t.a, t.b, t.c}) >= points.size()) return nullptr;
        faces.push_back({t.a, t.b, t.c, 0, t.part});
    }
    JPH::MeshShapeSettings settings(std::move(list), std::move(faces));
    settings.SetEmbedded();
    settings.mPerTriangleUserData = true;
    return finish(settings);
}
ShapeRef placed(ShapeRef shape, Place at) {
    return shape ? make<JPH::RotatedTranslatedShapeSettings>(to_jolt(at.position), to_jolt(at.turn), shape->jolt.GetPtr()) : nullptr;
}
ShapeRef grown(ShapeRef shape, float by) {
    if (!shape || by <= 0) return shape;
    switch (shape->jolt->GetSubType()) {
    case JPH::EShapeSubType::Sphere: return sphere(static_cast<const JPH::SphereShape&>(*shape->jolt).GetRadius() + by);
    case JPH::EShapeSubType::Capsule: {
        const auto& c = static_cast<const JPH::CapsuleShape&>(*shape->jolt);
        return make<JPH::CapsuleShapeSettings>(c.GetHalfHeightOfCylinder(), c.GetRadius() + by);
    }
    case JPH::EShapeSubType::Box: {
        const auto& b = static_cast<const JPH::BoxShape&>(*shape->jolt);
        return make<JPH::BoxShapeSettings>(b.GetHalfExtent() + JPH::Vec3::sReplicate(by), by);
    }
    case JPH::EShapeSubType::RotatedTranslated: {
        const auto& p = static_cast<const JPH::RotatedTranslatedShape&>(*shape->jolt);
        const ShapeRef inner = grown(std::make_shared<const Shape>(Shape{p.GetInnerShape()}), by);
        return make<JPH::RotatedTranslatedShapeSettings>(p.GetPosition(), p.GetRotation(), inner->jolt.GetPtr());
    }
    default: return shape;
    }
}
std::optional<ShapeHit> cast_ray(const ShapeRef& shape, Vec3 from, Vec3 to) {
    if (!shape) return std::nullopt;
    const JPH::Vec3 centre = shape->jolt->GetCenterOfMass();  // shapes are seen from their centre of mass
    const JPH::RayCast ray{to_jolt(from) - centre, to_jolt(to) - to_jolt(from)};
    JPH::RayCastSettings settings;
    settings.mBackFaceModeTriangles = JPH::EBackFaceMode::CollideWithBackFaces;
    settings.mBackFaceModeConvex = JPH::EBackFaceMode::IgnoreBackFaces;
    settings.mTreatConvexAsSolid = false;
    JPH::ClosestHitCollisionCollector<JPH::CastRayCollector> found;
    shape->jolt->CastRay(ray, settings, JPH::SubShapeIDCreator(), found);
    if (!found.HadHit()) return std::nullopt;
    const JPH::RayCastResult& hit = found.mHit;
    return ShapeHit{hit.mFraction, from_jolt(shape->jolt->GetSurfaceNormal(hit.mSubShapeID2, ray.GetPointOnRay(hit.mFraction))), part_of(*shape->jolt, hit.mSubShapeID2)};
}
ShapeRef together(std::span<const ShapeRef> shapes) {
    start_jolt();
    JPH::StaticCompoundShapeSettings settings;
    settings.SetEmbedded();
    for (uint32_t i = 0; i < shapes.size(); ++i) if (shapes[i]) settings.AddShape(JPH::Vec3::sZero(), JPH::Quat::sIdentity(), shapes[i]->jolt.GetPtr(), i);
    if (settings.mSubShapes.size() != 1) return finish(settings);
    // Jolt would leave out a list around a single shape, and with it the number. Around it goes something that keeps it: see part_of.
    JPH::RotatedTranslatedShapeSettings only(JPH::Vec3::sZero(), JPH::Quat::sIdentity(), settings.mSubShapes[0].mShapePtr);
    only.SetEmbedded();
    only.mUserData = settings.mSubShapes[0].mUserData + 1;
    return finish(only);
}
} // namespace xmn::physics
