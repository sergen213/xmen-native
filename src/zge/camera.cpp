#include "zge/screen.h"
#include "zge/camera.h"
#include "zge/device.h"
#include "zge/animation.h"
#include "zge/frame.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/text.h"
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
constexpr int16_t kUsualAngle = 0x271c;
constexpr float kFarthest = 10000;
constexpr uint32_t kNewFlags = 0x37e;
constexpr Matrix kNoTurn = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
Pool* cameras() { return ptr<Pool>(ref<addr>(original::kCameraPool)); }
Camera* camera_of(const SceneObject* o) { return static_cast<Camera*>(o->target.get()); }
Area screen() { return {0, 0, float(ref<uint32_t>(original::kScreenWidth)), float(ref<uint32_t>(original::kScreenHeight))}; }
void put_smaller(float* to, float most) { *to = most > *to ? *to : most; }
void put(Vector* to, const Vector& v) { to->x = v.x; to->y = v.y; to->z = v.z; }
// The original writes the result of the comparison over the flag. So an equal number also takes back an older change.
void change(Camera* c, float* number, float to) {
    const bool changed = *number != to;
    *number = to;
    c->flags = (c->flags & ~Camera::NewLens) | (changed ? uint32_t(Camera::NewLens) : 0u);
}
void need_world(Camera* c) { c->derived |= 1u << Camera::InWorld; }
Pose* main_pose(const SceneObject* o) {
    Pose* p = o->poses.get();
    while (p && p->name != Pose::kMain) p = p->next.get();
    return p;
}
bool posed(const SceneObject* o) { return (o->flags & (SceneObject::PoseMoves | SceneObject::PoseStill)) == SceneObject::PoseMoves; }

enum Keep : uint8_t { KeepPlace = 1, KeepTurn = 2 };    // of the pose
} // namespace
// The camera of an object that stands at `local`. With a pose its first bone moves the camera within the object.
void place_camera(const Matrix* local, SceneObject* o, uint8_t keep) {
    if (!posed(o)) { set_world(camera_of(o), local); return; }
    // The original hands this matrix on without its fourth column, and without any number when there is no main pose.
    const port::AlignedFrame frame(32, 0xc0);
    Matrix& world = frame.at<Matrix>(0x80);
    if (const Pose* const pose = main_pose(o)) {
        const BonePose& bone = *pose->bones;
        Matrix m = kNoTurn;
        if (!(keep & KeepTurn)) set_axes(&m, bone.turn);
        if (!(keep & KeepPlace)) put(&m.row[3], bone.place);
        const Vector* const r = local->row;
        const auto axis = [r](const Vector& v, float Vector::*c) { return v.x * r[0].*c + v.y * r[1].*c + v.z * r[2].*c; };
        for (int i = 0; i < 3; ++i) put(&world.row[i], {axis(m.row[i], &Vector::x), axis(m.row[i], &Vector::y), axis(m.row[i], &Vector::z), 0});
        const Vector& p = m.row[3];
        const auto carry = [&](float Vector::*c) { return r[3].*c + p.x * r[0].*c + p.y * r[1].*c + p.z * r[2].*c; };
        put(&world.row[3], {carry(&Vector::x), carry(&Vector::y), carry(&Vector::z), 0});
    }
    set_world(camera_of(o), &world);
}

// ---- life ------------------------------------------------------------------------------------------------------------------
Camera* create_camera(uint32_t kind, SceneObject* object, uint32_t target) {
    auto* const c = static_cast<Camera*>(take(cameras()));
    if (!c) return nullptr;
    std::memset(static_cast<void*>(c), 0, sizeof(Camera));
    c->type = 2;
    c->kind = kind;
    c->object = ptr_to(object);
    for (Matrix& m : c->matrices) m = kNoTurn;
    set_area(c, screen());
    c->unknown_54 = ref<float>(original::kLensNumbers);
    c->unknown_58 = ref<float>(original::kLensNumbers + 4);
    c->angle = kUsualAngle;
    c->near = 0.1f;
    c->far = 200;
    c->unknown_6c = 1;
    c->kept_fog_near = c->kept_fog_far = -1;
    c->flags = kNewFlags;
    if (kind == Camera::World) ++ref<int32_t>(original::kWorldCameras);
    else if (kind == Camera::Target) {
        c->target = target;
        c->flags &= ~0x78u;
    } else if (kind == Camera::Main) c->flags &= ~0x18u;
    init_camera_views(c);
    return c;
}
int release_camera(SceneObject* o) {
    Camera* const c = camera_of(o);
    if (c->kind == Camera::World) --ref<int32_t>(original::kWorldCameras);
    release_camera_pictures(c);
    give_back(cameras(), c);
    return 1;
}
SceneObject* create_camera_object() {
    SceneObject* const o = create_scene_object(SceneObject::Camera);
    if (!o) return nullptr;
    o->type = {original::kCameraType};
    Camera* const c = create_camera(Camera::World, o, 0);
    o->target = {guest::to_guest(c)};
    if (!c) { destroy(o); return nullptr; }
    set_angle(o, kUsualAngle);
    look_at(o, ptr<Vector>(original::kFirstEye), ptr<Vector>(original::kFirstView), 0);
    o->name = o->type && o->type->name ? o->type->name(o) : 0;
    return o;
}
int destroy_pooled_camera(Camera* c) {
    if (c->kind == Camera::World) --ref<uint32_t>(original::kWorldCameras);
    release_camera_pictures(c);
    give_back(ref<Ptr<Pool>>(original::kCameraPool).get(), c);
    return 1;
}
int start_cameras() {
    ref<Ptr<Pool>>(original::kCameraPool) = ptr_to(create_pool(sizeof(Camera), 2, 0, 0, original::kDestroyCamera));
    ref<uint32_t>(original::kCamerasReady) = 1;
    Camera* const c = create_camera(Camera::Main, nullptr, 0);
    ref<Ptr<Camera>>(original::kMainCamera) = ptr_to(c);
    if (c) c->flags |= Camera::Draws;
    return 1;
}
Camera* find_camera(uint32_t kind) {
    const Pool* const pool = cameras();
    for (Link* l = pool ? pool->used.first.get() : nullptr; l; l = l->next.get()) {
        auto* const c = reinterpret_cast<Camera*>(static_cast<PoolLink*>(l) + 1);
        if (c->kind != kind) continue;
        ref<Ptr<Camera>>(original::kCurrentCamera) = ptr_to(c);
        return c;
    }
    return nullptr;
}
int draw_frame() {
    auto& main = ref<Ptr<Camera>>(original::kMainCamera);
    Camera* const c = main.get();
    if (const Camera* const world = find_camera(Camera::World)) {
        change(c, &c->far, world->far > kFarthest ? kFarthest : world->far);
        change(c, &c->near, world->near);
    }
    set_area(c, screen());
    auto& drawing = ref<Ptr<Camera>>(original::kDrawingCamera);
    drawing = ptr_to(c);
    ref<uint32_t>(original::kLookIndex) = c != ref<Ptr<Camera>>(original::kCurrentCamera).get();
    begin_camera_picture(c);
    for (const uint32_t list : {FrameList::Drawn, FrameList::BeforeOverlay, FrameList::Overlay}) run_frame_list(list);
    if (main.get() != drawing.get()) draw_scene_lists(); // one of the calls has switched to another camera
    device::end_scene();
    drawing = {};
    return 1;
}

// ---- matrices ----------------------------------------------------------------------------------------------------------------
void set_world(Camera* c, const Matrix* m) {
    c->matrices[Camera::InWorld] = *m;
    Vector* const to = c->matrices[Camera::View].row;
    const Vector* const r = m->row;
    put(&to[0], {r[0].x, r[1].x, r[2].x, 0});
    put(&to[1], {r[0].y, r[1].y, r[2].y, 0});
    put(&to[2], {r[0].z, r[1].z, r[2].z, 0});
    const float x = 0 - r[3].x, y = 0 - r[3].y, z = 0 - r[3].z;
    put(&to[3], {to[0].x * x + to[2].x * z + to[1].x * y, to[1].y * y + to[2].y * z + to[0].y * x, to[2].z * z + to[1].z * y + to[0].z * x, 0});
    c->flags |= Camera::Moved;
    c->derived = 0;
}
const Matrix* matrix(Camera* c, uint32_t which) {
    if (which > Camera::Heading) {
        if (!(c->derived & 1u << (which & 31))) return nullptr;
        return &c->matrices[which];
    }
    Matrix& m = c->matrices[which];
    if (c->derived & 1u << which) return &m;
    if (which == Camera::TurnBack) {
        need_world(c);
        const Vector* const r = c->matrices[Camera::View].row;
        put(&m.row[0], {r[0].x, r[1].x, r[2].x, 0});
        put(&m.row[1], {r[0].y, r[1].y, r[2].y, 0});
        put(&m.row[2], {r[0].z, r[1].z, r[2].z, 0});
        m.row[3] = {0, 0, 0, 1};
    } else if (which == Camera::Heading) {
        need_world(c);
        const Vector& back = c->matrices[Camera::View].row[2];
        static const float kToAngle = -10430.378f;
        const x87 angle = arc_tangent(back.x, back.z) * kToAngle;
        m = kNoTurn;
        turn_axes_y(&m, &m, int16_t(int32_t(float(angle))));
    }
    c->derived |= 1u << which;
    return &m;
}

// ---- lens and area --------------------------------------------------------------------------------------------------------------
void set_area(Camera* c, const Area& area) {
    c->area = area;
    const Area all = screen();
    put_smaller(&c->area.width, all.width);
    put_smaller(&c->area.height, all.height);
    clip(c, area);
    c->flags |= Camera::NewLens;
}
Area* clip(Camera* c, const Area& area) {
    auto* const old = ptr<Area>(original::kOldClip);
    *old = c->clipped;
    c->clipped = area;
    const Area all = screen();
    put_smaller(&c->clipped.width, all.width);
    put_smaller(&c->clipped.height, all.height);
    c->flags |= Camera::NewLens;
    return old;
}
int16_t angle(const Camera* c) { return c->angle; }
float set_far(Camera* c, float far) {
    const float old = c->far;
    change(c, &c->far, far > kFarthest ? kFarthest : far);
    return old;
}
int keep_fog(Camera* c) {
    c->kept_fog_color = c->fog_color;
    c->kept_fog_near = c->fog_near;
    c->kept_fog_far = c->fog_far;
    return 1;
}
void set_angle(SceneObject* o, int16_t angle) {
    Camera* const c = camera_of(o);
    if (c->angle == angle) return;
    c->angle = angle;
    c->flags |= Camera::NewLens;
}

// ---- objects with a camera ----------------------------------------------------------------------------------------------------------
void set_camera_kind(SceneObject* o, uint32_t kind) { o->flags = (o->flags & ~(SceneObject::PoseMoves | SceneObject::PoseStill)) | (kind * SceneObject::PoseMoves & (SceneObject::PoseMoves | SceneObject::PoseStill)); }
const Matrix* camera_matrix(SceneObject* o, uint32_t which) { return matrix(camera_of(o), which); }
const Vector* camera_place(SceneObject* o) {
    if (posed(o)) if (const Pose* const p = main_pose(o)) return &p->bones->place;
    need_world(camera_of(o));
    return &camera_of(o)->matrices[Camera::InWorld].row[3];
}
void look_at(SceneObject* o, const Vector* from, const Vector* to, uint32_t roll) {
    const TemporaryMatrix m;
    const port::Temporary<Quaternion> q;
    original::look_at(&*m, from, to, roll);
    *q = quaternion_of(*m);
    move(o, from);
    turn(o, &*q);
}
int camera_updated(SceneObject* o) {
    Matrix m = kNoTurn;
    set_axes(&m, o->turn);
    put(&m.row[3], o->place);
    const port::Deeper inner(port::AlignedFrame(32, 0x60).depth(4));
    place_camera(&m, o, 0);
    return 1;
}
int camera_moved(SceneObject* o) {
    Camera* const c = camera_of(o);
    need_world(c);
    const port::Deeper inner(12);
    place_camera(&c->matrices[Camera::InWorld], o, KeepTurn);
    return 1;
}
int camera_turned(SceneObject* o, const Quaternion* q) {
    const port::AlignedFrame frame(32, 0x60);
    Matrix& m = frame.at<Matrix>(0x20);                 // its fourth column is what the stack holds
    set_axes(&m, *q);
    Camera* const c = camera_of(o);
    need_world(c);
    put(&m.row[3], c->matrices[Camera::InWorld].row[3]);
    const port::Deeper inner(frame.depth(4));
    place_camera(&m, o, KeepPlace);
    return 1;
}
void camera_bone_names(SceneObject*, uint32_t* to) { *to = name_hash(0, "CAMERA"); }

void bounds(Box* to, const Vector* corners) {
    put(&to->low, corners[0]);
    put(&to->high, corners[0]);
    __m128 low = _mm_loadu_ps(&to->low.x), high = _mm_loadu_ps(&to->high.x);
    for (int i = 1; i < 8; ++i) {
        const __m128 v = _mm_loadu_ps(&corners[i].x);
        low = _mm_min_ps(low, v);
        high = _mm_max_ps(high, v);
    }
    _mm_storeu_ps(&to->low.x, low);
    _mm_storeu_ps(&to->high.x, high);
}
} // namespace xmn::zge
