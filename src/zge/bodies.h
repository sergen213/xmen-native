#pragma once
// What ties a graphic object to the physics. A SingleBody follows its object or moves it; the other class with this table is a ragdoll,
// whose bodies move the bones of a model (zhkHierarchyController).
#include "zge/physics_original.h"
#include "zge/scene.h"

namespace xmn::zge {
struct GraphicObject;
struct BodyLink {                                        // zhkSingleBodyInterface when it is a SingleBody
    enum Slot : uint32_t { Destroy, Object, Follow, Lead, IsRagdoll, Enter, Leave };
    addr table;
    uint32_t unknown_04;                                 // 1
    uint32_t leads;                                      // after a step the object goes where the body is (0x495a30)

    bool is_ragdoll() { return port::virtual_call<uint32_t>(this, IsRagdoll); }
};
struct SingleBody : BodyLink {
    uint32_t unknown_0c[5];
    Matrix place;                                        // of the body, seen from the object
    Matrix object_place;                                 // the other way round
    Ptr<RigidBody> body;                                 // +a0
    Ptr<GraphicObject> object;

    SingleBody* create(GraphicObject*, RigidBody*, const Matrix* place); // the body moves to where the object is
    SingleBody* destroy(uint32_t release);
    void end();
    void set_place(const Matrix*);
    void follow(uint32_t as_movement, uint32_t children); // as_movement: arrives after this frame and pushes others on its way; else at once and it stops
    void lead();                                         // the object goes where the body is
    void enter();                                        // into the world
    void leave();
    void restart();                                      // as the file describes it, at the place of the object
    uint32_t in_world() const;
};
static_assert(sizeof(SingleBody) == 0xa8);
void set_body_place(RigidBody*, const Matrix*);          // at once
// Takes `move` of the speed and `turn_part` of the spin that would bring the body to the place and rotation after 1 / per_second seconds.
void drive_body(const Quaternion* turn, RigidBody*, const Vector* place, float per_second, float move, float turn_part, float most_speed, float most_turn);
void pull_body(const Vector* place, const Quaternion* turn, float per_second, RigidBody*); // on its way it pushes others

// ---- by the object. A ragdoll does not count, unless it says so ----
SingleBody* single_body(GraphicObject*);
RigidBody* body_of(GraphicObject*);
RigidBody* rigid_body(SceneObject*);
SingleBody* create_body(GraphicObject*);                 // from its geometry; 0: it has none, or has a body already
int create_bodies(GraphicObject*);                       // and of its children. Always 1
void bodies_follow(SceneObject*, uint32_t as_movement, uint32_t children);
void set_in_world(GraphicObject*, uint32_t in, uint32_t children); // ragdolls stay as they are
// ---- by a body: its owner is the property 1, a ragdoll as well ----
struct PropertyValue { AnyPtr first; uint32_t second; }; // hkpPropertyValue
PropertyValue* property_of(RigidBody*, PropertyValue* to, uint32_t key); // all 0 without it
BodyLink* owner_of_body(RigidBody*);
GraphicObject* object_behind_body(RigidBody*);
Entity* entity_behind_body(RigidBody*);
void destroy_body_of(GraphicObject*);                    // its BodyLink, if it has one
void set_data(ShapeUser*, uint32_t);                     // the word behind the count of users
// ---- by what the physics found: the place of a shape in a body ----
RigidBody* body_of_collidable(void* collidable);         // 0: it is no body
GraphicObject* object_behind(void* collidable);
Entity* entity_behind(void* collidable);
// The same, but a ragdoll does not count.
GraphicObject* object_of(void* collidable);
Entity* entity_of(void* collidable);
} // namespace xmn::zge
