#pragma once
// A model whose bones hang on bodies with joints between them (zhkHierarchyController). While its animation leads, the bodies are pulled
// into the pose on the screen; without strength they fall freely and the bones follow them.
#include "zge/bodies.h"
#include "zge/entity.h"
#include "zge/poses.h"

namespace xmn::zge {
struct Ragdoll : BodyLink {
    Ptr<Skeleton> skeleton;                    // of the model
    Ptr<Skeleton> body_skeleton;               // one bone for each body
    Ptr<Mapper> to_bodies, from_bodies;
    Ptr<original::RagdollBodies> bodies;
    Ptr<original::RagdollPull> pull;
    PhysicsArray<Ptr<ModelPart>> bones;                  // +24, in the order of `skeleton`
    Ptr<ModelInstance> model;                            // +30
    Ptr<SceneObject> object;
    uint32_t pulled;                                     // since the last pose()

    Ragdoll* create(SceneObject*, uint32_t layer);
    Ragdoll* destroy(uint32_t release);
    void end();
    int make(SceneObject*, uint32_t layer);              // 0: the geometry has no joints that fit
    int make_bodies(PhysicsArray<Ptr<RigidBody>>*, PhysicsArray<AnyPtr>* joints, uint32_t layer);
    int make_skeleton();
    int add_bone(Skeleton*, ModelPart*, uint16_t* count, int16_t parent);
    void make_mappers();

    void pose(const Ptr<ModelPart>* parts, const Matrix* places); // the bodies stand there at once, and enter the world
    void bone_places(BonePlace* to, uint32_t space) const; // of the model as it is; space: see bone_matrix()
    void follow(float seconds);                          // pulls the bodies into the pose of the model
    void lead();                                         // the pose of the bodies becomes that of the model
    void enter();                                        // into the world, standing as the model stands
    void leave();
    bool in_world() const;
    void set_strength(float);                            // of the pull. 0: falls freely
    // Steps of pose(), follow() and lead().
    void body_pose(BonePlace* to) const;                 // as the model stands
    void model_pose(BonePlace* to) const;                // as the bodies lie
    void start_pose(const Ptr<ModelPart>* parts, const Matrix* places, BonePlace* to, BonePlace* root) const;
    GraphicObject* root() const { return model->root(); }
    RigidBody* body_of_bone(const ModelPart*) const;
    ModelPart* bone_of_body(const RigidBody*) const;
    int body_number(const RigidBody*) const;             // or -1
};
static_assert(sizeof(Ragdoll) == 0x3c);
bool may_be_ragdoll(const SceneObject*);                 // a model without a body
int collect_bone_name(ModelInstance*, ModelPart*, PhysicsArray<Ptr<const char>>* to); // a visit_parts() visit. Always 1
Vector place_in_model(const ModelPart*);                 // when nothing moves
// space 0: the world, 1: the model, 2: the parent of the bone
Matrix* bone_matrix(const ModelInstance*, const ModelPart*, Matrix* to, uint32_t space);
} // namespace xmn::zge
