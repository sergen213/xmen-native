// Iceman after the Sentinels: finding their base (A), against the clock (AB), against the giant ones (BB). MMoldWOA: Wolverine in the
// Master Mould.
#include "world/level_things.h"
#include "heroes/levels.h"
#include "heroes/original.h"

namespace xmn::heroes {
using zge::x87;
namespace {
constexpr uint32_t kCalmMusic = "AlkWOC_Amb02Music"_id, kCombatMusic = "AlkWOC_InitialCombatMusic"_id; // from the levels under the lake
struct ChaseTuning {
    static constexpr original::Tuning<float> farthest{0x8c4e58}, to_kill{0x8c4e70}; // farthest: distance to the last Sentinel
    static constexpr original::Tuning<float> easy{0x8c4e88}, normal{0x8c4ea0}, hard{0x8c4eb8}; // time limits of ChaseAB
};
}

// ==== ChaseA =================================================================================================
// First the base has to be found in time, then the last Sentinel leads the way; the hero must not lose it.
void ChaseA::start_countdown() {
    static constexpr float kSeconds[] = {180, 150, 120};
    timer = count_down(kSeconds[int32_t(difficulty())], "ChaseA_TimerExpired"_id);
}
void ChaseA::measure_distance() {
    if (!rabbit || !hero) return;
    port::Temporary<Vector> to, from;
    read_position(rabbit.get(), &*to);
    read_position(hero.get(), &*from);
    const x87 x = x87(to->x) - from->x, y = x87(to->y) - from->y, z = x87(to->z) - from->z;
    const x87 squared = x * x + y * y + z * z, farthest = x87(float(ChaseTuning::farthest));
    uint32_t& near = *original::chase_a_near;
    if (near && farthest * farthest < squared) {
        play("ExceededMaxDistance"_id);
        near = 0;
    } else if (!near && squared < farthest * farthest) {
        play("CaughtUp"_id);
        near = 1;
    }
    timer = call_later(2, "ChaseA_TimerExpired"_id);
}
bool ChaseA::searching(const Notice& n) {
    uint32_t& sentinels = *original::chase_a_sentinels;
    switch (n.event) {
    case Event::Enter:
        start_countdown();
        provide({"ChaseA_AdvanceState"});
        sentinels = 0;
        listen_to_group("AIGroup_FlyingSentX"_id);
        play(kCalmMusic);
        return true;
    case Event::Update: return true;
    case Event::Reset:
        if (timer) cancel(timer);
        start_countdown();
        return true;
    case Event::Leave:
        cancel_if_set(timer);
        withdraw({"ChaseA_AdvanceState"});
        ignore_group("AIGroup_FlyingSentX"_id);
        return true;
    case Event::Report:
        if (n.name == report::member_added) {
            if (sentinels == 0) play(kCombatMusic);
            ++sentinels;
            return true;
        }
        if (n.name != report::member_removed) return false;
        if (--sentinels == 0) play(kCalmMusic);
        return true;
    case Event::Call:
        if (n.name == "ChaseA_TimerExpired"_id) {
            play("Mission_FindHQ_Fail"_id);
            timer = 0;
            return true;
        }
        if (n.name != "ChaseA_AdvanceState"_id) return false;
        go(1);
        return true;
    }
    return false;
}
bool ChaseA::following(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        listen_to_group("AIGroup_FlySentRabbit"_id);
        hero = keep(the_hero());
        play(kCombatMusic);
        return true;
    case Event::Update: return true;
    case Event::Reset: go(0); return true;
    case Event::Leave:
        ignore_group("AIGroup_FlySentRabbit"_id);
        cancel_if_set(timer);
        hero = {};
        rabbit = {};
        return true;
    case Event::Report:
        if (n.name == report::member_added) {
            rabbit = keep(n.object<Entity>(1));
            timer = call_later(2, "ChaseA_TimerExpired"_id);
            return true;
        }
        if (n.name != report::group_all_dead) return false;
        play("Mission_ChaseRabbit_Complete"_id);
        rabbit = {};
        cancel_if_set(timer);
        return true;
    case Event::Call:
        if (n.name != "ChaseA_TimerExpired"_id) return false;
        measure_distance();
        return true;
    }
    return false;
}
bool ChaseA::on(int32_t in, const Notice& n) {
    if (in == 0) return searching(n);
    if (in == 1) return following(n);
    if (in > 1) return false;
    switch (n.event) {
    case Event::Enter:
        provide({"ChaseA_TimerExpired"});
        hero = {};
        rabbit = {};
        return true;
    case Event::Leave: withdraw({"ChaseA_TimerExpired"}); return true;
    default: return n.event == Event::Update || n.event == Event::Reset;
    }
}

// ==== ChaseAB ================================================================================================
// Shoot down enough Sentinels before the time is over. The bar of the boss shows how many are left.
namespace {
constexpr uint32_t kHunters = "AIGroup_FlySent01"_id, kHunterSpawn = "AISpawn_FSent01"_id;
constexpr uint32_t kComments[] = {0xb545ee5, 0xb545ef0, 0xb545ef5, 0xb545ec0, 0xb545ed6, 0xb545ed7, 0xb545ed8}, kKillComments[] = {0xb545ed0, 0xb545ec5};
template <size_t N> void comment(Voice& voice, const uint32_t (&lines)[N]) {
    static const float kCount = float(N);
    voice.load(lines[int32_t(float(x87(zge::random_part()) * kCount))]);
    voice.play();
}
}
void ChaseAB::update(float seconds) {
    static const float kHundred = 100, kQuarter = 0.25f;
    float left = float((x87(float(ChaseTuning::to_kill)) - killed) / float(ChaseTuning::to_kill) * kHundred);
    if (left >= kHundred) left = kHundred;
    else if (!(left > 0)) left = 0;
    hud::boss_health(left, 0);
    if (float(ChaseTuning::to_kill) == x87(killed) && !won) {
        won = 1;
        over = 1;
        play("MissionSuccess"_id);
    }
    if (over) return;
    if (x87(time_limit) * kQuarter <= quiet) {     // too long since the last one
        play("MutantCapturedVO"_id);
        quiet = 0;
    } else quiet = float(x87(quiet) + seconds);
    if (!just_killed) return;
    play("SentinelKilled"_id);
    ++killed;
    just_killed = 0;
    quiet = 0;
    xmn::world::Clocks::restart(reinterpret_cast<world::Clocks*>(the_clock()));
}
bool ChaseAB::always(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        provide({"ChaseAB_PlayRandomVO", "ScriptMessageManager", "TimerUp"});
        listen_to_group(kHunters);
        listen_to_spawn(kHunterSpawn);
        original::chase_ab_voices->comment.load(0x620cf24);
        original::chase_ab_voices->kill.load(0x6228278);
        time_limit = difficulty() == Difficulty::Easy ? float(ChaseTuning::easy) : difficulty() == Difficulty::Normal ? float(ChaseTuning::normal) : float(ChaseTuning::hard);
        return true;
    case Event::Leave:
        withdraw({"ChaseAB_PlayRandomVO", "ScriptMessageManager", "TimerUp"});
        hud::show_boss(false);
        ignore_group(kHunters);
        ignore_spawn(kHunterSpawn);
        return true;
    case Event::Update: update(n.seconds()); return true;
    case Event::Reset:
        cancel(*original::chase_ab_timer);
        *original::chase_ab_timer = 0;
        go(0);
        return true;
    case Event::Call:
        if (n.name != "TimerUp"_id) return false;
        over = 1;
        *original::chase_ab_timer = 0;
        play("MissionFail"_id);
        return true;
    default: return false;
    }
}
bool ChaseAB::on(int32_t in, const Notice& n) {
    if (in < 0) return always(n);
    if (in > 0) return false;
    switch (n.event) {
    case Event::Enter:
        killed = 0;
        quiet = 0;
        just_killed = 0;
        over = 0;
        won = 0;
        hud::show_boss(true);
        hud::boss_picture("INGAME.HUD_BossImg_Harvest");
        *original::chase_ab_timer = xmn::world::Clocks::show(reinterpret_cast<world::Clocks*>(the_clock()), time_limit, "TimerUp"_id, "execute"_id, 0, 0, 0);
        play("LevelStart"_id);
        return true;
    case Event::Report:
        if (n.name == report::entity_spawned) {
            static const float kSometimes = 0.07f, kLatest = 150;
            if (Entity* const hunter = n.object<Entity>(1)) listen_to_damage(hunter->name);
            const x87 chance = zge::random_part();
            if (chance < kSometimes) call_later(float(chance * kLatest), "ChaseAB_PlayRandomVO"_id, n.data);
            return true;
        }
        if (n.name == report::member_removed) {
            if (Entity* const hunter = n.object<Entity>(1)) ignore_damage(hunter->name);
            return true;
        }
        if (n.name != report::damage) return false;
        if (Health* const hurt = n.object<Health>(0); hurt && hurt->dead()) {
            if (zge::random_part() < 0.5f) comment(original::chase_ab_voices->kill, kKillComments);
            just_killed = 1;
        }
        return true;
    case Event::Call:
        if (n.name != "ChaseAB_PlayRandomVO"_id) return false;
        comment(original::chase_ab_voices->comment, kComments);
        return true;
    default: return false;
    }
}

// ==== ChaseBB ================================================================================================
namespace {
constexpr uint32_t kGiant = "AIGroup_GiantSent"_id;
auto& voices() { return *original::chase_bb_voices; }
template <size_t N> uint32_t random_text(const uint32_t (&texts)[N]) { return texts[uint32_t(zge::random_part() * float(N))]; }
}
bool ChaseBB::on(int32_t in, const Notice& n) {
    if (in == kAlways) return always(n);
    if (in != 0) return false;
    if (n.event == Event::Enter) {
        play("InitializeLevel"_id);
        return true;
    }
    if (n.event != Event::Call) return false;
    if (n.name == "ChaseBB_MusicChange"_id) { ++giants; return true; }
    if (n.name != "ChaseBB_AboutToLose"_id) return false;
    static constexpr uint32_t kTexts[] = {"KSTR_CHASEBB_PROGRESSION1"_id, 0xf0b1512, 0xf0b1513};
    show_hint(random_text(kTexts));
    return true;
}
bool ChaseBB::always(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        provide({"ChaseBB_MusicChange", "ChaseBB_AboutToLose"});
        listen_to_group(kGiant);
        voices().giant_down.load(0x7228278);
        voices().giant_seen.load(0xcd1ac3c);
        return true;
    case Event::Leave:
        withdraw({"ChaseBB_MusicChange", "ChaseBB_AboutToLose"});
        ignore_group(kGiant);
        return true;
    case Event::Reset:
        play("LevelReset"_id);
        go(0);
        return true;
    case Event::Report:
        if (n.name == report::member_added) {
            static constexpr uint32_t kTexts[] = {0x23f0b12, 0xf0b1612, 0xf0b1613};
            listen_to_damage_of(guest::to_guest(n.object<Entity>(1)));
            voices().giant_seen.play();
            show_hint(random_text(kTexts));
            return true;
        }
        if (n.name != report::damage) return false;
        {
            Fighter* const f = fighter_with(n.object<Health>(0));
            if (!f->health.dead()) return true;
            ignore_damage(f->name);
            voices().giant_down.play();
            if (giants && --giants == 0) play("DefaultMusic"_id);
        }
        return true;
    default: return false;
    }
}

// ==== MMoldWOA: six waves of Jason's demons ==================================================================
namespace {
constexpr uint32_t kDemonWaves[] = {"AIGroup_Wave01"_id, "AIGroup_Wave02"_id, "AIGroup_Wave03"_id, "AIGroup_Wave04"_id, "AIGroup_Wave05"_id, "AIGroup_Wave06"_id};
auto& demons() { return *original::mold_woa; }
auto& demon_settings() { return *original::mold_woa_settings; }
}
void MMoldWOA::forget_progress() {
    demons() = {};
    demon_settings() = {1, 1, 30};
}
bool MMoldWOA::on(int32_t in, const Notice& n) {
    if (in == 0) {
        if (n.event == Event::Enter) { provide({"funcJasonTaunt"}); return true; }
        if (n.event != Event::Update) return false;
        go(1);
        return true;
    }
    if (in != 1) return false;
    auto& stage = demon_settings().stage;
    switch (n.event) {
    case Event::Enter:
        listen_to_groups(kDemonWaves);
        play("MMoldWOA_MissionObjective"_id);
        play("MMoldWOA_OvercomeObjective"_id);
        play("MMoldWOA_DemonsObjective"_id);
        play_later(2, "Spawn_Wave01"_id);
        play("VO_Jason_Start"_id);
        return true;
    case Event::Update: return true;
    case Event::Call:
        if (n.name != "funcJasonTaunt"_id) return false;
        demon_settings().cleared_04 = 0;
        return true;
    case Event::Reset:
        play("Reset_Level"_id);
        forget_progress();
        go(1);
        return true;
    case Event::Leave:
        ignore_groups(kDemonWaves);
        forget_progress();
        return true;
    case Event::Report:
        switch (n.name) {
        case report::member_added:                 // the first ones can do less
            if (stage == 1) n.object<Fighter>(1)->behaviour->allowed |= 0x300;
            else if (stage == 2) n.object<Fighter>(1)->behaviour->allowed |= 0x200;
            return true;
        case report::group_all_dead: {
            const uint32_t dead = ++demons().dead_waves;
            if (dead == 2) stage = 2;
            if (dead == 4) stage = 3;
            if (dead >= 1 && dead <= 4) play("VO_Jason_Taunt"_id);
            if (dead == 6) play("MMoldWOA_MissionComplete"_id);
            return true;
        }
        case report::member_removed: play("MMoldWOA_IncrementObjective"_id); return true;
        }
        return false;
    }
    return false;
}
} // namespace xmn::heroes
