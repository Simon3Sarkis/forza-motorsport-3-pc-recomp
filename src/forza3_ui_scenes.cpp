// forza3 - which UI scenes are on screen, for the wide picture's HUD placement (forza3_widescreen.cpp).
//
// The UI manager draws each active scene through sub_826FF8B0 (r3 = the scene; it calls the scene's vtable
// +8), once per frame (slots3 log): a race shows only CHud (vtable 0x8201BC44); the pre-race menu
// (CPreRace 0x820294C4), the pause menu (CPauseMenu 0x82027F64) and the other menus are scenes of their own
// drawn with it or instead of it (a race session also draws 0x820217E4 throughout). While nothing but a HUD
// is drawn, the SDK keeps the HUD's corner pieces at the wide picture's sides (ui_wide_hud); with any other
// scene on screen the 2D layer stays as laid out.
// The flag follows the guest's frames, so a change shows up to a frame or two late (fades, not seen).
//
// Slots of the scene classes (CForzaUIScene vtable 0x8201AC74; slots1/slots2 logs): +4 deactivate
// (manager sub_827039D0), +8 draw (sub_826FF8B0), +20 activate (sub_82362CD8), +36 update each frame
// (sub_826FFAE8), +68 popup answer, +0 events.

#include <cstdint>
#include <mutex>
#include <set>
#include <string>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/func.h>

#include "generated/default/forza3_init.h"
#include "forza3_keys.h"
#include "forza3_perf_overlay.h"
#include "forza3_widescreen.h"

REXCVAR_DEFINE_BOOL(forza3_debug_log_scenes, false, "Forza 3/Debug",
                    "Log the set of UI scenes drawn (vtables) whenever it changes");

namespace {
// Scenes of a race (hudsc1 log, tests/input/hud_map.txt; NOTES "HUD map"):
constexpr uint32_t kHud = 0x8201BC44;        // CHud: place, laps, map, speedometer
constexpr uint32_t kReplayHud = 0x82029A64;  // CReplayHud
constexpr uint32_t kRaceHints = 0x820217E4;  // drawn all through a race session (pre-race, race, pause, photo
                                             // mode); not yet named: most likely the hint line ("Use BACK to
                                             // rewind the race") at the bottom
constexpr uint32_t kTelemetry = 0x8201D124;  // d-pad telemetry (drawn instead of CHud, still driving)
constexpr uint32_t kRewind = 0x82026FFC;     // rewinding (BACK)
constexpr uint32_t kPause = 0x82027F64;      // CPauseMenu
constexpr uint32_t kPhoto = 0x820282E4;      // photo mode
constexpr uint32_t kPreRace = 0x820294C4;    // CPreRace
// Scenes that are a HUD over the race (with the hint line).
constexpr uint32_t kHudScenes[] = {kHud, kReplayHud, kRaceHints};

std::mutex g_mutex;
std::set<uint32_t> g_frame;  // vtables of the scenes drawn so far this frame
std::set<uint32_t> g_last;   // the previous frame's
bool g_hud_only = false;

bool IsHud(uint32_t vtable) {
  for (uint32_t v : kHudScenes) {
    if (v == vtable) {
      return true;
    }
  }
  return false;
}

// A frame's scenes are known: only HUDs drawn -> the HUD to the sides.
void EndFrame() {
  bool hud_only = g_frame.count(kHud) || g_frame.count(kReplayHud);
  bool driving = g_frame.count(kHud) || g_frame.count(kTelemetry);
  for (uint32_t v : g_frame) {
    hud_only = hud_only && IsHud(v);
    driving = driving && (v == kHud || v == kRaceHints || v == kTelemetry);
  }
  if (REXCVAR_GET(forza3_debug_log_scenes) && g_frame != g_last) {
    std::string list;
    for (uint32_t v : g_frame) {
      list += fmt::format(" {:08X}", v);
    }
    REXLOG_INFO("scenes drawn:{}{}", list, hud_only ? " (HUD only)" : "");
  }
  // Driving: the race HUD or telemetry, with nothing but 0x820217E4 (not the replay HUD: menu keys).
  forza3::SetDrivingOnScreen(driving);
  // The screen kind, for the performance overlay's HUD areas (the most specific scene wins).
  using forza3::OverlayScreen;
  OverlayScreen kind = OverlayScreen::kMenus;
  if (g_frame.count(kPause)) kind = OverlayScreen::kPause;
  else if (g_frame.count(kPhoto)) kind = OverlayScreen::kPhoto;
  else if (g_frame.count(kPreRace)) kind = OverlayScreen::kPreRace;
  else if (g_frame.count(kRewind)) kind = OverlayScreen::kRewind;
  else if (g_frame.count(kTelemetry)) kind = OverlayScreen::kTelemetry;
  else if (g_frame.count(kReplayHud)) kind = OverlayScreen::kReplay;
  else if (g_frame.count(kHud)) kind = OverlayScreen::kRace;
  forza3::SetOverlayScreen(kind);
  g_last = g_frame;
  g_frame.clear();
  if (hud_only != g_hud_only) {
    g_hud_only = hud_only;
    forza3::SetHudOnScreen(hud_only);
  }
}
}  // namespace

REX_HOOK_RAW(sub_826FF8B0) {
  if (const uint32_t scene = ctx.r3.u32) {
    const uint32_t vtable = __builtin_bswap32(*reinterpret_cast<uint32_t*>(base + scene));
    std::lock_guard lock(g_mutex);
    if (g_frame.count(vtable)) {
      EndFrame();  // a scene drawn again: the next frame
    }
    g_frame.insert(vtable);
  }
  __imp__sub_826FF8B0(ctx, base);
}
