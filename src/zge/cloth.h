#pragma once
// Cloth ("point mass"): points with weight that are pulled towards rest lengths and towards bones, pushed out of convex hulls and balls,
// and after whose places bones of the figure are turned. Capes, coats, sleeves, tails and the hanging cloths of a level are made of it.
// A file describes it in chunks ZP..; a cloth is made from a description for one scene object.
#include "zge/containers.h"
#include "zge/math.h"

namespace xmn::zge {
struct BonePose;
struct ChunkReader;
struct ModelPart;
struct SceneObject;

struct ClothPoint {
    uint32_t skips_hulls;                              // not 0: the hulls do not push it (nothing here sets it)
    uint32_t file_flags[3];                            // +4, 1 if the description says so; nothing here reads them
    uint32_t fixed;                                    // +10, 1: stays where its bone is
    float radius;                                      // +14, of the bodies that a hanging cloth gets
    float mass, inverse_mass;                          // +18
    Vector place;                                      // +20
    Vector unknown_30;
    Vector velocity;                                   // +40
    Vector force;                                      // +50, its weight
    Vector target;                                     // +60, where the constraints of the step want it
    Vector pulled;                                     // +70, the sum of the places that constraints want, each times its weight
    float weight;                                      // +80, the sum of those weights
    uint32_t unknown_84[3];
    Vector previous;                                   // +90, the place before the step
    Vector on_bone;                                    // +a0, within its bone
    uint32_t id;                                       // +b0, by which the description names it
    Ptr<ModelPart> bone;                               // +b4
    Ptr<SceneObject> object;                           // +b8
    addr body;                                         // +bc, set by the game: the physics body of a hanging cloth
    Ptr<ClothPoint> next;                              // +c0
    uint32_t unused_c4[3];
};
static_assert(sizeof(ClothPoint) == 0xd0 && offsetof(ClothPoint, velocity) == 0x40 && offsetof(ClothPoint, on_bone) == 0xa0 && offsetof(ClothPoint, next) == 0xc0);

struct ClothConstraint {
    enum Kind : uint32_t {
        Distance,                                      // a and b keep the length `rest`
        Fixed,                                         // a is pulled to `place` in the world
        ToBone,                                        // a is put where `place` is within `bone`
        Offset,                                        // a and b keep the offset `place`, which turns with `bone`
    };
    Kind kind;
    Ptr<ClothPoint> a, b;
    float stiffness;                                   // +c
    float place[3];                                    // +10
    uint32_t unknown_1c;
    Ptr<ModelPart> bone;                               // +20
    Ptr<SceneObject> object;                           // +24, of `bone`
    float rest;                                        // +28
    Ptr<ClothConstraint> next;
};
static_assert(sizeof(ClothConstraint) == 0x30);

// A side of a convex hull, which moves with a bone. A point behind all sides of a hull is pushed out through the nearest one.
struct ClothPlane {
    static constexpr uint32_t kMostExempt = 15;
    Ptr<SceneObject> object;                           // 0 until it is placed the first time
    Ptr<ModelPart> bone;
    uint32_t unknown_08[2];
    Vector local_point, local_normal;                  // +10, +20, within the bone
    Vector point, normal;                              // +30, +40, in the world
    float distance;                                    // +50, of the plane from the origin along its normal
    Ptr<ClothPoint> exempt[kMostExempt];               // +54, points that were behind it from the start
    uint32_t exempt_count;                             // +90
    Ptr<ClothPlane> next;                              // +94
    uint32_t unused_98[2];
};
static_assert(sizeof(ClothPlane) == 0xa0 && offsetof(ClothPlane, normal) == 0x40 && offsetof(ClothPlane, exempt_count) == 0x90);
struct ClothHull {
    uint32_t unknown_00;
    Ptr<ClothPlane> planes;
    Ptr<ClothHull> next;
};
static_assert(sizeof(ClothHull) == 0x0c);
// A ball that moves with a bone and that points stay out of.
struct ClothBall {
    Ptr<ModelPart> bone;
    uint32_t unknown_04[3];
    float center[3];                                   // +10, in the world
    uint32_t unknown_1c;
    float local[3];                                    // +20, within the bone
    uint32_t unknown_2c;
    float radius;                                      // +30
    Ptr<ClothBall> next;                               // +34
    uint32_t unused_38[2];
};
static_assert(sizeof(ClothBall) == 0x40);
// A damped spring between two points; the game makes none.
struct ClothSpring {
    Ptr<ClothPoint> a, b;
    float stiffness, damping;
    Ptr<ClothSpring> next;
};
static_assert(sizeof(ClothSpring) == 0x14);

// A bone of the figure that is turned after the points: towards the direction from `from` to `to`.
struct ClothBone {
    uint32_t kind;                                     // 0: turn towards `to`; 1 to 6: axes of three points, high byte mirrors; 7: as the parent
    uint32_t has_no_parent;                            // 1: the bone is the root of its model
    Ptr<ClothPoint> from, to, side;                    // +8; side: the third point of the kinds 1 to 6
    Ptr<ModelPart> bone, parent;                       // +14
    Ptr<BonePose> pose;                                // +1c, of the object, that is turned
    Vector direction;                                  // +20, from `from` to `to` within the parent, as the cloth was made
    Quaternion rotation;                               // +30, in the world, after the last step
    Quaternion offset;                                 // +40, of the kinds 1 to 6
    Ptr<ClothBone> sibling;                            // +50, the bone of this cloth that is the parent of this one; it is done first
    Ptr<ClothBone> next;                               // +54
    uint32_t unused_58[2];
};
static_assert(sizeof(ClothBone) == 0x60 && offsetof(ClothBone, rotation) == 0x30 && offsetof(ClothBone, next) == 0x54);

struct Cloth {
    enum State : uint32_t { Off, Starts, On };         // as the heroes keep it for their cloths
    uint32_t unknown_00;
    uint32_t point_count;
    Ptr<ClothPoint> points;
    uint32_t constraint_count;
    Ptr<ClothConstraint> constraints;
    uint32_t bone_count;
    float iterations;                                  // +18: a step goes four times this often over the constraints
    Ptr<ClothBone> bones;
    Ptr<ClothHull> hulls;                              // +20
    Ptr<ClothBall> balls;
    Ptr<ClothSpring> springs;
    uint32_t unknown_2c;
    Ptr<SceneObject> object;                           // +30
    float scale;                                       // +34, of the rest lengths and offsets
    Ptr<Cloth> next;                                   // +38, made from the same files for the same object; stepped with this one
    AnyPtr file_block;                                 // +3c, of the chunk ZPFT
};
static_assert(sizeof(Cloth) == 0x40);

// ---- descriptions from the files --------------------------------------------------------------------------
struct ClothHeader { uint32_t name, asset; };          // ZPDF
struct ClothPointRecord {                              // ZPPT
    uint32_t id, bone, unknown_08, weighed, pinned, flags[3];
    float gravity, mass, radius, place[3];             // +20; place within the bone
    Ptr<ClothPointRecord> next;
};
static_assert(sizeof(ClothPointRecord) == 0x3c);
struct ClothBoneRecord {                               // ZPLM
    uint32_t unknown_00, from, to, bone;               // from, to: ids of points
    Ptr<ClothBoneRecord> next;
};
static_assert(sizeof(ClothBoneRecord) == 0x14);
struct ClothConstraintRecord {                         // ZPCT
    uint32_t unknown_00;
    ClothConstraint::Kind kind;
    uint32_t a, b, bone;                               // a, b: ids of points
    float stiffness;                                   // +14
    uint32_t unknown_18;
    float place[3];                                    // +1c
    Ptr<ClothConstraintRecord> next;                   // +28
};
static_assert(sizeof(ClothConstraintRecord) == 0x2c);
struct ClothHullRecord {                               // ZPVL
    static constexpr uint32_t kMostPlanes = 10;
    uint32_t id, bone, planes;
    float normal[kMostPlanes][3], point[kMostPlanes][3]; // within the bone
    Ptr<ClothHullRecord> next;                         // +fc
};
static_assert(sizeof(ClothHullRecord) == 0x100 && offsetof(ClothHullRecord, point) == 0x84);
struct ClothExempt { uint32_t point, hull; };          // ZPIG: this point is never pushed out of that hull
struct ClothDescription {                              // ZPDN
    Ptr<ClothHeader> header;
    Ptr<ClothPointRecord> points;
    Ptr<ClothBoneRecord> bones;
    Ptr<ClothConstraintRecord> constraints;
    Ptr<ClothHullRecord> hulls;                        // +10
    Ptr<ClothExempt> exempt;
    uint32_t exempt_count;
    AnyPtr file_block;                                 // +1c
    Ptr<ClothDescription> next_of_asset;               // set by descriptions_of_asset
};
static_assert(sizeof(ClothDescription) == 0x24);

int register_cloth_readers();                          // of the chunks ZP... Always 1
int forget_cloth_descriptions();                       // always 1
void free_cloth_description(ClothDescription*);
int delete_cloth_description(ClothDescription*);       // for the pool; 0 without one
int read_cloth_description(ChunkReader*);              // ZPDN; 0 if it is no container
int read_cloth_header(ChunkReader*);                   // the others are always 1
int read_cloth_point(ChunkReader*);
int read_cloth_bone(ChunkReader*);
int read_cloth_constraint(ChunkReader*);
int read_cloth_hull(ChunkReader*);
int read_cloth_exemptions(ChunkReader*);
int read_cloth_block(ChunkReader*);
ClothDescription* descriptions_of_asset(uint32_t asset); // linked by next_of_asset
int cloth_by_name(uint32_t asset, uint32_t name);      // 1 if there is such a description

// ---- making and freeing -------------------------------------------------------------------------------------
Cloth* create_cloth(SceneObject*, uint32_t asset);     // of every description of the asset, linked by next; 0 if one cannot be made
Cloth* make_cloth(SceneObject*, uint32_t asset, uint32_t name); // of one description; 0 if it cannot be made
void destroy_cloth(Cloth*);                            // with all that follow it
Cloth* make_empty_cloth(SceneObject*);
ClothPoint* add_point(Cloth*, ModelPart*, uint32_t fixed, const float place[3], float mass, uint32_t id);
ClothPoint* find_point(const Cloth*, uint32_t id);     // 0 if there is none
ClothConstraint* add_distance_constraint(Cloth*, ClothPoint* a, ClothPoint* b, float stiffness);
ClothConstraint* add_fixed_constraint(Cloth*, ClothPoint*, const float place[3], float stiffness);
ClothConstraint* add_bone_constraint(Cloth*, ClothPoint*, ModelPart*, float stiffness);    // 0 without a bone
ClothConstraint* add_offset_constraint(Cloth*, ClothPoint* a, ClothPoint* b, ModelPart*, float stiffness); // 0 without a bone
ClothBone* add_cloth_bone(Cloth*, ModelPart*, ClothPoint* from, ClothPoint* to);
ClothHull* add_hull(Cloth*);
ClothPlane* add_plane(ClothHull*, ModelPart*, const float point[3], const float normal[3]);
ClothBall* add_ball(Cloth*, ModelPart*, const Vector* local, float radius);
void remove_point(Cloth*, ClothPoint*);                // the first one of the list is not freed
void remove_constraint(Cloth*, ClothConstraint*);
void release_cloth_points(ClothPoint*);                // each function frees a whole list
void release_cloth_bones(ClothBone*);
void release_cloth_constraints(ClothConstraint*);
void release_cloth_planes(ClothPlane*);
void release_cloth_hulls(ClothHull*);
void release_cloth_balls(ClothBall*);
void release_cloth_springs(ClothSpring*);

// ---- moving ------------------------------------------------------------------------------------------------
void prepare_cloth(Cloth*);                            // orders the bones: parents first
void settle_cloth(Cloth*);                             // every point at rest where its bone holds it
void set_cloth_iterations(Cloth*, float);
// One step of this cloth and those that follow it: the points fall and are held, then the bones are turned after them.
// update_model: the model is brought up to date first. keep_bones: finish_cloth() is left out.
void simulate_cloth(Cloth*, float seconds, uint32_t update_model, uint32_t keep_bones);
void finish_cloth(Cloth*);                             // turns the bones after the points
void place_plane(ClothPlane*);                         // where its bone is now (the object of the cloth that is stepped)
void place_cloth_plane(Cloth*, ClothPlane*);           // the same, naming that cloth
void push_out_of_hulls(ClothPoint*);                   // of the cloth that is stepped
void push_out_of_ball(Cloth*, ClothBall*);             // all its points
void apply_spring(ClothSpring*);                       // to the velocities
void apply_offset_constraint(ClothConstraint*);
void axes_of_cloth_bone(const ClothBone*, Matrix* to); // of its three points; writes the three axes only
} // namespace xmn::zge
