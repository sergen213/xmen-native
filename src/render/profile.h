#pragma once
// Zones for the Tracy profiler; nothing without -DXMN_TRACY=ON.
#ifdef XMN_TRACY
#include <tracy/Tracy.hpp>
#define XMN_ZONE(name) ZoneScopedN(name)
#define XMN_FRAME() FrameMark
#else
#define XMN_ZONE(name) static_cast<void>(0)
#define XMN_FRAME() static_cast<void>(0)
#endif
