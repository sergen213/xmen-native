#include "sidecar/bindings.h"
#include "sidecar/package.h"
#include "sidecar/script.h"
#include "sidecar/ui.h"

namespace xmn::sidecar {
// Not members, so that they can be bound by their address: the parts of properties.cpp that are used only there.
Property* delete_folder(Property*, uint32_t flags);
TextProperty* delete_text(TextProperty*, uint32_t flags);
NumberProperty* delete_number(NumberProperty*, uint32_t flags);

namespace {
using port::function;
using port::method;

// A member function as the bridge takes it: with the object in front.
template <auto M, class = decltype(M)> struct Free;
template <auto M, class C, class R, class... A> struct Free<M, R (C::*)(A...)> { static R call(C* c, A... a) { return (c->*M)(a...); } };
template <auto M, class C, class R, class... A> struct Free<M, R (C::*)(A...) const> { static R call(C* c, A... a) { return (c->*M)(a...); } };
template <auto M> constexpr auto of = &Free<M>::call;

// ---- the templates of the containers, one function for each copy of the original
struct InputAxis { float now, step; };                      // what the input manager keeps by number; its code is still the program's
using NameMap = Map<String, addr>;                          // the copies that do not touch the value
using Properties = Property::Children;
using Packages = decltype(PackageManager::packages);
using Schemes = decltype(PackageManager::schemes);
using Exports = decltype(Package::names);
using Allocators = decltype(PackageManager::allocators);
using DataMap = decltype(Element::data);
using AxisMap = Map<uint32_t, InputAxis>;
using Keys = Set<addr>;

template <class M> Ptr<typename M::Node>* find_node(M* m, Ptr<typename M::Node>* to, const typename M::Key* key) {
    if constexpr (std::is_same_v<typename M::Key, String>) *to = zge::ptr_to(search_name(m->root.get(), key->text.get()));
    else *to = zge::ptr_to(m->find(*key));
    return to;
}
Ptr<Keys::Node>* find_key(Keys* s, Ptr<Keys::Node>* to, const addr* key) { return *to = zge::ptr_to(s->find(*key)), to; }
template <class M> void hang_below(M*, typename M::Node* made, typename M::Node* at) { hang_node(made, at); }
template <class M> Ptr<typename M::Node>* insert(M* m, Ptr<typename M::Node>* made, const typename M::Key* key, const typename M::Value* value) {
    insert_pair(m, made, key, value);
    return made;
}
template <class M> typename M::Value* entry(M* m, const typename M::Key* key) { return entry_of(m, *key); }
void insert_set(Keys* s, const addr* key) { insert_key(s, key); }
template <class M> void destroy_below(M*, typename M::Node* n) { release_subtree(n); }
template <class M, addr Table> void destroy_tree(M* m) {
    m->table = Table;
    if (m->root) release_subtree(m->root.get());
    m->root = {};
}
template <class M> void erase_at(M* m, const Ptr<typename M::Node>* at) { erase_node(&m->root, at); }
template <class Node> void next_node(Ptr<Node>* at, uint32_t) { step(at); } // operator++(int)
Ptr<Keys::Node>* first_key(Keys* s, Ptr<Keys::Node>* to) { return *to = zge::ptr_to(leftmost(s->root.get())), to; }
uint32_t count_below(Properties*, const Properties::Node* n) { return subtree_size(n); }
uint32_t count_all(Properties* m) { return m->root ? subtree_size(m->root.get()) : 0; }
template <class V> void push_value(ValueList<V>* list, Ptr<typename ValueList<V>::Node>* made, const V* value) { list->push_back(made, value); }
template <class V> void destroy_list(ValueList<V>* list) { list->destroy(); }
using Children = Vector<Ptr<Element>>;
void reserve_children(Children* v, uint32_t places) { v->reserve(places); }
void erase_child(Children* v, const Ptr<Ptr<Element>>* at) { v->erase(at); }

void append_text(String* to, const String* other) { to->append(*other); }
Guid* read_guid(Guid* g, const char* text) { g->read(text); return g; }
int32_t listen(PropertyTree* t, PropertyListener* l, const char* path) { return t->listen(path, l); }
int32_t forget_unused(PackageManager* m, uint32_t) { return m->forget_unused(); }
PackageManager* manager_of(Package*) { return package_manager(); }

constexpr port::Binding kContainers[] = {
    method<of<&String::assign>>(0x72fbf0, "sidecar::String.assign"),
    method<of<&String::compare>>(0x7316f0, "sidecar::String.compare"),
    method<of<&String::destroy>>(0x738ea0, "sidecar::String.destroy"),
    method<&append_text>(0x739110, "sidecar::String.append"),
    method<&read_guid>(0x60e200, "sidecar::Guid::read"),

    // trees by name
    method<&find_node<NameMap>>(0x733470, "sidecar::find_by_name"),
    method<&hang_below<NameMap>>(0x731940, "sidecar::hang_by_name"),
    method<&construct_named<Ptr<Property>>>(0x739500, "sidecar::Properties.construct_node"),
    method<&construct_named<uint32_t>>(0x733500, "sidecar::Exports.construct_node"),
    method<&construct_named<Ptr<Package>>>(0x731a20, "sidecar::Packages.construct_node"),
    method<&insert<Properties>>(0x73a9c0, "sidecar::Properties.insert"),
    method<&insert<Exports>>(0x733570, "sidecar::Exports.insert"),
    method<&insert<Packages>>(0x731b60, "sidecar::Packages.insert"),
    method<&entry<Properties>>(0x73afb0, "sidecar::Properties.entry"),
    method<&entry<Exports>>(0x733690, "sidecar::Exports.entry"),
    method<&entry<Packages>>(0x731c80, "sidecar::Packages.entry"),
    method<&destroy_below<Properties>>(0x739200, "sidecar::Properties.destroy_nodes"),
    method<&destroy_below<Exports>>(0x7334b0, "sidecar::Exports.destroy_nodes"),
    method<&destroy_below<Packages>>(0x7319d0, "sidecar::Packages.destroy_nodes"),
    method<&erase_at<Properties>>(0x739250, "sidecar::Properties.erase"),
    method<&count_below>(0x738ed0, "sidecar::Properties.count_nodes"),
    method<&count_all>(0x739060, "sidecar::Properties.size"),
    method<&next_node<Properties::Node>>(0x731600, "sidecar::Properties.next"),

    // trees by number
    method<&find_node<Allocators>>(0x731860, "sidecar::Allocators.find"),
    method<&hang_below<Allocators>>(0x7317a0, "sidecar::Allocators.hang"),
    method<&insert<Allocators>>(0x7318b0, "sidecar::Allocators.insert"),
    method<&entry<Allocators>>(0x731ab0, "sidecar::Allocators.entry"),
    method<&destroy_below<Allocators>>(0x7316a0, "sidecar::Allocators.destroy_nodes"),
    method<&destroy_map>(0x731800, "sidecar::Allocators.destroy"),
    method<&hang_below<DataMap>>(0x738a90, "sidecar::DataMap.hang"),
    method<&insert<DataMap>>(0x738c60, "sidecar::DataMap.insert"),
    method<&entry<DataMap>>(0x732360, "sidecar::DataMap.entry"),
    method<&destroy_below<DataMap>>(0x7389b0, "sidecar::DataMap.destroy_nodes"),
    method<&hang_below<AxisMap>>(0x737410, "sidecar::AxisMap.hang"),
    method<&insert<AxisMap>>(0x7374f0, "sidecar::AxisMap.insert"),
    method<&entry<AxisMap>>(0x737820, "sidecar::AxisMap.entry"),
    method<&destroy_below<AxisMap>>(0x7373c0, "sidecar::AxisMap.destroy_nodes"),
    method<&destroy_tree<AxisMap, 0x7f6d58>>(0x737470, "sidecar::AxisMap.destroy"),

    // sets
    method<&insert_set>(0x7390a0, "sidecar::Set.insert"),
    method<&hang_below<Keys>>(0x730af0, "sidecar::Set.hang"),
    method<&find_key>(0x739450, "sidecar::Set.find"),
    method<&first_key>(0x739420, "sidecar::Set.first"),
    method<&next_node<Keys::Node>>(0x730a90, "sidecar::Set.next"),
    method<&erase_at<Keys>>(0x738d90, "sidecar::Set.erase"),
    method<&destroy_below<Keys>>(0x738f60, "sidecar::Set.destroy_nodes"),
    method<&destroy_below<Keys>>(0x738a00, "sidecar::Set.destroy_nodes_of_an_element"),
    method<&destroy_tree<Keys, Property::kListenersTable>>(0x7393c0, "sidecar::Set.destroy"),

    // lists and the list of children
    method<&push_value<addr>>(0x737300, "sidecar::List.push_back"),
    method<&destroy_list<addr>>(0x735a30, "sidecar::List.destroy"),
    method<&push_value<Singleton>>(0x7333f0, "sidecar::List.push_back_pair"),
    method<&destroy_list<PackageBlock>>(0x733800, "sidecar::List.destroy_pairs"),
    method<&reserve_children>(0x738930, "sidecar::Children.reserve"),
    method<&erase_child>(0x738b50, "sidecar::Children.erase"),
};

constexpr port::Binding kElements[] = {
    method<of<&Element::construct>>(0x737cc0, "sidecar::Element.construct"),
    method<of<&Element::destruct>>(0x737db0, "sidecar::Element.destruct"),
    method<of<&Element::post>>(0x737bf0, "sidecar::Element.post"),
    method<of<&Element::index_in_parent>>(0x737c10, "sidecar::Element.index_in_parent"),
    method<of<&Element::create_child>>(0x737c20, "sidecar::Element.create_child"),
    method<of<&Element::follow>>(0x737c40, "sidecar::Element.follow"),
    method<of<&Element::child>>(0x737c90, "sidecar::Element.child"),
    method<of<&Element::child_count>>(0x737cb0, "sidecar::Element.child_count"),
    method<of<&Element::draw>>(0x738040, "sidecar::Element.draw"),
    method<of<&Element::send>>(0x738160, "sidecar::Element.send"),
    method<of<&Element::child_by_id>>(0x738300, "sidecar::Element.child_by_id"),
    method<of<&Element::watch>>(0x738350, "sidecar::Element.watch"),
    method<of<&Element::unwatch>>(0x738390, "sidecar::Element.unwatch"),
    method<of<&Element::create>>(0x7383e0, "sidecar::Element.create"),
    method<of<&Element::destroy>>(0x7387f0, "sidecar::Element.destroy"),
    method<of<&Element::set_visible>>(0x738ce0, "sidecar::Element.set_visible"),
    method<of<&Element::created>>(0x738d00, "sidecar::Element.created"),
    method<of<&Element::parent_element>>(0x738d10, "sidecar::Element.parent_element"),
    method<of<&Element::id_number>>(0x738d20, "sidecar::Element.id_number"),
    method<of<&Element::data_of>>(0x738d30, "sidecar::Element.data_of"),
};

constexpr port::Binding kProperties[] = {
    method<of<&PropertyTree::construct>>(0x739570, "sidecar::PropertyTree.construct"),
    method<of<&PropertyTree::destruct>>(0x7395a0, "sidecar::PropertyTree.destruct"),
    method<of<&PropertyTree::find_below>>(0x739640, "sidecar::PropertyTree.find_below"),
    method<of<&PropertyTree::find>>(0x739770, "sidecar::PropertyTree.find"),
    method<of<&PropertyTree::kind_of>>(0x7397c0, "sidecar::PropertyTree.kind_of"),
    method<of<&PropertyTree::count_children>>(0x7397f0, "sidecar::PropertyTree.count_children"),
    method<of<&PropertyTree::name_of_child>>(0x739860, "sidecar::PropertyTree.name_of_child"),
    method<of<&PropertyTree::notify>>(0x739910, "sidecar::PropertyTree.notify"),
    method<of<&PropertyTree::set_text>>(0x739a10, "sidecar::PropertyTree.set_text"),
    method<of<&PropertyTree::set_number>>(0x739b40, "sidecar::PropertyTree.set_number"),
    method<of<&PropertyTree::text>>(0x739cf0, "sidecar::PropertyTree.text"),
    method<of<&PropertyTree::number>>(0x739d60, "sidecar::PropertyTree.number"),
    method<&listen>(0x739dc0, "sidecar::PropertyTree.listen"),
    method<of<&PropertyTree::attach>>(0x739ec0, "sidecar::PropertyTree.attach"),
    method<of<&PropertyTree::detach>>(0x739f20, "sidecar::PropertyTree.detach"),
    method<of<&PropertyTree::mount>>(0x739f90, "sidecar::PropertyTree.mount"),
    method<of<&PropertyTree::unmount>>(0x739fd0, "sidecar::PropertyTree.unmount"),
    method<of<&PropertyTree::remove>>(0x73a040, "sidecar::PropertyTree.remove"),
    method<of<&PropertyTree::add>>(0x73a230, "sidecar::PropertyTree.add"),
    method<of<&PropertyTree::load>>(0x73a570, "sidecar::PropertyTree.load"),
    method<of<&PropertyTree::load_from>>(0x73a930, "sidecar::PropertyTree.load_from"),
    method<of<&TextProperty::set_text>>(0x738fb0, "sidecar::TextProperty.set_text"),
    method<of<&Property::construct_folder>>(0x73aac0, "sidecar::Property.construct_folder"),
    method<of<&NumberProperty::construct>>(0x73adc0, "sidecar::NumberProperty.construct"),
    method<of<&DecimalProperty::construct>>(0x73ae00, "sidecar::DecimalProperty.construct"),
    method<of<&TextProperty::construct>>(0x73ae40, "sidecar::TextProperty.construct"),
    method<of<&Property::remove_element>>(0x73ab00, "sidecar::Property.remove_element"),
    method<of<&Property::destruct_folder>>(0x73ab30, "sidecar::Property.destruct_folder"),
    method<of<&NumberProperty::destruct>>(0x73aec0, "sidecar::NumberProperty.destruct"),
    method<of<&TextProperty::destruct>>(0x73af20, "sidecar::TextProperty.destruct"),
    method<&delete_folder>(0x73ae80, "sidecar::Property.delete_folder"),
    method<&delete_number>(0x73aea0, "sidecar::NumberProperty.delete_number"),
    method<&delete_text>(0x73af00, "sidecar::TextProperty.delete_text"),
};

constexpr port::Binding kPackages[] = {
    function<&make_package_manager>(0x7315a0, "sidecar::make_package_manager"),
    function<&destroy_package_manager>(0x731560, "sidecar::destroy_package_manager"),
    method<of<&PackageManager::destruct>>(0x7310e0, "sidecar::PackageManager.destruct"),
    method<of<&PackageManager::load>>(0x731220, "sidecar::PackageManager.load"),
    method<of<&PackageManager::find>>(0x730c60, "sidecar::PackageManager.find"),
    method<&forget_unused>(0x730d60, "sidecar::PackageManager.forget_unused"),
    method<of<&PackageManager::print>>(0x730e00, "sidecar::PackageManager.print"),
    method<of<&PackageManager::find_resource>>(0x730ce0, "sidecar::PackageManager.find_resource"),
    method<of<&PackageManager::finish>>(0x730ee0, "sidecar::PackageManager.finish"),
    method<of<&PackageManager::add_scheme>>(0x731460, "sidecar::PackageManager.add_scheme"),
    method<of<&PackageManager::set_host>>(0x730c50, "sidecar::PackageManager.set_host"),
    method<of<&PackageManager::allocator_of>>(0x731020, "sidecar::PackageManager.allocator_of"),
    method<of<&PackageManager::set_allocator>>(0x731060, "sidecar::PackageManager.set_allocator"),

    function<&make_package>(0x733250, "sidecar::make_package"),
    method<of<&Package::destruct>>(0x733080, "sidecar::Package.destruct"),
    method<of<&Package::unload>>(0x732bc0, "sidecar::Package.unload"),
    method<of<&Package::read_header>>(0x732480, "sidecar::Package.read_header"),
    method<of<&Package::load_block>>(0x732740, "sidecar::Package.load_block"),
    method<of<&Package::open>>(0x732a20, "sidecar::Package.open"),
    method<of<&Package::link>>(0x7332e0, "sidecar::Package.link"),
    method<of<&Package::load_exports_of>>(0x733100, "sidecar::Package.load_exports_of"),
    method<of<&Package::load_imports_of>>(0x732560, "sidecar::Package.load_imports_of"),
    method<of<&Package::load_imports>>(0x7326d0, "sidecar::Package.load_imports"),
    method<of<&Package::resource>>(0x7323f0, "sidecar::Package.resource"),
    method<of<&Package::find_name>>(0x732d20, "sidecar::Package.find_name"),
    method<of<&Package::forget_names>>(0x733010, "sidecar::Package.forget_names"),
    method<of<&Package::add_user>>(0x7337a0, "sidecar::Package.add_user"),
    method<of<&Package::remove_user>>(0x7337b0, "sidecar::Package.remove_user"),
    method<&manager_of>(0x732540, "sidecar::Package.manager"),

    method<of<&Resource::construct>>(0x7378a0, "sidecar::Resource.construct"),
    method<of<&Resource::destruct>>(0x7378d0, "sidecar::Resource.destruct"),
    method<of<&Resource::kind_number>>(0x7378f0, "sidecar::Resource.kind_number"),
    method<of<&Resource::set>>(0x737900, "sidecar::Resource.set"),
    method<of<&Resource::leave>>(0x737940, "sidecar::Resource.leave"),
    method<of<&Resource::add_user>>(0x737980, "sidecar::Resource.add_user"),
    method<of<&Resource::owner>>(0x7379b0, "sidecar::Resource.owner"),
    method<of<&Resource::data>>(0x7379c0, "sidecar::Resource.data"),
    method<of<&Resource::remove_user>>(0x7379d0, "sidecar::Resource.remove_user"),
    method<of<&Resource::part>>(0x737a60, "sidecar::Resource.part"),

    function<&register_singleton>(0x733850, "sidecar::register_singleton"),
    function<&destroy_singletons>(0x733890, "sidecar::destroy_singletons"),
};

} // namespace

std::vector<std::span<const port::Binding>> bindings() { return {kContainers, kElements, kProperties, kPackages, script_bindings()}; }
} // namespace xmn::sidecar
