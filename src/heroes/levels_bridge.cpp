// Nightcrawler on the bridge. A: he makes the bombs of the Multiple Man harmless while Storm holds the bridge. B: the fight against him.
#include "world/behavior_tree.h"
#include "world/aiming.h"
#include "world/mission.h"
#include "world/level_things.h"
#include "zge/director.h"
#include "heroes/levels.h"
#include "heroes/original.h"
#include <span>

namespace xmn::heroes {
using zge::x87;

// ==== BridgeA ================================================================================================
// After a first fight, waves of bombs become active: 2, 2, 2, 1 and 3 of them. A bomb is active, then nearly explodes, then explodes,
// unless Nightcrawler reaches its button. Too many explosions lose the level.
namespace {
constexpr uint32_t kFirstGroup = "AIGroup_A"_id, kTimeUp = "BridgeADLL_TimeUp"_id;
struct BombPlace { uint32_t button, trigger, near_trigger, group, group_2, spawn, gun_spawn, more, more_guns, object; };
constexpr BombPlace kBombPlaces[] = {
    {"Button_BombBOne"_id, "Trigger_BOne"_id, "Trigger_BombBOne"_id, 0, 0, "AISpawn_BOne"_id, "AISpawn_GunBOne"_id, 0, 0, "AnimobjProp_BombB01"_id},
    {"Button_BombBTwo"_id, "Trigger_BTwo"_id, "Trigger_BombBTwo"_id, 0, 0, "AISpawn_BTwo"_id, "AISpawn_GunBTwo"_id, 0, 0, "AnimobjProp_BombB02"_id},
    {"Button_BombCOne"_id, "Trigger_COne"_id, "Trigger_BombCOne"_id, "AIGroup_C"_id, "AIGroup_CC"_id, "AISpawn_COne"_id, "AISpawn_GunCOne"_id, "AISpawn_COneA"_id, 0,
        "AnimobjProp_BombC01"_id},
    {"Button_BombCFive"_id, "Trigger_CFive"_id, "Trigger_BombCFive"_id, "AIGroup_CTwo"_id, "AIGroup_CCTwo"_id, "AISpawn_CFive"_id, "AISpawn_GunCFive"_id,
        "AISpawn_CFiveA"_id, 0, "AnimobjProp_BombC05"_id},
    {"Button_BombBThree"_id, "Trigger_BThree"_id, "Trigger_BombBThree"_id, "AIGroup_D"_id, "AIGroup_DD"_id, "AISpawn_BThree"_id, "AISpawn_GunBThree"_id,
        "AISpawn_BThreeA"_id, "AISpawn_GunBThreeA"_id, "AnimobjProp_BombB03"_id},
    {"Button_BombBFour"_id, "Trigger_BFour"_id, "Trigger_BombBFour"_id, "AIGroup_DTwo"_id, "AIGroup_DDTwo"_id, "AISpawn_BFour"_id, "AISpawn_GunBFour"_id,
        "AISpawn_BFourA"_id, "AISpawn_GunBFourA"_id, "AnimobjProp_BombB04"_id},
    {"Button_BombCThree"_id, "trigger_CThree"_id, "Trigger_BombCThree"_id, "AIGroup_E"_id, "AIGroup_EE"_id, "AISpawn_CThree"_id, "AISpawn_GunCThree"_id,
        "AISpawn_CThreeA"_id, "AISpawn_GunCThreeA"_id, "AnimobjProp_BombC03"_id},
    {"Button_BombCFour"_id, "Trigger_CFour"_id, "Trigger_BombCFour"_id, "AIGroup_FTwo"_id, "AIGroup_FFTwo"_id, "AISpawn_CFour"_id, "AISpawn_GunCFour"_id,
        "AISpawn_CFourA"_id, "AISpawn_GunCFourA"_id, "AnimobjProp_BombC04"_id},
    {"Button_BombCTwo"_id, "Trigger_CTwo"_id, "Trigger_BombCTwo"_id, "AIGroup_F"_id, "AIGroup_FF"_id, "AISpawn_CTwo"_id, "AISpawn_GunCTwo"_id, "AISpawn_CTwoA"_id,
        "AISpawn_GunCTwoA"_id, "AnimobjProp_BombC02"_id},
    {"Button_BombCSix"_id, "Trigger_CSix"_id, "Trigger_BombCSix"_id, "AIGroup_FThree"_id, "AIGroup_FFThree"_id, "AISpawn_CSix"_id, "AISpawn_GunCSix"_id,
        "AISpawn_CSixA"_id, "AISpawn_GunCSixA"_id, "AnimobjProp_BombC06"_id}};
static_assert(std::size(kBombPlaces) == BridgeA::kBombs);

struct Wave { uint32_t first_bomb, bombs, activated, almost, exploded, success; };
constexpr Wave kWaves[] = {{}, // state 0 is the fight before
    {0, 2, "FirstWaveActivated"_id, "FirstWaveAlmostVO"_id, 0, "WaveTwoSuccess"_id},
    {2, 2, "SecondWaveActivated"_id, "SecondWaveAlmostVO"_id, "WaveTwoFailure"_id, "WaveThreeSuccess"_id},
    {4, 2, "ThirdWaveActivated"_id, "ThirdWaveAlmostVO"_id, "WaveThreeFailure"_id, "WaveFourSuccess"_id},
    {6, 1, "FourthWaveActivated"_id, "FourthWaveAlmostVO"_id, "WaveFourFailure"_id, "WaveFiveSuccess"_id},
    {7, 3, "FifthWaveActivated"_id, "FifthWaveAlmostVO"_id, "WaveFiveFailure"_id, "WaveSixSuccess"_id}};
struct BridgeTuning {
    static constexpr original::Tuning<uint32_t> most_explosions{0x8c4798};
    static constexpr original::Tuning<float> impulse{0x8c47b0}, radius{0x8c47c8}, damage{0x8c47e0}, wave_delay{0x8c47f8}, first_wave{0x8c4810};
    static constexpr original::Tuning<float> taunt_min{0x8c4828}, taunt_max{0x8c4840};
};
BridgeA::Progress& progress() { return *original::bridge_a; }
void enable(Ptr<Group> group, bool on) {
    if (group) group->receive(on ? "GroupEnable"_id : "GroupDisable"_id);
}
void stop(uint32_t& timer) {
    if (!timer) return;
    cancel(timer);
    timer = 0;
}
}

// ---- a bomb ---------------------------------------------------------------------------------------------------
Bomb* Bomb::construct(uint32_t button_name, uint32_t trigger_name, uint32_t near_name, uint32_t group_name, uint32_t group_2_name, uint32_t spawn_name, uint32_t gun_name,
    uint32_t more_name, uint32_t more_guns_name, uint32_t object_name) {
    table = original::kBombTable;
    button = keep(static_cast<Button*>(require_entity(button_name, Kind::Button)));
    trigger = keep(static_cast<Trigger*>(require_entity(trigger_name, Kind::Trigger)));
    near_trigger = keep(static_cast<Trigger*>(require_entity(near_name, Kind::Trigger)));
    groups[0] = keep(group_name ? require_group(group_name) : nullptr);
    groups[1] = keep(group_2_name ? require_group(group_2_name) : nullptr);
    const auto spawn = [](uint32_t name) { return keep(static_cast<SpawnManager*>(require_entity(name, Kind::SpawnManager))); };
    spawns[0] = spawn(spawn_name);
    spawns[0] = spawn(spawn_name);
    spawns[1] = spawn(gun_name);
    // Of the additional spawns only the presence counts: the original looks up the first two again.
    spawns[2] = more_name ? spawn(spawn_name) : Ptr<SpawnManager>{};
    spawns[3] = more_guns_name ? spawn(gun_name) : Ptr<SpawnManager>{};
    object = keep(find_entity(object_name));
    timer = 0;                                     // half_timer keeps what was in the memory
    main_scene = keep(original::play_director("BombInitialize"_id, 0, object->model()));
    state = None;
    constexpr uint32_t kScenes[] = {"BombOff"_id, "BombActivate"_id, "BombAlmost"_id, "BombExplode"_id, "BombDeactivate"_id};
    for (uint32_t i = 0; i < std::size(scenes); ++i) {
        Scene& s = scenes[i];
        s = {};
        const void* const definition = original::find_director(kScenes[i]);
        if (!definition) continue;
        s.scene = keep(new_director(definition));
        s.scene->is_kept = 1;
        s.scene->model = object->model();
        s.scene->attach(guest::to_guest(main_scene.get()));
    }
    become(Off, false);
    return this;
}
void Bomb::destroy() {
    table = original::kBombTable;
    button = {};
    trigger = near_trigger = {};
    groups[0] = groups[1] = {};
    for (auto& s : spawns) s = {};
    object = {};
    stop(timer);
    stop(half_timer);
    for (Scene& s : scenes) {
        xmn::zge::delete_director(reinterpret_cast<zge::Director*>(s.scene.get()));
        s.scene = {};
    }
    xmn::zge::delete_director(reinterpret_cast<zge::Director*>(main_scene.get()));
    main_scene = {};
    table = original::kButtonListenerTable;
}
Bomb* Bomb::destructor(uint32_t flags) {
    destroy();
    if (flags & 1) zge::operator_delete(this);
    return this;
}
void Bomb::explode() {
    port::Temporary<BlastDamage> damage;
    damage->amount = BridgeTuning::damage;
    damage->kind = 7;
    const Vector* const at = button->position();
    const StackVector place(at ? Vector{at->x, at->y, at->z, 0} : Vector{});
    port::garbage(&place.get()->w, 4);
    xmn::world::explode(reinterpret_cast<const world::Vec*>(place.get()), BridgeTuning::radius, reinterpret_cast<world::Damage*>(&*damage), BridgeTuning::impulse, 1, 1, 1);
}
void Bomb::become(uint32_t next, bool spoken) {
    if (state == next) return;
    if (Scene& s = scenes[next]; s.scene) {
        if (s.started) s.scene->restart();
        s.scene->start();
        s.started = 1;
    }
    if (next == Exploded) explode();
    if (next != Almost) {
        const bool active = next == Active;
        enable(groups[0], active);
        enable(groups[1], active);
        button->usable = active;
        trigger->switch_to(active);
        near_trigger->switch_to(active);
        if (!active) {
            for (const auto& s : spawns)
                if (s) s->running = 0;
            stop(timer);
            stop(half_timer);
            if (spoken) play("DeactivateBombVO"_id);
        }
    }
    state = next;
}

// ---- the mission ------------------------------------------------------------------------------------------------
namespace {
Bomb* bomb_with_button(uint32_t name, const Ptr<Bomb>* first, uint32_t count) {
    for (uint32_t i = 0; i < count; ++i)
        if (first[i]->button->name == name) return first[i].get();
    return nullptr;
}
}
void BridgeA::start_wave(const Ptr<Bomb>* first, uint32_t count, uint32_t) {
    disarmed = 0;
    stop(progress().shown_timer);
    progress().timer_shown = 0;
    for (uint32_t i = 0; i < count; ++i) {
        Bomb* const b = first[i].get();
        xmn::world::Mission::listen_to_button(reinterpret_cast<world::Mission*>(this), b->button->name);
        stop(b->timer);
        b->timer = xmn::world::Clocks::add(reinterpret_cast<world::Clocks*>(the_clock()), BridgeTuning::wave_delay, kTimeUp, "execute"_id, guest::to_guest(b));
    }
    if (progress().activated[state]) return;
    progress().activated[state] = 1;
    if (state > 0 && state < int32_t(std::size(kWaves))) play(kWaves[state].activated);
}
// The next step of a bomb that nobody has made harmless.
void BridgeA::time_up(Bomb* bomb, const Ptr<Bomb>*, uint32_t, uint32_t wave) {
    struct Times { float all; uint8_t unknown_04[0x14]; float almost; uint8_t unknown_1c[0x14]; }; // values of two registrations
    const int32_t level = int32_t(difficulty());
    const bool known = level >= 0 && level < 3 && state >= 1 && state <= 5;
    const Times* const times = known ? guest::ptr<Times>(original::kBombTimes) + level * 5 + state - 1 : nullptr;
    const float all = times ? times->all : 0, almost = times ? times->almost : 0;
    static const float kHalf = 0.5f;
    bomb->timer = 0;
    switch (bomb->state) {
    case Bomb::Off:
        bomb->become(Bomb::Active, false);
        if (!progress().timer_shown) {
            progress().shown_timer = count_down(all, "BridgeADLL_HUDTimeUp"_id);
            progress().timer_shown = 1;
        }
        bomb->timer = call_later(float(x87(all) - almost), kTimeUp, guest::to_guest(bomb));
        bomb->half_timer = call_later(float(x87(all) * kHalf), "BridgeADLL_HalfTime"_id, wave);
        break;
    case Bomb::Active:
        bomb->become(Bomb::Almost, false);
        bomb->timer = call_later(almost, kTimeUp, guest::to_guest(bomb));
        if (progress().almost_said[wave]) break;
        if (wave >= 1 && wave < std::size(kWaves)) play(kWaves[wave].almost);
        progress().almost_said[wave] = 1;
        break;
    case Bomb::Almost:
        bomb->become(Bomb::Exploded, false);
        ++disarmed;
        ++exploded;
        play(kWaves[wave].exploded);
        break;
    }
}
void BridgeA::disarm(const uint32_t* button_name, const Ptr<Bomb>* first, uint32_t count) {
    Bomb* const b = bomb_with_button(*button_name, first, count);
    ++disarmed;
    b->become(Bomb::Disarmed, !(state == 5 && disarmed == 3)); // nothing is said about the very last one
}
void BridgeA::begin_disarming(const uint32_t* button_name, const Ptr<Bomb>* first, uint32_t count) {
    original::play_director("BombStartDeactivate"_id, 1, bomb_with_button(*button_name, first, count)->object->model());
}
void BridgeA::cancel_disarming(const uint32_t* button_name, const Ptr<Bomb>* first, uint32_t count) {
    original::play_director("BombCancelDeactivate"_id, 1, bomb_with_button(*button_name, first, count)->object->model());
}
void BridgeA::reset_level() {
    hud::show_ally(true);
    hud::ally_picture("INGAME.HUD_AllyImg_Storm");
    static_cast<Group*>(require_entity(kFirstGroup, Kind::Group))->reset();
    play("ResetLevel"_id);
    for (const auto& b : bombs) {
        if (b->object) as<AnimatedObject>(b->object.get())->own_sound = 0;
        for (const auto& s : b->spawns)
            if (s) s->receive("Reset"_id);
        b->become(Bomb::Off, false);
    }
    auto& p = progress();
    for (uint32_t w = 0; w < 6; ++w) p.almost_said[w] = p.cleared_00[w] = p.activated[w] = p.times_up[w] = 0;
    p.hero_dead = p.cleared_64 = p.wave_two_said = 0;
    exploded = disarmed = cleared_50 = 0;
    if (p.explosions_scene) end(p.explosions_scene);
    go(0);
}
void BridgeA::taunt_later() {
    const x87 range = x87(float(BridgeTuning::taunt_max)) - float(BridgeTuning::taunt_min);
    progress().taunt_timer = call_later(float(x87(zge::random_part()) * range + float(BridgeTuning::taunt_min)), "TauntVO"_id);
}
void BridgeA::update() {
    static const float kWhole = 1, kHundred = 100, kNothing = 1e-5f;
    auto& p = progress();
    const float bridge = float((kWhole - x87(exploded) / uint32_t(BridgeTuning::most_explosions)) * kHundred);
    float& last = *original::bridge_a_health;
    if (zge::absolute(float(x87(last) - bridge)) >= kNothing) {
        last = bridge;
        if (exploded > 0 && exploded <= 10) p.explosions_scene = play_and_keep("ThreeBombsExploded"_id);
    }
    if (p.hero_dead || zge::absolute(float(p.hero->health.current())) >= kNothing) return;
    p.hero_dead = 1;
    play("NightcrawlerDead"_id);
}
bool BridgeA::always(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        hud::show_ally(true);
        hud::ally_picture("INGAME.HUD_AllyImg_Storm");
        hud::ally_bars(false, true);
        for (uint32_t i = 0; i < kBombs; ++i) {
            const BombPlace& p = kBombPlaces[i];
            auto* const b = static_cast<Bomb*>(zge::operator_new(sizeof(Bomb)));
            bombs[i] = keep(b ? b->construct(p.button, p.trigger, p.near_trigger, p.group, p.group_2, p.spawn, p.gun_spawn, p.more, p.more_guns, p.object) : nullptr);
        }
        exploded = 0;
        disarmed = 0;
        progress().wave_two_said = 0;
        provide({"BridgeADLL_TimeUp", "BridgeADLL_HalfTime", "SpawnFirstWave", "TauntVO", "DoneWithCutscene", "BridgeADLL_HUDTimeUp", "BridgeADLL_SetLastActiveSpawn",
            "CallFirstIGCFunc", "CallSecondIGCFunc", "ConditionallyEnable"});
        progress().hero = keep(the_hero());
        return true;
    case Event::Leave:
        hud::show_ally(false);
        for (auto& b : bombs)
            if (b) {
                port::virtual_call<void>(b.get(), 0, 1u);
                b = {};
            }
        if (progress().taunt_timer) cancel(progress().taunt_timer);
        withdraw({"BridgeADLL_TimeUp", "BridgeADLL_HalfTime", "SpawnFirstWave", "TauntVO", "DoneWithCutscene", "BridgeADLL_HUDTimeUp", "BridgeADLL_SetLastActiveSpawn",
            "CallFirstIGCFunc", "CallSecondIGCFunc", "ConditionallyEnable"});
        if (progress().explosions_scene) xmn::zge::delete_director(reinterpret_cast<zge::Director*>(progress().explosions_scene.get()));
        progress().hero = {};
        progress().explosions_scene = {};
        return true;
    case Event::Update: update(); return true;
    case Event::Call: break;
    default: return false;
    }
    switch (n.name) {
    case "BridgeADLL_HalfTime"_id:
    case "BridgeADLL_HUDTimeUp"_id: return true;
    case "BridgeADLL_SetLastActiveSpawn"_id: progress().last_group = n.data; return true;
    case "TauntVO"_id:
        if (Fighter* const f = living_member(require_group(progress().last_group), 0)) f->speak( "Vox_bridgea_mman_combinedStages"_id);
        taunt_later();
        return true;
    case "CallFirstIGCFunc"_id: play("IGC_AIBombExplode"_id); return true;
    case "CallSecondIGCFunc"_id: play("IGC_SecondBomb"_id); return true;
    case "ConditionallyEnable"_id:                 // a trigger, only while its bomb can still explode
        for (const auto& b : bombs)
            if (b->trigger->name == n.data && b->state != Bomb::Off && b->state != Bomb::Disarmed) {
                b->trigger->receive("Enable"_id);
                break;
            }
        return true;
    }
    return false;
}
bool BridgeA::first_fight(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        play("StormHint"_id);
        stop(progress().shown_timer);
        set_objective("setactive"_id, "WaveOneObj"_id);
        call_later(BridgeTuning::first_wave, "SpawnFirstWave"_id);
        play_later(BridgeTuning::first_wave, "BeforeFirstWaveVO"_id);
        listen_to_group(kFirstGroup);
        cleared_50 = 0;
        return true;
    case Event::Report:
        if (n.name != report::member_removed) return false;
        set_objective("Increment"_id, "WaveOneObj"_id);
        return true;
    case Event::Update: return true;
    case Event::Reset: reset_level(); return true;
    case Event::Leave: ignore_group(kFirstGroup); return true;
    case Event::Call:
        if (n.name == "SpawnFirstWave"_id) {
            taunt_later();
            progress().last_group = kFirstGroup;
            find_entity("AISpawn_A"_id)->receive("Enable"_id);
            find_entity("AISpawn_GunA"_id)->receive("Enable"_id);
            return true;
        }
        if (n.name != "DoneWithCutScene"_id) return false;
        go(1);
        return true;
    }
    return false;
}
bool BridgeA::on(int32_t in, const Notice& n) {
    if (in < 0) return always(n);
    if (in == 0) return first_fight(n);
    if (in > 5) return false;
    const Wave& wave = kWaves[in];
    const Ptr<Bomb>* const first = &bombs[wave.first_bomb];
    switch (n.event) {
    case Event::Enter:
        if (in == 1) set_objective("setactive"_id, "BombObj"_id);
        start_wave(first, wave.bombs, 0);
        return true;
    case Event::Call:
        if (n.name == kTimeUp) {
            // Nothing happens until the delay of every bomb of the wave has passed.
            if (++progress().times_up[in] > wave.bombs) time_up(guest::ptr<Bomb>(n.data), first, wave.bombs, uint32_t(in));
            else call_later(0, kTimeUp, n.data);
            return true;
        }
        if (in != 1 || n.name != "DoneWithCutScene"_id) return false;
        go(2);
        return true;
    case Event::Update:
        if (disarmed != wave.bombs || exploded >= BridgeTuning::most_explosions) return true;
        stop(progress().shown_timer);
        if (in == 1) {
            if (progress().wave_two_said) return true;
            play(wave.success);
            progress().wave_two_said = 1;
            return true;
        }
        play(wave.success);
        if (in < 5) go(in + 1);
        return true;
    case Event::Reset: reset_level(); return true;
    case Event::Report: {
        const uint32_t* const button = guest::ptr<uint32_t>(n.data);
        if (n.name == report::begin_interaction) begin_disarming(button, first, wave.bombs);
        else if (n.name == report::cancel_interaction) cancel_disarming(button, first, wave.bombs);
        else if (n.name == report::finish_interaction) disarm(button, first, wave.bombs);
        else return false;
        return true;
    }
    case Event::Leave:
        for (uint32_t i = 0; i < wave.bombs; ++i) {
            xmn::world::Mission::ignore_button(reinterpret_cast<world::Mission*>(this), first[i]->button->name);
            if (in == 1 && first[i]->timer) cancel(first[i]->timer);
        }
        return true;
    }
    return false;
}

// ==== BridgeB ================================================================================================
// The Multiple Man places up to four bombs while he fights; his clones keep the hero away from them.
namespace {
constexpr uint32_t kMultipleMan = "AIGroup_MultiMan"_id, kButtonNames[] = {"Button_bombOne"_id, "Button_bombTwo"_id, "Button_bombThree"_id, "Button_bombFour"_id};
constexpr int32_t kOriginal = 2;                   // not one of the clones
struct FightTuning {
    static constexpr original::Tuning<uint32_t> most_explosions{0x8c4b28}, taunts_min{0x8c4be8}, taunts_max{0x8c4c00};
    static constexpr original::Tuning<float> impulse{0x8c4ba0}, radius{0x8c4bb8}, damage{0x8c4bd0};
    static constexpr original::Tuning<float> almost[2] = {{0x8c4b40}, {0x8c4b70}}, fuse[2] = {{0x8c4b58}, {0x8c4b88}}; // by state of the mission
};
BridgeB::Progress& fight() { return *original::bridge_b; }
void tell_timer_over(Fighter* multiple_man) {
    struct Entry { uint32_t name, value; };
    struct Message { uint32_t target; port::addr entry; };
    port::Temporary<Entry> entry;
    port::Temporary<Message> message;
    *entry = {"PlaceBombTimer"_id, 2};
    *message = {"Tail_Brace"_id, guest::to_guest(&*entry)};
    xmn::world::tree_message(reinterpret_cast<world::BehaviorTree*>(multiple_man->behaviour.get()), "BehaviorMessage"_id, &*message);
}
void alternate(uint32_t& which, uint32_t first, uint32_t second) {
    if (which == 0) show_hint(first);
    else if (which == 1) show_hint(second);
    which = (which - 1) & 1;
}
}
void PlacedBomb::show_state() {
    constexpr uint32_t kScenes[] = {"BombInitialize"_id, "BombActivated"_id, "BombAlmostExploded"_id, "BombExplode"_id};
    if (Director* const again = scenes[state].get()) again->restart();
    else {
        Director* const made = new_director(original::find_director(kScenes[state]));
        scenes[state] = keep(made);
        made->model = object->model();
        made->is_kept = 1;
        if (scenes[0]) made->attach(guest::to_guest(scenes[0].get()));
    }
    scenes[state]->start();
}
void PlacedBomb::explode() {
    port::Temporary<BlastDamage> damage;
    damage->amount = FightTuning::damage;
    damage->kind = 7;
    const Vector* const at = object->position();
    const StackVector place({at->x, at->y, at->z, 0});
    port::garbage(&place.get()->w, 4);
    xmn::world::explode(reinterpret_cast<const world::Vec*>(place.get()), FightTuning::radius, reinterpret_cast<world::Damage*>(&*damage), FightTuning::impulse, 1, 1, 1);
}
void PlacedBomb::close() {
    button->receive("Disable"_id);
    trigger->receive("Disable"_id);
}
void prepare_bombs(uint32_t again) {
    constexpr uint32_t kObjects[] = {"AnimObjProp_Bomb01"_id, "AnimObjProp_Bomb02"_id, "AnimObjProp_Bomb03"_id, "AnimObjProp_Bomb04"_id};
    constexpr uint32_t kTriggers[] = {"Trigger_bombOne"_id, "Trigger_bombTwo"_id, "Trigger_bombThree"_id, "Trigger_bombFour"_id};
    const void* const definition = original::find_director("BombInitialize"_id);
    for (uint32_t i = 0; i < std::size(kObjects); ++i) {
        PlacedBomb& b = fight().bombs[i];
        if (!again) {
            b.button = keep(static_cast<Button*>(require_entity(kButtonNames[i], Kind::Button)));
            b.object = keep(require_entity(kObjects[i], Kind::Animated));
            b.trigger = keep(static_cast<Trigger*>(require_entity(kTriggers[i], Kind::Trigger)));
        }
        b.close();
        if (again && b.timer) cancel(b.timer);
        b.timer = 0;
        b.state = PlacedBomb::Gone;
        if (again && b.scenes[0]) xmn::zge::delete_director(reinterpret_cast<zge::Director*>(b.scenes[0].get()));
        b.scenes[0] = keep(new_director(definition));
        b.scenes[0]->model = b.object->model();
        b.scenes[0]->is_kept = 1;
        b.scenes[0]->start();
        for (auto& scene : std::span(b.scenes).subspan(1)) {
            if (again && scene) xmn::zge::delete_director(reinterpret_cast<zge::Director*>(scene.get()));
            scene = {};
        }
    }
}
// For every fighter of the level when it starts; 0 ends the search.
uint32_t look_for_multiple_man(Fighter* f) {
    if (f->health.dead() || f->variant() != kOriginal) return 1;
    fight().multiple_man = keep(f);
    return 0;
}
// Where the Multiple Man shall walk to: a place without a bomb, the nearest to him that is not nearer to the hero, or else the nearest free one.
bool free_bomb_place(Vector* to) {
    auto& p = fight();
    if (!p.multiple_man) return false;
    const Vector his = *p.multiple_man->position(), heros = *the_hero()->position();
    const auto place_of = [&](uint32_t i) { return port::virtual_call<const Vector*>(p.bombs[i].object.get(), 13); };
    const auto squared = [](const Vector& from, const Vector& at) {
        const x87 x = from.x - x87(at.x), y = from.y - x87(at.y), z = from.z - x87(at.z);
        return z * z + y * y + x * x;
    };
    uint32_t order[4] = {0, 1, 2, 3};
    for (uint32_t pass = 0; pass < 4; ++pass)
        for (uint32_t i = 0; i < 3; ++i) {
            const uint32_t near = order[i], next = order[i + 1];
            const float first = float(squared(his, *place_of(near)));
            if (first > squared(his, *place_of(next))) order[i] = next, order[i + 1] = near;
        }
    const auto free = [&](uint32_t i) { return p.bombs[i].state == PlacedBomb::Gone; };
    uint32_t chosen = 4;
    for (uint32_t i = 0; i < 4 && chosen == 4; ++i)
        if (free(order[i])) {
            const float to_him = float(squared(his, *place_of(order[i])));
            if (!(to_him > squared(heros, *place_of(order[i])))) chosen = order[i];
        }
    for (uint32_t i = 0; i < 4 && chosen == 4; ++i)
        if (free(order[i])) chosen = order[i];
    p.place = chosen;
    if (chosen == 4) return false;
    const Vector* const at = place_of(chosen);
    to->x = at->x, to->y = at->y, to->z = at->z;
    return true;
}
void BridgeB::forget_progress() {
    auto& p = fight();
    p.taunts = p.cleared_0c = p.cleared_10 = p.clones_explained = 0;
    p.taunts_wanted = random_below(FightTuning::taunts_max - FightTuning::taunts_min) + FightTuning::taunts_min;
}
bool BridgeB::reported(const Notice& n) {
    auto& p = fight();
    switch (n.name) {
    case report::finish_interaction: {
        PlacedBomb* bomb = nullptr;
        for (PlacedBomb& b : p.bombs)
            if (b.button->name == n.id()) bomb = &b;
        if (bomb->state == PlacedBomb::Exploded) return true;
        bomb->state = PlacedBomb::Gone;
        cancel_if_set(bomb->timer);
        cancel_if_set(p.shown_timer);
        tell_timer_over(p.multiple_man.get());
        bomb->close();
        original::play_director("BombDisarm"_id, 1, bomb->object->model());
        return true;
    }
    case report::group_all_dead:
        if (resetting) return true;
        set_objective("setcomplete"_id, "DefeatMultiMan"_id);
        set_objective("setcomplete"_id, "KeepBridgeSafe"_id);
        return true;
    case report::member_added: {
        if (p.multiple_man) return true;
        Group* const group = as<Group>(original::scene_object(kMultipleMan));
        for (uint32_t i = 0; i < group->living; ++i) {
            Fighter* const f = living_member(group, i);
            if (f->variant() != kOriginal) continue;
            p.multiple_man = keep(f);
            break;
        }
        return true;
    }
    case report::member_removed:
        if (p.multiple_man->health.dead()) p.multiple_man = {};
        return true;
    }
    return false;
}
bool BridgeB::always(const Notice& n) {
    auto& p = fight();
    switch (n.event) {
    case Event::Enter:
        provide({"bombplaced", "TimeUp", "ScriptMessageManager", "DisplayEvadeHint", "DisplayEnergyHint", "DisplayExhaustedHint", "DisplayBombHint"});
        for (const uint32_t button : kButtonNames) xmn::world::Mission::listen_to_button(reinterpret_cast<world::Mission*>(this), button);
        listen_to_group(kMultipleMan);
        exploded = 0;
        hud::show_ally(true);
        hud::ally_picture("INGAME.HUD_AllyImg_Bridge");
        hud::ally_bars(true, false);
        original::for_all_of_kind("AIEntity"_id, original::kLookForMultipleMan);
        original::for_all_of_kind("AIMultMan"_id, original::kLookForMultipleMan);
        prepare_bombs(0);
        resetting = 0;
        p.bomb_explained = 0;
        forget_progress();
        return true;
    case Event::Leave:
        forget_progress();
        withdraw({"bombplaced", "TimeUp", "ScriptMessageManager", "DisplayEvadeHint", "DisplayEnergyHint", "DisplayExhaustedHint", "DisplayBombHint"});
        for (const uint32_t button : kButtonNames) xmn::world::Mission::ignore_button(reinterpret_cast<world::Mission*>(this), button);
        ignore_group(kMultipleMan);
        for (PlacedBomb& b : p.bombs) {
            for (auto& scene : std::span(b.scenes).subspan(1)) end(scene);
            end(b.scenes[0]);
        }
        cancel_if_set(p.shown_timer);
        hud::show_ally(false);
        return true;
    case Event::Update: {
        static const float kWhole = 1, kHundred = 100;
        const uint32_t most = FightTuning::most_explosions;
        hud::ally_health(float((kWhole - x87(exploded) / most) * kHundred));
        if (exploded >= most) set_objective("setfailed"_id, "KeepBridgeSafe"_id);
        return true;
    }
    case Event::Report: return reported(n);
    case Event::Reset:
        resetting = 1;
        if (Entity* const spawn = find_entity("AISpawn_MultiMan"_id)) spawn->receive("Reset"_id);
        prepare_bombs(1);
        exploded = 0;
        resetting = 0;
        p.multiple_man = {};
        p.bomb_explained = 0;
        forget_progress();
        hud::show_ally(true);
        hud::ally_picture("INGAME.HUD_AllyImg_Bridge");
        go(0);
        return true;
    case Event::Call:
        switch (n.name) {
        case "DisplayExhaustedHint"_id: alternate(p.exhausted_hint, 0xfccd744, 0xccd7482); return true;
        case "DisplayBombHint"_id: alternate(p.bomb_hint, 0x32ca974, 0x2ca9742); return true;
        case "DisplayEvadeHint"_id: return true;
        case "DisplayEnergyHint"_id: show_hint(0xa659d04); return true;
        case "ScriptMessageManager"_id:
            if (n.id() == "CloneDied"_id && !p.clones_explained) {
                show_hint(0x8d70024);
                p.clones_explained = 1;
            }
            return true;
        }
        return false;
    }
    return false;
}
void BridgeB::bomb_placed(int32_t in) {
    auto& p = fight();
    if (p.place >= std::size(p.bombs)) return;
    PlacedBomb& b = p.bombs[p.place];
    if (b.state != PlacedBomb::Gone) return;
    if (!p.bomb_explained) {
        set_objective("setactive"_id, "KeepBridgeSafe"_id);
        p.bomb_explained = 1;
    } else call_later(1, "DisplayBombHint"_id);
    b.state = PlacedBomb::Active;
    const float fuse = FightTuning::fuse[in];
    b.timer = xmn::world::Clocks::add(reinterpret_cast<world::Clocks*>(the_clock()), float(x87(fuse) - float(FightTuning::almost[in])), "TimeUp"_id, "execute"_id, p.place);
    b.button->receive("Enable"_id);
    b.trigger->receive("Enable"_id);
    p.shown_timer = count_down(fuse, 0);
    b.show_state();
}
void BridgeB::time_up(int32_t in, uint32_t place) {
    auto& p = fight();
    PlacedBomb& b = p.bombs[place];
    if (b.state == PlacedBomb::Active) {
        b.timer = xmn::world::Clocks::add(reinterpret_cast<world::Clocks*>(the_clock()), FightTuning::almost[in], "TimeUp"_id, "execute"_id, place);
        b.state = PlacedBomb::Almost;
        b.show_state();
    } else if (b.state == PlacedBomb::Almost) {
        b.state = PlacedBomb::Exploded;
        b.timer = 0;
        ++exploded;
        b.close();
        b.explode();
        b.show_state();
        tell_timer_over(p.multiple_man.get());
        p.shown_timer = 0;
    }
}
bool BridgeB::on(int32_t in, const Notice& n) {
    if (in < 0) return always(n);
    if (in > 1) return false;
    switch (n.event) {
    case Event::Enter:
        if (in == 1) return true;
        set_objective("setactive"_id, "DefeatMultiMan"_id);
        cancel_if_set(fight().shown_timer);
        return true;
    case Event::Update: {
        Fighter* const f = fight().multiple_man.get();
        // The faster bombs begin with his second phase. A new state of the second phase begins when he is back in the first one.
        if (f && (f->health.state()->phase >= 2) == (in == 0)) go(1);
        return true;
    }
    case Event::Reset:
    case Event::Leave: return true;
    case Event::Call:
        if (n.name == "BombPlaced"_id) bomb_placed(in);
        else if (n.name == "TimeUp"_id) time_up(in, n.data);
        else return false;
        return true;
    default: return false;
    }
}
} // namespace xmn::heroes
