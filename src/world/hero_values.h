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
};
static_assert(sizeof(HeroValues) == 0x1008);
int32_t* hero_value(const char* name);                     // makes it when it is new
void start_hero_values();                                  // everything 0
void end_hero_values();

// The files that a figure needs ("xmenCatalog").
struct Library;
struct Catalog {
    static constexpr addr kTable = 0x7cf9d8;
    static constexpr uint32_t kOwnRoom = 8, kForeignRoom = 0x80000000, kRoomMask = 0x3fffffff;
    addr table;
    Ptr<Ptr<Library>> items;
    int32_t count;
    uint32_t room;                                         // with kForeignRoom: not from the memory of the physics
    Ptr<Library> own[kOwnRoom];
    addr when_read, context;                               // when_read(catalog, context), once
    static Catalog* construct(Catalog*, addr when_read, addr context);
    static void destruct(Catalog*);
};
static_assert(sizeof(Catalog) == 0x38);
void forget_files_that_load();
} // namespace xmn::world
