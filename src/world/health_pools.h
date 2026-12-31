#pragma once
// Eight pools of points belong to everything that can be hurt (xmenDamageable): the first is its health, others are armor, coldness, fatigue.
// Filters decide which pools a hit changes and by how much.
#include "world/ai_task.h"
#include "world/definitions.h"

namespace xmn::zge { struct XmlDocument; }

namespace xmn::world {
struct HealthPools {
    struct Pool {
        enum Flag : uint32_t {
            Used = 1, Collects = 2,                        // Collects: hits are added up until the next update
            Changes = 4, ChangesHealth = 8,                // by itself, while active
            MayGain = 0x10, MayLose = 0x20, Inverted = 0x40, Active = 0x80, Clears = 0x100, Unknown200 = 0x200, Empty = 0x80000000
        };
        uint32_t flags;
        int32_t phase, limit_count, active_from;           // phase: how many limits it is below; one more than there are when empty
        float most, now, change, collected, health_change;
        float limits[8];                                   // parts of `most`, falling
    };
    struct Listener { addr changed; uint32_t phases; };    // for one pool; which phases it hears of: bits, 0: all
    struct Filter {
        enum Flag : uint8_t { OfPool = 1, OfSource = 2, OfType = 4, ChangesMatch = 8, ChangesAmount = 0x10, On = 0x40, Last = 0x80 };
        uint8_t flags;
        int8_t match_change, change, match_pool, match_phase, pool, source, type; // match_phase -1: while the pool is active
        float factor;
    };
    enum Change { Multiply, Divide, Add, Subtract, Fill, Drain, Clear };
    enum class Source { None, Hero, Friend, Enemy, Dynamic = 5, Other };
    struct Result { float amount; uint32_t points_lost, pools; }; // pools: bits
    struct Listeners { Ptr<addr> items; int32_t count; uint32_t room; };
    enum Kind { NoKind, Normal, Tires, Freezes };
    static constexpr uint32_t kPools = 8, kFilters = 32;

    addr table, owner;
    Pool pools[kPools];
    Listener listeners[kPools];                            // 228
    int32_t filter_count;                                  // 268
    Filter filters[kFilters];
    Listeners hit_listeners;                               // 3ec
    uint32_t untouchable;                                  // 3f8
    int32_t kind;                                          // 3fc: when it counts as beaten

    static HealthPools* construct(HealthPools*, addr owner);
    static void destruct(HealthPools*);
    // virtual
    static int beaten(HealthPools*);
    static void set_now(HealthPools*, float, uint32_t pool);
    static void set_most(HealthPools*, float, uint32_t pool);
    static int add_filter(HealthPools*, uint32_t source, uint32_t type, float factor, uint32_t phase);
    static void clear_filters(HealthPools*);
    static void add_limit(HealthPools*, float, uint32_t pool);
    static void clear_limits(HealthPools*, uint32_t pool);
    static void update(HealthPools*, float dt);
    static void tell_hit(HealthPools*, const Damage*);
    static int hurt(HealthPools*, Damage*, Result* to);
    static void add_hit_listener(HealthPools*, addr);
    static void remove_hit_listener(HealthPools*, addr);
    static int filter(HealthPools*, const Damage*, Result*);
    static uint32_t change_pool(HealthPools*, float by, uint32_t pool); // positive: less. 1: it is empty
    static int listen(HealthPools*, uint32_t pool, uint32_t phases, addr changed); // 1: took the place of another one

    static const Filter* find_filter(HealthPools*, int pool, int phase, int target, int source, int type, int32_t* index);
    static Filter* find_like(HealthPools*, const Filter* key, int32_t* index); // same kinds, and the same values of those
    static void remove_filter(HealthPools*, uint32_t source, uint32_t type, int32_t phase, int32_t pool, uint32_t target);
    static int32_t append_filter(HealthPools*, const Filter*);
    static int32_t add_filter_for(HealthPools*, uint32_t source, uint32_t type, float factor, uint32_t phase, uint32_t pool);
    static uint32_t add_filter_of(HealthPools*, const DamageFilter*);
    static int32_t use_pool(HealthPools*, int32_t pool);   // -1: any free one
    static void set_change(HealthPools*, uint32_t pool, float change, float health_change);
    static int32_t phase_of(HealthPools*, uint32_t pool);
    static void set_phase(HealthPools*, int32_t phase, uint32_t pool);
    static uint32_t is_protected(HealthPools*, uint32_t pool);
    static uint32_t protect(HealthPools*, uint32_t on, uint32_t pool); // whether it could lose points before
    static int is_active(HealthPools*, uint32_t pool);
    static int is_used(HealthPools*, int32_t pool);
    static void set_pool(HealthPools*, uint32_t pool, float most, float now, float change, float health_change, uint32_t inverted, uint32_t clears, int32_t active_from);
    static void set_pool_of(HealthPools*, int32_t pool, const HealthPool*);
    static void changed(HealthPools*, Pool*);              // after `now`: phase, flags and listeners
    static x87 changed_amount(HealthPools*, uint32_t pool, uint32_t change, float amount, float factor);
    static void lose(HealthPools*, float, Pool*);
    static void set_kind(HealthPools*, int32_t kind);
};
static_assert(sizeof(HealthPools::Pool) == 0x44 && sizeof(HealthPools::Filter) == 12 && sizeof(HealthPools) == 0x400);
static_assert(offsetof(HealthPools, listeners) == 0x228 && offsetof(HealthPools, filters) == 0x26c && offsetof(HealthPools, hit_listeners) == 0x3ec);

inline HealthPools* health_pools(AIEntity* e) { return reinterpret_cast<HealthPools*>(&e->pools); }
HealthPools::Filter* make_filter(HealthPools::Filter*, uint32_t source, uint32_t type, float factor, int32_t phase, int32_t pool);
void register_pools(addr owner, HealthPools*);
HealthPools* registered_pools(addr owner);
int damage_type_named(const char*);                        // -2: unknown
int damage_source_named(const char*);
int read_damage_filter(zge::XmlDocument*, DamageFilter* to); // 0: the element is no filter
int read_health_pool(zge::XmlDocument*, HealthPool* to);   // always 1
uint32_t read_phases(zge::XmlDocument*, const char* attribute);
addr read_pool_listener(zge::XmlDocument*, const char* attribute);
// The effect that a definition names for a hit: for its type and phase, for the phase alone or for every hit.
void name_hit_effect(uint32_t kind, const char* entity, int32_t type, int32_t phase, char* to);
addr create_hit_effect(uint32_t kind, const char* entity, int32_t type, int32_t phase, addr figure, uint32_t stays);
} // namespace xmn::world
