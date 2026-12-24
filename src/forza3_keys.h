// forza3 - the keyboard in races and in the menus: see forza3_keys.cpp.
#pragma once
#include <functional>

namespace forza3 {
// Starts the layer's thread (at setup, so the first movie can be skipped with Return too).
void StartKeyboardLayer();
// Called by forza3_ui_scenes once a frame's scenes are known: true while the race HUD (CHud) or telemetry
// is up with nothing but the race's hint line, i.e. the player is driving.
void SetDrivingOnScreen(bool driving);
// Whether the player is driving now (as last set).
bool DrivingOnScreen();
// START's key in the menus is M (not when the player has bound M to something else needed there).
bool MenuStartIsM();
// The mouse cursor (forza3_cursor.h): `show` is called with true when one of the game's menus is up and the
// mouse was used last, with false otherwise (driving, movies, keys, a controller). On the layer's thread, once
// per change. An empty function stops it.
void SetCursorSwitch(std::function<void(bool)> show);
}  // namespace forza3
