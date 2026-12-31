#include "image/start.h"
#include "sidecar/package.h"
#include "sidecar/runtime.h"
#include "sidecar/services.h"

namespace xmn::sidecar {
namespace {
constexpr Place kNewResource{0x7f63e0, 0x69}, kResourceAtEnd{0x7f6d6c, 0x75}, kNewPackage{0x7f6338, 0x1e}, kPackageAtEnd{0x7f6608, 0x4b}, kOldHeader{0x7f6368, 0x30},
    kNewHeader{0x7f6380, 0x37}, kNewTable{0x7f6398, 0x41}, kNewBlock{0x7f63b0, 0x4e}, kNewAlignedBlock{0x7f63c8, 0x51}, kTableDone{0x7f63f8, 0x86}, kNewResources{0x7f6410, 0x9d},
    kOldResources{0x7f646c, 0xdd}, kOldBlock{0x7f6484, 0xe3}, kHeaderAtEnd{0x7f649c, 0xe7}, kNewExports{0x7f64b4, 0x17b}, kOldExports{0x7f64cc, 0x18c}, kNewImports{0x7f64e4, 0x192},
    kOldImports{0x7f64fc, 0x1c4}, kNewManager{0x7f6220, 0x18}, kManagerAtEnd{0x7f6238, 0x18};
constexpr addr kDestroyManager = 0x731560;
inline const image::Text kLeakedPackages{0x7f6250, "%d packages are probably being"};
inline const image::Text kLeakedResource{0x7f6428, "resource %p (index %d) leaked due to ref count of %d in package %p"};
constexpr addr kPrintNamed = 0x7f6548 /* "package \"%s\" : num resources %d num references %d\n" */, kPrintUnnamed = 0x7f6514 /* the address for the name */,
               kPrintResource = 0x7f657c /* "  resources '%s'(%d) num references %d\n" */;

int32_t close(Storage* s) { return port::virtual_call<int32_t>(s, Storage::Close); }
void seek(Storage* s, uint32_t place) { port::virtual_call<void>(s, Storage::Seek, 0u, place, 0u); }
void read(Storage* s, void* to, uint32_t bytes) { port::virtual_call<void>(s, Storage::Read, to, bytes, 0u); }
// A callback of the program hears how far a package has come.
template <class... A> void tell(void* callback, A... args) {
    if (callback) port::virtual_call<void>(callback, 0, args...);
}
void destroy_names(Map<String, uint32_t>* names) {
    if (names->root) release_subtree(names->root.get());
    names->root = {};
}
} // namespace

void Guid::read(const char* text) {
    for (uint8_t& b : bytes) b = 0;
    uint32_t digits = 0;
    for (; *text; ++text) {
        const char c = *text;
        if (c == '{' || c == '}' || c == '-') continue;
        const int value = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (value >= 0) bytes[15 - digits / 2] |= uint8_t(value << (digits & 1 ? 0 : 4));
        ++digits;
    }
}

// ---- resources
Resource* Resource::construct() {
    table = kTable;
    users = 0;
    number = -1;
    package = {};
    parts = {};
    parts_bytes = 0;
    kind = 0;
    return this;
}
void Resource::destruct() {
    package = {};
    parts = {};
    parts_bytes = 0;
    table = kInterfaceTable;
}
int32_t Resource::set(Package* of, int32_t at, ResourceParts* block, uint32_t bytes, uint16_t of_kind) {
    if (package) return 0;
    number = at;
    parts = zge::ptr_to(block);
    kind = of_kind;
    ++users;
    package = zge::ptr_to(of);
    parts_bytes = bytes;
    return 1;
}
void Resource::add_user() {
    port::virtual_call<void>(package.get(), Package::AddUser);
    ++users;
}
uint32_t Resource::remove_user() {
    if (!users) return 0;
    if (!--users) {
        if (kind) runtime()->remove_resource(this);
        destruct();
        release(this, kResourceAtEnd);
        return 0;
    }
    if (package) port::virtual_call<void>(package.get(), Package::RemoveUser);
    return users;
}
int32_t Resource::leave(Package*) {
    const int32_t alone = users == 1;
    package = {};
    port::virtual_call<void>(this, RemoveUser);
    return alone;
}
void* Resource::part(uint32_t at) const {
    if (!package || !parts || at >= parts->count) return nullptr;
    return port::virtual_call<void*>(package.get(), Package::ResourceOf, parts->numbers[at]);
}

// ---- packages
Package* make_package() {
    auto* const p = static_cast<Package*>(take(sizeof(Package), kNewPackage));
    return p ? p->construct() : nullptr;
}
Package* Package::construct() {
    table = kTable;
    blocks = {};
    for (uint32_t& word : guid) word = 0;
    storage = {};
    header = {};
    resources = {};
    names = {kNamesTable, {}};
    users = 1;
    return this;
}
void Package::destruct() {
    table = kTable;
    unload();
    names.table = kNamesTable;
    destroy_names(&names);
    blocks.destroy();
    table = kInterfaceTable;
}
int32_t Package::remove_user() {
    if (--users) return users;
    destruct();
    release(this, kPackageAtEnd);
    return 0;
}

void Package::unload() {
    port::virtual_call<void>(this, ForgetNames);
    for (uint32_t i = 0; i < header->resource_count; ++i) {
        Resource* const r = resources.get()[i].get();
        if (!r) continue;
        if (port::virtual_call<Package*>(r, Resource::Owner) == this) {
            if (!r->leave(this)) {
                const uint32_t others = r->users;
                log_message(Log::Error, guest::ptr<const char>(kLeakedResource), r, i, others, this);
            }
        } else {
            port::virtual_call<void>(r, Resource::RemoveUser);
        }
    }
    release(resources.get(), kOldResources);
    resources = {};
    for (auto* b = blocks.first.get(); b; b = b->next.get())
        port::virtual_call<void>(b->value.allocator.get(), ResourceAllocator::Release, b->value.data.get(), guest::ptr<const char>(kOldBlock.file), kOldBlock.line);
    blocks.destroy();
    release(header.get(), kHeaderAtEnd);
    header = {};
    port::virtual_call<void>(storage.get(), Storage::RemoveUser);
    storage = {};
}

void Package::read_header() {
    if (header) release(header.get(), kOldHeader);
    port::Temporary<uint32_t> size;
    read(storage.get(), &*size, 4);
    header = {guest::to_guest(take(*size, kNewHeader))};
    header->bytes = *size;
    read(storage.get(), reinterpret_cast<uint8_t*>(header.get()) + 4, *size - 4);
}

void Package::load_block(const PackageEntry* table_entry, const PackageEntry* block) {
    auto* const listed = static_cast<ResourceTable*>(take(table_entry->bytes, kNewTable));
    const uint32_t alignment = block->type == PackageEntry::Block ? block->alignment : 0;
    ResourceAllocator* allocator = package_manager()->allocator_of(block->allocator);
    if (!allocator) allocator = reinterpret_cast<ResourceAllocator*>(memory());
    void* const data = alignment <= 4
        ? port::virtual_call<void*>(allocator, ResourceAllocator::Take, block->bytes, 4u, guest::ptr<const char>(kNewBlock.file), kNewBlock.line)
        : port::virtual_call<void*>(allocator, ResourceAllocator::Take, block->bytes, alignment, guest::ptr<const char>(kNewAlignedBlock.file), kNewAlignedBlock.line);
    const PackageBlock taken{{guest::to_guest(data)}, zge::ptr_to(allocator)};
    Ptr<ValueList<PackageBlock>::Node> made{};
    blocks.push_back(&made, &taken);
    seek(storage.get(), block->offset);
    read(storage.get(), data, block->bytes);
    seek(storage.get(), table_entry->offset);
    read(storage.get(), listed, table_entry->bytes);
    for (uint32_t i = 0; i < listed->count; ++i) {
        const ResourceEntry& e = listed->entries[i];
        auto* r = static_cast<Resource*>(take(sizeof(Resource), kNewResource));
        r->construct();
        auto* const parts = reinterpret_cast<ResourceParts*>(static_cast<uint8_t*>(data) + e.begin);
        if (!r->set(this, int32_t(i), parts, e.end - e.begin, e.kind) || (e.kind && runtime()->add_resource(r) != 1)) {
            port::virtual_call<void>(r, Resource::RemoveUser);
            r = nullptr;
        }
        resources.get()[listed->first + i] = zge::ptr_to(r);
    }
    release(listed, kTableDone);
}

int32_t Package::open(Storage* from, void* callback) {
    if (storage || !from) return 0;
    storage = zge::ptr_to(from);
    port::virtual_call<void>(from, Storage::AddUser);
    read_header();
    if (!header) {
        tell(callback, this, 0u);
        return 0;
    }
    resources = {guest::to_guest(take(header->resource_count * 4, kNewResources))};
    for (uint32_t i = 0; i < header->resource_count * 4; ++i) reinterpret_cast<uint8_t*>(resources.get())[i] = 0;
    {
        Guid read_guid;
        read_guid.read(header->guid);
        std::memcpy(guid, &read_guid, sizeof guid);
    }
    tell(callback, this, 0u);
    for (uint32_t i = 0; i < header->entry_count; ++i) {
        const PackageEntry& block = header->entries[i];
        if (block.type != PackageEntry::Block) continue;
        if (!block.bytes || block.table >= header->entry_count) continue;
        const PackageEntry& listed = header->entries[block.table];
        if (listed.type == PackageEntry::ResourceTable) load_block(&listed, &block);
    }
    tell(callback, this, 1u);
    return close(storage.get());
}

int32_t Package::load_imports_of(const PackageEntry* entry) {
    auto* const imports = static_cast<ImportTable*>(take(entry->bytes, kNewImports));
    port::virtual_call<void>(storage.get(), Storage::Open, 0u);
    seek(storage.get(), entry->offset);
    read(storage.get(), imports, entry->bytes);
    int32_t all = 1;
    for (uint32_t i = 0; i < imports->count; ++i) {
        const auto slot = [&]() -> Ptr<Resource>& { return resources.get()[imports->first + i]; };
        if (slot() && !port::virtual_call<Package*>(slot().get(), Resource::Owner)) {
            port::virtual_call<void>(slot().get(), Resource::RemoveUser);
            slot() = {};
        }
        if (!slot()) {
            PackageManager* const manager = port::virtual_call<PackageManager*>(this, Manager);
            const char* const name = i < imports->count ? reinterpret_cast<const char*>(imports) + imports->names[i] : nullptr;
            slot() = {guest::to_guest(port::virtual_call<void*>(manager, PackageManager::FindResource, name))};
        }
        if (!slot()) all = 0;
    }
    release(imports, kOldImports);
    close(storage.get());
    return all;
}

void Package::load_exports_of(const PackageEntry* entry) {
    auto* const exports = static_cast<ExportTable*>(take(entry->bytes, kNewExports));
    seek(storage.get(), entry->offset);
    read(storage.get(), exports, entry->bytes);
    for (uint32_t i = 0; i < exports->count; ++i) {
        String name{};
        name.assign(reinterpret_cast<const char*>(exports) + exports->names[i].text);
        const uint32_t resource_number = exports->names[i].number;
        *entry_of(&names, name) = resource_number;
        name.destroy();
    }
    release(exports, kOldExports);
}

int32_t Package::load_imports() {
    if (!header) return 0;
    int32_t all = 1;
    for (uint32_t i = 0; i < header->entry_count; ++i)
        if (const PackageEntry& e = header->entries[i]; e.type == PackageEntry::Imports && !load_imports_of(&e)) all = 0;
    return all;
}

int32_t Package::link(void* callback) {
    if (!header) {
        tell(callback, this, 0u, 0u);
        return 0;
    }
    if (names.root) {
        tell(callback, this, 0u, 1u);
        return 1;
    }
    if (port::virtual_call<int32_t>(storage.get(), Storage::Open, 0u) != 1) {
        tell(callback, this, 0u, 0u);
        return 0;
    }
    for (uint32_t i = 0; i < header->entry_count; ++i)
        if (const PackageEntry& e = header->entries[i]; e.type == PackageEntry::Exports) load_exports_of(&e);
    tell(callback, this, 0u, 1u);
    return close(storage.get());
}

Resource* Package::resource(uint32_t at) {
    if (at >= header->resource_count) return nullptr;
    port::virtual_call<void>(resources.get()[at].get(), Resource::AddUser);
    return resources.get()[at].get();
}

int32_t Package::find_name(const char* name, uint32_t* resource_number) {
    String wanted{};
    wanted.assign(name);
    const auto* const n = search_name(names.root.get(), wanted.text.get());
    wanted.destroy();
    if (!n) return 0;
    *resource_number = n->value;
    return 1;
}

int32_t Package::forget_names() {
    destroy_names(&names);
    return 1;
}

// ---- the package manager
void destroy_map(Map<uint16_t, Ptr<ResourceAllocator>>* map) {
    map->table = PackageManager::kAllocatorsTable;
    if (map->root) release_subtree(map->root.get());
    map->root = {};
}

PackageManager* make_package_manager() {
    auto* const m = static_cast<PackageManager*>(take(sizeof(PackageManager), kNewManager));
    if (m) {
        m->table = PackageManager::kTable;
        m->packages = {PackageManager::kPackagesTable, {}};
        m->schemes = {PackageManager::kSchemesTable, {}};
        m->allocators = {PackageManager::kAllocatorsTable, {}};
        m->host = {};
    }
    register_singleton(m, kDestroyManager);
    return m;
}
PackageManager* package_manager() {
    if (!package_manager_instance()) package_manager_instance() = zge::ptr_to(make_package_manager());
    return package_manager_instance().get();
}

void PackageManager::destruct() {
    table = kTable;
    if (packages.root && subtree_size(packages.root.get())) {
        log_message(Log::Error, guest::ptr<const char>(kLeakedPackages), subtree_size(packages.root.get()));
    }
    destroy_map(&allocators);
    schemes.table = kSchemesTable;
    if (schemes.root) release_subtree(schemes.root.get());
    schemes.root = {};
    packages.table = kPackagesTable;
    if (packages.root) release_subtree(packages.root.get());
    packages.root = {};
    table = kInterfaceTable;
}

void destroy_package_manager(PackageManager* m) {
    package_manager_instance() = {};
    m->destruct();
    release(m, kManagerAtEnd);
}

int32_t PackageManager::load(const char* path, Ptr<Package>* made, void* callback) {
    {
        String wanted{};
        wanted.assign(path);
        const bool there = search_name(packages.root.get(), wanted.text.get()) != nullptr;
        wanted.destroy();
        if (there) return 0;
    }
    struct Scheme { char text[0x40]; };
    struct Rest { char text[0x400]; };
    port::Temporary<Scheme> scheme;                         // "file" and zeros
    port::Temporary<Rest> rest;
    std::memcpy(scheme->text, "file", 5);
    const char* const colon = std::strchr(path, ':');
    if (colon && !std::strncmp(colon, "://", 3)) {
        std::strncpy(scheme->text, path, uint32_t(colon - path));
        std::strcpy(rest->text, colon + 3);
    } else {
        std::strcpy(rest->text, path);
    }
    if (host && port::virtual_call<int32_t>(host.get(), PackageHost::Resolve, &scheme->text[0], 0x40u, &rest->text[0], 0x400u) != 1) return 0;
    String of_scheme{};
    of_scheme.assign(scheme->text);
    const auto* const factory = search_name(schemes.root.get(), of_scheme.text.get());
    of_scheme.destroy();
    if (!factory) return 0;
    if (port::virtual_call<int32_t>(factory->value.get(), PackageFactory::Create, &rest->text[0], made, callback) != 1) return 0;
    port::virtual_call<void>(made->get(), Package::AddUser);
    String key{};
    key.assign(path);
    *entry_of(&packages, key) = *made;
    key.destroy();
    return 1;
}

Package* PackageManager::find(const char* path) {
    String wanted{};
    wanted.assign(path);
    const auto* const n = search_name(packages.root.get(), wanted.text.get());
    wanted.destroy();
    if (!n) return nullptr;
    port::virtual_call<void>(n->value.get(), Package::AddUser);
    return n->value.get();
}

int32_t PackageManager::forget_unused() {
    auto* n = leftmost(packages.root.get());
    while (n) {
        Ptr<decltype(packages)::Node> next = zge::ptr_to(n);
        step(&next);
        if (!port::virtual_call<int32_t>(n->value.get(), Package::RemoveUser)) {
            const Ptr<decltype(packages)::Node> at = zge::ptr_to(n);
            erase_node(&packages.root, &at);
        } else {
            port::virtual_call<void>(n->value.get(), Package::AddUser);
        }
        n = next.get();
    }
    return 1;
}

void PackageManager::print() {
    for (Ptr<decltype(packages)::Node> n = zge::ptr_to(leftmost(packages.root.get())); n; step(&n)) port::virtual_call<void>(n->value.get(), Package::Print);
}

void* PackageManager::find_resource(const char* name) {
    port::Temporary<uint32_t> number;
    for (Ptr<decltype(packages)::Node> n = zge::ptr_to(leftmost(packages.root.get())); n; step(&n)) {
        *number = 0;
        if (port::virtual_call<int32_t>(n->value.get(), Package::FindName, name, &*number) == 1)
            return port::virtual_call<void*>(n->value.get(), Package::ResourceOf, *number);
    }
    return nullptr;
}

int32_t PackageManager::finish() {
    for (Ptr<decltype(packages)::Node> n = zge::ptr_to(leftmost(packages.root.get())); n; step(&n)) port::virtual_call<void>(n->value.get(), Package::Link, 0u);
    int32_t all = 1;
    for (Ptr<decltype(packages)::Node> n = zge::ptr_to(leftmost(packages.root.get())); n; step(&n))
        if (port::virtual_call<int32_t>(n->value.get(), Package::LoadImports) != 1) all = 0;
    for (Ptr<decltype(packages)::Node> n = zge::ptr_to(leftmost(packages.root.get())); n; step(&n)) port::virtual_call<void>(n->value.get(), Package::ForgetNames);
    return all;
}

int32_t PackageManager::add_scheme(const char* name, PackageFactory* factory) {
    {
        String wanted{};
        wanted.assign(name);
        const bool there = search_name(schemes.root.get(), wanted.text.get()) != nullptr;
        wanted.destroy();
        if (there) return 0;
    }
    String key{};
    key.assign(name);
    *entry_of(&schemes, key) = zge::ptr_to(factory);
    key.destroy();
    return 1;
}

ResourceAllocator* PackageManager::allocator_of(uint16_t number) const {
    const auto* const n = allocators.find(number);
    return n ? n->value.get() : nullptr;
}

int32_t PackageManager::set_allocator(uint16_t number, ResourceAllocator* allocator) {
    if (allocators.find(number)) return 0;
    *entry_of(&allocators, number) = zge::ptr_to(allocator);
    return 1;
}

// ---- what the library destroys when it ends
namespace {
ValueList<Singleton>& singletons() { return guest::ref<ValueList<Singleton>>(0x9b47d0); }
} // namespace

void register_singleton(void* object, addr destroy) {
    const Singleton s{guest::to_guest(object), destroy};
    Ptr<ValueList<Singleton>::Node> made{};
    singletons().push_back(&made, &s);
}

void destroy_singletons() {
    while (singletons().first) {                            // the last one first
        auto* const n = singletons().last.get();
        const Singleton s = n->value;
        (n->next ? n->next->previous : singletons().last) = n->previous;
        (n->previous ? n->previous->next : singletons().first) = n->next;
        release(n, kOldObject);
        port::Original<void(addr)>::call(s.destroy, port::Convention::Cdecl, s.object);
    }
}

int32_t Package::release_borrowed() {
    if (!header) return 0;
    for (uint32_t i = 0; i < header->resource_count; ++i) {
        Resource* const r = resources.get()[i].get();
        if (!r || port::virtual_call<Package*>(r, Resource::Owner) == this) continue;
        port::virtual_call<void>(r, Resource::RemoveUser);
        resources.get()[i] = {};
    }
    return 1;
}

int32_t PackageManager::release_borrowed() {
    int32_t all = 1;
    for (Ptr<decltype(packages)::Node> n = zge::ptr_to(leftmost(packages.root.get())); n; step(&n))
        if (port::virtual_call<int32_t>(n->value.get(), Package::ReleaseBorrowed) != 1) all = 0;
    return all;
}

void Package::print() {
    port::virtual_call<void>(this, Package::Link, 0u);
    using Node = decltype(names)::Node;
    port::Temporary<String> name;                            // the name of resource 0, if it is exported
    *name = {};
    for (Ptr<Node> n = zge::ptr_to(leftmost(names.root.get())); n; step(&n))
        if (n->value == 0) {
            name->assign(n->key.c_str());
            break;
        }
    const uint32_t count = names.root ? subtree_size(names.root.get()) : 0;
    if (name->text && *name->text.get() != '\0') log_message(Log::Print, guest::ptr<const char>(kPrintNamed), name->c_str(), count, users);
    else log_message(Log::Print, guest::ptr<const char>(kPrintUnnamed), this, count, users);
    for (Ptr<Node> n = zge::ptr_to(leftmost(names.root.get())); n; step(&n)) {
        const Resource* const r = resources.get()[n->value].get();
        if (r && r->users != 0) log_message(Log::Print, guest::ptr<const char>(kPrintResource), n->key.c_str(), n->value, r->users);
    }
    port::virtual_call<void>(this, Package::ForgetNames);
    name->destroy();
}
} // namespace xmn::sidecar
