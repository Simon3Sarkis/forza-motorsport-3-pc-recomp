// forza3 - PC SETTINGS: the port's settings, shown on the game's own option pages (forza3_menu.cpp).
//
// The rows come from the SDK's settings model (the same settings the launcher shows), used on the
// UI thread only. Texts are written for the game's fonts: only characters its own text uses.

#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace rex::ui {
class PauseMenuSettings;
class SettingsModel;
}

namespace forza3 {

struct PcRow {
  std::string key;    // the settings model's key; empty for a category row
  std::string label;  // left column
  std::string help;   // description panel
  std::vector<std::string> choices;
  int index = 0;
  bool enabled = true;
  bool key_row = false;  // BUTTONS AND KEYS: a key binding (choices: its keys, CHANGE)
  // Locked while row `lock_row` of the same page shows one of `lock_choices`.
  int lock_row = -1;
  std::vector<int> lock_choices;
};

struct PcPage {
  std::string title;  // page title, capitals
  std::vector<PcRow> rows;
};

// The settings model, how to run a task on the UI thread and the player's settings file (where the
// port's own rows are saved too). Set once the window is up.
void SetPcSettingsModel(rex::ui::SettingsModel* model,
                        std::function<void(std::function<void()>)> run_in_ui,
                        std::filesystem::path settings_path);

// The same settings for our pause menu's page (forza3_pause_menu.cpp), without the game updates. `defaults_path`: the
// settings file the port ships with.
std::unique_ptr<rex::ui::PauseMenuSettings> MakePausePcSettings(rex::ui::SettingsModel* model,
                                                                std::filesystem::path settings_path,
                                                                std::filesystem::path defaults_path);

// The MY PROFILE row that opens PC SETTINGS.
std::string PcSettingsEntryText();

// PC SETTINGS: one row per category; rows of categories that can't be opened yet are disabled.
PcPage PcCategories();
std::string PcCategoryTitle(int category);
// The settings of one category (index into PcCategories), as they are now, or their defaults.
PcPage PcCategoryPage(int category, bool defaults = false);
// Applies the chosen indices (one per row of PcCategoryPage) and saves them for the next start.
struct PcApplyResult {
  bool restart = false;  // a changed setting only applies after a restart
  bool restart_now = false;  // GAME UPDATES: RESTART NOW (an update is installed)
};
PcApplyResult PcApplyCategory(int category, const std::vector<int>& indices);
// Whether `indices` change a setting of the category (GAME UPDATES' action doesn't count), and whether
// they pick GAME UPDATES' action (check, install, restart).
bool PcHasSettingChanges(int category, const std::vector<int>& indices);
bool PcHasUpdateAction(int category, const std::vector<int>& indices);
// The rows of a category whose state changes on its own (game updates), as they are now:
// the open page redraws them when they differ (matched by key).
std::vector<PcRow> PcStatusRows(int category);

// BUTTONS AND KEYS: the page's row values changed. A key row set to CHANGE waits for the next key, mouse
// button or wheel notch (shown on the row once it comes, applied with the page); back to its keys: stops
// waiting. RESTORE DEFAULTS: every key row to its default (applied with the page).
void PcKeyRowsPicked(int category, const std::vector<int>& indices);
void PcResetKeys(int category);

// QUIT and "restart now": how the app closes its window (set by the app).
void SetPcQuit(std::function<void()> quit);
void PcQuitGame();
// Starts this program again (same command line), then closes this one. The new one waits for this one
// to end first (WaitForPreviousInstance).
void PcRestartGame();
void WaitForPreviousInstance();

}  // namespace forza3
