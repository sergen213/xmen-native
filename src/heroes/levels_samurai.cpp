// Japan with Wolverine: the gate of the castle, the garden, the door, Lady Deathstrike again, the Silver Samurai.
#include "heroes/levels.h"
#include "heroes/original.h"

namespace xmn::heroes {
// ==== SamuraiA ===============================================================================================
namespace {
constexpr uint32_t kGateWaves[] = {"AIGroup_Wave01"_id, "AIGroup_Wave02"_id, "AIGroup_Wave03"_id, "AIGroup_Wave04"_id, "AIGroup_Wave05"_id, "AIGroup_Wave06"_id, "AIGroup_Wave07"_id,
    "AIGroup_Wave08"_id, "AIGroup_Wave09"_id, "AIGroup_Wave10"_id, "AIGroup_Wave11"_id, "AIGroup_Wave12"_id, "AIGroup_Wave13"_id, "AIGroup_Wave14"_id, "AIGroup_Wave15"_id,
    "AIGroup_Wave16"_id, "AIGroup_Wave17"_id, "AIGroup_Wave18"_id, "AIGroup_Wave19"_id, "AIGroup_Wave20"_id, "AIGroup_wave05B"_id, "AIGroup_wave3B"_id, "AIGroup_wave05C"_id};
auto& gate() { return *original::samurai_a; }
auto& gate_settings() { return *original::samurai_a_settings; }
}
void SamuraiA::forget_progress() {
    auto& s = gate_settings();
    s.ready = 0;
    gate().dead_groups = gate().kills = gate().gate_entered = 0;
    s.wave_1_said = s.wave_2_said = s.gatehouse_said = 1; // until the timers allow them
}
bool SamuraiA::on(int32_t in, const Notice& n) {
    if (in == 0) {
        if (n.event != Event::Enter) return false;
        provide({"funcVOStart", "funcVOWaveOne", "funcVOWaveTwo", "funcVOOneMan", "funcVOGatehouse", "funcSamuraiAGateEnter", "funcGateHint"});
        go(1);
        return true;
    }
    if (in != 1) return false;
    auto& g = gate();
    switch (n.event) {
    case Event::Enter:
        listen_to_groups(kGateWaves);
        call_later(1, "funcVOStart"_id);
        play_later(3, "VO_Wolverine_Handle"_id);
        play_later(10, "SamuraiA_CmbMusic"_id);
        play("SamuraiA_MissionObjective"_id);
        play("SamuraiA_CastleGuardsObjective"_id);
        return true;
    case Event::Update: update(); return true;
    case Event::Reset:
        forget_progress();
        play("Reset_Level"_id);
        go(1);
        return true;
    case Event::Leave:
        forget_progress();
        ignore_groups(kGateWaves);
        return true;
    case Event::Report:
        if (n.name == report::member_removed) {
            switch (++g.kills) {
            case 5: play("VO_Wolverine_Kill5"_id); break;
            case 11: play("VO_Wolverine_Kill11"_id); break;
            case 17: play("VO_Wolverine_Kill17"_id); break;
            case 23: play("VO_Wolverine_Kill23"_id); break;
            }
            return true;
        }
        if (n.name != report::group_all_dead) return false;
        if (gate_settings().ready) group_dead();
        return true;
    case Event::Call:
        switch (n.name) {
        case "funcVOStart"_id: say("AIGroup_Wave01"_id, "Vox_samuraia_hydbru_1030"_id); return true;
        case "funcVOWaveOne"_id: gate_settings().wave_1_said = 0; return true;
        case "funcVOWaveTwo"_id: gate_settings().wave_2_said = 0; return true;
        case "funcVOGatehouse"_id: gate_settings().gatehouse_said = 0; return true;
        case "funcVOOneMan"_id: say("AIGroup_Wave02"_id, "Vox_samuraia_hyd_1030"_id); return true;
        case "funcSamuraiAGateEnter"_id: g.gate_entered = 1; return true;
        case "funcGateHint"_id:
            if (!g.gate_entered) play("SamuraiA_GateOpenObjective"_id);
            return true;
        }
        return false;
    }
    return false;
}
void SamuraiA::update() {
    auto& s = gate_settings();
    if (!s.ready) s.ready = 1;
    switch (gate().dead_groups) {
    case 0:
        if (s.wave_1_said) return;
        s.wave_1_said = 1;
        say("AIGroup_Wave01"_id, 0x3c9dbc5);
        call_later(10, "funcVOWaveOne"_id);
        return;
    case 3:
        if (s.gatehouse_said) return;
        s.gatehouse_said = 1;
        say("AIGroup_Wave04"_id, 0xa834495);
        play_later(2.5f, "VO_Wolverine_Gatehouse"_id);
        return;
    case 6:
        if (s.wave_2_said) return;
        s.wave_2_said = 1;
        say("AIGroup_Wave06"_id, 0x3c9f05f);
        return;
    }
}
void SamuraiA::group_dead() {
    switch (++gate().dead_groups) {
    case 4:
        play_later(2.5f, "SamuraiA_GatehouseObjective"_id);
        call_later(5, "funcVOOneMan"_id);
        break;
    case 5: call_later(3, "funcVOGatehouse"_id); break;
    case 8:
        play("SamuraiA_CourtyardObjective"_id);
        call_later(10, "funcVOWaveTwo"_id);
        break;
    case 21:
        play("SamuraiA_CastleGuardsComplete"_id);
        play_later(3, "IGC_Courtyard_Door"_id);
        play_later(5, "VO_Wolverine_PopUp"_id);
        call_later(30, "funcGateHint"_id);
        break;
    case 23: play("SamuraiA_MissionComplete"_id); break;
    }
}

// ==== SamuraiB: beat down the door while Hydra defends it ====================================================
namespace {
struct DoorTuning {
    static constexpr original::Tuning<float> next_at_first{0x8c4dc8}, next_at_second{0x8c4de0}; // percent
    static constexpr original::Tuning<float> heals_to_first{0x8c4df8}, heals_to_second{0x8c4e10};
};
constexpr uint32_t kDoorWaves[] = {"AIGroup_Wave01"_id, "AIGroup_Wave02"_id, "AIGroup_Wave03"_id, "AIGroup_Wave04"_id, "AIGroup_Wave05"_id, "AIGroup_Wave06"_id, "AIGroup_Wave07"_id,
    "AIGroup_Wave08"_id, "AIGroup_Wave09"_id, "AIGroup_Wave10"_id, "AIGroup_Wave11"_id, "AIGroup_Wave12"_id, "AIGroup_Wave13"_id, "AIGroup_Start"_id};
const float kHundred = 100, kHundredth = 0.01f;
auto& door() { return *original::samurai_b; }
auto& door_settings() { return *original::samurai_b_settings; }

// The door heals, but not above what it had at the start of the phase.
void limit_door() {
    HealthState* const state = door().door->health.state();
    state->set(float(door().door->health.maximum() * door_settings().most * kHundredth));
}
template <size_t N> bool all_dead(const uint32_t (&groups)[N]) {
    for (const uint32_t g : groups) if (as<Group>(find_entity(g))->living) return false;
    return true;
}
}
void SamuraiB::forget_progress() { door().open = door().groups_disabled = door().next_phase = door().dead_groups = 0; }
bool SamuraiB::on(int32_t in, const Notice& n) {
    auto& s = door_settings();
    switch (in) {
    case kAlways: return always(n);
    case Intact:
        if (n.event == Event::Enter) {
            play("IGC_Intro"_id);
            play_later(1, "SamuraiB_MissionObjective"_id);
            play("SamuraiB_HydraObjective"_id);
            play("LevelStart"_id);
            s.most = kHundred;
            return true;
        }
        if (n.event == Event::Update && s.percent < DoorTuning::next_at_first) go(Damaged);
        return n.event == Event::Update || n.event == Event::Leave;
    case Damaged:
        if (n.event == Event::Enter) s.most = DoorTuning::heals_to_first;
        if (n.event == Event::Update && s.percent < DoorTuning::next_at_second) go(Weak);
        return n.event == Event::Enter || n.event == Event::Update || n.event == Event::Leave;
    case Weak:
        if (n.event == Event::Enter) s.most = DoorTuning::heals_to_second;
        if (n.event == Event::Update && zge::absolute(s.percent) < 1e-05f) {
            door().open = 1;
            play("SamuraiB_MissionComplete"_id);
            go(Open);
        }
        return n.event == Event::Enter || n.event == Event::Update || n.event == Event::Leave;
    case Open:
        if (n.event == Event::Enter) {
            s.most = 0;
            hud::show_boss(false);
        }
        return n.event == Event::Enter || n.event == Event::Update || n.event == Event::Leave;
    }
    return false;
}
bool SamuraiB::always(const Notice& n) {
    auto& d = door();
    auto& s = door_settings();
    switch (n.event) {
    case Event::Enter:
        provide({"funcWindOneVORespawn", "funcWindTwoVORespawn", "funcWindThreeVORespawn", "funcHydVODefend"});
        hud::show_boss(true);
        hud::boss_picture("INGAME.HUD_BossIMG_SBDoor");
        hud::boss_bars(true, false);
        d.door = keep(static_cast<Destructible*>(require_entity("Destructible_ForceField01"_id, Kind::Destructible)));
        {
            HealthState* const state = d.door->health.state();
            original::choose_damage_rule(state, 2);
            original::set_damage_rule(state, 2, 1, 1, 0, -5, 1, 0, 1);
        }
        listen_to_groups(kDoorWaves);
        return true;
    case Event::Update: {
        const float now = float(d.door->health.current());
        const x87 percent = x87(now) / d.door->health.maximum() * kHundred;
        s.percent = float(percent);
        if (percent > s.most) {
            limit_door();
            s.percent = s.most;
        }
        hud::boss_health(s.percent, 0);
        if (!d.open) return true;
        if (!d.groups_disabled) {
            d.groups_disabled = 1;
            play("Disable_Groups"_id);
        }
        if (d.open && !d.next_phase && all_dead(kDoorWaves)) {
            d.next_phase = 1;
            play("Spawn_NextPhase"_id);
        }
        return true;
    }
    case Event::Reset:
        play("Reset_Level"_id);
        forget_progress();
        s.percent = s.most = kHundred;
        limit_door();
        hud::show_boss(true);
        go(Intact);
        return true;
    case Event::Leave:
        ignore_groups(kDoorWaves);
        forget_progress();
        hud::show_boss(false);
        return true;
    case Event::Call:
        switch (n.name) {
        case "funcWindOneVORespawn"_id: say("AIGroup_Wave03"_id, 0xeb3cdae); return true;
        case "funcWindTwoVORespawn"_id: say("AIGroup_Wave04"_id, 0xeb3cdae); return true;
        case "funcWindThreeVORespawn"_id: say("AIGroup_Wave05"_id, 0xeb3cdae); return true;
        case "funcHydVODefend"_id: say("AIGroup_Wave02"_id, 0x9f39db4); return true;
        }
        return false;
    case Event::Report:
        if (n.name != report::group_all_dead) return false;
        if (n.id() == "AIGroup_Wave13"_id) play("SamuraiB_HydraComplete"_id);
        if (++d.dead_groups == 2) play_later(2.5f, "VO_HydraWind_Second"_id);
        return true;
    }
    return false;
}

// ==== SamuraiC: the garden with its two gazebos ==============================================================
namespace {
constexpr uint32_t kGardenGroups[] = {"AIGroup_Wave01"_id, "AIGroup_waveEnd01"_id, "AIGroup_FirstNex01"_id, "AIGroup_FirstNex02"_id, "AIGroup_FirstNex03"_id, "AIGroup_FirstNex04"_id,
    "AIGroup_FirstNex05"_id, "AIGroup_FirstNex06"_id, "AIGroup_FirstNex07"_id, "AIGroup_FirstNex08"_id, "AIGroup_FirstNex09"_id, "AIGroup_SecondNex01"_id, "AIGroup_SecondNex02"_id,
    "AIGroup_SecondNex03"_id, "AIGroup_SecondNex04"_id, "AIGroup_SecondNex05"_id, "AIGroup_SecondNex06"_id, "AIGroup_SecondNex07"_id, "AIGroup_SecondNex08"_id, "AIGroup_SecondNex09"_id,
    "AIGroup_Wave08"_id, "AIGroup_Wave10"_id, "AIGroup_Wave09"_id, "AIGroup_Wave11"_id, "AIGroup_waveEnd02"_id};
constexpr uint32_t kFirstGazebo[] = {"AIGroup_FirstNex01"_id, "AIGroup_FirstNex02"_id, "AIGroup_FirstNex03"_id, "AIGroup_FirstNex04"_id, "AIGroup_FirstNex05"_id, "AIGroup_FirstNex06"_id,
    "AIGroup_FirstNex07"_id, "AIGroup_FirstNex08"_id, "AIGroup_FirstNex09"_id};
constexpr uint32_t kSecondGazebo[] = {"AIGroup_SecondNex01"_id, "AIGroup_SecondNex02"_id, "AIGroup_SecondNex03"_id, "AIGroup_SecondNex04"_id, "AIGroup_SecondNex05"_id,
    "AIGroup_SecondNex06"_id, "AIGroup_SecondNex07"_id, "AIGroup_SecondNex08"_id, "AIGroup_SecondNex09"_id};
auto& garden() { return *original::samurai_c; }
auto& garden_settings() { return *original::samurai_c_settings; }
}
void SamuraiC::forget_progress() {
    auto& g = garden();
    g.dead_groups = g.panels = g.first_off = g.first_done = g.second_off = g.second_done = 0;
    garden_settings() = {2, 7, 2};
    g.through_gate = g.last_groups = 0;
}
bool SamuraiC::on(int32_t in, const Notice& n) {
    if (in == 0) {
        if (n.event != Event::Enter) return false;
        provide({"funcGazeboPanelDestroyed", "funcGazeboSurge", "funcGazeboIdle", "funcThroughGate", "funcGateHint", "funcHydraGateHint", "funcPowerPylonDead", "funcNexusAGroup",
            "funcNexusBGroup"});
        go(1);
        return true;
    }
    if (in != 1) return false;
    auto& g = garden();
    switch (n.event) {
    case Event::Enter:
        play("SamuraiC_EnterObjective"_id);
        play("SamuraiC_DefeatGardenObjective"_id);
        listen_to_groups(kGardenGroups);
        play("VO_Hyd_InSight"_id);
        return true;
    case Event::Update:
        if (!g.first_done && g.first_off && all_dead(kFirstGazebo)) {
            play("SamuraiC_NexusAComplete"_id);
            play_later(3, "SamuraiC_RockOpenObjective"_id);
            play_later(2, "IGC_GazeboDestroy01"_id);
            g.first_done = 1;
        }
        if (!g.second_done && g.second_off && all_dead(kSecondGazebo)) {
            play("SamuraiC_NexusBComplete"_id);
            play_later(3, "SamuraiC_CastleGateObjective"_id);
            play_later(2, "IGC_GazeboDestroy02"_id);
            g.second_done = 1;
        }
        return true;
    case Event::Reset:
        forget_progress();
        play("Reset_Level"_id);
        go(1);
        return true;
    case Event::Leave:
        forget_progress();
        ignore_groups(kGardenGroups);
        return true;
    case Event::Report:
        if (n.name != report::group_all_dead) return false;
        if (++g.dead_groups == 3) {
            play("SamuraiC_DefeatGardenComplete"_id);
            play_later(1, "OpenDoors01"_id);
            call_later(20, "funcGateHint"_id);
        }
        if (g.second_done && ++g.last_groups == 4) {
            play("SamuraiC_EnterComplete"_id);
            play_later(2, "IGC_WindDead"_id);
        }
        return true;
    case Event::Call: return called(n);
    }
    return false;
}
bool SamuraiC::called(const Notice& n) {
    auto& g = garden();
    switch (n.name) {
    case "funcGazeboPanelDestroyed"_id: panel_destroyed(); return true;
    case "funcGazeboIdle"_id:
        if (g.second_off) return true;
        play("GazeboB_Disable"_id);
        g.surge_timer = call_later(garden_settings().idle, "funcGazeboSurge"_id);
        return true;
    case "funcGazeboSurge"_id:
        if (g.second_off) return true;
        play("GazeboB_Enable"_id);
        g.surge_timer = call_later(garden_settings().surge, "funcGazeboIdle"_id);
        return true;
    case "funcThroughGate"_id:
        g.through_gate = 1;
        call_later(20, "funcPowerPylonDead"_id);
        return true;
    case "funcGateHint"_id:
        if (!g.through_gate) play("SamuraiC_GardenGateObjective"_id);
        return true;
    case "funcHydraGateHint"_id:
        if (g.dead_groups < 2) play("SamuraiC_DefeatHydraObjective"_id);
        return true;
    case "funcPowerPylonDead"_id:
        if (!g.panels) play("SamuraiC_PowerPylonObjective"_id);
        return true;
    case "funcNexusAGroup"_id:
        if (!g.first_off) play("Enable_NexusAGroup"_id);
        return true;
    case "funcNexusBGroup"_id:
        if (!g.second_off) play("Enable_NexusBGroup"_id);
        return true;
    }
    return false;
}
// Eight panels belong to each gazebo. The first one runs a little longer after every panel, the second one changes its rhythm.
void SamuraiC::panel_destroyed() {
    auto& g = garden();
    auto& s = garden_settings();
    ++g.panels;
    if (g.panels == 8) {
        g.first_off = 1;
        play("DisableNexusAGuards"_id);
        play("Disable_NexusAActivation"_id);
        if (g.first_timer) cancel(g.surge_timer);  // the other timer: the original does so
    }
    if (g.panels == 16) {
        g.second_off = 1;
        play("GazeboB_Disable"_id);
        play("DisableNexusBGuards"_id);
        play("Disable_NexusBActivation"_id);
    }
    if (!g.first_off) {
        play("GazeboA_Enable"_id);
        g.first_timer = play_later(s.first_runs, "GazeboA_Disable"_id);
        s.first_runs += 2;
        if (!g.first_off) return;
    }
    if (g.surge_timer) cancel(g.surge_timer);
    switch (g.panels) {
    case 9: s.idle = 7; s.surge = 3; break;
    case 10: s.idle = 6; s.surge = 4; break;
    case 11: s.idle = 6; s.surge = 5; break;
    case 12:
    case 13: s.idle = 5; s.surge = 6; break;
    case 14: s.idle = 4; s.surge = 7; break;
    case 15: s.idle = 3; s.surge = 8; break;
    }
    if (!g.second_off) call("funcGazeboSurge"_id);
}

// ==== SamuraiE: Lady Deathstrike on the balcony and on the platform ==========================================
namespace {
constexpr uint32_t kStrike = "AIGroup_Deathstrike"_id;
constexpr uint32_t kStrikeWaves[] = {"AIGroup_Wave01"_id, "AIGroup_Wave02"_id, kStrike, "AIGroup_Wave03"_id, "AIGroup_Wave04"_id};
const float kFourFifths = 0.8f, kTwoFifths = 0.4f;
auto& duel() { return *original::samurai_e; }
Fighter* duellist() { return as<Fighter>(find_entity(duel().deathstrike)); }
void put_at(Fighter* f, uint32_t trigger, bool set) {
    port::Temporary<Vector> place;
    read_position(as<Trigger>(find_entity(trigger)), &*place);
    f->teleport(&*place);
    if (set) f->set_position(&*place);
}
}
void SamuraiE::forget_progress() { duel().spawned = duel().retreated = duel().dead_groups = duel().below_80 = duel().on_platform = 0; }
bool SamuraiE::on(int32_t in, const Notice& n) {
    switch (in) {
    case kAlways:
        if (n.event != Event::Call || n.name != "ScriptMessageManager"_id) return false;
        if (n.id() == "BossDeath"_id) play("SamuraiE_MissionComplete"_id);
        return true;
    case 0:
        if (n.event != Event::Enter) return false;
        provide({"funcSamuraiETeleportPlatform", "funcSamuraiETeleportBalcony", "funcDeathstrikeOff", "funcDeathstrikeOn", "funcDeathstrikeVOTaunt", "funcDeathstrikeVOJumpPlatform",
            "funcDeathstrikeVOShoot", "funcSoldierVOYes", "funcSoldierVOVentilate", "ScriptMessageManager"});
        hud::boss_bars(true, false);
        go(1);
        return true;
    case 1: return fighting(n);
    }
    return false;
}
bool SamuraiE::fighting(const Notice& n) {
    auto& d = duel();
    switch (n.event) {
    case Event::Enter:
        listen_to_groups(kStrikeWaves);
        hud::show(hud::Panel::Boss, true);
        hud::show_boss(true);
        listen_to_spawn("AISpawn_Deathstrike"_id);
        play("Spawn_Deathstrike"_id);
        play("VO_Wolverine_Claws"_id);
        play("SamuraiE_MissionObjective"_id);
        return true;
    case Event::Update: return true;
    case Event::Reset:
        play("Reset_Level"_id);
        forget_progress();
        go(1);
        return true;
    case Event::Leave:
        forget_progress();
        ignore_damage(d.deathstrike);
        ignore_spawn("AISpawn_Deathstrike"_id);
        ignore_groups(kStrikeWaves);
        return true;
    case Event::Report: return reported(n);
    case Event::Call:
        switch (n.name) {
        case "funcSamuraiETeleportPlatform"_id: {
            Fighter* const f = duellist();
            put_at(f, "Trigger_DeathstrikePlatform"_id, true);
            camera_leaves(f);
            hud::show(hud::Panel::Boss, false);
            d.on_platform = 1;
            return true;
        }
        case "funcSamuraiETeleportBalcony"_id:
            put_at(duellist(), "Trigger_DeathstrikeBalcony"_id, true);
            d.on_platform = 0;
            return true;
        case "funcDeathstrikeOff"_id:
            if (Group* const g = as<Group>(find_entity(kStrike)))
                if (Fighter* const f = living_member(g, 0)) {
                    f->behaviour->allowed = 0x1c;
                    camera_leaves(f);
                    original::stop_action(f->actions.get());
                }
            return true;
        case "funcDeathstrikeOn"_id:
            if (Group* const g = as<Group>(find_entity(kStrike)))
                if (Fighter* const f = living_member(g, 0)) f->behaviour->allowed = 0xf140;
            hud::show(hud::Panel::Boss, true);
            hud::show_boss(true);
            return true;
        case "funcDeathstrikeVOTaunt"_id:          // the scripts call them, but nothing is left of them
        case "funcDeathstrikeVOJumpPlatform"_id:
        case "funcDeathstrikeVOShoot"_id:
        case "funcSoldierVOYes"_id:
        case "funcSoldierVOVentilate"_id: return true;
        }
        return false;
    }
    return false;
}
bool SamuraiE::reported(const Notice& n) {
    auto& d = duel();
    switch (n.name) {
    case report::group_all_dead:
        switch (++d.dead_groups) {
        case 1:
            play("Spawn_Bruiser"_id);
            play_later(0.5f, "VO_Deathstrike_Same"_id);
            play_later(4.5f, "VO_Wolverine_Kid"_id);
            break;
        case 2:
            play_later(0.5f, "VO_Deathstrike_Warrior"_id);
            play_later(5, "VO_Wolverine_Dead"_id);
            break;
        case 3:
            play_later(0.5f, "VO_Deathstrike_Taunt"_id);
            play_later(2, "VO_Wolverine_Tag"_id);
            break;
        case 4: {
            play("SamuraiE_BalconyComplete"_id);
            play_later(4, "IGC_Deathstrike_Balcony"_id);
            Fighter* const f = duellist();
            f->set_health(float(f->health.maximum() * kFourFifths));
            break;
        }
        }
        return true;
    case report::damage:
        if (Fighter* const f = fighter_with(n.object<Health>(0))) {
            // Below two fifths she flees to the platform, but not while Wolverine holds her.
            const x87 now = int32_t(float(f->health.current())), maximum = int32_t(float(f->health.maximum()));
            if (now < kFourFifths * maximum && !d.below_80) d.below_80 = 1;
            if (now < kTwoFifths * maximum && !d.retreated && the_hero()->commands->current != 9) {
                play_later(0.5f, "IGC_Deathstrike_Platform"_id);
                play_later(2, "SamuraiE_BalconyObjective"_id);
                play_later(2, "SamuraiE_RetreatObjective"_id);
                d.retreated = 1;
            }
        }
        return true;
    case report::entity_spawned:
        d.deathstrike = n.object<Entity>(1)->name;
        listen_to_damage(d.deathstrike);
        d.spawned = 1;
        camera_follows(as<Fighter>(n.object<Entity>(1)));
        return true;
    }
    return false;
}

// ==== SamuraiF: the Silver Samurai, who leaves the fight to his men twice ====================================
namespace {
constexpr uint32_t kSamuraiGroups[] = {"AIGroup_SilverSamurai"_id, "AIGroup_Wind"_id, "AIGroup_WindB"_id};
auto& last_duel() { return *original::samurai_f; }
uint32_t& last_duel_ready() { return *original::samurai_f_ready; }
void warp_wolverine(uint32_t trigger) {
    port::Temporary<Vector> place;
    Entity* const to = as<Trigger>(find_entity(trigger));
    Entity* const face = as<Trigger>(find_entity("Trigger_WarpPlayerFace"_id));
    read_position(to, &*place);
    Hero* const hero = the_hero();
    port::virtual_call<void>(hero, 23, &*place);
    original::look_at(hero, face, 0);
}
}
void SamuraiF::forget_progress() { last_duel_ready() = last_duel().dead_men = last_duel().phase = 0; }
bool SamuraiF::on(int32_t in, const Notice& n) {
    switch (in) {
    case kAlways: return always(n);
    case 0:
        if (n.event != Event::Enter) return false;
        provide({"ScriptMessageManager", "funcSamuraiFTeleport", "funcSamuraiFEndState", "funcTeleportWolverine01", "funcTeleportWolverine02"});
        hud::boss_bars(true, false);
        go(1);
        return true;
    case 1: return fighting(n);
    case 2: return n.event == Event::Enter || n.event == Event::Update || n.event == Event::Reset || n.event == Event::Leave;
    }
    return false;
}
bool SamuraiF::always(const Notice& n) {
    auto& d = last_duel();
    if (n.event != Event::Report) return false;
    switch (n.name) {
    case report::member_removed:
        ++d.dead_men;
        if (d.phase == 1) {
            if (d.dead_men == 1) play("VO_SilverSamurai_FirstQuarter"_id);
            if (d.dead_men == 2) play("VO_Wolverine_FirstWaveEnd"_id);
            if (d.dead_men == 3) play("VO_SilverSamurai_FirstEnd"_id);
            if (d.dead_men == 4) {
                say("AIGroup_Wind"_id, int32_t(next_random()) < 0 ? "Vox_samuraif_hyd_0005"_id : "Vox_samuraif_hyd_0010"_id);
                play("SamuraiF_ReturnObjective"_id);
                play("Wind_Reset"_id);
                play("SamuraiF_FirstWindComplete"_id);
                come_back();
            }
        }
        if (d.phase == 3) {
            if (d.dead_men == 2) play("VO_SilverSamurai_SecondQuarter"_id);
            if (d.dead_men == 3) play("VO_SilverSamurai_SecondHalf"_id);
            if (d.dead_men == 5) play("VO_Wolverine_SecondWaveEnd"_id);
            if (d.dead_men == 6) {
                say("AIGroup_WindB"_id, int32_t(next_random()) < 0 ? "Vox_samuraif_hyd_0015"_id : "Vox_samuraif_hyd_0020"_id);
                play("WindB_Reset"_id);
                play("SamuraiF_SecondWindComplete"_id);
                play("SamuraiF_ReturnAgainObjective"_id);
                play("VO_Wolverine_StageTwo"_id);
                come_back();
            }
        }
        return true;
    case report::entity_spawned:
        d.samurai = n.object<Entity>(1)->name;
        listen_to_damage(d.samurai);
        return true;
    case report::damage: return true;
    }
    return false;
}
void SamuraiF::come_back() {
    ++last_duel().phase;
    if (!last_duel_ready()) return;
    if (Fighter* const f = as<Fighter>(find_entity(last_duel().samurai))) f->receive(0x17b87c7);
}
bool SamuraiF::fighting(const Notice& n) {
    auto& d = last_duel();
    switch (n.event) {
    case Event::Enter:
        listen_to_groups(kSamuraiGroups);
        listen_to_spawn("AISpawn_SilverSamurai"_id);
        play("Spawn_SilverSamurai"_id);
        play("SamuraiF_MissionObjective"_id);
        return true;
    case Event::Update:
        if (!last_duel_ready()) last_duel_ready() = 1;
        return true;
    case Event::Reset:
        play("Reset_Level"_id);
        forget_progress();
        go(1);
        return true;
    case Event::Leave:
        forget_progress();
        if (as<Fighter>(find_entity(d.samurai))) ignore_damage(d.samurai);
        ignore_spawn("AISpawn_SilverSamurai"_id);
        ignore_groups(kSamuraiGroups);
        return true;
    case Event::Call:
        switch (n.name) {
        case "funcTeleportWolverine01"_id: warp_wolverine("Trigger_WarpPlayer01"_id); return true;
        case "funcTeleportWolverine02"_id: warp_wolverine("Trigger_WarpPlayer02"_id); return true;
        case "funcSamuraiFTeleport"_id: {
            port::Temporary<Vector> place;
            if (d.phase == 1 || d.phase == 3) read_position(as<Trigger>(find_entity(0xaea93e)), &*place);
            if (d.phase == 2 || d.phase == 4) read_position(as<Trigger>(find_entity("Trigger_SilverSamuraiPad"_id)), &*place);
            as<Fighter>(find_entity(d.samurai))->teleport(&*place);
            return true;
        }
        case "ScriptMessageManager"_id:
            if (!last_duel_ready()) return true;
            if (n.id() == "BossDeath"_id) play("IGC_Outro"_id);
            if (n.id() == "ReleaseSpawn"_id) withdrawn();
            return true;
        case "funcSamuraiFEndState"_id: go(2); return true;
        }
        return false;
    default: return false;
    }
}
void SamuraiF::withdrawn() {
    auto& d = last_duel();
    ++d.phase;
    d.dead_men = 0;
    if (d.phase == 1) {
        play("VO_SilverSamurai_Defend"_id);
        play_later(1, "SamuraiF_WithdrawnObjective"_id);
        play_later(3.5f, "IGC_FirstTeleport"_id);
        play_later(4, "SamuraiF_FirstWindObjective"_id);
        play_later(5.5f, "VO_Wolverine_BeginFirstWave"_id);
    }
    if (d.phase == 3) {
        play("VO_SilverSamurai_Protect"_id);
        play_later(2.5f, "IGC_SecondTeleport"_id);
        play_later(3, "SamuraiF_SecondWindObjective"_id);
    }
}
} // namespace xmn::heroes
