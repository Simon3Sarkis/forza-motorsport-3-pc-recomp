// forza3 - the keyboard in races and in the menus: see forza3_keys.cpp.
#pragma once
namespace forza3 {
// Starts the layer's thread (at setup, so the first movie can be skipped with Return too).
void StartKeyboardLayer();
// Called by forza3_ui_scenes once a frame's scenes are known: true while the race HUD (CHud) or telemetry
// is up with nothing but the race's hint line, i.e. the player is driving.
void SetDrivingOnScreen(bool driving);
// Whether the player is driving now (as last set).
bool DrivingOnScreen();
}  // namespace forza3
