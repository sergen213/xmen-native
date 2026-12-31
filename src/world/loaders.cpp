#include "world/engine_hooks.h"
#include "world/loaders.h"
#include "zge/text.h"

namespace xmn::world {
namespace {
namespace old = original;
using zge::name_hash, zge::String, zge::XmlDocument;
zge::XmlScopes* scopes() { return guest::ptr<zge::XmlScopes>(old::xml_loader()); }
struct Attribute {                                         // of the element where the document stands
    Local<String> text;
    Attribute(const XmlDocument* xml, const char* name) { xml->attribute(&*text, name); }
    ~Attribute() { text->destroy(); }
    const char* get() const { return text->text.get(); }
    uint32_t hash() const { return name_hash(0, get()); }
};
void remove_if_known(zge::XmlScope* s) { if (s->flags & Loader::IsKnown) zge::remove(s); }
Loader* loader_at(zge::Link* link) { return reinterpret_cast<Loader*>(reinterpret_cast<char*>(link) - offsetof(Loader, link)); }
uint8_t load_with(LoaderManager* m, uint32_t loader, const char* path, void* context) {
    Loader* const l = m->find(loader);
    return l ? l->load(path, context) : 0;
}
}
Loader* Loader::construct(Loader* l, uint32_t name, uint32_t joins) {
    l->table = old::kLoaderTable;
    l->name = name;
    l->flags &= ~IsKnown;
    if (joins) LoaderManager::join(old::loader_manager().get(), l);
    return l;
}
void Loader::destruct(Loader* l) {
    l->table = old::kLoaderTable;
    if (l->flags & IsKnown) LoaderManager::leave(old::loader_manager().get(), l);
}
Loader* Loader::destroy(Loader* l, uint32_t with_memory) {
    destruct(l);
    if (with_memory & 1) zge::operator_delete(l);
    return l;
}
uint8_t Loader::load_default(Loader*, const char* path, uint32_t bytes) { return port::virtual_call<uint8_t>(scopes(), 2, path, bytes, 1); }
Loader* Loader::destroy_default(Loader* l, uint32_t with_memory) {
    destruct(l);
    if (with_memory & 1) zge::operator_delete(l);
    return l;
}

LoaderManager* LoaderManager::create() {
    constexpr uint32_t kDefault = name_hash(0, "Default");
    auto* const m = guest::ptr<LoaderManager>(allocate_scope(sizeof(LoaderManager)));
    if (m) {
        m->tag = name_hash(0, "Loads");
        m->flags &= ~Loader::IsKnown;
        scopes()->add(m);
        m->table = old::kLoaderManagerTable;
        zge::clear(&m->loaders);
    }
    old::loader_manager() = to_ptr(m);
    auto* const l = guest::ptr<Loader>(old::allocate(sizeof(Loader)));
    if (l) {
        Loader::construct(l, kDefault, 1);
        l->table = old::kDefaultLoaderTable;
    }
    old::default_loader() = to_ptr(l);
    return m;
}
void LoaderManager::end() {
    if (Loader* const l = old::default_loader().get()) port::virtual_call<void>(l, 0, 1);
    old::default_loader() = {};
    if (LoaderManager* const m = old::loader_manager().get()) port::virtual_call<void>(m, 0, 1);
    old::loader_manager() = {};
}
LoaderManager* LoaderManager::destroy(LoaderManager* m, uint32_t with_memory) {
    m->table = old::kLoaderManagerTable;
    leave_all(m);
    m->table = old::kScopeTable;
    remove_if_known(m);
    if (with_memory & 1) old::release_memory(m);
    return m;
}
void LoaderManager::join(LoaderManager* m, Loader* l) {
    zge::push_back(&m->loaders, &l->link);
    l->flags |= Loader::IsKnown;
}
LoadScope* LoadScope::destroy(LoadScope* s, uint32_t with_memory) {
    s->table = old::kScopeTable;
    if (s->flags & 1) zge::remove(s);
    if (with_memory & 1) hook_release(s);                  // with the XML library's function, not operator delete
    return s;
}
void LoaderManager::leave(LoaderManager* m, Loader* l) {
    zge::remove(&m->loaders, &l->link);
    l->flags &= ~Loader::IsKnown;
}
void LoaderManager::leave_all(LoaderManager* m) {
    for (zge::Link *link = m->loaders.first.get(), *next; link; link = next) {
        next = link->next.get();
        leave(m, loader_at(link));
    }
}
Loader* LoaderManager::find(uint32_t name) {
    for (zge::Link* link = loaders.first.get(); link; link = link->next.get()) if (loader_at(link)->name == name) return loader_at(link);
    return nullptr;
}
uint8_t LoaderManager::load(LoaderManager*, const char* path, uint32_t, uint32_t) {
    port::Temporary<uint32_t> bytes;                       // the original uses the room of its second argument
    *bytes = 0;
    if (old::file_exists(path, &*bytes, 0) != 1 || !*bytes) return 1;
    return port::virtual_call<uint8_t>(scopes(), 2, path, *bytes, 1);
}
uint8_t LoaderManager::read(LoaderManager* m, XmlDocument* xml, void* target, uint32_t context) {
    Local<LoadScope> load, upgrade;
    const auto begin = [m](LoadScope* s, uint32_t tag, addr table) {
        s->table = old::kScopeTable;
        s->tag = tag;
        scopes()->add(s);
        s->table = table;
        s->manager = to_ptr(m);
    };
    begin(&*load, name_hash(0, "Load"), old::kLoadScopeTable);
    begin(&*upgrade, name_hash(0, "LoadUpgrade"), old::kLoadUpgradeScopeTable);
    const uint8_t works = port::virtual_call<uint8_t>(scopes(), 3, xml, target, context, 1, 1);
    remove_if_known(&*upgrade);
    remove_if_known(&*load);
    return works;
}

uint8_t LoadScope::read(LoadScope* s, XmlDocument* xml, void*, void* context) {
    const Attribute file(xml, "file"), loader(xml, "loader");
    return load_with(s->manager.get(), loader.hash(), file.get(), context);
}
uint8_t LoadScope::read_upgrade(LoadScope* s, XmlDocument* xml, void*, void* context) {
    static constexpr const char* kFiles[] = {"upgrade1", "upgrade1", "upgrade2", "upgrade2", "upgrade3"}; // by what was learnt
    const Attribute type(xml, "type");
    uint32_t power = 0;
    switch (type.hash()) {
    case name_hash(0, "IceBeam"): power = 1; break;
    case name_hash(0, "HAILSTORM"): power = 2; break;
    case name_hash(0, "FURY"):
    case name_hash(0, "ShadowMeld"): power = 4; break;
    default: return 0;
    }
    constexpr uint32_t kPowersOfHero = 5;
    const uint32_t hero = old::profile_index_of(old::hero_kind()), learnt = old::learnt_powers()[power + hero * kPowersOfHero];
    const Attribute file(xml, kFiles[std::min(learnt, 4u)]), loader(xml, "loader");
    return load_with(s->manager.get(), loader.hash(), file.get(), context);
}
addr allocate_scope(uint32_t bytes) {
    constexpr uint32_t kXml = 0x203;                      // kind of memory
    return old::allocate_named(bytes, kXml, text::kScopeLabel);
}
} // namespace xmn::world
