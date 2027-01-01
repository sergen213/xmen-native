#include "sidecar/timers.h"
#include "sidecar/properties.h"
#include "sidecar/original_script.h"
#include "sidecar/element.h"
#include "sidecar/behaviors.h"
#include "sidecar/bindings.h"
#include "sidecar/package.h"
#include "sidecar/runtime.h"
#include "sidecar/script.h"
#include "sidecar/services.h"
#include "sidecar/ui.h"
#include "zge/memory.h"

namespace xmn::sidecar {
// Not members, so that they can be bound by their address: the parts of properties.cpp that are used only there.
Property* delete_folder(Property*, uint32_t flags);
TextProperty* delete_text(TextProperty*, uint32_t flags);
DecimalProperty* delete_decimal(DecimalProperty*, uint32_t flags);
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
using NameMap = Map<String, addr>;                          // the copies that do not touch the value
using Properties = Property::Children;
using Packages = decltype(PackageManager::packages);
using Schemes = decltype(PackageManager::schemes);
using Exports = decltype(Package::names);
using Allocators = decltype(PackageManager::allocators);
using DataMap = decltype(Element::data);
using AxisMap = Map<uint32_t, InputAxis>;
using PlayerMap = Map<uint32_t, Ptr<InputPlayer>>;
using Factories = Map<Guid, addr>;
using Loaders = Map<uint16_t, Set<addr>>;
using TimerMap = TimerSet::Timers;
using ElementTimers = decltype(TimerSet::elements);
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
int32_t unlisten(PropertyTree* t, PropertyListener* l, const char* path) { return t->unlisten(path, l); }
int32_t forget_unused(PackageManager* m, uint32_t) { return m->forget_unused(); }
PackageManager* manager_of(Package*) { return package_manager(); }

// What `delete` calls through a class table: the destructor, and with flag 1 the memory.
template <class T, void (*Destroy)(T*)> T* delete_object(T* self, uint32_t flags) {
    Destroy(self);
    if (flags & 1) zge::operator_delete(self);
    return self;
}
void destroy_loader_map(Loaders* m) {
    m->table = Runtime::kLoadersTable;
    if (m->root) destroy_loaders(m, m->root.get());
    m->root = {};
}
// The profiler's maps of named values, which stay empty: the name is the first part of a value.
template <uint32_t Rest> struct Named { String name; uint8_t rest[Rest]; };
using Counters = Map<uint32_t, Named<0x18>>;
using ProfilerTimers = Map<uint32_t, Named<0x14>>;
static_assert(offsetof(Counters::Node, less) == 0x28 && offsetof(ProfilerTimers::Node, less) == 0x24);
template <class M> void destroy_named_below(M* m, typename M::Node* n) {
    if (n->less) destroy_named_below(m, n->less.get());
    if (n->more) destroy_named_below(m, n->more.get());
    n->value.name.destroy();
    release(n, kOldObject);
}
template <class M, addr Table> void destroy_named(M* m) {
    m->table = Table;
    if (m->root) destroy_named_below(m, m->root.get());
    m->root = {};
}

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

// The destructors of the trees in the runtime, the services and the elements, as the class tables name them.
constexpr port::Binding kDestructors[] = {
    method<&destroy_below<Keys>>(0x72fb20, "sidecar::Runtime.destroy_picture_nodes"),
    method<&destroy_tree<Factories, Runtime::kFactoriesTable>>(0x72fdc0, "sidecar::Factories.destroy"),
    method<&destroy_tree<Keys, Runtime::kPicturesTable>>(0x72fec0, "sidecar::Runtime.destroy_pictures"),
    method<&delete_object<Factories, &destroy_tree<Factories, Runtime::kFactoriesTable>>>(0x72ffa0, "sidecar::Factories.delete"),
    method<&delete_object<Keys, &destroy_tree<Keys, Runtime::kPicturesTable>>>(0x72ffc0, "sidecar::Runtime.delete_pictures"),
    method<&delete_object<Keys, &destroy_tree<Keys, Ticker::kListenersTable>>>(0x72ff80, "sidecar::Ticker.delete_listeners"),
    method<&delete_object<Keys, &destroy_tree<Keys, Runtime::kLoaderSetTable>>>(0x72ffe0, "sidecar::Loaders.delete_set"),
    method<&destroy_loader_map>(0x730620, "sidecar::Loaders.destroy"),
    method<&delete_object<Loaders, &destroy_loader_map>>(0x730710, "sidecar::Loaders.delete"),
    method<&delete_object<Keys, &destroy_tree<Keys, Log::kListenersTable>>>(0x730c00, "sidecar::Log.delete_listeners"),
    method<&destroy_below<Packages>>(0x731750, "sidecar::Packages.destroy_nodes_of_the_manager"),
    method<&delete_object<Allocators, &destroy_map>>(0x731890, "sidecar::Allocators.delete"),
    method<&delete_object<Packages, &destroy_tree<Packages, PackageManager::kPackagesTable>>>(0x731b20, "sidecar::Packages.delete"),
    method<&delete_object<Schemes, &destroy_tree<Schemes, PackageManager::kSchemesTable>>>(0x731d50, "sidecar::Schemes.delete"),
    method<&erase_at<PlayerMap>>(0x732180, "sidecar::InputManager.erase_player"),
    method<&destroy_tree<PlayerMap, InputManager::kPlayersTable>>(0x7322e0, "sidecar::InputManager.destroy_players"),
    method<&delete_object<PlayerMap, &destroy_tree<PlayerMap, InputManager::kPlayersTable>>>(0x732340, "sidecar::InputManager.delete_players"),
    method<&delete_object<Exports, &destroy_tree<Exports, Package::kNamesTable>>>(0x733760, "sidecar::Exports.delete"),
    method<&destroy_named_below<Counters>>(0x734630, "sidecar::Profiler.destroy_counter_nodes"),
    method<&destroy_named_below<ProfilerTimers>>(0x7346f0, "sidecar::Profiler.destroy_timer_nodes"),
    method<&delete_object<Counters, &destroy_named<Counters, Profiler::kCountersTable>>>(0x734a60, "sidecar::Profiler.delete_counters"),
    method<&delete_object<ProfilerTimers, &destroy_named<ProfilerTimers, Profiler::kTimersTable>>>(0x734aa0, "sidecar::Profiler.delete_timers"),
    method<&delete_object<AxisMap, &destroy_tree<AxisMap, InputPlayer::kAxesTable>>>(0x7374d0, "sidecar::AxisMap.delete"),
    method<&destroy_tree<DataMap, Element::kDataTable>>(0x738af0, "sidecar::DataMap.destroy"),
    method<&destroy_tree<Keys, Element::kWatchedTable>>(0x738bc0, "sidecar::Element.destroy_watched"),
    method<&delete_object<DataMap, &destroy_tree<DataMap, Element::kDataTable>>>(0x738c20, "sidecar::DataMap.delete"),
    method<&delete_object<Keys, &destroy_tree<Keys, Element::kWatchedTable>>>(0x738c40, "sidecar::Element.delete_watched"),
    method<&destroy_below<Keys>>(0x738f10, "sidecar::Property.destroy_element_nodes"),
    method<&destroy_tree<Keys, Property::kElementsTable>>(0x739360, "sidecar::Property.destroy_elements"),
    method<&delete_object<Keys, &destroy_tree<Keys, Property::kElementsTable>>>(0x7394c0, "sidecar::Property.delete_elements"),
    method<&delete_object<Keys, &destroy_tree<Keys, Property::kListenersTable>>>(0x7394e0, "sidecar::Property.delete_listeners"),
    method<&delete_object<Properties, &destroy_tree<Properties, Property::kChildrenTable>>>(0x73a980, "sidecar::Properties.delete"),
    method<&delete_decimal>(0x73aed0, "sidecar::DecimalProperty.delete_decimal"),
    method<of<&DecimalProperty::destruct>>(0x73aef0, "sidecar::DecimalProperty.destruct"),
    method<&delete_object<TimerMap, &destroy_tree<TimerMap, TimerSet::kTimersTable>>>(0x73b2b0, "sidecar::TimerSet.delete_timers"),
};

bool is_visible(const Element* e) { return e->visible(); }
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
    method<&is_visible>(0x738cf0, "sidecar::Element.is_visible"),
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
    method<of<&PropertyTree::set_decimal>>(0x739c10, "sidecar::PropertyTree.set_decimal"),
    method<of<&PropertyTree::decimal>>(0x739d90, "sidecar::PropertyTree.decimal"),
    method<&unlisten>(0x739e40, "sidecar::PropertyTree.unlisten"),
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

    method<of<&Package::id>>(0x7323e0, "sidecar::Package.id"),
    method<of<&Package::release_borrowed>>(0x732420, "sidecar::Package.release_borrowed"),
    method<of<&Package::print>>(0x732da0, "sidecar::Package.print"),
    method<of<&PackageManager::release_borrowed>>(0x730e70, "sidecar::PackageManager.release_borrowed"),
    method<of<&Resource::part_count>>(0x7379a0, "sidecar::Resource.part_count"),

    function<&register_singleton>(0x733850, "sidecar::register_singleton"),
    function<&destroy_singletons>(0x733890, "sidecar::destroy_singletons"),
};

// ---- the runtime, the services and what runs a picture
bool guid_less(const Guid* a, const Guid* b) { return *a < *b; }
uint32_t count_keys(Keys*, const Keys::Node* n) { return subtree_size(n); }
template <class T, Ptr<T>& (*Instance)()> T* instance() { return Instance().get(); }
template <class T, Ptr<T>& (*Instance)()> void set_instance(T* to) { Instance() = zge::ptr_to(to); }
MemoryManager* allocator_of_service(const MemoryService* s) { return s->allocator.get(); }
void destruct_file_loader(FileLoader* f) { f->table = FileLoader::kDeadTable; }
MemoryManager* allocator_of_table(const MemoryService* s, addr, addr) { return s->allocator.get(); }
// The faces of an input player that a picture reads: `this` of the table is the address of its place in the object.
InputPlayer* of_axes(addr face) { return guest::ptr<InputPlayer>(face - 4); }
int32_t axis_now(addr face, uint32_t axis, float* to) { return *to = entry_of(&of_axes(face)->axes, axis)->now, 1; }
int32_t axis_step(addr face, uint32_t axis, float* to) { return *to = entry_of(&of_axes(face)->axes, axis)->step, 1; }
addr axes_face(InputManager* m, uint32_t number) {
    InputPlayer* const p = m->player(number);
    return p ? guest::to_guest(p) + 4 : 0;
}
TimerMap* timers_entry(ElementTimers* m, const addr* element) {
    if (auto* const n = m->find(*element)) return &n->value;
    const TimerMap none{TimerSet::kTimersTable, {}};
    Ptr<ElementTimers::Node> made{};
    insert_pair(m, &made, element, &none);
    return &m->find(*element)->value;
}
void destroy_node_timers(ElementTimers::Node* n) { destroy_timers(&n->value); }
void destroy_elements_of(ElementTimers*, ElementTimers::Node* n) { destroy_elements(n); }
Timer* timer_entry(TimerMap* m, const uint32_t* number) { return timer_of(m, *number); }
// The faces of the timer set: `this` of a table is the address of its place in the object.
TimerSet* of_ticking(addr face) { return guest::ptr<TimerSet>(face - 4); }
TimerSet* of_watched(addr face) { return guest::ptr<TimerSet>(face - 8); }
void tick_timers(addr face, addr, float seconds, float) { of_ticking(face)->tick(seconds); }
void forget_timers(addr face, addr element) { of_watched(face)->forget(element); }
void tick_interface(addr face, addr ticker, float seconds, float share) { guest::ptr<UserInterface>(face - 4)->tick(ticker, seconds, share); }
void tell_input_changes(addr face, addr, float, float) { guest::ptr<InputPlayer>(face - 8)->tell_changes(); }
void print_message(Log* log, const char* format) { log->write(Log::Print, format, port::push_stack(0) + 8); }
void warn_message(Log* log, const char* format) { log->write(Log::Warning, format, port::push_stack(0) + 8); }
void report_error(Log* log, const char* format) { log->write(Log::Error, format, port::push_stack(0) + 8); }
// The profiler is never switched on: every function answers at once.
int32_t profile_named(Profiler*, const char*, uint32_t*) { return 1; }
int32_t profile_handle(Profiler*, uint32_t*) { return 1; }
int32_t profile_stop(Profiler*, uint32_t) { return 1; }
int32_t profile_count(Profiler*, const char*, int32_t) { return 1; }
int32_t profile_read(Profiler*, const char*, uint32_t* count) { return *count = 0, 1; }
int32_t profile_tick(Profiler*, addr, float, float) { return 0; }
void profile_nothing(Profiler*) {}
void profile_switch(Profiler* p, uint8_t on) { p->is_on = on; }

constexpr port::Binding kRuntime[] = {
    // services
    function<&instance<MemoryService, memory_service_instance>>(0x72ed80, "sidecar::memory_manager"),
    function<&instance<Runtime, runtime_instance>>(0x72efc0, "sidecar::runtime"),
    function<&instance<Log, log_instance>>(0x730760, "sidecar::log_instance"),
    function<&set_instance<Log, log_instance>>(0x730770, "sidecar::set_log_instance"),
    function<&instance<PackageManager, package_manager_instance>>(0x730c30, "sidecar::package_manager_instance"),
    function<&set_instance<PackageManager, package_manager_instance>>(0x730c40, "sidecar::set_package_manager_instance"),
    function<&instance<InputManager, input_manager_instance>>(0x731da0, "sidecar::input_manager_instance"),
    function<&set_instance<InputManager, input_manager_instance>>(0x731db0, "sidecar::set_input_manager_instance"),
    function<&instance<Profiler, profiler_instance>>(0x733910, "sidecar::profiler_instance"),
    function<&set_instance<Profiler, profiler_instance>>(0x733920, "sidecar::set_profiler_instance"),
    method<of<&MemoryService::construct>>(0x72edc0, "sidecar::MemoryService.construct"),
    method<of<&MemoryService::destruct>>(0x72ede0, "sidecar::MemoryService.destruct"),
    method<&allocator_of_service>(0x72ee10, "sidecar::MemoryService.allocator"),
    method<&allocator_of_table>(0x72ee00, "sidecar::MemoryService.allocator_named"),
    function<&set_instance<MemoryService, memory_service_instance>>(0x72ed90, "sidecar::set_memory_manager"),

    // the runtime and its ticker
    function<&create_runtime>(0x72f7b0, "sidecar::create_runtime"),
    function<&destroy_runtime>(0x72f9c0, "sidecar::destroy_runtime"),
    method<of<&Runtime::construct>>(0x72f490, "sidecar::Runtime.construct"),
    method<of<&Runtime::destruct>>(0x72f590, "sidecar::Runtime.destruct"),
    method<of<&Runtime::create_ui>>(0x72f000, "sidecar::Runtime.create_ui"),
    method<of<&Runtime::remove_ui>>(0x72f120, "sidecar::Runtime.remove_ui"),
    method<of<&Runtime::tell_pictures>>(0x72f170, "sidecar::Runtime.tell_pictures"),
    method<of<&Runtime::factory_of>>(0x72f200, "sidecar::Runtime.factory_of"),
    method<of<&Runtime::remove_loader>>(0x72f230, "sidecar::Runtime.remove_loader"),
    method<of<&Runtime::add_resource>>(0x72f310, "sidecar::Runtime.add_resource"),
    method<of<&Runtime::remove_resource>>(0x72f3b0, "sidecar::Runtime.remove_resource"),
    method<of<&Runtime::add_factory>>(0x72f440, "sidecar::Runtime.add_factory"),
    method<of<&Runtime::add_loader>>(0x72f990, "sidecar::Runtime.add_loader"),
    method<of<&Runtime::ui_at>>(0x72f2b0, "sidecar::Runtime.ui_at"),
    method<of<&Ticker::set_name>>(0x7300d0, "sidecar::Ticker.set_name"),
    method<of<&Ticker::destruct>>(0x7301b0, "sidecar::Ticker.destruct"),
    method<of<&Ticker::add_listener>>(0x7302b0, "sidecar::Ticker.add_listener"),
    method<of<&Ticker::remove_listener>>(0x7302f0, "sidecar::Ticker.remove_listener"),
    method<of<&Ticker::tick>>(0x730340, "sidecar::Ticker.tick"),
    method<&count_keys>(0x730460, "sidecar::Set.count_nodes"),
    method<of<&DefaultAllocator::construct>>(0x72fa60, "sidecar::DefaultAllocator.construct"),
    method<of<&DefaultAllocator::destruct>>(0x72fa70, "sidecar::DefaultAllocator.destruct"),
    method<of<&FileLoader::release_self>>(0x730160, "sidecar::FileLoader.release"),
    method<&destruct_file_loader>(0x7301a0, "sidecar::FileLoader.destruct"),

    // its trees
    method<&guid_less>(0x72fbc0, "sidecar::Guid.less"),
    method<&find_node<Factories>>(0x72fe20, "sidecar::Factories.find"),
    method<&hang_below<Factories>>(0x72fce0, "sidecar::Factories.hang"),
    method<&insert<Factories>>(0x730000, "sidecar::Factories.insert"),
    method<&entry<Factories>>(0x730220, "sidecar::Factories.entry"),
    method<&destroy_below<Factories>>(0x72fad0, "sidecar::Factories.destroy_nodes"),
    method<&find_node<Loaders>>(0x72fe90, "sidecar::Loaders.find"),
    method<&insert<Loaders>>(0x730560, "sidecar::Loaders.insert"),
    method<&loaders_of>(0x730640, "sidecar::Loaders.entry"),
    method<&destroy_loaders>(0x730510, "sidecar::Loaders.destroy_nodes"),
    method<&destroy_tree<Keys, Ticker::kListenersTable>>(0x72fd60, "sidecar::Ticker.destroy_listeners"),
    method<&destroy_tree<Keys, Runtime::kLoaderSetTable>>(0x72ff20, "sidecar::Loaders.destroy_set"),

    // behaviors and their factories
    method<&release_animation_factory>(0x72ee20, "sidecar::AnimationFactory.release"),
    method<&create_animation>(0x72ee50, "sidecar::AnimationFactory.create"),
    method<&release_drawable_factory>(0x72eef0, "sidecar::DrawableFactory.release"),
    method<&create_drawable>(0x72ef20, "sidecar::DrawableFactory.create"),
    method<of<&AnimationBehavior::construct>>(0x735b10, "sidecar::AnimationBehavior.construct"),
    method<of<&AnimationBehavior::destruct>>(0x735b30, "sidecar::AnimationBehavior.destruct"),
    method<of<&AnimationBehavior::release_self>>(0x7364e0, "sidecar::AnimationBehavior.release"),
    method<of<&AnimationBehavior::hear>>(0x736380, "sidecar::AnimationBehavior.hear"),
    method<of<&AnimationBehavior::start>>(0x7362c0, "sidecar::AnimationBehavior.start"),
    method<of<&AnimationBehavior::step>>(0x735cf0, "sidecar::AnimationBehavior.step"),
    function<&between_rotations>(0x735b40, "sidecar::between_rotations"),
    method<of<&DrawableBehavior::construct>>(0x736510, "sidecar::DrawableBehavior.construct"),
    method<of<&DrawableBehavior::destruct>>(0x736530, "sidecar::DrawableBehavior.destruct"),
    method<of<&DrawableBehavior::release_self>>(0x7367d0, "sidecar::DrawableBehavior.release"),
    method<of<&DrawableBehavior::load>>(0x736590, "sidecar::DrawableBehavior.load"),
    method<of<&DrawableBehavior::hear>>(0x736740, "sidecar::DrawableBehavior.hear"),

    // the output log
    function<&make_log>(0x730a40, "sidecar::make_log"),
    function<&delete_log>(0x730a00, "sidecar::delete_log"),
    method<of<&Log::destruct>>(0x7307a0, "sidecar::Log.destruct"),
    function<&print_message>(0x7307f0, "sidecar::Log.print"),
    function<&warn_message>(0x730870, "sidecar::Log.warn"),
    function<&report_error>(0x7308f0, "sidecar::Log.report_error"),
    method<of<&Log::add_listener>>(0x730970, "sidecar::Log.add_listener"),
    method<of<&Log::remove_listener>>(0x7309b0, "sidecar::Log.remove_listener"),
    method<&destroy_tree<Keys, Log::kListenersTable>>(0x730ba0, "sidecar::Log.destroy_listeners"),

    // the input manager
    function<&make_input_manager>(0x732130, "sidecar::make_input_manager"),
    function<&delete_input_manager>(0x7320f0, "sidecar::delete_input_manager"),
    method<of<&InputManager::destruct>>(0x731dc0, "sidecar::InputManager.destruct"),
    method<of<&InputManager::add_player>>(0x732010, "sidecar::InputManager.add_player"),
    method<of<&InputManager::player>>(0x731f90, "sidecar::InputManager.player"),
    method<&destroy_below<PlayerMap>>(0x732290, "sidecar::InputManager.destroy_nodes"),
    method<of<&InputManager::remove_player>>(0x731f00, "sidecar::InputManager.remove_player"),
    method<&axes_face>(0x731fd0, "sidecar::InputManager.axes_of"),
    method<&axis_now>(0x7377e0, "sidecar::InputPlayer.axis_now"),
    method<&axis_step>(0x737800, "sidecar::InputPlayer.axis_step"),
    method<of<&InputPlayer::construct>>(0x737580, "sidecar::InputPlayer.construct"),
    method<of<&InputPlayer::destruct>>(0x737620, "sidecar::InputPlayer.destruct"),
    method<of<&InputPlayer::set>>(0x7377b0, "sidecar::InputPlayer.set"),
    method<&tell_input_changes>(0x7376c0, "sidecar::InputPlayer.tell_changes"),

    // the profiler, which is made and never switched on
    function<&make_profiler>(0x734400, "sidecar::make_profiler"),
    function<&delete_profiler>(0x7343c0, "sidecar::delete_profiler"),
    method<of<&Profiler::construct>>(0x734260, "sidecar::Profiler.construct"),
    method<of<&Profiler::destruct>>(0x7342f0, "sidecar::Profiler.destruct"),
    method<&profile_named>(0x733f10, "sidecar::Profiler.start"),
    method<&profile_handle>(0x733950, "sidecar::Profiler.pause"),
    method<&profile_handle>(0x7339f0, "sidecar::Profiler.resume"),
    method<&profile_stop>(0x733a80, "sidecar::Profiler.stop"),
    method<&profile_count>(0x7340f0, "sidecar::Profiler.count"),
    method<&profile_read>(0x733e10, "sidecar::Profiler.read"),
    method<&profile_tick>(0x733e90, "sidecar::Profiler.tick"),
    method<&profile_switch>(0x734ae0, "sidecar::Profiler.switch_on"),
    method<&profile_nothing>(0x734af0, "sidecar::Profiler.forget_counters"),
    method<&profile_nothing>(0x734b20, "sidecar::Profiler.forget_timers"),
    method<&profile_nothing>(0x733b50, "sidecar::Profiler.print"),
};

constexpr port::Binding kInterfaces[] = {
    method<of<&UserInterface::construct>>(0x7353b0, "sidecar::UserInterface.construct"),
    method<of<&UserInterface::destruct>>(0x735900, "sidecar::UserInterface.destruct"),
    method<of<&UserInterface::release_self>>(0x735ad0, "sidecar::UserInterface.release"),
    method<of<&UserInterface::initialize>>(0x734df0, "sidecar::UserInterface.initialize"),
    method<of<&UserInterface::root_element>>(0x734b60, "sidecar::UserInterface.root"),
    method<of<&UserInterface::value_tree>>(0x735a90, "sidecar::UserInterface.values"),
    method<of<&UserInterface::timer_set>>(0x735ac0, "sidecar::UserInterface.timers"),
    method<of<&UserInterface::set_strings>>(0x734b70, "sidecar::UserInterface.set_strings"),
    method<of<&UserInterface::text_of>>(0x735470, "sidecar::UserInterface.text_of"),
    method<of<&UserInterface::resource_of>>(0x735aa0, "sidecar::UserInterface.resource_of"),
    method<of<&UserInterface::mount>>(0x735810, "sidecar::UserInterface.mount"),
    method<of<&UserInterface::unmount>>(0x735870, "sidecar::UserInterface.unmount"),
    method<of<&UserInterface::forget_packages>>(0x735350, "sidecar::UserInterface.forget_packages"),
    method<of<&UserInterface::picture_of>>(0x735ab0, "sidecar::UserInterface.package_of"),
    method<of<&UserInterface::reload>>(0x735440, "sidecar::UserInterface.reload"),
    method<of<&UserInterface::print_packages>>(0x735380, "sidecar::UserInterface.print_packages"),
    method<of<&UserInterface::set_package>>(0x734ba0, "sidecar::UserInterface.set_package"),
    method<of<&UserInterface::create_element>>(0x734c00, "sidecar::UserInterface.create_element"),
    method<of<&UserInterface::create_behavior>>(0x735240, "sidecar::UserInterface.create_behavior"),
    method<of<&UserInterface::post>>(0x735500, "sidecar::UserInterface.post"),
    method<&tick_interface>(0x735590, "sidecar::UserInterface.tick"),
    method<of<&UserInterface::discard>>(0x7356f0, "sidecar::UserInterface.discard"),
    method<of<&UserInterface::collect_garbage>>(0x735720, "sidecar::UserInterface.collect_garbage"),

    // its timers
    method<of<&TimerSet::construct>>(0x73b6a0, "sidecar::TimerSet.construct"),
    method<of<&TimerSet::destruct>>(0x73b6e0, "sidecar::TimerSet.destruct"),
    method<of<&TimerSet::add>>(0x73b7e0, "sidecar::TimerSet.add"),
    method<of<&TimerSet::add_numbered>>(0x73b760, "sidecar::TimerSet.add_numbered"),
    method<of<&TimerSet::remove>>(0x73b380, "sidecar::TimerSet.remove"),
    method<&tick_timers>(0x73b3f0, "sidecar::TimerSet.tick"),
    method<&forget_timers>(0x73b660, "sidecar::TimerSet.forget"),
    method<&timers_entry>(0x73bbd0, "sidecar::TimerSet.timers_of"),
    method<&insert<ElementTimers>>(0x73bb10, "sidecar::TimerSet.insert_element"),
    method<&hang_element>(0x73b940, "sidecar::TimerSet.hang_element"),
    method<&erase_element>(0x73ba00, "sidecar::TimerSet.erase_element"),
    method<&destroy_elements_of>(0x73b9b0, "sidecar::TimerSet.destroy_elements"),
    method<&timer_entry>(0x73b8b0, "sidecar::TimerSet.timer_of"),
    method<&insert<TimerMap>>(0x73b2e0, "sidecar::TimerSet.insert_timer"),
    method<&hang_below<TimerMap>>(0x73b1f0, "sidecar::TimerSet.hang_timer"),
    method<&erase_at<TimerMap>>(0x73b090, "sidecar::TimerSet.erase_timer"),
    method<&destroy_below<TimerMap>>(0x73b1a0, "sidecar::TimerSet.destroy_timer_nodes"),
    method<&destroy_tree<TimerMap, TimerSet::kTimersTable>>(0x73b250, "sidecar::TimerSet.destroy_timers"),
    method<&destroy_node_timers>(0x73b2d0, "sidecar::TimerSet.destroy_node_timers"),
};

} // namespace

std::vector<std::span<const port::Binding>> bindings() { return {kContainers, kDestructors, kElements, kProperties, kPackages, kRuntime, kInterfaces, script_bindings()}; }
// ---- class tables (image/start.h): where the code expects them, their type information, and what each entry runs. image::none: a function of the
// original that only code which is not ours would call.
namespace {
const image::Table script_factory_table{original::kScriptFactoryTable, nullptr, {image::bound("sidecar::ScriptFactory.add_user"), image::bound("sidecar::ScriptFactory.remove_user"), image::bound("sidecar::ScriptFactory.create")}};
const image::Table script_behavior_table{original::kScriptBehaviorTable, nullptr, {image::bound("sidecar::ScriptBehavior.hear"), image::bound("sidecar::ScriptBehavior.release")}};
const image::Table memory_service_interface_table{MemoryService::kInterfaceTable, nullptr, {image::pure, image::pure}};
const image::Table memory_service_table{MemoryService::kTable, nullptr, {image::fn<&allocator_of_service>, image::fn<&allocator_of_table>}};
const image::Table behavior_factory_drawable_table{BehaviorFactory::kDrawableTable, nullptr, {image::bound("sidecar::ScriptFactory.add_user"), image::fn<&release_drawable_factory>, image::fn<&create_drawable>}};
const image::Table default_allocator_table{DefaultAllocator::kTable, nullptr, {image::none, image::none, image::none, image::bound("world::ignore")}};
const image::Table runtime_factories_table{Runtime::kFactoriesTable, nullptr, {image::fn<&delete_object<Factories, &destroy_tree<Factories, Runtime::kFactoriesTable>>>}};
const image::Table runtime_loaders_table{Runtime::kLoadersTable, nullptr, {image::fn<&delete_object<Loaders, &destroy_loader_map>>}};
const image::Table runtime_pictures_table{Runtime::kPicturesTable, nullptr, {image::fn<&delete_object<Keys, &destroy_tree<Keys, Runtime::kPicturesTable>>>}};
const image::Table runtime_loader_set_table{Runtime::kLoaderSetTable, nullptr, {image::fn<&delete_object<Keys, &destroy_tree<Keys, Runtime::kLoaderSetTable>>>}};
const image::Table ticerk_listeners_table{Ticker::kListenersTable, nullptr, {image::fn<&delete_object<Keys, &destroy_tree<Keys, Ticker::kListenersTable>>>}};
const image::Table behavior_factory_animation_table{BehaviorFactory::kAnimationTable, nullptr, {image::bound("sidecar::ScriptFactory.add_user"), image::fn<&release_animation_factory>, image::fn<&create_animation>}};
const image::Table file_loader_table{FileLoader::kTable, nullptr, {image::none, image::fn<of<&FileLoader::release_self>>, image::none}};
const image::Table runtime_table{Runtime::kTable, nullptr, {image::fn<of<&Ticker::add_listener>>, image::fn<of<&Ticker::remove_listener>>, image::fn<of<&Ticker::tick>>, image::fn<of<&Runtime::create_ui>>, image::fn<of<&Runtime::tell_pictures>>, image::fn<of<&Runtime::add_factory>>, image::fn<of<&Runtime::add_loader>>, image::fn<of<&Runtime::remove_loader>>, image::fn<of<&Runtime::ui_at>>}};
const image::Table log_interface_table{Log::kInterfaceTable, nullptr, {image::pure, image::pure, image::pure, image::pure, image::pure}};
const image::Table log_listeners_table{Log::kListenersTable, nullptr, {image::fn<&delete_object<Keys, &destroy_tree<Keys, Log::kListenersTable>>>}};
const image::Table log_table{Log::kTable, nullptr, {image::fn<&print_message>, image::fn<&warn_message>, image::fn<&report_error>, image::fn<of<&Log::add_listener>>, image::fn<of<&Log::remove_listener>>}};
const image::Table pacage_managerk_packages_table{PackageManager::kPackagesTable, nullptr, {image::fn<&delete_object<Packages, &destroy_tree<Packages, PackageManager::kPackagesTable>>>}};
const image::Table pacage_managerk_schemes_table{PackageManager::kSchemesTable, nullptr, {image::fn<&delete_object<Schemes, &destroy_tree<Schemes, PackageManager::kSchemesTable>>>}};
const image::Table pacage_managerk_allocators_table{PackageManager::kAllocatorsTable, nullptr, {image::fn<&delete_object<Allocators, &destroy_map>>}};
const image::Table pacage_managerk_table{PackageManager::kTable, nullptr, {image::fn<of<&PackageManager::load>>, image::fn<of<&PackageManager::find>>, image::fn<&forget_unused>, image::fn<of<&PackageManager::print>>, image::fn<of<&PackageManager::find_resource>>, image::fn<of<&PackageManager::finish>>, image::fn<of<&PackageManager::release_borrowed>>, image::fn<of<&PackageManager::add_scheme>>, image::fn<of<&PackageManager::set_host>>, image::fn<of<&PackageManager::set_allocator>>}};
const image::Table input_manager_interface_table{InputManager::kInterfaceTable, nullptr, {image::pure, image::pure, image::pure, image::pure}};
const image::Table input_manager_players_table{InputManager::kPlayersTable, nullptr, {image::fn<&delete_object<PlayerMap, &destroy_tree<PlayerMap, InputManager::kPlayersTable>>>}};
const image::Table input_manager_table{InputManager::kTable, nullptr, {image::fn<of<&InputManager::add_player>>, image::fn<of<&InputManager::remove_player>>, image::fn<of<&InputManager::player>>, image::fn<&axes_face>}};
const image::Table pacagek_interface_table{Package::kInterfaceTable, nullptr, {image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure}};
const image::Table pacagek_names_table{Package::kNamesTable, nullptr, {image::fn<&delete_object<Exports, &destroy_tree<Exports, Package::kNamesTable>>>}};
const image::Table pacagek_table{Package::kTable, nullptr, {image::fn<of<&Package::id>>, image::fn<&manager_of>, image::fn<of<&Package::resource>>, image::fn<of<&Package::find_name>>, image::fn<of<&Package::link>>, image::fn<of<&Package::forget_names>>, image::fn<of<&Package::load_imports>>, image::fn<of<&Package::release_borrowed>>, image::fn<of<&Package::add_user>>, image::fn<of<&Package::remove_user>>, image::fn<of<&Package::print>>, image::fn<of<&Package::open>>}};
const image::Table pacage_managerk_interface_table{PackageManager::kInterfaceTable, nullptr, {image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure}};
const image::Table property_interface_table{Property::kInterfaceTable, nullptr, {image::pure}};
const image::Table profiler_counters_table{Profiler::kCountersTable, nullptr, {image::fn<&delete_object<Counters, &destroy_named<Counters, Profiler::kCountersTable>>>}};
const image::Table profiler_timers_table{Profiler::kTimersTable, nullptr, {image::fn<&delete_object<ProfilerTimers, &destroy_named<ProfilerTimers, Profiler::kTimersTable>>>}};
const image::Table profiler_ticking_table{Profiler::kTickingTable, nullptr, {image::fn<&profile_tick>}};
const image::Table profiler_table{Profiler::kTable, nullptr, {image::fn<&profile_named>, image::fn<&profile_handle>, image::fn<&profile_handle>, image::fn<&profile_stop>, image::fn<&profile_nothing>, image::fn<&profile_count>, image::fn<&profile_read>, image::fn<&profile_nothing>, image::fn<&profile_switch>, image::fn<&profile_nothing>}};
const image::Table user_interface_interface_table{UserInterface::kInterfaceTable, nullptr, {image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure}};
const image::Table user_interface_timer_listener_table{UserInterface::kTimerListenerTable, nullptr, {image::fn<&tick_interface>}};
const image::Table user_interface_table{UserInterface::kTable, nullptr, {image::fn<of<&UserInterface::root_element>>, image::bound("zge::sixth_word"), image::fn<of<&UserInterface::value_tree>>, image::fn<of<&UserInterface::set_strings>>, image::fn<of<&UserInterface::text_of>>, image::fn<of<&UserInterface::resource_of>>, image::fn<of<&UserInterface::picture_of>>, image::fn<of<&UserInterface::timer_set>>, image::fn<of<&UserInterface::mount>>, image::fn<of<&UserInterface::unmount>>, image::fn<of<&UserInterface::reload>>, image::fn<of<&UserInterface::release_self>>, image::fn<of<&UserInterface::forget_packages>>, image::fn<of<&UserInterface::print_packages>>, image::fn<of<&UserInterface::set_package>>, image::fn<of<&UserInterface::collect_garbage>>}};
const image::Table animation_behavior_table{AnimationBehavior::kTable, nullptr, {image::fn<of<&AnimationBehavior::hear>>, image::fn<of<&AnimationBehavior::release_self>>}};
const image::Table drawable_behavior_table{DrawableBehavior::kTable, nullptr, {image::fn<of<&DrawableBehavior::hear>>, image::fn<of<&DrawableBehavior::release_self>>}};
const image::Table input_player_axes_table{InputPlayer::kAxesTable, nullptr, {image::fn<&delete_object<AxisMap, &destroy_tree<AxisMap, InputPlayer::kAxesTable>>>}};
const image::Table input_player_ticking_table{InputPlayer::kTickingTable, nullptr, {image::fn<&tell_input_changes>}};
const image::Table input_player_reading_table{InputPlayer::kReadingTable, nullptr, {image::fn<&axis_now>, image::fn<&axis_step>}};
const image::Table input_player_table{InputPlayer::kTable, nullptr, {image::fn<of<&InputPlayer::set>>}};
const image::Table resource_interface_table{Resource::kInterfaceTable, nullptr, {image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure}};
const image::Table resource_table{Resource::kTable, nullptr, {image::fn<of<&Resource::add_user>>, image::fn<of<&Resource::remove_user>>, image::fn<of<&Resource::part>>, image::fn<of<&Resource::part_count>>, image::fn<of<&Resource::owner>>, image::fn<of<&Resource::kind_number>>, image::fn<of<&Resource::data>>}};
const image::Table element_interface_table{Element::kInterfaceTable, nullptr, {image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure}};
const image::Table element_data_table{Element::kDataTable, nullptr, {image::fn<&delete_object<DataMap, &destroy_tree<DataMap, Element::kDataTable>>>}};
const image::Table element_watched_table{Element::kWatchedTable, nullptr, {image::fn<&delete_object<Keys, &destroy_tree<Keys, Element::kWatchedTable>>>}};
const image::Table element_table{Element::kTable, nullptr, {image::fn<of<&Element::draw>>, image::fn<of<&Element::set_visible>>, image::fn<&is_visible>, image::fn<of<&Element::created>>, image::fn<of<&Element::send>>, image::fn<of<&Element::post>>, image::none, image::fn<of<&Element::parent_element>>, image::fn<of<&Element::create_child>>, image::fn<of<&Element::id_number>>, image::fn<of<&Element::index_in_parent>>, image::fn<of<&Element::child_count>>, image::fn<of<&Element::child>>, image::fn<of<&Element::child_by_id>>, image::fn<of<&Element::follow>>, image::fn<of<&Element::data_of>>, image::fn<of<&Element::destroy>>, image::fn<of<&Element::watch>>, image::fn<of<&Element::unwatch>>}};
const image::Table property_tree_interface_table{PropertyTree::kInterfaceTable, nullptr, {image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure, image::pure}};
const image::Table property_children_table{Property::kChildrenTable, nullptr, {image::fn<&delete_object<Properties, &destroy_tree<Properties, Property::kChildrenTable>>>}};
const image::Table property_elements_table{Property::kElementsTable, nullptr, {image::fn<&delete_object<Keys, &destroy_tree<Keys, Property::kElementsTable>>>}};
const image::Table property_listeners_table{Property::kListenersTable, nullptr, {image::fn<&delete_object<Keys, &destroy_tree<Keys, Property::kListenersTable>>>}};
const image::Table property_tree_table{PropertyTree::kTable, nullptr, {image::fn<of<&PropertyTree::kind_of>>, image::fn<of<&PropertyTree::count_children>>, image::fn<of<&PropertyTree::name_of_child>>, image::fn<of<&PropertyTree::add>>, image::fn<of<&PropertyTree::remove>>, image::fn<of<&PropertyTree::set_decimal>>, image::fn<of<&PropertyTree::set_number>>, image::fn<of<&PropertyTree::set_text>>, image::fn<of<&PropertyTree::decimal>>, image::fn<of<&PropertyTree::number>>, image::fn<of<&PropertyTree::text>>, image::fn<&listen>, image::fn<&unlisten>, image::fn<of<&PropertyTree::attach>>, image::fn<of<&PropertyTree::detach>>, image::fn<of<&PropertyTree::mount>>, image::fn<of<&PropertyTree::unmount>>}};
const image::Table property_folder_table{Property::kFolderTable, nullptr, {image::fn<of<&Property::remove_element>>, image::fn<&delete_folder>}};
const image::Table property_number_table{Property::kNumberTable, nullptr, {image::fn<of<&Property::remove_element>>, image::fn<&delete_number>}};
const image::Table property_decimal_table{Property::kDecimalTable, nullptr, {image::fn<of<&Property::remove_element>>, image::fn<&delete_decimal>}};
const image::Table property_text_table{Property::kTextTable, nullptr, {image::fn<of<&Property::remove_element>>, image::fn<&delete_text>}};
const image::Table ticerk_interface_table{Ticker::kInterfaceTable, nullptr, {image::pure, image::pure, image::pure}};
const image::Table timer_set_map_table{TimerSet::kMapTable, nullptr, {image::none}};
const image::Table timer_set_timers_table{TimerSet::kTimersTable, nullptr, {image::fn<&delete_object<TimerMap, &destroy_tree<TimerMap, TimerSet::kTimersTable>>>}};
const image::Table timer_set_watched_table{TimerSet::kWatchedTable, nullptr, {image::fn<&forget_timers>}};
const image::Table timer_set_ticking_table{TimerSet::kTickingTable, nullptr, {image::fn<&tick_timers>}};
const image::Table timer_set_table{TimerSet::kTable, nullptr, {image::fn<of<&TimerSet::add>>, image::fn<of<&TimerSet::add_numbered>>, image::fn<of<&TimerSet::remove>>}};
} // namespace
} // namespace xmn::sidecar
