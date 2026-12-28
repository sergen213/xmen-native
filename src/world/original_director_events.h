#pragma once
// What the events of directors still take from the original by address: variables, one function of the effects that no mission
// calls, and their own visitors, which travel as callbacks.
#include "port/port.h"
#include <cstdint>

namespace xmn::zge {
struct Effect;
}

namespace xmn::world::original {
using guest::addr;
inline constexpr addr kTrackers = 0x49cf020;               // tree of zge::Tracker: every director
inline constexpr addr kScriptLibraries = 0x49b5060;        // tree of zge::ScriptLibrary
inline constexpr addr kNamedDirector = 0x4aaf690;          // name of the script whose directors DeleteObject looks for
inline constexpr addr kEmitRateName = 0x4ab10ac;           // hash of "SetEmitRate", the value of a running effect
inline constexpr addr kPhysicsWorld = 0x4aaf3a0;
inline constexpr addr kZonePool = 0x4a912a4;               // zge::Pool of the rooms of the level
inline constexpr addr kProcedureTable = 0x7cdd98;          // of the base class of the procedures
inline constexpr addr kDropFromDirector = 0x491650, kDropFromNamedDirector = 0x491670, kSetRateOfEmitters = 0x4917f0, kSetOpacityOfPart = 0x4bb8c0;
// ---- the phantom of an entity: Havok's base class
inline constexpr addr kEntityPhantomTable = 0x7fb244;
inline void construct_shape_phantom(void* p, addr shape, const void* transform, uint32_t filter) {
    port::Original<void*(void*, addr, const void*, uint32_t)>{"xmen", 0x6fdf50, port::Convention::Thiscall}(p, shape, transform, filter);
}
inline void destruct_shape_phantom(void* p) { port::Original<void(void*)>{"xmen", 0x6fdf90, port::Convention::Thiscall}(p); }
inline void set_effect_value(zge::Effect* effect, uint32_t name, float value) {
    port::OriginalAt<void(zge::Effect*, uint32_t, float), port::At::None, port::At::Eax>{0x44ead0}(effect, name, value);
}
} // namespace xmn::world::original
