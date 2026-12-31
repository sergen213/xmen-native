// Directors and their scripts.
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/director.h"
#include "zge/entity.h"
#include "zge/scene.h"

namespace xmn::zge {
struct ScriptScope;
struct ScriptSearch;
struct Condition;
int run_action(TreeNode*, Director*);
int undo_action(TreeNode*, Director*);
int find_script_object(TreeNode*, Director*);
int spawn_script_object(TreeNode*, Director*);
int place_script_object(TreeNode*, Director*);
int spawn_delayed(TreeNode*, Director*);
int call_script(TreeNode*, Director*);
int drop_from_director(TreeNode*, SceneObject*);
int object_ends(SceneObject*);
int time_less(const float*, const float*);
int event_less(const uint32_t*, const uint32_t*);
ScriptObject* create_object(ScriptObject*, uint32_t name);
ScriptObject* destroy_object(ScriptObject*, uint32_t with_memory);
ScriptObject* need_object(Script*, uint32_t name, uint32_t index, uint32_t kind);
int delete_object(TreeNode*);
int delete_action(TreeNode*);
void clear_script(Script*);
int leave_script_node(TreeNode*);
uint32_t delete_trigger(TreeNode*);
void clear_library(ScriptLibrary*);
ScriptLibrary* add_library(uint32_t name);
int search_library(ScriptLibrary*, ScriptSearch*);
void read_actions(XmlDocument*, Script*, ScriptObject*);
int link_object(TreeNode*, Script*);
int link_action(TreeNode*, Script*);
void read_objects(Script*, XmlDocument*);
void read_conditions(XmlDocument*, ScriptTrigger*, Condition* outer);
void read_library(XmlDocument*, uint32_t library, char* names, uint32_t stride);
void start_script_scope();
ScriptScope* destroy_script_scope(ScriptScope*, uint32_t with_memory);
void end_script_scope();
void set_scope_library(uint32_t);
int read_script_scope(ScriptScope*, XmlDocument*, const char* file, uint32_t);
namespace {
using port::At;
using port::function;
using port::method;
using port::registers;
using port::registers_std;

ModelPart* find_part_of(const SceneObject* o, uint32_t bone) { return find_part(static_cast<const ModelInstance*>(o->target.get()), bone); }
EffectObject* create_effect_part(EffectObject* e, Effect* effect) { create_effect_object(e, effect); return e; }
int update_director(Director* d, float seconds) { return d->update(seconds); }
void leave_and_wait(Script* s, uint32_t) { leave_script(s); }
constexpr port::Binding kScripts[] = {
    method<&destroy_script_scope>(0x409a60, "zge::ScriptScope.destroy"),
    registers<&add_action_class, At::None, At::Edi, At::Stack>(0x409b00, "zge::add_action_class"),
    function<&add_action_class>(0x409b90, "zge::add_own_action_class"),
    registers<&remove_action_class, At::None, At::Eax>(0x409bb0, "zge::remove_action_class"),
    function<&remove_action_class>(0x409c20, "zge::remove_own_action_class"),
    registers<&add_condition_class, At::None, At::Edi, At::Stack>(0x409c30, "zge::add_condition_class"),
    function<&link_action>(0x409cc0, "zge::link_action"),
    function<&link_object>(0x409db0, "zge::link_script_object"),
    registers<&add_library, At::Eax, At::Eax>(0x409e80, "zge::add_script_library"),
    function<&start_script_scope>(0x409f10, "zge::start_script_scope"),
    function<&end_script_scope>(0x409f80, "zge::end_script_scope"),
    function<&set_scope_library>(0x409fa0, "zge::set_scope_library"),
    method<&read_script_scope>(0x409fb0, "zge::ScriptScope.read"),
    function<&start_directors>(0x40a020, "zge::start_directors"),
    function<&reset_directors>(0x40a340, "zge::reset_directors"),
    function<&delete_director>(0x40a3b0, "zge::delete_director"),
    function<&update_directors>(0x40a470, "zge::update_directors"),
    function<&delete_directors>(0x40a560, "zge::delete_directors_too"),
    function<&read_actions>(0x40ab90, "zge::read_actions"),
    registers<&read_objects, At::None, At::Eax, At::Esi>(0x40ade0, "zge::read_script_objects"),
    function<&read_conditions>(0x40b770, "zge::read_conditions"),
    function<&read_library>(0x40b800, "zge::read_script_library"),
    function<&load_scripts>(0x40bb50, "zge::load_scripts"),
    function<&forget_scripts>(0x40bc00, "zge::forget_scripts"),
    function<&delete_directors>(0x40bc60, "zge::delete_directors"),
    function<&search_library>(0x40bcb0, "zge::search_script_library"),
    function<&find_script>(0x40bcf0, "zge::find_script"),
    function<&time_less>(0x4312a0, "zge::time_less"),
    function<&event_less>(0x4312f0, "zge::event_less"),
    registers<+[](Watch* w, uint32_t object, const ScriptObject* d) { start_watch(w, object, *d); }, At::None, At::Eax, At::Ecx, At::Edx>(0x43b030, "zge::Watch.start"),
    registers<&clear_script, At::None, At::Edi>(0x431330, "zge::Script.clear"),
    registers_std<&need_object, At::Eax>(0x431420, "zge::Script.need_object"),
    method<&leave_and_wait>(0x4314c0, "zge::Script.leave"),
    function<&delete_object>(0x4314f0, "zge::delete_script_object"),
    function<&delete_action>(0x431510, "zge::delete_action"),
    function<&find_part_of>(0x458890, "zge::find_part_of"),
    registers<&clear_library, At::None, At::Eax>(0x478ff0, "zge::ScriptLibrary.clear"),
    function<&leave_script_node>(0x479070, "zge::leave_script_node"),
    function<&take_part_container>(0x44de20, "zge::take_part_container"),
    function<&take_scene_sound_room>(0x44ddc0, "zge::take_scene_sound_room"),
    function<&delete_trigger>(0x4790a0, "zge::delete_trigger"),
    registers<&create_object, At::Eax, At::Eax, At::Ecx>(0x4b5680, "zge::ScriptObject.create"),
    method<&destroy_object>(0x4b5740, "zge::ScriptObject.destroy"),
};
constexpr port::Binding kDirectors[] = {
    method<&create_effect_part>(0x43b2a0, "zge::EffectObject.create"),
    method<&destroy_effect_object>(0x43b2f0, "zge::EffectObject.destroy"),
    function<&object_ends>(0x43b370, "zge::script_object_ends"),
    function<&drop_from_director>(0x43b3c0, "zge::drop_from_director"),
    function<&undo_action>(0x43b3e0, "zge::undo_action"),
    method<&Director::destroy_and_give_back>(0x43b410, "zge::Director.delete"),
    method<&Director::let_go>(0x43d520, "zge::Director.let_go"),
    method<&Director::find_named>(0x43d840, "zge::Director.find_named"),
    method<&Director::copy_of>(0x43d890, "zge::Director.copy_of"),
    method<&Director::child_of>(0x43d9d0, "zge::Director.child_of"),
    method<plain<&Director::create>>(0x43b440, "zge::Director.create"),
    method<plain<&Director::destroy>>(0x43b560, "zge::Director.destroy"),
    registers<plain<&Director::initialize>, At::None, At::Esi>(0x43b670, "zge::Director.initialize"),
    function<&run_action>(0x43b7a0, "zge::run_action"),
    function<&find_script_object>(0x43b7e0, "zge::find_script_object"),
    registers<plain<&Director::drop_objects>, At::None, At::Edi>(0x43b900, "zge::Director.drop_objects"),
    method<plain<&Director::drop_object>>(0x43bab0, "zge::Director.drop_object"),
    registers<plain<&Director::spawn>, At::None, At::Edi, At::Eax>(0x43bbb0, "zge::Director.spawn"),
    registers<plain<&Director::spawn_effect>, At::None, At::Ebx, At::Eax>(0x43bce0, "zge::Director.spawn_effect"),
    function<&spawn_script_object>(0x43be30, "zge::spawn_script_object"),
    method<plain<&Director::place_object>>(0x43bea0, "zge::Director.place_object"),
    registers_std<plain<&Director::place_effect>, At::None, At::Stack, At::Eax>(0x43c7a0, "zge::Director.place_effect"),
    function<&place_script_object>(0x43d3b0, "zge::place_script_object"),
    function<&spawn_delayed>(0x43d3f0, "zge::spawn_delayed"),
    function<&call_script>(0x43d490, "zge::call_script"),
    method<plain<&Director::replace>>(0x43d560, "zge::Director.replace"),
    registers_std<plain<&Director::run_until>, At::None, At::Edi>(0x43d660, "zge::Director.run_until"),
    method<&update_director>(0x43d740, "zge::Director.update"),
    method<plain<&Director::find_effect>>(0x43b010, "zge::Director.find_effect_of_table"),
    function<plain<&Director::find_effect>>(0x43d7e0, "zge::Director.find_effect"),
    registers<plain<&Director::restart>, At::None, At::Eax>(0x43da00, "zge::Director.restart"),
    method<plain<&Director::start>>(0x43dac0, "zge::Director.start"),
    function<&drop_directors_of>(0x43dbf0, "zge::drop_directors_of"),
    method<plain<&Director::end>>(0x43dd30, "zge::Director.end"),
    method<plain<&Director::rewind>>(0x43dd60, "zge::Director.rewind"),
    method<plain<&Director::find>>(0x43de10, "zge::Director.find"),
    method<plain<&Director::finish>>(0x43de70, "zge::Director.finish"),
};
} // namespace
std::vector<std::span<const port::Binding>> director_bindings() { return {kScripts, kDirectors}; }
} // namespace xmn::zge
