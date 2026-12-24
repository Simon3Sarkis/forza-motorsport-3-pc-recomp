// forza3 - our pause menu (the SDK's, in Forza's style) on the game's pause screen (switch: forza3_pause_menu).
//
// The rows are those the game's own screen offers now, with its texts; a chosen one goes back to that screen
// (forza3_pause.cpp), so RESTART and QUIT RACE still ask the game's own questions, with REWIND as an answer. PC SETTINGS
// opens in ours, QUIT asks in ours and closes the program.

#include "forza3_pause_menu.h"

#include <atomic>
#include <iterator>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include <rex/logging.h>
#include <rex/ui/overlay/pause_menu.h>

#include "forza3_pause.h"
#include "forza3_pc_settings.h"

namespace {
using rex::ui::PauseMenuRow;

// Guards the pointer, not the menu (it has locks of its own). Recursive: a row's action runs inside `run`.
std::recursive_mutex g_mutex;
std::unique_ptr<rex::ui::PauseMenu> g_menu;
uint32_t g_left_on = 0;  // the row chosen last: where the menu stands when it comes back in the same pause

const char* Help(uint32_t item) {
  switch (item) {
    case 0: return "Back to the race.";
    case 1: return "Change the car's setup.";
    case 2: return "Start this race again.";
    case 3: return "Take pictures of the race.";
    case 4: return "The levels of music, effects and engines.";
    case 5: return "What the race shows on screen.";
    case 6: return "Go back a few seconds.";
    case 7: return "Leave this race.";
    case 8: return "Close Forza Motorsport 3 and go back to the desktop.";
    default: return "";
  }
}

std::vector<PauseMenuRow> MenuRows(const std::vector<forza3::PauseRow>& from) {
  using Place = forza3::PauseRow::Place;
  std::vector<PauseMenuRow> rows;
  for (const forza3::PauseRow& r : from) {
    PauseMenuRow row;
    row.id = std::to_string(r.item);
    row.label = r.label;
    row.help = Help(r.item);
    row.place = r.place == Place::kResume  ? PauseMenuRow::Place::kResume
                : r.place == Place::kLeave ? PauseMenuRow::Place::kLeave
                : r.place == Place::kQuit  ? PauseMenuRow::Place::kQuit
                                           : PauseMenuRow::Place::kGame;
    if (r.place == Place::kQuit) {
      row.confirm = "Quit Forza Motorsport 3 and go back to the desktop? This race will be lost.";
      row.stay_open = true;
      row.action = [] { forza3::PcQuitGame(); };
    } else {
      row.action = [item = r.item] {
        g_left_on = item;
        forza3::ChoosePauseRow(item);
      };
    }
    row.focus = r.item == g_left_on;
    rows.push_back(std::move(row));
  }
  PauseMenuRow settings;
  settings.id = "settings";
  settings.label = forza3::PcSettingsEntryText();
  settings.help = "Picture, performance, sound, controls and keys.";
  settings.place = PauseMenuRow::Place::kSettings;
  rows.push_back(std::move(settings));
  return rows;
}

rex::ui::PauseMenuTable MenuTable(const forza3::PauseStandings& from) {
  // The classes' letters and the colours of the game's own badges.
  static constexpr struct {
    const char* letter;
    uint32_t color;
  } kClasses[] = {{"F", 0x2B63C4FF},  {"E", 0x19C0E4FF},  {"D", 0x4CB071FF},  {"C", 0xDEC016FF},
                  {"B", 0xFE8115FF},  {"A", 0xC61122FF},  {"S", 0x7C11D1FF},  {"R3", 0x4A442AFF},
                  {"R2", 0x958C55FF}, {"R1", 0xCC8914FF}, {"X", 0xEF4124FF}};
  rex::ui::PauseMenuTable table;
  table.columns.assign(from.titles.begin(), from.titles.end());
  table.may_cut = {false, true, false, true, false, false};  // names, never a time or a number
  for (const auto& r : from.rows) {
    rex::ui::PauseMenuTable::Row row;
    rex::ui::PauseMenuTable::Cell badge{std::to_string(r.performance)};
    if (r.car_class >= 0 && r.car_class < int(std::size(kClasses))) {
      badge.badge = kClasses[r.car_class].letter;
      badge.badge_color = kClasses[r.car_class].color;
    }
    row.cells = {{r.place}, {r.driver}, std::move(badge), {r.car}, {r.best_lap}, {r.total}};
    row.marked = r.player;
    table.rows.push_back(std::move(row));
  }
  return table;
}
}  // namespace

namespace forza3 {
void ConnectPauseScreen(std::unique_ptr<rex::ui::PauseMenu> menu) {
  {
    std::lock_guard lock(g_mutex);
    g_menu = std::move(menu);
  }
  PauseMenuHost host;
  host.open = [](std::vector<PauseRow> rows, PauseStandings standings, bool first) {
    std::lock_guard lock(g_mutex);
    if (!g_menu) return;
    std::string list;
    for (const auto& row : rows) list += " " + std::to_string(row.item) + "=" + row.label;
    REXLOG_INFO("pause menu: open{}", list);
    REXLOG_INFO("pause menu: {} in the standings ({}, {}, {}, {}, {}, {})", standings.rows.size(), standings.titles[0],
                standings.titles[1], standings.titles[2], standings.titles[3], standings.titles[4], standings.titles[5]);
    for (const auto& r : standings.rows) {
      REXLOG_DEBUG("pause menu:   {} [{}] {} | {} {} | {} | {} | {}{}", r.place, r.place_number, r.driver, r.car_class,
                   r.performance, r.car, r.best_lap, r.total, r.player ? " | player" : "");
    }
    if (first) g_left_on = 0;
    g_menu->Open(MenuRows(rows), MenuTable(standings));
  };
  host.close = [] {
    std::lock_guard lock(g_mutex);
    REXLOG_INFO("pause menu: the game left the pause");
    if (g_menu) g_menu->Close();
  };
  host.up = [] {
    std::lock_guard lock(g_mutex);
    return g_menu && g_menu->HidesGameMenu();
  };
  host.run = [] {
    std::lock_guard lock(g_mutex);
    if (g_menu) g_menu->RunActions();
  };
  SetPauseMenuHost(std::move(host));
}

void DisconnectPauseScreen() {
  SetPauseMenuHost({});
  std::unique_ptr<rex::ui::PauseMenu> menu;
  {
    std::lock_guard lock(g_mutex);
    menu = std::move(g_menu);
  }
}
}  // namespace forza3
