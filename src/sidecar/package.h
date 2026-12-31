#pragma once
// Packages: the files with the pictures of the front end ("SidecarSDK::CPackageManager", "CStoragePackage", "CResource"). A package holds
// blocks of data with resources in them, gives some of them names, and takes others from packages that were loaded before.
#include "sidecar/containers.h"

namespace xmn::sidecar {
struct Package;
struct Resource;

struct Guid {                                               // of behavior factories and of packages; the library compares the bytes
    uint8_t bytes[16];
    void read(const char* text);                            // "{834F4F07-...}": two digits to a byte, the last byte first
    auto operator<=>(const Guid&) const = default;          // byte by byte
};

struct Storage {                                            // "IStorage": a file; the program brings one ("CZgeSidecarStorage")
    enum Function : uint32_t { Close = 0, Open = 1, Seek = 2, Read = 3, AddUser = 7, RemoveUser = 8 }; // Seek(0, place, 0), Read(to, bytes, 0)
    addr table;
};
struct PackageFactory {                                     // "IStoragePackage::Factory" or the program's: makes a package from a path
    enum Function : uint32_t { Create = 0 };                // Create(path, package, when_done)
    addr table;
};
struct PackageHost {                                        // of the program: splits or replaces paths
    enum Function : uint32_t { Resolve = 0 };               // Resolve(scheme, room, path, room)
    addr table;
};
struct ResourceAllocator {                                  // of the program, for blocks of one kind (textures)
    enum Function : uint32_t { Take = 0, Resize = 1, Release = 2 };
    addr table;
};

// The table of places of a resource's block: which resources of the package it is made of.
struct ResourceParts { uint32_t count; uint32_t numbers[1]; };

struct Resource {
    enum Function : uint32_t { AddUser = 0, RemoveUser = 1, Part = 2, PartCount = 3, Owner = 4, Kind = 5, Data = 6 };
    static constexpr addr kTable = 0x7f6d98, kInterfaceTable = 0x7f6d7c;
    addr table;
    uint32_t users;
    int32_t number;                                         // in the package
    Ptr<Package> package;
    Ptr<ResourceParts> parts;                               // the start of the block
    uint32_t parts_bytes;                                   // the data follows
    uint16_t kind, unused_1a;

    Resource* construct();
    void destruct();                                        // forgets the package and the block
    int32_t set(Package*, int32_t at, ResourceParts*, uint32_t bytes, uint16_t of_kind); // once; 0 if it has a package
    void add_user();
    uint32_t remove_user();                                 // the users that are left; the last one frees it
    int32_t leave(Package*);                                // the package gives its own use back; 0 if others hold it
    void* part(uint32_t at) const;                          // a resource that this one is made of
    uint32_t part_count() const { return parts ? parts->count : 0; }
    Package* owner() const { return package.get(); }
    uint16_t kind_number() const { return kind; }
    uint8_t* data() const { return parts ? reinterpret_cast<uint8_t*>(parts.get()) + parts_bytes : nullptr; }
};
static_assert(sizeof(Resource) == 0x1c);

// The file of a package: a header of its own size with a list of blocks.
struct PackageEntry {
    enum Type : uint16_t { Block = 0, ResourceTable = 1, Exports = 2, Imports = 3 };
    uint32_t offset, bytes;                                 // in the file
    uint16_t type;
    uint16_t allocator;                                     // which ResourceAllocator takes the block; none with its number: the memory manager
    uint16_t table;                                         // of a Block: the entry with its ResourceTable
    uint16_t alignment;                                     // of a Block
};
struct PackageHeader {
    uint32_t bytes;                                         // of the header
    char guid[0x10];                                        // the text of a GUID begins here and runs to resource_count
    uint32_t resource_count;                                // 0x14
    uint32_t entry_count;
    PackageEntry entries[1];                                // entry_count of them
};
static_assert(sizeof(PackageEntry) == 0x10 && offsetof(PackageHeader, resource_count) == 0x14 && offsetof(PackageHeader, entries) == 0x1c);
struct ResourceEntry { uint32_t begin, end; uint32_t unused_8; uint16_t kind, unused_e; }; // in a ResourceTable, places in the block
struct ResourceTable { uint32_t unused_0, first, count; ResourceEntry entries[1]; };
struct ExportTable { uint32_t count; struct Name { uint32_t number, text; } names[1]; };   // text: its place in the table
struct ImportTable { uint32_t first, count; uint32_t names[1]; };                          // names: places of the texts in the table

struct PackageBlock {                                       // memory of a loaded block, and who frees it
    Ptr<uint8_t> data;
    Ptr<ResourceAllocator> allocator;
};

struct Package {                                            // "CStoragePackage"
    enum Function : uint32_t { Id = 0, Manager = 1, ResourceOf = 2, FindName = 3, Link = 4, ForgetNames = 5, LoadImports = 6, ReleaseBorrowed = 7, AddUser = 8, RemoveUser = 9, Print = 10, Open = 11 };
    static constexpr addr kTable = 0x7f65d4, kInterfaceTable = 0x7f65a4, kNamesTable = 0x7f65d0;
    addr table;
    ValueList<PackageBlock> blocks;
    uint32_t guid[4];
    Ptr<Storage> storage;
    Ptr<PackageHeader> header;
    Ptr<Ptr<Resource>> resources;                           // header->resource_count places
    Map<String, uint32_t> names;                            // of exported resources
    int32_t users;

    Package* construct();
    void destruct();
    void unload();
    void read_header();
    void load_block(const PackageEntry* table_entry, const PackageEntry* block);
    int32_t load_imports_of(const PackageEntry*);           // 0 if a name is found nowhere
    void load_exports_of(const PackageEntry*);
    // A callback hears of the start and the end: notify(package, step).
    int32_t open(Storage*, void* callback);
    int32_t link(void* callback);                           // reads the names, if it has not
    int32_t load_imports();
    Resource* resource(uint32_t at);                        // counts a user
    int32_t find_name(const char* name, uint32_t* number);
    int32_t forget_names();
    int32_t release_borrowed();                             // gives back the resources that belong to other packages; 0 if nothing is loaded
    void print();                                           // the name, the exported resources that are in use, to the log
    uint32_t* id() { return guid; }
    void add_user() { ++users; }
    int32_t remove_user();
};
static_assert(sizeof(Package) == 0x34 && offsetof(Package, storage) == 0x1c && offsetof(Package, names) == 0x28);
Package* make_package();                                    // one that nothing is opened in yet, or 0

struct PackageManager {
    enum Function : uint32_t { Load = 0, Find = 1, ForgetUnused = 2, Print = 3, FindResource = 4, Finish = 5, ReleaseBorrowed = 6, AddScheme = 7, SetHost = 8, SetAllocator = 9 };
    static constexpr addr kTable = 0x7f6288, kInterfaceTable = 0x7f6830, kPackagesTable = 0x7f627c, kSchemesTable = 0x7f6280, kAllocatorsTable = 0x7f6284;
    addr table;
    Map<String, Ptr<Package>> packages;                     // by path
    Map<String, Ptr<PackageFactory>> schemes;               // "file://..."
    Map<uint16_t, Ptr<ResourceAllocator>> allocators;
    Ptr<PackageHost> host;

    void destruct();
    int32_t load(const char* path, Ptr<Package>* made, void* callback);
    Package* find(const char* path);                        // counts a user
    int32_t forget_unused();
    void print();
    int32_t release_borrowed();                             // of every package; 0 if one has nothing loaded
    void* find_resource(const char* name);                  // in any package; counts a user
    int32_t finish();                                       // links all and loads their imports
    int32_t add_scheme(const char* name, PackageFactory*);
    int32_t set_host(PackageHost* of) { host = zge::ptr_to(of); return 1; }
    ResourceAllocator* allocator_of(uint16_t number) const;
    int32_t set_allocator(uint16_t number, ResourceAllocator*);
};
static_assert(sizeof(PackageManager) == 0x20 && offsetof(PackageManager, host) == 0x1c);
inline Ptr<PackageManager>& package_manager_instance() { return guest::ref<Ptr<PackageManager>>(0x9b47c8); }
PackageManager* package_manager();                          // made when it is asked for the first time
PackageManager* make_package_manager();
void destroy_package_manager(PackageManager*);
void destroy_map(Map<uint16_t, Ptr<ResourceAllocator>>*);

// The destructors that the library runs when it ends ("SidecarSDK::RegisterSingleton").
struct Singleton { addr object, destroy; };
void register_singleton(void* object, addr destroy);
void destroy_singletons();
} // namespace xmn::sidecar
