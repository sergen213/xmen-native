// Behaviours of the artificial intelligence: their classes in the original program, and the functions that take the place of its own.
#include "world/behavior_tree.h"
#include "world/behaviors.h"
#include "world/bindings.h"

namespace xmn::world {
namespace {
using port::function;
using port::method;

struct Preset { uint32_t offset, value; };
struct BehaviorClass {
    addr pool, table;
    const char* name;                                      // in the tree files
    uint32_t distance_kind;
    Preset presets[7];                                     // offset 0: none
};
template <const BehaviorClass& C> Behavior* construct_behavior(Behavior* b) {
    static constexpr uint32_t name = zge::name_hash(0, C.name);
    *b = {};
    b->table = C.table;
    b->name = name;
    b->distance_kind = C.distance_kind;
    for (const Preset& p : C.presets) if (p.offset) guest::ref<uint32_t>(guest::to_guest(b) + p.offset) = p.value;
    return b;
}
template <const BehaviorClass& C> Behavior* new_behavior() { return construct_behavior<C>(static_cast<Behavior*>(take(guest::ref<Pool>(C.pool)))); }
// What a behaviour keeps in the tree of its owner. The bigger kinds end with whether the message has come.
template <addr PoolAt, addr Table, bool HasMessage> BehaviorRecord* new_record() {
    auto* const r = static_cast<BehaviorRecord*>(take(guest::ref<Pool>(PoolAt)));
    if (!r) return nullptr;
    r->active_time = r->has_random_active_time = r->random_max = r->random_min = r->delay = 0;
    r->active_for = r->countdown = -1;
    if constexpr (HasMessage) r->message_received = 0;
    r->table = Table;
    return r;
}
template <addr PoolAt> BehaviorRecord* free_record(BehaviorRecord* r, uint32_t free) {
    r->table = 0x7ad75c;
    if (free & 1) give(guest::ref<Pool>(PoolAt), r);
    return r;
}
void reset_teleport_attack(Behavior* b) {
    behavior_reset(b);
    guest::ref<uint32_t>(guest::to_guest(b) + 0x48) = guest::ref<uint32_t>(guest::to_guest(b) + 0x4c) = 0;
}
struct UseCounter { uint32_t unknown_00; Ptr<RunningBehaviors> behaviors; Ptr<AIEntity> owner; };
int count_use_of_node(const UseCounter* c, uint32_t, int32_t node) { // visitor
    count_use(c->behaviors.get(), c->owner.get(), node);
    return 1;
}
template <const BehaviorClass& C> Behavior* delete_behavior(Behavior* self, uint32_t free) {
    self->table = original::kBehaviorTable;
    self->record->active_for = -1;
    if (free & 1) give(guest::ref<Pool>(C.pool), self);
    return self;
}
constexpr BehaviorClass kActivationMessageImpulse{0x8cdb98, 0x7ad1f4, "ActivationMessageImpulse", 4, {}};
constexpr BehaviorClass kAdvanceBehavior{0x8cd2e0, 0x7bd5c4, "AdvanceBehavior", 4, {{0x34, 0}, {0x50, 1}}};
constexpr BehaviorClass kAdvanceToCoverBehavior{0x8cd304, 0x7bdef4, "AdvanceToCoverBehavior", 4, {{0x50, 0}, {0x54, 0}}};
constexpr BehaviorClass kAdvanceToMeleeBehavior{0x8cd568, 0x7bdf4c, "AdvanceToMeleeBehavior", 4, {}};
constexpr BehaviorClass kAmbushBehavior{0x8cd298, 0x7bdf94, "AmbushBehavior", 4, {{0x34, 0}}};
constexpr BehaviorClass kAttackBehavior{0x8cd2bc, 0x7be00c, "AttackBehavior", 4, {}};
constexpr BehaviorClass kAttackObjectBehavior{0x8cd274, 0x7be054, "AttackObjectBehavior", 4, {}};
constexpr BehaviorClass kBlockingBehavior{0x8cd814, 0x7be09c, "BlockingBehavior", 0, {{0x34, 0}}};
constexpr BehaviorClass kBlockingParentBehavior{0x8cd7f0, 0x7be0e4, "BlockingParentBehavior", 4, {}};
constexpr BehaviorClass kCheckVarRoutingImpulse{0x8cdcb8, 0x7adbf4, "CheckVarRoutingImpulse", 4, {}};
constexpr BehaviorClass kCircleBehavior{0x8cd4b4, 0x7be12c, "CircleBehavior", 4, {{0x34, std::bit_cast<uint32_t>(100.0f)}, {0x38, 0}}};
constexpr BehaviorClass kClearMaskBitImpulse{0x8cdd24, 0x7ad434, "ClearMaskBitImpulse", 4, {}};
constexpr BehaviorClass kColossusUpdateImpulse{0x8cda9c, 0x7ad11c, "ColossusUpdateImpulse", 4, {}};
constexpr BehaviorClass kCombatAdjustBehavior{0x8cd520, 0x7be174, "CombatAdjustBehavior", 4, {}};
constexpr BehaviorClass kCombatBehavior{0x8cd370, 0x7be1c4, "CombatBehavior", 4, {}};
constexpr BehaviorClass kFlyUpBehavior{0x8cd7a8, 0x7be39c, "FlyUpBehavior", 4, {}};
constexpr BehaviorClass kMeleeContinuousBehavior{0x8cd490, 0x7be594, "MeleeAttackContinuousBehavior", 3, {{0x34, std::bit_cast<uint32_t>(100.0f)}}};
constexpr BehaviorClass kSetDirectorSetImpulse{0x8cdb50, 0x7ad1ac, "SetDirectorSetImpulse", 4, {}};
constexpr BehaviorClass kCombatMoveBehavior{0x8cb4d4, 0x7ad0d4, "CombatMoveBehavior", 4, {}};
constexpr BehaviorClass kCreateVFXImpulse{0x8cddd8, 0x7ad59c, "CreateVFX", 4, {}};
constexpr BehaviorClass kDeactivationMessageImpulse{0x8cdbbc, 0x7ad23c, "DeactivationMessageImpulse", 4, {}};
constexpr BehaviorClass kDebugImpulse{0x8cdae4, 0x7ad164, "DebugImpulse", 4, {}};
constexpr BehaviorClass kDelayedRoutingImpulse{0x8cdc94, 0x7adbac, "DelayedRoutingImpulse", 4, {}};
constexpr BehaviorClass kDespawnBehavior{0x8cd760, 0x7be20c, "DespawnBehavior", 4, {}};
constexpr BehaviorClass kEvadeBehavior{0x8cd640, 0x7be254, "EvadeBehavior", 1, {}};
constexpr BehaviorClass kEvadeStateTurnOffImpulse{0x8cdc04, 0x7ad2cc, "EvadeStateTurnOffImpulse", 4, {}};
constexpr BehaviorClass kFireFromCoverBehavior{0x8cd3b8, 0x7be2b4, "FireFromCoverBehavior", 4, {{0x34, 0}, {0x38, 0}, {0x3c, 0}}};
constexpr BehaviorClass kFleeBehavior{0x8cd61c, 0x7be30c, "FleeBehavior", 4, {}};
constexpr BehaviorClass kFlyBehavior{0x8cd5b0, 0x7ad88c, "FlySplineBehavior", 4, {}};
constexpr BehaviorClass kFlyDownBehavior{0x8cd784, 0x7be354, "FlyDownBehavior", 4, {}};
constexpr BehaviorClass kFlyVRegBehavior{0x8cd5d4, 0x7ad8d4, "FlySplineVRegBehavior", 4, {}};
constexpr BehaviorClass kGuardPointBehavior{0x8cd838, 0x7ad9b4, "GuardPointBehavior", 4, {{0x50, 0}}};
constexpr BehaviorClass kIdleBehavior{0x8cd22c, 0x7be47c, "IdleBehavior", 4, {}};
constexpr BehaviorClass kJumpToBehavior{0x8cd73c, 0x7ad96c, "JumpToBehavior", 4, {{0x50, 0}}};
constexpr BehaviorClass kMagicAttackBehavior{0x8cd880, 0x7ad08c, "MagicAttack", 4, {}};
constexpr BehaviorClass kMeleeAttackBehavior{0x8cd3dc, 0x7be504, "MeleeAttackBehavior", 4, {{0x34, 0}}};
constexpr BehaviorClass kMeleeAttackBlockBreakerBehavior{0x8cd448, 0x7be54c, "MeleeAttackBlockBreakerBehavior", 4, {{0x34, std::bit_cast<uint32_t>(100.0f)}, {0x38, 0}}};
constexpr BehaviorClass kMeleeAttackCounterBehavior{0x8cd424, 0x7be5dc, "MeleeAttackCounterBehavior", 3, {{0x34, std::bit_cast<uint32_t>(100.0f)}, {0x38, 0}, {0x3c, 0}, {0x40, 0}}};
constexpr BehaviorClass kMeleeAttackHeavyBehavior{0x8cd46c, 0x7be624, "MeleeAttackHeavyBehavior", 3, {{0x34, std::bit_cast<uint32_t>(30.0f)}, {0x38, 0}}};
constexpr BehaviorClass kMeleeAttackQuickBehavior{0x8cd400, 0x7be66c, "MeleeAttackQuickBehavior", 3, {{0x34, std::bit_cast<uint32_t>(60.0f)}, {0x38, 0}}};
constexpr BehaviorClass kMeleeBackoutBehavior{0x8cd544, 0x7be6b4, "MeleeBackoutBehavior", 4, {}};
constexpr BehaviorClass kMessageActivatedImpulse{0x8cdb74, 0x7adb1c, "MessageActivatedImpulse", 4, {}};
constexpr BehaviorClass kMoveToStartBehavior{0x8cd4fc, 0x7be6fc, "MoveToStartBehavior", 4, {}};
constexpr BehaviorClass kMultiManCreatePhantoms{0x8cdc4c, 0x7ad314, "MultiManCreatePhantomsImpulse", 4, {}};
constexpr BehaviorClass kNonCombatBehavior{0x8cd58c, 0x7ad7fc, "NonCombatBehavior", 4, {}};
constexpr BehaviorClass kPaceBehavior{0x8cd4d8, 0x7be744, "PaceBehavior", 4, {{0x38, 0}, {0x3c, 1}}};
constexpr BehaviorClass kPatrolBehavior{0x8cb4d4, 0x7ad844, "PatrolBehavior", 4, {}};
constexpr BehaviorClass kPlayAnimBehavior{0x8cd250, 0x7be78c, "PlayAnimBehavior", 4, {{0x50, 0}}};
constexpr BehaviorClass kRangeAttackBehavior{0x8cd394, 0x7be7d4, "RangeAttackBehavior", 4, {{0x34, 0}, {0x38, 0}}};
constexpr BehaviorClass kResetTimesPlayedImpulse{0x8cdd6c, 0x7ad4c4, "ResetTimesPlayedImpulse", 4, {}};
constexpr BehaviorClass kSearchBehavior{0x8cd34c, 0x7be81c, "SearchBehavior", 4, {{0x34, 0}}};
constexpr BehaviorClass kSendScriptMessageImpulse{0x8cddb4, 0x7ad554, "SendScriptMessageImpulse", 4, {}};
constexpr BehaviorClass kSetMaskBitImpulse{0x8cdd00, 0x7ad3ec, "SetMaskBitImpulse", 4, {}};
constexpr BehaviorClass kSetMoveToPointImpulse{0x8cdd48, 0x7ad47c, "SetMoveToPointImpulse", 4, {}};
constexpr BehaviorClass kSetVarImpulse{0x8cdcdc, 0x7ad3a4, "SetVarImpulse", 4, {}};
constexpr BehaviorClass kSimpleRoutingImpulse{0x8cda78, 0x7adc74, "SimpleRoutingImpulse", 4, {}};
constexpr BehaviorClass kStateBehavior{0x8cd85c, 0x7ad9fc, "StateBehavior", 4, {}};
constexpr BehaviorClass kStateChangeImpulse{0x8cdc70, 0x7ad35c, "StateChangeImpulse", 4, {}};
constexpr BehaviorClass kSurvivalBehavior{0x8cd5f8, 0x7be8bc, "SurvivalBehavior", 4, {}};
constexpr BehaviorClass kTeleportAttackBehavior{0x8cd6f4, 0x7ad91c, "TeleportAttackBehavior", 3, {{0x34, 0}, {0x38, 0}, {0x3c, std::bit_cast<uint32_t>(-1.0f)}, {0x40, std::bit_cast<uint32_t>(-1.0f)}, {0x44, uint32_t(Task::Teleport)}, {0x48, 0}, {0x4c, 0}}};
constexpr BehaviorClass kTeleportEvadeBehavior{0x8cd718, 0x7be904, "TeleportEvadeBehavior", 1, {{0x34, 0}, {0x38, 0}, {0x3c, std::bit_cast<uint32_t>(-1.0f)}, {0x40, std::bit_cast<uint32_t>(-1.0f)}, {0x44, uint32_t(Task::TeleportEvade)}}};
constexpr BehaviorClass kTeleportMoveBehavior{0x8cd6d0, 0x7be954, "TeleportMoveBehavior", 4, {{0x34, 0}, {0x38, 0}, {0x3c, std::bit_cast<uint32_t>(-1.0f)}, {0x40, std::bit_cast<uint32_t>(-1.0f)}, {0x44, uint32_t(Task::Teleport)}}};
constexpr BehaviorClass kVortexBehavior{0x8cd7cc, 0x7be9a4, "VortexBehavior", 4, {{0x38, 0}}};

constexpr port::Binding kClasses[] = {
    method<&delete_behavior<kVortexBehavior>>(0x54a130, "world::VortexBehavior::destroy"),
    function<&new_behavior<kVortexBehavior>>(0x54a170, "world::VortexBehavior::create"),
    method<&delete_behavior<kActivationMessageImpulse>>(0x4d50c0, "world::ActivationMessageImpulse::destroy"),
    function<&new_behavior<kActivationMessageImpulse>>(0x4d3ad0, "world::ActivationMessageImpulse::create"),
    method<&delete_behavior<kAdvanceBehavior>>(0x5412e0, "world::AdvanceBehavior::destroy"),
    function<&new_behavior<kAdvanceBehavior>>(0x541280, "world::AdvanceBehavior::create"),
    method<&delete_behavior<kAdvanceToCoverBehavior>>(0x541320, "world::AdvanceToCoverBehavior::destroy"),
    function<&new_behavior<kAdvanceToCoverBehavior>>(0x541820, "world::AdvanceToCoverBehavior::create"),
    method<&delete_behavior<kAdvanceToMeleeBehavior>>(0x541970, "world::AdvanceToMeleeBehavior::destroy"),
    function<&new_behavior<kAdvanceToMeleeBehavior>>(0x541a10, "world::AdvanceToMeleeBehavior::create"),
    method<&delete_behavior<kAmbushBehavior>>(0x541b10, "world::AmbushBehavior::destroy"),
    function<&new_behavior<kAmbushBehavior>>(0x541dd0, "world::AmbushBehavior::create"),
    method<&delete_behavior<kAttackBehavior>>(0x541f40, "world::AttackBehavior::destroy"),
    function<&new_behavior<kAttackBehavior>>(0x541fa0, "world::AttackBehavior::create"),
    method<&delete_behavior<kAttackObjectBehavior>>(0x542070, "world::AttackObjectBehavior::destroy"),
    function<&new_behavior<kAttackObjectBehavior>>(0x5420e0, "world::AttackObjectBehavior::create"),
    method<&delete_behavior<kBlockingBehavior>>(0x5421c0, "world::BlockingBehavior::destroy"),
    function<&new_behavior<kBlockingBehavior>>(0x5422b0, "world::BlockingBehavior::create"),
    method<&delete_behavior<kBlockingParentBehavior>>(0x5423a0, "world::BlockingParentBehavior::destroy"),
    function<&new_behavior<kBlockingParentBehavior>>(0x542490, "world::BlockingParentBehavior::create"),
    method<&delete_behavior<kCheckVarRoutingImpulse>>(0x4d5860, "world::CheckVarRoutingImpulse::destroy"),
    function<&new_behavior<kCheckVarRoutingImpulse>>(0x4d5200, "world::CheckVarRoutingImpulse::create"),
    method<&delete_behavior<kCircleBehavior>>(0x542800, "world::CircleBehavior::destroy"),
    function<&new_behavior<kCircleBehavior>>(0x5427b0, "world::CircleBehavior::create"),
    method<&delete_behavior<kClearMaskBitImpulse>>(0x4d5280, "world::ClearMaskBitImpulse::destroy"),
    function<&new_behavior<kClearMaskBitImpulse>>(0x4d3cd0, "world::ClearMaskBitImpulse::create"),
    method<&delete_behavior<kColossusUpdateImpulse>>(0x4d4f60, "world::ColossusUpdateImpulse::destroy"),
    function<&new_behavior<kColossusUpdateImpulse>>(0x4d3a10, "world::ColossusUpdateImpulse::create"),
    method<&delete_behavior<kCombatAdjustBehavior>>(0x542960, "world::CombatAdjustBehavior::destroy"),
    function<&new_behavior<kCombatAdjustBehavior>>(0x542a00, "world::CombatAdjustBehavior::create"),
    method<&delete_behavior<kCombatBehavior>>(0x542b30, "world::CombatBehavior::destroy"),
    function<&new_behavior<kCombatBehavior>>(0x542bc0, "world::CombatBehavior::create"),
    method<&delete_behavior<kCombatMoveBehavior>>(0x4d4c70, "world::CombatMoveBehavior::destroy"),
    function<&new_behavior<kCombatMoveBehavior>>(0x4d39d0, "world::CombatMoveBehavior::create"),
    function<&new_behavior<kFlyUpBehavior>>(0x544200, "world::FlyUpBehavior::create"),
    method<&delete_behavior<kFlyUpBehavior>>(0x544170, "world::FlyUpBehavior::destroy"),
    function<&new_behavior<kMeleeContinuousBehavior>>(0x547270, "world::MeleeAttackContinuousBehavior::create"),
    method<&delete_behavior<kMeleeContinuousBehavior>>(0x5472c0, "world::MeleeAttackContinuousBehavior::destroy"),
    function<&new_behavior<kSetDirectorSetImpulse>>(0x4d3a90, "world::SetDirectorSetImpulse::create"),
    method<&delete_behavior<kSetDirectorSetImpulse>>(0x4d5060, "world::SetDirectorSetImpulse::destroy"),
    method<&delete_behavior<kCreateVFXImpulse>>(0x4d5320, "world::CreateVFXImpulse::destroy"),
    function<&new_behavior<kCreateVFXImpulse>>(0x4d3e10, "world::CreateVFXImpulse::create"),
    method<&delete_behavior<kDeactivationMessageImpulse>>(0x4d50e0, "world::DeactivationMessageImpulse::destroy"),
    function<&new_behavior<kDeactivationMessageImpulse>>(0x4d3b10, "world::DeactivationMessageImpulse::create"),
    method<&delete_behavior<kDebugImpulse>>(0x4d4fc0, "world::DebugImpulse::destroy"),
    function<&new_behavior<kDebugImpulse>>(0x4d3a50, "world::DebugImpulse::create"),
    method<&delete_behavior<kDelayedRoutingImpulse>>(0x4d5840, "world::DelayedRoutingImpulse::destroy"),
    function<&new_behavior<kDelayedRoutingImpulse>>(0x4d51c0, "world::DelayedRoutingImpulse::create"),
    method<&delete_behavior<kDespawnBehavior>>(0x5433f0, "world::DespawnBehavior::destroy"),
    function<&new_behavior<kDespawnBehavior>>(0x543450, "world::DespawnBehavior::create"),
    method<&delete_behavior<kEvadeBehavior>>(0x543490, "world::EvadeBehavior::destroy"),
    function<&new_behavior<kEvadeBehavior>>(0x5434e0, "world::EvadeBehavior::create"),
    method<&delete_behavior<kEvadeStateTurnOffImpulse>>(0x4d5120, "world::EvadeStateTurnOffImpulse::destroy"),
    function<&new_behavior<kEvadeStateTurnOffImpulse>>(0x4d3b90, "world::EvadeStateTurnOffImpulse::create"),
    method<&delete_behavior<kFireFromCoverBehavior>>(0x543680, "world::FireFromCoverBehavior::destroy"),
    function<&new_behavior<kFireFromCoverBehavior>>(0x5438c0, "world::FireFromCoverBehavior::create"),
    method<&delete_behavior<kFleeBehavior>>(0x543a40, "world::FleeBehavior::destroy"),
    function<&new_behavior<kFleeBehavior>>(0x543b40, "world::FleeBehavior::create"),
    method<&delete_behavior<kFlyBehavior>>(0x4d4cd0, "world::FlyBehavior::destroy"),
    function<&new_behavior<kFlyBehavior>>(0x4d4c90, "world::FlyBehavior::create"),
    method<&delete_behavior<kFlyDownBehavior>>(0x543f70, "world::FlyDownBehavior::destroy"),
    function<&new_behavior<kFlyDownBehavior>>(0x544040, "world::FlyDownBehavior::create"),
    method<&delete_behavior<kFlyVRegBehavior>>(0x4d4d30, "world::FlyVRegBehavior::destroy"),
    function<&new_behavior<kFlyVRegBehavior>>(0x4d4cf0, "world::FlyVRegBehavior::create"),
    method<&delete_behavior<kGuardPointBehavior>>(0x4d4e90, "world::GuardPointBehavior::destroy"),
    function<&new_behavior<kGuardPointBehavior>>(0x4d4e50, "world::GuardPointBehavior::create"),
    method<&delete_behavior<kIdleBehavior>>(0x5450b0, "world::IdleBehavior::destroy"),
    function<&new_behavior<kIdleBehavior>>(0x5450d0, "world::IdleBehavior::create"),
    method<&delete_behavior<kJumpToBehavior>>(0x4d4e30, "world::JumpToBehavior::destroy"),
    function<&new_behavior<kJumpToBehavior>>(0x4d4df0, "world::JumpToBehavior::create"),
    method<&delete_behavior<kMagicAttackBehavior>>(0x4d4f10, "world::MagicAttackBehavior::destroy"),
    function<&new_behavior<kMagicAttackBehavior>>(0x4d3990, "world::MagicAttackBehavior::create"),
    method<&delete_behavior<kMeleeAttackBehavior>>(0x546e90, "world::MeleeAttackBehavior::destroy"),
    function<&new_behavior<kMeleeAttackBehavior>>(0x546f00, "world::MeleeAttackBehavior::create"),
    method<&delete_behavior<kMeleeAttackBlockBreakerBehavior>>(0x547180, "world::MeleeAttackBlockBreakerBehavior::destroy"),
    function<&new_behavior<kMeleeAttackBlockBreakerBehavior>>(0x547130, "world::MeleeAttackBlockBreakerBehavior::create"),
    method<&delete_behavior<kMeleeAttackCounterBehavior>>(0x5474e0, "world::MeleeAttackCounterBehavior::destroy"),
    function<&new_behavior<kMeleeAttackCounterBehavior>>(0x5474c0, "world::MeleeAttackCounterBehavior::create"),
    method<&delete_behavior<kMeleeAttackHeavyBehavior>>(0x547690, "world::MeleeAttackHeavyBehavior::destroy"),
    function<&new_behavior<kMeleeAttackHeavyBehavior>>(0x547670, "world::MeleeAttackHeavyBehavior::create"),
    method<&delete_behavior<kMeleeAttackQuickBehavior>>(0x547890, "world::MeleeAttackQuickBehavior::destroy"),
    function<&new_behavior<kMeleeAttackQuickBehavior>>(0x547870, "world::MeleeAttackQuickBehavior::create"),
    method<&delete_behavior<kMeleeBackoutBehavior>>(0x547970, "world::MeleeBackoutBehavior::destroy"),
    function<&new_behavior<kMeleeBackoutBehavior>>(0x547a20, "world::MeleeBackoutBehavior::create"),
    method<&delete_behavior<kMessageActivatedImpulse>>(0x4d5800, "world::MessageActivatedImpulse::destroy"),
    function<&new_behavior<kMessageActivatedImpulse>>(0x4d5080, "world::MessageActivatedImpulse::create"),
    method<&delete_behavior<kMoveToStartBehavior>>(0x547b10, "world::MoveToStartBehavior::destroy"),
    function<&new_behavior<kMoveToStartBehavior>>(0x547c10, "world::MoveToStartBehavior::create"),
    method<&delete_behavior<kMultiManCreatePhantoms>>(0x4d5180, "world::MultiManCreatePhantoms::destroy"),
    function<&new_behavior<kMultiManCreatePhantoms>>(0x4d3bd0, "world::MultiManCreatePhantoms::create"),
    method<&delete_behavior<kNonCombatBehavior>>(0x4d4c10, "world::NonCombatBehavior::destroy"),
    function<&new_behavior<kNonCombatBehavior>>(0x4d4bd0, "world::NonCombatBehavior::create"),
    method<&delete_behavior<kPaceBehavior>>(0x547d60, "world::PaceBehavior::destroy"),
    function<&new_behavior<kPaceBehavior>>(0x547fc0, "world::PaceBehavior::create"),
    function<&new_behavior<kPatrolBehavior>>(0x4d4c30, "world::PatrolBehavior::create"),
    method<&delete_behavior<kPlayAnimBehavior>>(0x5483f0, "world::PlayAnimBehavior::destroy"),
    function<&new_behavior<kPlayAnimBehavior>>(0x548440, "world::PlayAnimBehavior::create"),
    method<&delete_behavior<kRangeAttackBehavior>>(0x548640, "world::RangeAttackBehavior::destroy"),
    function<&new_behavior<kRangeAttackBehavior>>(0x5488a0, "world::RangeAttackBehavior::create"),
    method<&delete_behavior<kResetTimesPlayedImpulse>>(0x4d52c0, "world::ResetTimesPlayedImpulse::destroy"),
    function<&new_behavior<kResetTimesPlayedImpulse>>(0x4d3d50, "world::ResetTimesPlayedImpulse::create"),
    method<&delete_behavior<kSearchBehavior>>(0x5489b0, "world::SearchBehavior::destroy"),
    function<&new_behavior<kSearchBehavior>>(0x548a60, "world::SearchBehavior::create"),
    method<&delete_behavior<kSendScriptMessageImpulse>>(0x4d5300, "world::SendScriptMessageImpulse::destroy"),
    function<&new_behavior<kSendScriptMessageImpulse>>(0x4d3dd0, "world::SendScriptMessageImpulse::create"),
    method<&delete_behavior<kSetMaskBitImpulse>>(0x4d5260, "world::SetMaskBitImpulse::destroy"),
    function<&new_behavior<kSetMaskBitImpulse>>(0x4d3c90, "world::SetMaskBitImpulse::create"),
    method<&delete_behavior<kSetMoveToPointImpulse>>(0x4d52a0, "world::SetMoveToPointImpulse::destroy"),
    function<&new_behavior<kSetMoveToPointImpulse>>(0x4d3d10, "world::SetMoveToPointImpulse::create"),
    method<&delete_behavior<kSetVarImpulse>>(0x4d5240, "world::SetVarImpulse::destroy"),
    function<&new_behavior<kSetVarImpulse>>(0x4d3c50, "world::SetVarImpulse::create"),
    method<&delete_behavior<kSimpleRoutingImpulse>>(0x4d5780, "world::SimpleRoutingImpulse::destroy"),
    function<&new_behavior<kSimpleRoutingImpulse>>(0x4d5740, "world::SimpleRoutingImpulse::create"),
    method<&delete_behavior<kStateBehavior>>(0x4d4ef0, "world::StateBehavior::destroy"),
    function<&new_behavior<kStateBehavior>>(0x4d4eb0, "world::StateBehavior::create"),
    method<&delete_behavior<kStateChangeImpulse>>(0x4d51a0, "world::StateChangeImpulse::destroy"),
    function<&new_behavior<kStateChangeImpulse>>(0x4d3c10, "world::StateChangeImpulse::create"),
    method<&delete_behavior<kSurvivalBehavior>>(0x5491b0, "world::SurvivalBehavior::destroy"),
    function<&new_behavior<kSurvivalBehavior>>(0x549200, "world::SurvivalBehavior::create"),
    method<&count_times>(0x4d4790, "world::count_times"),
    function<&new_record<0x8cb5b8, 0x7ad75c, false>>(0x4d4810, "world::new_record"),
    function<&new_record<0x8cb5dc, 0x7ad768, true>>(0x4d4870, "world::new_circle_record"),
    function<&new_record<0x8cb6b4, 0x7ad7a4, true>>(0x4d4a50, "world::new_message_record"),
    method<&free_record<0x8cb5b8>>(0x4d4850, "world::free_record"),
    method<&free_record<0x8cb5dc>>(0x4d56c0, "world::delete_circle_record"),
    method<&free_record<0x8cb6b4>>(0x4d5720, "world::delete_message_record"),
    method<&reset_teleport_attack>(0x4d4d50, "world::reset_teleport_attack"),
    function<&count_use_of_node>(0x4d4f30, "world::count_use_of_node"),
    method<&behavior_can_start>(0x4d4f50, "world::impulse_can_start"),
    method<&delete_behavior<kTeleportAttackBehavior>>(0x4d4dd0, "world::TeleportAttackBehavior::destroy"),
    function<&new_behavior<kTeleportAttackBehavior>>(0x4d4d80, "world::TeleportAttackBehavior::create"),
    method<&delete_behavior<kTeleportEvadeBehavior>>(0x5497a0, "world::TeleportEvadeBehavior::destroy"),
    method<&construct_behavior<kTeleportEvadeBehavior>>(0x549730, "world::TeleportEvadeBehavior::construct"),
    function<&new_behavior<kTeleportEvadeBehavior>>(0x4d3970, "world::TeleportEvadeBehavior::create"),
    method<&delete_behavior<kTeleportMoveBehavior>>(0x5498c0, "world::TeleportMoveBehavior::destroy"),
    method<&construct_behavior<kTeleportMoveBehavior>>(0x549880, "world::TeleportMoveBehavior::construct"),
    function<&new_behavior<kTeleportMoveBehavior>>(0x4d3950, "world::TeleportMoveBehavior::create"),
};
TargetInfo* sight(AIEntity* entity) { return entity->sight(); }
constexpr port::Binding kBase[] = {
    function<&range_allows>(0x51ad20, "world::range_allows"),
    function<&height_allows>(0x51adc0, "world::height_allows"),
    function<&team_allows>(0x51ae30, "world::team_allows"),
    function<&angle_allows>(0x51b220, "world::angle_allows"),
    function<&common_condition>(0x51b350, "world::common_condition"),
    function<&rested_condition>(0x51b470, "world::rested_condition"),
    function<&within_active_time>(0x51aea0, "world::within_active_time"),
    function<&not_long_active>(0x542c00, "world::not_long_active"),
    function<&no_delay>(0x51af40, "world::no_delay"),
    method<&choose_active_time>(0x51acb0, "world::choose_active_time"),
    method<&team_has_place>(0x51abd0, "world::team_has_place"),
    method<&add_task>(0x50dcc0, "world::add_task"),
    method<&release_task>(0x4eec10, "world::release_task"),
    method<&sight>(0x51f3b0, "world::AIEntity::sight"),
    function<static_cast<addr (*)(AIEntity*, float, float, addr)>(&has_room)>(0x5424d0, "world::has_room"),
    method<&behavior_forget>(0x51ac40, "world::behavior_forget"),
    method<&behavior_reset>(0x51b420, "world::behavior_reset"),
    method<&behavior_can_start>(0x51af80, "world::behavior_can_start"),
    method<&behavior_running>(0x51afe0, "world::behavior_running"),
    method<&behavior_start>(0x51b3c0, "world::behavior_start"),
    method<&behavior_finish>(0x542300, "world::behavior_finish"),
    method<&behavior_restart_delay>(0x51b130, "world::behavior_restart_delay"),
    method<&behavior_message>(0x51ac90, "world::behavior_message"),
    method<&behavior_attack_has_room>(0x51b150, "world::behavior_attack_has_room"),
    method<&impulse_has_route>(0x51ac70, "world::impulse_has_route"),
};
void order_current(BehaviorTree* tree, Behavior* b) { tree->current = to_ptr(b); }
constexpr port::Binding kTree[] = {
    method<&behavior_set_active>(0x51b010, "world::behavior_set_active"),
    method<&behavior_prepare_record>(0x51b060, "world::behavior_prepare_record"),
    method<&update_tree>(0x51c3a0, "world::update_tree"),
    method<&reset_times>(0x51b4d0, "world::reset_times"),
    method<&construct_times>(0x51b530, "world::construct_times"),
    function<&read_times>(0x51b790, "world::read_times"),
    method<&times_of>(0x51b520, "world::times_of"),
    method<&copy_times>(0x51b580, "world::copy_times"),
    method<&update_times>(0x51b600, "world::update_times"),
    method<&find_record>(0x51b970, "world::find_record"),
    method<&construct_records>(0x51b990, "world::construct_records"),
    method<&add_record>(0x51b9e0, "world::add_record"),
    function<&delete_record>(0x51ba40, "world::delete_record"),
    function<&update_record>(0x51ba80, "world::update_record"),
    method<&destruct_records>(0x51bcd0, "world::destruct_records"),
    method<&update_records>(0x51bd10, "world::update_records"),
    method<&find_behavior_kind>(0x51bd30, "world::find_behavior_kind"),
    method<&add_behavior_kind>(0x51bd80, "world::add_behavior_kind"),
    method<&remove_behavior_kind>(0x51bdf0, "world::remove_behavior_kind"),
    method<&construct_registry>(0x51bec0, "world::construct_registry"),
    function<&behavior_registry>(0x51bef0, "world::behavior_registry"),
    method<&create_behavior>(0x51bf20, "world::create_behavior"),
    method<&ask_condition>(0x51bf70, "world::ask_condition"),
    method<&create_record>(0x51bfa0, "world::create_record"),
    function<&destruct_registry>(0x51bfc0, "world::destruct_registry"),
    method<&register_behavior>(0x51bff0, "world::register_behavior"),
    method<&unregister_behavior>(0x51c040, "world::unregister_behavior"),
    method<&order_current>(0x51c070, "world::order_current"),
    method<&construct_tree>(0x51c090, "world::construct_tree"),
    method<&has_masked>(0x51c1e0, "world::has_masked"),
    method<&set_behavior>(0x51c240, "world::set_behavior"),
    method<&clear_active>(0x51c260, "world::clear_active"),
    method<&destruct_tree>(0x51c2f0, "world::destruct_tree"),
    method<&tree_message>(0x51c620, "world::tree_message"),
    method<&contains_node>(0x51c7e0, "world::contains_node"),
    function<&mask_of_key>(0x51c850, "world::mask_of_key"),
    method<&open_nodes>(0x51c990, "world::open_nodes"),
    method<&node_with_key>(0x51c9d0, "world::node_with_key"),
    method<&settings_at>(0x51ca00, "world::settings_at"),
    method<&settings_with_key>(0x51ca20, "world::settings_with_key"),
    function<&behavior_library>(0x51ca60, "world::behavior_library"),
    method<&add_node>(0x51cab0, "world::add_node"),
    method<&mark_before_current>(0x51cb60, "world::mark_before_current"),
    method<&running_child>(0x51cc30, "world::running_child"),
    method<&finish_unused>(0x51cd10, "world::finish_unused"),
    method<&activate_chosen>(0x51cda0, "world::activate_chosen"),
    method<&create_for_node>(0x51ce60, "world::create_for_node"),
    method<&count_use>(0x51ceb0, "world::count_use"),
    method<&forget_uses>(0x51ced0, "world::forget_uses"),
    method<&create_all>(0x51cf00, "world::create_all"),
    method<&delete_all>(0x51cf90, "world::delete_all"),
    method<&destruct_nodes>(0x51cff0, "world::destruct_nodes"),
    method<&next_node>(0x51d060, "world::next_node"),
    method<&route>(0x51d410, "world::route"),
    method<&read_node>(0x51d510, "world::read_node"),
    method<&prepare_tree>(0x51e9c0, "world::prepare_tree"),
    method<&release_tree>(0x51ea30, "world::release_tree"),
    method<&behavior_with_key>(0x51ea40, "world::behavior_with_key"),
    method<&choose_behavior>(0x51eaf0, "world::choose_behavior"),
    method<&read_nodes>(0x51eed0, "world::read_nodes"),
    method<&construct_nodes>(0x51f080, "world::construct_nodes"),
    method<&behaviors_named>(0x51f200, "world::behaviors_named"),
};
constexpr port::Binding kMove[] = {
    method<&pace_walk>(0x548010, "world::pace_walk"),
    function<&sector_of>(0x52b9f0, "world::sector_of"),
    method<&target_sector>(0x5447b0, "world::target_sector"),
    method<&own_sector>(0x544840, "world::own_sector"),
    method<&place_in_sector>(0x5448a0, "world::place_in_sector"),
    method<&choose_guard_place>(0x5449e0, "world::choose_guard_place"),
    method<&advance_reset>(0x53f910, "world::advance_reset"),
    function<&advance_condition>(0x53f920, "world::advance_condition"),
    method<&advance_can_start>(0x53f950, "world::advance_can_start"),
    method<&advance_start>(0x541120, "world::advance_start"),
    method<&advance_update>(0x53fa20, "world::advance_update"),
    function<&advance_to_melee_condition>(0x541990, "world::advance_to_melee_condition"),
    method<&advance_to_melee_start>(0x541a50, "world::advance_to_melee_start"),
    method<&play_task_update>(0x547a00, "world::play_task_update"),
    function<&combat_adjust_condition>(0x542980, "world::combat_adjust_condition"),
    method<&combat_adjust_can_start>(0x5428e0, "world::combat_adjust_can_start"),
    method<&combat_adjust_start>(0x542a40, "world::combat_adjust_start"),
    method<&combat_move_can_start>(0x542c70, "world::combat_move_can_start"),
    method<&combat_move_running>(0x542c50, "world::combat_move_running"),
    method<&combat_move_start>(0x542d60, "world::combat_move_start"),
    function<&target_speed_factor>(0x52c0b0, "world::target_speed_factor"),
    function<&melee_backout_condition>(0x547990, "world::melee_backout_condition"),
    method<&melee_backout_start>(0x547a60, "world::melee_backout_start"),
    method<&circle_can_start>(0x5425f0, "world::circle_can_start"),
    method<&circle_start>(0x542820, "world::circle_start"),
    method<&pace_can_start>(0x547d80, "world::pace_can_start"),
    method<&pace_running>(0x547f90, "world::pace_running"),
    method<&pace_start>(0x5480b0, "world::pace_start"),
    method<&pace_update>(0x548220, "world::pace_update"),
    function<&flee_condition>(0x543a60, "world::flee_condition"),
    method<&flee_can_start>(0x543a80, "world::flee_can_start"),
    method<&flee_start>(0x543b80, "world::flee_start"),
    function<&fly_condition>(0x543e70, "world::fly_condition"),
    method<&fly_can_start>(0x543e00, "world::fly_can_start"),
    method<&fly_start>(0x543eb0, "world::fly_start"),
    function<&fly_down_condition>(0x543f90, "world::fly_down_condition"),
    function<&fly_up_condition>(0x544190, "world::fly_up_condition"),
    method<&fly_up_start>(0x544240, "world::fly_up_start"),
    method<&melee_continuous_start>(0x5472e0, "world::melee_continuous_start"),
    function<&set_director_set_condition>(0x5453d0, "world::set_director_set_condition"),
    function<&set_move_to_point_condition>(0x545bd0, "world::set_move_to_point_condition"),
    method<&fly_down_start>(0x544080, "world::fly_down_start"),
    function<&fly_vreg_condition>(0x544320, "world::fly_vreg_condition"),
    method<&fly_vreg_start>(0x544340, "world::fly_vreg_start"),
    method<&place_flag_reset>(0x5483c0, "world::place_flag_reset"),
    function<&guard_point_condition>(0x544700, "world::guard_point_condition"),
    method<&guard_point_can_start>(0x544c50, "world::guard_point_can_start"),
    method<&guard_point_start>(0x544b40, "world::guard_point_start"),
    function<&move_to_start_condition>(0x547b30, "world::move_to_start_condition"),
    method<&move_to_start_start>(0x547c50, "world::move_to_start_start"),
    method<&move_to_start_end>(0x547bd0, "world::move_to_start_end"),
    method<&patrol_can_start>(0x5482c0, "world::patrol_can_start"),
    method<&patrol_start>(0x548320, "world::patrol_start"),
    method<&forget_place_reset>(0x546e50, "world::forget_place_reset"),
    function<&search_condition>(0x5489d0, "world::search_condition"),
    method<&search_start>(0x548aa0, "world::search_start"),
    method<&search_finish>(0x548a20, "world::search_finish"),
    function<&outside_leash_condition>(0x542e50, "world::outside_leash_condition"),
    function<&inside_leash_condition>(0x542f80, "world::inside_leash_condition"),
    function<&target_inside_leash_condition>(0x5431f0, "world::target_inside_leash_condition"),
    function<&not_foe_recoiling_condition>(0x542e10, "world::not_foe_recoiling_condition"),
};
constexpr port::Binding kCombat[] = {
    method<&attack_start>(0x541fe0, "world::attack_start"),
    method<&attack_object_start>(0x542120, "world::attack_object_start"),
    method<&blocking_message>(0x5421a0, "world::blocking_message"),
    method<&combat_start>(0x542b90, "world::combat_start"),
    method<&jump_to_can_start>(0x546bd0, "world::jump_to_can_start"),
    method<&jump_to_reset>(0x546bf0, "world::jump_to_reset"),
    method<&jump_to_place>(0x546c00, "world::jump_to_place"),
    method<&jump_to_start>(0x546c50, "world::jump_to_start"),
    method<&jump_to_message>(0x546cf0, "world::jump_to_message"),
    method<&block_breaker_can_start>(0x5470c0, "world::block_breaker_can_start"),
    method<&block_breaker_finish>(0x5470e0, "world::block_breaker_finish"),
    method<&block_breaker_start>(0x5471a0, "world::block_breaker_start"),
    method<&counter_message>(0x5473a0, "world::counter_message"),
    method<&task_goes_on>(0x547430, "world::task_goes_on"),
    method<&counter_can_start>(0x547450, "world::counter_can_start"),
    method<&counter_update>(0x547480, "world::counter_update"),
    method<&counter_finish>(0x5474a0, "world::counter_finish"),
    method<&counter_start>(0x547500, "world::counter_start"),
    method<&construct_thrown_task>(0x522e50, "world::construct_thrown_task"),
    function<&combat_condition>(0x542b50, "world::combat_condition"),
    function<&attack_condition>(0x541f60, "world::attack_condition"),
    function<&attack_object_condition>(0x542090, "world::attack_object_condition"),
    function<&advance_to_cover_condition>(0x541340, "world::advance_to_cover_condition"),
    method<&advance_to_cover_can_start>(0x541370, "world::advance_to_cover_can_start"),
    method<&advance_to_cover_start>(0x541870, "world::advance_to_cover_start"),
    method<&advance_to_cover_update>(0x541730, "world::advance_to_cover_update"),
    method<&advance_to_cover_finish>(0x5417d0, "world::advance_to_cover_finish"),
    function<&ambush_condition>(0x541b30, "world::ambush_condition"),
    method<&ambush_can_start>(0x541b70, "world::ambush_can_start"),
    method<&ambush_start>(0x541e10, "world::ambush_start"),
    method<&ambush_end>(0x541d20, "world::ambush_end"),
    function<&common_condition>(0x542280, "world::common_condition"),
    method<&blocking_running>(0x5421e0, "world::blocking_running"),
    method<&blocking_can_start>(0x542290, "world::blocking_can_start"),
    method<&blocking_start>(0x542310, "world::blocking_start"),
    method<&blocking_parent_can_start>(0x5423c0, "world::blocking_parent_can_start"),
    method<&blocking_parent_allow>(0x542430, "world::blocking_parent_allow"),
    method<&blocking_parent_finish>(0x542460, "world::blocking_parent_finish"),
    method<&evade_can_start>(0x5434b0, "world::evade_can_start"),
    method<&evade_start>(0x543540, "world::evade_start"),
    method<&evade_finish>(0x543520, "world::evade_finish"),
    method<&fire_from_cover_reset>(0x543660, "world::fire_from_cover_reset"),
    function<&fire_from_cover_condition>(0x5436a0, "world::fire_from_cover_condition"),
    method<&fire_from_cover_running>(0x5436e0, "world::fire_from_cover_running"),
    method<&fire_from_cover_can_start>(0x543720, "world::fire_from_cover_can_start"),
    method<&fire_from_cover_start>(0x543910, "world::fire_from_cover_start"),
    method<&fire_from_cover_end>(0x543860, "world::fire_from_cover_end"),
    method<&magic_attack_can_start>(0x546d60, "world::magic_attack_can_start"),
    method<&magic_attack_start>(0x546d80, "world::magic_attack_start"),
    function<&melee_attack_condition>(0x546eb0, "world::melee_attack_condition"),
    method<&melee_attack_start>(0x546f40, "world::melee_attack_start"),
    method<&melee_attack_end>(0x546e70, "world::melee_attack_end"),
    function<&block_breaker_condition>(0x547000, "world::block_breaker_condition"),
    method<&counted_attack_reset>(0x547410, "world::counted_attack_reset"),
    method<&named_melee_attack_end>(0x5477b0, "world::named_melee_attack_end"),
    method<&strong_melee_can_start>(0x5477d0, "world::strong_melee_can_start"),
    method<&heavy_melee_start>(0x5476b0, "world::heavy_melee_start"),
    method<&quick_melee_start>(0x5478b0, "world::quick_melee_start"),
    method<&heavy_melee_finish>(0x547620, "world::heavy_melee_finish"),
    method<&range_attack_reset>(0x5485f0, "world::range_attack_reset"),
    function<&range_attack_condition>(0x548660, "world::range_attack_condition"),
    method<&range_attack_running>(0x5486d0, "world::range_attack_running"),
    method<&range_attack_can_start>(0x548700, "world::range_attack_can_start"),
    method<&range_attack_start>(0x5488f0, "world::range_attack_start"),
    method<&range_attack_end>(0x548620, "world::range_attack_end"),
    method<&vortex_reset>(0x54a120, "world::vortex_reset"),
    method<&vortex_running>(0x54a110, "world::vortex_running"),
    method<&vortex_can_start>(0x54a150, "world::vortex_can_start"),
    method<&vortex_start>(0x54a1b0, "world::vortex_start"),
    method<&vortex_update>(0x54a260, "world::vortex_update"),
};
constexpr port::Binding kTeleport[] = {
    method<&teleport_move_reset>(0x549770, "world::teleport_move_reset"),
    function<&play_effect_condition>(0x545d30, "world::play_effect_condition"),
    function<&teleport_move_condition>(0x5498e0, "world::teleport_move_condition"),
    function<&teleport_evade_condition>(0x5497c0, "world::teleport_evade_condition"),
    method<&teleport_move_can_start>(0x549930, "world::teleport_move_can_start"),
    method<&teleport_move_running>(0x5499e0, "world::teleport_move_running"),
    method<&teleport_move_start>(0x549a30, "world::teleport_move_start"),
    method<&teleport_move_update>(0x549a70, "world::teleport_move_update"),
    method<&teleport_move_finish>(0x549ad0, "world::teleport_move_finish"),
    method<&teleport_evade_start>(0x5497f0, "world::teleport_evade_start"),
    method<&teleport_evade_finish>(0x549830, "world::teleport_evade_finish"),
    method<&choose_teleport_place>(0x549b20, "world::choose_teleport_place"),
    method<&choose_evade_place>(0x549720, "world::choose_evade_place"),
    method<&teleport_place_named>(0x549850, "world::teleport_place_named"),
    method<&teleport_to_place>(0x54a020, "world::teleport_to_place"),
    method<&teleport_attack_can_start>(0x549290, "world::teleport_attack_can_start"),
    method<&teleport_attack_running>(0x5493a0, "world::teleport_attack_running"),
    method<&teleport_attack_start>(0x549440, "world::teleport_attack_start"),
    method<&teleport_attack_update>(0x549610, "world::teleport_attack_update"),
    method<&teleport_attack_finish>(0x5493f0, "world::teleport_attack_finish"),
    method<&teleport_attack_end>(0x549410, "world::teleport_attack_end"),
};
constexpr port::Binding kOther[] = {
    method<&despawn_start>(0x543410, "world::despawn_start"),
    method<&idle_start>(0x545110, "world::idle_start"),
    method<&survival_can_start>(0x5491d0, "world::survival_can_start"),
    function<&state_condition>(0x549190, "world::state_condition"),
    method<&play_anim_start>(0x5484c0, "world::play_anim_start"),
    method<&play_anim_update>(0x548410, "world::play_anim_update"),
    method<&play_anim_message>(0x548480, "world::play_anim_message"),
    method<&message_activated_can_start>(0x545400, "world::message_activated_can_start"),
    method<&message_activated_message>(0x545440, "world::message_activated_message"),
    method<&delayed_routing_can_start>(0x545980, "world::delayed_routing_can_start"),
    method<&delayed_routing_message>(0x5459c0, "world::delayed_routing_message"),
    method<&evade_state_off_can_start>(0x5455d0, "world::evade_state_off_can_start"),
    function<&send_activation_condition>(0x5454a0, "world::send_activation_condition"),
    function<&send_deactivation_condition>(0x545500, "world::send_deactivation_condition"),
    function<&change_state_condition>(0x545950, "world::change_state_condition"),
    function<&set_mask_bit_condition>(0x545a90, "world::set_mask_bit_condition"),
    function<&clear_mask_bit_condition>(0x545ad0, "world::clear_mask_bit_condition"),
    function<&reset_times_played_condition>(0x545c40, "world::reset_times_played_condition"),
    function<&send_script_message_condition>(0x545cd0, "world::send_script_message_condition"),
    function<&check_variable_condition>(0x545b10, "world::check_variable_condition"),
    function<&set_variable_condition>(0x545b70, "world::set_variable_condition"),
    function<&call_check_condition>(0x5433a0, "world::call_check_condition"),
    function<&target_unknown_10_condition>(0x5433c0, "world::target_unknown_10_condition"),
    function<&shield_down_condition>(0x543330, "world::shield_down_condition"),
    function<&create_phantoms_condition>(0x546190, "world::create_phantoms_condition"),
    function<&set_vulnerable_condition>(0x545240, "world::set_vulnerable_condition"),
    method<&destroy_base_behavior>(0x51b320, "world::destroy_base_behavior"),
};
} // namespace
std::vector<std::span<const port::Binding>> behavior_bindings() { return {kClasses, kBase, kTree, kMove, kCombat, kTeleport, kOther}; }
} // namespace xmn::world
