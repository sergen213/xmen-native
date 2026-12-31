#include "havok/pose_pull.h"
#include "havok/memory.h"
#include "zge/math.h"
#include "zge/physics_memory.h"
#include <algorithm>

// The sums below keep the order of the original's, and round to floats exactly where it stores one: the course of a mission depends on it.
namespace xmn::havok {
namespace {
using guest::ptr, guest::to_guest;
using port::virtual_call;
using zge::x87;
namespace rotations = zge::rotations;

constexpr addr kWakeBody = 0x6f4ed0, kZeroScale = 0x9b1710; // the scale of a target: four words of the library
constexpr uint32_t kOfArrays = 0x14, kSetVelocity = 21, kSetSpin = 22; // virtual functions of a motion

addr motion_address(addr body) { return ref<BodyFields>(body).motion; }
MotionState& motion_of_body(addr body) { return ref<MotionState>(motion_address(body)); }

// The centre of mass of a body whose frame has the turn `q` (without its place): q applied to `c`, in the original's steps.
struct Turned3 {
    float cross[3], twice_w;                               // q x c, and 2 q.w
    x87 squared_c0, squared_c1;                            // (2 w^2 - 1) c
    float squared_c2, squared_c3;
    x87 twice_dot;                                         // 2 (q . c)
    Turned3(const Quaternion& q, const Vector& c) {
        const x87 w2 = x87(q.w) * q.w, k = (w2 + w2) - 1.0f;
        const x87 dot = (x87(c.x) * q.x + x87(q.z) * c.z) + x87(q.y) * c.y;
        twice_dot = dot + dot;
        twice_w = float(x87(q.w) + q.w);
        cross[0] = float(x87(c.z) * q.y - x87(q.z) * c.y);
        cross[1] = float(x87(c.x) * q.z - x87(q.x) * c.z);
        cross[2] = float(x87(q.x) * c.y - x87(c.x) * q.y);
        squared_c0 = k * c.x, squared_c1 = k * c.y;
        squared_c2 = float(k * c.z), squared_c3 = float(k * c.w);
    }
};

// The length of the first three numbers limited to `most`; (z^2 + y^2) + x^2, the first two of them kept unrounded by the caller.
void limit(x87& x, x87& y, float& z, float& w, float most) {
    const x87 square = x87(z) * z + y * y + x * x, s = most;
    if (!(square > s * s)) return;
    const x87 ratio = s / zge::square_root(square);
    x = x * ratio, y = y * ratio;
    z = float(z * ratio), w = float(w * ratio);
}
} // namespace

void turn_needed(const Quaternion* current, const Quaternion* target, Quaternion* out) {
    const Quaternion &r = *current, &t = *target;
    const x87 s1 = x87(r.z) * t.x - x87(t.z) * r.x;
    const x87 s2 = x87(t.y) * r.x - x87(r.y) * t.x;
    const x87 s3 = x87(r.y) * t.z - x87(r.z) * t.y;
    float o[4]{float(s3), float(s1), float(s2), 0};
    const float tw = t.w;
    o[0] = float(o[0] - x87(tw) * r.x);
    o[1] = float(s1 - x87(tw) * r.y);
    o[2] = float(s2 - x87(tw) * r.z);
    o[3] = float(-(x87(tw) * r.w));
    const float of_target[4]{t.x, t.y, t.z, t.w};
    for (uint32_t i = 0; i < 4; ++i) o[i] = float(x87(r.w) * of_target[i] + o[i]);
    for (float& v : o) v = float(x87(v) + v);
    const x87 dot = x87(r.z) * t.z + x87(t.x) * r.x + x87(r.w) * t.w + x87(r.y) * t.y;
    if (dot < 0)
        for (float& v : o) v = -v;
    *out = {o[0], o[1], o[2], o[3]};
}
x87 limit_snap(Vector* v, float most, float distance) {
    const float square = float(x87(v->x) * v->x + x87(v->y) * v->y + x87(v->z) * v->z);
    const float most_square = float(x87(most) * most);
    const x87 beyond = x87(square) / most_square;
    if (!(square > most_square)) return beyond;
    const x87 scale = x87(distance) * distance > square ? zge::square_root(x87(most_square) / square) : x87(most) * distance / square;
    v->x = float(scale * v->x), v->y = float(scale * v->y), v->z = float(scale * v->z), v->w = float(scale * v->w);
    return beyond;
}

void pose_targets(const BonePlace* pose, int32_t count, const int16_t* parents, float blend, const addr* bodies, const BonePlace* root,
                  PoseTarget* out) {
    const port::Temporary<BonePlace> moved, parent_body;
    const port::Temporary<Quaternion> turn;
    for (int32_t i = 0; i < count; ++i) {
        const int32_t parent = parents[i];
        PoseTarget& target = out[i];
        target.model.multiply(parent >= 0 ? &out[parent].model : root, &pose[i]);
        Vector p = target.model.place;
        *turn = target.model.turn;
        x87 w = p.w;
        if (blend > 0 && parent >= 0) {
            // Part of the way to where the bone would be on the parent's body as that stands now.
            const MotionState& m = motion_of_body(bodies[parent]);
            *parent_body = {m.transform.row[3], m.turn, {1, 1, 1, 1}};
            moved->multiply(&*parent_body, &pose[i]);
            rotations::turn_between(&*turn, &*turn, &moved->turn, blend);
            const x87 rest = 1.0f - x87(blend);
            const Vector& at = moved->place;
            p.x = float(rest * p.x + x87(at.x) * blend);
            p.y = float(rest * p.y + x87(at.y) * blend);
            p.z = float(rest * p.z + x87(at.z) * blend);
            w = rest * w + x87(at.w) * blend;
        }
        const Quaternion q = *turn;
        const Turned3 r(q, motion_of_body(bodies[i]).centre_in_body);
        float x = float(r.twice_dot * q.x + r.squared_c0), y = float(r.twice_dot * q.y + r.squared_c1),
              z = float(r.twice_dot * q.z + r.squared_c2);
        const x87 fourth = r.twice_dot * q.w + r.squared_c3;
        x = float(x87(r.cross[0]) * r.twice_w + x);
        y = float(x87(r.cross[1]) * r.twice_w + y);
        z = float(x87(r.cross[2]) * r.twice_w + z);
        const x87 fourth_all = fourth + x87(r.twice_w) * 0.0f;
        target.goal.place = {float(x87(x) + p.x), float(x87(y) + p.y), float(x87(z) + p.z), float(fourth_all + w)};
        target.goal.turn = q;
        target.goal.scale = ref<Vector>(kZeroScale);
    }
}

void pull_bodies(float seconds, const PullStep* step, const PullBodies* list, const PullSettings* s, float* stress) {
    const Scratch scratch(uint32_t(list->count) * sizeof(PoseTarget));
    PoseTarget* const targets = ptr<PoseTarget>(scratch.at);
    pose_targets(ptr<BonePlace>(step->pose), list->count, ptr<int16_t>(list->parents), s->hierarchy_gain, ptr<addr>(list->bodies), &step->root,
                 targets);
    const float per_second = float(x87(1.0f) / seconds);
    const float keep = float(x87(1.0f) - s->damping);
    const zge::AlignedTemporary<Vector> wanted;            // a velocity, then a spin
    const port::Temporary<Vector> snap;
    const port::Temporary<Quaternion> needed, of_history, of_pose;
    for (int32_t i = 0; i < list->count; ++i) {
        const addr body = ptr<addr>(list->bodies)[i];
        PulledBefore& before = ptr<PulledBefore>(step->history)[i];
        const PoseTarget& target = targets[i];
        Vector& n = *wanted;

        // ---- the velocity
        const MotionState& m = motion_of_body(body);
        const Vector at = target.goal.place;
        const x87 dx = x87(at.x) - m.centre.x, dy = x87(at.y) - m.centre.y;
        const float dz = float(x87(at.z) - m.centre.z), dw = float(x87(at.w) - m.centre.w);
        float px = float(dx * per_second);
        const x87 py = dy * per_second, pz = x87(dz) * per_second;
        float pw = float(x87(dw) * per_second);
        const x87 ex = x87(at.x) - before.place.x, ey = x87(at.y) - before.place.y;
        const float ez = float(x87(at.z) - before.place.z), ew = float(x87(at.w) - before.place.w);
        before.place = at;
        const float vx = float(ex * per_second);
        const x87 vy = ey * per_second, vz = x87(ez) * per_second;
        const float vw = float(x87(ew) * per_second);
        const x87 ax = x87(vx) - before.speed.x, ay = vy - before.speed.y;
        const float az = float(vz - before.speed.z), aw = float(x87(vw) - before.speed.w);
        before.speed = {vx, float(vy), float(vz), vw};
        const Vector velocity = m.velocity;
        n.x = float(x87(velocity.x) * keep);
        const x87 kept_y = x87(velocity.y) * keep;
        n.z = float(x87(velocity.z) * keep);
        n.w = float(x87(velocity.w) * keep);
        const float accelerate = s->acceleration_gain, toward = s->position_gain;
        n.x = float(ax * accelerate + n.x);
        n.y = float(ay * accelerate + kept_y);
        n.z = float(x87(az) * accelerate + n.z);
        n.w = float(x87(aw) * accelerate + n.w);
        const float cx = float(x87(vx) - n.x), cy = float(vy - n.y);
        const x87 cz = vz - n.z, cw = x87(vw) - n.w;
        const x87 follow = s->velocity_gain;
        const float gx = float(cx * follow), gy = float(cy * follow), gz = float(cz * follow);
        const x87 gw = cw * follow;
        n.x = float(x87(gx) + n.x), n.y = float(x87(gy) + n.y), n.z = float(x87(gz) + n.z), n.w = float(gw + n.w);
        px = float(x87(px) - n.x);
        const float py_left = float(py - n.y), pz_left = float(pz - n.z);
        pw = float(x87(pw) - n.w);
        x87 qx = x87(toward) * px, qy = x87(py_left) * toward;
        float qz = float(x87(pz_left) * toward), qw = float(x87(pw) * toward);
        limit(qx, qy, qz, qw, s->most_speed);
        n.x = float(qx + n.x), n.y = float(qy + n.y), n.z = float(x87(qz) + n.z), n.w = float(x87(qw) + n.w);

        if (s->snap_gain != 0) {
            // What is left of the way to where the pose itself has the bone, scaled and limited.
            const Turned3 r(target.model.turn, m.centre_in_body);
            const Quaternion& q = target.model.turn;
            const float x0 = float(r.twice_dot * q.x + r.squared_c0), y0 = float(r.twice_dot * q.y + r.squared_c1),
                        z0 = float(r.twice_dot * q.z + r.squared_c2);
            const x87 fourth = r.twice_dot * q.w + r.squared_c3;
            const x87 x1 = x87(r.cross[0]) * r.twice_w + x0;
            const float y1 = float(x87(r.cross[1]) * r.twice_w + y0), z1 = float(x87(r.cross[2]) * r.twice_w + z0);
            const float fourth_all = float(x87(r.twice_w) * 0.0f + fourth);
            const x87 big_x = x1 + target.model.place.x, big_y = x87(y1) + target.model.place.y;
            const float big_z = float(x87(z1) + target.model.place.z), big_w = float(x87(fourth_all) + target.model.place.w);
            float sx = float(big_x - m.centre.x);
            const x87 sy = big_y - m.centre.y, sz = x87(big_z) - m.centre.z;
            float sw = float(x87(big_w) - m.centre.w);
            sx = float(x87(sx) * per_second);
            float sy_all = float(sy * per_second);
            const x87 sz_all = sz * per_second, sw_all = x87(sw) * per_second;
            sx = float(x87(sx) - n.x);
            sy_all = float(x87(sy_all) - n.y);
            float sz_left = float(sz_all - n.z);
            const x87 sw_left = sw_all - n.w;
            const float gain = s->snap_gain;
            sx = float(x87(sx) * gain);
            sy_all = float(x87(sy_all) * gain);
            sz_left = float(x87(sz_left) * gain);
            sw = float(sw_left * gain);
            *snap = {sx, sy_all, sz_left, sw};
            const float distance = float(x87(s->snap_most_distance) * s->snap_gain * per_second);
            const x87 beyond = limit_snap(&*snap, s->snap_most_speed, distance);
            if (stress) stress[i] = float(beyond);
            n.x = float(x87(snap->x) + n.x), n.y = float(x87(snap->y) + n.y), n.z = float(x87(snap->z) + n.z), n.w = float(x87(snap->w) + n.w);
        }
        guest::thiscall(kWakeBody, body);
        virtual_call<void>(ptr(motion_address(body)), kSetVelocity, to_guest(&n));

        // ---- the spin
        *of_pose = target.goal.turn;
        turn_needed(&motion_of_body(body).turn, &*of_pose, &*needed);
        Quaternion diff = *needed;
        diff.x = float(x87(diff.x) * per_second), diff.y = float(x87(diff.y) * per_second);
        diff.z = float(x87(diff.z) * per_second), diff.w = float(x87(diff.w) * per_second);
        turn_needed(&before.turn, &*of_pose, &*of_history);
        const x87 tx = x87(of_history->x) * per_second, ty = x87(of_history->y) * per_second;
        const float tz = float(x87(of_history->z) * per_second), tw = float(x87(of_history->w) * per_second);
        before.turn = *of_pose;
        const x87 bx = tx - before.spin.x, by = ty - before.spin.y;
        const float bz = float(x87(tz) - before.spin.z), bw = float(x87(tw) - before.spin.w);
        before.spin = {float(tx), float(ty), tz, tw};
        const Vector spin = motion_of_body(body).spin;
        n.x = float(x87(spin.x) * keep);
        const x87 kept_spin_y = x87(spin.y) * keep;
        n.z = float(x87(spin.z) * keep);
        n.w = float(x87(spin.w) * keep);
        const float accelerate_spin = s->acceleration_gain, toward_spin = s->position_gain;
        n.x = float(bx * accelerate_spin + n.x);
        n.y = float(by * accelerate_spin + kept_spin_y);
        n.z = float(x87(bz) * accelerate_spin + n.z);
        n.w = float(x87(bw) * accelerate_spin + n.w);
        const float ux = float(tx - n.x), uy = float(ty - n.y), uz = float(x87(tz) - n.z), uw = float(x87(tw) - n.w);
        const x87 follow_spin = s->velocity_gain;
        const x87 first = x87(ux) * follow_spin + n.x;
        const float hy = float(uy * follow_spin), hz = float(uz * follow_spin), hw = float(uw * follow_spin);
        const x87 second = x87(hy) + n.y;
        n.z = float(x87(hz) + n.z), n.w = float(x87(hw) + n.w);
        diff.x = float(x87(diff.x) - first), diff.y = float(x87(diff.y) - second);
        diff.z = float(x87(diff.z) - n.z), diff.w = float(x87(diff.w) - n.w);
        x87 rx = x87(toward_spin) * diff.x, ry = x87(diff.y) * toward_spin;
        float rz = float(x87(diff.z) * toward_spin), rw = float(x87(diff.w) * toward_spin);
        limit(rx, ry, rz, rw, s->most_spin);
        n.x = float(rx + first), n.y = float(ry + second), n.z = float(x87(rz) + n.z), n.w = float(x87(rw) + n.w);

        if (s->snap_gain != 0) {
            turn_needed(&motion_of_body(body).turn, &target.model.turn, &*needed);
            const x87 x = x87(needed->x) * per_second, y = x87(needed->y) * per_second;
            const float z = float(x87(needed->z) * per_second), w = float(x87(needed->w) * per_second);
            const float gain = s->snap_gain;
            float sx = float(x - n.x);
            const x87 sy = y - n.y, sz = x87(z) - n.z;
            const float sw = float(x87(w) - n.w);
            sx = float(x87(gain) * sx);
            *snap = {sx, float(sy * gain), float(sz * gain), float(x87(sw) * gain)};
            const float angle = float(x87(s->snap_most_angle) * s->snap_gain * per_second);
            const x87 beyond = limit_snap(&*snap, s->snap_most_spin, angle);
            if (stress) stress[i] = float(beyond + stress[i]);
            n.x = float(x87(snap->x) + n.x), n.y = float(x87(snap->y) + n.y), n.z = float(x87(snap->z) + n.z), n.w = float(x87(snap->w) + n.w);
        }
        guest::thiscall(kWakeBody, body);
        virtual_call<void>(ptr(motion_address(body)), kSetSpin, to_guest(&n));
    }
}

void remember_bodies(const PullBodies* list, PulledBefore* to) {
    for (int32_t i = 0; i < list->count; ++i) {
        const MotionState& m = motion_of_body(ptr<addr>(list->bodies)[i]);
        to[i] = {m.centre, m.turn, m.velocity, m.spin};
    }
}
void set_pulled_bodies(Pull* pull, int32_t count, addr bodies, addr parents) {
    pull->list = {count, bodies, parents};
    for (int32_t i = 0; i < pull->list.count; ++i) add_user(ptr<addr>(pull->list.bodies)[i]);
    if (int32_t(pull->history.room & 0x3fffffff) < count)
        zge::reserve_array(&pull->history, std::max(int32_t(pull->history.room & 0x3fffffff) * 2, count), sizeof(PulledBefore));
    pull->history.count = count;
    remember_bodies(&pull->list, ptr<PulledBefore>(pull->history.items));
}
Pull* start_pull(Pull* pull, const zge::original::RagdollBodies* ragdoll) {
    pull->settings = {0.17f, 0, 1.0f, 0.6f, 0.05f, 1.4f, 1.8f, 0.1f, 0.3f, 0.3f, 0.03f, 0.1f};
    pull->history = {0, 0, 0x80000000};
    set_pulled_bodies(pull, ragdoll->bodies.count, to_guest(ragdoll->bodies.items.get()),
                      ref<addr>(to_guest(ragdoll->skeleton.get())));
    return pull;
}
void end_pull(Pull* pull) {
    for (int32_t i = 0; i < pull->list.count; ++i) drop_user(ptr<addr>(pull->list.bodies)[i]);
    if (!(pull->history.room & 0x80000000))
        release_chunk(pull->history.items, (pull->history.room & 0x3fffffff) * sizeof(PulledBefore), kOfArrays);
}
void restart_pull(Pull* pull) { remember_bodies(&pull->list, ptr<PulledBefore>(pull->history.items)); }
void pull_to_pose(Pull* pull, float seconds, const BonePlace* pose, const BonePlace* root, float* stress) {
    const port::Temporary<PullStep> step;
    step->root = *root;
    step->pose = to_guest(pose);
    step->history = pull->history.items;
    pull_bodies(seconds, &*step, &pull->list, &pull->settings, stress);
}
} // namespace xmn::havok
