// forza3 - wide screens: see forza3_widescreen.cpp.
#pragma once
namespace forza3 {
// The wide aspect asked for (aspect_ratio), or 0 for the original 16:9.
double WideAspect();
// Once the GPU is set up: the 2D squeeze, display shape and render scale for the SDK. True when the
// picture is wide (the GPU context is then rebuilt for its X scale).
bool ApplyWideScreenSettings();
// Called by forza3_ui_scenes when the UI scenes on screen change: true while nothing but a HUD is drawn.
void SetHudOnScreen(bool hud_only);
// The picture shape row's help, in PC SETTINGS and the launcher.
inline constexpr const char* kPictureShapeHelp =
    "Wider shapes show more to the sides in races and replays; the menus and HUD stay 16:9 in the middle. "
    "Auto: your display's shape (16:9 on narrower ones).";
}  // namespace forza3
