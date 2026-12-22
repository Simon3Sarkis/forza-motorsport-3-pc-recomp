#pragma once

namespace forza3 {
// Before the runtime starts: forza3_full_rate_scenes -> the SDK's vblank_rate_multiplier.
void ApplyFrameRateSettings();
// Whether a menu is on screen (forza3_ui_scenes.cpp, every guest frame): Unlocked holds menus at 180 FPS.
void SetMenusOnScreen(bool menus);
}  // namespace forza3
