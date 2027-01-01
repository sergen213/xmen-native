#include "zge/animation_player.h"
#include "heroes/iceman_commands.h"
#include "heroes/iceman.h"
#include "heroes/mission.h"
#include "heroes/original.h"
#include "zge/runtime_types.h"
#include "heroes/original_scenes.h"
#include "zge/director.h"

namespace xmn::heroes {
namespace {
const float kNothing = 1e-5f, kTenth = 0.1f;
struct IceTuning {
    static constexpr original::Tuning<float> forming[3] = {{0x8c51e8}, {0x8c5200}, {0x8c5218}};
    static constexpr original::Tuning<float> trail_fast{0x8c5260}, trail_slow{0x8c5278}; // widths
    static constexpr original::Tuning<float> healing_delay{0x8c5290}, least_speed{0x8c8134}, speed_points{0x8c814c};
};
}

void Iceman::make_commands() {
    void* const room = zge::operator_new(0xae0);
    commands = own_commands = keep(room ? original::make_iceman_commands(room, player.get(), this) : nullptr);
}
uint32_t Iceman::receive_message(uint32_t message, const port::addr* arguments) {
    if (port::virtual_call<uint32_t>(own_commands.get(), 60, message, arguments) == 1) return 1;
    if (message == 0x8fc405a) {
        if (*original::field(arguments[1], "Type"_id, 0) == 2) was_hit_by_type_2 = 1;
        return 1;
    }
    if (message == 0xabebc05) port::virtual_call<void>(this, 94, 1u);
    else if (message == 0xb2987a5) port::virtual_call<void>(this, 94, 0u);
    return Hero::receive_message(message, arguments);
}
void Iceman::reset_weights() {
    for (uint32_t i = 0; i < 6; ++i) weight_places[i].weight->value = weights[i] = 0;
    weights[0] = 1;
    weight_places[0].weight->value = 1;
}
uint32_t Iceman::read_aim(uint32_t which, Vector* place, Vector* direction) {
    const Aim& a = aims[which];
    if (!a.shown) {
        *place = *direction = {};
        return 0;
    }
    place->x = a.place.x;
    place->y = a.place.y;
    place->z = a.place.z;
    direction->x = a.direction.x;
    direction->y = a.direction.y;
    direction->z = a.direction.z;
    return 1;
}
void Iceman::play_flight() {
    constexpr uint32_t kMainLayer = 0xcc2d324;
    port::virtual_call<uint32_t>(this, 27, find_animation("fly.normal.slow.straight"), 0.15f, 1u, 0u, 0u, kMainLayer, 0u);
    xmn::zge::nudge(guest::ptr<zge::SceneObject>(model()));
}
void Iceman::hide_target_pictures() {
    static_cast<IcemanCommands*>(own_commands.get())->target_picture.hide();
    static_cast<IcemanCommands*>(own_commands.get())->reticle_picture.hide();
}
x87 signed_power(float base, float exponent) {
    static const volatile float kMinus = -1;       // a real multiplication: it rounds, a change of the sign would not
    const x87 power = zge::power_of(float(zge::absolute(base)), exponent);
    return base < 0 ? power * kMinus : power;
}

// ---- pictures ----------------------------------------------------------------------------------------------------------
void Iceman::end_effects() {
    for (auto& f : frost)
        if (f) {
            --guest::ref<uint32_t>(guest::to_guest(f.get()) + 0x10c);
            original::forget_picture(&f);
        }
    if (trail) {
        trail->destroy();
        zge::operator_delete(trail.get());
        trail = {};
    }
    end(scene_1500);
    end(body_scene);
    *original::ice_forming = {};
}
void Iceman::show_effects(uint32_t on) {
    if (frost[1]) original::show_picture(frost[1].get(), on);
    if (trail) trail->show(on);
    IceBeam& beam = static_cast<IcemanCommands*>(own_commands.get())->beam;
    if (!on && beam.is_on()) beam.show(on);
}
void Iceman::update_effects(float seconds) {
    const Frame frame = Frame::aligned(0x60, 32);
    if (Matrix* const forming = original::ice_forming->get()) {
        forming->row[3].x = IceTuning::forming[0];
        forming->row[3].y = IceTuning::forming[1];
        forming->row[3].z = IceTuning::forming[2];
    }
    if (frost[0]) {
        Matrix* const hand = frame.local<Matrix>(0x20);
        frame.next_call(1);
        port::virtual_call<void>(this, 43, hand);
        frame.next_call(1);
        original::move_picture(frost[0].get(), hand);
    }
    if (trail) frame.inside(1, [&] { trail->update(seconds); });
}
void Iceman::continue_trail(float) {
    static const float kStep = 0.01f;              // square of the distance
    if (!trail_on) return;
    const Frame frame = Frame::aligned(0x20);
    Vector& at = *frame.local<Vector>(0x10);
    frame.next_call(1);
    port::virtual_call<void>(this, 95, &at);
    const x87 x = x87(at.x) - trail_frame.row[3].x, y = x87(at.y) - trail_frame.row[3].y, z = x87(at.z) - trail_frame.row[3].z;
    if (y * y + z * z + x * x < kStep) return;
    frame.next_call(1);
    port::virtual_call<void>(this, 96, &trail_frame);
    trail_frame.row[3].x = at.x;
    trail_frame.row[3].y = at.y;
    trail_frame.row[3].z = at.z;
    const float speed = guest::ref<float>(guest::to_guest(mover.get()) + 0x208);
    const x87 width = (x87(float(IceTuning::trail_fast)) - float(IceTuning::trail_slow)) * speed + float(IceTuning::trail_slow);
    frame.inside(2, [&] { trail->move(&trail_frame, float(width)); });
}
void Iceman::set_shield(uint32_t on) {
    if (!body_scene) return;
    if (trail)
        if (uint8_t* const picture = guest::ref<Ptr<uint8_t>>(guest::to_guest(trail.get())).get()) original::show_picture(picture, on ? 0 : 1);
    Director* const scene = new_director(original::find_director(on ? "Iceman_Blocking_On"_id : "Iceman_Blocking_Off"_id));
    scene->attach(guest::to_guest(body_scene.get()));
    scene->model = model();
    scene->start();
    shield_flag = uint8_t((shield_flag & ~1) | (on != 0));
    shield = on;
}

// ---- points, health ------------------------------------------------------------------------------------------------------
void Iceman::award(Entity* victim, float damage, uint32_t with_rank) {
    auto* const health_of = static_cast<Health*>(zge::dynamic_cast_to(victim, original::kEntityType, original::kDamageableType));
    if (zge::absolute(damage) < kNothing || zge::dynamic_cast_to(victim, original::kEntityType, original::kIceTrailType)) return;
    uint32_t points = with_rank ? points_of_class(rank_of(damage)) : 0;
    if (health_of->dead()) {
        points += points_of_class(scoring_class_of_entity(victim));
        original::count_victim(original::kScore);
    }
    if (points) original::add_points(original::kScore, points);
}
x87 Iceman::beam_factor() { return original::tuning_array<float>(original::kIceBeamUpgrades, upgrade_of(who, 1)); }
x87 Iceman::stability() { return original::tuning_array<float>(original::kStabilityUpgrades, upgrade_of(who, 4)); }
// Points for every tenth of a second at high speed.
void Iceman::score_speed(float seconds) {
    unscored = float(x87(seconds) + unscored);
    if (own_commands->current != 4) {
        speed_clock = 0;
        return;
    }
    speed_clock = float(x87(seconds) + speed_clock);
    x87 points = 0;
    while (speed_clock >= kTenth) {
        if (!(static_cast<IcemanMover*>(mover.get())->speed < IceTuning::least_speed)) points += x87(float(IceTuning::speed_points)) * kTenth;
        speed_clock = float(x87(speed_clock) - kTenth);
    }
    if (zge::absolute(float(points)) >= kNothing) original::add_points(original::kScore, int32_t(float(points)));
}
x87 Iceman::healing_rate() {
    const float by_difficulty = original::tuning_array<float>(original::kIcemanHealing, original::options()->difficulty);
    return x87(by_difficulty) * original::tuning_array<float>(original::kHealingUpgrades, upgrade_of(who, 3));
}
// Some time after he was hurt he heals by himself.
void Iceman::heal(float seconds) {
    since_hurt = float(x87(seconds) + since_hurt);
    bool heals = since_hurt > IceTuning::healing_delay;
    if (heals) {
        const float now = float(health.current());
        heals = health.maximum() > now;
    }
    if (heals) {
        port::virtual_call<void>(this, 53, float(healing_rate() * seconds));
        if (healing_shown) return;
        original::show_healing(original::hero_panel());
        healing_shown = 1;
    } else if (healing_shown) {
        original::hide_healing(original::hero_panel());
        healing_shown = 0;
    }
}
void Iceman::start_finishing_scene() {
    end(scene_1500);
    const void* const definition = zge::find_script(0x68eb34c);
    void* const room = original::take_from_scene_pool(original::kReferenceScenePool);
    auto* const made = reinterpret_cast<Director*>(room ? static_cast<SceneInstance*>(room)->construct_with_reference(definition, 1) : nullptr);
    // NOLINTNEXTLINE(clang-analyzer-core.CallAndMessage): the pool has room, as the original relies on
    made->attach(guest::ref<uint32_t>(guest::to_guest(this) + 0x1288));
    made->model = model();
    made->start();                                 // nobody keeps it
}
} // namespace xmn::heroes
