#include "world/objectives.h"
#include "heroes/crystals.h"
#include "heroes/levels.h"
#include "heroes/original.h"
#include "heroes/original_scenes.h"
#include "heroes/scenes.h"
#include "world/health_pools.h"
#include "world/original.h"
#include "world/spawner.h"
#include "world/target.h"
#include "zge/director.h"

namespace xmn::heroes {
namespace {
constexpr uint32_t kDisable = "Disable"_id, kEnable = "Enable"_id;
constexpr float kHintPause = 120.0f, kHurtDelay = 1.5f;

Destructible* require_destructible(uint32_t name) { return static_cast<Destructible*>(require_entity(name, Kind::Destructible)); }
SpawnManager* require_spawner(uint32_t name) { return static_cast<SpawnManager*>(require_entity(name, Kind::SpawnManager)); }
Trigger* require_hurt(uint32_t name) { return static_cast<Trigger*>(require_entity(name, Kind::TriggerHurt)); }
world::Spawner* spawner_of(SpawnManager* s) { return reinterpret_cast<world::Spawner*>(s); }
void protect(HealthState* health, uint32_t a, uint32_t b) { xmn::world::HealthPools::protect(reinterpret_cast<world::HealthPools*>(health), a, b); }

// The radar keeps a mark for every crystal; the object is known to the game before its own table is set.
void add_mark(uint32_t& table, CrystalMark& mark) {
    table = original::kDamageListenerTable;
    mark.table = original::kNoRadarMarkTable;
    mark.visible = 1;
    port::Temporary<port::addr> kept;
    *kept = guest::to_guest(&mark);
    xmn::world::add_radar_mark(xmn::world::original::radar(), &*kept);
}
void remove_mark(CrystalMark& mark) {
    mark.table = original::kNoRadarMarkTable;
    port::Temporary<port::addr> kept;
    *kept = guest::to_guest(&mark);
    xmn::world::remove_radar_mark(xmn::world::original::radar(), &*kept);
}
// The pictures of the states, placed by the director that the crystal starts.
void make_effects(std::span<CrystalEffect> effects, const uint32_t* names, Destructible* crystal, const Ptr<Director>& created) {
    for (size_t i = 0; i < effects.size(); ++i) {
        effects[i] = {};
        const void* const definition = zge::find_script(names[i]);
        if (!definition) continue;
        auto* const made = static_cast<SceneInstance*>(original::take_from_scene_pool(original::kReferenceScenePool))->construct_with_reference(definition, 1);
        auto* const director = reinterpret_cast<Director*>(made);
        effects[i].director = keep(director);
        director->is_kept = 1;
        director->model = crystal->model();
        director->attach(created.value);
    }
}
void end_if_running(Ptr<Director>& d) {
    if (!d || !port::virtual_call<uint8_t>(d.get(), 13)) return;
    xmn::zge::delete_director(reinterpret_cast<zge::Director*>(d.get()));
    d = {};
}
// The position of the first of the two that is there.
void position_of(Entity* first, Entity* second, Vector* to) {
    if (Entity* const e = first ? first : second) read_position(e, to);
}
template <class Crystal> Crystal* of_mark(CrystalMark* m) { return reinterpret_cast<Crystal*>(reinterpret_cast<uint8_t*>(m) - offsetof(Crystal, mark)); }
}

void CrystalEffect::show() {
    Director* const d = director.get();
    if (!d) return;
    if (started) d->restart();
    d->start();
    started = 1;
}

// ---- guardian crystals ---------------------------------------------------------------------------------------
GuardianCrystal* GuardianCrystal::construct(uint32_t crystal_name, uint32_t flame_name, uint32_t spawner_a, uint32_t spawner_b, uint32_t spawner_c,
    uint32_t point_a, uint32_t point_b, uint32_t point_c, MMoldNCB* of) {
    add_mark(table, mark);
    table = original::kGuardianCrystalTable;
    mark.table = original::kGuardianMarkTable;
    points[0] = point_a, points[1] = point_b, points[2] = point_c;
    mission = keep(of);
    crystal = keep(require_destructible(crystal_name));
    spawners[0] = keep(require_spawner(spawner_a));
    spawners[1] = keep(require_spawner(spawner_b));
    spawners[2] = keep(require_spawner(spawner_c));
    flame = keep(require_hurt(flame_name));
    if (crystal) {
        static constexpr uint32_t kEffects[] = {"GuardianCrystal_SHIELDED"_id, "GuardianCrystal_ACTIVE"_id, "GuardianCrystal_DESTROYED"_id};
        created = keep(original::play_director("GuardianCrystal_CREATE"_id, 0, crystal->model()));
        make_effects(effects, kEffects, crystal.get(), created);
    }
    state = Destroyed;                              // so that the next call does something
    set_state(Shielded);
    port::virtual_call<void>(&crystal->health, 6, this);
    return this;
}
void GuardianCrystal::set_state(uint32_t to) {
    if (to != Active) crystal->receive(kDisable);
    if (state == to) return;
    state = to;
    HealthState* const health = crystal->health.state();
    switch (to) {
    case Shielded:
        crystal->receive(kDisable);
        flame->switch_to(true);
        for (size_t i = 0; i < 3; ++i) {
            SpawnManager* const s = spawners[i].get();
            if (s->running) xmn::world::enable_spawner(spawner_of(s), 0);
            spawner_of(s)->call<void>(world::Spawner::DisablePoint, points[i]);
        }
        protect(health, 1, 0);
        break;
    case Active:
        crystal->receive(kEnable);
        flame->switch_to(false);
        for (size_t i = 0; i < 3; ++i) {
            // As in the original, only the first spawner is looked at and started.
            if (!spawners[0]->running) xmn::world::enable_spawner(spawner_of(spawners[0].get()), 1);
            spawner_of(spawners[i].get())->call<void>(world::Spawner::EnablePoint, points[i]);
        }
        protect(health, 0, 0);
        break;
    case Destroyed:
        flame->switch_to(false);
        for (size_t i = 0; i < 3; ++i) spawner_of(spawners[i].get())->call<void>(world::Spawner::DisablePoint, points[i]);
        break;
    }
    effects[to].show();
}
void GuardianCrystal::damaged(uint32_t, uint32_t) {
    if (!crystal->destroyed()) return;
    set_state(Destroyed);
    mission->guardian_destroyed(this);
}
void GuardianCrystal::destruct() {
    table = original::kGuardianCrystalTable;
    mark.table = original::kGuardianMarkTable;
    for (CrystalEffect& e : effects) end_if_running(e.director);
    end_if_running(created);
    if (crystal) port::virtual_call<void>(&crystal->health, 7, this);
    crystal = {};
    flame = {};
    spawners[0] = {}, spawners[1] = {}, spawners[2] = {};
    remove_mark(mark);
    table = original::kDamageListenerTable;
}
GuardianCrystal* GuardianCrystal::destroy(uint32_t flags) {
    destruct();
    if (flags & 1) zge::operator_delete(this);
    return this;
}
void GuardianCrystal::mark_position(CrystalMark* m, Vector* to) {
    auto* const g = of_mark<GuardianCrystal>(m);
    position_of(g->crystal.get(), g->flame.get(), to);
}
uint32_t GuardianCrystal::mark_shown(CrystalMark* m) { return of_mark<GuardianCrystal>(m)->state == Active; }

// ---- memory banks --------------------------------------------------------------------------------------------
MemoryBank* MemoryBank::construct(uint32_t shield_name, uint32_t flame_name, uint32_t button_name, uint32_t text_name, uint32_t hurt_name, MMoldNCB* of) {
    add_mark(table, mark);
    table = original::kMemoryBankTable;
    mark.table = original::kMemoryBankMarkTable;
    mission = keep(of);
    shield = keep(require_destructible(shield_name));
    button = keep(static_cast<Button*>(require_entity(button_name, Kind::Button)));
    flame = keep(require_hurt(flame_name));
    button_text = keep(static_cast<Trigger*>(require_entity(text_name, Kind::Trigger)));
    hurt = keep(require_hurt(hurt_name));
    if (!shield || !flame || !button || !button_text || !hurt) {
        world::show_message(original::format_three(guest::ptr<const char>(original::kMemoryBankMissing), shield_name, flame_name, button_name), 1);
        return this;
    }
    static constexpr uint32_t kEffects[] = {"MemoryCrystal_ACTIVE"_id, "MemoryCrystal_SHIELDED"_id, "MemoryCrystal_EXPOSED"_id, "MemoryCrystal_BUTTONABLE"_id,
        "MemoryCrystal_DESTROYED"_id};
    created = keep(original::play_director("MemoryCrystal_CREATE"_id, 0, shield->model()));
    if (!created) world::show_message(guest::ptr<const char>(original::kMemoryBankNoDirector), 1);
    else make_effects(effects, kEffects, shield.get(), created);
    state = Destroyed;                              // so that the next call does something
    set_state(Active);
    port::virtual_call<void>(&shield->health, 6, this);
    return this;
}
void MemoryBank::restart_hint_clock() {
    MMoldNCB* const m = mission.get();
    if (m->hint_timer) cancel(m->hint_timer);
    m->hint_timer = call_later(kHintPause, "HintFunction"_id);
}
void MemoryBank::set_state(uint32_t to) {
    if (state == to) return;
    state = to;
    HealthState* const health = shield->health.state();
    switch (to) {
    case Active:
        shield->receive(kEnable);
        protect(health, 0, 0);
        flame->switch_to(false);
        hurt->switch_to(false);
        button->usable = 0;
        button_text->switch_to(false);
        break;
    case Shielded:
        shield->receive(kDisable);
        protect(health, 1, 0);
        flame->switch_to(true);
        hurt->switch_to(false);
        button->usable = 0;
        button_text->switch_to(false);
        break;
    case Exposed:
        flame->switch_to(false);
        original::send_later(kHurtDelay, hurt->name, kEnable, 0, 0);
        button->usable = 0;
        button_text->switch_to(false);
        restart_hint_clock();
        break;
    case Buttonable:
        flame->switch_to(false);
        hurt->switch_to(false);
        button->usable = 1;
        button_text->switch_to(true);
        restart_hint_clock();
        break;
    case Destroyed:
        flame->switch_to(false);
        hurt->switch_to(false);
        button->usable = 0;
        button_text->switch_to(false);
        break;
    }
    effects[to].show();
}
void MemoryBank::damaged(uint32_t, uint32_t) {
    if (shield->destroyed()) mission->bank_destroyed(this);
}
void MemoryBank::destruct() {
    table = original::kMemoryBankTable;
    mark.table = original::kMemoryBankMarkTable;
    for (CrystalEffect& e : effects) end_if_running(e.director);
    end_if_running(created);
    if (shield) port::virtual_call<void>(&shield->health, 7, this);
    shield = {};
    button = {};
    flame = {};
    button_text = {};
    hurt = {};
    remove_mark(mark);
    table = original::kDamageListenerTable;
}
MemoryBank* MemoryBank::destroy(uint32_t flags) {
    destruct();
    if (flags & 1) zge::operator_delete(this);
    return this;
}
void MemoryBank::mark_position(CrystalMark* m, Vector* to) {
    auto* const b = of_mark<MemoryBank>(m);
    position_of(b->shield.get(), b->flame.get(), to);
}
uint32_t MemoryBank::mark_shown(CrystalMark* m) {
    const uint32_t state = of_mark<MemoryBank>(m)->state;
    return state == Active || state == Buttonable;
}
} // namespace xmn::heroes
