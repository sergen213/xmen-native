#include "havok/twin.h"
#include "core/log.h"
#include "havok/objects.h"
#include <algorithm>
#include <vector>
#include <cmath>
#include <cstring>

namespace xmn::havok {
using namespace physics;
Twin& twin() { static Twin one; return one; }

std::optional<Held> joint_from(addr joint) {
    const addr d = ref<addr>(joint + 0xc), a = ref<addr>(joint + 0x10), b = ref<addr>(joint + 0x14);
    Joint j;
    if (ref<addr>(d) == kRagdollJoint) {                   // tilt: of the axis of a towards the side of b, so b is the first
        j.first = {.at = vec(d + 0x40), .axis = vec(d + 0x60), .side = vec(d + 0x50)};
        j.second = {.at = vec(d + 0x10), .axis = vec(d + 0x30), .side = vec(d + 0x20)};
        j.cone = ref<float>(d + 0x70), j.tilt = {ref<float>(d + 0x74), ref<float>(d + 0x78)};
        j.turn = {-ref<float>(d + 0x80), -ref<float>(d + 0x7c)}, j.friction = ref<float>(d + 0x84); // the files have only equal limits for both ways
        return Held{j, b, a};
    }
    if (ref<addr>(d) == kLimitedHinge) {
        j.hinge = true;
        j.first = {.at = vec(d + 0x60), .axis = vec(d + 0x70), .side = vec(d + 0x80)};
        j.second = {.at = vec(d + 0x20), .axis = vec(d + 0x30), .side = vec(d + 0x50)};
        j.turn = {ref<float>(d + 0xc), ref<float>(d + 0x10)}, j.friction = ref<float>(d + 0x14); // of a against b
        return Held{j, b, a};
    }
    return {};
}
void Twin::take_joints(addr havok_world) {
    ++round_;
    addr last = 0;
    std::unordered_set<addr> done;
    each_thing(havok_world, [&](addr thing) {
        const addr ragdoll = is_body(thing) ? ragdoll_of(thing) : 0;
        if (!ragdoll || ragdoll == last || !done.insert(last = ragdoll).second) return;
        const List all = joints_of(ragdoll);
        for (int32_t i = 0; i < all.count; ++i) {
            const addr joint = ref<addr>(all.items + 4 * uint32_t(i));
            if (!joint || !ref<addr>(joint + 8)) continue; // not in the world
            const addr limits = ref<addr>(joint + 0xc);
            const BodyId first = body(collidable_of(ref<addr>(joint + 0x10))), second = body(collidable_of(ref<addr>(joint + 0x14)));
            Bond& h = joints_[joint];
            h.seen = round_;
            if (h.joint != kNoJoint && h.first == first && h.second == second && h.limits == limits) continue;
            world_->part(h.joint);
            h.first = first, h.second = second, h.limits = limits, h.joint = kNoJoint;
            if (std::optional<Held> held = joint_from(joint)) {
                held->joint.first.body = body(collidable_of(held->first)), held->joint.second.body = body(collidable_of(held->second));
                h.joint = world_->join(held->joint);
            } else if (unknown_joints_.insert(ref<addr>(limits)).second) log::warn(log::Cat::App, "physics: joints of the unknown kind {:x} are left out", ref<addr>(limits));
        }
    });
    std::vector<JointId> gone;                             // sorted, because the order in which Jolt loses them decides how it numbers and solves the rest
    std::erase_if(joints_, [&](const auto& entry) {
        if (entry.second.seen == round_) return false;
        gone.push_back(entry.second.joint);
        return true;
    });
    std::ranges::sort(gone);
    for (const JointId joint : gone) world_->part(joint);
}

void Twin::begin(addr havok_world) {
    things_.clear();
    joints_.clear();
    shapes_ = {};
    world_ = std::make_unique<World>(World::Settings{.gravity = vec(havok_world + 0x20), .look_ahead = contact_distance_of(havok_world)});
    const addr table = ref<addr>(kFilter) + 0x1c;
    for (uint32_t a = 0; a < 32; ++a) for (uint32_t b = 0; b < 32; ++b) world_->set_touching(uint8_t(a), uint8_t(b), ref<uint32_t>(table + 4 * a) >> b & 1);
    of_ = havok_world;
}

void Twin::forget_places() { for (auto& [c, t] : things_) t.transform[0] = NAN; }
namespace {
std::optional<Weight> weight_of(addr thing, addr shape) {
    if (!is_body(thing) || !is_free(thing)) return {};
    const addr m = motion_of(thing);
    const auto inverse = [](float v) { return v > 0 ? 1 / v : 1e6f; };
    const bool ball = ref<addr>(m) == 0x7f2d64 || ref<addr>(m) == 0x7f2de4; // one number for all axes
    Weight w;
    w.mass = inverse(ref<float>(m + 0xc0)), w.most_speed = ref<float>(m + 0xb4), w.most_spin = ref<float>(m + 0xb8);
    w.inertia = ball ? Vec3{inverse(ref<float>(m + 0xc4)), inverse(ref<float>(m + 0xc4)), inverse(ref<float>(m + 0xc4))}
                     : Vec3{inverse(ref<float>(m + 0xf0)), inverse(ref<float>(m + 0xf4)), inverse(ref<float>(m + 0xf8))};
    const Vec3 d{ref<float>(m + 0x60) - ref<float>(m + 0x40), ref<float>(m + 0x64) - ref<float>(m + 0x44), ref<float>(m + 0x68) - ref<float>(m + 0x48)};
    const auto along = [&](addr column) { return d.x * ref<float>(column) + d.y * ref<float>(column + 4) + d.z * ref<float>(column + 8); };
    w.centre = {along(m + 0x10), along(m + 0x20), along(m + 0x30)};
    return shape ? std::optional(w) : std::nullopt;
}
} // namespace

World& Twin::world(addr havok_world) {
    if (of_ != havok_world) begin(havok_world);
    // A shape can change behind the same address, but that takes a step of the game: the costly look at it is needed only once in a while.
    const float now = ref<float>(havok_world + 0xc);
    const bool look = now != time_;
    time_ = now;
    ++round_;
    size_t count = 0;
    bool changed = false;
    each_thing(havok_world, [&](addr thing) {
        const addr c = collidable_of(thing), s = shape_of(c);
        if (!s) return;
        ++count;
        const auto [at, fresh] = things_.try_emplace(c);
        Thing& t = at->second;
        if (fresh) t.order = ++last_order_;
        t.seen = round_;
        const float* transform = guest::ptr<float>(transform_of(c));
        if (const uint64_t mark = fresh || look || t.shape != s ? Shapes::mark(s) : t.mark; mark != t.mark || t.shape != s) {
            if (t.body != kNoBody) world_->remove(t.body);
            t.shape = s, t.mark = mark, t.filter = filter_of(c);
            std::memcpy(t.transform, transform, sizeof t.transform);
            t.body = world_->add({.shape = shapes_.get(s), .place = place(transform_of(c)), .motion = Motion::Moved, .filter = filter(t.filter),
                .friction = is_body(thing) ? ref<float>(thing + 0x5c) : 0.5f, .bounce = is_body(thing) ? ref<float>(thing + 0x60) : 0,
                .linear_damping = is_body(thing) ? ref<float>(motion_of(thing) + 0xc8) : 0, .angular_damping = is_body(thing) ? ref<float>(motion_of(thing) + 0xcc) : 0,
                .skin = Shapes::skin(s), .weight = weight_of(thing, s), .ghost = !is_body(thing), .owner = c});
            changed = true;
            return;
        }
        if (t.body == kNoBody) return;
        if (std::memcmp(t.transform, transform, sizeof t.transform) != 0) {
            std::memcpy(t.transform, transform, sizeof t.transform);
            world_->set_place(t.body, place(transform_of(c)));
            changed = true;
        }
        if (t.filter != filter_of(c)) world_->set_filter(t.body, filter(t.filter = filter_of(c)));
    });
    if (count != things_.size()) {
        std::vector<std::pair<uint32_t, BodyId>> gone;     // sorted, as in take_joints()
        std::erase_if(things_, [&](const auto& entry) {
            if (entry.second.seen == round_) return false;
            if (entry.second.body != kNoBody) gone.emplace_back(entry.second.order, entry.second.body);
            return true;
        });
        std::ranges::sort(gone);
        for (const auto& [order, body] : gone) world_->remove(body);
        changed = true;
    }
    for (const auto& [table, n] : shapes_.unknown) log::warn(log::Cat::App, "physics: {} shapes of the unknown kind {:x} are left out", n, table);
    shapes_.unknown.clear();
    if (changed && look) world_->tidy();
    return *world_;
}
} // namespace xmn::havok
