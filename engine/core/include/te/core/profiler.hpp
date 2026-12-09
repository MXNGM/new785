#pragma once

// Thin wrapper over Tracy, so engine code does not depend on the profiler directly.
// With TE_ENABLE_TRACY=OFF (default, all presets except windows-profile) every macro
// compiles to nothing.

#include <tracy/Tracy.hpp>

#define TE_PROFILE_ZONE() ZoneScoped
#define TE_PROFILE_ZONE_N(name) ZoneScopedN(name)
#define TE_PROFILE_FRAME() FrameMark
#define TE_PROFILE_FRAME_N(name) FrameMarkNamed(name)
#define TE_PROFILE_PLOT(name, value) TracyPlot(name, value)
