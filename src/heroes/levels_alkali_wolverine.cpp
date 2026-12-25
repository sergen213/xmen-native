// Alkali Lake with Wolverine: the Sentinel's transformers, the holding pens, Lady Deathstrike, the arena.
#include "heroes/levels.h"
#include "heroes/original.h"

namespace xmn::heroes {
namespace {
constexpr const char* kStormPicture = "INGAME.HUD_AllyImg_Storm";
template <size_t N> void reset_groups(const uint32_t (&groups)[N], size_t from = 0) {
    for (size_t i = from; i < N; ++i) if (Group* const g = as<Group>(find_entity(groups[i]))) g->reset();
}
}

// ==== AlkWOB: destroy four transformers that Storm can switch off for a short time ===========================
namespace {
constexpr uint32_t kTransformerWaves[] = {"AIGroup_Wave01"_id, "AIGroup_Wave02"_id, "AIGroup_Wave03"_id, "AIGroup_Wave04"_id, "AIGroup_Wave05"_id, "AIGroup_Wave06"_id,
    "AIGroup_Wave07"_id, "AIGroup_Wave08"_id, "AIGroup_Wave09"_id, "AIGroup_Wave10"_id, "AIGroup_Wave11"_id, "AIGroup_Wave12"_id, "AIGroup_Wave13"_id, "AIGroup_Wave14"_id,
    "AIGroup_Wave15"_id, "AIGroup_Wave16"_id};
// The order of play is transformer 1, 3, 4, 2.
struct Transformer {
    uint32_t place, turn_on, turn_off, explosion, attack;
};
constexpr Transformer kTransformers[4] = {
    {"TransformerOne"_id, "TurnOnTransformer01"_id, 0, "transExplosion01"_id, "AttackTransformer01"_id},
    {"TransformerFour"_id, "TurnOnTransformer03"_id, "TurnOffTransformer03"_id, "transExplosion03"_id, "AttackTransformer03"_id},
    {"TransformerTwo"_id, "TurnOnTransformer04"_id, "TurnOffTransformer04"_id, "transExplosion04"_id, "AttackTransformer04"_id},
    {"TransformerThree"_id, "TurnOnTransformer02"_id, "TurnOffTransformer02"_id, "transExplosion02"_id, "AttackTransformer02"_id},
};
auto& wob() { return *original::alk_wob; }
auto& wob_settings() { return *original::alk_wob_settings; }

void show_transformer(uint32_t which, bool on) { wob().markers[3 - which]->visible = on; }
}
void AlkWOB::end_head_damage() { for (Ptr<Director>& d : wob().head_damage) end(d); }

bool AlkWOB::on(int32_t in, const Notice& n) {
    switch (in) {
    case kAlways:
        if (n.event != Event::Reset && n.event != Event::Leave) return false;
        end_head_damage();
        return true;
    case 0:
        if (n.event != Event::Enter) return false;
        prepare();
        return true;
    case 1: return playing(n);
    }
    return false;
}
void AlkWOB::prepare() {
    provide({"funcInitializeVariables", "funcTransformerDead", "funcStormTransformerDead", "funcSentinelHeadDamage01", "funcAlkWOBSpawnRoomAOpen", "funcAlkWOBSpawnRoomAClose",
        "funcAlkWOBSpawnRoomA", "funcAlkWOBSpawnRoomBOpen", "funcAlkWOBSpawnRoomBClose", "funcAlkWOBSpawnRoomB", "funcSentinelTaunt"});
    hud::show_ally(true);
    hud::ally_picture(kStormPicture);
    hud::ally_bars(false, true);
    for (uint32_t i = 0; i < 4; ++i) {
        wob().markers[3 - i] = keep(new_marker(kTransformers[i].place, "DestroyTransformers"_id));
        show_transformer(i, false);
    }
    go(1);
}

bool AlkWOB::playing(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        listen_to_groups(kTransformerWaves);
        play_later(1, "AlkWOB_StormCall"_id);
        play_later(2, "AlkWOB_EliminateRest"_id);
        play_later(3, "VO_Sentinel_Access"_id);
        play_later(7, "VO_Sentinel_Wolverine"_id);
        wob().started = 1;
        for (uint32_t i = 0; i < 4; ++i) show_transformer(i, false);
        return true;
    case Event::Update: update(n.seconds()); return true;
    case Event::Reset:
        hud::show_ally(true);
        hud::ally_picture(kStormPicture);
        call("funcInitializeVariables"_id);
        reset_groups(kTransformerWaves);
        play("Reset_Level"_id);
        go(1);
        return true;
    case Event::Leave:
        call("funcInitializeVariables"_id);
        ignore_groups(kTransformerWaves);
        return true;
    case Event::Report:
        if (n.name != report::group_all_dead) return false;
        if (wob_settings().ready) wave_dead();
        return true;
    case Event::Call: return called(n);
    }
    return false;
}

// Storm keeps a transformer switched off for a while. When the player has not destroyed it by then, it runs again and the waves start anew.
void AlkWOB::update(float seconds) {
    auto& w = wob();
    auto& s = wob_settings();
    if (!s.ready) s.ready = 1;
    if (!s.transformers_on) {
        w.clock = w.clock + seconds;
        if (w.off_since == 0) w.off_since = w.clock;
        const auto off_for = [&] { return x87(w.clock) - w.off_since; };
        if (x87(s.warn_after) < off_for() && !w.warned && !w.destroyed_in_time) {
            play("VO_Storm_Warning"_id);
            w.warned = 1;
        }
        if (x87(s.on_again_after) < off_for()) {
            play_later(0.5f, "VO_Storm_Online"_id);
            s.transformers_on = 1;
            w.off_since = w.clock = 0;
            if (!w.destroyed_in_time) {
                --w.switched_off;
                restart_waves();
            }
            if (!w.destroyed) {
                const bool quick = s.next_hint_quick;
                play(quick ? "AlkWOB_DestroyQuick"_id : "AlkWOB_DestroyStorm"_id);
                s.next_hint_quick = !quick;
            }
        }
    }
    if (w.started && w.destroyed != 4 && !w.taunt_waiting) {
        w.taunt_waiting = 1;
        call_later(30, "funcSentinelTaunt"_id);
    }
}
// No mission of the campaign gets here in the recorded runs.
void AlkWOB::restart_waves() {
    auto& w = wob();
    const auto again = [&](std::initializer_list<uint32_t> resets, uint32_t spawn, uint32_t dead) {
        for (const uint32_t r : resets) play(r);
        w.dead_waves = dead;
        play(spawn);
    };
    // The original compares one after the other, but no case changes what the next one looks at.
    if (w.destroyed == 0 && w.dead_waves == 4) again({"Reset_Wave02"_id, "Reset_Wave03"_id, "Reset_Wave04"_id}, "SpawnWave02"_id, 1);
    else if (w.destroyed == 1 && w.dead_waves == 8) again({"Reset_Wave06"_id, "Reset_Wave07"_id, "Reset_Wave08"_id}, "SpawnWave06"_id, 5);
    else if (w.destroyed == 2 && w.dead_waves == 12) again({"Reset_Wave10"_id, "Reset_Wave11"_id, "Reset_Wave12"_id}, "SpawnWave10"_id, 9);
    else if (w.destroyed == 3) again({"Reset_Wave13"_id, "Reset_Wave14"_id, "Reset_Wave15"_id, "Reset_Wave16"_id}, "SpawnWave13"_id, 12);
    if (w.switched_off < 4) {
        play(kTransformers[w.switched_off].turn_on);
        show_transformer(w.switched_off, false);
    }
}
void AlkWOB::wave_dead() {
    auto& w = wob();
    const bool on = wob_settings().transformers_on;
    ++w.dead_waves;
    if (!w.first_wave_dead) {
        play("IGC_Transformer"_id);
        w.first_wave_dead = 1;
    }
    if (w.dead_waves == 3) {
        play(kTransformers[0].attack);
        play("IGC_TransformerDisabled"_id);
    }
    if (w.dead_waves == 4) {
        if (w.destroyed) play("SpawnWave05"_id);
        else if (on) {
            play("Reset_Wave02"_id);
            play("Reset_Wave03"_id);
            play("Reset_Wave04"_id);
            w.dead_waves = 1;
            play("SpawnWave02"_id);
        }
    }
    if (w.dead_waves == 7) play(kTransformers[1].attack);
    if (w.dead_waves == 8) {
        if (w.destroyed == 2) play("SpawnWave09"_id);
        if (w.destroyed == 1 && on) {
            play("Reset_Wave06"_id);
            play("Reset_Wave07"_id);
            play("Reset_Wave08"_id);
            w.dead_waves = 5;
            play("SpawnWave06"_id);
        }
    }
    if (w.dead_waves == 11) play(kTransformers[2].attack);
    if (w.dead_waves == 12) {
        if (w.destroyed == 3) play("SpawnWave13"_id);
        if (w.destroyed == 2 && on) {
            play("Reset_Wave10"_id);
            play("Reset_Wave11"_id);
            play("Reset_Wave12"_id);
            w.dead_waves = 9;
            play("SpawnWave10"_id);
        }
    }
    if (w.dead_waves == 16) play(kTransformers[3].attack);
}
bool AlkWOB::called(const Notice& n) {
    auto& w = wob();
    auto& s = wob_settings();
    switch (n.name) {
    case "funcInitializeVariables"_id:
        s.ready = 0;
        w.dead_waves = w.destroyed = w.switched_off = 0;
        w.destroyed_in_time = w.unknown_90 = 0;
        w.room_a_open = w.room_b_open = 0;
        w.first_wave_dead = w.unknown_a4 = w.started = w.taunt_waiting = 0;
        s.transformers_on = 1;
        s.next_hint_quick = 1;
        s.on_again_after = 26;
        s.warn_after = 18;
        w.off_since = w.clock = 0;
        return true;
    case "funcSentinelTaunt"_id:
        play("VO_Sentinel_Taunt"_id);
        w.taunt_waiting = 0;
        return true;
    case "funcSentinelHeadDamage01"_id: w.head_damage[0] = play_and_keep("SentinelHeadDamage_01"_id); return true;
    case "funcStormTransformerDead"_id: switched_off(); return true;
    case "funcAlkWOBSpawnRoomA"_id:
        if (w.room_a_open) play("Close_LabDoorRight"_id);
        return true;
    case "funcAlkWOBSpawnRoomAOpen"_id: w.room_a_open = 1; return true;
    case "funcAlkWOBSpawnRoomAClose"_id: w.room_a_open = 0; return true;
    case "funcAlkWOBSpawnRoomB"_id:
        if (w.room_b_open) play("Close_LabDoorLeft"_id);
        return true;
    case "funcAlkWOBSpawnRoomBOpen"_id: w.room_b_open = 1; return true;
    case "funcAlkWOBSpawnRoomBClose"_id: w.room_b_open = 0; return true;
    case "funcTransformerDead"_id: destroyed(); return true;
    }
    return false;
}
void AlkWOB::switched_off() {
    auto& w = wob();
    ++w.switched_off;
    wob_settings().transformers_on = 0;
    w.destroyed_in_time = w.warned = 0;
    w.off_since = w.clock = 0;
    if (w.switched_off == 1) {
        play_later(0.5f, "AlkWOB_TransformerDisabled"_id);
        show_transformer(0, true);
        return;
    }
    play("VO_Storm_Ready"_id);
    if (w.switched_off < 2 || w.switched_off > 4) return;
    play(kTransformers[w.switched_off - 1].turn_off);
    show_transformer(w.switched_off - 1, true);
}
void AlkWOB::destroyed() {
    auto& w = wob();
    auto& s = wob_settings();
    ++w.destroyed;
    s.on_again_after -= 2;                         // every time a little less
    s.warn_after -= 2;
    w.destroyed_in_time = 1;
    s.transformers_on = 1;
    if (w.destroyed < 1 || w.destroyed > 4) return;
    const uint32_t which = w.destroyed - 1;
    play(kTransformers[which].explosion);
    play("AlkWOB_TransformerDestroyed"_id);
    switch (w.destroyed) {
    case 1:
        play_later(3, "IGC_TransformerDestroyed"_id);
        play_later(6, "VO_Sentinel_Storm"_id);
        play("Enable_SentTech02"_id);
        break;
    case 2:
        w.head_damage[1] = play_and_keep("SentinelHeadDamage_02"_id);
        play_later(4, "VO_Sentinel_Second"_id);
        play("Enable_SentTech03"_id);
        break;
    case 3:
        w.head_damage[2] = play_and_keep("SentinelHeadDamage_03"_id);
        play_later(4, "VO_Sentinel_Third"_id);
        play("Enable_SentTech04"_id);
        break;
    case 4:
        w.head_damage[3] = play_and_keep("SentinelHeadDamage_04"_id);
        play_later(4, "VO_Sentinel_Fourth"_id);
        play_later(8, "VO_Storm_Done"_id);
        w.taunt_waiting = 1;                       // no more taunts
        play_later(11, "AlkWOB_MissionObjectiveComplete"_id);
        play_later(11, "AlkWOB_EliminateRestComplete"_id);
        break;
    }
    show_transformer(which, false);
    static constexpr uint32_t kNextWave[] = {"SpawnWave05"_id, "SpawnWave09"_id, "SpawnWave13"_id};
    if (which < 3 && w.dead_waves == 4 * (which + 1)) play(kNextWave[which]);
}

// ==== AlkWOC: out of the holding pens ========================================================================
namespace {
constexpr uint32_t kPenGroups[] = {"AIGroup_CellFour"_id, "AIGroup_CellOne"_id, "AIGroup_CellOneExit"_id, "AIGroup_CellThree"_id, "AIGroup_CellTwo"_id, "AIGroup_Chamber"_id,
    "AIGroup_ChamberControl"_id, "AIGroup_ControlRoom"_id, "AIGroup_ControlRoomBack"_id, "AIGroup_CorridorA"_id, "AIGroup_CorridorB"_id, "AIGroup_Murder"_id, "AIGroup_MurderEnd"_id,
    "AIGroup_MurderExit"_id, "AIGroup_MurderHall"_id, "AIGroup_MurderLast"_id, "AIGroup_ReinforceCellBlockB"_id, "AIGroup_ReinforceCorridorA"_id, "AIGroup_CellOneWave01"_id,
    "AIGroup_CellOneWave02"_id, "AIGroup_CellOneWave03"_id, "AIGroup_CellOneWave04"_id, "AIGroup_CellTwoWave01"_id, "AIGroup_CellTwoWave02"_id, "AIGroup_CellTwoWave03"_id,
    "AIGroup_CellTwoWave04"_id, "AIGroup_CellTwoWave05"_id, "AIGroup_ControlRoomExt"_id, "AIGroup_CellOneWave03B"_id};
auto& woc() { return *original::alk_woc; }
uint32_t& woc_ready() { return *original::alk_woc_ready; }

// What is done when the player begins behind the checkpoint, and nothing when he begins at the start.
void begin_first_block(bool from_checkpoint) {
    auto& w = woc();
    w.dead_groups = from_checkpoint ? 2 : 0;
    w.room_a_dead = w.room_b_dead = w.rooms_reported = w.cell_two_dead = w.block_one_reported = w.coming_through = from_checkpoint;
}
void begin_second_block() {
    auto& w = woc();
    w.unknown_0c = w.in_block_b = w.unknown_04 = w.in_corridor_b = 0;
    woc_ready() = 0;
    w.block_two_waves_dead = w.block_two_waves_dead_too = w.cell_three_dead = w.cell_four_dead = w.members_dead = 0;
    w.reinforced = w.block_b_reported = w.first_block_waves = w.second_block_waves = w.control_room_dead = 0;
}
}
bool AlkWOC::on(int32_t in, const Notice& n) {
    switch (in) {
    case kAlways: return always(n);
    case 0: return playing(n);
    case 1:                                        // only passed through after a failure behind the checkpoint
        if (n.event == Event::Enter) go(0);
        return n.event == Event::Enter || n.event == Event::Update || n.event == Event::Reset || n.event == Event::Leave;
    }
    return false;
}
bool AlkWOC::always(const Notice& n) {
    auto& w = woc();
    switch (n.event) {
    case Event::Enter:
        listen_to_groups(kPenGroups);
        provide({"funcSecurityDoor", "funcOpenExitDoor", "funcSoldierVOControlRoom", "funcLabTechVOWhatThatNoise", "funcLabTechVOComingThru", "funcInCellBlockB", "funcEnteredCorridorB",
            "funcHydraVOComingThru", "funcHydraVOOpenFire", "funcHydraVOLookOut", "funcHydraVOLookOutB", "funcHydraVOCutDown", "funcHydraVOCutDownB", "funcVOWolverineStairs",
            "funcComingThru", "ScriptMessageManager", "funcCheckPointReached"});
        w.failed = w.checkpoint = 0;
        begin_first_block(false);
        begin_second_block();
        return true;
    case Event::Leave:
        ignore_groups(kPenGroups);
        withdraw({"funcSecurityDoor", "funcOpenExitDoor", "funcSoldierVOControlRoom", "funcLabTechVOWhatThatNoise", "funcLabTechVOComingThru", "funcInCellBlockB", "funcEnteredCorridorB",
            "funcHydraVOComingThru", "funcHydraVOOpenFire", "funcHydraVOLookOut", "funcHydraVOLookOutB", "funcHydraVOCutDown", "funcHydraVOCutDownB", "funcVOWolverineStairs",
            "funcComingThru", "ScriptMessageManager", "funcCheckPointReached"});
        return true;
    case Event::Reset:
        if (!w.checkpoint) drop_collected_items();
        return true;
    case Event::Call:
        if (n.name != "ScriptMessageManager"_id) return false;
        if (n.id() == "MissionFailed"_id) {
            w.failed = 1;
            if (w.checkpoint) the_hero()->start_place = "Checkpoint"_id;
        }
        return true;
    default: return false;
    }
}
bool AlkWOC::playing(const Notice& n) {
    auto& w = woc();
    const bool from_checkpoint = w.failed && w.checkpoint;
    switch (n.event) {
    case Event::Enter:
        the_hero()->start_place = "PlayerOne"_id;
        play("AlkWOC_EscapeHoldingPens"_id);
        if (from_checkpoint) play_later(1, "AlkWOC_Amb02Music"_id);
        else {
            play("IGC_Intro"_id);
            play_later(3, "AlkWOC_InitialCombatMusic"_id);
        }
        w.failed = 0;
        return true;
    case Event::Update: update(); return true;
    case Event::Reset:
        if (!w.failed) w.checkpoint = 0;
        begin_first_block(from_checkpoint);
        play(from_checkpoint ? "Reset_CheckPoint"_id : "Reset_Level"_id);
        begin_second_block();
        go(0);
        return true;
    case Event::Leave:
        begin_second_block();
        begin_first_block(from_checkpoint);
        if (from_checkpoint) go(1);
        else w.checkpoint = 0;
        return true;
    case Event::Report:
        if (n.name == report::member_removed) { ++w.members_dead; return true; }
        if (n.name != report::group_all_dead) return false;
        if (woc_ready()) group_dead(n.id());
        return true;
    case Event::Call: return called(n);
    }
    return false;
}
void AlkWOC::update() {
    auto& w = woc();
    if (!woc_ready()) woc_ready() = 1;
    if (w.room_a_dead && w.room_b_dead && !w.rooms_reported) {
        w.rooms_reported = 1;
        play("SpawnRoomAandBDead"_id);
    }
    if (w.cell_two_dead && !w.block_one_reported) {
        play("CellBlockOneComplete"_id);
        w.block_one_reported = 1;
    }
    if (w.block_two_waves_dead && w.block_two_waves_dead_too && !w.reinforced) {
        w.reinforced = 1;
        play("Spawn_ReinforceCellBlockB"_id);
    }
    if (w.cell_four_dead && !w.block_b_reported) {
        w.block_b_reported = 1;
        play("Open_CellMainDoor03"_id);
        play("AlkWOC_CellBlockBComplete"_id);
    }
}
void AlkWOC::group_dead(uint32_t group) {
    auto& w = woc();
    ++w.dead_groups;
    if (w.dead_groups == 1) {
        play("Open_IncineratorDoors"_id);
        play("AlkWOC_UnlockIncinerator"_id);
        play("Spawn_MurderA"_id);
    }
    if (w.dead_groups == 2) play("Open_CellMainDoor01"_id);
    switch (group) {
    case "AIGroup_CellOneWave01"_id:
    case "AIGroup_CellOneWave02"_id:
    case "AIGroup_CellOneWave03"_id:
    case "AIGroup_CellOneWave04"_id:
    case "AIGroup_CellOneWave03B"_id: ++w.first_block_waves; break;
    case "AIGroup_CellTwoWave01"_id:
    case "AIGroup_CellTwoWave02"_id:
    case "AIGroup_CellTwoWave03"_id:
    case "AIGroup_CellTwoWave04"_id:
    case "AIGroup_CellTwoWave05"_id: ++w.second_block_waves; break;
    }
    if (w.first_block_waves == 5) w.room_a_dead = w.room_b_dead = 1;
    if (group == "AIGroup_CellTwo"_id) w.cell_two_dead = 1;
    if (w.second_block_waves == 5) w.block_two_waves_dead = w.block_two_waves_dead_too = 1;
    switch (group) {
    case "AIGroup_MurderHall"_id: play("MurderHallDead"_id); break;
    case "AIGroup_ControlRoom"_id:
        play("Open_CellMainDoor07"_id);
        w.control_room_dead = 1;
        break;
    case "AIGroup_MurderEnd"_id: play("AlkWOC_ReturnExit"_id); break;
    case "AIGroup_CellThree"_id:
        w.cell_three_dead = 1;
        play("Open_CellDoorA17"_id);
        break;
    case "AIGroup_CellFour"_id: w.cell_four_dead = 1; break;
    }
    w.coming_through = 0;
    if (group == "AIGroup_CellOne"_id) play("Open_CellDoorA02"_id);
}
bool AlkWOC::called(const Notice& n) {
    auto& w = woc();
    switch (n.name) {
    case "funcOpenExitDoor"_id: play("AlkWOC_EscapeHoldingPensComplete"_id); return true;
    case "funcSecurityDoor"_id: return true;
    case "funcInCellBlockB"_id: w.in_block_b = 1; return true;
    case "funcEnteredCorridorB"_id: w.in_corridor_b = 1; return true;
    case "funcSoldierVOControlRoom"_id: call_later(1.5f, "funcFire"_id); return true;
    case "funcHydraVOComingThru"_id: say("AIGroup_CellOne"_id, 0xee92ad5); return true;
    case "funcLabTechVOComingThru"_id:
        play_later(2.5f, "VO_Wolverine_Knock"_id);
        call_later(1, "funcHydraVOComingThru"_id);
        w.coming_through = 1;
        return true;
    case "funcHydraVOOpenFire"_id: say("AIGroup_Murder"_id, "Vox_alkwoc_hydstr_0005"_id); return true;
    case "funcHydraVOLookOut"_id:
        play_later(0.5f, "VO_Wolverine_Crash"_id);
        call_later(2, "funcHydraVOLookOutB"_id);
        return true;
    case "funcHydraVOLookOutB"_id: say("AIGroup_MurderHall"_id, "Vox_alkwoc_hydstr_0015"_id); return true;
    case "funcHydraVOCutDown"_id:
        play_later(0.5f, "VO_Wolverine_Turn"_id);
        call_later(2, "funcHydraVOCutDownB"_id);
        return true;
    case "funcHydraVOCutDownB"_id: say("AIGroup_MurderEnd"_id, "Vox_alkwoc_hydstr_0010"_id); return true;
    case "funcVOWolverineStairs"_id: play_later(1, "VO_Wolverine_Stairs"_id); return true;
    case "funcComingThru"_id:
        if (!w.control_room_dead) play("ComingThru"_id);
        return true;
    case "funcCheckPointReached"_id:
        w.checkpoint = 1;
        keep_collected_items();
        return true;
    }
    return false;
}

// ==== AlkWOD: Lady Deathstrike and the vortex in the middle of the room ======================================
namespace {
constexpr uint32_t kDeathstrike = "AIGroup_Deathstrike"_id;
auto& wod() { return *original::alk_wod; }
auto& wod_settings() { return *original::alk_wod_settings; }
Fighter* deathstrike() {
    Group* const g = as<Group>(find_entity(kDeathstrike));
    return g ? living_member(g, 0) : nullptr;
}
}
void AlkWOD::forget_progress() {
    auto& w = wod();
    w.spawned = w.unknown_08 = w.storm_help_said = 0;
    w.help_since = w.clock = w.help_after = 0;
    w.flying = 0;
    wod_settings().hint_wanted = 1;
    w.hint_given = 0;
    wod_settings().hint_timer_wanted = 1;
}
bool AlkWOD::on(int32_t in, const Notice& n) {
    switch (in) {
    case kAlways:
        if (n.event != Event::Call || n.name != "ScriptMessageManager"_id) return false;
        if (n.id() == "BossDeath"_id) {
            ignore_damage(wod().deathstrike);
            play("AlkWOD_MissionComplete"_id);
        }
        return true;
    case 0:
        if (n.event != Event::Enter) return false;
        provide({"funcAlkWODDeathstrikeOff", "funcAlkWODDeathstrikeOn", "funcAlkWODStormVO", "funcAlkWODStormHelp", "funcAlkWODTurnOffBossCam", "funcAlkWODDeathstrikeFlying",
            "funcAlkWODDeathstrikeOnGround", "funcAlkWODDeathstrikeHint", "ScriptMessageManager"});
        hud::boss_bars(true, false);
        go(1);
        return true;
    case 1: return fighting(n);
    }
    return false;
}
bool AlkWOD::fighting(const Notice& n) {
    auto& w = wod();
    auto& s = wod_settings();
    switch (n.event) {
    case Event::Enter: {
        const StackVector centre({-27.5f, -18, 24.3f, 0});
        w.vortex = {};
        if (auto* const v = static_cast<Vortex*>(zge::operator_new(sizeof(Vortex))))
            w.vortex = keep(original::make_vortex(v, centre.get(), 15, 8, 2, 5, 0.75f, 1, 15));
        listen_to_group(kDeathstrike);
        listen_to_spawn("AISpawn_Deathstrike"_id);
        play("Spawn_Deathstrike"_id);
        play("AlkWOD_MissionObjective"_id);
        return true;
    }
    case Event::Update:
        original::update_vortex(w.vortex.get(), n.seconds());
        if (!w.storm_help_said) {
            w.clock = w.clock + n.seconds();
            if (w.help_since == 0) w.help_since = w.clock;
            if (x87(w.clock) - w.help_since > w.help_after) {
                play("VO_Storm_Help"_id);
                w.storm_help_said = 1;
                call_later(15, "funcAlkWODStormHelp"_id);
            }
        }
        if (!w.flying && s.hint_timer_wanted) {
            call_later(7, "funcAlkWODDeathstrikeHint"_id);
            s.hint_timer_wanted = 0;
        }
        return true;
    case Event::Reset:
        ignore_group(kDeathstrike);
        ignore_damage(w.deathstrike);
        if (Group* const g = as<Group>(find_entity(kDeathstrike))) g->reset();
        listen_to_group(kDeathstrike);
        forget_progress();
        go(1);
        return true;
    case Event::Leave:
        forget_progress();
        ignore_group(kDeathstrike);
        ignore_spawn("AISpawn_Deathstrike"_id);
        if (w.vortex) port::virtual_call<void>(w.vortex.get(), 0, 1u); // the pointer stays
        return true;
    case Event::Report:
        if (n.name == report::damage) return true;
        if (n.name != report::entity_spawned) return false;
        w.deathstrike = n.object<Entity>(1)->name;
        listen_to_damage(w.deathstrike);
        {
            Fighter* const f = n.object<Fighter>(1);
            f->move_to(StackVector(w.vortex->centre).get());
            port::garbage(&f->position()->w, 4);
        }
        w.spawned = 1;
        return true;
    case Event::Call: return called(n);
    }
    return false;
}
bool AlkWOD::called(const Notice& n) {
    auto& w = wod();
    switch (n.name) {
    case "funcAlkWODStormHelp"_id: w.storm_help_said = 0; return true;
    case "funcAlkWODStormVO"_id: return true;
    case "funcAlkWODDeathstrikeOff"_id:
        if (Fighter* const d = deathstrike()) d->behaviour->allowed = 0xe05c;
        return true;
    case "funcAlkWODDeathstrikeOn"_id:
        if (Fighter* const d = deathstrike()) {
            d->behaviour->allowed = 0xe040;
            camera_follows(d);
        }
        return true;
    case "funcAlkWODTurnOffBossCam"_id:
        if (Fighter* const d = deathstrike()) camera_leaves(d);
        return true;
    case "funcAlkWODDeathstrikeFlying"_id: w.flying = 1; return true;
    case "funcAlkWODDeathstrikeOnGround"_id: play("AlkWOD_DeathstrikeDizzy"_id); return true;
    case "funcAlkWODDeathstrikeHint"_id:
        if (!w.flying && wod_settings().hint_wanted) {
            play("AlkWOD_KnockDeathstrike"_id);
            wod_settings().hint_wanted = 0;
            w.hint_given = 1;
        }
        return true;
    }
    return false;
}

// ==== AlkWOF: the arena ======================================================================================
namespace {
constexpr uint32_t kArenaGroups[] = {"AIGroup_Wave01"_id, "AIGroup_Wave02"_id, "AIGroup_Wave03"_id, "AIGroup_Wave04"_id, "AIGroup_Wave05"_id, "AIGroup_Wave06"_id, "AIGroup_Wave07"_id,
    "AIGroup_Wave08"_id, "AIGroup_Wave09"_id, "AIGroup_Wave10"_id, "AIGroup_Wave11"_id, "AIGroup_Wave12"_id, "AIGroup_Wave13"_id, "AIGroup_Wave14"_id, "AIGroup_Wave15"_id,
    "AIGroup_Wave16"_id, "AIGroup_Wave17"_id, "AIGroup_Wave18"_id, "AIGroup_Wave19"_id, "AIGroup_Wave20"_id, "AIGroup_Wave21"_id, "AIGroup_Wave22"_id, "AIGroup_Wave23"_id,
    "AIGroup_Wave24"_id, "AIGroup_Wave25"_id, "AIGroup_Saw"_id, "AIGroup_Wave02B"_id, "AIGroup_Wave02C"_id, "AIGroup_Wave03B"_id};
constexpr uint32_t kSurvivedWaves = 18;
auto& wof() { return *original::alk_wof; }
auto& wof_settings() { return *original::alk_wof_settings; }

// The saws stand still or cut.
void set_saws(bool on) {
    Group* const g = as<Group>(find_entity("AIGroup_Saw"_id));
    if (!g) return;
    for (uint32_t i = 0; i < 5; ++i) if (Fighter* const saw = living_member(g, i)) saw->behaviour->allowed = on ? 0 : 0x1c;
    if (on) wof().saws_were_on = 1;
}
}
void AlkWOF::forget_progress() {
    auto& w = wof();
    wof_settings().ready = 0;
    w.defenders_dead = w.turret_groups_dead = w.arena_groups_dead = 0;
    wof_settings().surviving = 1;
    w.in_arena = w.in_saw = w.saws_were_on = w.in_turret_hall = w.turret_dead = 0;
    w.room_open[0] = w.room_open[1] = w.room_open[2] = w.room_open[3] = 0;
    w.turrets_reported = w.arena_members_dead = w.later_members_dead = w.tired_said = 0;
}
bool AlkWOF::on(int32_t in, const Notice& n) {
    switch (in) {
    case kAlways: return always(n);
    case 0:
        if (n.event != Event::Enter) return false;
        go(1);
        return true;
    case 1: return playing(n);
    case 2:                                        // only passed through after a failure behind the checkpoint
        if (n.event == Event::Enter) go(1);
        return n.event == Event::Enter || n.event == Event::Update || n.event == Event::Reset || n.event == Event::Leave;
    }
    return false;
}
bool AlkWOF::always(const Notice& n) {
    auto& w = wof();
    switch (n.event) {
    case Event::Enter:
        provide({"funcTurnOffAISaw", "funcTurnOnAISaw", "funcInArena", "funcAlkWOFInSaw", "funcAlkWOFSpawnRoomAOpen", "funcAlkWOFSpawnRoomAClose", "funcAlkWOFSpawnRoomA",
            "funcAlkWOFSpawnRoomBOpen", "funcAlkWOFSpawnRoomBClose", "funcAlkWOFSpawnRoomB", "funcAlkWOFSpawnRoomCOpen", "funcAlkWOFSpawnRoomCClose", "funcAlkWOFSpawnRoomC",
            "funcAlkWOFSpawnRoomDOpen", "funcAlkWOFSpawnRoomDClose", "funcAlkWOFSpawnRoomD", "funcInTurretHall", "funcTurretDead", "funcOpenFire", "ScriptMessageManager"});
        w.checkpoint = w.failed = w.dead_groups = 0;
        forget_progress();
        return true;
    case Event::Leave:
        withdraw({"funcTurnOffAISaw", "funcTurnOnAISaw", "funcInArena", "funcAlkWOFInSaw", "funcAlkWOFSpawnRoomAOpen", "funcAlkWOFSpawnRoomAClose", "funcAlkWOFSpawnRoomA",
            "funcAlkWOFSpawnRoomBOpen", "funcAlkWOFSpawnRoomBClose", "funcAlkWOFSpawnRoomB", "funcAlkWOFSpawnRoomCOpen", "funcAlkWOFSpawnRoomCClose", "funcAlkWOFSpawnRoomC",
            "funcAlkWOFSpawnRoomDOpen", "funcAlkWOFSpawnRoomDClose", "funcAlkWOFSpawnRoomD", "funcInTurretHall", "funcTurretDead", "funcOpenFire", "ScriptMessageManager"});
        return true;
    case Event::Reset:
        if (!w.checkpoint) drop_collected_items();
        return true;
    case Event::Call:
        if (n.name != "ScriptMessageManager"_id) return false;
        if (n.id() == "MissionFailed"_id) {
            w.failed = 1;
            if (w.checkpoint) the_hero()->start_place = "Checkpoint"_id;
        }
        return true;
    default: return false;
    }
}
bool AlkWOF::playing(const Notice& n) {
    auto& w = wof();
    const bool from_checkpoint = w.failed && w.checkpoint;
    switch (n.event) {
    case Event::Enter:
        the_hero()->start_place = "PlayerOne"_id;
        listen_to_groups(kArenaGroups);
        play("AlkWOF_MissionObjective"_id);
        if (from_checkpoint) {
            play("Disable_Cages"_id);
            play("Disable_PressurePlates"_id);
            play("UnlockCageRoomDoor"_id);
            wof_settings().surviving = 0;
        } else {
            play_later(1, "VO_Deathstrike_Intro"_id);
            play("Spawn_Wave01"_id);
            play_later(14.5f, "VO_Computer_Prepare"_id);
            play("AlkWOF_SurviveObjective"_id);
        }
        w.failed = 0;
        return true;
    case Event::Update:
        if (!wof_settings().ready) wof_settings().ready = 1;
        if (!w.turrets_reported && w.turret_dead && w.turret_groups_dead) {
            play("Open_ArenaEntrance"_id);
            play("AlkWOF_TurretComplete"_id);
            w.turrets_reported = 1;
        }
        return true;
    case Event::Reset:
        if (from_checkpoint) {
            w.dead_groups = kSurvivedWaves;
            reset_groups(kArenaGroups, 1);         // the first one stays as it is
            play("Reset_CheckPoint"_id);
        } else if (w.failed) {
            w.dead_groups = 0;
            reset_groups(kArenaGroups);
            play("Reset_Level"_id);
        } else {
            w.dead_groups = w.checkpoint = 0;
            play("Reset_Level"_id);
            reset_groups(kArenaGroups);
        }
        forget_progress();
        go(1);
        return true;
    case Event::Leave:
        ignore_groups(kArenaGroups);
        forget_progress();
        w.dead_groups = from_checkpoint ? kSurvivedWaves : 0;
        if (from_checkpoint) go(2);
        else if (!w.failed) w.checkpoint = 0;
        return true;
    case Event::Report:
        if (n.name == report::member_removed) {
            member_dead();
            return true;
        }
        if (n.name != report::group_all_dead) return false;
        if (wof_settings().ready) group_dead();
        return true;
    case Event::Call: return called(n);
    }
    return false;
}
void AlkWOF::member_dead() {
    auto& w = wof();
    if (w.arena_groups_dead == 0 && w.in_arena && ++w.arena_members_dead == 2) play_later(0.5f, "VO_Deathstrike_Tease"_id);
    if (w.arena_groups_dead == 3 && ++w.later_members_dead == 2) play_later(0.5f, "VO_Deathstrike_Fitting"_id);
    if (w.saws_were_on && !w.tired_said) {
        play_later(0.5f, "VO_Deathstrike_Tired"_id);
        w.tired_said = 1;
    }
}
void AlkWOF::group_dead() {
    auto& w = wof();
    if (wof_settings().surviving) {
        switch (++w.dead_groups) {
        case 7:
            play_later(1, "VO_Deathstrike_FirstWaveDead"_id);
            play_later(2.5f, "VO_Computer_Commence"_id);
            play_later(8, "Enable_Fire"_id);
            play_later(9, "VO_Deathstrike_FirstWave"_id);
            play_later(9, "Spawn_Wave05"_id);
            break;
        case 12:
            play_later(1, "VO_Deathstrike_SecondWaveDead"_id);
            play_later(2.5f, "VO_Computer_Increase"_id);
            play_later(8, "Enable_Cages"_id);
            play_later(9.5f, "VO_Deathstrike_SecondWave"_id);
            play_later(9, "Spawn_Wave10"_id);
            break;
        case 15: play_later(2, "VO_Deathstrike_ThirdWave"_id); break;
        case kSurvivedWaves:
            play("Disable_Cages"_id);
            play("Disable_PressurePlates"_id);
            play("AlkWOF_SurviveComplete"_id);
            play_later(7, "VO_Wolverine_Pass"_id);
            play_later(1, "VO_Computer_Complete"_id);
            play_later(8, "UnlockCageRoomDoor"_id);
            wof_settings().surviving = 0;
            w.checkpoint = 1;
            keep_collected_items();
            break;
        }
    }
    if (w.in_saw && ++w.defenders_dead == 2) {
        play("AlkWOF_DefendersComplete"_id);
        play_later(0.5f, "UnlockTurretHallDoor"_id);
    }
    if (w.in_turret_hall) ++w.turret_groups_dead;
    if (w.in_arena) {
        ++w.arena_groups_dead;
        if (w.arena_groups_dead == 1) play_later(1, "IGC_Lieutenant"_id);
        if (w.arena_groups_dead == 8) {
            play("AlkWOF_MissionComplete"_id);
            play("AlkWOF_ExitComplete"_id);
        }
    }
}
bool AlkWOF::called(const Notice& n) {
    auto& w = wof();
    static constexpr uint32_t kDoors[] = {"Close_Exit07"_id, "Close_Exit02"_id, "Close_Exit03"_id, "Close_Exit04"_id};
    const auto close = [&](uint32_t room) { if (w.room_open[room]) play(kDoors[room]); };
    switch (n.name) {
    case "funcOpenFire"_id: say("AIGroup_Wave16"_id, "Vox_alkwof_hydstr_0005"_id); return true;
    case "funcTurretDead"_id: w.turret_dead = 1; return true;
    case "funcAlkWOFSpawnRoomA"_id: close(0); return true;
    case "funcAlkWOFSpawnRoomAOpen"_id: w.room_open[0] = 1; return true;
    case "funcAlkWOFSpawnRoomAClose"_id: w.room_open[0] = 0; return true;
    case "funcAlkWOFSpawnRoomB"_id: close(1); return true;
    case "funcAlkWOFSpawnRoomBOpen"_id: w.room_open[1] = 1; return true;
    case "funcAlkWOFSpawnRoomBClose"_id: w.room_open[1] = 0; return true;
    case "funcAlkWOFSpawnRoomC"_id: close(2); return true;
    case "funcAlkWOFSpawnRoomCOpen"_id: w.room_open[2] = 1; return true;
    case "funcAlkWOFSpawnRoomCClose"_id: w.room_open[2] = 0; return true;
    case "funcAlkWOFSpawnRoomD"_id: close(3); return true;
    case "funcAlkWOFSpawnRoomDOpen"_id: w.room_open[3] = 1; return true;
    case "funcAlkWOFSpawnRoomDClose"_id: w.room_open[3] = 0; return true;
    case "funcTurnOffAISaw"_id: set_saws(false); return true;
    case "funcTurnOnAISaw"_id: set_saws(true); return true;
    case "funcInArena"_id: w.in_arena = 1; return true;
    case "funcAlkWOFInSaw"_id: w.in_saw = 1; return true;
    case "funcInTurretHall"_id: w.in_turret_hall = 1; return true;
    }
    return false;
}
} // namespace xmn::heroes
