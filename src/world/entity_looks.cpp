// The figure of an enemy: its animations, the way they carry it along, and the head and spine that turn to what it looks at.
#include "world/animation_names.h"
#include "zge/library_math.h"
#include "world/figure_cloth.h"
#include "world/anim_object.h"
#include "world/entity_life.h"
#include "world/task_runner.h"
#include "zge/animation.h"
#include "zge/animation_player.h"
#include "zge/engine.h"

namespace xmn::world {
using zge::name_hash;
namespace {
constexpr uint32_t kMainPose = 0xcc2d324;
zge::SceneObject* object(addr model) { return guest::ptr<zge::SceneObject>(model); }
zge::Quaternion* engine(Vec* rotation) { return reinterpret_cast<zge::Quaternion*>(rotation); }
zge::Matrix* engine(Matrix* m) { return reinterpret_cast<zge::Matrix*>(m); }
void set_identity(Matrix* m) {
    *m = {};
    m->right.x = m->up.y = m->forward.z = m->position.w = 1;
}
}

// ---- animations
uint32_t play_animation(AIEntity* e, const uint32_t* animation, float blend, uint32_t flags, addr done, uint32_t who) {
    if (const addr blends = e->definition->animations.value; blends && guest::ref<uint32_t>(blends + 0xc) & 0x7fffffff) {
        const auto* const before = reinterpret_cast<const uint32_t*>(zge::last_animation(object(e->model())));
        addr found = before ? xmn::world::AnimationTimes::find(guest::ptr<world::AnimationTimes>(blends), *before, *animation) : 0;
        if (!found) found = xmn::world::AnimationTimes::find(guest::ptr<world::AnimationTimes>(blends), 0, *animation);
        if (!found) found = xmn::world::AnimationTimes::find(guest::ptr<world::AnimationTimes>(blends), *animation, 0);
        if (!found) found = xmn::world::AnimationTimes::find(guest::ptr<world::AnimationTimes>(blends), 0, 0);
        if (found) blend = guest::ref<float>(found + 0x18);
    }
    if (!e->call<int>(0)) {
        e->playing = guest::to_guest(animation);
        guest::ref<uint16_t>(guest::to_guest(&e->play_flags)) = uint16_t(flags);
        return 0;
    }
    if (e->flags_510 & AIEntity::StartsAnew) {
        e->root_place = {};
        original::identity_rotation(&e->root_turn);
        original::identity_rotation(&e->turned);
        if (const Vec* const p = e->call<const Vec*>(13)) e->played_at.x = p->x, e->played_at.y = p->y, e->played_at.z = p->z;
    }
    if (!(e->flags_50c & AIEntity::FollowsSpline)) e->stop();
    const uint32_t run = start_animation(anim(e), guest::to_guest(animation), blend, flags, done, who);
    xmn::zge::time_of(guest::ptr<zge::SceneObject>(e->model()), &e->animation_start);
    e->root_time = e->animation_time = e->animation_start;
    port::Temporary<News> news;
    news->kind = News::Animated;
    news->entity = guest::to_guest(e);
    news->animation[0] = guest::to_guest(animation);
    news->animation[1] = std::bit_cast<uint32_t>(blend);
    news->animation[2] = flags;
    news->animation[3] = done;
    news->numbers[1] = who;                             // not where the components expect it: animation[4] is garbage
    port::garbage(&news->animation[4], 4);
    zge::for_each(e->components->array(), {original::kTellComponent}, &*news);
    return run;
}

// ---- the way of the skeleton's first bone moves the entity
void turn_by_rotation(AIEntity* e, const Vec* rotation, uint8_t at_once, uint32_t) {
    e->flags_50c |= 0x2000;
    Local<Matrix> to;
    set_axes(&*to, *rotation);
    // Neither the place nor the fourth words are set.
    to->right.w = to->up.w = to->forward.w = port::undefined_number();
    to->position = {port::undefined_number(), port::undefined_number(), port::undefined_number(), port::undefined_number()};
    turn_to(e, &*to, at_once);
}
namespace {
// The last frames of a hit are held for a moment.
void hold_back(AIEntity* e, Vec* place) {
    const float bump = zge::frame_time() * x87(original::hit_pause_bump());
    place->z = place->z - bump / e->call<x87>(112);
    const x87 left = e->ordered_time - x87(zge::frame_time());
    e->ordered_time = left;
    if (left <= 0) e->flags_510 &= ~AIEntity::SlowMotion;
}
}
void move_with_animation(AIEntity* e, addr model, uint32_t, uint32_t run, float time) {
    if (zge::last_run(object(model)) != run) return;
    if (time < e->root_time) {
        e->root_place = {};
        original::identity_rotation(&e->root_turn);
    }
    if (!(e->flags_510 & AIEntity::Unknown1) && e->stepped_object) original::step_object(e->stepped_object);
    Local<Matrix> at;
    Local<Vec> rotation, turn, place, step;
    port::Temporary<zge::BoneTracks> root;
    e->transform(&*at);
    e->rotation(&*rotation);
    zge::find_tracks(guest::ptr<zge::Animation>(e->playing), &*root, name_hash(0, "Root"));
    original::start_of_animation(e->model(), &e->animation_start);
    if (root->rotation) {
        zge::sample_turn(&*root, float(time - x87(e->animation_start)), engine(&*turn));
        if (root->rotation_key) {
            xmn::zge::invert(reinterpret_cast<zge::Quaternion*>(&*step), reinterpret_cast<const zge::Quaternion*>(&e->root_turn));
            original::multiply_rotations(&*step, &*turn, &*step);
            e->root_turn = *turn;
            original::multiply_rotations(&*rotation, &*step, &*rotation);
            turn_by_rotation(e, &*rotation, 1, 1);
        }
    }
    const auto done = [&] {
        e->animation_time = e->root_time;
        e->root_time = time;
    };
    if (!root->position) return done();
    zge::sample_place(&*root, float(time - x87(e->animation_start)), reinterpret_cast<zge::Vector*>(&*place));
    if (!root->position_key) return done();
    if (e->flags_510 & AIEntity::SlowMotion) hold_back(e, &*place);
    step->x = place->x - x87(e->root_place.x);
    step->y = place->y - x87(e->root_place.y);
    step->z = place->z - x87(e->root_place.z);
    e->root_place.x = place->x, e->root_place.y = place->y, e->root_place.z = place->z;
    if (root->rotation) {                                  // as if the bone did not turn
        Local<Vec> back;
        zge::sample_turn(&*root, float(time - x87(e->animation_start)), engine(&*back));
        if (root->rotation_key) {
            xmn::zge::invert(reinterpret_cast<zge::Quaternion*>(&*back), reinterpret_cast<const zge::Quaternion*>(&*back));
            original::rotate_by(&*step, &*back, &*step);
        }
    }
    const x87 x = step->x, y = step->y;
    const float z = step->z;
    step->x = at->forward.x * x87(z) + at->up.x * y + at->right.x * x;
    step->y = at->right.y * x + at->forward.y * x87(z) + at->up.y * y;
    step->z = at->up.z * y + at->right.z * x + at->forward.z * x87(z);
    float seconds = time - x87(e->root_time);
    if (const x87 speed = e->call<x87>(111); speed != 1) seconds = seconds / speed;
    if (seconds != 0) {
        const x87 part = 1 / x87(seconds);
        step->x = step->x * part, step->y = step->y * part, step->z = step->z * part;
    }
    if (!(e->flags_50c & AIEntity::Unknown200) && is_nowhere(*step)) return done();
    if (!(e->flags_50c & AIEntity::FollowsSpline)) e->set_velocity(&*step, 0, 0);
    done();
}

// ---- looking
void turn_bone(AIEntity* e, uint32_t name, float most_yaw, float most_pitch, const Vec* at, Vec* turn, uint32_t jumps, float speed, uint32_t update) {
    constexpr float kHalfTurn = 180;
    const addr skeleton = original::skeleton_of(e->model()), bone = original::find_bone(skeleton, name), parent = original::parent_of_bone(skeleton, bone);
    Local<Matrix> own, above, back, look;
    original::bone_matrix(skeleton, bone, &*own, 0);
    original::bone_matrix(skeleton, parent, &*above, 0);
    original::look_matrix(&*look, &own->position, at, 0);
    zge::invert_rigid(engine(&*back), engine(&*above));
    zge::multiply(engine(&*look), *engine(&*look), *engine(&*back));
    port::Temporary<float> yaw_at, pitch_at, roll_at;
    euler_angles(&*yaw_at, &*pitch_at, &*roll_at, &*look);
    const float yaw = *yaw_at, pitch = *pitch_at;
    if (pitch > most_pitch || -most_pitch > pitch || yaw > most_yaw || -most_yaw > yaw) {
        // What is far behind counts less: the head does not jump from one side to the other.
        float down = pitch > most_pitch ? most_pitch : pitch < -most_pitch ? -most_pitch : pitch;
        x87 aside = yaw;
        const auto weaken = [&](x87 part) {
            const float weight = part * part;
            down = weight * x87(down);
            return weight * x87(most_yaw);
        };
        if (yaw > most_yaw) aside = weaken((kHalfTurn - x87(yaw)) / (kHalfTurn - x87(most_yaw)));
        else if (-most_yaw > yaw) aside = -weaken((-kHalfTurn - x87(yaw)) / (most_yaw - x87(kHalfTurn)));
        Local<Matrix> about_y, about_x;
        set_identity(&*about_y);
        original::rotate_matrix(&*about_y, &*about_y, int32_t(float(aside * kStepsPerDegree)));
        set_identity(&*about_x);
        zge::turn_axes_x(engine(&*about_x), engine(&*about_x), int16_t(int32_t(float(down * x87(kStepsPerDegree)))));
        zge::multiply(engine(&*look), *engine(&*about_x), *engine(&*about_y));
    }
    if ((e->flags_510 & jumps) == jumps) {
        e->flags_510 &= ~jumps;
        original::rotation_of(turn, &*look);
    } else {
        Local<Vec> wanted;
        original::rotation_of(&*wanted, &*look);
        original::rotation_between(turn, turn, &*wanted, speed);
    }
    zge::BonePose* const pose = zge::find_bone(zge::find_pose(object(e->model()), kMainPose), name);
    const addr playing = e->animation_for_bones ? e->animation_for_bones : e->playing;
    if (e->flags_510 & AIEntity::TurnsBones && playing) {  // on top of what the animation does with the bone
        port::Temporary<zge::BoneTracks> tracks;
        zge::find_tracks(guest::ptr<zge::Animation>(playing), &*tracks, name);
        if (tracks->rotation) {
            port::Temporary<float> now, start;
            xmn::zge::time_of(guest::ptr<zge::SceneObject>(e->model()), &*now);
            original::start_of_animation(e->model(), &*start);
            if (*now < *start) original::identity_rotation(&e->turned);
            Local<Vec> animated, step;
            zge::sample_turn(&*tracks, float(*now - x87(*start)), engine(&*animated));
            xmn::zge::invert(reinterpret_cast<zge::Quaternion*>(&*step), reinterpret_cast<const zge::Quaternion*>(&e->turned));
            original::multiply_rotations(&*step, &*animated, &*step);
            e->turned = *animated;
            original::multiply_rotations(turn, turn, &*step);
        }
    }
    zge::set_turn(pose, engine(turn));
    zge::mark_changed(object(e->model()));
    if (update) original::update_scene_figure(e->model());
}
void turn_head(AIEntity* e) {
    const auto l = original::head_limits();
    turn_bone(e, name_hash(0, "HEAD"), l.yaw, l.pitch, reinterpret_cast<const Vec*>(e->look_at), &e->head_turn, AIEntity::HeadJumps, l.speed, 1);
}
void turn_spine(AIEntity* e) {
    const auto l = original::spine_limits();
    turn_bone(e, name_hash(0, "Spine1"), l.yaw, l.pitch, reinterpret_cast<const Vec*>(e->aim_at), &e->spine_turn, AIEntity::SpineJumps, l.speed, 1);
}

// ---- cloth and ragdoll
void create_cloth(AIEntity* e) {
    Local<Vec> upright;
    original::identity_rotation(&*upright);
    Local<Vec> turn;
    *turn = *original::turn_of_figure(e->model());
    original::turn_figure(e->model(), &*upright);
    original::reset_skeleton(e->model());
    const addr figure = guest::ref<addr>(original::look_of(e) + 0xc);
    if (!figure) return;
    const uint32_t count = count_cloths(e->model(), guest::ref<addr>(figure + 0x54));
    if (count) e->cloth = {guest::to_guest(zge::create_array_of_blocks(count))};
    for (uint32_t i = 0; i < count; ++i) {
        Cloth* const cloth = Cloth::construct(guest::ptr<Cloth>(original::allocate(sizeof(Cloth))));
        port::Temporary<std::array<char, 0x100>> name;
        std::snprintf(name->data(), name->size(), "PMFigure_AutoCloth%d", int(i));
        const addr asset = guest::ref<addr>(guest::ref<addr>(original::look_of(e) + 0xc) + 0x54);
        Cloth::open(cloth, name->data(), e->model(), asset);
        zge::append(e->cloth->array(), cloth);
    }
    original::turn_figure(e->model(), &*turn);
}
void pose_bones(AIEntity* e) {
    const uint32_t count = original::count_bones(original::skeleton_of(e->model()));
    for (int32_t i = 0; i < int32_t(count); ++i) original::matrix_of_bone(e->model(), e->ragdoll_bones.get()[i], e->ragdoll_matrices.get() + i, 0);
}
} // namespace xmn::world
