// forza3 - wide screens (21:9, 32:9 and other shapes wider than 16:9): see NOTES "Wide screens".
//
// The game keeps drawing its 1280 x 720 frame (its buffers, EDRAM tiles and passes are unchanged):
// - the 3D cameras get the wide aspect. Forza's field of view is vertical (CPresentationCamera +260,
//   degrees), so this is Hor+: the same height, more to the sides;
// - the 2D layer (menus, HUD, text) is drawn narrower by the GPU emulation, picked by its vertex shaders
//   (SDK ui_squeeze_vs / ui_squeeze_x), so it keeps the 16:9 shape in the middle of the screen;
// - the frame is shown at the wide shape (SDK present_display_aspect), and drawn with more pixels across
//   than down (draw_resolution_scale_x above _y), so it stays sharp.
// 16:10 (TallAspect): the 3D cameras get aspect 1.6 and a vertical field of view widened to keep the 16:9
// width (Vert+); the 2D layer is drawn 0.9 of its height in the middle (SDK ui_squeeze_y), the frame shown at
// 16:10 and drawn with more lines (draw_resolution_scale_y_factor). Narrower shapes keep bars.
// Off (16:9) changes nothing.

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>

#include <atomic>
#include <chrono>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/func.h>
#include <rex/ui/window.h>

#include "generated/default/forza3_init.h"
#include "forza3_widescreen.h"

REXCVAR_DEFINE_BOOL(wide_hud, true, "Forza 3",
                    "Wide pictures: the race HUD's corner pieces (place, laps, map, speedometer) at the "
                    "screen's sides (true) or in the 16:9 middle (false)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_STRING(aspect_ratio, "16:9", "Forza 3",
                      "Picture shape: 16:9 (original), auto (the display's), 21:9, 32:9, or any W:H "
                      "wider than 16:9, or 16:10. Wider screens see more to the sides, 16:10 more above and below; "
                      "menus and HUD keep 16:9")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(wide_scenery, true, "Forza 3",
                    "Wide pictures: draw the track's buildings and stands at the screen's sides. The tracks' "
                    "visibility lists (.pvs) were made for 16:9 and leave them out; this turns them off "
                    "(the game's own nopvs option). From the next track load")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(wide_cockpit, true, "Forza 3",
                    "Wide pictures past 21:9: the cockpit view keeps the cockpit's own width (as at 21:9) and "
                    "shows a little less above and below, instead of the track past the cockpit's sides (its "
                    "model ends there). Off = the cockpit as wide as the other views")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(forza3_debug_tall_line_scale, true, "Forza 3/Debug",
                    "Testing: 16:10 draws more lines (draw_resolution_scale_y_factor); false = 720 lines stretched");
REXCVAR_DEFINE_BOOL(forza3_debug_tall_fill, true, "Forza 3/Debug",
                    "Testing: 16:10 stretches full-frame 2D layers to the top and bottom (ui_wide_fill)");
REXCVAR_DEFINE_BOOL(forza3_debug_log_camera, false, "Forza 3/Debug",
                    "Testing: log the presentation camera's aspect and field-of-view setters");

namespace {
constexpr double kGameAspect = 16.0 / 9.0;
// The cockpit models are as wide as a 21:9 view (wd_e0_21x9 / 32x9 cockpit snaps: at 21:9 the side windows and
// mirrors are still inside, at 32:9 the track shows past the door and the dashboard's end).
constexpr double kCockpitAspect = 64.0 / 27.0;
// The driver's hands (Media/Shaders/DriverHands/*.fxobj vertex shaders, forza3_shader_prep.inc): drawn only in
// the cockpit view, so their draws tell it is on screen (SDK draw_watch_vs / draw_watch_count).
constexpr const char* kHandsVertexShaders =
    "2BB15ED1254D1798,3560098091506A91,862EA43547A8B63C,C35CA0D35FE29B77,FE33516F99456369";
// The game's 2D vertex shaders (ucode hashes), from draw logs of the title menu, Season Play, the track
// page and a race (uid1, 2026-12-17): the UI element shader with its own matrix, the viewportSize
// shaders and the ones that place quads in screen pixels.
// :e = the element's matrix in c12-c15 (Anark element shaders, viewportSize in c0), :t = text glyph runs
// (row vectors in c0-c3), :s = screen-pixel rows in c0, :p = positions in clip space (the pre-race 3D
// view's full-screen quad; prb1) (uid1 / uic1 / prd2 draw logs).
constexpr const char* kUiVertexShaders =
    "82321ED337720C45:t,D32E316E339C510D:e,CB127418E23ED204:e,73C84CE3A101035C:e,4BB90314D6B3B88F:s,"
    "03226A1CCADE6DC9:s,7A476A9766579BFD:p,"
    // Pictures (:f): the legal splash at start, one full-screen picture kept at 16:9 (spl1); the loading
    // screen, shown from a capture of its own first frames (a copy of a copy: squeezed twice it ended a
    // quarter wide, wload32log), drawn across as it is; its spinner inset at its place in the 16:9 middle.
    // The vertex shader is the bloom chain's too, so only with this pixel shader.
    "2C53E1A563484076/6E57A6E305D5D69B:f,"
    // The HUD's rear-view mirror (hood / bumper views): its 384 x 128 picture (own projection, not widened)
    // put on screen in screen pixels; only drawn in those views (wdl_e0_16x9 frames 10182 / 10840). Centred.
    "FD5E9BBE6622BCC5/FD103DDE03710DCB:c";

double g_camera_aspect = 0.0;  // the aspect given to the game's 16:9 cameras (0 = unchanged)
std::atomic<uint32_t> g_main_camera{0};  // the last camera whose 16:9 aspect was replaced (the 3D view's)
bool g_wide = false;           // the 2D layer is placed for a wide picture
bool g_tall = false;           // ... for a taller one (16:10)
bool g_hud_on_screen = false;  // only a HUD is drawn (forza3_ui_scenes)

// The game's "nopvs" option byte, read into every track load (sub_8226F5A0).
uint8_t* g_nopvs = nullptr;
uint8_t g_nopvs_stock = 0;
void ApplyScenery() {
  if (g_nopvs) {
    *g_nopvs = g_wide && REXCVAR_GET(wide_scenery) ? 1 : g_nopvs_stock;
  }
}

// The HUD's corner pieces to the wide picture's sides while only the HUD is on screen.
void ApplyHudPlacement() {
  const bool on = g_wide && g_hud_on_screen && REXCVAR_GET(wide_hud);
  rex::cvar::SetFlagByName("ui_wide_hud", on ? "true" : "false");
}

double ParseAspect(std::string text) {
  for (auto& c : text) {
    c = char(std::tolower(static_cast<unsigned char>(c)));
  }
  if (text.empty() || text == "16:9" || text == "original") {
    return 0.0;
  }
  if (text == "auto") {
    const auto displays = rex::ui::EnumerateDisplays();
    if (displays.empty()) {
      return 0.0;
    }
    int index = rex::cvar::Query<int32_t>("monitor") - 1;
    if (index < 0 || index >= int(displays.size())) {
      index = 0;
    }
    const auto& d = displays[size_t(index)];
    return d.width > 0 && d.height > 0 ? double(d.width) / double(d.height) : 0.0;
  }
  // "21:9" is the marketing name of 64:27 (2560 x 1080) displays.
  if (text == "21:9") {
    return 64.0 / 27.0;
  }
  const size_t colon = text.find(':');
  if (colon == std::string::npos) {
    return 0.0;
  }
  try {
    const double w = std::stod(text.substr(0, colon));
    const double h = std::stod(text.substr(colon + 1));
    return w > 0.0 && h > 0.0 ? w / h : 0.0;
  } catch (...) {
    return 0.0;
  }
}
}  // namespace

namespace forza3 {
double WideAspect() {
  const double a = ParseAspect(REXCVAR_GET(aspect_ratio));
  // Only wider than 16:9 (narrower shapes are shown with bars, as the console does), up to 32:9.
  return a > kGameAspect + 0.01 ? std::min(a, 32.0 / 9.0) : 0.0;
}

double TallAspect() {
  const double a = ParseAspect(REXCVAR_GET(aspect_ratio));
  return a >= 1.6 - 0.005 && a < kGameAspect - 0.01 ? a : 0.0;
}

bool ApplyWideScreenSettings() {
  const double a = WideAspect(), t = TallAspect();
  g_camera_aspect = a > 0.0 ? a : t;
  g_wide = a > 0.0;
  g_tall = t > 0.0;
  ApplyHudPlacement();
  ApplyScenery();
  rex::cvar::SetFlagByName("ui_squeeze_y", "1");
  rex::cvar::SetFlagByName("draw_resolution_scale_y_factor", "1");
  if (t > 0.0) {
    // 16:10: as many pixels across as at 16:9, more lines (720 x 1.111 -> 800 at 1280 x 720).
    rex::cvar::SetFlagByName("draw_resolution_scale_x_factor", "1");
    const bool ok = rex::cvar::SetFlagByName("draw_resolution_scale_y_factor",
                                             REXCVAR_GET(forza3_debug_tall_line_scale) ? std::to_string(kGameAspect / t)
                                                                                       : std::string("1")) &&
                    rex::cvar::SetFlagByName("ui_squeeze_vs", kUiVertexShaders) &&
                    rex::cvar::SetFlagByName("ui_squeeze_x", "1") &&
                    rex::cvar::SetFlagByName("ui_squeeze_y", std::to_string(t / kGameAspect)) &&
                    rex::cvar::SetFlagByName("ui_wide_fill", REXCVAR_GET(forza3_debug_tall_fill) ? "true" : "false") &&
                    rex::cvar::SetFlagByName("present_display_aspect", std::to_string(t)) &&
                    rex::cvar::SetFlagByName("draw_watch_vs", "");
    REXLOG_INFO("forza3: tall picture {:.3f}:1 (3D cameras Vert+, menus and HUD at 16:9){}", t,
                ok ? "" : " - the GPU settings for it are missing");
    return ok;
  }
  if (a <= 0.0) {
    rex::cvar::SetFlagByName("ui_squeeze_vs", "");
    rex::cvar::SetFlagByName("ui_wide_fill", "false");
    rex::cvar::SetFlagByName("ui_squeeze_x", "1");
    rex::cvar::SetFlagByName("present_display_aspect", "0");
    rex::cvar::SetFlagByName("draw_resolution_scale_x_factor", "1");
    rex::cvar::SetFlagByName("draw_watch_vs", "");
    return false;
  }
  // More pixels across than down (the X scale rounded up): 21:9 at 1280 x 720 draws 2560 x 720.
  rex::cvar::SetFlagByName("draw_resolution_scale_x_factor", std::to_string(a / kGameAspect));
  const bool ok = rex::cvar::SetFlagByName("ui_squeeze_vs", kUiVertexShaders) &&
                  rex::cvar::SetFlagByName("ui_squeeze_x", std::to_string(kGameAspect / a)) &&
                  rex::cvar::SetFlagByName("ui_wide_fill", "true") &&
                  // Corner pieces only: the hint line's "Use" (centre at -0.30) stayed behind with 0.25 (wd_e0).
                  rex::cvar::SetFlagByName("ui_wide_hud_zone", "0.42") &&
                  rex::cvar::SetFlagByName("present_display_aspect", std::to_string(a)) &&
                  rex::cvar::SetFlagByName("draw_watch_vs", a > kCockpitAspect + 0.01 ? kHandsVertexShaders : "");
  REXLOG_INFO("forza3: wide picture {:.3f}:1 (3D cameras Hor+, menus and HUD at 16:9){}", a,
              ok ? "" : " - the GPU settings for it are missing");
  return ok;
}
void SetHudOnScreen(bool hud_only) {
  g_hud_on_screen = hud_only;
  ApplyHudPlacement();
}
}  // namespace forza3

// CPresentationCamera (vtable 0x821027C4): SetAspectRatio stores f1 at +256 and sets the dirty byte at
// +464. The 3D views use 16:9; reflections (1), shadows (4.5) and the like keep theirs.
REX_HOOK_RAW(sub_8284DD08) {
  if (REXCVAR_GET(forza3_debug_log_camera)) {
    REXLOG_INFO("cam {:08X} aspect {}", ctx.r3.u32, ctx.f1.f64);
  }
  if (g_camera_aspect > 0.0 && std::abs(ctx.f1.f64 - kGameAspect) < 0.001) {
    ctx.f1.f64 = g_camera_aspect;
    g_main_camera.store(ctx.r3.u32, std::memory_order_relaxed);
  }
  __imp__sub_8284DD08(ctx, base);
}

// The game's options object (sub_82210D10 returns it; its option table, sub_8225EF78, reads a debug file the
// retail game doesn't have): "nopvs" is its byte +1522, read into every track load (sub_8226F5A0).
REX_HOOK_RAW(sub_82210D10) {
  __imp__sub_82210D10(ctx, base);
  if (!g_nopvs && ctx.r3.u32) {
    g_nopvs = base + ctx.r3.u32 + 1522;
    g_nopvs_stock = *g_nopvs;
    ApplyScenery();
    REXLOG_INFO("forza3: track visibility lists {} on wide pictures (nopvs at {:08X}, stock {})",
                REXCVAR_GET(wide_scenery) ? "off" : "kept", ctx.r3.u32 + 1522, g_nopvs_stock);
  }
}

// Track load (reads the nopvs byte into its parameters): the current picture shape and setting first.
REX_HOOK_RAW(sub_8226F5A0) {
  ApplyScenery();
  __imp__sub_8226F5A0(ctx, base);
}

// CPresentationCamera's perspective frustum planes (+272): f1 field of view, f2 aspect (study: does widening it
// change what is culled at the sides?).
REXCVAR_DEFINE_DOUBLE(forza3_debug_frustum_aspect_scale, 1.0, "Forza 3/Debug",
                      "Testing: multiply the aspect of the camera frustum planes by this")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REX_HOOK_RAW(sub_82855918) {
  const double s = REXCVAR_GET(forza3_debug_frustum_aspect_scale);
  if (s != 1.0) {
    ctx.f2.f64 *= s;
  }
  __imp__sub_82855918(ctx, base);
}

// CPresentationCamera four floats at +240 (study: the view rectangle?), logged with forza3_debug_log_camera.
REX_HOOK_RAW(sub_8284DD20) {
  if (REXCVAR_GET(forza3_debug_log_camera)) {
    REXLOG_INFO("cam {:08X} rect {} {} {} {}", ctx.r3.u32, ctx.f1.f64, ctx.f2.f64, ctx.f3.f64, ctx.f4.f64);
  }
  __imp__sub_8284DD20(ctx, base);
}

// CPresentationCamera field of view (+260, degrees, vertical), logged with forza3_debug_log_camera (study: the
// cockpit and mirror cameras at wide shapes).
// Wide pictures past 21:9, cockpit view (the driver's hands drawn in the last 150 ms): the 3D view's vertical
// field of view narrowed so its width is the 21:9 view's (wide_cockpit).
REX_HOOK_RAW(sub_8284DC58) {
  static uint64_t last_count = 0;
  static int64_t last_hands_ms = -1000000;
  const double a = g_camera_aspect;
  const uint64_t count = a > kCockpitAspect + 0.01 ? uint32_t(rex::cvar::Query<int32_t>("draw_watch_count")) : 0;
  const int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(
                          std::chrono::steady_clock::now().time_since_epoch())
                          .count();
  if (count != last_count) {
    last_count = count;
    last_hands_ms = now;
  }
  if (a > kCockpitAspect + 0.01 && REXCVAR_GET(wide_cockpit) && now - last_hands_ms < 150 &&
      ctx.r3.u32 == g_main_camera.load(std::memory_order_relaxed) && ctx.f1.f64 > 1.0 && ctx.f1.f64 < 170.0) {
    constexpr double kDeg = 3.14159265358979323846 / 180.0;
    ctx.f1.f64 = 2.0 * std::atan(std::tan(ctx.f1.f64 * kDeg * 0.5) * kCockpitAspect / a) / kDeg;
  }
  // 16:10: the 3D view's vertical field of view widened so its width stays the 16:9 one (Vert+).
  if (g_tall && ctx.r3.u32 == g_main_camera.load(std::memory_order_relaxed) && ctx.f1.f64 > 1.0 &&
      ctx.f1.f64 < 170.0) {
    constexpr double kDeg = 3.14159265358979323846 / 180.0;
    ctx.f1.f64 = 2.0 * std::atan(std::tan(ctx.f1.f64 * kDeg * 0.5) * kGameAspect / a) / kDeg;
  }
  if (REXCVAR_GET(forza3_debug_log_camera)) {
    REXLOG_INFO("cam {:08X} fov {}{}", ctx.r3.u32, ctx.f1.f64, now - last_hands_ms < 150 ? " (hands)" : "");
  }
  __imp__sub_8284DC58(ctx, base);
}
