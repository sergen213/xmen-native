// Statue of Liberty: Iceman learns to fly, Wolverine learns to fight against Sabretooth.
#include "heroes/levels.h"
#include "heroes/original.h"

namespace xmn::heroes {
// ==== StatueA ================================================================================================
namespace {
struct FlyingTuning {
    static constexpr original::Tuning<float> boost{0x8c5110}, brake{0x8c5128}, turn{0x8c5140}, ice_beam{0x8c5158}, jets{0x8c5170}; // seconds until the hint comes
};
constexpr uint32_t kJetPacks[] = {"AIGroup_JetPack1"_id, "AIGroup_JetPack2"_id, "AIGroup_JetPack3"_id};
constexpr uint32_t kRings = 13, kFires = 9;
}
bool StatueA::on(int32_t in, const Notice& n) {
    switch (in) {
    case kAlways: return always(n);
    case Start:
        if (n.event != Event::Enter) return false;
        extinguished = jet_wave = rings = resetting = boost_said = brake_said = shield_shown = heal_shown = ring_hints = fire_hints = jet_hints = 0;
        waited = 0;
        play("InitializeLevel"_id);
        hud::show(hud::Panel::Gauge, false);
        go(Rings);
        return true;
    case Rings: return through_rings(n);
    case Top: return at_top(n);
    case Fires: return at_fires(n);
    case JetPacks: return against_jet_packs(n);
    case Exit: return to_exit(n);
    }
    return false;
}
bool StatueA::always(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        listen_to_groups(kJetPacks);
        provide({"TriggeredCheckPoint", "FireExtinguished", "BeginRingHintTimer", "BeginFireHintTimer", "BeginJetHintTimer", "SpawnExitWave"});
        hero = keep(the_hero());
        return true;
    case Event::Leave:
        ignore_groups(kJetPacks);
        withdraw({"TriggeredCheckPoint", "FireExtinguished", "BeginRingHintTimer", "BeginFireHintTimer", "BeginJetHintTimer", "SpawnExitWave"});
        return true;
    case Event::Update:
        if (resetting) go(Start);
        return true;
    case Event::Reset:
        resetting = 1;
        play("LevelReset"_id);
        return true;
    default: return false;
    }
}
bool StatueA::through_rings(const Notice& n) {
    if (n.event == Event::Update) {
        if (!ring_hints || resetting) return true;
        if (waited >= FlyingTuning::turn) {
            play("180HintRepeat"_id);
            waited = 0;
            boost_said = brake_said = 0;
            return true;
        }
        if (!brake_said && waited >= FlyingTuning::brake) {
            play("BrakeHintRepeat"_id);
            brake_said = 1;
        } else if (!boost_said && waited >= FlyingTuning::boost) {
            play("BoostHintRepeat"_id);
            boost_said = 1;
        }
        waited += n.seconds();
        return true;
    }
    if (n.event != Event::Call) return false;
    if (n.name == "BeginRingHintTimer"_id) { ring_hints = 1; return true; }
    if (n.name != "TriggeredCheckPoint"_id) return false;
    if (++rings == kRings) go(Top);
    return true;
}
bool StatueA::at_top(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        waited = 0;
        play("SetupStatueTop"_id);
        return true;
    case Event::Update:
        if (resetting) return true;
        if (waited >= 10) {
            play("StatueTopVO"_id);
            waited = 0;
        } else waited += n.seconds();
        return true;
    case Event::Call:
        if (n.name != "TriggeredCheckPoint"_id) return false;
        go(Fires);
        return true;
    default: return false;
    }
}
bool StatueA::at_fires(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        play("FireStart"_id);
        extinguished = 0;
        waited = 0;
        fire_hints = 0;
        hud::show(hud::Panel::Gauge, true);
        return true;
    case Event::Update:
        if (!fire_hints || resetting) return true;
        if (waited >= FlyingTuning::ice_beam) {
            play("IcebeamHintRepeat"_id);
            waited = 0;
        } else waited += n.seconds();
        return true;
    case Event::Call:
        if (n.name == "BeginFireHintTimer"_id) { fire_hints = 1; return true; }
        if (n.name != "FireExtinguished"_id) return false;
        waited = 0;
        if (++extinguished >= kFires) {
            extinguished = 0;
            play("AllFireExtinguished"_id);
            go(JetPacks);
        }
        return true;
    default: return false;
    }
}
bool StatueA::against_jet_packs(const Notice& n) {
    const auto show_shield = [&] {
        play("DisplayShield"_id);
        shield_shown = 1;
    };
    switch (n.event) {
    case Event::Enter:
        jet_wave = shield_shown = heal_shown = jet_hints = 0;
        play("SetupJetPacks"_id);
        jets = keep(find_entity(kJetPacks[jet_wave]));
        if (jets) jets->receive("Activate"_id);
        if (hero) listen_to_damage(hero->name);
        return true;
    case Event::Leave:
        if (hero && !shield_shown) ignore_damage(hero->name);
        return true;
    case Event::Update:
        if (!jet_hints || resetting) return true;
        if (waited >= FlyingTuning::jets) {
            play(jet_wave == 1 ? "JetLockonHintRepeat"_id : shield_shown ? "JetShieldHintRepeat"_id : "JetHintRepeat"_id);
            waited = 0;
        } else waited += n.seconds();
        return true;
    case Event::Call:
        if (n.name != "BeginJetHintTimer"_id) return false;
        jet_hints = 1;
        return true;
    case Event::Report:
        switch (n.name) {
        case report::damage:                       // the first hit is the lesson
            if (shield_shown) return true;
            waited = 0;
            show_shield();
            if (hero) ignore_damage(hero->name);
            return true;
        case report::member_removed:
            waited = 0;
            if (!shield_shown && jet_wave == 1) show_shield();
            return true;
        case report::group_all_dead:
            if (resetting) return true;
            jets = keep(find_entity(kJetPacks[++jet_wave]));
            if (jet_wave > 1) { go(Exit); return true; }
            if (!heal_shown && jet_wave == 1) {
                play("DisplayHeal"_id);
                heal_shown = 1;
            }
            if (jets) jets->receive("Activate"_id);
            return true;
        }
        return false;
    default: return false;
    }
}
bool StatueA::to_exit(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        waited = 0;
        play("SetupExit"_id);
        call_later(7, "SpawnExitWave"_id);
        return true;
    case Event::Update:
        if (resetting) return true;
        if (waited >= 60) {
            play("ExitHintRepeat"_id);
            waited = 0;
        } else waited += n.seconds();
        return true;
    case Event::Call:
        if (n.name == "TriggeredCheckPoint"_id) { play("MissionSuccess"_id); return true; }
        if (n.name != "SpawnExitWave"_id) return false;
        if (jets) jets->receive("Activate"_id);
        return true;
    default: return false;
    }
}

// ==== StatueB ================================================================================================
namespace {
struct FirstFightTuning {
    static constexpr original::Tuning<float> health{0x8c5188}, maximum_health{0x8c51a0}; // parts of Wolverine's maximum, for the lesson in healing
    static constexpr original::Tuning<float> fury{0x8c51b8}, fury_per_second{0x8c51d0};
};
constexpr uint32_t kSpawn = "AISpawn_Wave01"_id, kGroup = "AIGroup_Wave01"_id;
constexpr uint32_t kLessonHits = 20;
constexpr float kRepeatAfter = 22;                 // seconds until a hint comes again
// Bits of Fighter::flags and Behaviour::allowed that the lessons switch. Their meaning is not known.
constexpr uint32_t kLessonFlags = 0xd000, kLessonBehaviour = 0x380;
auto& lesson() { return *original::statue_b; }
}
// Sabretooth has appeared.
void sabretooth_spawned(void*, Entity* e, uint32_t) {
    auto& s = lesson();
    s.spawned = 1;
    s.sabretooth = keep(static_cast<Fighter*>(cast_entity(e, Kind::Sabretooth)));
    s.sabretooth->behaviour->allowed |= kLessonBehaviour;
    s.sabretooth->flags |= kLessonFlags;
    hud::show_boss(false);
    camera_follows(s.sabretooth.get());
}
// The original uses what is on its stack when the trigger does not exist.
void StatueB::put_sabretooth(uint32_t trigger) {
    port::Temporary<Vector> place;
    if (Entity* const t = find_entity(trigger))
        if (const Vector* const p = t->position()) { place->x = p->x; place->y = p->y; place->z = p->z; }
    if (!lesson().sabretooth) return;
    lesson().sabretooth->teleport(&*place);
    lesson().sabretooth->set_position(&*place);
}
void StatueB::put_wolverine(uint32_t trigger) {
    port::Temporary<Vector> place;
    const StackMatrix direction;
    if (Entity* const t = find_entity(trigger)) {
        if (const Vector* const p = t->position()) { place->x = p->x; place->y = p->y; place->z = p->z; }
        t->read_orientation(direction.get());
    }
    if (!hero) return;
    original::put_hero(hero.get(), &*place);
    original::turn_hero(hero.get(), direction.get());
}
// Two texts in turn: after 15 seconds the one, after 22 the other.
void StatueB::two_hints(const Notice& n, uint32_t first, uint32_t second, uint32_t& said) {
    if (hint_clock >= kRepeatAfter) {
        play(second);
        hint_clock = 0;
        said = 0;
    } else if (!said && hint_clock >= 15) {
        play(first);
        said = 1;
    } else hint_clock += n.seconds();
}

bool StatueB::on(int32_t in, const Notice& n) {
    switch (in) {
    case kAlways: return always(n);
    case Start:
        if (n.event == Event::Enter) {
            play("InitializeLevel"_id);
            hits = fury_count = 0;
            unknown_2c = 1;
            attack_said = attack_hints = block_hints = 0;
            count_hits = 1;
            hero->used = 0;
            hud::show(hud::Panel::Hero, false);
            hud::show(hud::Panel::Boss, false);
            hud::show(hud::Panel::Gauge, false);
            return true;
        }
        if (n.event != Event::Update) return false;
        if (lesson().spawned && lesson().sabretooth) {
            listen_to_damage(lesson().sabretooth->name);
            go(Attack);
        }
        return true;
    case Attack: return attacking(n);
    case Block: return blocking(n);
    case Thrown:
        if (n.event == Event::Enter) {
            if (hero) hero->unknown_d74 = 0;
            if (lesson().sabretooth) {
                camera_leaves(lesson().sabretooth.get());
                lesson().sabretooth->behaviour->allowed |= 4;
            }
            put_sabretooth("trigger_SaberToothJump"_id);
            play("IGC_KnockOff"_id);
            put_wolverine("trigger_WolverineJump02"_id);
            return true;
        }
        if (n.event != Event::Call || n.name != "BeginHeal"_id) return false;
        go(Heal);
        return true;
    case Heal: return healing(n);
    case Shooters: return against_shooters(n);
    case Fury: return raging(n);
    }
    return false;
}
bool StatueB::always(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        provide({"BeginHeal", "BeginAttackHintTimer", "BeginBlockHintTimer", "BeginHealHintTimer", "ScriptMessageManager", "SetupSabertooth", "EnableBossCam", "DisableBossCam",
            "BeginFuryHintTimer", "BeginFuryBattle"});
        listen_to_group(kGroup);
        hero = keep(static_cast<Wolverine*>(cast_character(the_hero(), Kind::Wolverine)));
        group = keep(require_group(kGroup));
        spawn_listener = keep(original::new_sabretooth_listener());
        if (Entity* const s = static_cast<Entity*>(cast_entity(find_entity(kSpawn), Kind::Spawn))) port::virtual_call<void>(s, 44, spawn_listener.get(), 0u);
        return true;
    case Event::Reset:
        lesson().spawned = 0;
        play("LevelReset"_id);
        go(Start);
        return true;
    case Event::Leave:
        if (spawn_listener) {
            if (Entity* const s = static_cast<Entity*>(cast_entity(find_entity(kSpawn), Kind::Spawn))) port::virtual_call<void>(s, 45, spawn_listener.get());
            zge::operator_delete(spawn_listener.get());
        }
        if (lesson().sabretooth) ignore_damage(lesson().sabretooth->name);
        withdraw({"BeginHeal", "BeginAttackHintTimer", "BeginBlockHintTimer", "BeginHealHintTimer", "ScriptMessageManager", "SetupSabertooth", "EnableBossCam", "DisableBossCam",
            "BeginFuryHintTimer", "BeginFuryBattle"});
        ignore_group(kGroup);
        return true;
    case Event::Call:
        if (n.name != "ScriptMessageManager"_id) return false;
        if (n.id() == "BossDeath"_id) play("MissionSuccess"_id);
        return true;
    default: return false;
    }
}
bool StatueB::attacking(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        hits = attack_said = attack_hints = 0;
        if (hero) hero->unknown_d74 = 1;
        return true;
    case Event::Update:
        if (attack_hints) two_hints(n, "LtAttackHintRepeat"_id, "HvyAttackHintRepeat"_id, attack_said);
        return true;
    case Event::Call:
        if (n.name != "BeginAttackHintTimer"_id) return false;
        attack_hints = 1;
        return true;
    case Event::Report:
        if (n.name != report::damage) return false;
        if (++hits >= kLessonHits) go(Block);
        return true;
    default: return false;
    }
}
bool StatueB::blocking(const Notice& n) {
    switch (n.event) {
    case Event::Enter: {
        block_hints = block_said = hits = 0;
        play("SetupBlock"_id);
        Fighter* const s = lesson().sabretooth.get();
        s->behaviour->allowed &= ~0x280u;
        s->flags &= ~0x8000u;
        return true;
    }
    case Event::Update:
        if (block_hints) two_hints(n, "BlockHintRepeat"_id, "EvadeHintRepeat"_id, block_said);
        return true;
    case Event::Call:
        if (n.name != "BeginBlockHintTimer"_id) return false;
        block_hints = 1;
        return true;
    case Event::Report:
        if (n.name != report::damage) return false;
        if (++hits >= kLessonHits) go(Thrown);
        return true;
    default: return false;
    }
}
bool StatueB::healing(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        hint_clock = 0;
        heal_hints = 0;
        if (hero) {
            hero->unknown_d74 = 0;
            const float maximum = float(hero->health.maximum());
            hero->set_maximum_health(FirstFightTuning::maximum_health * maximum);
            hero->set_health(FirstFightTuning::health * maximum);
            hero->fury = 0;
        }
        hud::show(hud::Panel::Hero, true);
        original::fade_panel(guest::ref<Ptr<uint32_t>>(original::kHeroPanel).get(), 0);
        play("SetupHeal"_id);
        return true;
    case Event::Update:
        if (hero && hero->healthy()) {
            play("IGC_JumpOff"_id);
            go(Shooters);
            return true;
        }
        if (!heal_hints) return true;
        if (hint_clock >= kRepeatAfter) {
            play("HvyHealHintRepeat"_id);
            hint_clock = 0;
        } else hint_clock += n.seconds();
        return true;
    case Event::Call:
        if (n.name != "BeginHealHintTimer"_id) return false;
        heal_hints = 1;
        return true;
    default: return false;
    }
}
bool StatueB::against_shooters(const Notice& n) {
    Fighter* const s = lesson().sabretooth.get();
    switch (n.event) {
    case Event::Enter:
        put_wolverine("trigger_WolverineJump01"_id);
        hud::show(hud::Panel::Gauge, true);
        play("SetupShooters"_id);
        return true;
    case Event::Update:
        if (hero) hero->fury = 0;
        return true;
    case Event::Call:
        switch (n.name) {
        case "SetupSabertooth"_id: put_sabretooth("trigger_SaberToothJump02"_id); return true;
        case "BeginFuryBattle"_id: go(Fury); return true;
        case "EnableBossCam"_id:
            if (s) camera_follows(s);
            return true;
        case "DisableBossCam"_id:
            if (s) camera_leaves(s);
            return true;
        }
        return false;
    default: return false;
    }
}
bool StatueB::raging(const Notice& n) {
    switch (n.event) {
    case Event::Enter:
        fury_count = fury_hints = fury_fill_said = 0;
        count_hits = 1;
        fury_seen = 0;
        charging = 1;
        charge = 0;
        if (Fighter* const s = lesson().sabretooth.get()) {
            s->set_health(float(s->health.maximum()));
            s->flags &= ~0x4000u;
            hud::show(hud::Panel::Boss, true);
            hud::show_boss(true);
            s->behaviour->allowed &= ~4u;
        }
        return true;
    case Event::Update:
        if (!hero) return true;
        if (charging) {
            // Wolverine gets the first fury for nothing.
            if (charge >= FirstFightTuning::fury) charging = 0;
            else hero->fury = charge = float(x87(FirstFightTuning::fury_per_second) * n.seconds() + charge);
        }
        if (fury_hints) fury_hint(n);
        return true;
    case Event::Call:
        if (n.name != "BeginFuryHintTimer"_id) return false;
        fury_hints = 1;
        return true;
    case Event::Report:
        if (n.name != report::damage) return false;
        if (count_hits && ++hits >= kLessonHits) {
            play("DisplayFuryEnable"_id);
            count_hits = 0;
        }
        return true;
    default: return false;
    }
}
void StatueB::fury_hint(const Notice& n) {
    if (hero->in_fury) {
        if (!fury_seen) {
            play(++fury_count & 1 ? "FuryActiveHintRepeat"_id : "FuryJumpActiveHintRepeat"_id);
            fury_seen = 1;
        }
    } else if (fury_seen) {
        hint_clock = 0;
        fury_seen = 0;
    } else if (hint_clock >= 60) {
        play("FuryUnleashHintRepeat"_id);
        hint_clock = 0;
        fury_fill_said = 0;
    } else if (!fury_fill_said && hint_clock >= 45) {
        play("FuryFillHintRepeat"_id);
        fury_fill_said = 1;
    }
    hint_clock += n.seconds();
}
} // namespace xmn::heroes
