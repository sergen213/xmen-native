// Models: their parts, poses, files, and the scene objects that show them.
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/model.h"

namespace xmn::zge {
void join_parts(ModelPart*, uint32_t, PartPose*, char (*)[32]);
void copy_parts(ModelPart*, uint32_t, const ModelPart*);
void free_model(ModelInstance*);
int count_parts(GraphicObject*, uint32_t*);
int add_parts(GraphicObject*, ModelPart*);
int make_model_for(GraphicObject*, void*);
int copy_state(ModelInstance*, const ModelInstance*);
int read_skeleton(ChunkReader*, void*);
int read_bones(ChunkReader*, ModelInstance*);
int read_model(ChunkReader*, void*);
int add_bone_to_box(ModelInstance*, ModelPart*, Box*);
void set_box(GraphicObject*, const Box*);
void bone_names(const ModelInstance*, uint32_t*);
uint32_t bone_name(const ModelInstance*, const ModelPart*);
void set_bone_name(ModelInstance*, ModelPart*, uint32_t);
SceneObject* model_object_named(uint32_t, uint32_t);
SceneObject* copy_model_object(SceneObject*, uint32_t);
int model_object_removed(SceneObject*);
int model_updated(SceneObject*);
void update_model_of(SceneObject*);
int model_moved(SceneObject*, const Vector*);
int model_turned(SceneObject*, const Quaternion*);
int model_scaled(SceneObject*, const Vector*);
void model_posed(SceneObject*, Pose*);
int model_shown(GraphicObject*);
uint32_t model_name(SceneObject*);
int model_hidden(SceneObject*, uint32_t hidden);
const char* model_text(SceneObject*);
uint32_t bone_count_of(SceneObject*);
void bone_names_of(SceneObject*, uint32_t*);
ModelPart* parts_of(SceneObject*);
void point_of_bone_of(SceneObject*, const ModelPart*, const Vector*, Vector*, uint32_t);
Vector* place_of_bone_of(SceneObject*, const ModelPart*, Vector*, uint32_t);
Matrix* bone_matrix_of(SceneObject*, const ModelPart*, Matrix*, uint32_t);
namespace {
using port::At;
using port::function;
using port::registers;
ModelPart* parts(const ModelInstance* m) { return m->parts.get(); }
ModelPart* parent_of(const ModelInstance*, const ModelPart* p) { return p->parent.get(); }
uint32_t bone_count(const ModelInstance* m) { return m->count; }
GraphicObject* root_of(const ModelInstance* m) { return m->root(); }

constexpr port::Binding kModels[] = {
    registers<&place_parts, At::None, At::Eax>(0x4591c0, "zge::place_parts"),
    registers<&copy_parts, At::None, At::Eax, At::Ecx, At::Edi>(0x4593b0, "zge::copy_parts"),
    registers<&join_parts, At::None, At::Ecx>(0x459460, "zge::join_parts"),
    function<&create_model>(0x459910, "zge::create_model"),
    registers<&create_parts, At::None, At::Ebx, At::Eax, At::Ecx>(0x459990, "zge::create_parts"),
    registers<&free_model, At::None, At::Esi>(0x459a40, "zge::free_model"),
    function<&count_parts>(0x459ad0, "zge::count_parts"),
    function<&add_parts>(0x459b00, "zge::add_parts"),
    function<&copy_model>(0x459bb0, "zge::copy_model"),
    registers<&model_of, At::Eax, At::Edi>(0x459cb0, "zge::model_of"),
    registers<&make_model, At::Eax, At::Eax, At::Ecx>(0x459cf0, "zge::make_model"),
    registers<&take_pose, At::None, At::Esi>(0x459e10, "zge::take_pose"),
    registers<&place, At::None, At::Stack, At::Esi>(0x45a070, "zge::place_model"),
    function<&add_bone_to_box>(0x45a630, "zge::add_bone_to_box"),
    registers<&set_box, At::None, At::Esi, At::Edx>(0x45a720, "zge::set_box"),
    registers<&update_box, At::None, At::Edi>(0x45a890, "zge::update_box"),
    function<&follow_with_box>(0x45a970, "zge::follow_with_box"),
    function<&start_models>(0x45aa10, "zge::start_models"),
    function<pick<ModelInstance*(const ModelInstance*, uint32_t)>(&copy)>(0x45aa90, "zge::copy_model_with_objects"),
    registers<&copy_state, At::Eax, At::Edi, At::Edx>(0x45ab20, "zge::copy_model_state"),
    function<pick<int(ModelInstance*)>(&release)>(0x45ac20, "zge::release_model"),
    function<&find_model>(0x45acd0, "zge::find_model"),
    registers<pick<int(ModelInstance*)>(&update), At::Eax, At::Eax>(0x45ad20, "zge::update_model"),
    registers<&set_scale, At::Eax, At::Eax, At::Ecx>(0x45b0e0, "zge::set_model_scale"),
    function<&bone_count>(0x45b170, "zge::bone_count"),
    function<&find_part>(0x45b180, "zge::find_part"),
    function<&point_of_bone>(0x45b1b0, "zge::point_of_bone"),
    registers<&place_of_bone, At::Eax, At::Stack, At::Eax, At::Esi, At::Ecx>(0x45b280, "zge::place_of_bone"),
    function<&parts>(0x45b750, "zge::parts_of_model"),
    function<&parent_of>(0x45b760, "zge::parent_of_bone"),
    function<&bone_name>(0x45b770, "zge::bone_name"),
    function<&set_bone_name>(0x45b790, "zge::set_bone_name"),
    function<&bone_names>(0x45b7c0, "zge::bone_names"),
    function<&set_pose>(0x45b7f0, "zge::set_model_pose"),
    function<&root_of>(0x45b8f0, "zge::root_of_model"),
    function<&make_model_for>(0x45b910, "zge::make_model_for"),
    function<&visit_parts>(0x45b930, "zge::visit_parts"),
    function<&read_skeleton>(0x4589f0, "zge::read_skeleton"),
    function<&read_model>(0x458d50, "zge::read_model"),
    function<&read_bones>(0x458eb0, "zge::read_bones"),
};
constexpr port::Binding kModelObjects[] = {
    registers<&list_model, At::None, At::Esi>(0x4580d0, "zge::list_model"),
    function<&copy_model_object>(0x458130, "zge::copy_model_object"),
    function<&model_object_removed>(0x458260, "zge::model_object_removed"),
    function<&model_updated>(0x4582b0, "zge::model_updated"),
    function<&model_moved>(0x4582d0, "zge::model_moved"),
    function<&model_turned>(0x458300, "zge::model_turned"),
    function<&model_scaled>(0x458340, "zge::model_scaled"),
    function<&model_hidden>(0x458350, "zge::model_hidden"),
    function<&model_text>(0x458400, "zge::model_text"),
    function<&model_name>(0x4583e0, "zge::model_name"),
    function<&model_posed>(0x4583f0, "zge::model_posed"),
    registers<&create_model_object, At::Eax, At::Eax>(0x458450, "zge::create_model_object"),
    registers<&model_object_named, At::Eax, At::Ecx>(0x4584e0, "zge::model_object_named"),
    function<&model_object_of>(0x458500, "zge::model_object_of"),
    function<&bone_count_of>(0x458850, "zge::bone_count_of"),
    function<&bone_names_of>(0x458860, "zge::bone_names_of"),
    function<&parts_of>(0x4588c0, "zge::parts_of"),
    function<&point_of_bone_of>(0x4588d0, "zge::point_of_bone_of"),
    function<&place_of_bone_of>(0x4589a0, "zge::place_of_bone_of"),
    function<&bone_matrix_of>(0x4589c0, "zge::bone_matrix_of"),
    function<&update_model_of>(0x4589d0, "zge::update_model_of"),
};
} // namespace
std::vector<std::span<const port::Binding>> model_bindings() { return {kModels, kModelObjects}; }
} // namespace xmn::zge
