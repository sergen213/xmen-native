// Nightcrawler's series of blows.
#include "heroes/nightcrawler.h"
#include "heroes/mission.h"
#include "heroes/original.h"

namespace xmn::heroes {
namespace {
const float kNothing = 1e-5f, kLessThanNothing = -1e-5f;
constexpr uint32_t kMainLayer = 0xcc2d324;
struct MeleeTuning {
    static constexpr original::Tuning<float> radius{0x8c7aa4}, jump_radius{0x8c7abc};
    static constexpr original::Tuning<uint8_t> steers_jump_punch{0x8c7ad4};
    static constexpr original::Tuning<uint32_t> multiplier{0x8c7e70};
};
// What is said and shown when an enemy loses health.
struct FighterDefinition {
    uint8_t unknown_000[0x85c];
    uint32_t shows_hits, light_hit, medium_hit, heavy_hit;
    float least_damage, medium_damage, heavy_damage; // 86c
};
static_assert(offsetof(FighterDefinition, least_damage) == 0x86c);
MeleeCombo::Table& table_of(uint32_t series) { return (*original::combos)[series]; }
void describe(HitPlace* hit, const Vector* place, const Vector* direction) {
    hit->place.x = place->x;
    hit->place.y = place->y;
    hit->place.z = place->z;
    hit->direction.x = direction->x;
    hit->direction.y = direction->y;
    hit->direction.z = direction->z;
    hit->unknown_40 = ~0u;
}
bool nearly_same(float a, float b) { return zge::absolute(float(x87(a) - b)) < kNothing; }
}

MeleeCombo* MeleeCombo::construct(Nightcrawler* whose) {
    table = original::kComboTable;
    now = next = None;
    unknown_28 = 1;
    step = -1;
    hero = keep(whose);
    flags &= ~3u;
    uint8_t* const attack_sounds = guest::ref<Ptr<uint8_t>>(guest::to_guest(whose) + 0xd68).get();
    if (!attack_sounds) return this;
    for (uint32_t series = 0; series < None; ++series)
        for (uint32_t i = 0; i < table_of(series).count; ++i) {
            Step& s = table_of(series).steps.get()[i];
            s.sound = zge::name_hash(0, s.sound_name.get());
            s.sounds = original::find_attack_sounds(attack_sounds, s.sound);
            if (!s.sounds) s.sounds = original::find_attack_sounds(attack_sounds, "Default"_id);
        }
    return this;
}
const MeleeCombo::Step& MeleeCombo::current() { return table_of(now).steps.get()[step]; }
uint32_t MeleeCombo::sounds_of(uint32_t series) {
    if (series >= None || step < 0 || step >= int32_t(table_of(series).count)) return 0;
    return table_of(series).steps.get()[step].sounds;
}
uint32_t MeleeCombo::unknown_08_of_step() { return current().unknown_08; }
void MeleeCombo::reset() {
    step = -1;
    now = next = None;
    unknown_28 = 1;
}

// ---- one blow after the other ----------------------------------------------------------------------------------------------
uint32_t MeleeCombo::can_go_on(Series* to, uint32_t* wanted, uint32_t* unknown) {
    if (next == None) return 0;
    if (int32_t(now) < int32_t(None) && !(flags & Interrupted) && !original::animation_finished(hero->model())) return 0;
    *to = next;
    if (unknown) *unknown = unknown_28;
    std::memcpy(wanted, wanted_10, sizeof wanted_10);
    switch (now) {
    case AirPunch:
    case AirKick: return next == now && step + 1 < int32_t(table_of(now).count);
    case RelocatePunch: return next == RelocatePunch;
    case RelocateKick: return 0;
    default: return 1;
    }
}
void MeleeCombo::want(Series series, const uint32_t* wanted, uint32_t unknown) {
    next = series;
    std::memcpy(wanted_10, wanted, sizeof wanted_10);
    unknown_28 = unknown;
}
uint32_t MeleeCombo::go_on(Series* to, uint32_t* wanted, uint32_t* unknown) {
    if (!can_go_on(to, wanted, unknown)) return 0;
    if (step == 0) flags = (flags & ~Unknown10) | (flags & Unknown8 ? uint32_t(Unknown10) : 0u);
    switch (now) {
    case Punch:
    case Kick:
    case RelocatePunch: step = uint32_t(step + 1) % table_of(now).count; break; // from the last one back to the first
    case AirPunch:
    case AirKick: ++step; break;
    default: step = 0;
    }
    *to = now = next;
    std::memcpy(wanted, wanted_10, sizeof wanted_10);
    start_step();
    if (unknown) *unknown = unknown_28;
    next = None;
    return 1;
}
void MeleeCombo::begin(Series series) {
    now = series;
    step = 0;
    start_step();
}
void MeleeCombo::start_step() {
    Mover* const mover = hero->mover.get();
    flags &= ~0xfu;
    hero->forget_hits();
    float radius = MeleeTuning::radius;
    if (step == 0 && (now == AirPunch || now == AirKick)) radius = MeleeTuning::jump_radius;
    else if (step == 1 && now == AirPunch) radius = 0.7f;
    else if (now == RelocatePunch || now == RelocateKick) radius = 0.8f;
    hero->set_punch_radius(radius);

    const bool steers = MeleeTuning::steers_jump_punch && hero->controls()->unknown_00f != 5;
    const bool keeps_moving = now == RelocatePunch || (now == AirPunch && step == 0 && steers);
    uint32_t when_done = 0, argument = 0;
    if (!keeps_moving) {
        mover->velocity.x = original::origin->x;
        mover->velocity.y = original::origin->y;
        mover->velocity.z = original::origin->z;
        guest::ref<float>(guest::to_guest(mover) + 0x440) = 0;
        when_done = original::kUnknown4cbb80;
        argument = hero->unknown_cd0;
    }
    const uint32_t* const animation = original::numbered_animation(current().animation);
    port::virtual_call<uint32_t>(hero.get(), 27, animation, 0.1f, 0u, when_done, argument, kMainLayer, 0u);
}

// ---- damage --------------------------------------------------------------------------------------------------------------
x87 MeleeCombo::damage() { return now < None ? x87(original::tuning_array<float>(original::kComboDamage[now], step)) : x87(0); }
float MeleeCombo::dealt() {
    float upgrade = 1;
    if (now == Punch || now == Kick) upgrade = float(hero->value_of_upgrade(1));
    else if (now == AirPunch || now == AirKick) upgrade = float(hero->value_of_upgrade(2));
    return float(damage() * uint32_t(MeleeTuning::multiplier) * upgrade);
}
void MeleeCombo::hurt_thing(Entity* thing, const Vector* place, const Vector* direction) {
    if (now == None) return;
    const StackObject<AttackInfo> attack;
    attack->unknown_40 = 1;
    attack->reaction = current().reaction;
    attack->unknown_4c = current().unknown_04;
    attack->impact_sound = {original::kImpactLight};
    attack->death_sound = {original::kDeathLight};
    attack->unknown_10 = 3;
    attack->unknown_0c = 1;
    attack->unknown_28 = 7;
    attack->unknown_18 = 1;
    attack->unknown_2c = 1;
    attack->unknown_30 = 0.2f;
    const StackObject<HitPlace> hit;
    describe(hit.get(), place, direction);
    const StackObject<Damage> blow;
    blow->amount = dealt();
    blow->kind = 1;
    blow->attacker = {guest::to_guest(hero.get())};
    blow->hit = {guest::to_guest(hit.get())};
    blow->attack = {guest::to_guest(attack.get())};
    if (void* const health = original::dynamic_cast_(thing, 0, original::kEntityType, original::kDamageableType, 0)) port::virtual_call<uint32_t>(health, 0, blow.get(), 0u);
}
// Turns the enemy towards the blow, too.
void MeleeCombo::hurt_fighter(Fighter* victim, const Vector* place, const Vector* direction) {
    if (now == None) return;
    const StackObject<AttackInfo> attack;
    attack->unknown_40 = 1;
    attack->reaction = current().reaction;
    attack->unknown_4c = current().unknown_04;
    const StackObject<HitPlace> hit;
    describe(hit.get(), place, direction);
    const float amount = dealt();
    const StackObject<Damage> blow;
    blow->amount = amount;
    blow->kind = 1;
    blow->attacker = {guest::to_guest(hero.get())};
    blow->hit = {guest::to_guest(hit.get())};
    blow->attack = {guest::to_guest(attack.get())};

    const Vector& ahead = hero->mover->axes.row[2];
    const StackMatrix axes;
    if (attack->reaction == "RelocateFront"_id) {
        victim->read_orientation(axes.get());
        const Vector& his = axes.get()->row[2];
        if (x87(his.z) * ahead.z + x87(his.y) * ahead.y + x87(his.x) * ahead.x > kNothing) attack->reaction = "RelocateBack"_id;
    }
    const StackVector level{Vector{}};
    Vector* const towards = const_cast<Vector*>(level.get());
    original::across(towards, original::kUp, &ahead);
    if (!(nearly_same(towards->x, original::origin->x) && nearly_same(towards->y, original::origin->y) && nearly_same(towards->z, original::origin->z))) {
        if (attack->reaction != "RelocateBack"_id) original::turn_around(towards, towards, -0x8000);
        original::look_along(axes.get(), towards);
        victim->set_orientation(axes.get());
    }
    uint8_t* const sounds = guest::ref<Ptr<uint8_t>>(guest::to_guest(hero.get()) + 0xd68).get();
    port::virtual_call<uint32_t>(&victim->health, 0, blow.get(), 0u);

    // The victim has written into `blow` what it has really lost.
    const auto& definition = *guest::ptr<FighterDefinition>(guest::to_guest(victim->unknown_4d0.get()));
    if (definition.shows_hits && blow->amount >= definition.least_damage) {
        const StackObject<original::SoundRequest> request;
        request->place = {guest::to_guest(place)};
        request->velocity = {guest::to_guest(&hero->mover->velocity)};
        request->surface = port::virtual_call<uint32_t>(victim, 5);
        request->model = hero->model();
        request->other_model = victim->model();
        const uint32_t effect = blow->amount < definition.medium_damage ? definition.light_hit : blow->amount < definition.heavy_damage ? definition.medium_hit : definition.heavy_hit;
        original::play_effect(sounds, effect, request.get());
    }
    hero->award(victim, amount);
}
} // namespace xmn::heroes
