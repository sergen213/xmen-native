#include "world/health_pools.h"
#include "world/entity.h"
#include "world/xml.h"
#include "zge/original.h"
#include <array>
#include <cstring>
#include <strings.h>

namespace xmn::world {
using zge::name_hash;
using Points = HealthPools::Pool;
using Filter = HealthPools::Filter;
namespace {
constexpr uint32_t kNameRoom = 0x80;
constexpr float kLeast = 9.99999975e-06f;
constexpr int kAny = -1, kFreeze = 5;                      // types of damage
constexpr struct { const char* name; int type; } kTypes[] = {{"Any", kAny}, {"Blunt", 1}, {"SingleBlade", 2}, {"TriBlade", 3}, {"Melee", 4}, {"Freeze", kFreeze},
    {"Projectile", 6}, {"Explosion", 7}, {"Concussive", 8}, {"Fire", 9}, {"Fall", 10}, {"SentinelStomp", 11}, {"SentinelPulse", 12}, {"SentinelLaser", 13},
    {"SentinelHarvest", 14}, {"CyclopsBeam", 15}, {"FireSerpentCollide", 16}, {"Gas", 17}, {"FireRaptorDiveBomb", 18}, {"CrushDown", 19}, {"Electrical", 20}, {"StealHealth", 21}};
constexpr const char* kSources[] = {"Any", "Hero", "Ally", "Enemy", "Vehicle", "Dynamic", "Other"};

struct HitEffect { uint8_t unknown_00[0x3c]; uint32_t stays; uint8_t unknown_40[0x54]; addr figure; };
void set_flag(Points& p, uint32_t flag, bool on) { on ? p.flags |= flag : p.flags &= ~flag; }
void set_active(Points& p, bool on) { set_flag(p, Points::Active, on); }
HealthPools::Source source_of(const Damage* damage) {
    using enum HealthPools::Source;
    void* const from = damage->from.get();
    if (!from) return None;
    if (const auto* const enemy = original::cast<AIEntity>(from, original::kAIEntityType)) return enemy->team ? Friend : Enemy;
    if (original::cast<void>(from, original::kCharacterType)) return Hero;
    return original::cast<void>(from, original::kDynamicType) ? Dynamic : Other;
}
bool concerns(const HealthPools* self, const Filter& f, const Damage* damage, HealthPools::Source source) {
    if (!(f.flags & Filter::On)) return false;
    if (f.flags & Filter::OfPool) {
        const Points& p = self->pools[f.match_pool];
        if (f.match_phase == -1 ? !(p.flags & Points::Active) : p.phase != f.match_phase) return false;
    }
    if (f.flags & Filter::OfSource && f.source && f.source != int(source)) return false;
    return !(f.flags & Filter::OfType) || f.type == kAny || uint32_t(f.type) == damage->type;
}
}

// ---- creation
HealthPools* HealthPools::construct(HealthPools* self, addr owner) {
    self->owner = owner;
    self->table = original::kHealthPoolsTable;
    self->filter_count = 0;
    for (Filter& f : self->filters) f = {Filter::Last | Filter::On | Filter::ChangesAmount, 0, 0, 0, 0, 0, 0, 0, 1};
    self->hit_listeners = {{}, 0, kForeignMemory};
    self->untouchable = 0;
    self->kind = NoKind;
    std::memset(self->pools, 0, sizeof self->pools);
    std::memset(self->listeners, 0, sizeof self->listeners);
    Points& health = self->pools[0];
    health.flags = Points::Used | Points::MayGain | Points::MayLose;
    health.most = health.now = 1;
    health.limit_count = 2;
    health.limits[0] = 0.899999976f;
    health.limits[1] = 0.5f;
    changed(self, &health);
    ++original::health_pools_made();
    return self;
}
void HealthPools::destruct(HealthPools* self) {
    self->table = original::kHealthPoolsTable;
    auto& all = original::all_health_pools();
    int32_t count = original::health_pools_count();
    for (int32_t i = 0; i < count; ++i) {                  // does not look at the one that moves up
        if (all[i].pools != guest::to_guest(self)) continue;
        --count;
        for (int32_t k = i; k < count; ++k) all[k] = all[k + 1];
    }
    original::health_pools_count() = count;
    if (const Listeners& l = self->hit_listeners; !(l.room & kForeignMemory)) original::release_physics(l.items.value, (l.room & 0x3fffffff) * 4);
}
void register_pools(addr owner, HealthPools* pools) { original::all_health_pools()[original::health_pools_count()++] = {owner, guest::to_guest(pools)}; }
HealthPools* registered_pools(addr owner) {
    for (int32_t i = 0; i < original::health_pools_count(); ++i)
        if (original::all_health_pools()[i].owner == owner) return guest::ptr<HealthPools>(original::all_health_pools()[i].pools);
    return nullptr;
}

// ---- filters
Filter* make_filter(Filter* f, uint32_t source, uint32_t type, float factor, int32_t phase, int32_t pool) {
    const auto as_phase = int8_t(phase), as_pool = int8_t(pool);
    *f = {Filter::Last | Filter::On | Filter::ChangesAmount, 0, 0, as_pool, as_phase, 0, int8_t(source), int8_t(type), factor};
    if (uint8_t(source)) f->flags |= Filter::OfSource;
    if (uint8_t(type) != 0xff) f->flags |= Filter::OfType;
    else f->type = 0;
    if (as_phase != -1 && as_pool == -1) f->match_pool = 0;
    if (f->match_pool >= 0 && as_phase >= -1) f->flags |= Filter::OfPool;
    else f->match_pool = f->match_phase = 0;
    return f;
}
const Filter* HealthPools::find_filter(HealthPools* self, int pool, int phase, int target, int source, int type, int32_t* index) {
    for (int32_t i = 0; i < self->filter_count; ++i) {
        const Filter& f = self->filters[i];
        if (pool == -1 ? f.flags & Filter::OfPool : f.match_pool != pool || f.match_phase != phase) continue;
        if (f.pool != target) continue;
        if (source ? f.source != source : f.flags & Filter::OfSource) continue;
        if (type == kAny ? f.flags & Filter::OfType : f.type != type) continue;
        if (index) *index = i;
        return &f;
    }
    return nullptr;
}
HealthPools::Filter* HealthPools::find_like(HealthPools* self, const Filter* key, int32_t* index) {
    for (int32_t i = 0; i < self->filter_count; ++i) {
        Filter& f = self->filters[i];
        if ((f.flags ^ key->flags) & (Filter::OfPool | Filter::OfSource | Filter::OfType)) continue;
        if (key->flags & Filter::OfPool && (key->match_pool != f.match_pool || key->match_phase != f.match_phase)) continue;
        if (key->flags & Filter::OfSource && key->source != f.source) continue;
        if (key->flags & Filter::OfType && key->type != f.type) continue;
        if (index) *index = i;
        return &f;
    }
    return nullptr;
}
void HealthPools::remove_filter(HealthPools* self, uint32_t source, uint32_t type, int32_t phase, int32_t pool, uint32_t target) {
    port::Temporary<Filter> key;
    port::Temporary<int32_t> index;
    make_filter(&*key, source, type, 0, phase, pool);
    key->pool = int8_t(target);
    if (!find_like(self, &*key, &*index)) return;
    for (int32_t i = *index + 1; i < self->filter_count; ++i) self->filters[i - 1] = self->filters[i];
    --self->filter_count;
}
int32_t HealthPools::append_filter(HealthPools* self, const Filter* f) {
    self->filters[self->filter_count] = *f;
    return self->filter_count++;
}
int32_t HealthPools::add_filter_for(HealthPools* self, uint32_t source, uint32_t type, float factor, uint32_t phase, uint32_t pool) {
    if (phase != ~0u && pool == ~0u) pool = 0;
    port::Temporary<int32_t> index;
    if (!find_filter(self, int(pool), int(phase), 0, int(source), int(type), &*index)) *index = self->filter_count++;
    Filter& f = self->filters[*index];
    f = {Filter::Last | Filter::On | Filter::ChangesAmount, 0, 0, 0, 0, 0, 0, 0, factor};
    if (int(type) != kAny) f.flags |= Filter::OfType, f.type = int8_t(type);
    if (source) f.flags |= Filter::OfSource, f.source = int8_t(source);
    if (pool != ~0u) f.flags |= Filter::OfPool, f.match_pool = int8_t(pool), f.match_phase = int8_t(phase);
    return *index;
}
int HealthPools::add_filter(HealthPools* self, uint32_t source, uint32_t type, float factor, uint32_t phase) { return add_filter_for(self, source, type, factor, phase, ~0u); }
uint32_t HealthPools::add_filter_of(HealthPools* self, const DamageFilter* d) {
    if (d->flags == ~0u) return ~0u;
    const Filter f = {uint8_t(d->flags), int8_t(d->match_change), int8_t(d->change), int8_t(d->match_pool), int8_t(d->match_phase), int8_t(d->pool), int8_t(d->source), int8_t(d->type), d->factor};
    return uint32_t(append_filter(self, &f));
}
void HealthPools::clear_filters(HealthPools* self) { self->filter_count = 0; }

// ---- one pool
int32_t HealthPools::use_pool(HealthPools* self, int32_t pool) {
    if (pool == -1) {
        for (pool = 1; pool < int32_t(kPools); ++pool)
            if (!(self->pools[pool].flags & Points::Used)) break;
        if (pool == int32_t(kPools)) return -1;
    }
    self->pools[pool].flags = Points::Used | Points::MayGain | Points::MayLose;
    return pool;
}
void HealthPools::set_change(HealthPools* self, uint32_t pool, float change, float health_change) {
    self->pools[pool].health_change = health_change;
    self->pools[pool].change = change;
}
void HealthPools::add_limit(HealthPools* self, float limit, uint32_t pool) {
    Points& p = self->pools[pool];
    int32_t at = 0;
    while (at < p.limit_count && !(limit > p.limits[at])) ++at;
    for (int32_t i = p.limit_count; i > at; --i) p.limits[i] = p.limits[i - 1];
    p.limits[at] = limit;
    ++p.limit_count;
}
void HealthPools::clear_limits(HealthPools* self, uint32_t pool) { self->pools[pool].limit_count = 0; }
int32_t HealthPools::phase_of(HealthPools* self, uint32_t pool) { return self->pools[pool].phase; }
uint32_t HealthPools::is_protected(HealthPools* self, uint32_t pool) { return !(self->pools[pool].flags & Points::MayLose); }
uint32_t HealthPools::protect(HealthPools* self, uint32_t on, uint32_t pool) {
    Points& p = self->pools[pool];
    const bool before = p.flags & Points::MayLose;
    set_flag(p, Points::MayLose, !on);
    return before;
}
int HealthPools::is_active(HealthPools* self, uint32_t pool) { return (self->pools[pool].flags & Points::Active) != 0; }
int HealthPools::is_used(HealthPools* self, int32_t pool) { return pool >= 0 && pool <= 8 && self->pools[pool].flags & Points::Used; } // 8 is one too many
void HealthPools::set_phase(HealthPools* self, int32_t phase, uint32_t pool) {
    Points& p = self->pools[pool];
    p.flags &= ~Points::Unknown200;
    p.collected = 0;
    p.phase = phase;
    if (phase == p.limit_count + 1) {
        p.now = 0;
        if (p.flags & Points::Clears) {
            p.flags = 0;
            return;
        }
        p.flags |= Points::Empty;
    } else {
        p.now = phase ? float(p.limits[phase - 1] * x87(p.most) - kLeast) : p.most;
        p.flags &= ~Points::Empty;
    }
    set_active(p, (phase >= p.active_from) != bool(p.flags & Points::Inverted));
}
void HealthPools::set_now(HealthPools* self, float now, uint32_t pool) {
    if (pool == 1 && self->kind != Freezes) return;
    Points& p = self->pools[pool];
    p.now = p.most < now ? p.most : now;
    changed(self, &p);
}
void HealthPools::set_most(HealthPools* self, float most, uint32_t pool) {
    Points& p = self->pools[pool];
    p.most = most;
    if (most < p.now) p.now = most;
    changed(self, &p);
}
void HealthPools::set_pool(HealthPools* self, uint32_t pool, float most, float now, float change, float health_change, uint32_t inverted, uint32_t clears, int32_t active_from) {
    Points& p = self->pools[pool];
    if (most <= 0) {
        p.flags &= ~Points::Used;
        return;
    }
    if (!(p.flags & Points::Used)) p.flags = Points::Used | Points::MayGain | Points::MayLose;
    p.most = most;
    p.now = now;
    const auto by_itself = [&](float& to, float value, uint32_t flag) {
        const bool on = !(absolute(value) < kLeast);
        to = on ? value : 0;
        set_flag(p, flag, on);
    };
    by_itself(p.change, change, Points::Changes);
    by_itself(p.health_change, health_change, Points::ChangesHealth);
    set_flag(p, Points::Clears, clears);
    set_flag(p, Points::Inverted, inverted);
    p.active_from = active_from;
    changed(self, &p);
}
void HealthPools::set_pool_of(HealthPools* self, int32_t pool, const HealthPool* d) {
    if (pool) {
        set_pool(self, uint32_t(pool), d->most, d->now, d->change, d->health_change, uint32_t(d->inverted), uint32_t(d->clears), d->active_from);
        if (pool < 0 || pool > 8) return;
    } else {
        port::virtual_call<void>(self, 4, d->most, 0);
        port::virtual_call<void>(self, 3, d->now, 0);
    }
    if (!(self->pools[pool].flags & Points::Used)) return;
    port::virtual_call<void>(self, 9, pool);
    for (int32_t i = 0; i < d->limit_count; ++i) port::virtual_call<void>(self, 8, d->limits[i], pool);
    if (d->changed) port::virtual_call<void>(self, 17, pool, d->changed_phases, d->changed);
}
void HealthPools::changed(HealthPools* self, Points* p) {
    const int32_t before = p->phase, last = p->limit_count + 1;
    bool cleared = false;
    if (absolute(p->now) < kLeast) {
        p->phase = last;
        cleared = p->flags & Points::Clears;
        p->flags = cleared ? 0 : (p->flags & ~Points::Unknown200) | Points::Empty;
    } else {
        const float part = p->now / x87(p->most);
        int32_t phase = 0;
        while (phase < p->limit_count && !(part > p->limits[phase])) ++phase;
        p->phase = phase;
        p->flags &= ~Points::Empty;
        if (p->flags & Points::Collects && p->collected - x87(p->now) > -kLeast) p->flags |= Points::Unknown200;
    }
    if (!cleared) {
        if (!p->phase && p->active_from > 0) set_active(*p, false);
        else if (p->phase >= p->active_from) set_active(*p, true);
        if (p->flags & Points::Inverted) p->flags ^= Points::Active;
    }
    if (p->phase == before) return;
    const auto pool = uint32_t(p - self->pools);
    const Listener& l = self->listeners[pool];
    if (!l.changed) return;
    const bool hears = !l.phases || p->phase > 31 || l.phases >> (p->phase & 31) & 1;
    if (hears) port::Original<void(addr, uint32_t, int32_t)>::call(l.changed, port::Convention::Cdecl, self->owner, pool, p->phase);
}
void HealthPools::lose(HealthPools* self, float by, Points* p) {
    x87 now = p->now - x87(by);
    if (now < 0) now = 0;
    if (now > p->most) now = p->most;
    p->now = now;
    changed(self, p);
}
uint32_t HealthPools::change_pool(HealthPools* self, float by, uint32_t pool) {
    Points& p = self->pools[pool];
    const bool refused = absolute(by) < kLeast || (!(p.flags & Points::MayGain) && by < -kLeast) || (!(p.flags & Points::MayLose) && by > kLeast);
    if (!refused && p.flags & Points::Collects) {
        const x87 collected = by + x87(p.collected);
        p.collected = collected;
        if (collected - p.now > -kLeast) p.flags |= Points::Unknown200;
    } else if (!refused) {
        p.flags &= ~Points::Unknown200;
        lose(self, by, &p);
    }
    return p.flags >> 31;
}
int HealthPools::listen(HealthPools* self, uint32_t pool, uint32_t phases, addr changed) {
    Listener& l = self->listeners[pool];
    const bool other = l.changed && l.changed != changed;
    l = {changed, phases};
    return other;
}
int HealthPools::beaten(HealthPools* self) {
    const Points& health = self->pools[0];
    switch (self->kind) {
    case Normal: return health.phase == 0;
    case Tires: return health.phase == health.limit_count + 1;
    case Freezes: return is_active(self, 1);
    default: return 0;
    }
}

// ---- time and hits
void HealthPools::update(HealthPools* self, float dt) {
    float health = 0;
    for (int32_t i = kPools - 1; i >= 0; --i) {
        Points& p = self->pools[i];
        if (!(p.flags & Points::Used)) continue;
        float amount = 0;
        if (p.flags & Points::Active) {
            if (p.flags & Points::Changes) amount = dt * x87(p.change);
            if (p.flags & Points::ChangesHealth) health = dt * x87(p.health_change) + health;
        }
        if (p.flags & Points::Collects) {
            amount = amount + x87(p.collected);
            p.collected = 0;
        }
        if (amount != 0) port::virtual_call<uint32_t>(self, 16, amount, i);
    }
    if (health != 0) port::virtual_call<uint32_t>(self, 16, health, 0);
}
void HealthPools::tell_hit(HealthPools* self, const Damage* damage) {
    for (int32_t i = 0; i < self->hit_listeners.count; ++i) port::virtual_call<void>(guest::ptr(self->hit_listeners.items.get()[i]), 1, self->owner, damage);
}
x87 HealthPools::changed_amount(HealthPools* self, uint32_t pool, uint32_t change, float amount, float factor) {
    Points& p = self->pools[pool];
    const auto positive = [](x87 v) { return v < 0 ? x87(0) : v; };
    switch (change) {
    case Multiply: return amount * x87(factor);
    case Divide: return amount / x87(factor);
    case Add: return positive(amount + x87(factor));
    case Subtract: return positive(amount - x87(factor));
    case Fill: p.now = p.most; changed(self, &p); return 0;
    case Drain: p.now = 0; changed(self, &p); return 0;
    case Clear: p.flags = 0; return 0;
    default: return amount;
    }
}
int HealthPools::filter(HealthPools* self, const Damage* damage, Result* to) {
    to->pools = 0;
    if (self->untouchable || self->pools[0].flags & Points::Empty) {
        to->amount = 0;
        return 0;
    }
    const Source source = source_of(damage);
    float amount = damage->amount;
    for (int32_t i = 0; i < self->filter_count; ++i) {
        const Filter& f = self->filters[i];
        if (!concerns(self, f, damage, source)) continue;
        if (f.flags & Filter::ChangesAmount) {
            amount = changed_amount(self, uint32_t(int32_t(f.pool)), uint32_t(int32_t(f.change)), amount, f.factor);
            if (absolute(amount) < kLeast) {
                to->amount = 0;
                return 0;
            }
        }
        to->pools |= 1u << (f.pool & 31);
        if (f.flags & Filter::ChangesMatch) {
            const float by = changed_amount(self, uint32_t(int32_t(f.match_pool)), uint32_t(int32_t(f.match_change)), amount, f.factor);
            port::virtual_call<uint32_t>(self, 16, by, int32_t(f.match_pool));
        }
        if (f.flags & Filter::Last) break;
    }
    to->amount = amount;
    if (!to->pools) to->pools = 1;
    return 1;
}
int HealthPools::hurt(HealthPools* self, Damage* damage, Result* to) {
    port::Temporary<Result> result;
    if (!port::virtual_call<int>(self, 15, damage, &*result)) return 0;
    for (uint32_t i = 0; i < kPools; ++i) {
        if (!(result->pools >> i & 1)) continue;
        Points& p = self->pools[i];
        if (p.flags & Points::Collects) p.collected = result->amount + x87(p.collected);
        else port::virtual_call<uint32_t>(self, 16, result->amount, i);
    }
    port::virtual_call<void>(self, 11, damage);
    if (to) *to = *result;
    return 1;
}
void HealthPools::add_hit_listener(HealthPools* self, addr listener) {
    Listeners& l = self->hit_listeners;
    for (int32_t i = 0; i < l.count; ++i) if (l.items.get()[i] == listener) return;
    if (l.count == int32_t(l.room & 0x3fffffff)) original::grow_array(&l, 4);
    l.items.get()[l.count++] = listener;
    if (l.count > original::most_hit_listeners()) original::most_hit_listeners() = l.count;
}
void HealthPools::remove_hit_listener(HealthPools* self, addr listener) {
    Listeners& l = self->hit_listeners;
    addr* const all = l.items.get();
    for (int32_t i = 0; i < l.count; ++i) {
        if (all[i] != listener) continue;
        all[i] = all[--l.count];
        return;
    }
}
// Each kind has a pool that cold fills: switching moves the filters for freezing from one to the other.
void HealthPools::set_kind(HealthPools* self, int32_t kind) {
    if (self->kind == kind) return;
    const auto pool_of = [](int32_t k) { return k == Normal || k == Tires ? 0 : k == Freezes ? 1 : -1; };
    const int before = pool_of(self->kind), after = pool_of(kind);
    if (before != after) {
        Filter* f = self->filters;
        const auto is_for = [](const Filter& f, int pool) { return f.flags & Filter::OfType && f.type == kFreeze && f.pool == pool; };
        if (before != -1) for (int32_t i = 0; i < self->filter_count; ++i, ++f) if (is_for(*f, before)) f->flags &= ~Filter::On;
        // The original goes on where it stopped, so it looks behind the last filter unless there was no pool before.
        bool found = false;
        if (after != -1) for (int32_t i = 0; i < self->filter_count; ++i, ++f) if (is_for(*f, after)) f->flags |= Filter::On, found = true;
        if (after == 1) {
            if (!found && self->filter_count < int32_t(kFilters)) {
                const Filter cold = {Filter::Last | Filter::On | Filter::ChangesAmount | Filter::OfType, 0, 0, 0, 0, 1, 0, kFreeze, 1};
                append_filter(self, &cold);
            }
            if (!(self->pools[1].flags & Points::Used)) {
                set_pool(self, 1, 10, 10, 0, 0, 0, 0, 2);
                port::virtual_call<void>(self, 9, 1);
                port::virtual_call<void>(self, 8, 0.949999988f, 1);
            }
        }
    }
    self->kind = kind;
}

// ---- definitions
int damage_type_named(const char* name) {
    for (const auto& t : kTypes) if (!strcasecmp(name, t.name)) return t.type;
    return -2;
}
int damage_source_named(const char* name) {
    for (uint32_t i = 0; i < std::size(kSources); ++i) if (!strcasecmp(name, kSources[i])) return int(i);
    return -2;
}
int read_damage_filter(zge::XmlDocument* xml, DamageFilter* to) {
    if (xml->hashed_name() != name_hash(0, "Filter")) return 0;
    zge::read_number(xml, "Opcode", Filter::Last | Filter::On | Filter::ChangesAmount, reinterpret_cast<int32_t*>(&to->flags));
    zge::read_number(xml, "MatchPoolOp", 0, &to->match_change);
    zge::read_number(xml, "DestPoolOp", 0, &to->change);
    zge::read_number(xml, "MatchPool", 0, &to->match_pool);
    if (to->match_pool) to->flags |= Filter::OfPool;
    zge::read_number(xml, "MatchPoolState", 0, &to->match_phase);
    zge::read_number(xml, "DestPool", 0, &to->pool);
    to->source = original::read_damage_source(xml, original::damage_source_attribute());
    if (to->source) to->flags |= Filter::OfSource;
    to->type = original::read_damage_type(xml, original::damage_type_attribute());
    if (to->type != kAny) to->flags |= Filter::OfType;
    else to->type = 0;
    zge::read_range(xml, "Term", 1, &to->factor, nullptr);
    return 1;
}
// "All", "Max" and a number in hexadecimal were meant, but the original has both comparisons the wrong way round: only "All" is understood.
uint32_t read_phases(zge::XmlDocument* xml, const char* attribute) {
    const Value value(xml, attribute);
    return value && !strcasecmp(value.text(), "All") ? ~0u : 0;
}
addr read_pool_listener(zge::XmlDocument* xml, const char* attribute) {
    const Value value(xml, attribute);
    switch (value ? value.hash() : 0) {
    case name_hash(0, "SilvSamHealth"): return original::kSilvSamHealthChanged;
    case name_hash(0, "SentinelFrozen"): return original::kSentinelFrozen;
    case name_hash(0, "MultiManFatigued"): return original::kMultiManTired;
    default: return 0;
    }
}
int read_health_pool(zge::XmlDocument* xml, HealthPool* to) {
    to->used = 1;
    zge::read_range(xml, "MaxHealth", 0, &to->most, nullptr);
    zge::read_range(xml, "CurrentHealth", to->most, &to->now, nullptr);
    zge::read_range(xml, "ChangeRate", 0, &to->change, nullptr);
    zge::read_range(xml, "Pool0ChangeRate", 0, &to->health_change, nullptr);
    zge::read_flag(xml, "NormallyActive", 0, &to->inverted);
    zge::read_flag(xml, "AutoClear", 0, &to->clears);
    zge::read_number(xml, "ActivationState", -1, &to->active_from);
    to->changed = read_pool_listener(xml, "StateChangeCB");
    to->changed_phases = read_phases(xml, "StateChangeBits");
    if (!xml->into()) return 1;
    // The name of the element was to be compared with "DamageThresholds" here; any element will do.
    if (xml->into()) {
        do {
            const uint32_t name = xml->hashed_name();
            if (name == name_hash(0, "ClearThresholds")) to->limit_count = 0;
            else if (name == name_hash(0, "Threshold")) zge::read_range(xml, "Ratio", -1, &to->limits[to->limit_count++], nullptr);
        } while (xml->next(nullptr));
        xml->out_of();
    }
    xml->out_of();
    return 1;
}

// ---- effects of hits
void name_hit_effect(uint32_t kind, const char* entity, int32_t type, int32_t phase, char* to) {
    if (kind == 0) std::snprintf(to, kNameRoom, "ENTITY_%s_DAMAGE_ALWAYS", entity);
    else if (kind == 1) {
        const char* name = nullptr;
        for (const auto& t : kTypes) if (t.type == type) { name = t.name; break; }
        std::snprintf(to, kNameRoom, "ENTITY_%s_DAMAGE_%s_%02d", entity, name ? name : "(null)", phase);
    } else if (kind == 2) std::snprintf(to, kNameRoom, "ENTITY_%s_DAMAGE_%02d", entity, phase);
}
addr create_hit_effect(uint32_t kind, const char* entity, int32_t type, int32_t phase, addr figure, uint32_t stays) {
    port::Temporary<std::array<char, kNameRoom>> name;
    name_hit_effect(kind, entity, type, phase, name->data());
    const addr definition = original::find_effect(name_hash(0, name->data()));
    if (!definition) return 0;
    const addr effect = original::construct_ending_effect(original::ending_effect_memory(0xc0), definition, 1);
    guest::ref<HitEffect>(effect).figure = figure;
    guest::ref<HitEffect>(effect).stays = stays;
    return effect;
}
} // namespace xmn::world
