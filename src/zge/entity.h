#pragma once
// What the game knows as one thing in the world. An entity joins a logical place with whatever shows or moves it: a model, a graphic
// object, a body of the physics or a light. The virtual table belongs to the original until every class of the game is rewritten.
#include "zge/containers.h"
#include "zge/math.h"
#include "zge/scene.h"

namespace xmn::zge {
struct Entity;
// Objects of the renderer and of the physics. Only what entities need.
struct GraphicObject;
struct GraphicLinks { Ptr<GraphicObject> child, sibling, parent; };
struct BodyLink;
struct Geometry;
struct Detail;
struct ObjectLights;
struct PartPose;
struct BonePose;
struct Mesh;
struct MaterialSet;
struct ObjectView {                                      // of a graphic object, for each of the pictures that are prepared
    Vector place;                                        // in the space of the camera; z: how far in front of it
    Ptr<Mesh> mesh;                                      // of the level of detail below
    Ptr<MaterialSet> materials;
    uint32_t drawn;                                      // bits 0 to 26: LevelGrid::frame when it was seen last, 28 to 31: the level of detail
    uint8_t alpha[3], unknown_1f;                        // [2]: fades it out near the distance where the last level of detail ends
};
static_assert(sizeof(ObjectView) == 0x20);
struct DrawFilter {                                      // asked before an object goes into the lists of the picture
    Callback<int(GraphicObject*, int32_t* level, addr context)> allows; // 0: not this time; may change the level of detail
    addr context;
};
struct GraphicObject {
    enum Flag : uint32_t { Shown = 1, InWorld = 2, WithoutBody = 8, Sky = 0x10, OnlyInView = 0x40 }; // Sky: follows the camera
    uint32_t flags;
    uint32_t draw_flags;                                // see graphic_object.cpp and scene_objects.cpp
    addr zone;                                          // where it stands; its name while a level is read
    Ptr<Geometry> geometry;                             // with all levels of detail
    uint32_t name;
    uint32_t cell;                                      // where it was when its zone was searched: 16 bits of x, 16 of z
    Ptr<Detail> detail;                                 // +18: the level that is used
    uint32_t look;                                      // bits 0 to 3: its number, 16: throws a shadow, 17: a flat one, 18 and 19: the mode, 20 to 27: how solid it is, 28 to 31: users
    Matrix matrix;                                      // +20, within its parent
    Matrix world;                                       // +60
    Box box;                                            // +a0, in the world
    Vector middle;                                      // +c0; w: the diagonal
    float origin[3];                                    // +d0: how far the first bone is from where it stands without a pose
    uint32_t unknown_dc[13];
    char text[32];                                      // +110: the name
    ObjectView views[2];                                // +130, by look_index()
    Ptr<DrawFilter> filter;                             // +170, 0: none
    Ptr<PartPose> bones;                                // +174, of the model with the flag Single
    float fade;                                         // factor on how solid it is
    uint32_t section;                                   // of the picture, near to far
    AnyPtr values;                                      // +180: Buffer, from the file
    Ptr<Entity> entity;
    Ptr<ObjectLights> lights;                           // made at the first use
    uint32_t small_part;                                // from a pool of its own
    Ptr<BodyLink> body;                                 // +190
    Ptr<GraphicLinks> links;
};
static_assert(sizeof(GraphicObject) == 0x198 && offsetof(GraphicObject, views) == 0x130 && offsetof(GraphicObject, bones) == 0x174);
struct PartPose { Matrix in_parent, matrix; };          // matrix: in the world, or within the object when the model is a single one
struct ModelPart {                                      // a bone
    Ptr<GraphicObject> object;
    uint32_t number, bone;                              // number: of the file; bone: hash of its name
    Ptr<const char> name;
    Ptr<BonePose> bone_pose;                            // that an animation sets
    Ptr<PartPose> pose;
    uint32_t unknown_18[2];
    Vector place;                                       // within the parent, when nothing moves
    Ptr<ModelPart> child, sibling, parent;
    uint32_t unknown_3c;
};
static_assert(sizeof(ModelPart) == 0x40);
struct Pose;
struct ModelInstance {                                  // several graphic objects that move together, or one whose shape follows bones
    enum Flag : uint32_t { Scaled = 1, NewPose = 2, Single = 4, IsCopy = 8, Placed = 0x10, InLevel = 0x20 }; // IsCopy: its objects die with it
    uint32_t type;                                      // the low byte: 1
    uint32_t unknown_04;
    uint32_t flags;
    Ptr<SceneObject> scene_object;
    Vector place;
    Vector size;                                        // +20: a factor for each axis
    Quaternion turn;                                    // +30
    uint32_t room;                                      // +40, for how many parts there is memory
    uint32_t count;
    Ptr<ModelPart> parts;                               // +48
    uint32_t name;
    Ptr<const char> text;
    uint32_t can_pose;                                  // +54
    Ptr<Pose> pose;                                     // that is on the screen
    Ptr<PartPose> poses;                                // with the flag Single its own; the others use the matrices of their objects
    Ptr<char[32]> names;
    Ptr<GraphicObject> single;                          // +64
    uint8_t box_interval, box_age, unknown_6a[6];       // interval 0: the box is not computed from the bones
    Vector margin;                                      // around the bones
    Box box;
    GraphicObject* root() const { return flags & Single ? single.get() : parts->object.get(); }
};
static_assert(sizeof(ModelInstance) == 0xa0);
ModelPart* find_part(const ModelInstance*, uint32_t bone); // 0 if there is none
struct Zone;                                             // a room of the level
struct Emitter {
    uint32_t unknown_00;
    uint8_t flags;                                      // 1: shown
    uint8_t unknown_05;
    uint16_t users;
    uint32_t unknown_08;
    int32_t priority;                                   // SetPriority
    Ptr<Zone> zone;
    AnyPtr material;                                    // +14
    uint32_t unknown_18[2];
    Matrix matrix;                                      // +20
    Vector place_before, place_in_view, place;          // place_before: when it last made particles
    AnyPtr settings;                                    // +90: what comes out of it; also the mesh, at +1a0
    uint32_t name;                                      // +94
    float shown;                                        // +98: 0 to 1, less where it begins and ends to be seen
    uint32_t unknown_9c;
    AnyPtr extra;                                       // +a0
    uint32_t unknown_a4[3];
    uint32_t model, model_part;                         // +b0: name of the model it is to sit on, 0: none; and number of the part
    uint32_t unknown_b8[2];
};
static_assert(sizeof(Emitter) == 0xc0);
struct Light {
    enum Kind : uint32_t { Everywhere = 0, Everywhere1 = 1, Limited = 2, Spot = 3, Spot4 = 4, LimitedWithExtra = 5 };
    enum Flag : uint16_t { On = 1, ThrownAway = 2, Changed = 4, NotInSectors = 8, unknown_10 = 0x10, Negative = 0x20 };
    Ptr<Light> next, previous;
    uint8_t type, unknown_09[3];                        // 3: a light
    uint8_t unknown_0c, unknown_0d;
    uint16_t users;
    uint32_t number;                                    // the upper 8 bits: of the level
    uint32_t name;                                      // +14
    uint32_t extra_name, extra_bytes;                   // extra_name: the first word that the file has behind the light
    AnyPtr extra;                                       // the file has it behind the light
    uint32_t kind, last_search;
    float radius;
    uint16_t groups, flags;                             // groups: only seen by things that belong to one of them
    uint32_t unknown_34[3];
    Vector place;                                       // +40
    Vector direction;                                   // +50
    float colour[4];
    uint32_t parent_name, parent_bone;
    uint32_t with_extra, unknown_7c, unknown_80[4];       // with_extra: from the file, makes the kind LimitedWithExtra. unknown_80: the numbers that follow
    float strength;                                     // +90
    uint32_t unknown_94[11];

    float outer_angle() const { return std::bit_cast<float>(unknown_80[0]); } // of a spot, in degrees
    float inner_angle() const { return std::bit_cast<float>(unknown_80[1]); }
    float falloff() const { return std::bit_cast<float>(unknown_80[2]); }     // the part of the radius over which it grows darker
};
static_assert(sizeof(Light) == 0xc0);
struct Placement {                                      // a place without anything that could be seen
    Vector place;
    Quaternion turn;
    uint32_t unknown_20[6];
    AnyPtr unknown_38;
};

struct EntitySource { Ptr<ModelInstance> model; Ptr<GraphicObject> object; Ptr<Placement> placement; Ptr<Emitter> emitter; Ptr<Light> light; }; // one of them

struct Entity {
    enum Kind : uint32_t { Nothing, WithModel, WithObject, WithEmitter, WithLight };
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
    void set_emitter(Emitter*);
    void set_light(Light*);
    void attach(SceneObject*);                          // 0: detach
    SceneObject* scene_object_for_target() const;       // of a graphic object; made if necessary

    GraphicObject* object() const;                      // the first one of a model
    Emitter* emitter() const { return kind == WithEmitter ? guest::ptr<Emitter>(target) : nullptr; }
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
const char* entity_type_name();                         // slot 9 of an entity's table

Zone* zone_at(const Vector*);                           // 0: outside of all
void move_emitter(Emitter*, const Matrix*);
SceneObject* create_emitter_object(Emitter*, uint32_t listed); // listed: can be found by the name of the emitter
struct ModelLoaded { Ptr<SceneObject> object; uint32_t name; }; // a model that has just come, as the original hands it over. object 0: found by its name
// Gives the emitter an object, on its model if it names one. With `only`: only if that is its model. Always 1.
int attach_emitter_to_model(Emitter*, const ModelLoaded* only);
void attach_emitters();                                  // all of them, after a level has been read
void attach_emitters_of_model(SceneObject*, uint32_t name);
} // namespace xmn::zge
