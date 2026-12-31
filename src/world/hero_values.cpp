#include "zge/program_exit.h"
#include "world/hero_values.h"
#include "world/original.h"
#include "world/physics_original.h"
#include "zge/animation_player.h"
#include "zge/memory.h"
#include <cstring>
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
        zge::at_exit(old::kDestroyHeroValues);
    }
    return v;
}
Ptr<CatalogFile>* files_that_load() { return guest::ptr<Ptr<CatalogFile>>(0x8d88a0); }
// What waits for all files of the catalog is told once.
void tell(Catalog* c) {
    if (!c->when_read || !Catalog::is_done(c)) return;
    const addr call = c->when_read;
    c->when_read = 0;
    port::Original<void(Catalog*, uint32_t)>{"xmen", call, port::Convention::Cdecl}(c, c->context);
}
}
HeroValue* HeroValue::release(HeroValue* v, uint32_t how) {
    v->table = kBaseTable;
    if (how & 1) give(guest::ref<Pool>(kPool), v);
    return v;
}
HeroValue* HeroValue::release_base(HeroValue* v, uint32_t how) {
    constexpr addr kBasePool = 0x8d9934;
    v->table = kBaseTable;
    if (how & 1) give(guest::ref<Pool>(kBasePool), v);
    return v;
}
HeroValues* HeroValues::destroy(HeroValues* v, uint32_t how) {
    v->table = kTable;
    clear(v);
    if (how & 1) zge::operator_delete(v);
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
        CatalogFile* const l = c->items.get()[c->count - 1].get();
        if (void* const animations = zge::dynamic_cast_to(l, old::kLibraryType, old::kAnimationsType))
            zge::close_library(port::virtual_call<uint32_t>(animations, 6));
        --c->count;
        if (l) port::virtual_call<void>(l, 0, 1u);
    }
    if (!(c->room & kForeignRoom)) old::release_physics(c->items.value, (c->room & kRoomMask) * 4);
}
Catalog* Catalog::destroy(Catalog* c, uint32_t how) {
    destruct(c);
    if (how & 1) zge::operator_delete(c);
    return c;
}
void Catalog::add(Catalog* c, const CatalogFile::Entry* entry) {
    auto* const f = static_cast<CatalogFile*>(zge::operator_new(sizeof(CatalogFile)));
    *f = {CatalogFile::kTable, entry->name, CatalogFile::Loading, to_ptr(c), 0, entry->when_loaded, entry->context};
    if (old::shows_nothing_yet()) f->library = zge::open_library(entry->path);
    CatalogFile::opened(f->library, f);
    if (!f->library) {
        f->state = CatalogFile::Failed;
        tell(f->catalog.get());
    }
    if (uint32_t(c->count) == (c->room & kRoomMask)) old::grow_array(&c->items, sizeof(Ptr<CatalogFile>));
    c->items.get()[c->count++] = to_ptr(f);
    files_that_load()[guest::ref<uint32_t>(old::kFilesThatLoad)++] = to_ptr(f);
}
uint8_t Catalog::is_done(Catalog* c) {
    for (int32_t i = 0; i < c->count; ++i)
        if (!port::virtual_call<uint8_t>(c->items.get()[i].get(), CatalogFile::IsDone)) return 0;
    return 1;
}
uint32_t CatalogFile::library_of(const CatalogFile* f) { return f->library; }
CatalogFile* CatalogFile::destroy_base(CatalogFile* f, uint32_t how) {
    f->table = kBaseTable;
    if (how & 1) zge::operator_delete(f);
    return f;
}
uint32_t CatalogFile::is_loaded(CatalogFile* f) { return port::virtual_call<int32_t>(f, State) == Loaded; }
uint32_t CatalogFile::is_done(CatalogFile* f) {
    return port::virtual_call<uint8_t>(f, IsLoaded) || port::virtual_call<int32_t>(f, State) < 0;
}
void CatalogFile::opened(uint32_t library, CatalogFile* f) {
    if (f->state < 0) return;
    f->state = Loaded;
    if (f->when_loaded) port::Original<void(uint32_t, uint32_t)>{"xmen", f->when_loaded, port::Convention::Cdecl}(library, f->context);
    tell(f->catalog.get());
}
void CatalogFile::release(CatalogFile* f) {
    // The list holds the files, yet the original looks in it for the context.
    Ptr<CatalogFile>* const all = files_that_load();
    uint32_t& count = guest::ref<uint32_t>(old::kFilesThatLoad);
    for (uint32_t i = 0; i < count; ++i) {
        if (all[i].value != f->context) continue;
        if (i < count - 1) std::memmove(all + i, all + i + 1, (count - 1 - i) * sizeof *all);
        --count;
        break;
    }
    if (port::virtual_call<int32_t>(f, State) != Held) return;
    zge::close_library(f->library);
    f->library = 0;
}
CatalogFile* CatalogFile::destroy(CatalogFile* f, uint32_t how) {
    f->table = kTable;
    if (f->state == Held) release(f);
    f->table = kBaseTable;
    if (how & 1) zge::operator_delete(f);
    return f;
}
void forget_files_that_load() { guest::ref<uint32_t>(old::kFilesThatLoad) = 0; }
} // namespace xmn::world
