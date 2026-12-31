// MMoldIMA: Iceman destroys the five transistors of the core and escapes before the time is up.
// MMoldNCB: Nightcrawler destroys the three memory banks (crystals.h).
#include "world/mission.h"
#include "world/spawner.h"
#include "heroes/levels.h"
#include "heroes/original.h"
#include "effects/lines.h"
#include "zge/memory.h"
#include "zge/random.h"
#include <algorithm>

namespace xmn::heroes {
using zge::x87;
namespace {
constexpr uint32_t kDisable = "Disable"_id, kDespawn = "Despawn"_id;
struct ImaTuning { static constexpr original::Tuning<float> escape_start{0x8c4ed0}, easy{0x8c4ee8}, normal{0x8c4f00}, hard{0x8c4f18}; };

Voice& core_voice() { return *guest::ptr<Voice>(original::mold_ima_voice); }
void stop_clock() {
    uint32_t& timer = *original::mold_ima_timer;
    cancel(timer);
    timer = 0;
}
world::Spawner* spawner_of(SpawnManager* s) { return reinterpret_cast<world::Spawner*>(s); }
}

// ================================================ MMoldIMA ====================================================
bool MMoldIMA::on(int32_t in, const Notice& n) {
    if (in < 0) return always(n);
    switch (in) {
    case Setup: return in_setup(n);
    case Core: return in_core_room(n);
    case Escape: return in_escape(n);
    }
    return false;
}
bool MMoldIMA::always(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        escape_time = 0;
        provide({"SetupCoreRoom", "EnteredCore", "TransistorDestroyed", "TriggerEndLevel", "ScriptMessageManager", "TimerUp", "EscapeCoreRoom"});
        hero = keep(the_hero());
        time_limit = by_difficulty<float>(ImaTuning::easy, ImaTuning::normal, ImaTuning::hard, ImaTuning::hard);
        return true;
    case Event::Reset:
        restart = 1;
        stop_clock();
        play("ResetLevel"_id);
        if (in_core && failed) {
            choose_place = 1;
            return true;
        }
        from_core = 0;
        choose_place = 0;
        drop_collected_items();
        return true;
    case Event::Leave:
        withdraw({"SetupCoreRoom", "EnteredCore", "TransistorDestroyed", "TriggerEndLevel", "ScriptMessageManager", "TimerUp", "EscapeCoreRoom"});
        return true;
    case Event::Update:
        if (!restart) return true;
        if (!from_core) go(Setup);
        else {
            play("EndLevelSetup"_id);
            go(Core);
        }
        return true;
    case Event::Call:
        if (!n.name) return false;
        if (n.name == "SetupCoreRoom"_id) {
            go(Core);
            return true;
        }
        if (n.name == "EnteredCore"_id) {
            stop_clock();
            in_core = 1;
            keep_collected_items();
            choose_place = 1;
            return true;
        }
        if (n.name == "ScriptMessageManager"_id) {
            if (n.id() != "MissionFailed"_id) return true;
            failed = 1;
            if (!in_core) return true;
            from_core = 1;
            the_hero()->start_place = "Checkpoint"_id;
            return true;
        }
        if (n.name == "TimerUp"_id) {
            *original::mold_ima_timer = 0;
            play("MissionFail"_id);
            return true;
        }
        if (n.name != "EscapeCoreRoom"_id) return false;
        if (Entity* const e = find_entity("MobSpawn_EndRoom01"_id)) {
            e->receive(kDisable);
            e->receive(kDespawn);
        }
        return true;
    default: return false;
    }
}
bool MMoldIMA::in_setup(const Notice& n) {
    if (n.event != Event::Enter) return false;
    choose_place = 0;
    transistors = 0;
    escape_time = 0;
    restart = 0;
    death_started = 0;
    in_core = 0;
    from_core = 0;
    failed = 0;
    *original::mold_ima_timer = count_down(time_limit, "TimerUp"_id);
    play("LevelStart"_id);
    the_hero()->start_place = "PlayerOne"_id;
    return true;
}
bool MMoldIMA::in_core_room(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        if (failed) play("ResetCoreRoom"_id);
        choose_place = 0;
        transistors = 0;
        escape_time = 0;
        restart = 0;
        death_started = 0;
        in_core = 0;
        failed = 0;
        the_hero()->start_place = "PlayerOne"_id;
        return true;
    case Event::Update:
        if (choose_place) {
            static const float kUnit = 0x1p-31f, kPlaces = 3.0f;
            const uint32_t place = uint32_t(zge::whole_towards_zero(x87(int32_t(next_random() & 0x7fffffff)) * kUnit * kPlaces));
            play(place == 0 ? "EnableCoreSpawnPt01"_id : place == 1 ? "EnableCoreSpawnPt02"_id : "EnableCoreSpawnPt03"_id);
            choose_place = 0;
        }
        if (transistors >= 5) go(Escape);
        return true;
    case Event::Call: {
        if (n.name != "TransistorDestroyed"_id) return false;
        choose_place = 1;
        ++transistors;
        // The voice for the second to the fifth; the names are not in any file.
        constexpr uint32_t kLines[] = {0x1ab8b85, 0x1ab8c70, 0x1ab8c75, 0x1ab8c00};
        if (transistors - 2 < std::size(kLines)) core_voice().load(kLines[transistors - 2]);
        core_voice().play();
        return true;
    }
    default: return false;
    }
}
bool MMoldIMA::in_escape(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        escape_time = 0;
        play("DisplayEscapeCore"_id);
        *original::mold_ima_timer = count_down(ImaTuning::escape_start, 0);
        return true;
    case Event::Update:
        if (!death_started && escape_time > ImaTuning::escape_start) {
            play("EnableCoreDeath"_id);
            death_started = 1;
            return true;
        }
        escape_time = float(x87(escape_time) + n.seconds());
        return true;
    default: return false;
    }
}

// ================================================ MMoldNCB ====================================================
namespace {
constexpr uint32_t kBanks = 3, kGuardians = 13;
constexpr uint32_t kShields[kBanks] = {"TDestructible_CrystalSheildB01"_id, "TDestructible_CrystalSheildB02"_id, "TDestructible_CrystalSheildB03"_id};
constexpr uint32_t kBankFlames[kBanks] = {"TriggerHurtprop_CrystalFlame01"_id, "TriggerHurtprop_CrystalFlame02"_id, "TriggerHurtprop_CrystalFlame03"_id};
constexpr uint32_t kButtons[kBanks] = {"Button_MemoryBank01"_id, "Button_MemoryBank02"_id, "Button_MemoryBank03"_id};
constexpr uint32_t kButtonTexts[kBanks] = {"Trigger_buttontextB01"_id, "Trigger_buttontextB02"_id, "Trigger_buttontextB03"_id};
constexpr uint32_t kBankHurts[kBanks] = {"TriggerHurtprop_MemoryBank01"_id, "TriggerHurtprop_MemoryBank02"_id, "TriggerHurtprop_MemoryBank03"_id};
// The guardians: two of the first wave, four of the second, seven of the third.
constexpr uint32_t kCrystals[kGuardians] = {"TDestructible_Guardian01"_id, "TDestructible_Guardian02"_id, "TDestructible_Guardian03"_id, "TDestructible_Guardian04"_id,
    "TDestructible_Guardian05"_id, "TDestructible_Guardian06"_id, "TDestructible_Guardian07"_id, "TDestructible_Guardian08"_id, "TDestructible_Guardian09"_id,
    "TDestructible_Guardian10"_id, "TDestructible_Guardian11"_id, "TDestructible_Guardian12"_id, "TDestructible_Guardian13"_id};
constexpr uint32_t kFlames[kGuardians] = {"TriggerHurtprop_GuardianFlame01"_id, "TriggerHurtprop_GuardianFlame02"_id, "TriggerHurtprop_GuardianFlame03"_id,
    "TriggerHurtprop_GuardianFlame04"_id, "TriggerHurtprop_GuardianFlame05"_id, "TriggerHurtprop_GuardianFlame06"_id, "TriggerHurtprop_GuardianFlame07"_id,
    "TriggerHurtprop_GuardianFlame08"_id, "TriggerHurtprop_GuardianFlame09"_id, "TriggerHurtprop_GuardianFlame10"_id, "TriggerHurtprop_GuardianFlame11"_id,
    "TriggerHurtprop_GuardianFlame12"_id, "TriggerHurtprop_GuardianFlame13"_id};
constexpr uint32_t kPointsA[kGuardians] = {"AISpawnPt_WaveA01"_id, "AISpawnPt_WaveA02"_id, "AISpawnPt_WaveB01"_id, "AISpawnPt_WaveB02"_id, "AISpawnPt_WaveB03"_id,
    "AISpawnPt_WaveB04"_id, "AISpawnPt_WaveC01"_id, "AISpawnPt_WaveC02"_id, "AISpawnPt_WaveC03"_id, "AISpawnPt_WaveC04"_id, "AISpawnPt_WaveC05"_id,
    "AISpawnPt_WaveC06"_id, "AISpawnPt_WaveC07"_id};
constexpr uint32_t kPointsB[kGuardians] = {"AISpawnPt_WaveAA01"_id, "AISpawnPt_WaveAA02"_id, "AISpawnPt_WaveBB01"_id, "AISpawnPt_WaveBB02"_id, "AISpawnPt_WaveBB03"_id,
    "AISpawnPt_WaveBB04"_id, "AISpawnPt_WaveCC01"_id, "AISpawnPt_WaveCC02"_id, "AISpawnPt_WaveCC03"_id, "AISpawnPt_WaveCC04"_id, "AISpawnPt_WaveCC05"_id,
    "AISpawnPt_WaveCC06"_id, "AISpawnPt_WaveCC07"_id};
constexpr uint32_t kPointsC[kGuardians] = {"AISpawnPt_WaveAAA01"_id, "AISpawnPt_WaveAAA02"_id, "AISpawnPt_WaveBBB01"_id, "AISpawnPt_WaveBBB02"_id,
    "AISpawnPt_WaveBBB03"_id, "AISpawnPt_WaveBBB04"_id, "AISpawnPt_WaveCCC01"_id, "AISpawnPt_WaveCCC02"_id, "AISpawnPt_WaveCCC03"_id, "AISpawnPt_WaveCCC04"_id,
    "AISpawnPt_WaveCCC05"_id, "AISpawnPt_WaveCCC06"_id, "AISpawnPt_WaveCCC07"_id};
struct WaveSpawners { uint32_t a, b, c; };
constexpr WaveSpawners kWaveSpawners[] = {{"AISpawn_WaveA"_id, "AISpawn_WaveAA"_id, "AISpawn_WaveAAA"_id},
    {"AISpawn_WaveB"_id, "AISpawn_WaveBB"_id, "AISpawn_WaveBBB"_id}, {"AISpawn_WaveC"_id, "AISpawn_WaveCC"_id, "AISpawn_WaveCCC"_id}};
static_assert(kWaveSpawners[1].a == 0x7a32d92 && kWaveSpawners[2].b == 0xa32d903 && kWaveSpawners[2].c == 0x32d90d3);
// What is said in each wave.
struct WaveScenes { uint32_t bank_behind, half_done, guardian_done, all_done, bank_done; };
constexpr WaveScenes kWaveScenes[] = {
    {"FirstCrystalDestroyed"_id, "Wave1GuardianHalfDone"_id, "Wave1GuardianCrystalDestroyed"_id, "Wave1MemoryBankExposed"_id, "FirstMemoryBankDestroyed"_id},
    {"SecondCrystalDestroyed"_id, "Wave2GuardianHalfDone"_id, "Wave2GuardianCrystalDestroyed"_id, "Wave2MemoryBankExposed"_id, "SecondMemoryBankDestroyed"_id},
    {"ThirdCrystalDestroyed"_id, "Wave3GuardianHalfDone"_id, "Wave3GuardianCrystalDestroyed"_id, "Wave3MemoryBankExposed"_id, "ThirdMemoryBankDestroyed"_id}};
constexpr uint32_t kTaunt = "JasonVOFunction"_id, kHint = "HintFunction"_id, kResetSpawn = "ResetSpawn"_id;
constexpr float kTauntPause = 40.0f, kHintPause = 120.0f;
}

bool MMoldNCB::on(int32_t in, const Notice& n) {
    if (in < 0) return always(n);
    return in == 0 && playing(n);
}
bool MMoldNCB::always(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        create_banks();
        create_guardians();
        wave = 0;
        demon = keep(static_cast<SpawnManager*>(require_entity("AISpawn_DemonStone"_id, Kind::SpawnManager)));
        provide({"HintFunction", "JasonVOFunction", "ResetSpawn"});
        bank = {};
        cleared = using_button = 0;
        hint_timer = taunt_timer = 0;
        return true;
    case Event::Leave:
        remove_banks();
        remove_guardians();
        demon = {};
        bank = {};
        cleared = 0;
        withdraw({"HintFunction", "JasonVOFunction", "ResetSpawn"});
        cancel_if_set(taunt_timer);
        cancel_if_set(hint_timer);
        return true;
    case Event::Update:
        if (*original::mold_ncb_reset) {
            reset_banks();
            hide_guardians();
            *original::mold_ncb_reset = 0;
        }
        return true;
    default: return false;
    }
}
void MMoldNCB::start_taunts() {
    if (taunt_timer) cancel(taunt_timer);
    taunt_timer = call_later(kTauntPause, kTaunt);
}
bool MMoldNCB::playing(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        start_taunts();
        return true;
    case Event::Reset:
        *original::mold_ncb_reset = 1;
        if (demon) xmn::world::enable_spawner(spawner_of(demon.get()), 1);
        wave = 0;
        bank = {};
        cleared = using_button = 0;
        for (Wave& w : waves) w.destroyed = 0;
        start_taunts();
        return true;
    case Event::Report:
        if (!n.name) return false;
        if (n.name == report::begin_interaction) {
            using_button = 1;
            return true;
        }
        if (n.name == report::cancel_interaction) {
            using_button = 0;
            return true;
        }
        if (n.name != report::finish_interaction) return false;
        play(kWaveScenes[wave].bank_done);
        if (++wave == std::size(kWaveScenes)) cleared = 1;
        if (demon && !cleared) xmn::world::enable_spawner(spawner_of(demon.get()), 1);
        bank->set_state(MemoryBank::Destroyed);
        for (const Ptr<MemoryBank>& b : banks)
            if (b.get() != bank.get() && b->state != MemoryBank::Destroyed) b->set_state(MemoryBank::Active);
        bank = {};
        using_button = 0;
        return true;
    case Event::Call: {
        if (!n.name) return false;
        if (n.name == kTaunt) {
            play("MMoldNCB_DemonJasonVO"_id);
            taunt_timer = call_later(kTauntPause, kTaunt);
            return true;
        }
        if (n.name == kHint) {
            const uint32_t s = bank ? bank->state : uint32_t(MemoryBank::Active);
            if (s != MemoryBank::Exposed && s != MemoryBank::Buttonable) {
                hint_timer = 0;
                return true;
            }
            play(s == MemoryBank::Exposed ? "MMoldNCB_GuardianHint"_id : "MMoldNCB_MemoryHint"_id);
            hint_timer = call_later(kHintPause, kHint);
            return true;
        }
        if (n.name != kResetSpawn) return false;
        // The guardians of an open bank make their enemies come out again.
        if (bank && bank->state == MemoryBank::Exposed) xmn::world::enable_spawner(spawner_of(waves[wave].items.get()[0]->spawners[0].get()), 1);
        return true;
    }
    default: return false;
    }
}
void MMoldNCB::create_banks() {
    for (uint32_t i = 0; i < kBanks; ++i) {
        if (!banks[i]) {
            auto* const made = static_cast<MemoryBank*>(zge::operator_new(sizeof(MemoryBank)));
            banks[i] = keep(made ? made->construct(kShields[i], kBankFlames[i], kButtons[i], kButtonTexts[i], kBankHurts[i], this) : nullptr);
        }
        xmn::world::Mission::listen_to_button(reinterpret_cast<world::Mission*>(this), kButtons[i]);
    }
}
void MMoldNCB::create_guardians() {
    for (uint32_t i = 0; i < kGuardians; ++i) {
        const WaveSpawners& s = kWaveSpawners[i < 2 ? 0 : i < 6 ? 1 : 2];
        auto* const made = static_cast<GuardianCrystal*>(zge::operator_new(sizeof(GuardianCrystal)));
        guardians[i] = keep(made ? made->construct(kCrystals[i], kFlames[i], s.a, s.b, s.c, kPointsA[i], kPointsB[i], kPointsC[i], this) : nullptr);
    }
    const uint32_t first = guest::to_guest(&guardians[0]);
    waves[0] = {{first}, 2, 0};
    waves[1] = {{first + 2 * 4}, 4, 0};
    waves[2] = {{first + 6 * 4}, 7, 0};
}
void MMoldNCB::remove_banks() {
    for (uint32_t i = 0; i < kBanks; ++i) {
        xmn::world::Mission::ignore_button(reinterpret_cast<world::Mission*>(this), kButtons[i]);
        if (!banks[i]) continue;
        port::virtual_call<void>(banks[i].get(), 0, 1u);
        banks[i] = {};
    }
}
void MMoldNCB::remove_guardians() {
    for (const Wave& w : waves) {
        if (!w.items) continue;
        for (uint32_t i = 0; i < w.count; ++i)
            if (GuardianCrystal* const g = w.items.get()[i].get()) {
                port::virtual_call<void>(g, 0, 1u);
                w.items.get()[i] = {};
            }
        waves[0] = {}; // as in the original: always the first wave
    }
}
void MMoldNCB::hide_guardians() {
    for (const Wave& w : waves) {
        if (!w.items) continue;
        for (uint32_t i = 0; i < w.count; ++i)
            if (GuardianCrystal* const g = w.items.get()[i].get()) g->set_state(GuardianCrystal::Shielded);
    }
}
void MMoldNCB::wake_guardians() {
    const Wave& w = waves[wave];
    for (uint32_t i = 0; i < w.count; ++i) {
        GuardianCrystal* const g = w.items.get()[i].get();
        if (g->state != GuardianCrystal::Destroyed && g->state != GuardianCrystal::Active) g->set_state(GuardianCrystal::Active);
    }
}
void MMoldNCB::reset_banks() {
    for (const Ptr<MemoryBank>& b : banks)
        if (b && b->state != MemoryBank::Active) b->set_state(MemoryBank::Active);
}
void MMoldNCB::guardian_destroyed(GuardianCrystal*) {
    play(kWaveScenes[wave].guardian_done);
    Wave& w = waves[wave];
    if (++w.destroyed == w.count >> 1) play(kWaveScenes[wave].half_done);
    if (w.destroyed != w.count) return;
    play(kWaveScenes[wave].all_done);
    bank->set_state(MemoryBank::Buttonable);
}
void MMoldNCB::bank_destroyed(MemoryBank* destroyed) {
    const Wave& w = waves[wave];
    bank = keep(destroyed);
    if (w.destroyed == w.count) destroyed->set_state(MemoryBank::Buttonable);
    else destroyed->set_state(MemoryBank::Exposed);
    wake_guardians();
    if (demon) xmn::world::enable_spawner(spawner_of(demon.get()), 0);
    for (const Ptr<MemoryBank>& b : banks)
        if (b.get() != destroyed && b->state != MemoryBank::Destroyed) b->set_state(MemoryBank::Shielded);
    play(kWaveScenes[wave].bank_behind);
}
} // namespace xmn::heroes

namespace xmn::heroes {
// ================================================ MMoldWOB ====================================================
namespace {
constexpr uint32_t kSabretoothGroup = "AIGroup_Sabretooth"_id, kSabretoothSpawn = "AISpawn_Sabretooth"_id, kEdgeVoice = "funcSetEdgeVOTimer"_id;
// What Sabretooth may do (Behaviour::allowed): two bits that he has from the start, and one for when he is weak.
constexpr uint32_t kFirstBits = 0x300, kStrongBit = 0x100, kWeakBit = 0x80;
constexpr float kEdgeVoicePause = 30.0f, kDebrisDelay = 2.0f;
struct WobTuning { static constexpr original::Tuning<float> first_fury{0x8cd024}; }; // percent of his health
constexpr uint32_t kDebris[] = {"DropPlatformDebris01"_id, "DropPlatformDebris02"_id, "DropPlatformDebris03"_id, "DropPlatformDebris04"_id, "DropPlatformDebris05"_id,
    "DropPlatformDebris06"_id, "DropPlatformDebris07"_id, "DropPlatformDebris08"_id, "DropPlatformDebris09"_id, "DropPlatformDebris10"_id, "DropPlatformDebris11"_id,
    "DropPlatformDebris12"_id, "DropPlatformDebris13"_id, "DropPlatformDebris14"_id, "DropPlatformDebris15"_id, "DropPlatformDebris16"_id, "DropPlatformDebris17"_id,
    "DropPlatformDebris18"_id};

auto& fight() { return *original::mold_wob_fight; }
// Puts Wolverine at one trigger, looking at another.
void place_wolverine(uint32_t at, uint32_t towards) {
    Trigger* const from = as<Trigger>(find_entity(at));
    Entity* const face = as<Trigger>(find_entity(towards));
    port::Temporary<Vector> place;
    xmn::effects::read_place_of(from, &*place);
    Hero* const hero = the_hero();
    port::virtual_call<void>(hero, 23, &*place);
    original::look_at(hero, face, 0);
}
Fighter* first_of_sabretooths() {
    Group* const g = as<Group>(find_entity(kSabretoothGroup));
    return g ? living_member(g, 0) : nullptr;
}
void clear_fight() {
    auto& f = fight();
    f.wolverine_in = f.sabretooth_in = f.wolverine_out = f.sabretooth_out = 0;
    f.wall_collapsed = f.hurt_listened = f.debris_falls = 0;
    f.weakened = f.said_jump = f.said_look = f.said_trash = 0;
    *original::mold_wob_edge_voice_ready = 1;
}
}

bool MMoldWOB::on(int32_t in, const Notice& n) {
    if (in < 0) {
        if (n.event != Event::Call || !n.name || n.name != "ScriptMessageManager"_id) return false;
        if (n.id() == 0x878d1c8) play("MMoldWOB_MissionComplete"_id); // the name of the message is in no file
        return true;
    }
    if (in == 0) {
        if (n.event != Event::Enter) return false;
        provide({"funcKillWolverine", "funcWolverineIN", "funcWolverineNOTIN", "funcWolverineOUT", "funcWolverineNOTOUT", "funcSabretoothIN", "funcSabretoothNOTIN",
            "funcSabretoothOUT", "funcSabretoothNOTOUT", "funcGetPosition", "funcSetCounter", "funcResetCounter", "funcLowerPlatformReached", "funcTeleportWolverine",
            "funcTeleportWolverineLower", "funcSetEdgeVOTimer", "ScriptMessageManager"});
        go(1);
        return true;
    }
    return in == 1 && fighting(n);
}
bool MMoldWOB::fighting(const Notice& n) {
    auto& f = fight();
    switch (n.event) {
    case Event::Enter:
        listen_to_spawn(kSabretoothSpawn);
        play("Spawn_Sabretooth"_id);
        listen_to_group(kSabretoothGroup);
        play("MMoldWOB_MissionObjective"_id);
        play("VO_Sabretooth_Start"_id);
        play("VO_Wolverine_Start"_id);
        return true;
    case Event::Update:
        if (f.wolverine_out && f.sabretooth_in && *original::mold_wob_edge_voice_ready) {
            f.wolverine_out = f.sabretooth_in = 0;
            play("VO_Sabretooth_Edge"_id);
            *original::mold_wob_edge_voice_ready = 0;
            call_later(kEdgeVoicePause, kEdgeVoice);
        }
        if (f.wolverine_in && f.sabretooth_out) f.wolverine_in = f.sabretooth_out = 0;
        if (f.debris_falls) {
            f.debris_falls = 0;
            play("Activate_FallingDebris"_id);
        }
        return true;
    case Event::Call: return called(n);
    case Event::Reset: {
        if (Group* const g = as<Group>(find_entity(kSabretoothGroup))) g->reset();
        play("Reset_Level"_id);
        clear_fight();
        go(1);
        return true;
    }
    case Event::Leave:
        ignore_damage(f.sabretooth);
        ignore_spawn(kSabretoothSpawn);
        ignore_group(kSabretoothGroup);
        clear_fight();
        return true;
    case Event::Report:
        if (!n.name) return false;
        if (n.name == report::entity_spawned) {
            if (Fighter* const s = as<Fighter>(n.object<Entity>(1))) {
                s->behaviour->allowed |= kFirstBits | kWeakBit;
                s->behaviour->allowed &= ~kWeakBit;
            }
            f.sabretooth = n.object<Entity>(1)->name;
            listen_to_damage(f.sabretooth);
            f.hurt_listened = 1;
            return true;
        }
        if (n.name != report::damage) return false;
        if (Fighter* const s = fighter_with(n.object<Health>(0))) sabretooth_hurt(s);
        return true;
    default: return false;
    }
}
void MMoldWOB::sabretooth_hurt(Fighter* s) {
    static const float kPercent = 0.01f, kThreeQuarters = 0.75f, kHalf = 0.5f, kQuarter = 0.25f, kWall = 0.6f;
    auto& f = fight();
    const float health = float(int32_t(zge::whole_towards_zero(s->health.current())));
    const float full = float(int32_t(zge::whole_towards_zero(s->health.maximum())));
    if (x87(WobTuning::first_fury) * full * kPercent > health && !f.weakened) {
        f.weakened = 1;
        s->behaviour->allowed &= ~kStrongBit;
        s->behaviour->allowed |= kWeakBit;
    }
    if (x87(full) * kThreeQuarters > health && !f.said_jump) {
        play("VO_Wolverine_Jump"_id);
        f.said_jump = 1;
    }
    if (x87(full) * kHalf > health && !f.said_look) {
        play("VO_Wolverine_Look"_id);
        f.said_look = 1;
    }
    if (x87(full) * kQuarter > health && !f.said_trash) {
        play("VO_Wolverine_Trash"_id);
        f.said_trash = 1;
    }
    if (x87(full) * kWall > health && !f.wall_collapsed) {
        if (Fighter* const first = first_of_sabretooths()) camera_leaves(first);
        const uint32_t model = s->model();
        f.wall_collapsed = 1;
        play("Wall_Collapse"_id);
        original::play_director("IGC_Sabretooth_Jump"_id, 1, model);
    }
}
bool MMoldWOB::called(const Notice& n) {
    auto& f = fight();
    const uint32_t name = n.name;
    if (!name) return false;
    if (name == "funcLowerPlatformReached"_id) {
        f.debris_falls = 1;
        play("MMoldWOB_FollowComplete"_id);
        play_later(kDebrisDelay, "MMoldWOB_WatchOutObjective"_id);
        if (Fighter* const first = first_of_sabretooths()) camera_follows(first);
        return true;
    }
    if (name == "funcSetCounter"_id) {
        // A piece of the platform falls that is none of the last six.
        uint32_t (&last)[6] = *original::mold_wob_debris;
        uint32_t piece;
        do piece = next_random() % std::size(kDebris);
        while (std::ranges::find(last, piece) != std::end(last));
        std::shift_left(std::begin(last), std::end(last), 1);
        last[5] = piece;
        play(kDebris[piece]);
        return true;
    }
    if (name == "funcResetCounter"_id) {
        f.debris_falls = 1;
        return true;
    }
    if (name == "funcGetPosition"_id) {
        port::Temporary<Vector> place;
        xmn::effects::read_place_of(as<Trigger>(find_entity("Trigger_Sabretooth"_id)), &*place);
        as<Fighter>(find_entity(f.sabretooth))->teleport(&*place);
        return true;
    }
    if (name == "funcTeleportWolverine"_id) {
        place_wolverine("Trigger_Wolverine"_id, "Trigger_WolverineLook"_id);
        return true;
    }
    if (name == "funcTeleportWolverineLower"_id) {
        place_wolverine("Trigger_WolverineLower"_id, "Trigger_WolverineLookLower"_id);
        return true;
    }
    struct Flag { uint32_t name; uint32_t MMoldWOB::Fight::* field; uint32_t value; };
    static constexpr Flag kFlags[] = {
        {"funcWolverineIN"_id, &Fight::wolverine_in, 1}, {"funcWolverineNOTIN"_id, &Fight::wolverine_in, 0},
        {"funcWolverineOUT"_id, &Fight::wolverine_out, 1}, {"funcWolverineNOTOUT"_id, &Fight::wolverine_out, 0},
        {"funcSabretoothIN"_id, &Fight::sabretooth_in, 1}, {"funcSabretoothNOTIN"_id, &Fight::sabretooth_in, 0},
        {"funcSabretoothOUT"_id, &Fight::sabretooth_out, 1}, {"funcSabretoothNOTOUT"_id, &Fight::sabretooth_out, 0}};
    for (const Flag& flag : kFlags)
        if (name == flag.name) {
            f.*flag.field = flag.value;
            return true;
        }
    if (name == kEdgeVoice) {
        *original::mold_wob_edge_voice_ready = 1;
        return true;
    }
    return name == "funcKillWolverine"_id;
}
} // namespace xmn::heroes
