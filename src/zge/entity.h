#pragma once
// What the game knows as one thing in the world. An entity joins a logical place with whatever shows or moves it: a model, a graphic
// object, a body of the physics or a light. The virtual table belongs to the original until every class of the game is rewritten.
#include "zge/containers.h"
#include "zge/math.h"

namespace xmn::zge {
struct Entity;
// Objects of the scene ("zobj"), of the renderer and of the physics. Only what entities need.
struct Pose;
struct SceneObject;
struct SceneType {                                      // functions of a kind of objects; any may be missing
    Callback<int(void*)> unknown_00, removed, unknown_08;
    Callback<void(void*, const Vector*)> moved;
    Callback<void(void*, const Quaternion*)> turned;
    Callback<int(void*)> unknown_14, unknown_18;
    Callback<uint32_t(void*)> name;
    uint32_t unknown_20;
    Callback<const char*(SceneObject*)> text;
    Callback<void(SceneObject*, uint32_t*)> bone_names;
    Callback<uint32_t(SceneObject*)> bone_count;
    Callback<void(SceneObject*, Pose*)> posed;
};
struct SceneFamily { Ptr<SceneObject> parent; uint32_t bone; Ptr<SceneObject> sibling, child; };
struct SceneObject {
    enum Kind : uint32_t { Model = 1, Light = 2, Body = 4, KindMask = 0x1f };
    enum Flag : uint32_t { Hidden = 0x20, Still = 0x80, Changed = 0x100 };
    uint32_t flags;
    uint32_t unknown_04[3];
    Vector place;
    Quaternion turn;
    Ptr<SceneFamily> family;
    Ptr<SceneType> type;
    AnyPtr target;                                      // depends on the kind
    uint32_t name;
    uint32_t unknown_40[2];
    Ptr<Pose> poses;                                    // the first one is on screen, the others are mixed into it
    Ptr<Entity> entity;
    uint32_t unknown_50[4];
};
static_assert(sizeof(SceneObject) == 0x60);
struct GraphicObject;
struct GraphicLinks { Ptr<GraphicObject> child, sibling, parent; };
struct GraphicObject {
    uint32_t unknown_00[3];
    Ptr<uint8_t> unknown_0c;
    uint32_t name;
    uint32_t unknown_14[3];
    Matrix matrix;                                      // +20
    uint32_t unknown_60[72];
    AnyPtr unknown_180;
    Ptr<Entity> entity;
    uint32_t unknown_188[2];
    AnyPtr unknown_190;
    Ptr<GraphicLinks> links;
};
static_assert(sizeof(GraphicObject) == 0x198);
struct ModelPart { Ptr<GraphicObject> object; uint32_t unknown_04, bone, unknown_0c[5]; Vector place; uint32_t unknown_30[4]; };
static_assert(sizeof(ModelPart) == 0x40);
struct ModelInstance {                                  // several graphic objects that move together
    uint32_t unknown_00[2];
    uint32_t flags;
    uint32_t unknown_0c;
    Vector place;
    uint32_t unknown_20[4];
    Quaternion turn;                                    // +30
    uint32_t unknown_40;
    uint32_t count;
    Ptr<ModelPart> parts;                               // +48
    uint32_t unknown_4c[6];
    Ptr<GraphicObject> single;                          // +64, with the flag 4
    GraphicObject* root() const { return flags & 4 ? single.get() : parts->object.get(); }
};
static_assert(sizeof(ModelInstance) == 0x68);
struct Body {
    uint32_t unknown_00[5];
    uint32_t unknown_14[3];
    Matrix matrix;                                      // +20
    uint32_t unknown_60[12];
    AnyPtr unknown_90;
    uint32_t name;                                      // +94
    uint32_t unknown_98[2];
    AnyPtr unknown_a0;
};
struct Light {
    uint32_t unknown_00[5];
    uint32_t name;                                      // +14
    uint32_t unknown_18[2];
    AnyPtr unknown_20;
    uint32_t unknown_24[3];
    uint32_t flags_30;                                  // bytes 2 and 3 are used
    uint32_t unknown_34[3];
    Vector place;                                       // +40
    Vector direction;                                   // +50
};
struct Placement {                                      // a place without anything that could be seen
    Vector place;
    Quaternion turn;
    uint32_t unknown_20[6];
    AnyPtr unknown_38;
};

struct EntitySource { Ptr<ModelInstance> model; Ptr<GraphicObject> object; Ptr<Placement> placement; Ptr<Body> body; Ptr<Light> light; }; // one of them

struct Entity {
    enum Kind : uint32_t { Nothing, WithModel, WithObject, WithBody, WithLight };
    enum Slot : uint32_t { HasSceneObject, Placed, SetPlace, SetMatrix, SetTurn, GetSceneObject = 6, GetPlace = 13, GetMatrix, GetTurn, SceneObjectGone };
    addr table;
    Ptr<void*> ring_next, ring_previous;                // of things that point here; always empty in this build
    uint32_t name;
    uint32_t number;                                    // every entity has its own
    Ptr<Placement> placement;
    Kind kind;
    addr target;                                        // depends on kind
    Ptr<SceneObject> scene_object;
    Ptr<PointerArray> components;

    Entity* create();
    Entity* create(const char* text);
    Entity* create(const char* text, const EntitySource&);
    void destroy();
    Entity* destroy_and_free(uint32_t with_memory);     // bit 0
    void set_name(const char*);

    // They do nothing if the entity already shows something of another kind.
    void set_model(ModelInstance*);
    void set_object(GraphicObject*);                    // finds out if the object belongs to a model
    void set_placement(Placement*);
    void set_body(Body*);
    void set_light(Light*);
    void attach(SceneObject*);                          // 0: detach
    SceneObject* scene_object_for_target() const;       // of a graphic object; made if necessary

    GraphicObject* object() const;                      // the first one of a model
    Body* body() const { return kind == WithBody ? guest::ptr<Body>(target) : nullptr; }
    Light* light() const { return kind == WithLight ? guest::ptr<Light>(target) : nullptr; }
    void remove_component(void*);
    void add_component(void*);
    void remove_components();

    // ---- virtual functions, in the version of this class ----
    int has_scene_object() const { return scene_object.value != 0; }
    SceneObject* get_scene_object();                    // makes one if necessary
    int set_place(const Vector*);
    int set_turn(const Quaternion*);
    int set_matrix(const Matrix*);                      // the axes only
    const Vector* place();
    int matrix(Matrix* to);                             // the axes; the place is 0
    int turn(Quaternion* to);
    void* unknown_11() const;
    void* unknown_12() const;
};
static_assert(sizeof(Entity) == 0x28);

int set_owner(GraphicObject*, Entity*);                 // always 1, for visit_objects
Entity* owner(const GraphicObject*);
Entity* entity_of(const SceneObject*);
int remove_scene_object(SceneObject*, void*);           // with everything below it; always 1
void* brain_of(const Entity*);                         // of the thing that owns the graphic object
uint32_t entity_type();
} // namespace xmn::zge
