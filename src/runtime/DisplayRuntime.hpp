#pragma once

// Read-only accessors for the Display runtime. Hooks are installed from
// DisplayRuntime.cpp through Geode `$modify` definitions; callers never install
// anything themselves.

namespace pulse::runtime::display {

// Most recent measured presented frame rate (frames per second). Zero until
// enough frames have been sampled.
float measuredFps();

// Frame interval currently applied by PULSE in seconds, or 0 when PULSE has
// not overridden the director interval.
double appliedFrameInterval();

} // namespace pulse::runtime::display
