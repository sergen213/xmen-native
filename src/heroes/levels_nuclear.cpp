// Iceman at the power station: against Pyro (A), inside the reactor (B), against the fire serpent (D).
#include "zge/animation_player.h"
#include "world/health_pools.h"
#include "heroes/levels.h"
#include "heroes/original.h"
#include <algorithm>
#include <cstdio>

namespace xmn::heroes {
using zge::x87;
namespace {
const float kTenth = 0.1f;
}

// ==== NuclearA ===============================================================================================
// Pyro sends fire birds against a reactor and two towers. Every fire that Iceman puts out weakens him; the fires come in three waves.
namespace {
struct RaptorTuning {
    static constexpr original::Tuning<float> pause_easy{0x8c4f60}, pause_normal{0x8c4f78}, pause_hard{0x8c4f90};
    static constexpr original::Tuning<uint32_t> hits_to_lose{0x8c4fa8}, test_path{0x8c4fc0}; // test_path: 0, or 1 to 24 for one fixed bird
};
constexpr uint32_t kNests[] = {
    "AISpawn_NukecapA01"_id, "AISpawn_NukecapA02"_id, "AISpawn_NukecapA03"_id, "AISpawn_NukecapA04"_id, "AISpawn_NukecapB01"_id, "AISpawn_NukecapB02"_id,
    "AISpawn_NukecapB03"_id, "AISpawn_NukecapB04"_id, "AISpawn_Tower1A01"_id, "AISpawn_Tower1A02"_id, "AISpawn_Tower1A03"_id, "AISpawn_Tower1A04"_id,
    "AISpawn_Tower1B01"_id, "AISpawn_Tower1B02"_id, "AISpawn_Tower1B03"_id, "AISpawn_Tower1B04"_id, "AISpawn_Tower2A01"_id, "AISpawn_Tower2A02"_id,
    "AISpawn_Tower2A03"_id, "AISpawn_Tower2A04"_id, "AISpawn_Tower2B01"_id, "AISpawn_Tower2B02"_id, "AISpawn_Tower2B03"_id, "AISpawn_Tower2B04"_id};
constexpr uint32_t kNestCount = 12, kDamageKind = 7;
struct TargetTexts { uint32_t destroyed, warning_a, warning_b, half_a, half_b; };
constexpr TargetTexts kTargetTexts[] = {
    {"ReactorDestroyed"_id, "Text_ReactorWarningA_Active"_id, "Text_ReactorWarningB_Active"_id, "TDestructible_ReactorA01"_id, "TDestructible_ReactorB01"_id},
    {"TowerOneDestroyed"_id, "Text_Tower1WarningA_Active"_id, "Text_Tower1WarningB_Active"_id, "TDestructible_Tower1A01"_id, "TDestructible_Tower1B01"_id},
    {"TowerTwoDestroyed"_id, "Text_Tower2WarningA_Active"_id, "Text_Tower2WarningB_Active"_id, "TDestructible_Tower2A01"_id, "TDestructible_Tower2B01"_id}};
}

void NuclearA::free_nests() {
    for (Target& t : targets)
        for (auto& side : t.nests)
            for (Nest& n : side) n.free = 1;
    used_nests = 0;
}
// Any nest that has sent no bird yet; after the twelfth all count as free again.
void NuclearA::choose_nest() {
    if (const uint32_t path = RaptorTuning::test_path) {
        if (path > 2 * kNestCount) return;
        target = (path - 1) / 8;
        side = (path - 1) / 4 % 2;
        nest = (path - 1) / 2 % 2;
        *original::nuclear_a_test_spawn = (path - 1) % 2;
        return;
    }
    if (used_nests >= kNestCount) free_nests();
    uint32_t left = random_below(kNestCount - used_nests);
    for (uint32_t t = 0; t < 3; ++t)
        for (uint32_t s = 0; s < 2; ++s)
            for (uint32_t n = 0; n < 2; ++n) {
                if (!targets[t].nests[s][n].free || left-- != 0) continue;
                target = t;
                side = s;
                nest = n;
                return;
            }
}
void NuclearA::want_raptor() {
    if (lost || won) return;
    clock.cancel_if_set(raptor_timer);
    ++wanted;
    if (state > 0 && difficulty() == Difficulty::Hard) ++wanted;
}
void NuclearA::start_raptor_timer() {
    raptor_timer = call_later(by_difficulty<float>(RaptorTuning::pause_easy, RaptorTuning::pause_normal, RaptorTuning::pause_hard), "NucA_SpawnRaptor"_id);
}
void NuclearA::prepare_raptors() {
    const uint32_t* name = kNests;
    for (Target& t : targets)
        for (auto& side_nests : t.nests)
            for (Nest& n : side_nests)
                for (auto& spawn : n.spawns) spawn = keep(require_entity(*name++, Kind::Spawn));
    free_nests();
    raptor_timer = 0;
    wanted = 0;
    both_spawns = 0;
    summon = "SummonRaptor"_id;
    reactor_place = guest::to_guest(find_entity("AnimObj_RaptorReactor"_id)->position());
    tower_place = guest::to_guest(find_entity("AnimObj_RaptorTower"_id)->position());
    start_raptor_timer();
}
void NuclearA::forget_raptors() {
    free_nests();
    wanted = 0;
    both_spawns = 0;
    summon = "SummonRaptor"_id;
    clock.cancel_if_set(raptor_timer);
    start_raptor_timer();
}
// Pyro makes the movement; its script then calls release_raptor.
void NuclearA::summon_raptor() {
    if (!wanted || !pyro_ready) return;
    choose_nest();
    const uint32_t place = target == 0 ? reactor_place : tower_place;
    if (!pyro) pyro = keep(group_slot(pyro_group.get(), 0));
    play("Pyro_Fire_Raptor"_id);
    struct Order { uint32_t behaviour, unknown_04, place; };
    port::Temporary<Order> order;
    *order = {summon, 0, place};
    pyro->order(0xad125cd, guest::to_guest(&*order));
    pyro_ready = 0;
}
void NuclearA::release_raptor() {
    if (lost || won) return;
    Nest& from = targets[target].nests[side][nest];
    if (RaptorTuning::test_path) {
        from.spawns[*original::nuclear_a_test_spawn]->receive(kSpawnNow);
        return;
    }
    play(target == 0 ? "FireRaptor_Birth_Reactor"_id : "FireRaptor_Birth_Tower"_id);
    if (wanted == 1) play("NucA_Raptor_Spawned"_id);
    from.spawns[0]->receive(kSpawnNow);
    if (both_spawns) from.spawns[1]->receive(kSpawnNow);
    from.free = 0;
    ++used_nests;
    if (wanted) --wanted;
    raptors_dead = 0;
}
void NuclearA::hit(uint32_t which) {
    if (lost || won) return;
    Target& t = targets[which];
    const TargetTexts& texts = kTargetTexts[which];
    if (++t.hits >= RaptorTuning::hits_to_lose) {
        lost = 1;
        play(texts.destroyed);
    }
    if (t.hits == 2) play(texts.warning_a);
    if (t.hits == 4) play(texts.warning_b);
    require_target(texts.half_a); // only complains when they are missing
    require_target(texts.half_b);
}
// Pyro's health follows the number of fires.
void NuclearA::update_pyro() {
    if (!pyro) {
        pyro = keep(group_slot(pyro_group.get(), 0));
        if (!pyro) return;
    }
    if (!pyro_prepared) {
        pyro->on_radar = 0;
        pyro_prepared = 1;
    }
    static const float kStep = 0.2f, kNothing = 1e-5f;
    float change = 0;
    const x87 now = pyro->health.current();
    if (now > health && now - health > kStep) change = kStep;
    if (now < health && health - now > kStep) change = -kStep;
    if (zge::absolute(change) < kNothing) return;
    hurt_protected(pyro.get(), change, kDamageKind);
}
void NuclearA::fires_lit(uint32_t count, float pyros_health) {
    extinguished = 0;
    fires = count;
    play(count == 5 ? "PyroFires_Stage2"_id : "PyroFires_Stage3"_id);
    if (count == 7) summon = "SummonRaptorFast"_id;
    health = pyros_health;
    pyro_ready = 0;
    call_later(0.5f, "NucA_PyroReady"_id);
    free_nests();
    want_raptor();
}
void NuclearA::fire_extinguished(float health_of_wave) { health = float(x87(health) - x87(health_of_wave) / fires); }
bool NuclearA::called(const Notice& n) {
    switch (n.name) {
    case "NucA_PyroFireExtinguished"_id:
        if (lost) return true;
        call("NucA_DamagePyro"_id);
        if (++extinguished >= fires) {
            fires_out = 1;
            wanted = 0;
            call("NucA_AllFiresExtinguished"_id);
        } else want_raptor();
        return true;
    case "NucA_PyroUpdateHealth"_id: update_pyro(); return true;
    case "NucA_SpawnRaptor"_id: want_raptor(); return true;
    case "NucA_ReactorDamaged"_id: hit(0); return true;
    case "NucA_TowerOneDamaged"_id: hit(1); return true;
    case "NucA_TowerTwoDamaged"_id: hit(2); return true;
    case "NucA_PyroReady"_id: pyro_ready = 1; return true;
    case "NucA_FireShieldHint"_id:
        if (shield_hint_timer) return true;
        play("FireShieldHint"_id);
        shield_hint_timer = call_later(20, "NucA_FireShieldHintReady"_id);
        return true;
    case "NucA_FireShieldHintReady"_id: shield_hint_timer = 0; return true;
    case "ScriptMessageManager"_id:
        switch (n.id()) {
        case "BeginIdle"_id: call_later(0.5f, "NucA_PyroReady"_id); break;
        case "AdvanceStage"_id: call("NucA_AdvanceState"_id); break;
        case "ReleaseSpawn"_id:
            if (!first_raptor_shown && extinguished) {
                play("IGC_NUCLEARA_FIRST_RAPTOR"_id);
                first_raptor_shown = 1;
            } else release_raptor();
            break;
        }
        return true;
    }
    return false;
}
void NuclearA::forget_progress() {
    pyro = {};
    pyro_prepared = 0;
    shield_hint_timer = 0;
    pyro_ready = 1;
    extinguished = 0;
    fires = 4;
    fires_out = 0;
    health = 100;
    lost = 0;
    first_raptor_shown = 0;
    raptors_dead = 0;
    for (Target& t : targets) t.hits = 0;
}
bool NuclearA::always(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        provide({"NucA_AdvanceState", "NucA_SpawnRaptor", "NucA_PyroFireExtinguished", "NucA_AllFiresExtinguished", "NucA_DamagePyro", "NucA_PyroUpdateHealth",
            "NucA_TowerOneDamaged", "NucA_TowerTwoDamaged", "NucA_ReactorDamaged", "NucA_PyroReady", "ScriptMessageManager", "NucA_FireShieldHint", "NucA_FireShieldHintReady"});
        clock = {keep(the_clock())};
        forget_progress();
        won = 0;
        pyro_group = keep(require_group("AIGroup_Pyro"_id));
        listen_to_group("AIGroup_Raptors"_id);
        prepare_raptors();
        return true;
    case Event::Update:
        if (lost || won) return true;
        summon_raptor();
        call("NucA_PyroUpdateHealth"_id);
        return true;
    case Event::Reset:
        forget_progress();
        forget_raptors();
        play("LevelReset"_id);
        return true;
    case Event::Leave:
        withdraw({"NucA_AdvanceState", "NucA_SpawnRaptor", "NucA_PyroFireExtinguished", "NucA_AllFiresExtinguished", "NucA_DamagePyro", "NucA_PyroUpdateHealth",
            "NucA_TowerOneDamaged", "NucA_TowerTwoDamaged", "NucA_ReactorDamaged", "NucA_PyroReady", "ScriptMessageManager", "NucA_FireShieldHint", "NucA_FireShieldHintReady"});
        ignore_group("AIGroup_Raptors"_id);
        return true;
    case Event::Call: return called(n);
    case Event::Report:
        if (n.name != report::group_all_dead) return false;
        raptors_dead = 1;
        if (!lost && !won) start_raptor_timer();
        return true;
    }
    return false;
}
bool NuclearA::on(int32_t in, const Notice& n) {
    if (in < 0) return always(n);
    if (in > 2) return false;
    switch (n.event) {
    case Event::Enter:
        if (in == 0) fires = 4;
        if (in == 1) {
            fires_lit(5, 70);
            both_spawns = 1;
        }
        if (in == 2) fires_lit(7, 40);
        return true;
    case Event::Update:
        if (in == 2) {
            if (lost || won || !fires_out || !raptors_dead) return true;
            won = 1;
            play("Mission_PreventMeltdown_Complete"_id);
        } else if (fires_out && pyro_ready && raptors_dead) {
            fires_out = 0;
            play(in == 0 ? "IGC_NUCLEARA_TANTRUM_ONE"_id : "IGC_NUCLEARA_TANTRUM_TWO"_id);
        }
        return true;
    case Event::Reset:
        if (in) go(0);
        return true;
    case Event::Leave: return true;
    case Event::Call:
        if (n.name == "NucA_DamagePyro"_id) {
            fire_extinguished(in == 2 ? 40 : 60);
            if (in == 2 && health <= 0) health = 1;
            return true;
        }
        if (in == 2) {
            if (n.name != "NucA_AllFiresExtinguished"_id) return false;
            play(0x728bcc5);
            return true;
        }
        if (n.name != "NucA_AdvanceState"_id) return false;
        go(in + 1);
        return true;
    default: return false;
    }
}

// ==== NuclearB ===============================================================================================
// Three rooms: leaks of coolant to freeze shut, thirteen pipes to freeze and break while fire birds attack a door, and a tunnel in time.
namespace {
struct ReactorTuning {
    static constexpr original::Tuning<float> room_one{0x8c4fd8}, tunnel_easy{0x8c5020}, tunnel_normal{0x8c5038}, tunnel_hard{0x8c5050}; // time limits
    static constexpr original::Tuning<uint32_t> raptor_pause_min{0x8c4ff0}, raptor_pause_max{0x8c5008};
    static constexpr original::Tuning<float> pipe_freezing{0x8c5068}, pipe_projectiles{0x8c5080}; // factors of damage
};
}
bool NuclearB::always(const Notice& n) {
    switch (n.event) {
    case Event::Enter: prepare(); return true;
    case Event::Update: return true;
    case Event::Reset:
        broken_pipes->count = 0;
        broken_pipes->enabled = 1;
        go(Start);
        play("LevelReset"_id);
        return true;
    case Event::Leave: withdraw({"NucB_AdvanceState"}); return true;
    default: return false;
    }
}
void NuclearB::prepare() {
    provide({"NucB_AdvanceState"});
    clock = {keep(the_clock())};
    heat_door = {};
    broken_pipes = keep(new_relay("FreonPipeStatus", "NucB_RoomTwoSuccess"_id, kPipes, 0, 1));
    hero = keep(the_hero());
    // Pipes take damage only from the cold and from what is thrown at them.
    port::Temporary<DamageRule> cold, thrown, rest;
    xmn::world::make_filter(reinterpret_cast<world::HealthPools::Filter*>(&*cold), 1, 5, ReactorTuning::pipe_freezing, -1, -1);
    cold->output = 1;
    xmn::world::make_filter(reinterpret_cast<world::HealthPools::Filter*>(&*thrown), 1, 6, ReactorTuning::pipe_projectiles, 2, 1);
    xmn::world::make_filter(reinterpret_cast<world::HealthPools::Filter*>(&*rest), 0, -1, 0.0f, -1, -1);
    for (uint32_t i = 0; i < kPipes; ++i) {
        char name[32];
        std::snprintf(name, sizeof name, "TDestructible_CoolPipe%02u", i + 1);
        pipes[i] = {keep(require_target(zge::name_hash(0, name))), 0};
        Health& health = pipes[i].pipe->health;
        health.state()->clear_rules();
        xmn::world::HealthPools::append_filter(reinterpret_cast<world::HealthPools*>(health.state()), reinterpret_cast<const world::HealthPools::Filter*>(&*cold));
        xmn::world::HealthPools::append_filter(reinterpret_cast<world::HealthPools*>(health.state()), reinterpret_cast<const world::HealthPools::Filter*>(&*thrown));
        xmn::world::HealthPools::append_filter(reinterpret_cast<world::HealthPools*>(health.state()), reinterpret_cast<const world::HealthPools::Filter*>(&*rest));
    }
    raptor_doors[0] = keep(require_entity("AISpawn_RaptorR2DoorAB"_id, Kind::Spawn));
    raptor_doors[1] = keep(require_entity("AISpawn_RaptorR2DoorCD"_id, Kind::Spawn));
}
void NuclearB::cancel_warnings() {
    for (const uint32_t timer : warnings) clock.cancel(timer);
}
// The coolant rises until the time is over; it is an animation that lasts as long as the limit.
bool NuclearB::leaks_room(const Notice& n) {
    switch (n.event) {
    case Event::Enter: {
        provide({"NucB_RoomOneWarning", "NucB_RoomOneLeakHint", "NucB_RoomOneSuccess", "NucB_LeakCreated", "NucB_LeakSealed"});
        const uint32_t rise = find_animation("liquid_rise");
        const float limit = ReactorTuning::room_one, speed = float(original::animation_length(rise) / limit);
        constexpr uint32_t kLiquids[] = {"animobjprop_liquid01"_id, "animobjprop_liquid02"_id, "animobjprop_liquid03"_id};
        for (uint32_t i = 0; i < 3; ++i) {
            liquids[i] = original::scene_object(kLiquids[i])->model();
            original::play_animation(liquids[i], rise, 0, 0, 0, 0);
            original::set_animation_speed(liquids[i], speed);
        }
        static const float kWarnings[] = {0.1f, 0.25f, 0.5f, 0.75f, 0.85f}; // parts of the time limit
        for (uint32_t i = 0; i < 5; ++i) warnings[i] = call_later(float(x87(ReactorTuning::room_one) * kWarnings[i]), "NucB_RoomOneWarning"_id, i + 1);
        leak_hint = 0;
        flooded = 0;
        leaks = 0;
        sealed = 0;
        wave = 1;
        return true;
    }
    case Event::Update:
        if (original::animation_finished(liquids[0])) {
            if (!flooded) play("Mission_StopCoolantLeak_Failed"_id);
            flooded = 1;
        }
        return true;
    case Event::Reset:
        cancel_warnings();
        flooded = 0;
        leaks = 0;
        sealed = 0;
        return true;
    case Event::Leave:
        withdraw({"NucB_RoomOneWarning", "NucB_RoomOneLeakHint", "NucB_RoomOneSuccess", "NucB_LeakCreated", "NucB_LeakSealed"});
        play("SetSirensOff"_id);
        return true;
    case Event::Call: break;
    default: return false;
    }
    switch (n.name) {
    case "NucB_RoomOneWarning"_id: {
        constexpr uint32_t kTexts[] = {"Room1_Warning1"_id, "Room1_Warning2"_id, "Room1_Warning3"_id, "Room1_Warning4"_id, "Room1_Warning5"_id};
        if (n.data - 1 < 5) play(kTexts[n.data - 1]);
        if (n.data == 4) play("SetSirensOn"_id);
        return true;
    }
    case "NucB_RoomOneSuccess"_id:
        if (flooded) return true;
        for (const uint32_t liquid : liquids) xmn::zge::stop_animations(guest::ptr<zge::SceneObject>(liquid));
        cancel_warnings();
        play("Room1_Complete"_id);
        return true;
    case "NucB_AdvanceState"_id: go(Corridor); return true;
    case "NucB_LeakCreated"_id:
        if (leak_hint) clock.cancel(leak_hint);
        leak_hint = call_later(15, "NucB_RoomOneLeakHint"_id);
        if (++leaks > 6) leaks = 6;
        return true;
    case "NucB_LeakSealed"_id:
        clock.cancel_if_set(leak_hint);
        if (++sealed < leaks) return true;
        switch (wave++) {
        case 1: play("Room1_Wave2"_id); return true;
        case 2: play("Room1_Wave3"_id); return true;
        case 3: play("Room1_Wave4"_id); return true;
        }
        sealed = leaks;
        call("NucB_RoomOneSuccess"_id);
        return true;
    case "NucB_RoomOneLeakHint"_id:
        leak_hint = 0;
        play("Room1_LeakHint"_id);
        return true;
    }
    return false;
}
void NuclearB::show_frozen(Destructible* pipe) {
    const void* const definition = original::find_director("CoolPipeFrozen"_id);
    if (!definition) return;
    Director* const scene = new_director(definition);
    scene->model = pipe->model();
    scene->is_kept = 0;
    if (pipe->whole_effect) scene->attach(pipe->whole_effect);
    scene->start();
}
void NuclearB::update_pipes() {
    for (Pipe& p : pipes) {
        if (p.frozen || !p.pipe->health.frozen()) continue;
        show_frozen(p.pipe.get());
        p.frozen = 1;
        clock.cancel_if_set(freeze_hint);
        if (!first_frozen) {
            frozen_hint = call_later(30, "NucB_RoomTwoFrozenHint"_id);
            first_frozen = 1;
        }
    }
    if (broken_pipes->count == 1) {
        clock.cancel_if_set(frozen_hint);
        if (!first_said) {
            play("Room2_FirstTubeBroken"_id);
            first_said = 1;
        }
    } else if (broken_pipes->count == 6 && !half_said) {
        play("Room2_HalfTubesBroken"_id);
        half_said = 1;
    }
    if (!door_was_whole) {
        Health& door = heat_door->health;
        const float now = float(door.current());
        if (door.maximum() <= now) door_was_whole = 1;
    }
}
bool NuclearB::pipes_room(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        provide({"NucB_RoomTwoWarningB", "NucB_RoomTwoFreezeHint", "NucB_RoomTwoFrozenHint", "NucB_RoomTwoFail", "NucB_RoomTwoSuccess", "NucB_RoomTwoSpawnRaptor"});
        door_warned = door_lost = door_was_whole = first_said = half_said = raptor_timer = frozen_hint = freeze_hint = 0;
        for (Pipe& p : pipes) p.frozen = 0;
        freeze_hint = call_later(30, "NucB_RoomTwoFreezeHint"_id);
        call("NucB_RoomTwoSpawnRaptor"_id);
        return true;
    case Event::Update: update_pipes(); return true;
    case Event::Reset: door_warned = door_lost = door_was_whole = raptor_timer = frozen_hint = freeze_hint = 0; return true;
    case Event::Leave:
        withdraw({"NucB_RoomTwoWarningB", "NucB_RoomTwoFreezeHint", "NucB_RoomTwoFrozenHint", "NucB_RoomTwoFail", "NucB_RoomTwoSuccess", "NucB_RoomTwoSpawnRaptor"});
        clock.cancel_if_set(raptor_timer);
        return true;
    case Event::Call: break;
    default: return false;
    }
    switch (n.name) {
    case "NucB_AdvanceState"_id: go(LastTunnel); return true;
    case "NucB_RoomTwoWarningB"_id:
        if (door_warned || door_lost) return true;
        play("Room2_HeatDoor_Warning"_id);
        door_warned = 1;
        return true;
    case "NucB_RoomTwoFreezeHint"_id:
        freeze_hint = 0;
        play("Room2_FreezeHint"_id);
        return true;
    case "NucB_RoomTwoFrozenHint"_id:
        frozen_hint = 0;
        play("Room2_FrozenHint"_id);
        return true;
    case "NucB_RoomTwoFail"_id:
        if (!door_lost) play("Mission_PreserveDoor_Failed"_id);
        door_lost = 1;
        return true;
    case "NucB_RoomTwoSuccess"_id:
        if (!door_lost) play("Room2_Complete"_id);
        return true;
    case "NucB_RoomTwoSpawnRaptor"_id: {
        raptor_doors[next_random() & 1]->receive(kSpawnNow);
        const uint32_t least = ReactorTuning::raptor_pause_min, most = ReactorTuning::raptor_pause_max;
        raptor_timer = call_later(float(least + (most > least ? random_below(most - least) : 0)), "NucB_RoomTwoSpawnRaptor"_id);
        return true;
    }
    }
    return false;
}
bool NuclearB::last_tunnel(const Notice& n) {
    switch (n.event) {
    case Event::Enter: {
        provide({"NucB_LastTunnelTimer", "NucB_LastTunnelWarning"});
        static const float kWarningBefore = 14.3f;
        const float limit = by_difficulty<float>(ReactorTuning::tunnel_easy, ReactorTuning::tunnel_normal, ReactorTuning::tunnel_hard);
        tunnel_timer = count_down(limit, "NucB_LastTunnelTimer"_id);
        tunnel_warning = call_later(float(x87(limit) - kWarningBefore), "NucB_LastTunnelWarning"_id);
        return true;
    }
    case Event::Reset:
        clock.cancel(tunnel_timer);
        clock.cancel(tunnel_warning);
        return true;
    case Event::Leave: withdraw({"NucB_LastTunnelWarning", "NucB_LastTunnelTimer"}); return true;
    case Event::Call:
        if (n.name == "NucB_LastTunnelTimer"_id) play("Mission_LastTunnel_Failed"_id);
        else if (n.name == "NucB_LastTunnelWarning"_id) play("LastTunnel_Warning"_id);
        else return false;
        return true;
    default: return false;
    }
}
bool NuclearB::on(int32_t in, const Notice& n) {
    if (in < 0) return always(n);
    switch (in) {
    case Start:
    case Corridor:
        if (n.event == Event::Report) return false;
        if (n.event == Event::Call) {
            if (n.name != "NucB_AdvanceState"_id) return false;
            go(in + 1);
        } else if (n.event == Event::Enter && in == Corridor) {
            heat_door = keep(require_target("TDestructible_HeatDoor01"_id));
            heat_door->health.protect(1, 0);
        }
        return true;
    case Leaks: return leaks_room(n);
    case Pipes: return pipes_room(n);
    case LastTunnel: return last_tunnel(n);
    }
    return false;
}

// ==== NuclearD ===============================================================================================
// The serpent dives into fuel tanks and comes out as a flock of birds. Every tank that they destroy raises the radiation.
namespace {
constexpr uint32_t kSerpent = "AIGroup_FSerpent"_id, kNone = 0xffffffff, kStages = 6;
constexpr uint32_t kFlocks[] = {"AIGroup_G1TA"_id, "AIGroup_G1TB"_id, "AIGroup_G2TA"_id, "AIGroup_G2TB"_id, "AIGroup_G3TA"_id, "AIGroup_G3TB"_id,
    "AIGroup_G4TA"_id, "AIGroup_G4TB"_id, "AIGroup_G5TA"_id, "AIGroup_G5TB"_id};
constexpr uint32_t kTankNames[] = {
    "TDestructible_BigFuelTank01"_id, "TDestructible_BigFuelTank02"_id, "TDestructible_BigFuelTank03"_id, "TDestructible_BigFuelTank04"_id, "TDestructible_BigFuelTank05"_id,
    "TDestructible_BigFuelTank06"_id, "TDestructible_BigFuelTank07"_id, "TDestructible_BigFuelTank08"_id, "TDestructible_BigFuelTank09"_id, "TDestructible_BigFuelTank10"_id,
    "TDestructible_BigFuelTank11"_id, "TDestructible_BigFuelTank12"_id, "TDestructible_BigFuelTank13"_id, "TDestructible_BigFuelTank14"_id, "TDestructible_BigFuelTank15"_id,
    "TDestructible_BigFuelTank16"_id, "TDestructible_BigFuelTank17"_id, "TDestructible_BigFuelTank18"_id, "TDestructible_BigFuelTank19"_id, "TDestructible_BigFuelTank20"_id};
struct SerpentTuning {                             // 0: the table of the stages counts
    static constexpr original::Tuning<uint32_t> tanks_to_lose{0x8c5098}, birds{0x8c50c8}, flocks{0x8c50e0};
    static constexpr original::Tuning<uint32_t> flock{0x8c50b0}; // always this one; kNone: any
    static constexpr original::Tuning<float> pause{0x8c50f8};
};
struct Stage { uint32_t birds, flocks; float pause; };
constexpr Stage kStageTable[kStages] = {{2, 4, 5}, {2, 3, 5}, {3, 4, 5}, {3, 3, 5}, {4, 3, 5}, {4, 2, 5}};
Fighter* the_serpent() { return original::group_slot(as<Group>(find_entity(kSerpent)), 0); }
void show_radiation(float percent) {
    hud::show_ally(true);
    hud::ally_picture("INGAME.HUD_AllyImg_BioHaz");
    hud::ally_health(percent);
    hud::ally_bars(true, false);
}
}
void NuclearD::prepare_flocks() {
    listen_to_groups(kFlocks);
    for (const uint32_t name : kFlocks)
        if (Entity* const flock = find_entity(name)) {
            flock->receive("Deactivate"_id);
            flock->receive(0x30ada9b);
        }
    free_flocks();
}
void NuclearD::free_flocks() {
    for (uint32_t& flock : *original::used_flocks) flock = 0;
}
// Two flocks belong to each cluster of tanks. Skips those whose cluster is gone or that have come in this round. The number of tries is
// never set back to zero, so from the tenth on whatever comes first is taken.
void NuclearD::choose_flock() {
    auto& used = *original::used_flocks;
    uint32_t& tries = *original::flock_tries;
    if (SerpentTuning::flock != kNone) chosen = SerpentTuning::flock;
    else if (chosen == kNone) chosen = next_random() % std::size(kFlocks);
    while ((chosen == kNone || clusters[chosen / 2].destroyed || used[chosen]) && tries < std::size(kFlocks)) {
        chosen = int32_t(chosen + 1) % int32_t(std::size(kFlocks));
        ++tries;
    }
}
void NuclearD::send_flock() {
    port::Temporary<uint32_t> birds;
    *birds = SerpentTuning::birds ? uint32_t(SerpentTuning::birds) : kStageTable[stage].birds;
    choose_flock();
    // NOLINTNEXTLINE(clang-analyzer-core.CallAndMessage): inside the table, unless Tuning.xml names a flock that does not exist
    if (Entity* const flock = find_entity(kFlocks[chosen])) {
        uint32_t tanks = 0;
        for (const auto& tank : clusters[chosen / 2].tanks) tanks += !tank->destroyed();
        if (*birds > tanks) *birds = tanks;
        if (*birds) {
            flock->receive("Activate"_id, guest::to_guest(&*birds));
            (*original::used_flocks)[chosen] = 1;
            ++flocks;
            play("NucD_Raptor_Spawned"_id);
        }
    }
    chosen = kNone;
}
void NuclearD::flock_dead() {
    const uint32_t enough = SerpentTuning::flocks ? uint32_t(SerpentTuning::flocks) : kStageTable[stage].flocks;
    if (flocks < enough) return;
    if (Fighter* const serpent = the_serpent()) serpent->order(0x8466f62, 0);
    diving = 0;
    if (++stage >= kStages) stage = kStages - 1;
    flocks = 0;
}
void NuclearD::call_flock() {
    if (Fighter* const serpent = the_serpent()) serpent->order("spawnFireRaptor"_id, 0);
    diving = 0;
    dive_clock = 0;
}
void NuclearD::update_dive(float seconds) {
    if (!diving) return;
    const float pause = SerpentTuning::pause == 0 ? kStageTable[stage].pause : float(SerpentTuning::pause);
    if (pause <= dive_clock) {
        if (Fighter* const serpent = the_serpent()) serpent->order("spawnFireRaptor"_id, 0);
        dive_clock = 0;
        diving = 0;
    } else dive_clock = float(x87(seconds) + dive_clock);
}
void NuclearD::tank_destroyed() {
    if (lost) return;
    for (Cluster& c : clusters) {
        if (c.destroyed) continue;
        bool all = true;
        for (const auto& tank : c.tanks) all = all && tank->destroyed();
        if (all) c.destroyed = 1;
    }
    static const float kHundred = 100.0f;
    const float before = radiation;
    ++tanks_lost;
    radiation = float(x87(kHundred) / uint32_t(SerpentTuning::tanks_to_lose) * tanks_lost);
    hud::ally_health(radiation);
    const int32_t level = int32_t(float(x87(radiation) * kTenth));
    if (int32_t(float(x87(before) * kTenth)) != level) {
        radiation_level = uint32_t(level);
        constexpr uint32_t kWarnings[] = {"RadiationLevelWarning1"_id, "RadiationLevelWarning2"_id, "RadiationLevelWarning3"_id, "RadiationLevelWarning4"_id,
            "RadiationLevelWarning5"_id, "RadiationLevelWarning6"_id, "RadiationLevelWarning7"_id, "RadiationLevelWarning8"_id, "RadiationLevelWarning9"_id};
        if (!*original::scene_runs && uint32_t(level) - 1 < std::size(kWarnings)) play(kWarnings[level - 1]);
    }
    if (tanks_lost >= SerpentTuning::tanks_to_lose) {
        lost = 1;
        play("MissionFailed"_id);
        return;
    }
    if (tanks_lost == 1) play("RadiationWarning"_id);
    play("TankDestroyed"_id);
}
// The birds fly out of the serpent.
void NuclearD::put_bird(Entity* bird) {
    Fighter* const serpent = the_serpent();
    if (!serpent) return;
    const uint32_t skeleton = original::skeleton(serpent->model());
    StackMatrix bone;
    original::bone_matrix(skeleton, original::find_bone(skeleton, "RaptorGen"_id), bone.get(), 0);
    port::Temporary<Vector> place;
    const Vector& at = bone.get()->row[3];
    *place = {at.x, at.y, at.z, 0};
    port::garbage(&place->w, 4);
    bird->set_position(&*place);
    bird->set_orientation(bone.get());
}
void NuclearD::forget_progress() {
    pyro = {};
    lost = won = serpent_dead = ambient_music = combat_music = cleared_a4 = tanks_lost = 0;
    radiation = 0;
    radiation_level = stage = flocks = 0;
    first = 1;
    chosen = kNone;
    for (Cluster& c : clusters) c.destroyed = 0;
}
bool NuclearD::reported(const Notice& n) {
    if (n.name == report::member_added) {
        if (!lost && !won) put_bird(n.object<Entity>(1));
        return true;
    }
    if (n.name != report::group_all_dead) return false;
    if (lost || won) return true;
    const uint32_t group = n.id();
    if (group == kSerpent) serpent_dead = 1;
    if (std::find(std::begin(kFlocks), std::end(kFlocks), group) == std::end(kFlocks)) return true;
    ++dead_flocks;
    if (Entity* const flock = find_entity(group)) {
        flock->receive("Reset"_id);
        flock->receive("Deactivate"_id);
    }
    if (dead_flocks >= (SerpentTuning::birds ? uint32_t(SerpentTuning::birds) : kStageTable[stage].birds)) {
        dead_flocks = 0;
        diving = 1;
        free_flocks();
        flock_dead();
    }
    return true;
}
void NuclearD::update_music() {
    static const float kThird = 0.33f, kTwoThirds = 0.67f;
    float now = 0, most = 0;
    if (Fighter* const serpent = the_serpent()) {
        now = float(serpent->health.current());
        most = float(serpent->health.maximum());
    }
    if (!combat_music && (radiation_level >= 6 || x87(most) * kThird >= now)) {
        play("ChangeCombatMusic"_id);
        combat_music = 1;
    } else if (!ambient_music && (radiation_level >= 3 || x87(most) * kTwoThirds >= now)) {
        play("ChangeAmbMusic"_id);
        ambient_music = 1;
    }
}
bool NuclearD::always(const Notice& n) {
    switch (n.event) {
    case Event::Enter: {
        provide({"NucD_FuelTankDestroyed", "NucD_FSDistanceTrigger", "ScriptMessageManager"});
        forget_progress();
        const uint32_t* name = kTankNames;
        for (Cluster& c : clusters)
            for (auto& tank : c.tanks) {
                tank = keep(require_target(*name++));
                tank->receive("EnableRadar"_id);
            }
        prepare_flocks();
        listen_to_group(kSerpent);
        show_radiation(radiation);
        hud::boss_bars(true, false);
        return true;
    }
    case Event::Update:
        update_music();
        if (!pyro) {
            pyro = keep(group_slot(require_group("AIGroup_Pyro"_id), 0));
            if (pyro) {
                pyro->on_radar = 0;
                pyro->definition->shows_health = 0;
            }
        }
        return true;
    case Event::Reset:
        forget_progress();
        for (const uint32_t name : kFlocks)
            if (Entity* const flock = find_entity(name)) flock->receive("Despawn"_id);
        free_flocks();
        play("LevelReset"_id);
        show_radiation(radiation);
        return true;
    case Event::Leave:
        withdraw({"NucD_FuelTankDestroyed", "NucD_FSDistanceTrigger", "ScriptMessageManager"});
        ignore_groups(kFlocks);
        ignore_group(kSerpent);
        hud::show_ally(false);
        return true;
    case Event::Report: return reported(n);
    case Event::Call:
        switch (n.name) {
        case "NucD_FuelTankDestroyed"_id: tank_destroyed(); return true;
        case "ScriptMessageManager"_id:
            if (lost || won || n.id() != "ReleaseSpawn"_id) return true;
            first = 0;
            send_flock();
            return true;
        case "NucD_FSDistanceTrigger"_id:
            if (!lost && !won && diving) call_flock();
            return true;
        }
        return false;
    }
    return false;
}
bool NuclearD::on(int32_t in, const Notice& n) {
    if (in < 0) return always(n);
    if (in > 0) return false;
    if (n.event == Event::Update && !lost && !won) {
        if (serpent_dead) {
            won = 1;
            play("MissionComplete"_id);
        } else update_dive(n.seconds());
    }
    return n.event != Event::Report && n.event != Event::Call;
}
} // namespace xmn::heroes
