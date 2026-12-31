#include "sidecar/runtime.h"
#include "sidecar/behaviors.h"
#include "sidecar/services.h"
#include "sidecar/ui.h"
#include "zge/math.h"

namespace xmn::sidecar {
namespace {
constexpr addr kFile = 0x7f5f58 /* "file" */, kRuntimeTimer = 0x7f5f28, kAnimationGuid = 0x7f5f90, kDrawableGuid = 0x7f5fd0;
constexpr addr kDefaultAllocator = 0x9b17c0;
constexpr Place kNewMemoryService{0x7f5f60, 0x64}, kNewRuntime{0x7f5f78, 0x66}, kNewFileLoader{0x7f5f40, 0x4b}, kOldFileLoader{0x7f6198, 0x3e}, kNewPicture{0x7f6040, 0x8b},
    kOldPicture{0x7f6058, 0x94}, kNewAnimationFactory{0x7f5fb8, 0x6b}, kNewDrawableFactory{0x7f5ff8, 0x6c}, kOldRuntime{0x7f6010, 0x7d}, kOldMemoryService{0x7f6028, 0x83};

template <class Container> void empty(Container* c, addr table) {
    c->table = table;
    if (c->root) release_subtree(c->root.get());
    c->root = {};
}
BehaviorFactory* new_factory(addr table, const Place& p) {
    auto* const f = static_cast<BehaviorFactory*>(take(sizeof(BehaviorFactory), p));
    if (f) *f = {table, 0};
    return f;
}
} // namespace

// ---- loaders ------------------------------------------------------------------------------------------------------------------------------
Set<addr>* loaders_of(Map<uint16_t, Set<addr>>* loaders, const uint16_t* kind) {
    if (auto* const n = loaders->find(*kind)) return &n->value;
    const Set<addr> none{Runtime::kLoaderSetTable, {}};
    Ptr<Map<uint16_t, Set<addr>>::Node> made{};
    insert_pair(loaders, &made, kind, &none);
    return &loaders->find(*kind)->value;
}
void destroy_loaders(Map<uint16_t, Set<addr>>* m, Map<uint16_t, Set<addr>>::Node* n) {
    if (n->less) destroy_loaders(m, n->less.get());
    if (n->more) destroy_loaders(m, n->more.get());
    n->value.table = Runtime::kLoaderSetTable;
    if (n->value.root) release_subtree(n->value.root.get());
    n->value.root = {};
    release(n, kOldObject);
}

// ---- ticker -------------------------------------------------------------------------------------------------------------------------------
void Ticker::destruct() {
    name.destroy();
    empty(&listeners, kListenersTable);
    table = kInterfaceTable;
}
void Ticker::set_name(const char* to) {
    String copy{};
    copy.assign(to);
    name.assign(copy.c_str());
    copy.destroy();
}
int32_t Ticker::add_listener(addr listener) {
    if (listeners.find(listener)) return 0;
    insert_key(&listeners, &listener);
    return 1;
}
int32_t Ticker::remove_listener(addr listener) {
    auto* const n = listeners.find(listener);
    if (!n) return 0;
    const Ptr<Set<addr>::Node> at = zge::ptr_to(n);
    erase_node(&listeners.root, &at);
    return 1;
}
void Ticker::tick(float seconds, float budget) {
    const uint32_t count = listeners.root ? subtree_size(listeners.root.get()) : 0;
    const float share = float(zge::x87(budget) / zge::x87(count));
    for (Ptr<Set<addr>::Node> n = zge::ptr_to(leftmost(listeners.root.get())); n; step(&n)) {
        current = n->key;
        port::virtual_call<void>(guest::ptr(current), 0, this, seconds, share);
    }
    current = {};
}

void FileLoader::release_self() {
    table = kDeadTable;
    release(this, kOldFileLoader);
}

// ---- runtime ------------------------------------------------------------------------------------------------------------------------------
Runtime* Runtime::construct() {
    ticker = {kTable, {Ticker::kListenersTable, {}}, {}, {}};
    factories = {kFactoriesTable, {}};
    loaders = {kLoadersTable, {}};
    pictures = {kPicturesTable, {}};
    file_loader = {};
    ticker.set_name(guest::ptr<const char>(kRuntimeTimer));
    runtime_instance() = zge::ptr_to(this);
    auto* const loader = static_cast<FileLoader*>(take(sizeof(FileLoader), kNewFileLoader));
    if (loader) loader->table = FileLoader::kTable;
    file_loader = zge::ptr_to(loader);
    package_manager()->add_scheme(guest::ptr<const char>(kFile), reinterpret_cast<PackageFactory*>(file_loader.get()));
    return this;
}
void Runtime::destruct() {
    ticker.table = kTable;
    port::virtual_call<void>(file_loader.get(), 1);
    for (Ptr<decltype(factories)::Node> n = zge::ptr_to(leftmost(factories.root.get())); n; step(&n)) port::virtual_call<void>(guest::ptr(n->value), BehaviorFactory::Release);
    runtime_instance() = {};
    empty(&pictures, kPicturesTable);
    loaders.table = kLoadersTable;
    if (loaders.root) destroy_loaders(&loaders, loaders.root.get());
    loaders.root = {};
    empty(&factories, kFactoriesTable);
    ticker.destruct();
}

UserInterface* Runtime::create_ui(addr context, Resource* from, UserInterface* parent) {
    auto* const made = static_cast<UserInterface*>(take(sizeof(UserInterface), kNewPicture));
    UserInterface* const ui = made->construct();           // the original does not ask either
    Element* const below = parent ? port::virtual_call<Element*>(parent, UserInterface::Root) : nullptr;
    if (ui->initialize(context, from, below) != 1) {
        ui->destruct();
        release(ui, kOldPicture);
        return nullptr;
    }
    const addr kept = guest::to_guest(ui);
    insert_key(&pictures, &kept);
    return ui;
}
int32_t Runtime::remove_ui(UserInterface* ui) {
    auto* const n = pictures.find(guest::to_guest(ui));
    if (!n) return 0;
    const Ptr<Set<addr>::Node> at = zge::ptr_to(n);
    erase_node(&pictures.root, &at);
    return 1;
}
int32_t Runtime::tell_pictures(ElementEvent* event) {
    for (Ptr<Set<addr>::Node> n = zge::ptr_to(leftmost(pictures.root.get())); n; step(&n)) {
        auto* const ui = guest::ptr<UserInterface>(n->key);
        if (!ui->is_ticked) continue;
        auto* const root = port::virtual_call<Element*>(ui, UserInterface::Root);
        if (root && !port::virtual_call<bool>(root, Element::Send, event)) return 0;
    }
    return 1;
}

addr Runtime::factory_of(const Guid* kind) const {
    auto* const n = factories.find(*kind);
    return n ? n->value : 0;
}
int32_t Runtime::add_factory(const Guid* kind, addr factory) {
    if (factories.find(*kind)) return 0;
    port::virtual_call<void>(guest::ptr(factory), BehaviorFactory::AddUser);
    *entry_of(&factories, *kind) = factory;
    return 1;
}

int32_t Runtime::add_loader(uint16_t kind, addr loader) {
    insert_key(loaders_of(&loaders, &kind), &loader);
    return 1;
}
int32_t Runtime::remove_loader(uint16_t kind, addr loader) {
    auto* const of_kind = loaders.find(kind);
    if (!of_kind) return 0;
    auto* const n = of_kind->value.find(loader);
    if (!n) return 0;
    const Ptr<Set<addr>::Node> at = zge::ptr_to(n);
    erase_node(&of_kind->value.root, &at);
    return 1;
}
int32_t Runtime::add_resource(Resource* r) {
    const auto kind = port::virtual_call<uint16_t>(r, Resource::Kind);
    auto* const of_kind = loaders.find(kind);
    if (!of_kind) return 1;
    for (Ptr<Set<addr>::Node> n = zge::ptr_to(leftmost(of_kind->value.root.get())); n; step(&n))
        if (port::virtual_call<int32_t>(guest::ptr(n->key), 0, r) != 1) return 0;
    return 1;
}
int32_t Runtime::remove_resource(Resource* r) {
    const auto kind = port::virtual_call<uint16_t>(r, Resource::Kind);
    auto* const of_kind = loaders.find(kind);
    if (!of_kind) return 1;
    for (Ptr<Set<addr>::Node> n = zge::ptr_to(leftmost(of_kind->value.root.get())); n; step(&n)) port::virtual_call<void>(guest::ptr(n->key), 1, r);
    return 1;
}

// ---- the whole library --------------------------------------------------------------------------------------------------------------------
MemoryService* MemoryService::construct(MemoryManager* of) {
    table = kTable;
    allocator = zge::ptr_to(of);
    memory_service_instance() = zge::ptr_to(this);
    return this;
}
void MemoryService::destruct() {
    memory_service_instance() = {};
    table = kInterfaceTable;
}

int32_t create_runtime(MemoryManager* allocator) {
    if (!allocator) allocator = guest::ptr<MemoryManager>(kDefaultAllocator);
    const auto take_from = [&](uint32_t bytes, const Place& p) {
        return port::virtual_call<void*>(allocator, MemoryManager::Take, bytes, 0u, guest::ptr<const char>(p.file), p.line);
    };
    if (auto* const service = static_cast<MemoryService*>(take_from(sizeof(MemoryService), kNewMemoryService))) service->construct(allocator);
    if (auto* const made = static_cast<Runtime*>(take_from(sizeof(Runtime), kNewRuntime))) made->construct();
    profiler();
    // The library's own two kinds of behaviors; the program adds its own later.
    const auto add = [](addr kind, addr table, const Place& p) {
        Guid guid;
        guid.read(guest::ptr<const char>(kind));
        BehaviorFactory* const f = new_factory(table, p);
        port::virtual_call<void>(f, BehaviorFactory::AddUser);
        runtime()->add_factory(&guid, guest::to_guest(f));
        port::virtual_call<void>(f, BehaviorFactory::Release);
    };
    add(kAnimationGuid, BehaviorFactory::kAnimationTable, kNewAnimationFactory);
    add(kDrawableGuid, BehaviorFactory::kDrawableTable, kNewDrawableFactory);
    return 1;
}

void destroy_runtime() {
    destroy_singletons();
    Runtime* const r = runtime();
    r->destruct();
    MemoryManager* const allocator = memory();
    const auto give_back = [&](void* block, const Place& p) { port::virtual_call<void>(allocator, MemoryManager::Release, block, guest::ptr<const char>(p.file), p.line); };
    give_back(r, kOldRuntime);
    MemoryService* const service = memory_service_instance().get();
    service->destruct();
    give_back(service, kOldMemoryService);
    port::virtual_call<void>(allocator, MemoryManager::End);
}

UserInterface* Runtime::ui_at(uint32_t index) const {
    Ptr<Set<addr>::Node> n = zge::ptr_to(leftmost(pictures.root.get()));
    for (uint32_t i = 0; n; ++i, step(&n))
        if (i == index) return guest::ptr<UserInterface>(n->key);
    return nullptr;
}
} // namespace xmn::sidecar
