#include "world/anim_object.h"
#include "world/bindings.h"
#include "world/sound_sets.h"

namespace xmn::world {
namespace {
using port::function;
using port::method;
constexpr port::Binding kObjects[] = {
    method<&update_sound>(0x4ef570, "world::update_sound"),
    method<&voice_place>(0x4ef5d0, "world::voice_place"),
    method<&update_own_sound>(0x4efa30, "world::update_own_sound"),
    method<&activate_light>(0x4f0890, "world::activate_light"),
    function<&light_channel_changed>(0x4f08b0, "world::light_channel_changed"),
    function<&listen_to_light_channels>(0x4f08f0, "world::listen_to_light_channels"),
    function<&ignore_light_channels>(0x4f0940, "world::ignore_light_channels"),
    method<&start_own_sound>(0x4f0970, "world::start_own_sound"),
    method<&construct_anim_light>(0x4f09b0, "world::construct_anim_light"),
    function<&create_anim_light>(0x4f0a70, "world::create_anim_light"),
    method<&set_light_channel>(0x4f0aa0, "world::set_light_channel"),
    method<&light_message>(0x4f0c90, "world::light_message"),
    method<&delete_anim_light>(0x4f0d50, "world::delete_anim_light"),
    method<&activate_object>(0x4f0db0, "world::activate_object"),
    method<&start_animation>(0x4f0dd0, "world::start_animation"),
    function<&sound_mark>(0x4f0e10, "world::sound_mark"),
    function<&voice_mark>(0x4f0e80, "world::voice_mark"),
    function<&material_of_ground>(0x4f0eb0, "world::material_of_ground"),
    method<&goes_on>(0x50f790, "world::goes_on"),
    method<&is_streamed>(0x4f0ef0, "world::is_streamed"),
    method<&named_voice>(0x4f0f20, "world::named_voice"),
    method<&construct_anim_object>(0x4f0f70, "world::construct_anim_object"),
    function<&create_anim_object>(0x4f1090, "world::create_anim_object"),
    method<&destruct_anim_object>(0x4f1050, "world::destruct_anim_object"),
    method<&construct_unnamed_object>(0x4f1100, "world::construct_unnamed_object"),
    method<&delete_anim_object>(0x4f11b0, "world::delete_anim_object"),
    method<&object_message>(0x4f1210, "world::object_message"),
    function<&step_mark>(0x4f14e0, "world::step_mark"),
};
}
std::vector<std::span<const port::Binding>> object_bindings() { return {kObjects}; }
} // namespace xmn::world
