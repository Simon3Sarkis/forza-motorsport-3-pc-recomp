// forza3 - which UI scenes are on screen, for the wide picture's HUD placement (forza3_widescreen.cpp).
//
// The UI manager updates each active scene through sub_826FF8B0 (r3 = the scene; it calls the scene's vtable
// +8, which refreshes what the scene shows), once per frame (slots3 log); the engine draws the scenes' presentations
// (scene +8) after that, in sub_82703C18. "Drawn" below means active. A race shows only CHud (vtable 0x8201BC44); the pre-race menu
// (CPreRace 0x820294C4), the pause menu (CPauseMenu 0x82027F64) and the other menus are scenes of their own
// drawn with it or instead of it (a race session also draws 0x820217E4 throughout). While nothing but a HUD
// is drawn, the SDK keeps the HUD's corner pieces at the wide picture's sides (ui_wide_hud); with any other
// scene on screen the 2D layer stays as laid out.
// The flag follows the guest's frames, so a change shows up to a frame or two late (fades, not seen).
//
// Slots of the scene classes (CForzaUIScene vtable 0x8201AC74; slots1/slots2 logs): +4 deactivate
// (manager sub_827039D0), +8 refresh (sub_826FF8B0), +20 activate (sub_82362CD8), +36 update each frame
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
#include "forza3_frame_pacing.h"
#include "forza3_keys.h"
#include "forza3_menu_mouse.h"
#include "forza3_pause.h"
#include "forza3_perf_overlay.h"
#include "forza3_widescreen.h"

REXCVAR_DEFINE_INT32(forza3_debug_pause_hide, 1, "Forza 3/Debug",
                     "How our pause menu hides the game's scenes: 1 = the presentation's byte 876, 2 = byte 877, 3 = both, "
                     "0 = not at all");

REXCVAR_DEFINE_BOOL(forza3_debug_log_scenes, false, "Forza 3/Debug",
                    "Log the set of UI scenes drawn (vtables) whenever it changes");

REXCVAR_DEFINE_STRING(forza3_debug_scene, "", "Forza 3/Debug",
                      "Set by the game while an input script runs, never read by it: the UI scenes on screen (vtables, a space "
                      "before and after each). For the script's waitset / pressuntilset");
REXCVAR_DEFINE_INT32(forza3_debug_race_frames, 0, "Forza 3/Debug",
                     "Set by the game while an input script runs, never read by it: guest frames with the race HUD up and "
                     "nothing over it, since it last came up. For the script's require");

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

// Questions that A answers, some of which sell, delete, overwrite, quit or upload. A left click anywhere used to be
// their YES; now only Enter / A is (forza3_keys.cpp). A box with one answer isn't a question: a click closes it.
constexpr uint32_t kQuestions[] = {
    0x8201BD74,  // CPopupMsgBox
    0x8201BDFC,  // CPopupCalendarMsgBox
    0x8201AD94,  // CPopupGeneralMsgBox
    0x8202E8C4,  // UpgradeCar::CConfirm
    0x8202904C, 0x8201CC14, 0x8201CB8C,  // CPopupSaveData, ...Full, ...Small
    0x8201B62C,  // CPopupMaxFile
    0x8201B494, 0x8201D09C,  // CPopupUploadWMVConfirm, CPopupUploadWMV
    0x8201CA74, 0x8201C9EC, 0x8201C7CC, 0x8201C854, 0x8201C964,  // layer group, livery, photo, replay, tuning upload
};

uint32_t Load32(const uint8_t* base, uint32_t a) {
  return __builtin_bswap32(*reinterpret_cast<const uint32_t*>(base + a));
}

// A message box with A (OK) as its only answer. The answers: CPopupMsgBox and its calendar version keep {button, answer}
// pairs at +352 and their number at +384 (sub_823CBE28); CPopupGeneralMsgBox reads its message's list (scene +184: first
// +36, end +40, 44 bytes each, the button first, 0 = A; sub_823BDBC8). The other classes: always a question.
bool OnlyOk(const uint8_t* base, uint32_t scene, uint32_t vtable) {
  if (vtable == 0x8201BD74 || vtable == 0x8201BDFC) {
    return Load32(base, scene + 384) == 1 && Load32(base, scene + 352) == 0x40;  // the game's code for A
  }
  if (vtable == 0x8201AD94) {
    const uint32_t message = Load32(base, scene + 184);
    if (!message) return false;
    const uint32_t first = Load32(base, message + 36), end = Load32(base, message + 40);
    return first && end - first == 44 && Load32(base, first) == 0;
  }
  return false;
}

std::mutex g_mutex;
std::set<uint32_t> g_frame;  // vtables of the scenes drawn so far this frame
std::set<uint32_t> g_frame_scenes;  // the scenes themselves: two of one class can be up (a box over a box)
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
  // Test runs: where the game is.
  static const bool scripted = !rex::cvar::Query<std::string>("input_script").empty();
  if (scripted) {
    static int race_frames = 0;
    if (g_frame != g_last) {
      std::string list = " ";
      for (uint32_t v : g_frame) list += fmt::format("{:08X} ", v);
      rex::cvar::SetFlagByName("forza3_debug_scene", list);
    }
    const int before = race_frames;
    race_frames = driving ? race_frames + 1 : 0;
    if (race_frames % 30 == 1 || (before && !race_frames)) {
      rex::cvar::SetFlagByName("forza3_debug_race_frames", std::to_string(race_frames));
    }
  }
  // Driving: the race HUD or telemetry, with nothing but 0x820217E4 (not the replay HUD: menu keys).
  forza3::SetDrivingOnScreen(driving);
  // Menus: any scene that isn't part of the running race (a race with its HUD off still draws the hint line).
  bool menus = false;
  for (uint32_t v : g_frame) {
    menus = menus || !(IsHud(v) || v == kTelemetry || v == kRewind);
  }
  forza3::SetMenusOnScreen(menus);
  forza3::NotePauseFrame(g_frame.count(kPause) != 0, driving);
  forza3::EndBoxFrame();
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
  g_frame_scenes.clear();
  if (hud_only != g_hud_only) {
    g_hud_only = hud_only;
    forza3::SetHudOnScreen(hud_only);
  }
}
}  // namespace

namespace {
// Hides a scene by the two flags its presentation (Anark, vtable 0x8209FA90) has, those the manager sets when it closes
// a scene (sub_827039D0: vtable +88 sets byte 876, +96 byte 877). Skipping sub_826FF8B0 instead doesn't hide anything
// and leaves the scene's contents empty (the pause menu's standings, run pause1).
std::set<uint32_t> g_hidden_scenes;  // those hidden here; guest thread only
void SetSceneHidden(uint8_t* base, uint32_t scene, bool hidden) {
  if (!hidden && !g_hidden_scenes.count(scene)) return;
  const uint32_t presentation = __builtin_bswap32(*reinterpret_cast<uint32_t*>(base + scene + 8));
  if (!presentation || __builtin_bswap32(*reinterpret_cast<uint32_t*>(base + presentation)) != 0x8209FA90) return;
  const int32_t how = hidden ? REXCVAR_GET(forza3_debug_pause_hide) : 0;
  base[presentation + 876] = (how & 1) ? 1 : 0;
  base[presentation + 877] = (how & 2) ? 1 : 0;
  if (hidden) g_hidden_scenes.insert(scene);
  else g_hidden_scenes.erase(scene);
}
}  // namespace

bool forza3::IsQuestionClass(uint32_t vtable) {
  for (uint32_t v : kQuestions) {
    if (v == vtable) return true;
  }
  return false;
}

REX_HOOK_RAW(sub_826FF8B0) {
  bool hidden = false, box = false, only_ok = false;
  if (const uint32_t scene = ctx.r3.u32) {
    const uint32_t vtable = __builtin_bswap32(*reinterpret_cast<uint32_t*>(base + scene));
    std::lock_guard lock(g_mutex);
    if (g_frame_scenes.count(scene)) {
      EndFrame();  // a scene drawn again: the next frame
    }
    g_frame_scenes.insert(scene);
    g_frame.insert(vtable);
    box = forza3::IsQuestionClass(vtable);
    only_ok = box && OnlyOk(base, scene, vtable);
    hidden = forza3::HidesPauseScene(vtable);  // a pause menu of ours is up instead
  }
  if (box) forza3::NoteBox(ctx, base, ctx.r3.u32, only_ok);
  if (const uint32_t scene = ctx.r3.u32) SetSceneHidden(base, scene, hidden);
  __imp__sub_826FF8B0(ctx, base);
}
