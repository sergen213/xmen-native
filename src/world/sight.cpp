// Does one entity see another one? The answers of the tests stay in the sight manager.
#include "zge/math.h"
#include "world/aiming.h"
#include "zge/physics_world.h"
#include "world/navigation.h"
#include "world/ai_task.h"
#include "world/rays.h"
#include "world/sights.h"
#include "world/task_runner.h"
#include "zge/text.h"
#include <limits>

namespace xmn::world {
RayHits* RayHits::construct(RayHits* r) {
    r->table = original::kRayHitsTable;
    r->until = 1;
    r->hits = to_ptr(r->own);
    r->count = 0;
    r->capacity = kForeignMemory | kOwn;
    for (RayHit& h : r->own) h.part = 1, h.body = 0;
    return r;
}
void RayHits::destruct(RayHits* r) {
    if (!(r->capacity & kForeignMemory)) original::release_physics(r->hits.value, (r->capacity & kCapacity) * sizeof(RayHit));
    r->table = original::kNoRayHitsTable;
}
CastRay::CastRay() { RayHits::construct(&*hits_); }
CastRay::~CastRay() { RayHits::destruct(&*hits_); }
void CastRay::cast() {
    hits_->count = 0;
    hits_->until = 1;
    original::cast_ray(zge::physics_world(), &*ray_, &*hits_);

}

int line_is_free(const Vec* from, const Vec* to) {
    CastRay line;
    line.ray().from = {from->x, from->y, from->z, 0};
    line.ray().to = {to->x, to->y, to->z, 0};
    line.ray().filter = 3;
    line.cast();
    for (const RayHit& h : line)
        if (original::is_body(h.body) && !entity_of_place(h.body)) return 0;
    return 1;
}
namespace {
// The original walks over a copy of the hits, in memory of Havok: the order of its blocks depends on that.
class HitCopy {
    Ptr<RayHit> hits_;
    int32_t room_ = 0, count_ = 0;
public:
    HitCopy() = default;
    HitCopy(const HitCopy&) = delete;
    ~HitCopy() { if (room_) original::release_physics(hits_.value, room_ * sizeof(RayHit)); }
    void take(const CastRay& from) {
        count_ = from.count();
        if (count_ > room_) hits_ = {original::allocate_physics(count_ * sizeof(RayHit))}, room_ = count_;
        RayHit* to = hits_.get();
        for (const RayHit& h : from) {
            to->normal = h.normal, to->unknown_10 = h.unknown_10, to->part = h.part, to->body = h.body;
            ++to;
        }
    }
    int32_t count() const { return count_; }
    const RayHit* begin() const { return hits_.get(); }
    const RayHit* end() const { return begin() + count_; }
};
}
// Puts a place on the floor that is closest to its node of the navigation net.
int place_on_floor(const Vec* node, Vec* place, addr start_node) {
    if (!node) node = guest::ptr<Vec>(start_node ? nav_node_near(place, guest::ptr<zge::NavPoint>(start_node)->kind) : nearest_nav_node(place));
    const x87 radius = guest::ref<float>(guest::to_guest(node) + 0x28);
    const Vec center = *node;
    const float most = original::floor_search_height();
    x87 height = radius + radius;
    if (most < height) height = most;
    float bottom = center.y - radius;
    if (bottom > place->y) {
        height = height + (bottom - x87(place->y)) + 1;
        bottom = place->y - x87(1);
    }
    CastRay up;
    Ray& ray = up.ray();
    ray.from = {place->x, bottom, place->z, 0};
    ray.to = {place->x, float(bottom + height + radius), place->z, 0};
    ray.filter = 3;
    up.cast();
    HitCopy hits;
    hits.take(up);
    if (!hits.count()) {                                   // once more, further up
        ray.from = ray.to;
        ray.to.y = bottom + x87(most);
        up.cast();
        hits.take(up);
        if (!hits.count()) return 0;
        bottom = ray.from.y;
    }
    float closest = std::numeric_limits<float>::max();
    int found = 0;
    const Vec start{ray.from.x, bottom, ray.from.z, 0};
    for (const RayHit& h : hits) {
        if (zge::entity_behind(guest::ptr<void>(h.body))) continue;
        const x87 across = 0;
        const x87 rise = (ray.to.y - x87(start.y)) * h.part;
        const Vec at{float(across * h.part + start.x), float(rise + x87(start.y)), float(across * h.part + start.z), 0};
        const x87 distance = root(squared_zyx(at.x - x87(center.x), at.y - x87(center.y), at.z - x87(center.z)));
        if (distance < closest) {
            closest = distance;
            *place = at;
            port::garbage(&place->w, 4);
        }
        found = 1;
    }
    return found;
}

namespace {
addr skeleton_of(void* entity) { return guest::ref<addr>(port::virtual_call<addr>(entity, 6) + 0x38); }
constexpr uint32_t kHead = zge::name_hash(0, "HEAD");
Vec head_of(void* entity) {
    const addr skeleton = skeleton_of(entity);
    Local<Vec> place;
    if (const addr head = original::find_bone(skeleton, kHead)) original::bone_place(skeleton, head, &original::nowhere(), &*place, 0);
    else port::virtual_call<void>(original::cast<void>(entity, original::kTargetableType), 3, &*place);
    return *place;
}
AIEntity* ai(void* entity) { return original::cast<AIEntity>(entity, original::kAIEntityType); }
bool is_hidden(void* entity) {                             // Nightcrawler between two places
    void* const nightcrawler = original::cast<void>(entity, original::kNightcrawlerType);
    return nightcrawler && original::is_teleporting(nightcrawler);
}
void tell(AIEntity* viewer, addr table, void* other) {
    if (viewer->team) return;
    port::Temporary<EntityEvent> e;
    e->table = table;
    e->other = {guest::to_guest(other)};
    runner_event(viewer->tasks.get(), viewer, &*e);
}
void tell_sighted(AIEntity* viewer, void* other, SightReport* report) {
    SightManager* const manager = target_manager();
    if (!original::cast<void>(other, original::kCharacterType) && !ai(other)) return;
    announce(manager, other);
    report->timer = 1;
    tell(viewer, original::kSightedEvent, other);
}
int lose(AIEntity* viewer, SightReport* report) {
    if (report->aware && viewer) tell(viewer, original::kLostSightEvent, nullptr);
    report->line_of_sight = report->aware = 0;
    return 0;
}
bool still_waits(SightReport* report, float dt) {
    if (!(report->timer > 0)) return false;
    report->timer = report->timer - x87(dt);
    return true;
}
void test_line(void* self, AIEntity* viewer, void* other, SightReport* report) { report->line_of_sight = has_free_line(self, viewer->definition->eye_height, other); }
}
int has_free_line(void* viewer, float height, void* other) {
    Local<Vec> from, to;
    const addr skeleton = skeleton_of(viewer);
    original::bone_place(skeleton, original::find_bone(skeleton, kHead), &original::nowhere(), &*from, 0);
    from->y = from->y + x87(height);
    *to = head_of(other);
    return line_is_free(&*from, &*to);
}

int near_sight(void* self, void* other, SightReport* report, float dt) {
    AIEntity* const viewer = ai(self);
    if (report->distance > 50) return lose(viewer, report);
    if (viewer) {
        if (!report->aware) {
            if (still_waits(report, dt)) return 0;
            tell_sighted(viewer, other, report);
        }
        test_line(self, viewer, other, report);
    }
    return report->aware = 1;
}
int far_sight(void* self, void* other, SightReport* report, float dt) {
    AIEntity* const viewer = ai(self);
    if (report->distance > 150) return lose(viewer, report);
    if (viewer) {
        if (!report->aware) {
            if (still_waits(report, dt)) return 0;
            tell_sighted(viewer, other, report);
        }
        if (report->distance < 50) test_line(self, viewer, other, report);
    }
    return report->aware = 1;
}
int endless_sight(void* self, void* other, SightReport* report, float dt) {
    AIEntity* const viewer = ai(self);
    if (report->distance > 300) return lose(viewer, report);
    if (!report->aware && viewer) {
        if (still_waits(report, dt)) return 0;
        tell_sighted(viewer, other, report);
    }
    return report->aware = report->line_of_sight = 1;
}
int unlimited_sight(void* self, void* other, SightReport* report, float) {
    AIEntity* const viewer = ai(self);
    tell_sighted(viewer, other, report);
    if (viewer) test_line(self, viewer, other, report);
    return report->aware = 1;
}
int alert_sight(void* self, void* other, SightReport* report, float dt) {
    if (report->alertness < 0x32) {
        set_sight_test(target_manager(), self, original::kCalmSight);
        report->timer = 1;
        return report->aware;
    }
    if (is_hidden(other) && report->distance > 2) return 0;
    AIEntity* const viewer = ai(self);
    if (report->distance > 40) {
        lose(viewer, report);
        set_sight_test(target_manager(), self, original::kCalmSight);
        report->alertness = 0x19;
        return 0;
    }
    if (viewer) {
        if (!report->aware) {
            if (still_waits(report, dt)) return 0;
            tell_sighted(viewer, other, report);
        }
        test_line(self, viewer, other, report);
    }
    return report->aware = 1;
}

namespace {
using Row = __m128;
Row row_of(const Vec& v) { return _mm_loadu_ps(&v.x); }
Row times(const Vec& v, const Row (&m)[3]) {
    return _mm_add_ps(_mm_add_ps(_mm_mul_ps(_mm_set1_ps(v.x), m[0]), _mm_mul_ps(_mm_set1_ps(v.y), m[1])), _mm_mul_ps(_mm_set1_ps(v.z), m[2]));
}
// Rotation and place of `m` as seen from `from`.
void make_relative(Matrix* m, const Matrix& from) {
    const Row rows[3] = {row_of(from.right), row_of(from.up), row_of(from.forward)};
    const auto put = [](Vec& v, Row r) { alignas(16) float f[4]; _mm_store_ps(f, r); v.x = f[0], v.y = f[1], v.z = f[2]; };
    put(m->right, times(m->right, rows));
    put(m->up, times(m->up, rows));
    put(m->forward, times(m->forward, rows));
    const Row at = _mm_add_ps(row_of(from.position), _mm_mul_ps(_mm_set1_ps(m->position.x), rows[0]));
    put(m->position, _mm_add_ps(_mm_add_ps(at, _mm_mul_ps(_mm_set1_ps(m->position.y), rows[1])), _mm_mul_ps(_mm_set1_ps(m->position.z), rows[2])));
}
int become_alert(void* self, SightReport* report) {
    set_sight_test(target_manager(), self, original::kAlertSight);
    report->alertness = 0x4b;
    return report->aware;
}
}
int calm_sight(void* self, void* other, SightReport* report, float dt) {
    target_manager();
    if (report->alertness >= 0x32) {
        if (!(report->timer > 0)) {
            const int aware = become_alert(self, report);
            report->timer = 1;
            return aware;
        }
        report->timer = report->timer - dt * x87(0.333333343f);
    }
    AIEntity* const viewer = ai(self);
    if (report->distance < 5) {
        if (!become_alert(self, report) && viewer) {
            if (still_waits(report, dt)) return 0;
            tell_sighted(viewer, other, report);
        }
        return report->aware = report->line_of_sight = 1;
    }
    if (is_hidden(other)) return 0;
    if (report->distance > 30) {
        if (report->aware && viewer) {
            if (still_waits(report, dt)) return 1;
            report->timer = 1;
        }
        return lose(viewer, report);
    }

    // The direction to the other one as the head sees it.
    const addr skeleton = skeleton_of(self);
    Local<Matrix> head, direction, inverse;
    original::bone_matrix(skeleton, original::find_bone(skeleton, kHead), &*head, 0);
    original::look_matrix(&*direction, &report->here, &report->there, 0);
    xmn::zge::invert_rigid(reinterpret_cast<zge::Matrix*>(&*inverse), reinterpret_cast<const zge::Matrix*>(&*head));
    make_relative(&*direction, *inverse);
    struct Angles { float yaw, pitch, roll; };
    port::Temporary<Angles> angles;
    euler_angles(&angles->yaw, &angles->pitch, &angles->roll, &*direction);
    if (55 < angles->yaw || -55 > angles->yaw) {
        if (report->aware && viewer) {
            const bool waits = report->timer > 0;
            report->timer = report->timer - x87(dt);
            if (waits) return 1;
        }
        return lose(viewer, report);
    }
    const x87 above = direction->forward.y * x87(report->distance);
    if (above > 2 || above < -2) {
        if (report->aware && viewer) {
            if (still_waits(report, dt)) return 1;
            report->timer = 1;
        }
        return lose(viewer, report);
    }
    if (viewer) {
        if (!report->aware) {
            if (report->timer >= 0) {                      // 0 is not enough here
                report->timer = report->timer - x87(dt);
                return 0;
            }
            tell_sighted(viewer, other, report);
        }
        test_line(self, viewer, other, report);
    }
    become_alert(self, report);
    return report->aware = 1;
}
} // namespace xmn::world
