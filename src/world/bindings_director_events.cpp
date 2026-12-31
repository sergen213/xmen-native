// The events of directors. Addresses of Xmen.exe.
#include "world/bindings.h"
#include "world/director_events.h"
#include "world/entity_phantom.h"
#include "world/original_director_events.h"
#include "world/scene_events.h"

namespace xmn::world {
namespace {
using port::At;
using port::function;
using port::method;
using port::registers_std;
// The procedures end like the events, but with the table of their own base class.
template <class Procedure> Procedure* destroy_procedure(Procedure* p, uint32_t with_memory) {
    p->table = original::kProcedureTable;
    if (with_memory & 1) give(guest::ref<Pool>(Procedure::kPool), p);
    return p;
}
constexpr port::Binding kObjectSteps[] = {
    method<&LoopEvent::fire>(0x4907a0, "world::LoopEvent::fire"),
    method<&destroy_event<LoopEvent>>(0x490860, "world::LoopEvent::destroy"),
    function<&LoopEvent::read>(0x490880, "world::LoopEvent::read"),
    method<&destroy_event<MaterialVisibilityEvent>>(0x490930, "world::MaterialVisibilityEvent::destroy"),
    function<&MaterialVisibilityEvent::read>(0x490950, "world::MaterialVisibilityEvent::read"),
    method<&MaterialVisibilityEvent::fire>(0x490a20, "world::MaterialVisibilityEvent::fire"),
    method<&destroy_event<SwapTextureEvent>>(0x490ac0, "world::SwapTextureEvent::destroy"),
    function<&SwapTextureEvent::read>(0x490ae0, "world::SwapTextureEvent::read"),
    method<&SwapTextureEvent::fire>(0x490bd0, "world::SwapTextureEvent::fire"),
    registers_std<&RenderLayerEvent::construct, At::Eax, At::Eax, At::Edx, At::Stack, At::Ecx, At::Esi>(0x491100, "world::RenderLayerEvent::construct"),
    method<&destroy_event<RenderLayerEvent>>(0x491190, "world::RenderLayerEvent::destroy"),
    function<&RenderLayerEvent::read>(0x4911b0, "world::RenderLayerEvent::read"),
    method<&RenderLayerEvent::fire>(0x491240, "world::RenderLayerEvent::fire"),
    registers_std<&BillboardModeEvent::construct, At::Eax, At::Eax, At::Edx, At::Stack, At::Ecx, At::Esi>(0x491280, "world::BillboardModeEvent::construct"),
    method<&destroy_event<BillboardModeEvent>>(0x4912f0, "world::BillboardModeEvent::destroy"),
    function<&BillboardModeEvent::read>(0x491310, "world::BillboardModeEvent::read"),
    method<&destroy_event<PriorityEvent>>(0x491410, "world::PriorityEvent::destroy"),
    function<&PriorityEvent::read>(0x491430, "world::PriorityEvent::read"),
    method<&destroy_event<DeleteObjectEvent>>(0x491560, "world::DeleteObjectEvent::destroy"),
    function<&DeleteObjectEvent::read>(0x491580, "world::DeleteObjectEvent::read"),
    function<&DeleteObjectEvent::drop_from_director>(0x491650, "world::DeleteObjectEvent::drop_from_director"),
    function<&DeleteObjectEvent::drop_from_named_director>(0x491670, "world::DeleteObjectEvent::drop_from_named_director"),
    method<&DeleteObjectEvent::fire>(0x4916a0, "world::DeleteObjectEvent::fire"),
    method<&destroy_event<EmitRateEvent>>(0x491720, "world::EmitRateEvent::destroy"),
    function<&EmitRateEvent::read>(0x491740, "world::EmitRateEvent::read"),
    function<&EmitRateEvent::set_rate_of_emitters>(0x4917f0, "world::EmitRateEvent::set_rate_of_emitters"),
    method<&EmitRateEvent::fire>(0x491850, "world::EmitRateEvent::fire"),
    method<&destroy_event<EmitRateVarEvent>>(0x4918a0, "world::EmitRateVarEvent::destroy"),
    function<&EmitRateVarEvent::read>(0x4918c0, "world::EmitRateVarEvent::read"),
    function<&EmitRateVarEvent::set_variation_of_emitters>(0x491970, "world::EmitRateVarEvent::set_variation_of_emitters"),
    method<&EmitRateVarEvent::fire>(0x4919d0, "world::EmitRateVarEvent::fire"),
    method<&destroy_event<EmitColorEvent>>(0x491a80, "world::EmitColorEvent::destroy"),
    function<&EmitColorEvent::read>(0x491aa0, "world::EmitColorEvent::read"),
    function<&EmitColorEvent::set_color_of_emitters>(0x491b90, "world::EmitColorEvent::set_color_of_emitters"),
    method<&EmitColorEvent::fire>(0x491be0, "world::EmitColorEvent::fire"),
    method<&destroy_event<EmitSpeedEvent>>(0x491c20, "world::EmitSpeedEvent::destroy"),
    function<&EmitSpeedEvent::read>(0x491c40, "world::EmitSpeedEvent::read"),
    method<&EmitSpeedEvent::fire>(0x491cf0, "world::EmitSpeedEvent::fire"),
    method<&destroy_event<EmitSizeEvent>>(0x491d30, "world::EmitSizeEvent::destroy"),
    function<&EmitSizeEvent::read>(0x491d50, "world::EmitSizeEvent::read"),
    method<&EmitSizeEvent::fire>(0x491e00, "world::EmitSizeEvent::fire"),
    method<&destroy_event<EmitEndSizeEvent>>(0x491e40, "world::EmitEndSizeEvent::destroy"),
    function<&EmitEndSizeEvent::read>(0x491e60, "world::EmitEndSizeEvent::read"),
    method<&EmitEndSizeEvent::fire>(0x491f10, "world::EmitEndSizeEvent::fire"),
    method<&destroy_event<GammaEvent>>(0x490e90, "world::GammaEvent::destroy"),
    function<&GammaEvent::read>(0x490eb0, "world::GammaEvent::read"),
    method<&GammaEvent::fire>(0x490f90, "world::GammaEvent::fire"),
    method<&destroy_event<CollisionEvent>>(0x491f50, "world::CollisionEvent::destroy"),
    function<&CollisionEvent::read>(0x491f70, "world::CollisionEvent::read"),
    method<&CollisionEvent::fire>(0x492020, "world::CollisionEvent::fire"),
};
constexpr port::Binding kAnimationSteps[] = {
    method<&destroy_event<PlayAnimEvent>>(0x4924b0, "world::PlayAnimEvent::destroy"),
    function<&PlayAnimEvent::read>(0x4924d0, "world::PlayAnimEvent::read"),
    method<&PlayAnimEvent::fire>(0x4925a0, "world::PlayAnimEvent::fire"),
    method<&PlayAnimEvent::undo>(0x492650, "world::PlayAnimEvent::undo"),
    method<&destroy_event<StopAnimEvent>>(0x492690, "world::StopAnimEvent::destroy"),
    function<&StopAnimEvent::read>(0x4926b0, "world::StopAnimEvent::read"),
    method<&destroy_event<StopDirectorEvent>>(0x492780, "world::StopDirectorEvent::destroy"),
    function<&StopDirectorEvent::read>(0x4927a0, "world::StopDirectorEvent::read"),
    method<&StopDirectorEvent::fire>(0x492870, "world::StopDirectorEvent::fire"),
    method<&destroy_event<FrameChangeEvent>>(0x4928a0, "world::FrameChangeEvent::destroy"),
    function<&FrameChangeEvent::read>(0x4928c0, "world::FrameChangeEvent::read"),
    method<&destroy_event<AlphaBlendEvent>>(0x4929d0, "world::AlphaBlendEvent::destroy"),
    method<&destroy_procedure<AlphaBlendProcedure>>(0x4929f0, "world::AlphaBlendProcedure::destroy"),
    function<&AlphaBlendEvent::read>(0x492a10, "world::AlphaBlendEvent::read"),
    method<&AlphaBlendEvent::fire>(0x492b20, "world::AlphaBlendEvent::fire"),
    method<&construct_nothing>(0x492bf0, "world::construct_nothing"),
    function<&AlphaBlendProcedure::set_opacity_of_part>(0x4bb8c0, "world::AlphaBlendProcedure::set_opacity_of_part"),
    method<&AlphaBlendProcedure::step>(0x4bb900, "world::AlphaBlendProcedure::step"),
    registers_std<&ImpulseEvent::construct, At::Eax, At::Stack, At::Edx, At::Xmm0, At::Ecx, At::Esi, At::Stack, At::Stack, At::Stack>(0x492c00, "world::ImpulseEvent::construct"),
    method<&destroy_event<ImpulseEvent>>(0x492c80, "world::ImpulseEvent::destroy"),
    function<&ImpulseEvent::read>(0x492ca0, "world::ImpulseEvent::read"),
    method<&ImpulseEvent::fire>(0x492da0, "world::ImpulseEvent::fire"),
};
constexpr port::Binding kPlacingSteps[] = {
    registers_std<&AttachObjectEvent::construct, At::Eax, At::Stack, At::Edx, At::Stack, At::Ecx, At::Esi, At::Edi, At::Stack, At::Stack, At::Stack>(0x4931f0, "world::AttachObjectEvent::construct"),
    method<&destroy_event<AttachObjectEvent>>(0x4932b0, "world::AttachObjectEvent::destroy"),
    function<&AttachObjectEvent::read>(0x4932d0, "world::AttachObjectEvent::read"),
    method<&AttachObjectEvent::fire>(0x493470, "world::AttachObjectEvent::fire"),
    registers_std<&MoveObjectEvent::construct, At::Eax, At::Stack, At::Edi, At::Xmm0, At::Stack, At::Edx, At::Ecx, At::Stack, At::Stack, At::Stack>(0x4937b0, "world::MoveObjectEvent::construct"),
    method<&destroy_event<MoveObjectEvent>>(0x493840, "world::MoveObjectEvent::destroy"),
    function<&MoveObjectEvent::read>(0x4939c0, "world::MoveObjectEvent::read"),
    method<&destroy_event<FogEvent>>(0x493c10, "world::FogEvent::destroy"),
    function<&FogEvent::read>(0x493c30, "world::FogEvent::read"),
    registers_std<&FogProcedure::construct, At::Eax, At::Eax, At::Edx, At::Stack, At::Stack, At::Stack, At::Stack, At::Stack, At::Stack, At::Stack, At::Stack, At::Stack, At::Xmm0>(0x493e80, "world::FogProcedure::construct"),
    method<&FogProcedure::step>(0x493f90, "world::FogProcedure::step"),
    method<&BillboardModeEvent::fire>(0x4913a0, "world::BillboardModeEvent::fire"),
    method<&PriorityEvent::fire>(0x4914e0, "world::PriorityEvent::fire"),
    method<&StopAnimEvent::fire>(0x492740, "world::StopAnimEvent::fire"),
    method<&FrameChangeEvent::fire>(0x492970, "world::FrameChangeEvent::fire"),
    method<&MoveObjectEvent::fire>(0x493b60, "world::MoveObjectEvent::fire"),
    registers_std<&MoveObjectProcedure::construct, At::Eax, At::Esi, At::Ecx, At::Xmm0, At::Eax, At::Stack, At::Stack, At::Stack, At::Stack>(0x493860, "world::MoveObjectProcedure::construct"),
    method<&destroy_procedure<MoveObjectProcedure>>(0x4939a0, "world::MoveObjectProcedure::destroy"),
    method<&MoveObjectProcedure::step>(0x4bb9e0, "world::MoveObjectProcedure::step"),
    method<&destroy_procedure<FogProcedure>>(0x494130, "world::FogProcedure::destroy"),
    method<&FogEvent::fire>(0x494150, "world::FogEvent::fire"),
    method<&destroy_event<ShadowEvent>>(0x494a60, "world::ShadowEvent::destroy"),
    function<&ShadowEvent::read>(0x494a80, "world::ShadowEvent::read"),
    method<&ShadowEvent::fire>(0x494b50, "world::ShadowEvent::fire"),
    method<&destroy_event<CallDirectorEvent>>(0x494be0, "world::CallDirectorEvent::destroy"),
    function<&CallDirectorEvent::read>(0x494c00, "world::CallDirectorEvent::read"),
    method<&CallDirectorEvent::fire>(0x494cf0, "world::CallDirectorEvent::fire"),
    method<&destroy_event<AnimPositionEvent>>(0x494d60, "world::AnimPositionEvent::destroy"),
    function<&AnimPositionEvent::read>(0x494d80, "world::AnimPositionEvent::read"),
    method<&AnimPositionEvent::fire>(0x494e50, "world::AnimPositionEvent::fire"),
    method<&destroy_event<VisibilityBoxEvent>>(0x494ef0, "world::VisibilityBoxEvent::destroy"),
    function<&VisibilityBoxEvent::read>(0x494f10, "world::VisibilityBoxEvent::read"),
    method<&VisibilityBoxEvent::fire>(0x494ff0, "world::VisibilityBoxEvent::fire"),
};
constexpr port::Binding kPhysicsHelpers[] = {
    method<&set_only_x>(0x46b690, "world::set_only_x"),
    function<&copy_vector>(0x46b6b0, "world::copy_vector"),
    method<&EntityPhantom::construct>(0x46be40, "world::EntityPhantom::construct"),
    method<&EntityPhantom::release>(0x46be70, "world::EntityPhantom::release"),
    method<&spawn_effect_of_director>(0x43d8b0, "world::spawn_effect_of_director"),
};
} // namespace
std::vector<std::span<const port::Binding>> director_event_bindings() { return {kObjectSteps, kAnimationSteps, kPlacingSteps, kPhysicsHelpers}; }
} // namespace xmn::world
