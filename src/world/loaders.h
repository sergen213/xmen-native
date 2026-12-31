#pragma once
// Files under assets/levelsload tell what a level needs: <Load file= loader=> gives a file to the loader of that name.
#include "world/original.h"
#include "zge/containers.h"
#include "zge/xml.h"
#include "zge/xml_loader.h"

namespace xmn::world {
struct Loader {                                            // "Loader": knows what to do with a file
    enum : uint32_t { IsKnown = 1 };
    addr table;
    zge::Link link;
    uint32_t name, flags;

    static Loader* construct(Loader*, uint32_t name, uint32_t joins);
    static void destruct(Loader*);
    static Loader* destroy(Loader*, uint32_t with_memory);
    static uint8_t load_default(Loader*, const char* path, uint32_t bytes); // as XML
    static Loader* destroy_default(Loader*, uint32_t with_memory); // LoaderLoader: the file is such a list itself
    uint8_t load(const char* path, void* context) { return port::virtual_call<uint8_t>(this, 1, path, context); }
};
static_assert(sizeof(Loader) == 0x14);
struct LoaderManager : zge::XmlScope {
    zge::List loaders;

    static LoaderManager* create();                        // the only one
    static void end();
    static LoaderManager* destroy(LoaderManager*, uint32_t with_memory);
    static void join(LoaderManager*, Loader*);
    static void leave(LoaderManager*, Loader*);
    static void leave_all(LoaderManager*);
    static uint8_t load(LoaderManager*, const char* path, uint32_t, uint32_t); // true if there is no such file
    static uint8_t read(LoaderManager*, zge::XmlDocument*, void* target, uint32_t context);
    Loader* find(uint32_t name);
};
static_assert(sizeof(LoaderManager) == 0x20);
struct LoadScope : zge::XmlScope {                         // for elements inside of <Loads>
    static LoadScope* destroy(LoadScope*, uint32_t with_memory);
    Ptr<LoaderManager> manager;
    static uint8_t read(LoadScope*, zge::XmlDocument*, void* target, void* context);
    static uint8_t read_upgrade(LoadScope*, zge::XmlDocument*, void* target, void* context); // the file depends on what the hero has learnt
};
addr allocate_scope(uint32_t bytes);
} // namespace xmn::world
