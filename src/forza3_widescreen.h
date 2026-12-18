// forza3 - wide screens: see forza3_widescreen.cpp.
#pragma once
namespace forza3 {
// The wide aspect asked for (aspect_ratio), or 0 for the original 16:9.
double WideAspect();
// Once the GPU is set up: the 2D squeeze, display shape and render scale for the SDK. True when the
// picture is wide (the GPU context is then rebuilt for its X scale).
bool ApplyWideScreenSettings();
}  // namespace forza3
