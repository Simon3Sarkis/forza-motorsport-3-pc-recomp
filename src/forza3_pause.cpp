// forza3 - hooks for a pause menu of our own over the game's (switch: forza3_pause_menu, off).
//
// The game's pause screen (CPauseMenu, screen 95, vtable 0x82027F64; NOTES "Pause menu map") stays open under ours,
// so pausing, its questions (RESTART, QUIT RACE), photo mode and rewind stay the game's:
// - Its scene is hidden but goes on being refreshed (forza3_ui_scenes.cpp asks HidesPauseScene), from its first frame
//   on, and so are the race's HUD and hint line behind our menu.
// - Its input function sub_823B26A0 runs every frame the screen has the focus. While ours is on, the game's reading
//   of START, B and the list is left out there, and a row chosen in ours goes to the screen's own event function
//   (sub_823B4848, kind 2) with that row's place in the list.
// - When one of the game's questions or pages closes, sub_823B26A0 runs again: our menu opens again.
// Split screen has a pause screen of its own (CPauseSplitscreen) and keeps it.
// Run pause1 (Deck, 2026-12-22, stand-in): HUD, RESTART (answered no), RESUME and opening again work; the hiding didn't.

#include "forza3_pause.h"

#include <atomic>
#include <chrono>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/func.h>

#include "generated/default/forza3_init.h"

REXCVAR_DEFINE_BOOL(forza3_pause_menu, false, "Forza 3",
                    "Our own pause menu in place of the game's, with the PC settings in it (off = the game's)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_STRING(forza3_debug_pause_rows, "", "Forza 3/Debug",
                      "Testing the pause hooks without the menu: with forza3_pause_menu on, a stand-in that draws "
                      "nothing and chooses these item numbers one after another, 3 s after each opening (5,2,0)");

namespace {
constexpr uint32_t kPauseScene = 0x82027F64;  // CPauseMenu
constexpr uint32_t kHudScene = 0x8201BC44;    // CHud
constexpr uint32_t kHintScene = 0x820217E4;   // the race's hint line
constexpr uint32_t kNoRow = 0xFFFFFFFFu;
constexpr uint32_t kResumeItem = 0, kLeaveItem = 7, kQuitItem = 8, kPcSettingsItem = 9;
// The screen reads its input a few more times after a question's YES has started to close it: ours opens again only
// after it has had the focus this many frames in a row.
constexpr uint32_t kFocusFrames = 6;
// The pause scene gone this many frames with ours still up: the game left the pause by itself.
constexpr uint32_t kGoneFrames = 6;

std::mutex g_host_mutex;
forza3::PauseMenuHost g_host;
std::atomic<bool> g_has_host{false};
std::atomic<uint32_t> g_chosen{kNoRow};

// Guest thread only.
std::vector<uint32_t> g_rows;      // the list's items, in its order
std::vector<std::string> g_labels;  // and their texts
bool g_first_open = false;     // the screen was just set up: open at once
bool g_raced = true;           // the race ran since the menu was last opened (a page of the game's rebuilds the screen too)
bool g_leaving = false;        // RESUME was sent: don't open again
uint32_t g_focus_frames = 0;
uint32_t g_gone_frames = 0;

std::atomic<bool> g_can_pause{true};  // of the pause screen built last

// In a race that can't be paused (a network game) the game's own screen stays: its list goes on changing, and ours would keep
// the game's input. In split screen too: that is another screen (CPauseSplitscreen).
bool On() {
  return g_has_host.load(std::memory_order_acquire) && REXCVAR_GET(forza3_pause_menu) && g_can_pause.load(std::memory_order_relaxed);
}

forza3::PauseMenuHost Host() {
  std::lock_guard lock(g_host_mutex);
  return g_host;
}

bool HostUp() {
  const auto host = Host();
  return host.up && host.up();
}

const char* Label(uint32_t item) {
  switch (item) {
    case 0: return "RESUME";
    case 1: return "TUNING";
    case 2: return "RESTART";
    case 3: return "PHOTO MODE";
    case 4: return "AUDIO";
    case 5: return "HUD";
    case 6: return "REWIND";
    case 7: return "QUIT RACE";
    case 8: return "QUIT";
    default: return "";
  }
}

// The menu's font has the letters of western Europe (up to U+00FF); a row in Polish, Russian, Japanese, Korean or Chinese
// would show empty boxes and stays English.
bool CanDraw(const std::string& utf8) {
  for (const char c : utf8) {
    if (uint8_t(c) > 0xC3) return false;
  }
  return !utf8.empty();
}

std::vector<forza3::PauseRow> Rows() {
  using Place = forza3::PauseRow::Place;
  std::vector<forza3::PauseRow> rows;
  for (size_t i = 0; i < g_rows.size(); ++i) {
    const uint32_t item = g_rows[i];
    if (item == kPcSettingsItem) continue;  // our menu has the settings in it
    const Place place = item == kResumeItem  ? Place::kResume
                        : item == kLeaveItem ? Place::kLeave
                        : item == kQuitItem  ? Place::kQuit
                                             : Place::kGame;
    rows.push_back({item, CanDraw(g_labels[i]) ? g_labels[i] : Label(item), place});
  }
  return rows;
}

forza3::PauseStandings Standings(PPCContext& ctx, uint8_t* base, uint32_t screen) {
  auto standings = forza3::ReadPauseStandings(ctx, base, screen);
  const char* const kTitles[] = {"pl", "driver", "class", "car", standings.point_to_point ? "% complete" : "best lap", "total"};
  for (size_t i = 0; i < standings.titles.size(); ++i) {
    if (!CanDraw(standings.titles[i])) standings.titles[i] = kTitles[i];
  }
  for (auto& row : standings.rows) {
    if (!CanDraw(row.place)) row.place = std::to_string(row.place_number);  // Korean, Chinese
    // A total without a time is a word of the game's.
    if (!row.total.empty() && !CanDraw(row.total)) row.total = row.eliminated ? "Eliminated" : "DNF";
    for (std::string* text : {&row.driver, &row.car, &row.best_lap}) {
      if (!text->empty() && !CanDraw(*text)) *text = "---";
    }
  }
  return standings;
}
}  // namespace

namespace {
// The stand-in of forza3_debug_pause_rows. Everything runs on the guest thread; `up` is read from any.
struct TestHost {
  std::string rows;
  std::atomic<bool> up{false};
  std::chrono::steady_clock::time_point opened;
};
TestHost g_test;

void StartTestHost() {
  g_test.rows = REXCVAR_GET(forza3_debug_pause_rows);
  if (g_test.rows.empty()) return;
  forza3::PauseMenuHost host;
  host.open = [](std::vector<forza3::PauseRow> rows, forza3::PauseStandings, bool) {
    std::string list;
    for (const auto& row : rows) list += " " + std::to_string(row.item) + "=" + row.label;
    REXLOG_INFO("pause test: open{}", list);
    g_test.opened = std::chrono::steady_clock::now();
    g_test.up = true;
  };
  host.close = [] {
    REXLOG_INFO("pause test: closed, the game left the pause");
    g_test.up = false;
  };
  host.up = [] { return g_test.up.load(); };
  host.run = [] {
    if (!g_test.up || std::chrono::steady_clock::now() - g_test.opened < std::chrono::seconds(3)) return;
    const size_t comma = g_test.rows.find(',');
    const uint32_t item = uint32_t(std::strtoul(g_test.rows.c_str(), nullptr, 10));  // none left: 0, RESUME
    g_test.rows = comma == std::string::npos ? "" : g_test.rows.substr(comma + 1);
    REXLOG_INFO("pause test: choose {}", item);
    g_test.up = false;
    forza3::ChoosePauseRow(item);
  };
  forza3::SetPauseMenuHost(std::move(host));
}
}  // namespace

namespace forza3 {
void SetPauseMenuHost(PauseMenuHost host) {
  std::lock_guard lock(g_host_mutex);
  g_has_host.store(bool(host.open), std::memory_order_release);
  g_host = std::move(host);
}

void ChoosePauseRow(uint32_t item) { g_chosen.store(item); }

void BeginPauseRows(bool can_pause) {
  if (!can_pause && REXCVAR_GET(forza3_pause_menu)) REXLOG_INFO("pause menu: this race can't be paused, the game's own menu");
  g_can_pause.store(can_pause, std::memory_order_relaxed);
  static std::once_flag test_once;
  std::call_once(test_once, StartTestHost);
  g_rows.clear();
  g_labels.clear();
  g_first_open = true;
  g_leaving = false;
  g_focus_frames = 0;
  g_chosen.store(kNoRow);
}

void NotePauseRow(uint32_t item, std::string label) {
  g_rows.push_back(item);
  g_labels.push_back(std::move(label));
}

bool PauseMenuUp() { return On() && HostUp(); }

bool HidesPauseScene(uint32_t vtable) {
  if (!On()) return false;
  if (vtable == kPauseScene) return true;
  return (vtable == kHudScene || vtable == kHintScene) && HostUp();
}

void NotePauseFrame(bool pause_scene, bool driving) {
  g_raced = g_raced || driving;
  if (!g_has_host.load(std::memory_order_acquire)) return;
  const auto host = Host();
  if (host.run) host.run();
  g_gone_frames = pause_scene ? 0 : g_gone_frames + 1;
  if (g_gone_frames == kGoneFrames && host.up && host.up() && host.close) {
    host.close();
  }
}
}  // namespace forza3

// CPauseMenu's input (r3 screen, r4 input).
REX_HOOK_RAW(sub_823B26A0) {
  if (!On()) {
    __imp__sub_823B26A0(ctx, base);
    return;
  }
  const uint32_t screen = ctx.r3.u32;
  const uint32_t item = g_chosen.exchange(kNoRow);
  if (item != kNoRow) {
    g_focus_frames = 0;
    for (uint32_t row = 0; row < g_rows.size(); ++row) {
      if (g_rows[row] != item) continue;
      REXLOG_INFO("pause menu: item {} (row {})", item, row);
      g_leaving = item == kResumeItem;
      const PPCContext saved = ctx;
      ctx.r1.u64 = (ctx.r1.u32 - 0x100) & ~0xFu;
      ctx.r3.u64 = screen;
      ctx.r4.u64 = 2;  // a row was chosen
      ctx.r5.u64 = 0;
      ctx.r6.u64 = row;
      ctx.lr = 0;
      sub_823B4848(ctx, base);  // with forza3_menu.cpp's QUIT
      ctx = saved;
      return;
    }
    REXLOG_ERROR("pause menu: item {} is not in the list", item);
    return;
  }
  if (g_leaving) return;
  if ((g_first_open || ++g_focus_frames >= kFocusFrames) && !HostUp()) {
    const bool first = std::exchange(g_raced, false);
    g_first_open = false;
    g_focus_frames = 0;
    if (const auto host = Host(); host.open) host.open(Rows(), Standings(ctx, base, screen), first);
  }
}
