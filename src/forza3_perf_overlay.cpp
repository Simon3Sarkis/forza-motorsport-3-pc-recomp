// forza3 - Forza 3's look for the SDK's performance overlay (rex/ui/overlay/perf_overlay.h): the theme from
// the race HUD's own panels and the screen areas the game's HUD uses, per screen kind and picture shape, so the
// overlay never covers it. Values: NOTES "Performance overlay groundwork" (measured on 1280 x 720 pictures).
// The font: the SDK's plain one for now (the game's faces are triangle meshes in Fonts.zip; NOTES "Font").

#include "forza3_perf_overlay.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <vector>

#include <rex/cvar.h>
#include <rex/ui/overlay/perf_overlay.h>

#include "forza3_widescreen.h"

REXCVAR_DEFINE_INT32(forza3_overlay_screen, -1, "Forza 3/Debug",
                     "Testing: the screen kind the performance overlay keeps clear of: -1 = the game's, 0 menus, "
                     "1 race, 2 telemetry, 3 rewind, 4 pause, 5 photo mode, 6 pre-race, 7 replay")
    .range(-1, 7)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace forza3 {
namespace {

namespace po = rex::ui::perf_overlay;

std::atomic<OverlayScreen> g_screen{OverlayScreen::kMenus};
std::atomic<int64_t> g_screen_ms{0};

int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

enum class Anchor { kMiddle, kLeft, kRight };
struct Area {
  float x0, y0, x1, y1;
  Anchor anchor = Anchor::kMiddle;  // left / right: a race HUD corner piece (to the sides with wide_hud)
};

// Fractions of the 16:9 picture.
const std::vector<Area> kRace = {
    {0.04f, 0.03f, 0.28f, 0.11f, Anchor::kLeft},   // place
    {0.74f, 0.03f, 0.95f, 0.15f, Anchor::kRight},  // laps, race and lap time
    {0.04f, 0.74f, 0.21f, 0.94f, Anchor::kLeft},   // track map
    {0.78f, 0.69f, 0.96f, 0.97f, Anchor::kRight},  // speedometer
    {0.90f, 0.57f, 0.96f, 0.68f},                  // start countdown
    {0.32f, 0.92f, 0.68f, 0.98f},                  // hint line
    {0.81f, 0.08f, 1.00f, 0.26f, Anchor::kRight},  // rear-view mirror (cockpit view)
};
const std::vector<Area> kTelemetry = {
    {0.05f, 0.04f, 0.95f, 0.11f}, {0.05f, 0.11f, 0.17f, 0.90f},
    {0.83f, 0.11f, 0.95f, 0.72f}, {0.05f, 0.90f, 0.95f, 0.97f},
};
const std::vector<Area> kRewind = {{0.03f, 0.93f, 0.96f, 0.99f}};
const std::vector<Area> kPause = {
    {0.05f, 0.06f, 0.27f, 0.13f}, {0.06f, 0.27f, 0.25f, 0.66f},
    {0.28f, 0.23f, 0.95f, 0.66f}, {0.06f, 0.91f, 0.30f, 0.96f},
};
const std::vector<Area> kPhoto = {
    {0.04f, 0.10f, 0.08f, 0.98f}, {0.92f, 0.10f, 0.96f, 0.98f},
    {0.04f, 0.10f, 0.96f, 0.15f}, {0.04f, 0.92f, 0.96f, 0.99f},
};
const std::vector<Area> kPreRace = {{0.03f, 0.06f, 0.25f, 0.90f}, {0.03f, 0.95f, 0.20f, 0.99f}};
const std::vector<Area> kMenus = {{0.03f, 0.90f, 0.60f, 0.98f}, {0.00f, 0.00f, 0.70f, 0.12f}};

void HudAreas(const po::Screen& screen, std::vector<po::Rect>& out) {
  OverlayScreen kind = g_screen.load(std::memory_order_relaxed);
  if (const int forced = REXCVAR_GET(forza3_overlay_screen); forced >= 0) {
    kind = OverlayScreen(forced);
  } else if (NowMs() - g_screen_ms.load(std::memory_order_relaxed) > 300) {
    kind = OverlayScreen::kMenus;  // no scene drawn: a movie or a loading screen
  }
  const std::vector<Area>* list = &kMenus;
  switch (kind) {
    case OverlayScreen::kRace:
    case OverlayScreen::kReplay: list = &kRace; break;
    case OverlayScreen::kTelemetry: list = &kTelemetry; break;
    case OverlayScreen::kRewind: list = &kRewind; break;
    case OverlayScreen::kPause: list = &kPause; break;
    case OverlayScreen::kPhoto: list = &kPhoto; break;
    case OverlayScreen::kPreRace: list = &kPreRace; break;
    default: break;
  }
  // Wide pictures: the 2D layer is 16:9 in the middle (s = (16/9) / shape); with wide_hud the race HUD's
  // corner pieces keep their distance to the nearer side instead (NOTES "Other shapes").
  const double wide = WideAspect(), tall = TallAspect();
  const float s = wide > 0.0 ? float((16.0 / 9.0) / wide) : 1.0f;
  const bool corners = wide > 0.0 && rex::cvar::Query<bool>("ui_wide_hud");
  for (const Area& a : *list) {
    float x0, x1;
    if (corners && a.anchor == Anchor::kLeft) {
      x0 = a.x0 * s, x1 = a.x1 * s;
    } else if (corners && a.anchor == Anchor::kRight) {
      x0 = 1.0f - (1.0f - a.x0) * s, x1 = 1.0f - (1.0f - a.x1) * s;
    } else {
      x0 = 0.5f + (a.x0 - 0.5f) * s, x1 = 0.5f + (a.x1 - 0.5f) * s;
    }
    // 16:10: the 2D layer is 16:9 in the middle of the picture's height (ty = shape / (16/9)).
    const float ty = tall > 0.0 ? float(tall / (16.0 / 9.0)) : 1.0f;
    out.push_back(screen.Picture(x0, 0.5f + (a.y0 - 0.5f) * ty, x1, 0.5f + (a.y1 - 0.5f) * ty));
  }
}

struct Setup {
  Setup() {
    // The race HUD's panels: white, see-through, square, a thin black edge; black capitals (NOTES "Theme").
    po::Theme theme;
    theme.box = 0xFFFFFFE6;
    theme.border = 0x000000FF;
    theme.text = 0x000000FF;
    theme.label = 0x000000B0;
    theme.graph_line = 0x000000FF;
    theme.graph_fill = 0x00000020;
    theme.graph_target = 0xF80000FF;  // the tach's red
    theme.graph_spike = 0xA81010FF;
    // Sizes of a 1080-line output: the race time's capitals are 0.018 of the height, the "LAPS" label's 0.015
    // (line heights about 1.6 times the capitals).
    theme.text_size = 31.0f;
    theme.small_text_size = 26.0f;
    theme.border_width = 1.5f;  // 1 px at 720p
    theme.corner_radius = 0.0f;
    theme.padding_x = 8.0f;     // 0.007 of the height
    theme.padding_y = 4.0f;
    theme.line_gap = 3.0f;
    theme.margin = 32.0f;       // the HUD's own margin, 0.03 of the height
    theme.graph_width = 200.0f;
    theme.graph_height = 40.0f;
    theme.uppercase = true;
    theme.corner = 0;           // top right
    po::SetTheme(theme);
    po::SetHudAreasCallback(HudAreas);
  }
} g_setup;

}  // namespace

void SetOverlayScreen(OverlayScreen screen) {
  g_screen.store(screen, std::memory_order_relaxed);
  g_screen_ms.store(NowMs(), std::memory_order_relaxed);
}

}  // namespace forza3
