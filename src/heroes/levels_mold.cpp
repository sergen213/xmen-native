// MMoldNCA: Nightcrawler in the Master Mould. A Sentinel guards the way; then three power nodes have to be destroyed while drones come
// out of the bays in turn.
#include "world/mission.h"
#include "world/sound_slot.h"
#include "heroes/levels.h"
#include "heroes/original.h"

namespace xmn::heroes {
using zge::x87;
namespace {
constexpr uint32_t kDisable = "Disable"_id, kEnable = "Enable"_id, kReset = "Reset"_id, kDespawn = "Despawn"_id;
constexpr uint32_t kBays = 3;
constexpr uint32_t kSentinel = "AIGroup_Sentinel"_id;
constexpr uint32_t kSentinels[] = {kSentinel, 0x76db3f2, 0x76db3f3};
constexpr uint32_t kSentinelSpawns[] = {"AISpawn_Sentinel"_id, "AISpawn_Sentinel02"_id, "AISpawn_Sentinel03"_id};
// Groups of drones, one for each bay: of the room of the Sentinel, of the first node, and two of the other nodes.
constexpr uint32_t kRoomDrones[kBays] = {"MobSpawn_SentRoomA"_id, "MobSpawn_SentRoomB"_id, "MobSpawn_SentRoomC"_id};
constexpr uint32_t kFirstNodeDrones[kBays] = {0x52c7c51, 0x52c7c52, 0x52c7c53}, kNodeDrones[kBays] = {0x52c7c54, 0x52c7c55, 0x52c7c56}, kMoreNodeDrones[kBays] = {0x52c7c57, 0x52c7c58, 0x52c7c59};
constexpr uint32_t kFirstWave[] = {"MobSpawn_Enter"_id, "MobSpawn_HallA"_id};
constexpr uint32_t kHallB[] = {"MobSpawn_HallB"_id, "MobSpawn_HallBA"_id, "MobSpawn_HallBB"_id};
constexpr uint32_t kRoomA = "MobSpawn_HRoomA"_id, kRoomB = "MobSpawn_HRoomB"_id;
constexpr uint32_t kNodes[] = {"Destructible_PowerModuleEgg02"_id, "Destructible_PowerModuleEgg04"_id, "Destructible_PowerModuleEgg03"_id};
constexpr uint32_t kDroneWaveDead = "MMoldNCA_DroneWaveDead"_id, kNodeDestroyed = "MMoldNCA_PowerNodeDestroyed"_id, kAdvance = "MMoldNCA_AdvanceState"_id, kNodeHint = "PowerNodeHint"_id, kExitHint = "ExitHint"_id;
struct MoldTuning { static constexpr original::Tuning<float> node_hint{0x8c4f30}, exit_hint{0x8c4f48}; };
auto& mold() { return *original::mold_nca; }

void send(uint32_t entity, uint32_t message) {
    if (Entity* const e = find_entity(entity)) e->receive(message);
}
void send(std::span<const uint32_t> entities, uint32_t message) { for (const uint32_t e : entities) send(e, message); }
void send(uint32_t entity, uint32_t first, uint32_t second) {
    if (Entity* const e = find_entity(entity)) {
        e->receive(first);
        e->receive(second);
    }
}
void disable_button(uint32_t name) {
    if (Entity* const e = require_entity(name, Kind::Button, 0)) e->receive(kDisable);
}
void start_bay(uint32_t bay) {
    constexpr uint32_t kDirectors[kBays] = {"DroneBay01_Enable"_id, "DroneBay02_Enable"_id, "DroneBay03_Enable"_id};
    if (bay < kBays) play(kDirectors[bay]);
}
void stop_bay(uint32_t bay) {
    constexpr uint32_t kDirectors[kBays] = {"DroneBay01_Disable"_id, "DroneBay02_Disable"_id, "DroneBay03_Disable"_id};
    if (bay < kBays) play(kDirectors[bay]);
}
void hide_nodes() { for (const Ptr<Marker>& m : mold().nodes) m->visible = 0; }

// What a new attempt puts back, room by room.
void reset_entrance() { send(kFirstWave, kReset); }
void reset_sentinel_room() {
    send(kSentinel, kDespawn, kReset);
    send(kRoomDrones, kReset);
}
void reset_hall() { send(kHallB, kReset); }
void reset_node_rooms() {
    for (const uint32_t s : std::span(kSentinels).subspan(1)) send(s, kDespawn, kReset);
    send(kRoomA, kReset);
    send(kRoomB, kReset);
    send(kFirstNodeDrones, kReset);
    send(kNodeDrones, kReset);
    send(kMoreNodeDrones, kReset);
}
}
void start_first_wave() { send(kFirstWave, kEnable); }

MMoldNCA* MMoldNCA::construct() {
    xmn::world::Mission::construct(reinterpret_cast<world::Mission*>(this));
    *original::mold_nca_mission = keep<Mission>(this);
    table = original::kMMoldNCATable;
    for (Voice* const v : {&sentinel_spawn, &sentinel_half, &sentinel_hurt_again, &first_drone, &first_sentinel_dead}) original::make_voice(v, 0);
    xmn::world::VoiceSlot::construct(guest::ptr<world::VoiceSlot>(guest::to_guest(&slot)));
    return this;
}
bool MMoldNCA::on(int32_t in, const Notice& n) {
    switch (in) {
    case Entrance: return in_entrance(n);
    case SentinelRoom: return in_sentinel_room(n);
    case HallB: return in_hall(n);
    case FirstNode: case SecondNode: case ThirdNode: return at_node(in, n);
    }
    return in < 0 && always(n);
}

// ---- everywhere ----------------------------------------------------------------------------------------------
bool MMoldNCA::always(const Notice& n) {
    auto& m = mold();
    constexpr uint32_t kFirstPlace = "PlayerOne"_id;
    switch (n.event) {
    case Event::Enter:
        sentinel_spawn.load("Vox_mmoldnca_sen_spawn"_id);
        sentinel_half.load(0xc92adf4);
        sentinel_hurt_again.load(0x66c4578);
        first_drone.load("Vox_mmoldnca_jsc_0040"_id);
        first_sentinel_dead.load("Vox_mmoldnca_nc_1035"_id);
        for (const uint32_t s : kSentinelSpawns) listen_to_spawn(s);
        resetting = 0;
        provide({"MMoldNCA_AdvanceState", "MMoldNCA_DroneWaveDead", "MMoldNCA_PowerNodeDestroyed", "funcDroneActivated", "PowerNodeHint", "ExitHint", "ScriptMessageManager"});
        hero = keep(the_hero());
        for (const uint32_t s : kSentinels) {
            listen_to_group(s);
            send(s, "Deactivate"_id);
        }
        start_first_wave();
        send(kRoomDrones, kDisable);
        send(kFirstNodeDrones, kDisable);
        send(kNodeDrones, kDisable);
        send(kMoreNodeDrones, kDisable);
        {
            constexpr uint32_t kPlaces[] = {0x338a775, 0x338acef, 0x8ad85a5}; // of the first node to the last
            for (uint32_t i = 0; i < std::size(kPlaces); ++i) {
                Ptr<Marker>& node = m.nodes[2 - i];
                node = keep(new_marker(kPlaces[i], "destroy_powernodes"_id));
                node->visible = 0;
            }
            m.exit = keep(new_marker("Exit"_id, "reach_final_trigger"_id));
            m.exit->visible = 1;
        }
        m.node_hint_timer = m.exit_hint_timer = 0;
        return true;
    case Event::Update: return true;
    case Event::Reset: {
        m.node_hint_timer = m.exit_hint_timer = 0;
        const bool from_checkpoint = m.checkpoint && m.failed;
        play(from_checkpoint ? "ResetStageThree"_id : "ResetStageOne"_id);
        if (!from_checkpoint) {
            if (m.checkpoint) drop_collected_items();
            m.checkpoint = m.drone_seen = m.dead_sentinels = 0;
        }
        go(from_checkpoint ? HallB : Entrance);
        m.failed = 0;
        hero->start_place = kFirstPlace;
        hide_nodes();
        return true;
    }
    case Event::Leave:
        withdraw({"MMoldNCA_AdvanceState", "MMoldNCA_DroneWaveDead", "MMoldNCA_PowerNodeDestroyed", "funcDroneActivated", "PowerNodeHint", "ExitHint", "ScriptMessageManager"});
        ignore_groups(kSentinels);
        hero->start_place = kFirstPlace;
        m.drone_seen = m.dead_sentinels = 0;
        drop_collected_items();
        m.checkpoint = 0;
        return true;
    case Event::Report:
        if (n.name == report::damage) {
            if (Fighter* const f = fighter_with(n.object<Health>(0))) sentinel_hurt(f, *n.object<float>(1));
            return true;
        }
        if (n.name != report::entity_spawned) return false;
        listen_to_damage(n.object<Entity>(1)->name);
        return true;
    case Event::Call:
        if (n.name == "funcDroneActivated"_id) {
            if (m.drone_seen || (state != Entrance && state != HallB)) return true;
            m.drone_seen = 1;
            first_drone.play();
            show_hint(0xbebd784);
            return true;
        }
        if (n.name != "ScriptMessageManager"_id) return false;
        if (n.id() == "MissionFailed"_id) {
            if (m.checkpoint) hero->start_place = "SentinelArenaExit"_id;
            m.failed = 1;
        }
        return true;
    }
    return false;
}
void MMoldNCA::say_in_turn(const Voice& v) {
    constexpr uint32_t kPlaying = 1;
    if (!(slot.playing_state & kPlaying)) xmn::world::VoiceSlot::play(reinterpret_cast<world::VoiceSlot*>(&slot), reinterpret_cast<const world::NamedSound*>(&v), 0, 0, 0, 0, 1, ~0u);
}
// The report comes after the damage, so the amount is added again to see what he had before.
void MMoldNCA::sentinel_hurt(Fighter* f, float damage) {
    static const float kNothing = 9.99999975e-06f, kHalf = 0.5f;
    Health& h = f->health;
    if (zge::absolute(float(h.current())) < kNothing) {
        if (!mold().dead_sentinels) first_sentinel_dead.play();
        else say_in_turn(sentinel_hurt_again);
        ++mold().dead_sentinels;
        return;
    }
    const float now = float(h.current());
    if (!(h.maximum() * kHalf > now)) return;
    const float before = float(h.current() + damage);
    if (h.maximum() * kHalf < before) say_in_turn(sentinel_half);
}

// ---- the way in ----------------------------------------------------------------------------------------------
bool MMoldNCA::in_entrance(const Notice& n) {
    switch (n.event) {
    case Event::Reset: reset_entrance(); [[fallthrough]];
    case Event::Enter: start_first_wave(); return true;
    case Event::Update: case Event::Leave: return true;
    case Event::Call:
        if (n.name != kAdvance) return false;
        go(SentinelRoom);
        return true;
    default: return false;
    }
}
void MMoldNCA::enter_sentinel_room() {
    disable_button("button_HallAPanel1"_id);
    disable_button("button_HallAPanel2"_id);
    room = bay = 0;
    send(kFirstWave, kDisable);
    send("AISpawn_Sentinel"_id, kEnable);
    start_bay(bay);
    send(kRoomDrones[bay], kEnable);
}
bool MMoldNCA::in_sentinel_room(const Notice& n) {
    switch (n.event) {
    case Event::Enter: enter_sentinel_room(); return true;
    case Event::Update: return true;
    case Event::Reset:
        resetting = 1;
        stop_bay(bay);
        reset_entrance();
        reset_sentinel_room();
        go(Entrance);
        resetting = 0;
        return true;
    case Event::Leave: stop_bay(bay); return true;
    case Event::Report:
        if (n.name != report::group_all_dead) return false;
        if (n.id() != kSentinel || resetting) return true;
        stop_bay(bay);
        play("SentinelArenaVictory"_id);
        return true;
    case Event::Call:
        if (n.name == kDroneWaveDead) {
            if (mold().dead_sentinels || room) return true;
            stop_bay(bay);
            send(kRoomDrones[bay], kReset);
            next_drones();
            start_bay(bay);
            send(kRoomDrones[bay], kEnable);
            return true;
        }
        if (n.name != kAdvance) return false;
        keep_collected_items();
        mold().checkpoint = 1;
        go(HallB);
        return true;
    }
    return false;
}
void MMoldNCA::next_drones() { if (++bay >= kBays) bay = 0; }
bool MMoldNCA::in_hall(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        send(kRoomDrones, kDisable);
        send(kHallB[0], kEnable);
        send(kHallB[1], kEnable);
        return true;
    case Event::Update: case Event::Leave: return true;
    case Event::Reset:
        play("ResetStageThree"_id);
        reset_entrance();
        reset_sentinel_room();
        reset_hall();
        return true;
    case Event::Call:
        if (n.name != kAdvance) return false;
        go(FirstNode);
        return true;
    default: return false;
    }
}

// ---- power nodes ---------------------------------------------------------------------------------------------
void MMoldNCA::enter_first_node() {
    disable_button("button_HallBPanel1"_id);
    disable_button("button_HallBPanel2"_id);
    send(kHallB, kDisable);
    send(kRoomA, kEnable);
    bay = 0;
    send(kFirstNodeDrones[0], kEnable);
    send(kNodes[0], kReset, kEnable);
    send(kNodes[1], kReset, kDisable);
    send(kNodes[2], kReset, kDisable);
}
void MMoldNCA::enter_second_node() {
    room = 1;
    bay = 0;
    send(kNodeDrones[0], kEnable);
    send(kMoreNodeDrones[0], kEnable);
    send(kRoomA, kEnable);
    send(kRoomB, kEnable);
    send(kSentinelSpawns[1], kEnable);
    send(kNodes[1], kReset, kEnable);
    send(kNodes[2], kReset, kDisable);
}
void MMoldNCA::enter_third_node() {
    if (Entity* const e = require_entity("Trigger_EndOfLevel"_id, Kind::Trigger, 0)) e->receive(kDisable);
    room = 2;
    send(kMoreNodeDrones[bay], kReset);
    send(kNodeDrones[bay], kReset);
    bay = 0;
    send(kMoreNodeDrones[0], kEnable);
    send(kNodeDrones[0], kEnable);
    send(kRoomA, kEnable);
    send(kRoomB, kEnable);
    send(kSentinelSpawns[2], kEnable);
    send(kNodes[2], kReset, kEnable);
}
void MMoldNCA::show_node(uint32_t node) { for (uint32_t i = 0; i < 3; ++i) mold().nodes[2 - i]->visible = i == node; }
bool MMoldNCA::at_node(int32_t in, const Notice& n) {
    auto& m = mold();
    const uint32_t node = uint32_t(in - FirstNode);
    switch (n.event) {
    case Event::Enter:
        if (in == FirstNode) enter_first_node();
        else if (in == SecondNode) enter_second_node();
        else enter_third_node();
        show_node(node);
        return true;
    case Event::Update: return true;
    case Event::Leave:
        if (in == ThirdNode) m.exit_hint_timer = 0;
        return true;
    case Event::Reset: {
        constexpr uint32_t kDirectors[] = {"ResetStageFour"_id, "ResetStageFive"_id, "ResetStageSix"_id};
        play(kDirectors[node]);
        if (in == SecondNode) send(kSentinels[1], kDespawn, kReset);
        send(kNodes, kReset);
        reset_entrance();
        reset_sentinel_room();
        reset_hall();
        for (uint32_t i = 0; i <= node; ++i) reset_node_rooms(); // once for each node, as in the original
        return true;
    }
    case Event::Call: {
        constexpr uint32_t kDestroyed[] = {"PlatformDestroyed_01"_id, "PlatformDestroyed_02"_id, "PlatformDestroyed_03"_id};
        if (n.name == kDroneWaveDead) {
            if (in == FirstNode) {
                send(kFirstNodeDrones[bay], kReset);
                next_drones();
                send(kFirstNodeDrones[bay], kEnable);
            } else {
                send(kNodeDrones[bay], kReset);
                send(kMoreNodeDrones[bay], kReset);
                next_drones();
                send(kNodeDrones[bay], kEnable);
                send(kMoreNodeDrones[bay], kEnable);
            }
            return true;
        }
        if (n.name == kNodeDestroyed) {
            m.nodes[2 - node]->visible = 0;
            play(kDestroyed[node]);
            if (in == FirstNode) {
                cancel(m.node_hint_timer);
                m.node_hint_timer = 0;
            } else if (in == ThirdNode) call_later(0, kExitHint);
            return true;
        }
        if (n.name == kAdvance && in != ThirdNode) {
            go(in + 1);
            return true;
        }
        if (n.name == kNodeHint && in == FirstNode) {
            if (m.node_hint_timer) show_hint(0x59f9233);
            m.node_hint_timer = call_later(MoldTuning::node_hint, kNodeHint);
            return true;
        }
        if (n.name == kExitHint && in == ThirdNode) {
            if (m.exit_hint_timer) show_hint("KSTR_MMOLDNCA_REACH_END"_id);
            m.exit_hint_timer = call_later(MoldTuning::exit_hint, kExitHint);
            return true;
        }
        return false;
    }
    default: return false;
    }
}
} // namespace xmn::heroes
