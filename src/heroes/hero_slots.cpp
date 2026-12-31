#include "heroes/hero_slots.h"
#include "heroes/iceman.h"
#include "heroes/iceman_commands.h"
#include "heroes/mission.h"
#include "heroes/nightcrawler.h"
#include "heroes/original.h"
#include "heroes/projectiles.h"
#include "heroes/targets.h"
#include "heroes/wolverine.h"
#include "world/ai_entity.h"
#include "world/figure_cloth.h"
#include "world/movement.h"
#include "world/pads.h"
#include "world/program.h"
#include "zge/animation_player.h"
#include "zge/components.h"
#include "zge/director.h"
#include "zge/math.h"
#include "zge/model.h"
#include "zge/properties.h"
#include "zge/runtime_types.h"

namespace xmn::heroes {
using namespace original;
namespace {
template <class T> T& member(const void* object, uint32_t offset) { return guest::ref<T>(guest::to_guest(object) + offset); }
zge::SceneObject* figure_of(Hero* h) { return guest::ptr<zge::SceneObject>(h->model()); }
}

// ---- all characters -------------------------------------------------------------------------------------------------
void update_cloths(Hero* h, float seconds) {
    auto* const cloths = reinterpret_cast<xmn::world::List<xmn::world::Cloth>*>(h->cloth.get());
    if (!cloths) return;
    for (uint32_t i = 0; i < uint16_t(cloths->room >> 16); ++i) xmn::world::Cloth::update(cloths->at(int32_t(i)), seconds); // takes the room for the count
}
void play_by_name(Hero* h, const char* animation, uint32_t blend, uint32_t flags, uint32_t stepped, uint32_t context, uint32_t blend_name, uint32_t) {
    port::virtual_call<void>(h, 27, zge::find_animation(animation), blend, flags, stepped, context, blend_name, 0u);
}
void left_hold_place(Hero* h, Vector* to) {
    static const float kHalf = 0.5f;
    port::Temporary<Vector> other;
    port::virtual_call<void>(h, 33, &*other);
    read_bone_place(h, "Fingers1_L"_id, to);
    to->x = float((x87(other->x) + to->x) * kHalf);
    to->y = float((x87(other->y) + to->y) * kHalf);
    to->z = float((x87(other->z) + to->z) * kHalf);
}
void follow_animation_place(Hero* h) {
    static const float kNothing = 9.99999975e-06f;
    Mover* const mover = h->mover.get();
    zge::update_model_of(figure_of(h));
    const port::Temporary<Matrix> root;
    zge::bone_matrix_of(figure_of(h), zge::parts_of(figure_of(h)), &*root, 0);
    zge::stop_animations(figure_of(h));
    Vector& ahead = root->row[2];
    ahead.y = 0;
    if (zge::absolute(ahead.x) < kNothing && zge::absolute(ahead.z) < kNothing) return;
    face(mover, &ahead);
    h->turn(&mover->axes);
    h->put(guest::ptr<const Vector>(skeleton(h->model()) + 0x10)); // the place of his model
}
void push_hero(Hero* h, const Vector* velocity) {
    Vector& pushed = member<Vector>(h->mover.get(), 0x5a0);
    pushed.x = float(x87(pushed.x) + velocity->x);
    pushed.y = float(x87(pushed.y) + velocity->y);
    pushed.z = float(x87(pushed.z) + velocity->z);
}
void revive_at_start(Hero* h) {
    constexpr uint32_t kDies = 0x98ba945, kSpawn = "spawn"_id;
    xmn::world::stop_vibrating();
    if (h->health_now <= 0) send_to_all(scene_objects(), kDies, h);
    h->set_health(float(port::virtual_call<x87>(&h->health, 2, 0u)));
    if (const zge::ScenePoint* const place = zge::find_place(kSpawn, member<uint32_t>(h, 0xd84), 0))
        h->respawn_with(reinterpret_cast<const Vector*>(&place->place), reinterpret_cast<const Quaternion*>(&place->turn), 0);
    else port::virtual_call<void>(h, 81, guest::ptr<const Vector>(kOrigin), guest::ptr<const Matrix>(kIdentity), 0u);
    end_all_projectiles();
}
void lose_all_health(Hero* h, uint32_t) { h->set_health(0); }
void end_finishing_scene(Iceman* h) {
    if (!h->scene_1500) return;
    zge::delete_director(reinterpret_cast<zge::Director*>(h->scene_1500.get()));
    h->scene_1500 = {};
}

// ---- single heroes --------------------------------------------------------------------------------------------------
uint32_t iceman_target(Iceman* h) { return port::virtual_call<uint32_t>(&static_cast<IcemanCommands&>(*h->own_commands).targets, 23); }
uint32_t teleport_target_value(Nightcrawler* n) {
    void* const what = port::virtual_call<void*>(n, 48);
    return what ? port::virtual_call<uint32_t>(what, 1) : 0;
}
uint32_t shows_no_combo(const Nightcrawler* n) {
    constexpr uint8_t kAttacking = NightcrawlerCommands::Attacking, kAction = 0xb;
    const Commands* const c = n->commands.get();
    return c->current == kAttacking && c->action == kAction && !member<uint32_t>(n->combo.get(), 0x2c);
}
uint32_t is_in_action_102(const Wolverine* w) {
    const Commands* const c = w->commands.get();
    return c->current == Commands::Moving && c->action == 0x66;
}
uint32_t is_in_a_dive(const Wolverine* w) {
    const uint8_t action = w->commands->action;
    return action == WolverineCommands::DivesAtEnemy || action == WolverineCommands::LandsFromDive;
}
uint32_t of_stance(Wolverine* w, uint32_t stance) {
    const uint32_t is = w->stance();
    if (!stance) return is;
    return stance == is ? stance : 0;
}
void lose_all_health_and_maximum(Wolverine* w, uint32_t) {
    w->set_maximum_health(0);
    w->set_health(0);
}
void add_fury(Wolverine* w, float percent) {
    static const float kFull = 100;
    const x87 sum = x87(percent) + w->fury;
    w->fury = float(sum);
    if (sum > kFull) w->fury = kFull;
}

// ---- Storm and Pyro -------------------------------------------------------------------------------------------------
void restart_storm_animation(uint8_t* storm, const zge::Animation* animation) {
    for (const uint32_t at : {0x208u, 0x204u, 0x200u, 0x20cu}) member<uint32_t>(storm, at) = 0;
    identity(&member<Quaternion>(storm, 0x210));
    zge::find_tracks(animation, &member<zge::BoneTracks>(storm, 0x1e8), "Root"_id);
    zge::start_of_main(guest::ptr<zge::SceneObject>(port::virtual_call<uint32_t>(storm, 6)), &member<float>(storm, 0x230));
    member<uint32_t>(storm, 0x234) = 0;
}
uint32_t storm_aim_place(uint8_t* storm, Vector* to) {
    void* const target = member<Ptr<uint8_t>>(storm, 0x644).get();
    if (!target) return 0;
    if (void* const aimed = zge::dynamic_cast_to(target, kEntityType, kTargetableType)) port::virtual_call<void>(aimed, 3, to);
    else if (const Vector* const place = port::virtual_call<const Vector*>(target, 13)) {
        to->x = place->x;
        to->y = place->y;
        to->z = place->z;
    }
    return 1;
}
uint32_t health_is_gone(const uint8_t* part) { return member<float>(part, 0x1c8) <= 0; }
uint32_t leave_game(void* entity, uint32_t) {
    auto* const registry = guest::ptr<zge::ComponentRegistry>(guest::ref<uint32_t>(xmn::world::objects_of_mode() + 0xc) + 4);
    registry->end(static_cast<zge::Component*>(entity));
    return 1;
}
} // namespace xmn::heroes
