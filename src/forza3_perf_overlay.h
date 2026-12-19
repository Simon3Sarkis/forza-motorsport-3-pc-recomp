// forza3 - Forza 3's look and HUD areas for the SDK's performance overlay (see forza3_perf_overlay.cpp).
#pragma once

namespace forza3 {

// The screen kinds whose HUD the overlay keeps clear of (from the UI scenes drawn, forza3_ui_scenes.cpp).
enum class OverlayScreen { kMenus, kRace, kTelemetry, kRewind, kPause, kPhoto, kPreRace, kReplay };

// The kind on screen now (each guest frame of scenes). Any thread.
void SetOverlayScreen(OverlayScreen screen);

}  // namespace forza3
