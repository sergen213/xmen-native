#include "world/hero_values.h"
#include "world/original.h"
#include "world/physics_original.h"
#include "zge/animation_player.h"
#include "zge/text.h"
#include "zge/runtime_types.h"
#include <algorithm>

namespace xmn::world {
namespace old = original;
namespace {
HeroValues* all_values() {
    HeroValues* const v = guest::ptr<HeroValues>(old::kHeroValues);
    if (uint32_t& made = guest::ref<uint32_t>(old::kHeroValuesAreMade); !(made & 1)) {
        made |= 1;
        HeroValues::construct(v);
        old::at_exit(old::kDestroyHeroValues);
    }
    return v;
}
}
HeroValue* HeroValue::release(HeroValue* v, uint32_t how) {
    v->table = kBaseTable;
    if (how & 1) give(guest::ref<Pool>(kPool), v);
    return v;
}
HeroValues* HeroValues::construct(HeroValues* v) {
    v->table = kTable;
    v->count = 0;
    std::ranges::fill(v->all, Ptr<HeroValue>{});
    for (const addr pool : old::kGameVariablePools) guest::ref<Pool>(pool).kind = 1;
    return v;
}
void HeroValues::destruct(HeroValues* v) {
    v->table = kTable;
    clear(v);
}
void HeroValues::clear(HeroValues* v) {
    for (int32_t i = 0; i < v->count; ++i) if (v->all[i]) HeroValue::release(v->all[i].get(), 1);
    std::ranges::fill(v->all, Ptr<HeroValue>{});
    v->count = 0;
}
HeroValue* HeroValues::find(HeroValues* v, uint32_t name) {
    for (int32_t i = 0; i < v->count; ++i) if (v->all[i]->name == name) return v->all[i].get();
    return nullptr;
}
HeroValue* HeroValues::add(HeroValues* v, const char* name, int32_t value) {
    HeroValue* const n = static_cast<HeroValue*>(take(guest::ref<Pool>(HeroValue::kPool)));
    n->name = zge::name_hash(0, name);
    n->table = HeroValue::kTable;
    n->value = value;
    v->all[v->count++] = {guest::to_guest(n)};
    return n;
}
int32_t* hero_value(const char* name) {
    HeroValues* const all = all_values();
    HeroValue* const known = HeroValues::find(all, zge::name_hash(0, name));
    return &(known ? known : HeroValues::add(all, name, 0))->value;
}
void start_hero_values() {
    HeroValues::clear(all_values());
    for (const char* const name : {"Common.TotalPoints", "Common.AlignmentPoints", "Wolverine.Health", "Wolverine.Strength", "Wolverine.Endurance", "Wolverine.Tactics", "Wolverine.Damage",
             "Wolverine.HealingFactor", "Wolverine.FuryMode", "Wolverine.Onslaught", "Wolverine.Skewer", "Wolverine.Backstabber", "Wolverine.Crusher", "Wolverine.BodySlam", "Wolverine.Gasher",
             "Wolverine.Slaughter", "Wolverine.Ripper"}) *hero_value(name) = 0;
}
void end_hero_values() { HeroValues::clear(all_values()); }

// ---- files of figures
Catalog* Catalog::construct(Catalog* c, addr when_read, addr context) {
    c->table = kTable;
    c->items = {guest::to_guest(c->own)};
    c->count = 0;
    c->room = kForeignRoom | kOwnRoom;
    c->when_read = when_read;
    c->context = context;
    return c;
}
void Catalog::destruct(Catalog* c) {
    c->table = kTable;
    forget_files_that_load();
    while (c->count > 0) {
        Library* const l = c->items.get()[c->count - 1].get();
        if (void* const animations = zge::dynamic_cast_to(l, old::kLibraryType, old::kAnimationsType))
            zge::close_library(port::virtual_call<uint32_t>(animations, 6));
        --c->count;
        if (l) port::virtual_call<void>(l, 0, 1u);
    }
    if (!(c->room & kForeignRoom)) old::release_physics(c->items.value, (c->room & kRoomMask) * 4);
}
void forget_files_that_load() { guest::ref<uint32_t>(old::kFilesThatLoad) = 0; }
} // namespace xmn::world
