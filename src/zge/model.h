#pragma once
// Models: a skeleton of parts with a pose. Two kinds: every part is a graphic object of its own and the level has joined them, or one graphic
// object (Single) whose points follow the bones. A model of the second kind comes from a file (MDLB, MDL2, MOBO).
#include "zge/bodies.h"
#include "zge/entity.h"

namespace xmn::zge {
struct ChunkReader;
int start_models();                                      // always 1
ModelInstance* create_model(uint32_t single);
int release(ModelInstance*);                             // always 1
void create_parts(ModelInstance*, uint32_t count, uint32_t room);
ModelInstance* find_model(uint32_t name, uint32_t index); // the index-th with this name
ModelInstance* model_of(const GraphicObject*);
ModelInstance* copy_model(const ModelInstance*);         // shows the same objects
ModelInstance* copy(const ModelInstance*, uint32_t flags); // with objects of its own
// A model for an object of the level; `pattern` is copied when it belongs to another object already. The result is in static memory.
enum MakeModel : uint32_t { AlsoWithoutParts = 1, UsePattern = 2 };
int make_model(ModelInstance* pattern, GraphicObject*, uint32_t how); // 0: it has parts, but they could not be joined

int update(ModelInstance*);                              // place, scale and pose reach its objects. Always 1
void place(ModelInstance*, const Matrix*);
void take_pose(ModelInstance*);                          // from what animations have set
void place_parts(ModelInstance*);                        // from within their parents
int set_scale(ModelInstance*, const Vector*);            // always 1
void set_pose(ModelInstance*, Pose*);                    // this one it shows from now on
void update_box(ModelInstance*);
void follow_with_box(ModelInstance*, const Vector* margin, uint32_t interval); // interval 0: the box stays that of the geometry

using VisitPart = Callback<int(ModelInstance*, ModelPart*, void*)>;
int visit_parts(ModelInstance*, VisitPart, void* context); // 0 if a visit stopped it
Vector* point_of_bone(const ModelInstance*, const ModelPart*, const Vector* within, Vector* to, uint32_t space); // space: see bone_matrix()
Vector* place_of_bone(const ModelInstance*, const ModelPart*, Vector* to, uint32_t space); // space 2: when nothing moves

SceneObject* create_model_object(ModelInstance*);
SceneObject* model_object_of(GraphicObject*, uint32_t listed); // makes the model, too; 0: the object belongs to another one. listed: can be found by its name
void list_model(SceneObject*);
struct SceneObject;
void update_model_of(SceneObject*);                      // of its figure, for this step
ModelPart* parts_of(SceneObject*);
Matrix* bone_matrix_of(SceneObject*, const ModelPart*, Matrix*, uint32_t space);
} // namespace xmn::zge
