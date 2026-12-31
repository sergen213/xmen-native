#pragma once
// Makes enemies or mobiles at the points of the level that belong to it (xmenSpawnManager; xmenAISpawn and xmenMobSpawn).
#include "world/hero_values.h"
#include "world/ai_entity.h"
#include "zge/containers.h"
#include "zge/entity.h"

namespace xmn::world {
struct Mobile;
struct SpawnOrder {                                        // one new one
    uint32_t flags;                                        // 1: of the point or of all
    addr properties;                                       // of the spawner
    Ptr<zge::SceneObject> point;
    addr model, mesh;
    uint32_t unknown_14[3];
    Matrix axes;                                           // of the point
    uint32_t path, target, way;                            // names; from the point, else from the spawner
    char name[0x40];
};
static_assert(offsetof(SpawnOrder, axes) == 0x20 && offsetof(SpawnOrder, name) == 0x6c);
struct Spawner {
    enum Slot : uint32_t {
        Properties = 11, ChoosePoint = 18, NextPoint, RandomPoint, Update, HasRoom, MayUse, ShowPoint, Show, Prepare, Joined, SetUp, MaySpawn, IsDone, Most, Spawned, Total, HasNoLimit,
        CountLiving, Start, Spawn, SpawnAt, Reset, RemoveAll, EnablePoint, DisablePoint, TellListeners = 46, SetChecksRoom, Create, Load, ClassName, Figure, MostOfAll, LivingOfAll, OneMore, OneLess, NoneLeft
    };
    enum Failure : int32_t { Disabled = -1, TooMany = -5, NoPoint = -6 };
    struct Point { Ptr<zge::SceneObject> object; uint32_t name, uses, enabled; };
    struct Listener { addr object; uint32_t value; };
    static constexpr uint32_t kPoints = 16;

    addr table;
    uint8_t unknown_04[0x28 - 4];
    addr watcher;                                          // object inside it: hears when one of its own is gone
    uint32_t total, spawned;
    uint32_t enabled, starts_again, has_no_limit, checks_room; // starts_again: when the hero dies
    float since;
    uint32_t least;                                        // that live at once; made without delay
    float interval;                                        // seconds
    uint32_t most, at_once, at_start;
    Listener listeners[10];
    uint32_t listener_count;
    Ptr<zge::SceneObject> figure;                          // b0: what is copied
    char name[0x1c];
    uint32_t starts_with_update, unknown_d4[3];
    Vec place, rotation;                                   // e0: instead of a point
    uint32_t has_place;
    Point points[kPoints];
    uint32_t point_count;
    Ptr<addr> members;                                     // hkArray
    int32_t member_count;
    uint32_t member_room, last_point, unknown_218[2];
    addr definition;                                       // AIDefinition or MobileDefinition

    template <class R, class... A> R call(uint32_t slot, A... args) { return port::virtual_call<R>(this, slot, args...); }
    bool may_spawn() { return call<bool>(MaySpawn); }
    zge::Entity* entity() { return static_cast<zge::Entity*>(static_cast<void*>(this)); }

    static Spawner* construct(Spawner*, const char* name, const void* source);
    static void destruct(Spawner*);
    static void enable_all_points(Spawner*, uint32_t on);
    // virtual
    static zge::SceneObject* choose_point(Spawner*);
    static zge::SceneObject* next_point(Spawner*);
    static zge::SceneObject* random_point(Spawner*);
    static void update(Spawner*, float dt);
    static int has_room(Spawner*, zge::SceneObject* point);
    static int may_use(Spawner*, const Point*);
    static void show_point(Spawner*, zge::SceneObject* point); // starts the effect of a point
    static void show(Spawner*);
    static int prepare(Spawner*, SpawnOrder*);
    static void joined(Spawner*, const SpawnOrder*, addr member);
    static void set_up(Spawner*);                          // the level is there
    static bool may_spawn_now(Spawner*);
    static bool is_done(Spawner*);
    static uint32_t get_total(Spawner*);
    static uint32_t get_spawned(Spawner*);
    static uint32_t get_most(Spawner*);
    static int count_living(Spawner*);
    static void start(Spawner*);
    static void remove_mobiles(Spawner*);                  // RemoveAll of xmenMobSpawn
    static int spawn(Spawner*);
    static void spawn_at(Spawner*, const Vec* place, const Vec* rotation);
    static void reset(Spawner*);
    static void enable_point(Spawner*, uint32_t name);
    static void disable_point(Spawner*, uint32_t name);
    static void add_listener(Spawner*, addr, uint32_t value);
    static void remove_listener(Spawner*, addr);
    static void tell_listeners(Spawner*, addr member);
    static void set_checks_room(Spawner*, uint32_t);
    static int message(Spawner*, uint32_t name, void* data);
    static void member_gone(addr watcher, addr member);
};
static_assert(sizeof(Spawner) == 0x224 && offsetof(Spawner, listeners) == 0x5c && offsetof(Spawner, figure) == 0xb0 && offsetof(Spawner, starts_with_update) == 0xd0);
static_assert(offsetof(Spawner, points) == 0x104 && offsetof(Spawner, member_count) == 0x20c && offsetof(Spawner, definition) == 0x220);
void enable_spawner(Spawner*, uint32_t on);                // starts it at the first time
int add_spawn_point(zge::SceneObject*, void* spawner);     // 0: there are too many

// The figures come from a pack; reading goes on beside the game.
struct FigureLoader {                                      // xmenSpawnManagerGeomQueueEntry
    addr table;
    zge::Link link;
    uint8_t is_reading, is_cancelled, unknown_0e[2];
    uint32_t name, unknown_14;
    Ptr<Spawner> spawner;
    zge::AnyPtr memory;
    uint32_t size;
    Catalog library;
    uint32_t parts_done;                                   // of two

    static FigureLoader* construct(FigureLoader*, Spawner*, uint32_t name, uint32_t unused);
    static void destruct(FigureLoader*);
    static FigureLoader* destroy_enemy(FigureLoader*, uint32_t with_memory);
    static FigureLoader* destroy_mobile(FigureLoader*, uint32_t with_memory);
};
static_assert(sizeof(FigureLoader) == 0x60 && offsetof(FigureLoader, library) == 0x24);
void figure_was_read(Ptr<FigureLoader>*);
void finish_loader(FigureLoader*);                          // the figure is there: it and all that wait for the same go
void library_was_read(uint32_t unused, FigureLoader*);      // the second part of its two
FigureLoader* destroy_plain_loader(FigureLoader*, uint32_t with_memory); // of the class xmenSpawnManagerGeomQueue itself
void open_figures();
void close_figures();

// ---- enemies
Spawner* create_enemy_spawner(const char* name, void* source);
void destruct_enemy_spawner(Spawner*);
Spawner* delete_enemy_spawner(Spawner*, uint32_t with_memory);
void start_enemy_spawners();
void end_enemy_spawners();
void set_up_enemies(Spawner*);
void remove_enemies(Spawner*);
int create_enemy(Spawner*, uint32_t class_name);
int load_enemy(Spawner*);
uint32_t class_of_enemy(Spawner*);
uint32_t enemies_living(Spawner*);
void one_enemy_more(Spawner*);
void one_enemy_less(Spawner*);
void no_enemies_left(Spawner*);
// ---- mobiles
Spawner* create_mobile_spawner(const char* name, void* source);
Spawner* delete_mobile_spawner(Spawner*, uint32_t with_memory);
void start_mobile_spawners();
void end_mobile_spawners();
int create_mobile(Spawner*, uint32_t class_name);
int load_mobile(Spawner*);
uint32_t class_of_mobile(Spawner*);
uint32_t mobiles_living(Spawner*);
void one_mobile_more(Spawner*);
void one_mobile_less(Spawner*);
void no_mobiles_left(Spawner*);
} // namespace xmn::world
