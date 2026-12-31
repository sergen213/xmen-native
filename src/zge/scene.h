#pragma once
// Objects of the scene ("zobj"): a place and a turn, relative to a parent, that move something which can be seen, heard or touched.
#include "zge/containers.h"
#include "zge/math.h"

namespace xmn::zge {
struct Entity;
struct ModelPart;
struct Pose;
struct SceneObject;
struct SceneType {                                      // what the kinds of targets do; any function may be missing
    Callback<int(SceneObject*)> removed;                // 0: the object stays in the lists
    Callback<SceneObject*(SceneObject*, uint32_t flags)> copy;
    Callback<void(SceneObject*)> updated;
    Callback<void(SceneObject*, const Vector*)> moved;
    Callback<void(SceneObject*, const Quaternion*)> turned;
    Callback<void(SceneObject*, const Vector*)> scaled;
    Callback<void(SceneObject*, uint32_t)> hidden;
    Callback<uint32_t(SceneObject*)> name;              // a hash
    uint32_t unknown_20;
    Callback<const char*(SceneObject*)> text;
    Callback<void(SceneObject*, uint32_t*)> bone_names;
    Callback<uint32_t(SceneObject*)> bone_count;
    Callback<void(SceneObject*, Pose*)> posed;
};
struct SceneFamily { Ptr<SceneObject> parent; Ptr<ModelPart> part; Ptr<SceneObject> sibling, child; }; // part: the bone of the parent that carries it
struct SceneObject {
    enum Kind : uint32_t { Empty = 0, Model = 1, Light = 2, Emitter = 4, Camera = 5, KindMask = 0x1f };
    enum Flag : uint32_t { Hidden = 0x20, Attached = 0x80, Changed = 0x100, Listed = 0x200, PoseMoves = 0x400, PoseStill = 0x800, KeepsTurn = 0x1000, TellsEnd = 0x2000, HasShadow = 0x40000 };
    uint32_t flags;
    uint32_t unknown_04[3];
    Vector place;                                       // within the parent
    Quaternion turn;
    Ptr<SceneFamily> family;
    Ptr<const SceneType> type;
    AnyPtr target;                                      // depends on the kind
    uint32_t name;
    Callback<void(SceneObject*, uint32_t)> ends;        // with the flag TellsEnd
    uint32_t own_data;                                  // depends on the kind
    Ptr<Pose> poses;                                    // the first one is on screen, the others are mixed into it
    Ptr<Entity> entity;
    uint32_t unknown_50[4];
    uint32_t kind() const { return flags & KindMask; }
};
static_assert(sizeof(SceneFamily) == 0x10 && sizeof(SceneObject) == 0x60);
using VisitObject = Callback<int(SceneObject*, void*)>;

SceneObject* create_scene_object(uint32_t kind);        // hidden, without a type
SceneObject* create_empty_object();
int destroy(SceneObject*);                              // always 1. Its children stay, without a parent
int destroy_tree(SceneObject*, uint32_t kinds);         // kinds 0: nothing happens
SceneObject* copy(SceneObject*, uint32_t flags);        // 1: with its children
void move(SceneObject*, const Vector*);
void turn(SceneObject*, const Quaternion*);
void scale(SceneObject*, const Vector*);
void turn(SceneObject*, const Matrix*);
void hide(SceneObject*, uint32_t hidden);               // with its children
void mark_moved(SceneObject*);                          // the update of the next frame begins at the topmost parent
void update(SceneObject*);                              // tells it and its children where they are now
int start_scene();                                      // 0 without memory
int update_scene_objects();                             // all that moved. Always 1
Matrix* world_matrix(SceneObject*);                     // in static memory, without the fourth column
void attach(SceneObject*, SceneObject* parent, ModelPart*); // part 0: to the object itself
void detach(SceneObject*, uint32_t children_too);       // from its parent; children_too: they lose theirs
const char* text_of(SceneObject*);                      // "" if it has none
uint32_t name_of(SceneObject*);
int compare_objects(SceneObject* const*, SceneObject* const*); // by name, to sort them; equal names count as larger
int visit_children(SceneObject*, VisitObject, void* context); // always 1
int visit_kind(VisitObject, int32_t kind, void* context); // always 1
SceneObject* find_child(SceneObject*, uint32_t name);   // the last one with this name, at any depth
struct CopyPlace { Ptr<SceneObject> parent; uint32_t flags; };
// The first object with this name, or the one behind `after`. An object whose name comes first of all is not found.
SceneObject* find_scene_object(uint32_t name, uint32_t kind, SceneObject* after);

// A matrix on the stack of the original, on a boundary of 16 bytes.
class TemporaryMatrix {
    struct alignas(4) Room { char bytes[sizeof(Matrix) + 16]; };
    port::Temporary<Room> room_;
public:
    Matrix& operator*() const { return guest::ref<Matrix>((guest::to_guest(&*room_) + 15) & ~15u); }
};
} // namespace xmn::zge
