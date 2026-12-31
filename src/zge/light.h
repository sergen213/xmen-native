#pragma once
// Lights, and the objects of the scene that move them. Also objects that are tied to a bone of a model when the model is there.
#include "zge/entity.h"

namespace xmn::zge {
struct ChunkReader;
struct Pose;
int start_lights();                                     // always 1, like end_lights()
int end_lights();
Light* create_light(uint32_t kind);
Light* copy_light(const Light*);
int throw_away(Light*);                                 // always 1. Nothing finds it any more; its memory lives for two more frames
void set_radius(Light*, float);
void set_colour(SceneObject*, const uint8_t* rgba);
void move_light(Light*, const Vector*);
void light_is_new(Light*);                              // for its sectors
int read_light(ChunkReader*, void*);                    // the chunk LITO; always 1
int attach_light(Light*);                               // its object, at the bone of the object that it belongs to; always 1

SceneObject* create_light_object(Light*, uint32_t listed); // listed: can be found by the name of the light
Light* light_of(const SceneObject*);
void list_light(SceneObject*);

// The lights that belong to one of the groups and reach into the box, the nearest ones first come. The rest of the room is filled with 0.
uint32_t lights_near(const Box*, Ptr<Light>* to, uint32_t room, uint32_t groups, Ptr<Light>* extra, uint32_t extra_room); // how many are in `to`
uint32_t lights_everywhere(Ptr<Light>* to, uint32_t room, uint32_t groups);

// ---- scene objects that wait for the bone of a model ----
struct AttachRequest { Ptr<SceneObject> object; uint32_t name; }; // name: of the object
SceneObject* create_attached_object();
int read_attached_object(ChunkReader*, void*);          // the chunk SDDA; always 1
int attach_if_there(SceneObject*, const AttachRequest*); // always 1. object 0: searched by its name
uint32_t extra_name_of(const SceneObject*);              // of such an object: what kind of thing it stands for
addr extra_of(const SceneObject*);                       // and the properties that came with it, 0: none

// ---- the place of a light, an emitter: the object, and its first bone within it ----
struct TargetPlace {
    Vector place;
    Quaternion turn;
    Vector pose_place;
    Quaternion pose_turn;
    uint32_t moved, turned;                             // what the target does not know yet
    uint32_t unknown_48[2];
    void take_pose(const SceneObject*);
    Vector whole_place();                               // changes pose_place.w
};
static_assert(sizeof(TargetPlace) == 0x50);
const Pose* main_pose(const SceneObject*);
Vector placed_in(const Quaternion&, const Vector& place, const Vector&); // place + the turned vector
void list_named(SceneObject*, uint32_t kind, uint32_t name); // it can be found by its name from now on
void unlist_named(SceneObject*, uint32_t kind);
} // namespace xmn::zge
