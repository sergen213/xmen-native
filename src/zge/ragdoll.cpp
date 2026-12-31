#include "zge/ragdoll.h"
#include "zge/animation.h"
#include "zge/light.h"
#include "zge/memory.h"
#include "zge/model.h"
#include "zge/original.h"
#include "zge/physics_world.h"
#include "zge/shape_file.h"
#include <algorithm>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
using namespace original;
namespace {
constexpr addr kRagdollTable = 0x7fb118, kBodyLinkTable = 0x7fa1a0, kNoName = 0x7fb138, kActiveRagdolls = 0x4aaf698, kSameName = 0x407650, kStillPlace = 0x4aaf480, kCollectBoneName = 0x469060;
constexpr float kNoTime = 1e-05f;
uint32_t pose_bytes(int32_t bones) { return uint32_t(bones) * sizeof(BonePlace); }
struct RagdollList { uint32_t unknown_00; PhysicsArray<Ptr<Ragdoll>> items; }; // all that are in the world
PhysicsArray<Ptr<Ragdoll>>& active() { return ref<Ptr<RagdollList>>(kActiveRagdolls)->items; }
template <class T> int32_t position(const T* from, int32_t count, addr wanted) {
    for (int32_t i = 0; i < count; ++i) if (from[i].value == wanted) return i;
    return -1;
}
// The rotation within the parent, when both are given in the world: in the order in which the original adds.
Quaternion turn_within(const Quaternion& parent, const Quaternion& q) {
    const float x = 0.0f - parent.x, y = 0.0f - parent.y, z = 0.0f - parent.z, w = parent.w;
    const float factor = 1.0f / float(square_root(__builtin_fabsf(x * x + w * w + z * z + y * y)));
    const Quaternion p{factor * x, factor * y, factor * z, factor * w};
    return {q.w * p.x + p.w * q.x + p.y * q.z - p.z * q.y, p.w * q.y - q.z * p.x + p.z * q.x + p.y * q.w,
            q.y * p.x + p.w * q.z - p.y * q.x + p.z * q.w, p.w * q.w - q.x * p.x - p.y * q.y - p.z * q.z};
}
void set_place(BonePose& b, const Vector& v) {
    b.place.x = v.x; b.place.y = v.y; b.place.z = v.z;
    b.set |= BonePose::Placed;
    if (b.owner) mark_changed(b.owner.get());
}
void set_turn(BonePose& b, const Quaternion& q) {
    b.turn = q;
    b.set |= BonePose::Turned;
    if (b.owner) mark_changed(b.owner.get());
}
void start(SkeletonPairs& p) {
    p.single = {{}, 0, p.single.kForeign};
    p.chains = {{}, 0, p.chains.kForeign};
    p.unpaired = {{}, 0, p.unpaired.kForeign};
    p.keep_unpaired = 1;
}
} // namespace

int collect_bone_name(ModelInstance* model, ModelPart* part, PhysicsArray<Ptr<const char>>* to) {
    to->add(part ? part->name : model->text);
    return 1;
}
bool may_be_ragdoll(const SceneObject* o) {
    if (!o || o->kind() != SceneObject::Model) return false;
    auto* const model = static_cast<ModelInstance*>(o->target.get());
    if (model->root()->body) return false;
    // The original gathers the names of the bones here and does nothing with them. The visit is a callback of the game, so the list of
    // them lies where the game can reach it.
    const port::Temporary<PhysicsArray<Ptr<const char>>> names;
    void* const room = take_scratch((model->count * 4 + 16) & ~15u);
    *names = {{guest::to_guest(room)}, 0, model->count | PhysicsArray<Ptr<const char>>::kForeign};
    visit_parts(model, VisitPart{kCollectBoneName}, &*names);
    return_scratch(room);
    names->free();                                         // of a list that had to grow
    return true;
}
Vector place_in_model(const ModelPart* p) {
    if (!p->parent) return p->place;
    const Vector v = place_in_model(p->parent.get());
    return {v.x + p->place.x, v.y + p->place.y, v.z + p->place.z, 0};
}
Vector* place_in_model_at(const ModelPart* p, Vector* to) {
    const Vector v = place_in_model(p);
    to->x = v.x; to->y = v.y; to->z = v.z;
    return to;
}
Matrix* bone_matrix(const ModelInstance* model, const ModelPart* part, Matrix* to, uint32_t space) {
    const PartPose& pose = *part->pose;
    *to = {};
    to->row[0].x = to->row[1].y = to->row[2].z = to->row[3].w = 1.0f;
    const bool single = model->flags & 4;
    switch (space & 3) {
    case 0:
        if (single) multiply(to, pose.matrix, model->single->world);
        else *to = pose.matrix;
        break;
    case 1:
        if (single) *to = pose.matrix;
        else {
            Matrix back;
            invert_rigid(&back, &model->parts->object->world);
            multiply(to, pose.matrix, back);
        }
        break;
    case 2: *to = pose.in_parent; break;
    }
    return to;
}

// ---- making one --------------------------------------------------------------------------------------------------------------------------
int Ragdoll::add_bone(Skeleton* s, ModelPart* part, uint16_t* count, int16_t parent) {
    const int32_t number = int16_t(*count);
    s->parents.get()[number] = parent;
    ++*count;
    bones.items.get()[number] = ptr_to(part);
    const auto bone = ptr<Bone>(allocate_physics(sizeof(Bone), kSkeletons));
    bone->name = part->name;
    bone->keeps_place = number != 0;
    s->bones.get()[number] = ptr_to(bone);
    s->rest.get()[number] = {{part->place.x, part->place.y, part->place.z, 0}, {0, 0, 0, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}};
    int good = bool(part->name);
    for (ModelPart* c = part->child.get(); c && good; c = c->sibling.get()) good = add_bone(s, c, count, int16_t(number));
    return good;
}
int Ragdoll::make_skeleton() {
    const int32_t count = int32_t(model->count);
    if (int32_t(bones.size()) < count) reserve_array(&bones, count, 4);
    for (int32_t i = bones.count; i < count; ++i) bones.items.get()[i] = {};
    bones.count = count;
    auto* const s = ptr<Skeleton>(allocate_physics(sizeof(Skeleton), kSkeletons));
    *s = {};
    skeleton = ptr_to(s);
    const auto room = [](uint32_t bytes) { return port::virtual_call<addr>(physics_memory(), 0, bytes, uint32_t(kSkeletons)); };
    s->count = count;
    s->bones.value = room(count * 4);
    s->parent_count = count;
    s->parents.value = room(count * 2);
    s->rest_count = count;
    s->rest.value = room(pose_bytes(count));
    const port::Temporary<uint32_t> next;
    return add_bone(s, model->parts.get(), reinterpret_cast<uint16_t*>(&*next), -1);
}
int Ragdoll::make_bodies(PhysicsArray<Ptr<RigidBody>>* all, PhysicsArray<AnyPtr>* joints, uint32_t layer) {
    struct Found { uint32_t bone; Ptr<RigidBody> body; };
    const PointerArray& parts = ref<PointerArray>(ref<addr>(root()->geometry.value + 3));
    const auto* const detail = parts.count ? static_cast<const Detail*>(parts.items.get()[0].get()) : nullptr;
    BodySet* const set = bodies_of(detail);
    if (!set || !set->bodies.count || set->bodies.count != set->joints.count + 1) return 0;
    const WorkMemory room(set->bodies.count * sizeof(Found));
    Found* const found = room.as<Found>();
    all->count = 0;
    const AlignedTemporary<BodyInfo> info;
    const AlignedTemporary<Matrix> place;
    for (int32_t i = 0; i < set->bodies.count; ++i) {
        BodyDescription& d = set->bodies.items.get()[i];
        start_body_info(&*info);
        d.body_info(&*info, 0);
        info->layer = layer;
        RigidBody* const b = make_body(allocate_counted(0xc4, kBodies), &*info);
        const ModelPart* const part = find_part(model.get(), d.bone);
        const Vector at = place_in_model(part);
        *place = {};
        set_axes(&*place, d.turn);
        place->row[3] = {d.place.x + at.x, d.place.y + at.y, d.place.z + at.z, 0};
        set_body_transform(b, &*place);
        ref<addr>(guest::to_guest(b) + 0x10) = part->name ? part->name.value : kNoName;
        append(*all, b);
        found[i] = {d.bone, ptr_to(b)};
        set_owner(b, this);
    }
    joints->count = 0;
    for (int32_t i = 0; i < set->joints.count; ++i) {
        const Joint& j = set->joints.items.get()[i];
        RigidBody *own = nullptr, *parent = nullptr;
        for (int32_t k = 0; k < all->count && !(own && parent); ++k) {
            if (found[k].bone == j.bone) own = found[k].body.get();
            else if (found[k].bone == j.parent_bone) parent = found[k].body.get();
        }
        // Every ragdoll changes its joints, so it gets copies.
        const addr from = j.limits.value;
        void* limits = nullptr;
        const auto copy = [&](uint32_t first, uint32_t end) { std::copy(ptr<uint32_t>(from + first), ptr<uint32_t>(from + end), ptr<uint32_t>(guest::to_guest(limits) + first)); };
        switch (type_of_joint(j.limits.get())) {
        case JointType::Ragdoll:
            limits = start_ragdoll_joint(allocate_counted(0x90, kJoints));
            copy(0x10, 0x88);
            ref<uint8_t>(guest::to_guest(limits) + 0xc) = ref<uint8_t>(from + 0xc);
            break;
        case JointType::LimitedHinge:
            limits = start_limited_hinge(allocate_counted(0x90, kJoints));
            copy(0x20, 0x90);
            copy(0xc, 0x18);
            break;
        }
        void* const made = make_joint(allocate_counted(0x28, kJoints), own, parent, limits, 1);
        remove_user(limits);
        if (joints->count == int32_t(joints->size())) grow_array(joints, 4);
        joints->items.get()[joints->count++].value = guest::to_guest(made);
    }
    return sort_ragdoll(all, joints) != 1;               // 1: failed
}
void Ragdoll::make_mappers() {
    const port::Temporary<SkeletonPairs> there, back;
    const port::Temporary<PairSearch> search;
    start(*there);
    start(*back);
    search->from = skeleton;
    search->to = body_skeleton;
    search->same_name = kSameName;
    search->chains = search->only_there = search->only_back = {{}, 0, search->chains.kForeign};
    search->find_single = search->find_chains = true;
    report_missing_bones(0);
    find_pairs(&*search, &*there, &*back);
    report_missing_bones(1);
    to_bodies = ptr_to(ptr<Mapper>(allocate_counted(sizeof(Mapper), kSkeletons))->construct(&*there));
    from_bodies = ptr_to(ptr<Mapper>(allocate_counted(sizeof(Mapper), kSkeletons))->construct(&*back));
    search->free();
    back->free();
    there->free();
}
int Ragdoll::make(SceneObject* o, uint32_t layer) {
    object = ptr_to(o);
    model.value = o->target.value;
    root()->body = ptr_to(static_cast<BodyLink*>(this));
    if (!make_skeleton()) return 0;
    const port::Temporary<PhysicsArray<Ptr<RigidBody>>> all;
    const port::Temporary<PhysicsArray<AnyPtr>> joints;
    all->room = joints->room = all->kForeign;
    const int good = make_bodies(&*all, &*joints, layer);
    if (good) {
        Skeleton* const s = skeleton_of_ragdoll(&*all, &*joints);
        body_skeleton = ptr_to(s);
        fix_places(s, true);
        bodies = ptr_to(make_ragdoll_bodies(allocate_counted(0x24, original::kRagdolls), &*all, &*joints, s));
        pull = ptr_to(make_pull(allocate_physics(sizeof(RagdollPull), original::kRagdolls), bodies.get()));
        make_mappers();
    }
    joints->free();
    all->free();
    return good;
}
Ragdoll* Ragdoll::create(SceneObject* o, uint32_t layer) {
    unknown_04 = leads = 1;
    table = kRagdollTable;
    skeleton = body_skeleton = {};
    to_bodies = from_bodies = {};
    bodies = {};
    pull = {};
    bones = {{}, 0, bones.kForeign};
    model = {};
    object = {};
    pulled = 0;
    if (may_be_ragdoll(o) && !make(o, layer)) end();
    return this;
}
void delete_bones(Skeleton* s) {
    const auto release = [](addr memory) { port::virtual_call<void>(physics_memory(), 1, memory); };
    for (int32_t i = 0; i < s->count; ++i) {
        release_physics(s->bones.get()[i].value, sizeof(Bone), kSkeletons);
        s->bones.get()[i] = {};
    }
    release(s->parents.value);
    const addr names = s->bones.value;
    s->parents = {};
    release(names);
    const addr rest = s->rest.value;
    s->bones = {};
    release(rest);
    s->rest = {};
    release_physics(guest::to_guest(s), sizeof(Skeleton), kSkeletons);
}
void Ragdoll::end() {
    port::virtual_call<void>(this, Leave);
    if (pull) {
        end_pull(pull.get());
        release_physics(pull.value, sizeof(RagdollPull), original::kRagdolls);
        pull = {};
    }
    if (bodies) {
        for (int32_t i = 0; i < bodies->bodies.count; ++i) remove_user(bodies->bodies.items.get()[i].get());
        for (int32_t i = 0; i < bodies->joints.count; ++i) remove_user(bodies->joints.items.get()[i].get());
        remove_user(bodies.get());
        bodies = {};
    }
    for (auto mapper : {&Ragdoll::to_bodies, &Ragdoll::from_bodies}) if (this->*mapper) {
        remove_user((this->*mapper).get());
        this->*mapper = {};
    }
    if (skeleton) { delete_bones(skeleton.get()); skeleton = {}; }
    if (body_skeleton) { delete_skeleton(body_skeleton.get()); body_skeleton = {}; }
    if (model) { root()->body = {}; model = {}; }
}
Ragdoll* Ragdoll::destroy(uint32_t release) {
    table = kRagdollTable;
    end();
    bones.free();
    table = kBodyLinkTable;
    if (release & 1) operator_delete(this);
    return this;
}

// ---- poses -------------------------------------------------------------------------------------------------------------------------------
namespace {
void set_bone_place(BonePlace* to, const Matrix& m) {
    Matrix place = m;
    for (Vector& v : place.row) v.w = 0;
    to->split_any(&place);
}
}
bool Ragdoll::in_world() const {
    RigidBody* const first = bodies->bodies.items.get()[0].get();
    return first && fields(first).world;
}
void Ragdoll::bone_places(BonePlace* to, uint32_t space) const {
    for (int32_t i = 0; i < skeleton->count; ++i) {
        Matrix m;
        set_bone_place(&to[i], *bone_matrix(model.get(), bones.items.get()[i].get(), &m, space));
    }
}
void Ragdoll::body_pose(BonePlace* to) const {             // as the model stands
    const WorkMemory room(pose_bytes(skeleton->count));
    bone_places(room.as<BonePlace>(), 1);
    map_pose(to_bodies.get(), room.as<BonePlace>(), body_skeleton->rest.get(), to);
}
void Ragdoll::model_pose(BonePlace* to) const {            // as the bodies lie. What has no body keeps its place in its parent
    const WorkMemory lying(pose_bytes(bodies->skeleton->count));
    ragdoll_pose(bodies.get(), lying.as<BonePlace>(), kNoPlace);
    const WorkMemory now(pose_bytes(skeleton->count));
    bone_places(now.as<BonePlace>(), 2);
    map_pose(from_bodies.get(), lying.as<BonePlace>(), now.as<BonePlace>(), to);
}
void Ragdoll::start_pose(const Ptr<ModelPart>* parts, const Matrix* places, BonePlace* to, BonePlace* root) const {
    const WorkMemory room(pose_bytes(skeleton->count));
    BonePlace* const all = room.as<BonePlace>();
    for (int32_t i = 0; i < skeleton->count; ++i) set_bone_place(&all[position(bones.items.get(), bones.count, parts[i].value)], places[i]);
    *root = all[0];
    const WorkMemory within(pose_bytes(skeleton->count));
    enter_all(skeleton->count, root, all, within.as<BonePlace>());
    map_pose(to_bodies.get(), within.as<BonePlace>(), body_skeleton->rest.get(), to);
}
void add_active(Ragdoll* r) {
    auto& all = active();
    if (position(all.items.get(), all.count, guest::to_guest(r)) == -1) append(all, r);
}
void remove_active(Ragdoll* r) {
    auto& all = active();
    const int32_t i = position(all.items.get(), all.count, guest::to_guest(r));
    if (i < 0) return;
    --all.count;
    all.items.get()[i] = all.items.get()[all.count];
}
void Ragdoll::pose(const Ptr<ModelPart>* parts, const Matrix* places) {
    const WorkMemory room(pose_bytes(bodies->skeleton->count));
    // Havok's calls stand exactly where the original has them. The world notes what it has to do later in records of 16 bytes: 0x6fff9b sets
    // only the first byte of their first word, and the rest of it is what earlier calls (0x75b8f6) have left on the stack.
    const port::AlignedFrame frame(16, 0x50);
    BonePlace& root = frame.at<BonePlace>(0x20);
    {
        const port::Deeper inner(frame.depth(0x10));
        start_pose(parts, places, room.as<BonePlace>(), &root);
    }
    port::call_at_depth(frame.depth(8));
    set_ragdoll_pose(bodies.get(), room.as<BonePlace>(), &root);
    port::call_at_depth(frame.depth(0));
    restart_pull(pull.get());
    pulled = 0;
    port::call_at_depth(frame.depth(8));
    put_ragdoll(bodies.get(), physics_world(), 1);
    add_active(this);
}
void Ragdoll::enter() {
    const WorkMemory room(pose_bytes(bodies->skeleton->count));
    SceneObject* const o = object.get();
    ModelInstance* const m = static_cast<ModelInstance*>(o->target.get());
    zge::update(m);
    o->flags &= ~SceneObject::Changed;
    body_pose(room.as<BonePlace>());
    const port::AlignedFrame frame(16, 0x60);            // as in pose()
    BonePlace& root = frame.at<BonePlace>(0x30);
    root.place = {m->place.x, m->place.y, m->place.z, 0};
    root.turn = m->turn;
    port::call_at_depth(frame.depth(8));
    set_ragdoll_pose(bodies.get(), room.as<BonePlace>(), &root);
    port::call_at_depth(frame.depth(0));
    restart_pull(pull.get());
    pulled = 0;
    port::call_at_depth(frame.depth(8));
    put_ragdoll(bodies.get(), physics_world(), 1);
    add_active(this);
}
void Ragdoll::follow(float seconds) {
    if (kNoTime > __builtin_fabsf(seconds) || !in_world()) return;
    SceneObject* const o = object.get();
    zge::update(static_cast<ModelInstance*>(o->target.get()));
    o->flags &= ~SceneObject::Changed;
    const WorkMemory room(pose_bytes(bodies->skeleton->count));
    {
        const WorkMemory within(pose_bytes(bodies->skeleton->count));
        body_pose(within.as<BonePlace>());
        enter_parents_at_origin(body_skeleton->parent_count, body_skeleton->parents.get(), within.as<BonePlace>(), room.as<BonePlace>());
    }
    const AlignedTemporary<BonePlace> root;
    root->place = {o->place.x, o->place.y, o->place.z, 0};
    root->turn = o->turn;
    // The first time the bodies jump into the pose instead of moving there.
    RagdollPull& p = *pull;
    const RagdollPull usual = p;
    if (!pulled) {
        p.hierarchy_gain = p.damping = p.velocity_gain = p.position_gain = 0;
        p.acceleration_gain = 1.0f;
        p.most_speed = p.most_spin = 30.0f;
    }
    pull_to_pose(&p, seconds, room.as<BonePlace>(), &*root, 0);
    if (!pulled) {
        std::copy_n(&usual.hierarchy_gain, 12, &p.hierarchy_gain);
        pulled = 1;
    }
}
void Ragdoll::lead() {
    if (!in_world()) return;
    const WorkMemory room(pose_bytes(skeleton->count));
    const BonePlace* const places = room.as<BonePlace>();
    {
        const WorkMemory within(pose_bytes(skeleton->count));
        model_pose(within.as<BonePlace>());
        enter_parents_at_origin(skeleton->parent_count, skeleton->parents.get(), within.as<BonePlace>(), room.as<BonePlace>());
    }
    SceneObject* const o = object.get();
    const Pose& shown = *o->poses;
    for (int32_t i = 0; i < skeleton->count; ++i) {
        const ModelPart* const part = bones.items.get()[i].get();
        const uint32_t name = part ? part->bone : model->name;
        BonePose* bone = shown.bones.get();
        while (bone->bone != name) ++bone;
        const Quaternion turn = places[i].turn;
        if (i) { set_turn(*bone, turn); continue; }
        if (pull->position_gain == 0) {                  // falls freely: the object goes along
            const port::Temporary<Vector> to;
            *to = {places[0].place.x, places[0].place.y, places[0].place.z, 0};
            move(o, &*to);
            set_place(*bone, ref<Vector>(kStillPlace));
        } else {
            Vector v{places[0].place.x - o->place.x, places[0].place.y - o->place.y, places[0].place.z - o->place.z, 0};
            rotate(&v, o->turn, v);
            set_place(*bone, v);
        }
        set_turn(*bone, turn_within(o->turn, turn));
    }
    mark_changed(o);
}
void Ragdoll::leave() {
    remove_active(this);
    RagdollBodies* const all = bodies.get();
    if (!all || !in_world()) return;
    const auto& list = all->bodies;
    void* const world = fields(list.items.get()[0].get()).world.get();
    bool complete = true;
    for (int32_t i = 0; i < list.count && complete; ++i) complete = bool(fields(list.items.get()[i].get()).world);
    if (complete) { take_ragdoll(all); return; }
    const port::Temporary<uint32_t> result;
    for (int32_t i = 0; i < all->joints.count; ++i) if (void* const j = all->joints.items.get()[i].get(); ref<addr>(guest::to_guest(j) + 8)) take_joint(world, &*result, j);
    for (int32_t i = 0; i < list.count; ++i) if (RigidBody* const b = list.items.get()[i].get(); fields(b).world) take_body(world, &*result, b);
}
void Ragdoll::set_strength(float v) {
    RagdollPull& p = *pull;
    p.hierarchy_gain = p.snap_gain = p.acceleration_gain = p.velocity_gain = 0;
    p.position_gain = v * v;
}

RigidBody* Ragdoll::body_of_bone(const ModelPart* part) const {
    const int32_t i = position(bones.items.get(), bones.count, guest::to_guest(part));
    const BonePair* const pair = i < 0 ? nullptr : find_pair(int16_t(i), &to_bodies->pairs);
    return pair ? bodies->bodies.items.get()[pair->to].get() : nullptr;
}
ModelPart* Ragdoll::bone_of_body(const RigidBody* b) const {
    const int32_t i = position(bodies->bodies.items.get(), bodies->skeleton->count, guest::to_guest(b));
    const BonePair* const pair = i < 0 ? nullptr : find_pair(int16_t(i), &from_bodies->pairs);
    return pair ? bones.items.get()[pair->to].get() : nullptr;
}
int Ragdoll::body_number(const RigidBody* b) const { return position(bodies->bodies.items.get(), bodies->bodies.count, guest::to_guest(b)); }
PhysicsArray<Ptr<RigidBody>>* ragdoll_bodies(const Ragdoll* r) { return &r->bodies->bodies; }
} // namespace xmn::zge
