// Alkali Lake with Nightcrawler: the first lesson, the generators with Colossus, the Sentinels, the alarm.
#include "heroes/levels.h"
#include "heroes/original.h"

namespace xmn::heroes {
namespace {
// Parts of the maximum health.
const float kNearlyFull = 0.9f, kThreeQuarters = 0.75f, kHalf = 0.5f, kQuarter = 0.25f;
}

// ==== AlkNCA: teleport, fight, heal, relocate ================================================================
void AlkNCA::forget_progress() {
    help_timer = wave_e_timer = watch_healing = watch_cooldown = cooldown_explained = 0;
    explain_interruption = first_relocation_a = first_relocation_b = 1;
    watch_relocation = 0;
}
void AlkNCA::take_powers() {
    hero->allow(Power::Teleport, false);
    hero->allow(Power::RelocatingAttack, false);
    hero->allow(Power::Heal, false);
    hero->used = 0;
}
// Every help text comes back until the player has done what it says.
void AlkNCA::repeat_help(uint32_t function) { help_timer = call_later(20, function); }

bool AlkNCA::on(int32_t in, const Notice& n) {
    switch (in) {
    case kAlways: return always(n);
    case Teleporting: return in_teleporting(n);
    case Fighting: return in_fighting(n);
    case Relocating: return in_relocating(n);
    }
    return false;
}

bool AlkNCA::always(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        provide({"AlkNCA_AdvanceState", "AlkNCA_CheckHealth", "AlkNCA_CancelHelpTimer"});
        clock = {keep(the_clock())};
        forget_progress();
        hero = keep(the_hero());
        take_powers();
        return true;
    case Event::Update:
        if (watch_healing) call("AlkNCA_CheckHealth"_id);
        return true;
    case Event::Reset:
        forget_progress();
        take_powers();
        play("LevelReset"_id);
        return true;
    case Event::Leave:
        withdraw({"AlkNCA_AdvanceState", "AlkNCA_CheckHealth", "AlkNCA_CancelHelpTimer"});
        return true;
    case Event::Call:
        if (n.name != "AlkNCA_CancelHelpTimer"_id) return false;
        clock.cancel_if_set(help_timer);
        return true;
    default: return false;
    }
}

bool AlkNCA::in_teleporting(const Notice& n) {
    switch (n.event) {
    case Event::Enter: provide({"AlkNCA_EnableTeleport", "AlkNCA_TeleportTextTimerStart", "AlkNCA_GrabVertTextTimerStart"}); return true;
    case Event::Leave: withdraw({"AlkNCA_EnableTeleport", "AlkNCA_TeleportTextTimerStart", "AlkNCA_GrabVertTextTimerStart"}); return true;
    case Event::Update:
    case Event::Reset: return true;
    case Event::Call:
        switch (n.name) {
        case "AlkNCA_AdvanceState"_id: go(Fighting); return true;
        case "AlkNCA_EnableTeleport"_id: hero->allow(Power::Teleport, true); return true;
        case "AlkNCA_TeleportTextTimerStart"_id: play_later(15, "Trigger_TextTeleport_Enable"_id); return true;
        case "AlkNCA_GrabVertTextTimerStart"_id: play_later(15, "Trigger_TextGrabVert_Enable"_id); return true;
        }
        return false;
    default: return false;
    }
}

bool AlkNCA::in_fighting(const Notice& n) {
    static constexpr uint32_t kWaves[] = {"AIGroup_ComboWaveA"_id, "AIGroup_ComboWaveB"_id, "AIGroup_ComboWaveC"_id};
    switch (n.event) {
    case Event::Enter:
        provide({"AlkNCA_NormAtkHelpText", "AlkNCA_JumpAtkHelpText", "AlkNCA_LockOnAtkHelpText", "AlkNCA_SetupHealingObjective", "AlkNCA_HealHelpText", "AlkNCA_CheckCooldown"});
        listen_to_groups(kWaves);
        return true;
    case Event::Leave:
        withdraw({"AlkNCA_NormAtkHelpText", "AlkNCA_JumpAtkHelpText", "AlkNCA_LockOnAtkHelpText", "AlkNCA_SetupHealingObjective", "AlkNCA_HealHelpText", "AlkNCA_CheckCooldown"});
        ignore_groups(kWaves);
        return true;
    case Event::Update:
        if (watch_cooldown) call("AlkNCA_CheckCooldown"_id);
        return true;
    case Event::Reset: go(Teleporting); return true;
    case Event::Report:
        if (n.name != report::group_all_dead) return false;
        switch (n.id()) {
        case "AIGroup_ComboWaveA"_id: call("AlkNCA_CancelHelpTimer"_id); play("WaveADead"_id); break;
        case "AIGroup_ComboWaveB"_id: call("AlkNCA_CancelHelpTimer"_id); play("WaveBDead"_id); break;
        case "AIGroup_ComboWaveC"_id: call("AlkNCA_CancelHelpTimer"_id); play("WaveCDead"_id); break;
        }
        return true;
    case Event::Call:
        switch (n.name) {
        case "AlkNCA_AdvanceState"_id: go(Relocating); return true;
        case "AlkNCA_NormAtkHelpText"_id: play("Text_HelpNormAtk_Active"_id); repeat_help(n.name); return true;
        case "AlkNCA_JumpAtkHelpText"_id: play("Text_HelpJumpAtk_Active"_id); repeat_help(n.name); return true;
        case "AlkNCA_LockOnAtkHelpText"_id: play("Text_HelpLockOnAtk_Active"_id); repeat_help(n.name); return true;
        case "AlkNCA_HealHelpText"_id: play("Text_HelpHeal_Active"_id); repeat_help(n.name); return true;
        case "AlkNCA_SetupHealingObjective"_id: {
            // The player must have something to heal.
            const float now = float(hero->health.current());
            const float enough = float(hero->health.maximum() * kNearlyFull);
            if (now > enough) hero->set_health(enough);
            hero->allow(Power::Heal, true);
            play("HealingObjectiveStart"_id);
            watch_healing = 1;
            return true;
        }
        case "AlkNCA_CheckHealth"_id: check_healing(); return true;
        case "AlkNCA_CheckCooldown"_id:
            if (hero->cooldown() == 0) {
                watch_healing = 1;
                watch_cooldown = 0;
                call("AlkNCA_HealHelpText"_id);
            }
            return true;
        }
        return false;
    default: return false;
    }
}
void AlkNCA::check_healing() {
    if (!hero->has_used(Power::Heal)) return;
    call("AlkNCA_CancelHelpTimer"_id);
    if (explain_interruption) {
        play("Text_HelpInterrupt_Active"_id);
        explain_interruption = 0;
    }
    if (hero->healthy()) {
        watch_healing = 0;
        play(cooldown_explained ? "FlushText"_id : "Text_HelpCooldown_Active"_id);
        play_later(0.1f, "HealingComplete"_id);
    } else if (hero->has_used(Power::HealCooldown)) {  // he appeared again too early
        watch_healing = 0;
        watch_cooldown = 1;
        hero->used = 0;
        play("Text_HelpCooldown_Active"_id);
        play_later(15, "Text_HelpCooldown_Active"_id);
        cooldown_explained = 1;
    }
}

bool AlkNCA::in_relocating(const Notice& n) {
    static constexpr uint32_t kWaves[] = {"AIGroup_ComboWaveD"_id, "AIGroup_ComboWaveE"_id};
    switch (n.event) {
    case Event::Enter:
        provide({"AlkNCA_CheckRelocation", "AlkNCA_RelocAHelpText", "AlkNCA_RelocBHelpText", "AlkNCA_WaveETimerStart", "AlkNCA_WaveETimerStop"});
        listen_to_groups(kWaves);
        hero->allow(Power::RelocatingAttack, true);
        watch_healing = 1;
        return true;
    case Event::Leave:
        withdraw({"AlkNCA_CheckRelocation", "AlkNCA_RelocAHelpText", "AlkNCA_RelocBHelpText", "AlkNCA_WaveETimerStart", "AlkNCA_WaveETimerStop"});
        ignore_groups(kWaves);
        return true;
    case Event::Update:
        if (watch_relocation) call("AlkNCA_CheckRelocation"_id);
        return true;
    case Event::Reset: go(Teleporting); return true;
    case Event::Report:
        if (n.name != report::group_all_dead) return false;
        switch (n.id()) {
        case "AIGroup_ComboWaveD"_id: call("AlkNCA_CancelHelpTimer"_id); play("WaveDDead"_id); break;
        case "AIGroup_ComboWaveE"_id: play("WaveEDead"_id); break;
        }
        return true;
    case Event::Call:
        switch (n.name) {
        case "AlkNCA_CheckRelocation"_id:
            if (hero->has_used(Power::RelocatingAttack)) {
                call("AlkNCA_CancelHelpTimer"_id);
                call("AlkNCA_RelocBHelpText"_id);
                watch_relocation = 0;
            }
            return true;
        case "AlkNCA_RelocAHelpText"_id:
            if (first_relocation_a) {
                play("Text_HelpRelocAtkA_Halted"_id);
                repeat_help(n.name);
                first_relocation_a = 0;
                watch_relocation = 1;
            } else {
                play("Text_HelpRelocAtkA_Active"_id);
                repeat_help(n.name);
            }
            return true;
        case "AlkNCA_RelocBHelpText"_id:
            repeat_help(n.name);
            play(first_relocation_b ? "Text_HelpRelocAtkB_Halted"_id : "Text_HelpRelocAtkB_Active"_id);
            first_relocation_b = 0;
            return true;
        case "AlkNCA_WaveETimerStart"_id: wave_e_timer = play_later(10, "SpawnWaveE"_id); return true;
        case "AlkNCA_WaveETimerStop"_id: clock.cancel_if_set(wave_e_timer); return true;
        case "AlkNCA_CheckHealth"_id: {
            const float now = float(hero->health.current());
            if (hero->health.maximum() * kHalf >= now) {
                play("VO_Storm_1035"_id);
                watch_healing = 0;
            }
            return true;
        }
        }
        return false;
    default: return false;
    }
}

// ==== AlkNCC: destroy four generators while Colossus fights beside Nightcrawler ==============================
namespace {
struct ColossusTuning {
    static constexpr original::Tuning<float> damage_easy{0x8c46a8}, damage_normal{0x8c46c0}, damage_hard{0x8c46d8}, first_damage_after{0x8c46f0};
    static constexpr original::Tuning<uint32_t> shortest_pause{0x8c4708}, pause_range{0x8c4720};
};
constexpr uint32_t kGeneratorGroups[] = {"AIGroup_Colossus"_id, "AIGroup_GenDefense01"_id, "AIGroup_GenDefense02"_id, "AIGroup_GenDefense03"_id, "AIGroup_GenDefense04"_id,
    "AIgroup_GenShieldButton01"_id, "AIgroup_GenShieldButton02"_id, "AIgroup_GenShieldButton03"_id, "AIgroup_GenShieldButton04"_id};
constexpr const char* kColossusPicture = "INGAME.HUD_AllyImg_Colossus";
}
void AlkNCC::forget_progress() {
    check_timer = damage_timer = door_help_timer = shield_timer = colossus_help_timer = vo_timer = 0;
    outside = 1;
    colossus_seen = colossus_lost = fighting = damaging = said_75_percent = said_50_percent = sent_to_third = 0;
    next_damage = 0;
}
Fighter* AlkNCC::the_colossus() {
    if (!colossus) colossus = keep(group_slot(colossus_group.get(), 0));
    return colossus.get();
}

bool AlkNCC::on(int32_t in, const Notice& n) {
    if (in == kAlways) return always(n);
    if (in == Start) return before_generators(n);
    if (in >= FirstGenerator && in <= FourthGenerator) return at_generator(in, n);
    return false;
}

bool AlkNCC::always(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        provide({"AlkNCC_AdvanceState", "AlkNCC_GeneratorDestroyed", "AlkNCC_CheckColossus", "AlkNCC_DamageColossus", "AlkNCC_GhostJason", "AlkNCC_EnterInner",
            "AlkNCC_EnterOuter", "AlkNCC_FirstShieldReminder", "AlkNCC_ShieldReminder", "AlkNCC_CancelShieldReminder", "AlkNCC_PlayHydraVO", "AlkNCC_GenBattleStart",
            "AlkNCC_ColossusHelpText", "AlkNCC_CancelTimers", "AlkNCC_HelpTextColDoor", "ScriptMessageManager"});
        hud::ally_bars(true, false);
        hero = keep(the_hero());
        colossus_group = keep(require_group("AIGroup_Colossus"_id));
        listen_to_groups(kGeneratorGroups);
        colossus = {};
        clock = {keep(the_clock())};
        forget_progress();
        failed = checkpoint = 0;
        shield_voice.load(0x8a1f409);
        colossus_voice.load(0x67b6503);
        return true;
    case Event::Update: return true;
    case Event::Reset: {
        colossus = {};
        forget_progress();
        const bool from_checkpoint = failed && checkpoint;
        if (from_checkpoint) hero->start_place = "PlayerOne"_id;
        play(from_checkpoint ? "CheckpointReset"_id : "LevelReset"_id);
        go(from_checkpoint ? ThirdGenerator : Start);
        if (!failed && checkpoint) drop_collected_items();
        failed = 0;
        return true;
    }
    case Event::Leave:
        withdraw({"AlkNCC_AdvanceState", "AlkNCC_GeneratorDestroyed", "AlkNCC_CheckColossus", "AlkNCC_DamageColossus", "AlkNCC_GhostJason", "AlkNCC_EnterInner",
            "AlkNCC_EnterOuter", "AlkNCC_FirstShieldReminder", "AlkNCC_ShieldReminder", "AlkNCC_CancelShieldReminder", "AlkNCC_PlayHydraVO", "AlkNCC_GenBattleStart",
            "AlkNCC_ColossusHelpText", "AlkNCC_CancelTimers", "AlkNCC_HelpTextColDoor", "ScriptMessageManager"});
        ignore_groups(kGeneratorGroups);
        return true;
    case Event::Call: return called(n);
    case Event::Report:
        if (n.name != report::group_all_dead) return false;
        switch (n.id()) {
        case "AIGroup_Colossus"_id:
            colossus_lost = 1;
            fighting = 0;
            clock.cancel_if_set(check_timer);
            play("Mission_ColossusLives_Failed"_id);
            break;
        case "AIGroup_GenDefense01"_id:
            call("AlkNCC_CancelTimers"_id);
            play("Generator_01_Trigger"_id);
            fighting = damaging = 0;
            break;
        case "AIGroup_GenDefense02"_id:
        case "AIGroup_GenDefense03"_id:
        case "AIGroup_GenDefense04"_id:
            call("AlkNCC_CancelTimers"_id);
            fighting = damaging = 0;
            break;
        case "AIgroup_GenShieldButton01"_id: play("Jason_Trigger01"_id); break;
        case "AIgroup_GenShieldButton02"_id: play("Jason_Trigger02"_id); break;
        case "AIgroup_GenShieldButton03"_id: play("Jason_Trigger03"_id); break;
        case "AIgroup_GenShieldButton04"_id: play("Jason_Trigger04"_id); break;
        }
        return true;
    }
    return false;
}

bool AlkNCC::called(const Notice& n) {
    switch (n.name) {
    case "AlkNCC_CheckColossus"_id: check_colossus(); return true;
    case "AlkNCC_DamageColossus"_id: damage_colossus(); return true;
    case "AlkNCC_EnterOuter"_id:
        outside = 1;
        if (damaging) call("AlkNCC_DamageColossus"_id);
        return true;
    case "AlkNCC_EnterInner"_id:                   // Colossus is safe while Nightcrawler is near him
        outside = 0;
        clock.cancel_if_set(damage_timer);
        return true;
    case "AlkNCC_FirstShieldReminder"_id:
        play("Text_HelpShield01_Active"_id);
        shield_timer = call_later(30, "AlkNCC_ShieldReminder"_id);
        return true;
    case "AlkNCC_ShieldReminder"_id: {
        static constexpr uint32_t kTexts[] = {"Text_HelpRemShieldA_Active"_id, "Text_HelpRemShieldB_Active"_id};
        if (outside) shield_voice.play();
        play(random_choice(kTexts));
        shield_timer = call_later(30, "AlkNCC_ShieldReminder"_id);
        return true;
    }
    case "AlkNCC_CancelShieldReminder"_id: clock.cancel_if_set(shield_timer); return true;
    case "AlkNCC_ColossusHelpText"_id:
        if (outside) {
            static constexpr uint32_t kTexts[] = {"Text_HelpColossusA_Active"_id, "Text_HelpColossusB_Active"_id, "Text_HelpColossusC_Active"_id};
            colossus_voice.play();
            play(random_choice(kTexts));
        }
        colossus_help_timer = call_later(30, "AlkNCC_ColossusHelpText"_id);
        return true;
    case "AlkNCC_CancelTimers"_id:
        clock.cancel_if_set(vo_timer);
        clock.cancel_if_set(colossus_help_timer);
        return true;
    case "ScriptMessageManager"_id:
        if (n.id() != "MissionFailed"_id) return true;
        if (checkpoint) {
            hero->start_place = "Checkpoint"_id;
            require_entity("AIspawn_wave_start"_id, Kind::Spawn)->receive(0x17b87a4);
            require_target("TDestructible_Con01"_id)->receive(0x17b87a4);
            require_target("TDestructible_Con02"_id)->receive(0x17b87a4);
        }
        failed = 1;
        return true;
    }
    return false;
}
void AlkNCC::check_colossus() {
    check_timer = 0;
    if (!fighting) return;
    if (outside) {
        const float now = float(the_colossus()->health.current());
        if (colossus->health.maximum() * kQuarter >= now) {
            play("VO_Colossus_0005"_id);
            return;                                // and is not looked after any more
        }
        if (colossus->health.maximum() * kHalf >= now && !said_50_percent) {
            play("VO_Colossus_0035"_id);
            said_50_percent = 1;
        }
        if (colossus->health.maximum() * kThreeQuarters >= now && !said_75_percent) {
            play("VO_Colossus_0036"_id);
            said_75_percent = 1;
        }
    }
    check_timer = call_later(3, "AlkNCC_CheckColossus"_id);
}
// Colossus loses health after pauses of random length, more of it after longer ones.
void AlkNCC::damage_colossus() {
    damage_timer = 0;
    if (colossus_lost || !damaging) return;
    if (the_colossus()->health.current() > 0 && next_damage > 0) {
        hurt_protected(colossus.get(), next_damage, 0x14);
        hud::ally_picture(kColossusPicture);
    }
    const float pause = float(ColossusTuning::shortest_pause + random_below(ColossusTuning::pause_range) + 1);
    next_damage = by_difficulty<float>(ColossusTuning::damage_easy, ColossusTuning::damage_normal, ColossusTuning::damage_hard) * pause;
    damage_timer = call_later(pause, "AlkNCC_DamageColossus"_id);
}

bool AlkNCC::before_generators(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        checkpoint = 0;
        door_help_timer = call_later(60, "AlkNCC_HelpTextColDoor"_id);
        return true;
    case Event::Update:
    case Event::Reset: return true;
    case Event::Leave: clock.cancel_if_set(door_help_timer); return true;
    case Event::Call:
        switch (n.name) {
        case "AlkNCC_AdvanceState"_id: go(FirstGenerator); return true;
        case "AlkNCC_GhostJason"_id: play("Jason_Portal_01"_id); return true;
        case "AlkNCC_HelpTextColDoor"_id:
            door_help_timer = call_later(60, n.name);
            play("Text_HelpOpenDoor_Active"_id);
            return true;
        }
        return false;
    default: return false;
    }
}

void AlkNCC::send_colossus(uint32_t place, uint32_t path) {
    the_colossus()->move_to(find_entity(place)->position());
    colossus->patrol_path = path;
}
bool AlkNCC::at_generator(int32_t in, const Notice& n) {
    struct Generator {
        uint32_t destroyed, portal, defenders;
        float voice_after;
    };
    static constexpr Generator kGenerators[] = {
        {"Generator_01_Destroyed"_id, "Jason_Portal_02"_id, "AIGroup_GenDefense01"_id, 15},
        {"Generator_02_Destroyed"_id, "Jason_Portal_03"_id, "AIGroup_GenDefense02"_id, 20},
        {"Generator_03_Destroyed"_id, "Jason_Portal_04"_id, "AIGroup_GenDefense03"_id, 25},
        {"Generator_04_Destroyed"_id, "Jason_Portal_05"_id, "AIGroup_GenDefense04"_id, 30},
    };
    const Generator& here = kGenerators[in - FirstGenerator];
    switch (n.event) {
    case Event::Enter:
        if (in == FirstGenerator) {
            hud::show_ally(true);
            hud::ally_picture(kColossusPicture);
            shield_timer = call_later(30, "AlkNCC_FirstShieldReminder"_id);
            return true;
        }
        if (in == SecondGenerator) send_colossus("AnimObj_ColossusMove02"_id, "AIPatrolPath_Colossus02"_id);
        if (in == ThirdGenerator) {
            checkpoint = 1;
            keep_collected_items();
        }
        if (in == FourthGenerator) send_colossus("AnimObj_ColossusMove04"_id, "AIPatrolPath_Colossus04"_id);
        shield_timer = call_later(30, "AlkNCC_ShieldReminder"_id);
        return true;
    case Event::Update:
        if (in == FirstGenerator && !colossus_seen && !colossus && the_colossus()) colossus_seen = 1;
        if (in == ThirdGenerator && !sent_to_third && the_colossus()) { // he may have to appear first, after a new attempt
            send_colossus("AnimObj_ColossusMove03"_id, "AIPatrolPath_Colossus03"_id);
            sent_to_third = 1;
        }
        return true;
    case Event::Reset:
    case Event::Leave: return true;
    case Event::Call:
        switch (n.name) {
        case "AlkNCC_AdvanceState"_id:
            if (in == FourthGenerator) return false;
            go(in + 1);
            return true;
        case "AlkNCC_GeneratorDestroyed"_id:
            play(here.destroyed);
            if (in != FourthGenerator) call("AlkNCC_AdvanceState"_id);
            return true;
        case "AlkNCC_GhostJason"_id: play(here.portal); return true;
        case "AlkNCC_GenBattleStart"_id:
            vo_timer = call_later(here.voice_after, "AlkNCC_PlayHydraVO"_id);
            colossus_help_timer = call_later(30, "AlkNCC_ColossusHelpText"_id);
            check_timer = call_later(3, "AlkNCC_CheckColossus"_id);
            fighting = 1;
            damage_timer = call_later(ColossusTuning::first_damage_after, "AlkNCC_DamageColossus"_id);
            next_damage = 0;
            damaging = 1;
            return true;
        case "AlkNCC_PlayHydraVO"_id:
            say(here.defenders, 0xd432a93);
            vo_timer = call_later(float(next_random() % 5 + 13), n.name);
            return true;
        }
        return false;
    default: return false;
    }
}

// ---- the drones of AlkNCD -------------------------------------------------------------------------------------
// Up to eight at a time. The list hears of new ones from their spawns and of the end of each one from the drone itself.
namespace {
port::addr as_entity_listener(DroneTracker* t) { return t ? guest::to_guest(&t->entity_table) : 0; }
}
uint32_t add_drone(Entity* drone, uint32_t) {
    for (auto& place : *original::drones)
        if (!place) {
            place = keep(drone);
            original::add_entity_listener(drone, as_entity_listener(original::drone_tracker->get()));
            return 1;
        }
    return 0;                                      // no room: ends the search through the level
}
void DroneTracker::spawned(Entity* drone, uint32_t) { add_drone(drone, 0); }
void DroneTracker::gone(uint32_t* listener, Entity* drone) {
    (void)listener;
    for (auto& place : *original::drones)
        if (place.get() == drone) {
            place = {};
            return;
        }
}
DroneTracker* DroneTracker::destructor(uint32_t flags) {
    entity_table = original::kEntityListenerTable;
    if (flags & 1) zge::operator_delete(this);
    return this;
}
DroneTracker* DroneTracker::destructor_by_listener(uint32_t* listener, uint32_t flags) {
    return guest::ptr<DroneTracker>(guest::to_guest(listener) - offsetof(DroneTracker, entity_table))->destructor(flags);
}
uint32_t listen_to_mob_spawn(Entity* spawn, DroneTracker* tracker) {
    port::virtual_call<void>(spawn, 44, tracker, 0u);
    return 1;
}
uint32_t ignore_mob_spawn(Entity* spawn, DroneTracker* tracker) {
    port::virtual_call<void>(spawn, 45, tracker);
    return 1;
}
void track_drones() {
    auto* const tracker = static_cast<DroneTracker*>(zge::operator_new(sizeof(DroneTracker)));
    if (tracker) *tracker = {original::kDroneTrackerTable, original::kDroneTrackerEntityTable};
    *original::drone_tracker = keep(tracker);
    for (auto& place : *original::drones) place = {};
    original::for_all_of_kind("Mobile"_id, original::kAddDrone);
    original::for_all_of_kind("MobSpawn"_id, original::kListenToMobSpawn, guest::to_guest(tracker));
}
void forget_drones() {
    DroneTracker* const tracker = original::drone_tracker->get();
    if (!tracker) return;
    original::for_all_of_kind("MobSpawn"_id, original::kIgnoreMobSpawn, guest::to_guest(tracker));
    for (const auto& drone : *original::drones)
        if (drone) original::remove_entity_listener(drone.get(), as_entity_listener(tracker));
    port::virtual_call<void>(&tracker->entity_table, 0, 1u);
    *original::drone_tracker = {};
}
void tell_drones(uint32_t message) {
    for (const auto& drone : *original::drones)
        if (drone) drone->receive(message);
}

// ==== AlkNCD: tear the Sentinels apart before they have killed Colossus ======================================
namespace {
struct SentinelTuning {
    static constexpr original::Tuning<float> time_limit{0x8c4738};
};
constexpr uint32_t kSentinels[] = {"AIGroup_Sentinel_01"_id, "AIGroup_Sentinel_02"_id, "AIGroup_Sentinel_03"_id};
const float kFullHealth = 100, kOne = 1;
}
void AlkNCD::forget_progress() {
    first_sentinel = listened_to = {};
    help_timer = damage_timer = 0;
    colossus_health = kFullHealth;
    next_damage = 0;
    removed_sentinels = sentinel_spawned = 0;
    watch_shoulder = watch_first_damage = 1;
    said_75_percent = said_50_percent = said_25_percent = colossus_dead = sentinels_dead = 0;
}

bool AlkNCD::on(int32_t in, const Notice& n) {
    if (in == kAlways) return always(n);
    if (in != 0) return false;
    return n.event == Event::Enter || n.event == Event::Update || n.event == Event::Reset || n.event == Event::Leave;
}

bool AlkNCD::always(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        provide({"AlkNCD_FirstSentinelSpawned", "AlkNCD_StartHelpTimer", "AlkNCD_StartDamageTimer", "AlkNCD_DamageColossus", "AlkNCD_StratHelpText", "AlkNCD_CheckSentShoulder"});
        hud::ally_bars(true, false);
        clock = {keep(the_clock())};
        forget_progress();
        first_attempt = 1;
        teleporting = 0;
        listen_to_groups(kSentinels);
        hud::show_ally(true);
        hud::ally_picture(kColossusPicture);
        hero = keep(the_hero());
        hero->used = 0;
        track_drones();
        return true;
    case Event::Update: update(); return true;
    case Event::Reset:
        forget_progress();
        first_attempt = 0;
        hud::ally_health(kFullHealth);
        hero->used = 0;
        hud::show_ally(true);
        hud::ally_picture(kColossusPicture);
        play("LevelReset"_id);
        return true;
    case Event::Leave:
        withdraw({"AlkNCD_FirstSentinelSpawned", "AlkNCD_StartHelpTimer", "AlkNCD_StartDamageTimer", "AlkNCD_DamageColossus", "AlkNCD_StratHelpText", "AlkNCD_CheckSentShoulder"});
        ignore_groups(kSentinels);
        forget_drones();
        return true;
    case Event::Call: return called(n);
    case Event::Report: return reported(n);
    }
    return false;
}
void AlkNCD::update() {
    if (colossus_dead || sentinels_dead) return;
    if (watch_shoulder) call("AlkNCD_CheckSentShoulder"_id);
    if (!damage_timer) call("AlkNCD_StartDamageTimer"_id);
    if (hero->teleporting()) {
        if (!teleporting) {
            tell_drones(0x49bd23f);      // they lose sight of him
            teleporting = 1;
        }
    } else teleporting = 0;
    if (watch_first_damage && sentinel_spawned && !first_sentinel) {
        first_sentinel = keep(group_slot(require_group("AIGroup_Sentinel_01"_id), 0));
        listen_to_damage_of(first_sentinel->attackable.owner());
        listened_to = first_sentinel;
    }
}
bool AlkNCD::called(const Notice& n) {
    switch (n.name) {
    case "AlkNCD_FirstSentinelSpawned"_id: sentinel_spawned = 1; return true;
    case "AlkNCD_StartHelpTimer"_id: help_timer = call_later(5, "AlkNCD_StratHelpText"_id); return true;
    case "AlkNCD_StratHelpText"_id:
        play("Text_Strat01_Active"_id);
        help_timer = call_later(30, n.name);
        return true;
    case "AlkNCD_CheckSentShoulder"_id:
        if (!hero->has_used(Power::SentinelShoulder)) return true;
        clock.cancel_if_set(help_timer);
        watch_shoulder = 0;
        play("Text_Strat02_Active"_id);
        return true;
    case "AlkNCD_StartDamageTimer"_id: {
        // Colossus holds out for the time limit, whatever the player does. The last quarter goes in one piece.
        const x87 per_second = x87(kFullHealth) / SentinelTuning::time_limit;
        const float last_part = 25;
        float pause;
        if (last_part * per_second >= colossus_health) {
            pause = float(colossus_health / per_second);
            next_damage = colossus_health + kOne;
        } else {
            pause = float(next_random() % 10 + 15);
            next_damage = float(pause * per_second);
        }
        damage_timer = call_later(pause, "AlkNCD_DamageColossus"_id);
        return true;
    }
    case "AlkNCD_DamageColossus"_id: damage_colossus(); return true;
    }
    return false;
}
void AlkNCD::damage_colossus() {
    damage_timer = 0;
    if (sentinels_dead || colossus_dead) return;
    if (colossus_health > 0) {
        const float left = colossus_health - next_damage;
        colossus_health = left >= kFullHealth ? kFullHealth : left > 0 ? left : 0;
        hud::ally_health(colossus_health);
    }
    if (colossus_health == 0) {
        colossus_dead = 1;
        play("ColossusDead"_id);
        return;
    }
    // Only the first text that is still to come: a large loss of health can leave one out until later.
    if (said_25_percent) return;
    if (colossus_health <= 25) {
        play("VO_Colossus_1090"_id);
        said_25_percent = 1;
        return;
    }
    if (said_50_percent) return;
    if (colossus_health <= 50) {
        play("VO_Colossus_0050"_id);
        said_50_percent = 1;
        return;
    }
    if (said_75_percent || colossus_health > 75) return;
    play("VO_Colossus_0040"_id);
    said_75_percent = 1;
}
bool AlkNCD::reported(const Notice& n) {
    switch (n.name) {
    case report::group_all_dead:
        if (colossus_dead) return true;
        switch (n.id()) {
        case "AIGroup_Sentinel_01"_id: play("Sentinel_Group01_Defeated"_id); break;
        case "AIGroup_Sentinel_02"_id: play("Sentinel_Group02_Defeated"_id); break;
        case "AIGroup_Sentinel_03"_id:
            sentinels_dead = 1;
            play("Sentinel_Group03_Defeated"_id);
            break;
        }
        return true;
    case report::damage:
        if (watch_first_damage) {
            play("Text_Strat03_Active"_id);
            watch_first_damage = 0;
        }
        return true;
    case report::member_removed: {
        // The original reads one place behind its four lines when a fifth Sentinel falls; the level has only four.
        static constexpr uint32_t kLines[] = {"VO_NC_0025"_id, "VO_NC_0035"_id, "VO_NC_1035"_id, "VO_NC_0030"_id};
        if (removed_sentinels < std::size(kLines)) play(kLines[removed_sentinels]);
        if (removed_sentinels < 4) ++removed_sentinels;
        sentinel_spawned = 0;
        return true;
    }
    }
    return false;
}

// ==== AlkNCE: through the tunnel, switch off the security system, destroy the generators =====================
namespace {
constexpr uint32_t kSecurityWaves[] = {"AIgroup_wave_A"_id, "AIgroup_wave_B"_id, "AIGroup_wave_C"_id};
constexpr uint32_t kReactorWaves[] = {"AIgroup_wave_Dgen01"_id, "AIgroup_wave_Egen02"_id, "AIgroup_wave_Fend"_id};
}
void AlkNCE::forget_progress() {
    reset_alarm_timer = alarm_sound_timer = help_timer = 0;
    watch_health = in_tunnel = 1;
    alarm_seen = 0;
    dead_a = dead_b = dead_c = dead_generator_1 = dead_generator_2 = dead_end = 0;
    first_help_room = first_help_system = first_help_generators = first_help_exit = 1;
    generators_just_disabled = 0;
}
// Every 45 seconds; the first time comes without a text.
bool AlkNCE::repeat_help(uint32_t function, uint32_t& first) {
    help_timer = call_later(45, function);
    const bool silent = first;
    first = 0;
    return !silent;
}

bool AlkNCE::on(int32_t in, const Notice& n) {
    switch (in) {
    case kAlways: return always(n);
    case Security: return in_security(n);
    case Generators: return at_generators(n);
    }
    return false;
}

bool AlkNCE::always(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        provide({"AlkNCE_AdvanceState", "AlkNCE_CheckHealth", "AlkNCE_NCInTunnel", "AlkNCE_NCInGenRoom", "AlkNCE_CancelHelpTimer", "AlkNCE_SecRoomHelpText", "AlkNCE_CancelAlarmReset"});
        clock = {keep(the_clock())};
        forget_progress();
        hero = keep(the_hero());
        return true;
    case Event::Update:
        if (watch_health) call("AlkNCE_CheckHealth"_id);
        return true;
    case Event::Reset:
        forget_progress();
        play("LevelReset"_id);
        return true;
    case Event::Leave:
        withdraw({"AlkNCE_AdvanceState", "AlkNCE_CheckHealth", "AlkNCE_NCInTunnel", "AlkNCE_NCInGenRoom", "AlkNCE_CancelHelpTimer", "AlkNCE_SecRoomHelpText", "AlkNCE_CancelAlarmReset"});
        return true;
    case Event::Report:
        if (n.name != report::group_all_dead) return false;
        switch (n.id()) {
        case "AIgroup_wave_A"_id: dead_a = 1; break;
        case "AIgroup_wave_B"_id: dead_b = 1; break;
        case "AIGroup_wave_C"_id: dead_c = 1; play("WaveCDead"_id); break;
        case "AIgroup_wave_Dgen01"_id: dead_generator_1 = 1; break;
        case "AIgroup_wave_Egen02"_id: dead_generator_2 = 1; break;
        case "AIgroup_wave_Fend"_id: dead_end = 1; break;
        }
        return true;
    case Event::Call:
        switch (n.name) {
        case "AlkNCE_CheckHealth"_id: {
            const float now = float(hero->health.current());
            if (hero->health.maximum() * kQuarter >= now) {
                play("Text_HelpHeal_Active"_id);
                watch_health = 0;
            }
            return true;
        }
        case "AlkNCE_NCInTunnel"_id:
            in_tunnel = 1;
            if (generators_just_disabled) {
                play("VO_NC_0040"_id);
                generators_just_disabled = 0;
            }
            return true;
        case "AlkNCE_NCInGenRoom"_id: in_tunnel = 0; return true;
        case "AlkNCE_CancelHelpTimer"_id: clock.cancel_if_set(help_timer); return true;
        case "AlkNCE_SecRoomHelpText"_id:
            if (repeat_help(n.name, first_help_room)) play("Text_HelpSecRoom_Active"_id);
            return true;
        }
        return false;
    }
    return false;
}

bool AlkNCE::in_security(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        provide({"AlkNCE_AlarmTriggered", "AlkNCE_ResetAlarm", "AlkNCE_SecSysHelpText", "AlkNCE_MainRoomApproach", "AlkNCE_PlayHydraVO_0005", "AlkNCE_PlayHydraVO_0006"});
        listen_to_groups(kSecurityWaves);
        return true;
    case Event::Leave:
        withdraw({"AlkNCE_AlarmTriggered", "AlkNCE_ResetAlarm", "AlkNCE_SecSysHelpText", "AlkNCE_MainRoomApproach", "AlkNCE_PlayHydraVO_0005", "AlkNCE_PlayHydraVO_0006"});
        ignore_groups(kSecurityWaves);
        return true;
    case Event::Update:
    case Event::Reset: return true;
    case Event::Call:
        switch (n.name) {
        case "AlkNCE_AdvanceState"_id:
            call("AlkNCE_CancelHelpTimer"_id);
            go(Generators);
            return true;
        case "AlkNCE_CancelAlarmReset"_id: clock.cancel_if_set(reset_alarm_timer); return true;
        case "AlkNCE_AlarmTriggered"_id: {
            const bool again = alarm_seen;
            alarm_seen = 1;
            if (!again && in_tunnel) {
                play("AlarmSpawnA"_id);
                reset_alarm_timer = call_later(15, "AlkNCE_ResetAlarm"_id);
            } else {
                play("AlarmSpawnB"_id);
                alarm_sound_timer = play_later(120, "StopAlarmSound"_id);
            }
            return true;
        }
        case "AlkNCE_ResetAlarm"_id:
            reset_alarm_timer = 0;
            play("ResetAlarm"_id);
            return true;
        case "AlkNCE_SecSysHelpText"_id:
            if (repeat_help(n.name, first_help_system)) play("Text_HelpSecSys_Active"_id);
            return true;
        case "AlkNCE_MainRoomApproach"_id:
            if (!dead_a) say_nearby("AIgroup_wave_A"_id, "Vox_alknce_hydstr_0020"_id);
            return true;
        case "AlkNCE_PlayHydraVO_0005"_id:
            if (!dead_a) say_nearby("AIgroup_wave_A"_id, "Vox_alknce_hydstr_0005"_id);
            return true;
        case "AlkNCE_PlayHydraVO_0006"_id:
            if (!dead_b) say_nearby("AIgroup_wave_B"_id, "Vox_alknce_hydstr_0006"_id);
            return true;
        }
        return false;
    default: return false;
    }
}

bool AlkNCE::at_generators(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        provide({"AlkNCE_FirstGenDown", "AlkNCE_GensDisabled", "AlkNCE_DisableGensHelpText", "AlkNCE_ExitDoorHelpText", "AlkNCE_GenC1Approach", "AlkNCE_GenC2Approach", "AlkNCE_ExitApproach"});
        listen_to_groups(kReactorWaves);
        clock.cancel_if_set(alarm_sound_timer);
        return true;
    case Event::Leave:
        withdraw({"AlkNCE_FirstGenDown", "AlkNCE_GensDisabled", "AlkNCE_DisableGensHelpText", "AlkNCE_ExitDoorHelpText", "AlkNCE_GenC1Approach", "AlkNCE_GenC2Approach", "AlkNCE_ExitApproach"});
        ignore_groups(kReactorWaves);
        return true;
    case Event::Update: return true;
    case Event::Reset: go(Security); return true;
    case Event::Call:
        switch (n.name) {
        case "AlkNCE_FirstGenDown"_id:
            call("AlkNCE_CancelHelpTimer"_id);
            first_help_generators = 1;
            return true;
        case "AlkNCE_GensDisabled"_id:
            call("AlkNCE_CancelHelpTimer"_id);
            generators_just_disabled = 1;
            return true;
        case "AlkNCE_DisableGensHelpText"_id: {
            static constexpr uint32_t kTexts[] = {"Text_HelpDisableGensA_Active"_id, "Text_HelpDisableGensB_Active"_id};
            if (repeat_help(n.name, first_help_generators)) play(random_choice(kTexts));
            return true;
        }
        case "AlkNCE_ExitDoorHelpText"_id: {
            static constexpr uint32_t kTexts[] = {"Text_HelpExitDoorA_Active"_id, "Text_HelpExitDoorB_Active"_id};
            if (repeat_help(n.name, first_help_exit)) play(random_choice(kTexts));
            return true;
        }
        case "AlkNCE_GenC1Approach"_id:
            return true;                           // nobody speaks here, although the mission knows whether the wave is dead
        case "AlkNCE_GenC2Approach"_id:
            if (!dead_generator_2) say_nearby("AIgroup_wave_Egen02"_id, "Vox_alknce_hydstr_0011"_id);
            return true;
        case "AlkNCE_ExitApproach"_id:
            if (!dead_end) say_nearby("AIgroup_wave_Fend"_id, "Vox_alknce_hydstr_0021"_id);
            return true;
        }
        return false;
    default: return false;
    }
}
} // namespace xmn::heroes
