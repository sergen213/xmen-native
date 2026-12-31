// The levels outside the campaign: the Danger Rooms, Elijah's level and the three fights against waves.
#include "heroes/levels.h"
#include "heroes/original.h"
#include "core/c_library.h"
#include "world/level_things.h"
#include "world/objectives.h"
#include "zge/text_table.h"
#include <algorithm>

namespace xmn::heroes {
namespace {
constexpr uint32_t kFinishSuccess = "LevelFinishedSuccess"_id, kFinishFailure = "LevelFinishedFailure"_id, kReset = "LevelReset"_id;

// The clock that a race shows: it counts up from zero and tells nobody.
uint32_t& race_clock(const original::DangerRoom& room) { return guest::ref<uint32_t>(room.clock); }
void start_race_clock(const original::DangerRoom& room) {
    if (!race_clock(room)) race_clock(room) = world::Clocks::show(world::clocks(), 0.0f, 0, "execute"_id, 0, 1, 1);
}
void stop_race_clock(const original::DangerRoom& room) {
    if (!race_clock(room)) return;
    world::Clocks::stop(world::clocks(), race_clock(room));
    race_clock(room) = 0;
}
void restart_race(const original::DangerRoom& room) {
    play(kReset);
    stop_race_clock(room);
}

uint32_t milliseconds_of(port::addr minutes) {     // the seconds and milliseconds are the next two tuning values
    return (original::tuning_array<uint32_t>(minutes, 0) * 60 + original::tuning_array<uint32_t>(minutes, 1)) * 1000 + original::tuning_array<uint32_t>(minutes, 2);
}
struct Time {                                      // as the texts show it
    uint32_t minutes, seconds, milliseconds;
    explicit Time(uint32_t t) : minutes(t / 60000), seconds(t % 60000 / 1000), milliseconds(t % 1000) {}
};

// The names of the texts of one room, which differ from room to room.
struct RaceTexts {
    uint32_t better_beaten, your_time, better_goal, between, goal, missed; // better_beaten, between, missed: what is said
    uint32_t objective;
    bool a_tie_beats;                              // a time equal to a goal beats it
};

// The race is over: says how good the time was and ends the objective.
void finish_race(const original::DangerRoom& room, const RaceTexts& says) {
    const uint32_t time = uint32_t(world::Clocks::time_of(world::clocks(), race_clock(room)));
    world::Clocks::stop(world::clocks(), race_clock(room)); // its number stays
    const uint32_t better = milliseconds_of(room.better_goal), goal = milliseconds_of(room.goal);
    const auto beats = [&](uint32_t limit) { return says.a_tie_beats ? time <= limit : time < limit; };
    const auto word = [](uint32_t name) { return uint32_t(guest::to_guest(zge::text(name))); };
    struct Message { char text[0x3f4]; };
    const port::Temporary<Message> message;
    const Time t(time), b(better), g(goal);
    uint32_t end_message = "setcomplete"_id, director = kFinishSuccess, kind = 4;
    if (beats(better)) {
        const uint32_t ending = word(says.better_beaten), yours = word(says.your_time), label = word(says.better_goal);
        const uint32_t values[] = {label, b.minutes, b.seconds, b.milliseconds, yours, t.minutes, t.seconds, t.milliseconds, ending};
        c_library::format(message->text, "%s %02u:%02u.%03u\n%s %02u:%02u.%03u\n%s", values);
    } else if (beats(goal)) {
        const uint32_t label = word(says.better_goal), ending = word(says.between), yours = word(says.your_time), first = word(says.goal);
        const uint32_t values[] = {first, g.minutes, g.seconds, g.milliseconds, yours, t.minutes, t.seconds, t.milliseconds, ending, label, b.minutes, b.seconds, b.milliseconds};
        c_library::format(message->text, "%s %02u:%02u.%03u\n%s %02u:%02u.%03u\n%s\n%s %02u:%02u.%03u\n", values);
    } else {
        const uint32_t ending = word(says.missed), yours = word(says.your_time), label = word(says.goal);
        const uint32_t values[] = {label, g.minutes, g.seconds, g.milliseconds, yours, t.minutes, t.seconds, t.milliseconds, ending};
        c_library::format(message->text, "%s %02u:%02u.%03u\n%s %02u:%02u.%03u\n%s", values);
        end_message = "setfailed"_id, director = kFinishFailure, kind = 3;
    }
    auto* const objectives = guest::ref<Ptr<world::ObjectiveManager>>(original::kObjectives).get();
    world::ObjectiveManager::show_text(objectives, message->text, 1, kind);
    port::virtual_call<void>(objectives, 8, end_message, says.objective);
    play(director);
}

// What a script takes off the time, for an argument of SubtractTime.
constexpr struct { uint32_t name; int32_t milliseconds; } kBonuses[] = {{"100Milliseconds"_id, -100}, {"200Milliseconds"_id, -200},
    {"300Milliseconds"_id, -300}, {"400Milliseconds"_id, -400}, {"500Milliseconds"_id, -500}, {"600Milliseconds"_id, -600},
    {"700Milliseconds"_id, -700}, {"800Milliseconds"_id, -800}, {"900Milliseconds"_id, -900}, {"1000Milliseconds"_id, -1000},
    {"2000Milliseconds"_id, -2000}, {"3000Milliseconds"_id, -3000}, {"4000Milliseconds"_id, -4000}, {"5000Milliseconds"_id, -5000}};

// DangerA and DangerC: a race from the start to the finish line. Collected things take time off.
bool race(Mission& m, const original::DangerRoom& room, const RaceTexts& says, int32_t in, const Notice& n) {
    if (in == Mission::kAlways) switch (n.event) {
    case Event::Enter: m.provide({"SubtractTime", "LevelFinish"}); return true;
    case Event::Update: return true;
    case Event::Reset: play(kReset); return true;
    case Event::Leave:
        stop_race_clock(room);
        m.withdraw({"SubtractTime", "LevelFinish"});
        return true;
    default: return false;
    }
    if (in != 0) return false;
    switch (n.event) {
    case Event::Enter: start_race_clock(room); return true;
    case Event::Update: case Event::Leave: return true;
    case Event::Reset:
        stop_race_clock(room);
        m.go(0);
        return true;
    case Event::Call:
        if (n.name == "SubtractTime"_id) {
            const auto* const b = std::ranges::find(kBonuses, uint32_t(n.data), [](const auto& e) { return e.name; });
            if (b != std::end(kBonuses)) world::Clocks::add_time(world::clocks(), b->milliseconds);
            return true;
        }
        if (n.name != "LevelFinish"_id) return false;
        if (race_clock(room)) finish_race(room, says);
        return true;
    default: return false;
    }
}
// The names of the texts of A, C and E differ in one letter or two each; their words are not known.
constexpr RaceTexts kTextsOfA{0x6dc0db2, 0x6825095, 0x6a4b9b5, 0x7d610c3, 0x1844935, 0x7d5f39c, "Race"_id, false};
constexpr RaceTexts kTextsOfC{0xcdc0db2, 0x682f095, 0x644b9b5, 0x7dc10c3, 0x184e935, 0x7dff39c, "Objective_Survive"_id, false};
constexpr RaceTexts kTextsOfE{0x2dc0db2, 0x6821095, 0x6e4b9b5, 0x7d210c3, 0x1840935, 0x7d1f39c, "TimerObjective"_id, true};

// The generators of DangerE: four in the first hall, six in the second, four in the third.
constexpr uint32_t kHalls[] = {4, 6, 4}, kGenerators = 14;
constexpr uint32_t kHallObjectives[] = {"DestroyGeneratorsA"_id, "DestroyGeneratorsB"_id, "DestroyGeneratorsC"_id};
uint32_t generator(uint32_t i) { return guest::ref<uint32_t>(original::kDangerGenerators + i * 4); }
Ptr<Marker>& generator_mark(uint32_t i) { return guest::ref<Ptr<Marker>>(original::kDangerGeneratorMarks + i * 4); }
void mark_generators() {
    for (uint32_t hall = 0, i = 0; hall < 3; ++hall) for (uint32_t k = 0; k < kHalls[hall]; ++k, ++i) {
        generator_mark(i) = keep(new_marker(generator(i), kHallObjectives[hall]));
        generator_mark(i)->visible = 1;
    }
}

// The fights against waves: `beaten[i]` is played when the group `waves[i]` is gone.
bool melee(Mission& m, std::span<const uint32_t> waves, int32_t in, const Notice& n) {
    static constexpr uint32_t beaten[] = {"Killed_WaveA"_id, "Killed_WaveB"_id, "Killed_WaveC"_id, "Killed_WaveD"_id, "Killed_WaveE"_id};
    if (in == Mission::kAlways) return n.event == Event::Enter || n.event == Event::Update || n.event == Event::Reset || n.event == Event::Leave;
    if (in == 0) switch (n.event) {
    case Event::Enter: m.listen_to_groups(waves); return true;
    case Event::Update: m.go(1); return true;
    case Event::Reset: case Event::Leave: return true;
    default: return false;
    }
    if (in != 1) return false;
    switch (n.event) {
    case Event::Enter: case Event::Update: case Event::Reset: return true;
    case Event::Leave: m.ignore_groups(waves); return true;
    case Event::Report:
        if (n.name != report::group_all_dead) return false;
        if (const auto w = std::ranges::find(waves, n.id()); w != waves.end()) play(beaten[w - waves.begin()]);
        return true;
    default: return false;
    }
}
} // namespace

bool DangerA::on(int32_t in, const Notice& n) { return race(*this, original::kDangerA, kTextsOfA, in, n); }
bool DangerC::on(int32_t in, const Notice& n) { return race(*this, original::kDangerC, kTextsOfC, in, n); }

bool DangerE::always(const Notice& n) {
    static constexpr auto kFunctions = {"DangerE_GoToState02", "DangerE_GoToState03", "DangerE_GoToState04", "DangerE_DisableBlip", "SubtractTime", "LevelFinish"};
    switch (n.event) {
    case Event::Enter:
        provide(kFunctions);
        mark_generators();
        return true;
    case Event::Update: return true;
    case Event::Reset:
        for (uint32_t i = 0; i < kGenerators; ++i) generator_mark(i)->visible = 1;
        restart_race(original::kDangerE);
        go(0);
        return true;
    case Event::Leave:
        stop_race_clock(original::kDangerE);
        withdraw(kFunctions);
        return true;
    case Event::Call: return called(n);
    default: return false;
    }
}
bool DangerE::called(const Notice& n) {
    switch (n.name) {
    case "DangerE_GoToState02"_id: go(SecondHall); return true;
    case "DangerE_GoToState03"_id: go(ThirdHall); return true;
    case "DangerE_GoToState04"_id: go(LastWave); return true;
    case "DangerE_DisableBlip"_id:
        for (uint32_t i = 0; i < kGenerators; ++i) if (uint32_t(n.data) == generator(i)) generator_mark(i)->visible = 0;
        return true;
    case "LevelFinish"_id:
        if (race_clock(original::kDangerE)) finish_race(original::kDangerE, kTextsOfE);
        return true;
    default: return false;
    }
}
bool DangerE::on(int32_t in, const Notice& n) {
    static constexpr uint32_t kHallDone[] = {0xa43b0e1, 0xa43b0e2, 0xa43b0e3, 0xa43b0e4}; // directors, named by number only
    static constexpr uint32_t kLastWave = "AIGroup_Wave22"_id;
    if (in == kAlways) return always(n);
    if (in < Racing || in > LastWave) return false;
    switch (n.event) {
    case Event::Enter:
        if (in == Racing) start_race_clock(original::kDangerE);
        else if (in == LastWave) listen_to_group(kLastWave);
        return true;
    case Event::Update: case Event::Reset: return true;
    case Event::Leave:
        if (in == LastWave) ignore_group(kLastWave);
        play(kHallDone[in]);
        return true;
    case Event::Report:
        if (in != LastWave || n.name != report::group_all_dead) return false;
        play(0x865ac95);                           // the last wave is beaten
        return true;
    default: return false;
    }
}

bool Elijah::on(int32_t in, const Notice& n) {
    if (in == kAlways) switch (n.event) {
    case Event::Enter: provide({"IncrementCount"}); return true;
    case Event::Leave: withdraw({"IncrementCount"}); return true;
    case Event::Update: return true;
    default: return false;
    }
    if (in < Start || in > End) return false;
    switch (n.event) {
    case Event::Enter:
        if (in == Counting) counted = 0;
        else if (in == Waiting) provide({"GoToStateThree"});
        return true;
    case Event::Update:
        if (in == Start) go(Counting);
        return true;
    case Event::Reset:
        if (in != Start) play(kReset);
        return true;
    case Event::Leave:
        if (in == Waiting) withdraw({"GoToStateThree"});
        return true;
    case Event::Call:
        if (in == Counting && n.name == "IncrementCount"_id) {
            if (++counted == 3) go(Waiting);
            return true;
        }
        if (in == Waiting && n.name == "GoToStateThree"_id) {
            go(End);
            return true;
        }
        return false;
    default: return false;
    }
}

bool Melee1::on(int32_t in, const Notice& n) {
    static constexpr uint32_t waves[] = {"AIGroup_Wave1L3S2B"_id, "AIGroup_Wave2L2S2B"_id, "AIGroup_Wave4S2B"_id, "AIGroup_Wave3S3L"_id};
    return melee(*this, waves, in, n);
}
bool Melee2::on(int32_t in, const Notice& n) {
    static constexpr uint32_t waves[] = {"AIGroup_Wave3S2B1L"_id, "AIGroup_Wave5S1L"_id, "AIGroup_Wave5B1L"_id, "AIGroup_Wave4S2L"_id, "AIGroup_Wave4B2L"_id};
    return melee(*this, waves, in, n);
}
bool Melee3::on(int32_t in, const Notice& n) {
    static constexpr uint32_t waves[] = {"AIGroup_Wave2S"_id, "AIGroup_Wave2B"_id, "AIGroup_Wave1S1B1L"_id, "AIGroup_Wave2L"_id, "AIGroup_Wave6WOD"_id};
    return melee(*this, waves, in, n);
}
} // namespace xmn::heroes
