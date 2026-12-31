// Addresses of the scripts of the pictures in the program.
#include "lua/errors.h"
#include "sidecar/script.h"
#include "sidecar/services.h"

namespace xmn::sidecar {
namespace {
using port::function;
using port::method;

// The pushers of the objects keep the object of their caller, which gets it back.
uint32_t element_object(uint32_t holder, lua::State* l, Element* e) { push_element(l, e); return holder; }
uint32_t registry_object(uint32_t holder, lua::State* l, PropertyTree* tree) { push_registry(l, tree); return holder; }
uint32_t runtime_object(uint32_t holder, lua::State* l, void* runtime) { push_runtime(l, runtime); return holder; }
uint32_t properties_object(uint32_t holder, lua::State* l, const uint32_t* script) { push_properties(l, script); return holder; }

void resize_narrow(ScriptText* t, uint32_t length) { t->reserve(length); }
void resize_wide(ScriptWideText* t, uint32_t length) { t->reserve(length); }
uint32_t wide_length(const ScriptWideText* t) { return t->length(); }
void release_narrow(ScriptText* t) { t->release(); }
void assign_narrow(ScriptText* t, const char* from) { t->assign(from); }
void assign_wide(ScriptWideText* t, const char16_t* from) { t->assign(from); }
ScriptText* construct_text(ScriptText* t, const char* from) { return t->construct(from); }
ScriptText* copy_text_object(ScriptText* t, const ScriptText* from) { return t->construct_copy(from); }
ScriptWideText* construct_wide_text(ScriptWideText* t, const char16_t* from) { return t->construct(from); }
ScriptWideText* widen_text(ScriptWideText* t, const ScriptText* from) { return t->construct_wide(from); }
ScriptText* narrow_text(const ScriptWideText* t, ScriptText* made) { return t->narrow(made); }
using TextNode = TextList<ScriptText>::Node;
using WideNode = TextList<ScriptWideText>::Node;
TextNode* construct_node(TextNode* n, const ScriptText* from) { return n->construct(from); }
WideNode* construct_wide_node(WideNode* n, const ScriptWideText* from) { return n->construct(from); }
void push_node(TextList<ScriptText>* list, Ptr<TextNode>* made, const ScriptText* from) { list->push_back(made, from); }
void push_wide_node(TextList<ScriptWideText>* list, Ptr<WideNode>* made, const ScriptWideText* from) { list->push_back(made, from); }
// One function of the program serves both kinds: a node's text is its second word either way.
void remove_node(TextList<ScriptText>* list, const Ptr<TextNode>* which) { list->remove(which); }
void clear_list(TextList<ScriptText>* list) { list->clear(); }
ScriptText* new_text(ScriptManager* m) { return m->new_text(); }
ScriptWideText* new_wide_text(ScriptManager* m) { return m->new_wide_text(); }
ScriptManager* construct_manager(ScriptManager* m) { return m->construct(); }
void destruct_manager(ScriptManager* m) { m->destruct(); }
ScriptBehavior* construct_behavior(ScriptBehavior* b, const uint32_t* data, uint32_t unused) { return b->construct(data, unused); }
void destruct_behavior(ScriptBehavior* b) { b->destruct(); }
void release_behavior(ScriptBehavior* b) { b->release(); }
bool hear(ScriptBehavior* b, Element* e, ElementEvent* event) { return b->hear(e, event); }
ScriptBehavior* create_behavior(ScriptFactory* f, const uint32_t* data, uint32_t unused) { return f->create(data, unused); }
void add_user(ScriptFactory* f) { f->add_user(); }
void remove_user(ScriptFactory* f) { f->remove_user(); }

constexpr port::Binding kObjects[] = {
    // texts and their lists
    method<&resize_wide>(0x71a1e0, "sidecar::ScriptWideText.reserve"),
    method<&release_narrow>(0x71a1a0, "sidecar::ScriptText.release"),
    method<&wide_length>(0x71a1c0, "sidecar::ScriptWideText.length"),
    method<&assign_narrow>(0x71a280, "sidecar::ScriptText.assign"),
    method<&assign_wide>(0x71a2f0, "sidecar::ScriptWideText.assign"),
    method<&widen_text>(0x71bd80, "sidecar::ScriptWideText.construct_wide"),
    method<&construct_text>(0x71be40, "sidecar::ScriptText.construct"),
    method<&copy_text_object>(0x71be60, "sidecar::ScriptText.construct_copy"),
    method<&resize_narrow>(0x71be90, "sidecar::ScriptText.reserve"),
    method<&construct_node>(0x71bf20, "sidecar::TextList.Node.construct"),
    method<&push_node>(0x71c930, "sidecar::TextList.push_back"),
    method<&construct_wide_text>(0x71c9c0, "sidecar::ScriptWideText.construct"),
    method<&narrow_text>(0x71c9e0, "sidecar::ScriptWideText.narrow"),
    method<&clear_list>(0x71caf0, "sidecar::TextList.clear"),
    method<&new_text>(0x71d100, "sidecar::ScriptManager.new_text"),
    method<&remove_node>(0x71d1c0, "sidecar::TextList.remove"),
    method<&construct_wide_node>(0x71d220, "sidecar::WideTextList.Node.construct"),
    method<&push_wide_node>(0x71d5f0, "sidecar::WideTextList.push_back"),
    method<&new_wide_text>(0x71da20, "sidecar::ScriptManager.new_wide_text"),
    // the state and the behavior
    method<&destruct_manager>(0x71d580, "sidecar::ScriptManager.destruct"),
    function<&destroy_script_manager>(0x71dad0, "sidecar::destroy_script_manager"),
    method<&construct_manager>(0x71de50, "sidecar::ScriptManager.construct"),
    function<&create_script_manager>(0x71df00, "sidecar::create_script_manager"),
    function<&profiler>(0x71e3c0, "sidecar::profiler"),
    method<&create_behavior>(0x71df80, "sidecar::ScriptFactory.create"),
    method<&construct_behavior>(0x71e000, "sidecar::ScriptBehavior.construct"),
    method<&hear>(0x71e080, "sidecar::ScriptBehavior.hear"),
    method<&release_behavior>(0x71e8d0, "sidecar::ScriptBehavior.release"),
    method<&destruct_behavior>(0x71e910, "sidecar::ScriptBehavior.destruct"),
    method<&add_user>(0x71bc60, "sidecar::ScriptFactory.add_user"),
    method<&remove_user>(0x71bc70, "sidecar::ScriptFactory.remove_user"),
    function<&start_scripts>(0x71bca0, "sidecar::start_scripts"),
    function<&script_resize>(0x71a150, "sidecar::script_resize"),
    function<&script_free>(0x71a180, "sidecar::script_free"),
    // what scripts see
    method<&element_object>(0x71d680, "sidecar::push_element"),
    method<&registry_object>(0x71d280, "sidecar::push_registry"),
    method<&runtime_object>(0x71dc40, "sidecar::push_runtime"),
    method<&properties_object>(0x71e410, "sidecar::push_properties"),
    function<&private_of>(0x71e590, "sidecar::private_of"),
    // functions of scripts
    function<&equals>(0x71a800, "sidecar::equals"),
    function<&get_id>(0x71a8c0, "sidecar::get_id"),
    function<&set_element>(0x71ba50, "sidecar::set_element"),
    function<&as_wide_string>(0x71cf60, "sidecar::as_wide_string"),
    function<&as_element>(0x71d930, "sidecar::as_element"),
    function<&add_key>(0x71c200, "sidecar::add_key"),
    function<&delete_key>(0x71a360, "sidecar::delete_key"),
    function<&get_num_sub_keys>(0x71a420, "sidecar::get_num_sub_keys"),
    function<&get_sub_key_name>(0x71a520, "sidecar::get_sub_key_name"),
    function<&as_property_float>(0x71e5d0, "sidecar::as_property_float"),
    function<&set_property_integer>(0x71e6f0, "sidecar::set_property_integer"),
    function<&set_property_float>(0x71e780, "sidecar::set_property_float"),
    function<&set_property_string>(0x71e810, "sidecar::set_property_string"),
    function<&create_message>(0x71a030, "sidecar::create_message"),
    function<&set_watch>(0x71a620, "sidecar::set_watch"),
    function<&clear_watch>(0x71a710, "sidecar::clear_watch"),
    function<&get_index>(0x71a960, "sidecar::get_index"),
    function<&send>(0x71aa00, "sidecar::send"),
    function<&post>(0x71aad0, "sidecar::post"),
    function<&get_root_element>(0x71ab90, "sidecar::get_root_element"),
    function<&get_parent>(0x71ac20, "sidecar::get_parent"),
    function<&get_num_children>(0x71acb0, "sidecar::get_num_children"),
    function<&get_child_by_id>(0x71ad50, "sidecar::get_child_by_id"),
    function<&get_child_by_position>(0x71ae30, "sidecar::get_child_by_position"),
    function<&set_timer>(0x71af10, "sidecar::set_timer"),
    function<&remove_timer>(0x71b020, "sidecar::remove_timer"),
    function<&add_child>(0x71b100, "sidecar::add_child"),
    function<&release_element>(0x71b1e0, "sidecar::release_element"),
    function<&set_visible>(0x71b250, "sidecar::set_visible"),
    function<&set_property>(0x71b300, "sidecar::set_property"),
    function<&get_property>(0x71b440, "sidecar::get_property"),
    function<&debug_print>(0x71b560, "sidecar::debug_print"),
    function<&as_integer>(0x71b5e0, "sidecar::as_integer"),
    function<&as_float>(0x71b6b0, "sidecar::as_float"),
    function<&as_string>(0x71b780, "sidecar::as_string"),
    function<&set_integer>(0x71b860, "sidecar::set_integer"),
    function<&set_float>(0x71b960, "sidecar::set_float"),
    function<&set_string>(0x71bb40, "sidecar::set_string"),
    function<&set_value>(0x71bf80, "sidecar::set_value"),
    function<&set_wide_string>(0x71c720, "sidecar::set_wide_string"),
    function<&get_value>(0x71cb40, "sidecar::get_value"),
    function<&get_string>(0x71cd70, "sidecar::get_string"),
    function<&get_registry>(0x71d3c0, "sidecar::get_registry"),
    function<&set_string_buffer>(0x71d450, "sidecar::set_string_buffer"),
    function<&set_wide_string_buffer>(0x71db10, "sidecar::set_wide_string_buffer"),
    function<&as_property_integer>(0x71e510, "sidecar::as_property_integer"),
    function<&as_property_string>(0x71e660, "sidecar::as_property_string"),
};
} // namespace

// Scripts' errors pass through them: errors.h.
std::span<const port::Binding> script_bindings() { return lua::kGuarded<kObjects>; }
} // namespace xmn::sidecar
