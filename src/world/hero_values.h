#pragma once
// Numbers of the heroes that last for the whole game, by name: points and the grade of every improvement ("GameVariable").
#include "world/base.h"

namespace xmn::world {
struct HeroValue {
    static constexpr addr kPool = 0x8d997c, kTable = 0x7cfb4c, kBaseTable = 0x7cfb38;
    addr table;
    uint32_t name;
    int32_t value;
    static HeroValue* release(HeroValue*, uint32_t how);
    static HeroValue* release_base(HeroValue*, uint32_t how); // of the class below it, which has a pool of its own
};
struct HeroValues {
    static constexpr uint32_t kMost = 1024;
    static constexpr addr kTable = 0x7cfb44;
    addr table;
    int32_t count;
    Ptr<HeroValue> all[kMost];
    static HeroValues* construct(HeroValues*);
    static void destruct(HeroValues*);
    static void clear(HeroValues*);
    static HeroValue* find(HeroValues*, uint32_t name);
    static HeroValue* add(HeroValues*, const char* name, int32_t value);
    static HeroValues* destroy(HeroValues*, uint32_t how);
};
static_assert(sizeof(HeroValues) == 0x1008);
int32_t* hero_value(const char* name);                     // makes it when it is new
void start_hero_values();                                  // everything 0
void end_hero_values();

// The files that a figure needs ("xmenCatalog").
struct Catalog;
struct CatalogFile {                                       // "xmenCatalogAnimLibItem": a library of animations
    enum Slot : uint32_t { Destroy, Unknown1, IsLoaded, IsDone, State, Release };
    enum StateValue : int32_t { Failed = -2, Loading = 1, Held = 2, Loaded = 3 };
    static constexpr addr kTable = 0x7cf9ac, kBaseTable = 0x7cf980;
    struct Entry { uint32_t name; char path[0x80]; addr when_loaded; uint32_t context; }; // of the definition of a figure
    addr table;
    uint32_t name;
    int32_t state;
    Ptr<Catalog> catalog;
    uint32_t library;                                      // of the engine; 0 if it could not be opened
    addr when_loaded;                                      // when_loaded(library, context)
    uint32_t context;

    static uint32_t is_loaded(CatalogFile*);
    static uint32_t is_done(CatalogFile*);                 // loaded or failed
    static uint32_t library_of(const CatalogFile*);        // slot 6
    static CatalogFile* destroy_base(CatalogFile*, uint32_t how); // slot 0 of "xmenCatalogItem", which holds nothing
    static void release(CatalogFile*);
    static CatalogFile* destroy(CatalogFile*, uint32_t how);
    static void opened(uint32_t library, CatalogFile*);
};
static_assert(sizeof(CatalogFile) == 0x1c && sizeof(CatalogFile::Entry) == 0x8c);
struct Catalog {
    static constexpr addr kTable = 0x7cf9d8;
    static constexpr uint32_t kOwnRoom = 8, kForeignRoom = 0x80000000, kRoomMask = 0x3fffffff;
    addr table;
    Ptr<Ptr<CatalogFile>> items;
    int32_t count;
    uint32_t room;                                         // with kForeignRoom: not from the memory of the physics
    Ptr<CatalogFile> own[kOwnRoom];
    addr when_read, context;                               // when_read(catalog, context), once
    static Catalog* construct(Catalog*, addr when_read, addr context);
    static void destruct(Catalog*);
    static Catalog* destroy(Catalog*, uint32_t how);
    static void add(Catalog*, const CatalogFile::Entry*);  // opens the library and tells it
    static uint8_t is_done(Catalog*);                      // all of its files are
};
static_assert(sizeof(Catalog) == 0x38);
void forget_files_that_load();
} // namespace xmn::world
