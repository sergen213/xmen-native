// The tasks of enemies: their classes in the original program, and the functions that take the place of its own.
#include "world/actions.h"
#include "world/bindings.h"

namespace xmn::world {
namespace {
using port::function;
using port::method;

struct ActionClass { addr pool, table; };
template <const ActionClass& C, class T> T* construct(T* action) {
    action->table = C.table;
    action->prepare();
    return action;
}
template <const ActionClass& C, class T> T* create() { return construct<C, T>(static_cast<T*>(take(guest::ref<Pool>(C.pool)))); }
template <const ActionClass& C> Action* delete_action(Action* self, uint32_t free) {
    self->table = original::kActionTable;
    if (free & 1) give(guest::ref<Pool>(C.pool), self);
    return self;
}
template <const ActionClass& C> void give_back(Action* a) { give(guest::ref<Pool>(C.pool), a); }
template <const ActionClass& C> Action* delete_teleport(TeleportAction* self, uint32_t free) {
    TeleportAction::release_effects(self);
    return delete_action<C>(self, free);
}
template <const ActionClass& C> Action* delete_move(MoveToPointAction* self, uint32_t free) {
    if (self->way.count == -2) stop_way_search(&self->way);
    return delete_action<C>(self, free);
}
void destruct_teleport(TeleportAction* self) {
    TeleportAction::release_effects(self);
    self->table = original::kActionTable;
}
void destruct_action(Action* self) { self->table = original::kActionTable; }

constexpr ActionClass kAdvance{0x8cc704, 0x7ad618}, kAmbush{0x8cc728, 0x7bbad8}, kBlock{0x8cc74c, 0x7bbb24}, kCombatAdjust{0x8cc794, 0x7bbba8}, kCombatMove{0x8cc7b8, 0x7bbbf8},
    kDelay{0x8cc7dc, 0x7bbc44}, kDespawn{0x8cc800, 0x7bbc8c}, kFlyOnSpline{0x8cc850, 0x7bbcf4}, kFlyOnSplineVReg{0x8cc88c, 0x7bbd54},
    kFlyVertical{0x8cc8f0, 0x7ad680}, kFlyDown{0x8cc8f8, 0x7ad6b4}, kMagicAttack{0x8cc96c, 0x7bbec8}, kMeleeAttack{0x8cc990, 0x7bbf18}, kMoveToPoint{0x8cca30, 0x7bc044},
    kPatrol{0x8cca9c, 0x7bc0d4}, kPlayAnim{0x8ccac0, 0x7bc190}, kRangedAttack{0x8ccae4, 0x7bc1dc}, kSearch{0x8ccb08, 0x7bc22c}, kSpawn{0x8ccb2c, 0x7bc294},
    kTakeDamage{0x8ccb50, 0x7bc2e4}, kTeleport{0x8ccb74, 0x7bc350}, kCircleLeft{0x8ccb98, 0x7bc39c}, kCircleRight{0x8ccbbc, 0x7bc3f8}, kDeath{0x8ccbf8, 0x7bc454},
    kRagdollDeath{0x8cccd0, 0x7bc588}, kReload{0x8ccd00, 0x7bc654}, kIdle{0x8ccd48, 0x7adc3c}, kWalk{0x8ccdf0, 0x7bc728}, kFlyWaypoints{0x8cce14, 0x7bc7e4};

constexpr port::Binding kClasses[] = {
    function<&create<kAdvance, AdvanceAction>>(0x4d3ef0, "world::AdvanceAction::create"),
    method<&delete_action<kAdvance>>(0x4d3f10, "world::AdvanceAction::destroy"),
    function<&create<kAmbush, AmbushAction>>(0x4d3f40, "world::AmbushAction::create"),
    method<&construct<kAmbush, AmbushAction>>(0x52cb60, "world::AmbushAction::construct"),
    method<&delete_action<kAmbush>>(0x52ce10, "world::AmbushAction::destroy"),
    function<&create<kBlock, BlockAction>>(0x4d3f60, "world::BlockAction::create"),
    method<&construct<kBlock, BlockAction>>(0x52ce40, "world::BlockAction::construct"),
    method<&delete_action<kBlock>>(0x52d240, "world::BlockAction::destroy"),
    method<&delete_action<kFlyVertical>>(0x4d41f0, "world::FlyVerticalAction::destroy"),
    function<&give_back<kFlyVertical>>(0x52efd0, "world::FlyVerticalAction::give_back"),
    function<&create<kCombatAdjust, CombatAdjustAction>>(0x4d3f80, "world::CombatAdjustAction::create"),
    method<&construct<kCombatAdjust, CombatAdjustAction>>(0x52d270, "world::CombatAdjustAction::construct"),
    method<&delete_action<kCombatAdjust>>(0x52d480, "world::CombatAdjustAction::destroy"),
    function<&create<kCombatMove, CombatMoveAction>>(0x4d3fa0, "world::CombatMoveAction::create"),
    method<&construct<kCombatMove, CombatMoveAction>>(0x52d4b0, "world::CombatMoveAction::construct"),
    method<&delete_action<kCombatMove>>(0x52d6e0, "world::CombatMoveAction::destroy"),
    function<&create<kDelay, DelayAction>>(0x4d3fc0, "world::DelayAction::create"),
    method<&construct<kDelay, DelayAction>>(0x52d730, "world::DelayAction::construct"),
    method<&delete_action<kDelay>>(0x52d8d0, "world::DelayAction::destroy"),
    function<&create<kDespawn, DespawnAction>>(0x4d41d0, "world::DespawnAction::create"),
    method<&construct<kDespawn, DespawnAction>>(0x52d920, "world::DespawnAction::construct"),
    method<&delete_action<kDespawn>>(0x52d960, "world::DespawnAction::destroy"),
    function<&create<kMagicAttack, MagicAttackAction>>(0x4d40f0, "world::MagicAttackAction::create"),
    method<&construct<kMagicAttack, MagicAttackAction>>(0x52f760, "world::MagicAttackAction::construct"),
    method<&delete_action<kMagicAttack>>(0x52fa30, "world::MagicAttackAction::destroy"),
    function<&create<kMeleeAttack, MeleeAttackAction>>(0x4d4090, "world::MeleeAttackAction::create"),
    method<&construct<kMeleeAttack, MeleeAttackAction>>(0x52fac0, "world::MeleeAttackAction::construct"),
    method<&delete_action<kMeleeAttack>>(0x52fc10, "world::MeleeAttackAction::destroy"),
    function<&create<kPlayAnim, PlayAnimAction>>(0x4d40d0, "world::PlayAnimAction::create"),
    method<&construct<kPlayAnim, PlayAnimAction>>(0x533040, "world::PlayAnimAction::construct"),
    method<&delete_action<kPlayAnim>>(0x533590, "world::PlayAnimAction::destroy"),
    method<&destruct_action>(0x533010, "world::PlayAnimAction::destruct"),
    function<&create<kRangedAttack, RangedAttackAction>>(0x4d4150, "world::RangedAttackAction::create"),
    method<&construct<kRangedAttack, RangedAttackAction>>(0x5335c0, "world::RangedAttackAction::construct"),
    method<&delete_action<kRangedAttack>>(0x533950, "world::RangedAttackAction::destroy"),
    function<&create<kSearch, SearchAction>>(0x4d4170, "world::SearchAction::create"),
    method<&construct<kSearch, SearchAction>>(0x533980, "world::SearchAction::construct"),
    method<&delete_action<kSearch>>(0x533c50, "world::SearchAction::destroy"),
    function<&create<kSpawn, SpawnAction>>(0x4d4190, "world::SpawnAction::create"),
    method<&construct<kSpawn, SpawnAction>>(0x533c80, "world::SpawnAction::construct"),
    method<&delete_action<kSpawn>>(0x533e40, "world::SpawnAction::destroy"),
    function<&create<kTakeDamage, TakeDamageAction>>(0x4d41b0, "world::TakeDamageAction::create"),
    method<&construct<kTakeDamage, TakeDamageAction>>(0x533e70, "world::TakeDamageAction::construct"),
    method<&delete_action<kTakeDamage>>(0x5345c0, "world::TakeDamageAction::destroy"),
    function<&create<kTeleport, TeleportAction>>(0x4d4300, "world::TeleportAction::create"),
    method<&construct<kTeleport, TeleportAction>>(0x5345f0, "world::TeleportAction::construct"),
    method<&delete_teleport<kTeleport>>(0x5349d0, "world::TeleportAction::destroy"),
    method<&destruct_teleport>(0x534a00, "world::TeleportAction::destruct"),
    function<&create<kCircleLeft, CircleAction>>(0x4d3e90, "world::CircleAction::create_left"),
    method<&construct<kCircleLeft, CircleAction>>(0x534a40, "world::CircleAction::construct_left"),
    method<&delete_action<kCircleLeft>>(0x534b80, "world::CircleAction::destroy_left"),
    function<&create<kCircleRight, CircleAction>>(0x4d3eb0, "world::CircleAction::create_right"),
    method<&construct<kCircleRight, CircleAction>>(0x534bb0, "world::CircleAction::construct_right"),
    method<&delete_action<kCircleRight>>(0x534dd0, "world::CircleAction::destroy_right"),
    function<&create<kDeath, DeathAction>>(0x4d3930, "world::DeathAction::create"),
    method<&construct<kDeath, DeathAction>>(0x534e10, "world::DeathAction::construct"),
    method<&destruct_action>(0x534e00, "world::DeathAction::destruct"),
    method<&destruct_action>(0x442200, "world::Action::destruct"), // of the class all actions come from
    method<&delete_action<kDeath>>(0x535030, "world::DeathAction::destroy"),
    function<&create<kReload, ReloadAction>>(0x4d3ed0, "world::ReloadAction::create"),
    method<&construct<kReload, ReloadAction>>(0x535db0, "world::ReloadAction::construct"),
    method<&delete_action<kReload>>(0x535fd0, "world::ReloadAction::destroy"),
    function<&create<kFlyOnSpline, FlyOnSplineAction>>(0x4d4030, "world::FlyOnSplineAction::create"),
    method<&construct<kFlyOnSpline, FlyOnSplineAction>>(0x52da80, "world::FlyOnSplineAction::construct"),
    method<&delete_action<kFlyOnSpline>>(0x52e450, "world::FlyOnSplineAction::destroy"),
    function<&create<kFlyOnSplineVReg, FlyOnSplineVRegAction>>(0x4d4050, "world::FlyOnSplineVRegAction::create"),
    method<&construct<kFlyOnSplineVReg, FlyOnSplineVRegAction>>(0x52e480, "world::FlyOnSplineVRegAction::construct"),
    method<&delete_action<kFlyOnSplineVReg>>(0x52ec30, "world::FlyOnSplineVRegAction::destroy"),
    method<&construct<kFlyVertical, FlyVerticalAction>>(0x52ec90, "world::FlyVerticalAction::construct"),
    function<&create<kFlyDown, FlyVerticalAction>>(0x4d4220, "world::FlyDownAction::create"),
    method<&delete_action<kFlyDown>>(0x4d4250, "world::FlyDownAction::destroy"),
    function<&create<kFlyWaypoints, FlyWaypointsAction>>(0x4d42e0, "world::FlyWaypointsAction::create"),
    method<&construct<kFlyWaypoints, FlyWaypointsAction>>(0x536940, "world::FlyWaypointsAction::construct"),
    method<&delete_action<kFlyWaypoints>>(0x536e50, "world::FlyWaypointsAction::destroy"),
    function<&create<kPatrol, PatrolAction>>(0x4d4130, "world::PatrolAction::create"),
    method<&construct<kPatrol, PatrolAction>>(0x532a70, "world::PatrolAction::construct"),
    method<&delete_action<kPatrol>>(0x532fe0, "world::PatrolAction::destroy"),
    method<&construct<kMoveToPoint, MoveToPointAction>>(0x531290, "world::MoveToPointAction::construct"),
    method<&delete_move<kMoveToPoint>>(0x532a30, "world::MoveToPointAction::destroy"),
    method<&construct_walk>(0x536190, "world::WalkAction::construct"),
    method<&delete_action<kWalk>>(0x536820, "world::WalkAction::destroy"),
    function<&create<kIdle, IdleAction>>(0x4d5370, "world::IdleAction::create"),
    method<&delete_action<kIdle>>(0x4d5340, "world::IdleAction::destroy"),
};
constexpr port::Binding kPlay[] = {
    method<&AdvanceAction::start>(0x52ca40, "world::AdvanceAction::start"),
    method<&AdvanceAction::update>(0x52cab0, "world::AdvanceAction::update"),
    method<&AdvanceAction::end>(0x52cae0, "world::AdvanceAction::end"),
    method<&AmbushAction::start>(0x52cb80, "world::AmbushAction::start"),
    method<&AmbushAction::update>(0x52cc90, "world::AmbushAction::update"),
    method<&AmbushAction::end>(0x52cd40, "world::AmbushAction::end"),
    method<&SearchAction::start>(0x5339a0, "world::SearchAction::start"),
    method<&SearchAction::update>(0x533ab0, "world::SearchAction::update"),
    method<&clear_movers_at_end>(0x52da10, "world::clear_movers_at_end"),
    method<&BlockAction::show>(0x52ce60, "world::BlockAction::show"),
    method<&BlockAction::start>(0x52d0a0, "world::BlockAction::start"),
    method<&BlockAction::update>(0x52d140, "world::BlockAction::update"),
    method<&BlockAction::end>(0x52d1f0, "world::BlockAction::end"),
    method<&BlockAction::event>(0x52cf20, "world::BlockAction::event"),
    method<&CombatAdjustAction::start>(0x52d290, "world::CombatAdjustAction::start"),
    method<&CombatAdjustAction::update>(0x52d3a0, "world::CombatAdjustAction::update"),
    method<&CombatAdjustAction::event>(0x52d2c0, "world::CombatAdjustAction::event"),
    method<&CombatMoveAction::start>(0x52d4d0, "world::CombatMoveAction::start"),
    method<&CombatMoveAction::update>(0x52d540, "world::CombatMoveAction::update"),
    method<&CombatMoveAction::end>(0x52d670, "world::CombatMoveAction::end"),
    method<&CircleAction::start_left>(0x534a60, "world::CircleAction::start_left"),
    method<&CircleAction::start_right>(0x534bd0, "world::CircleAction::start_right"),
    method<&CircleAction::update_left>(0x534ab0, "world::CircleAction::update_left"),
    method<&CircleAction::update_right>(0x534c20, "world::CircleAction::update_right"),
    method<&CircleAction::event>(0x534cc0, "world::CircleAction::event"),
    method<&DelayAction::start>(0x52d740, "world::DelayAction::start"),
    method<&DelayAction::update>(0x52d760, "world::DelayAction::update"),
    method<&DelayAction::end>(0x52d710, "world::DelayAction::end"),
    method<&DespawnAction::start>(0x52d900, "world::DespawnAction::start"),
    method<&IdleAction::start>(0x4d5390, "world::IdleAction::start"),
    method<&IdleAction::update>(0x4d5420, "world::IdleAction::update"),
    method<&SpawnAction::start>(0x533ca0, "world::SpawnAction::start"),
    method<&SpawnAction::update>(0x533cf0, "world::SpawnAction::update"),
    method<&SpawnAction::end>(0x533dc0, "world::SpawnAction::end"),
    method<&ReloadAction::start>(0x535dd0, "world::ReloadAction::start"),
    method<&ReloadAction::update>(0x535df0, "world::ReloadAction::update"),
    method<&PlayAnimAction::start>(0x533060, "world::PlayAnimAction::start"),
    method<&PlayAnimAction::update>(0x5332b0, "world::PlayAnimAction::update"),
    method<&PlayAnimAction::end>(0x533020, "world::PlayAnimAction::end"),
    method<&PlayAnimAction::event>(0x533120, "world::PlayAnimAction::event"),
    method<&MagicAttackAction::start>(0x52f8b0, "world::MagicAttackAction::start"),
    method<&MagicAttackAction::update>(0x52f790, "world::MagicAttackAction::update"),
    method<&MagicAttackAction::end>(0x52f810, "world::MagicAttackAction::end"),
    method<&MagicAttackAction::event>(0x52f840, "world::MagicAttackAction::event"),
    method<&RangedAttackAction::update>(0x533690, "world::RangedAttackAction::update"),
    method<&TeleportAction::leave>(0x534610, "world::TeleportAction::leave"),
    method<&TeleportAction::arrive>(0x534730, "world::TeleportAction::arrive"),
    method<&TeleportAction::start>(0x534820, "world::TeleportAction::start"),
    method<&TeleportAction::update>(0x534920, "world::TeleportAction::update"),
    method<&TeleportAction::end>(0x5349a0, "world::TeleportAction::end"),
    method<&TeleportAction::event>(0x5348a0, "world::TeleportAction::event"),
    method<&TakeDamageAction::show>(0x533ea0, "world::TakeDamageAction::show"),
    method<&TakeDamageAction::start>(0x5341d0, "world::TakeDamageAction::start"),
    method<&TakeDamageAction::update>(0x5344b0, "world::TakeDamageAction::update"),
    method<&TakeDamageAction::end>(0x5342e0, "world::TakeDamageAction::end"),
    method<&TakeDamageAction::event>(0x534400, "world::TakeDamageAction::event"),
    function<&create<kRagdollDeath, RagdollDeathAction>>(0x4d3e50, "world::RagdollDeathAction::create"),
    method<&construct<kRagdollDeath, RagdollDeathAction>>(0x5358a0, "world::RagdollDeathAction::construct"),
    method<&delete_action<kRagdollDeath>>(0x535d80, "world::RagdollDeathAction::destroy"),
    method<&RagdollDeathAction::start>(0x5358c0, "world::RagdollDeathAction::start"),
    method<&RagdollDeathAction::update>(0x535970, "world::RagdollDeathAction::update"),
    method<&DeathAction::start>(0x534f70, "world::DeathAction::start"),
    method<&DeathAction::update>(0x534e30, "world::DeathAction::update"),
};
constexpr port::Binding kAttack[] = {
    method<&RangedAttackAction::start>(0x5335f0, "world::RangedAttackAction::start"),
    // RangedAttackAction::end is the same code as CombatMoveAction::end, bound above.
    method<&RangedAttackAction::event>(0x5338a0, "world::RangedAttackAction::event"),
    method<&MeleeAttackAction::start>(0x52fc40, "world::MeleeAttackAction::start"),
    method<&MeleeAttackAction::update>(0x5303b0, "world::MeleeAttackAction::update"),
    method<&MeleeAttackAction::end>(0x52fb80, "world::MeleeAttackAction::end"),
    method<&MeleeAttackAction::event>(0x52fd00, "world::MeleeAttackAction::event"),
    method<&MeleeAttackAction::may_hit>(0x52fb30, "world::MeleeAttackAction::may_hit"),
    method<&MeleeAttackAction::has_hit>(0x52fa70, "world::MeleeAttackAction::has_hit"),
    method<&end_event>(0x468fe0, "world::end_event"),
};
constexpr port::Binding kMoving[] = {
    function<&follow_target>(0x531320, "world::follow_target"),
    function<&cut_corner>(0x531ba0, "world::cut_corner"),
    method<&WalkAction::start>(0x5361f0, "world::WalkAction::start"),
    method<&WalkAction::update>(0x536260, "world::WalkAction::update"),
    method<&WalkAction::end>(0x536170, "world::WalkAction::end"),
    method<&MoveToPointAction::set_from>(0x531660, "world::MoveToPointAction::set_from"),
    method<&MoveToPointAction::next_is_straight>(0x5317d0, "world::MoveToPointAction::next_is_straight"),
    method<&MoveToPointAction::start>(0x531ab0, "world::MoveToPointAction::start"),
    method<&MoveToPointAction::update>(0x5320c0, "world::MoveToPointAction::update"),
    method<&MoveToPointAction::end>(0x531770, "world::MoveToPointAction::end"),
    method<&MoveToPointAction::event>(0x531900, "world::MoveToPointAction::event"),
    method<&PatrolAction::start>(0x532ac0, "world::PatrolAction::start"),
    method<&PatrolAction::update>(0x532c30, "world::PatrolAction::update"),
    method<&FlyVerticalAction::start>(0x52eca0, "world::FlyVerticalAction::start"),
    method<&FlyVerticalAction::update>(0x52edb0, "world::FlyVerticalAction::update"),
    method<&FlyVerticalAction::end>(0x52ec60, "world::FlyVerticalAction::end"),
    method<&FlyOnSplineAction::start>(0x52dac0, "world::FlyOnSplineAction::start"),
    method<&FlyOnSplineAction::update>(0x52dc20, "world::FlyOnSplineAction::update"),
    method<&fly_on_spline_end>(0x52ebe0, "world::fly_on_spline_end"),
    method<&FlyOnSplineVRegAction::start>(0x52e4c0, "world::FlyOnSplineVRegAction::start"),
    method<&FlyOnSplineVRegAction::update>(0x52e630, "world::FlyOnSplineVRegAction::update"),
    function<&can_fly>(0x536870, "world::can_fly"),
    method<&FlyWaypointsAction::update>(0x536990, "world::FlyWaypointsAction::update"),
};
} // namespace
Action* new_move_to_point() { return create<kMoveToPoint, MoveToPointAction>(); }
std::vector<std::span<const port::Binding>> action_bindings() { return {kClasses, kPlay, kAttack, kMoving}; }
} // namespace xmn::world
