#pragma once
// Rays through the physics world. Havok is the original's; these are its structures.
#include "world/geometry.h"
#include <cstddef>

namespace xmn::world {
struct Ray {
    Vec from, to;
    uint32_t filters = 0;                                  // 0: hits everything
    uint32_t filter = 0;
    uint32_t unused[2] = {};
};
struct RayHit {
    Vec normal;
    float unknown_10, part;                                // of the way
    uint32_t unknown_18[2];
    addr body;                                             // "collidable"
    uint32_t unknown_24[3];
};
static_assert(sizeof(Ray) == 0x30 && sizeof(RayHit) == 0x30);
struct RayHits {                                           // hkAllRayHitCollector
    static constexpr uint32_t kOwn = 8, kForeignMemory = 0x80000000, kCapacity = 0x3fffffff;
    addr table;
    float until;
    uint32_t unknown_08[2];
    Ptr<RayHit> hits;
    int32_t count;
    uint32_t capacity, unknown_1c;
    RayHit own[kOwn];

    static RayHits* construct(RayHits*);
    static void destruct(RayHits*);
};
static_assert(sizeof(RayHits) == 0x1a0);

// All hits of one ray, on the guest's stack.
class CastRay {
    Local<Ray> ray_;
    Local<RayHits> hits_;
public:
    CastRay();
    ~CastRay();
    CastRay(const CastRay&) = delete;
    Ray& ray() const { return *ray_; }
    void cast();                                           // forgets the hits before
    void sort() { original::sort_hits(&*hits_); }          // the nearest first
    int32_t count() const { return hits_->count; }
    const RayHit* begin() const { return hits_->hits.get(); }
    const RayHit* end() const { return begin() + hits_->count; }
};
} // namespace xmn::world
