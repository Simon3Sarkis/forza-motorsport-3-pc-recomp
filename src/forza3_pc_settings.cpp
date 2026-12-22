// forza3 - PC SETTINGS: the port's settings, shown on the game's own option pages.

#include "forza3_pc_settings.h"

#include "forza3_widescreen.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <string_view>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/input/active_device.h>
#include <rex/logging.h>
#include <rex/ui/overlay/launcher_overlay.h>
#include <rex/ui/overlay/pause_menu.h>

#include "forza3_update.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace forza3 {

namespace {

using Row = rex::ui::SettingsModel::Row;

struct Category {
  const char* title;       // page title, and the row on the PC SETTINGS page
  const char* model_page;  // the settings model's page ("" = the port's rows only)
  const char* help;
};

constexpr Category kCategories[] = {
    {"DISPLAY", "Display", "Screen mode, monitor, refresh rate, vsync, picture shape and the performance overlay."},
    {"GRAPHICS", "Graphics", "Internal resolution and texture filtering."},
    {"PERFORMANCE", "Performance", "Frame rate, the 30 FPS scenes, frame pacing and display type."},
    {"AUDIO", "Audio", "Volume and speakers."},
    {"CONTROLS", "Controller", "Vibration, trigger effects, light bar and stick deadzone."},
    {"BUTTONS AND KEYS", "", "Keyboard controls and the keys of each controller button."},
    {"SYSTEM", "", "Language, shader preparation, the version and game updates."},
};
constexpr int kGraphics = 1;
constexpr int kPerformance = 2;
constexpr int kButtonsAndKeys = 5;
constexpr int kSystem = 6;

// A row of the port's own: a cvar and the values its choices stand for.
struct CvarRow {
  int category;
  const char* cvar;
  const char* label;
  std::string help;
  std::vector<std::pair<const char*, const char*>> choices;  // {shown, cvar value}
  bool restart = false;
  bool locked = false;  // shown, not changeable (yet)
  const char* default_value = nullptr;  // RESTORE DEFAULTS: Forza's default (forza3.toml), not the SDK's
};

const std::vector<CvarRow>& CvarRows() {
  static const std::vector<CvarRow> rows = [] {
    std::vector<CvarRow> r;
    const std::vector<std::pair<const char*, const char*>> off_on = {{"Off", "false"}, {"On", "true"}};
    constexpr int kDisplay = 0;
    r.push_back({kDisplay, "wide_hud", "Wide screens: HUD",
                 "Picture shapes wider than 16:9: the race HUD's place, laps, map and speedometer at the "
                 "screen's corners, or in the 16:9 middle as on the console.",
                 {{"Middle", "false"}, {"Corners", "true"}}, false, false, "true"});
    r.push_back({kDisplay, "wide_scenery", "Wide screens: scenery",
                 "Picture shapes wider than 16:9: draw the stands, buildings and trees at the sides (the "
                 "tracks' visibility lists were made for 16:9). From the next track.",
                 off_on, false, false, "true"});
    r.push_back({kDisplay, "wide_cockpit", "Wide screens: cockpit",
                 "Shapes wider than 21:9: the cockpit view keeps the cockpit's width and shows a little less "
                 "above and below (Fit), or is as wide as the screen and shows the track past the cockpit's "
                 "sides (Full).",
                 {{"Full", "false"}, {"Fit", "true"}}, false, false, "true"});
    r.push_back({kPerformance, "forza3_full_rate_scenes", "30 FPS scenes",
                 "Full rate: the menus, pre-race shots and countdown the game draws at 30 FPS run at the "
                 "frame rate above. Console: 30 FPS there.",
                 {{"Console", "false"}, {"Full rate", "true"}}});
    r.push_back({kButtonsAndKeys, "mnk_mode", "Keyboard controls",
                 "Drive with the keyboard (the keys below), next to any controller. In the menus the arrows "
                 "or WASD move, Return or Space picks, Escape or Backspace goes back, Q / E change pages, M is START.",
                 off_on, false, false, "true"});
    r.push_back({kButtonsAndKeys, "mnk_steer_ramp_ms", "Keyboard steering",
                 "How the steering keys turn the wheel: at once (full lock while a key is down), or over a "
                 "moment as a stick would (and back to the centre as fast).",
                 {{"Instant", "0"}, {"Smooth", "150"}, {"Smoother", "300"}}, false, false, "150"});
    r.push_back({kButtonsAndKeys, "forza3_key_prompts", "Keyboard prompts",
                 "While the keyboard was used last, the button pictures on screen show the keys (Enter, Esc, "
                 "F, Q, E...); a controller puts its buttons back.",
                 off_on, false, false, "true"});
    r.push_back({kButtonsAndKeys, "forza3_pad_prompts", "Controller prompts",
                 "With a PlayStation or Nintendo controller in use, the button pictures on screen show that "
                 "controller's buttons (cross, circle, square, triangle; Nintendo's letters). Off = Xbox "
                 "buttons, as on the console.",
                 off_on, false, false, "true"});
    r.push_back({kButtonsAndKeys, "forza3_mouse_rows", "Mouse on menu rows",
                 "With keyboard controls on, pointing at a row of a menu list moves the selection there; a "
                 "click picks it. Off = the mouse only clicks the selected row, scrolls and goes back.",
                 off_on, false, false, "true"});
    r.push_back({kButtonsAndKeys, "menu_cursor", "Game cursor",
                 "The mouse cursor in the menus is drawn in the game's style. Off = the system's arrow.", off_on,
                 false, false, "true"});
    r.push_back({kButtonsAndKeys, "menu_cursor_scale", "Cursor size", "The size of the game cursor.",
                 {{"Small", "0.75"}, {"Normal", "1.0"}, {"Large", "1.5"}, {"Largest", "2.0"}}, false, false, "1.0"});
    r.push_back({kButtonsAndKeys, "mnk_mouse", "Mouse camera",
                 "With keyboard controls on, the mouse moves the right stick (free look).", off_on, false,
                 false, "false"});
    struct Key {
      const char* cvar;
      const char* label;
      const char* help;
      const char* default_value;  // as in config/forza3.runtime.toml (Forza Horizon 5's PC keys)
    };
    // The driving actions, with the controller button each key presses (CONTROLLER LAYOUT, layout 1).
    static constexpr Key kKeys[] = {
        {"keybind_right_trigger", "Gas", "The right trigger.", "W,Up"},
        {"keybind_left_trigger", "Brake / reverse", "The left trigger.", "S,Down"},
        {"keybind_lstick_left", "Steer left", "The left stick, left.", "A,Left"},
        {"keybind_lstick_right", "Steer right", "The left stick, right.", "D,Right"},
        {"keybind_a", "Handbrake", "The A button.", "Space"},
        {"keybind_b", "Shift up", "The B button.", "E"},
        {"keybind_x", "Shift down", "The X button.", "Q"},
        {"keybind_left_shoulder", "Clutch", "The left bumper.", "Shift"},
        {"keybind_right_shoulder", "Camera", "The right bumper: switch camera.", "Tab"},
        {"keybind_y", "Look back", "The Y button.", "V"},
        {"keybind_back", "Rewind", "The BACK button.", "R"},
        {"keybind_start", "Pause", "The START button.", "Escape"},
        {"keybind_dpad_up", "Telemetry", "D-pad up: telemetry on and its next page.", "T,PageUp"},
        {"keybind_dpad_down", "Telemetry back", "D-pad down.", "PageDown"},
        {"keybind_dpad_left", "D-pad left", "D-pad left.", "Comma"},
        {"keybind_dpad_right", "D-pad right", "D-pad right.", "Period"},
        {"keybind_rstick_up", "Look up", "The right stick, up (free look).", "Numpad8"},
        {"keybind_rstick_down", "Look down", "The right stick, down.", "Numpad2"},
        {"keybind_rstick_left", "Look left", "The right stick, left.", "Numpad4"},
        {"keybind_rstick_right", "Look right", "The right stick, right.", "Numpad6"},
        {"keybind_lstick_up", "Left stick up", "The left stick, up.", ""},
        {"keybind_lstick_down", "Left stick down", "The left stick, down.", ""},
    };
    for (const Key& k : kKeys) {
      r.push_back({kButtonsAndKeys, k.cvar, k.label,
                   std::string(k.help) + " Pick CHANGE, then press the new key or mouse button (Delete: "
                                         "none, Escape: keep the old one).",
                   {}, false, false, k.default_value});
    }
    r.push_back({kSystem, "user_language", "Language",
                 "The game's language, as the console's language setting.",
                 {{"English", "1"}, {"Japanese", "2"}, {"German", "3"}, {"French", "4"},
                  {"Spanish", "5"}, {"Italian", "6"}, {"Korean", "7"}, {"Chinese (traditional)", "8"},
                  {"Polish", "11"}, {"Russian", "12"}},
                 true});
    r.push_back({kSystem, "forza3_prepare_shaders", "Prepare shaders",
                 "Builds the game's shaders before the first frame, so new scenes don't stutter. Takes "
                 "effect the next time the game starts (no restart needed now).",
                 off_on});
    r.push_back({kSystem, "update_check", "Check for updates at start",
                 "Ask GitHub once at every start whether a newer version is out (nothing is downloaded "
                 "until you pick UPDATE NOW).",
                 off_on});
    return r;
  }();
  return rows;
}

// A row as the page shows it, and where its value goes.
struct Entry {
  PcRow row;
  bool update = false;   // GAME UPDATES: choice 1 = its action (check, install, restart)
  bool restart = false;  // applies at the next start
  bool from_model = false;
  std::vector<int> model_index;   // from_model: choice -> the model row's choice
  std::vector<std::string> values;  // a cvar row: choice -> cvar value
  bool key = false;           // a key binding: choice 0 = the keys (picked or as now), 1 = CHANGE
  std::string current_value;  // key: the binding as it is now
};

std::mutex g_mutex;
rex::ui::SettingsModel* g_model = nullptr;
std::function<void(std::function<void()>)> g_run_in_ui;
std::filesystem::path g_settings_path;
// BUTTONS AND KEYS: keys picked on the page, not applied yet (cvar -> bind), and the row waiting for a key.
std::map<std::string, std::string> g_keys_new;
std::string g_keys_capturing;

// Runs `task` on the UI thread and waits for it (a second at most: the game never hangs on it).
bool InUi(std::function<void()> task) {
  std::function<void(std::function<void()>)> run;
  {
    std::lock_guard lock(g_mutex);
    run = g_run_in_ui;
  }
  if (!run) {
    return false;
  }
  auto done = std::make_shared<std::promise<void>>();
  auto future = done->get_future();
  run([task = std::move(task), done]() {
    task();
    done->set_value();
  });
  if (future.wait_for(std::chrono::seconds(1)) != std::future_status::ready) {
    REXLOG_WARN("PC SETTINGS: the UI thread didn't answer in time");
    return false;
  }
  return true;
}

// The game's font, in capitals: only characters the game's own (English) text uses - printable ASCII
// without " \ ` | ~.
std::string ForGame(std::string_view text) {
  std::string out;
  for (unsigned char c : text) {
    const bool ok = c >= 32 && c < 127 && !std::string_view("\"\\`|~").contains(char(c));
    out += ok ? char(std::toupper(c)) : '?';
  }
  return out;
}

std::vector<Row> ModelRows(bool defaults) {
  std::vector<Row> rows;
  rex::ui::SettingsModel* model;
  {
    std::lock_guard lock(g_mutex);
    model = g_model;
  }
  if (model) {
    auto result = std::make_shared<std::vector<Row>>();
    if (InUi([model, result, defaults]() { *result = defaults ? model->DefaultRows() : model->Rows(); })) {
      rows = std::move(*result);
    }
  }
  return rows;
}

std::string CvarValue(const char* cvar, bool defaults) {
  if (defaults) {
    const rex::cvar::FlagEntry* flag = rex::cvar::GetFlagInfo(cvar);
    return flag ? flag->default_value : "";
  }
  return rex::cvar::GetFlagByName(cvar);
}

bool SameValue(std::string a, std::string b) {
  auto norm = [](std::string& s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    if (s == "1" || s == "true") s = "true";
    if (s == "0" || s == "false") s = "false";
  };
  norm(a);
  norm(b);
  return a == b;
}

Entry FromModel(const Row& row) {
  Entry e;
  e.from_model = true;
  e.restart = row.restart;
  e.row.key = row.key;
  e.row.label = row.label;
  e.row.help = row.help + (row.restart ? " Applies the next time the game starts." : "");
  for (size_t i = 0; i < row.choices.size(); ++i) {
    e.row.choices.push_back(row.choices[i]);
    e.model_index.push_back(int(i));
  }
  e.row.index = row.index;
  if (row.key == "resolution") {
    // Forza draws 1280 x 720 in the game's 1080p video mode too (res1080), so the sizes that matter are
    // the render scales of 720p: 1280 x 720, 2560 x 1440, 3840 x 2160, 5120 x 2880.
    e.row.label = "Internal resolution";
    e.row.help = "The size the game is drawn at, menus too; scaled to your screen. 1280 x 720 as on the "
                 "console; larger is sharper, smooths edges on top of the game's own 2x anti-aliasing and "
                 "needs a faster GPU. Changes when you apply: the picture stops for a moment while the "
                 "graphics are rebuilt.";
    e.row.choices.clear();
    e.model_index.clear();
    e.row.index = 0;
    for (size_t i = 0; i < row.choices.size(); ++i) {
      int w = 0, h = 0;
      if (std::sscanf(row.choices[i].c_str(), "%d x %d", &w, &h) == 2 && w % 1280 == 0 && h % 720 == 0 &&
          w / 1280 == h / 720) {
        if (int(i) == row.index) {
          e.row.index = int(e.row.choices.size());
        }
        e.row.choices.push_back(row.choices[i]);
        e.model_index.push_back(int(i));
      }
    }
  } else if (row.key == "aspect_ratio") {
    // 16:10 fills the screen (Vert+, forza3_widescreen); narrower shapes keep bars (none offered here).
    e.row.label = "Picture shape";
    e.row.help = kPictureShapeHelp;
    e.row.help += row.restart ? " Applies the next time the game starts." : "";
    e.row.choices.clear();
    e.model_index.clear();
    e.row.index = 0;
    for (size_t i = 0; i < row.choices.size(); ++i) {
      if (row.choices[i] == "4:3" || row.choices[i] == "5:4") {
        continue;
      }
      if (int(i) == row.index) {
        e.row.index = int(e.row.choices.size());
      }
      e.row.choices.push_back(row.choices[i]);
      e.model_index.push_back(int(i));
    }
  } else if (row.key == "volume") {
    e.row.help = "Everything the game plays. Music, effects and engine sounds also have their own levels in "
                 "MY PROFILE, AUDIO.";
  } else if (row.key == "frame_rate") {
    // The race clock follows real time at a 120 Hz guest vblank (spd120, NOTES "Frame rate").
    e.row.help = "60 FPS as on the console. Higher rates draw the whole game more often at its normal "
                 "speed. Match display follows your monitor. Unlocked shows every frame as soon as it "
                 "is drawn; races stop at 360 FPS, menus at 180.";
    e.row.help += row.restart ? " Applies the next time the game starts." : "";
  } else if (row.key == "frame_pacing") {
    e.row.help = "Smooth: a frame that is a little late is shown at once. Console: it waits for the next "
                 "refresh.";
  }
  return e;
}

Entry FromCvar(const CvarRow& c, bool defaults) {
  Entry e;
  e.restart = c.restart;
  e.row.key = c.cvar;
  e.row.label = c.label;
  e.row.help = std::string(c.help) + (c.restart ? " Applies the next time the game starts." : "");
  e.row.enabled = !c.locked;
  const std::string value = defaults && c.default_value ? std::string(c.default_value) : CvarValue(c.cvar, defaults);
  if (c.choices.empty()) {
    // A key binding: the keys ("W,Up" -> "W OR UP"; picked on the page and not applied yet, if so), and
    // CHANGE, which waits for the next key (PcKeyRowsPicked).
    e.key = true;
    e.row.key_row = true;
    e.current_value = CvarValue(c.cvar, false);
    std::string bind = value;
    bool capturing = false;
    if (!defaults) {
      std::lock_guard lock(g_mutex);
      if (auto it = g_keys_new.find(c.cvar); it != g_keys_new.end()) {
        bind = it->second;
      }
      capturing = g_keys_capturing == c.cvar;
    }
    std::string keys = bind.empty() ? std::string("None") : bind;
    for (size_t p = keys.find(','); p != std::string::npos; p = keys.find(',')) {
      keys.replace(p, 1, " or ");
    }
    e.row.choices = {keys, capturing ? "Press a key" : "Change"};
    e.values = {bind, bind};
    e.row.index = capturing ? 1 : 0;
    return e;
  }
  for (size_t i = 0; i < c.choices.size(); ++i) {
    e.row.choices.push_back(c.choices[i].first);
    e.values.push_back(c.choices[i].second);
    if (SameValue(value, c.choices[i].second)) {
      e.row.index = int(i);
    }
  }
  return e;
}

// SYSTEM: this program's version, and updates from GitHub (forza3_update): the state, and the action the
// player can pick (choice 1) and confirm with A.
Entry FromVersion() {
  Entry e;
  e.row.key = "update:version";
  e.row.label = "Version";
  const std::string current = GetUpdateStatus().current;
  e.row.choices = {current.empty() ? std::string("Development build") : current};
  e.row.enabled = false;
  e.row.help = current.empty() ? "Built from the source, not a release: GAME UPDATES never replaces it."
                               : "This version of the PC port.";
  return e;
}

Entry FromUpdate() {
  using State = UpdateStatus::State;
  Entry e;
  e.update = true;
  e.row.key = "update:state";
  e.row.label = "Game updates";
  const UpdateStatus s = GetUpdateStatus();
  const std::string from = " from the project's releases on GitHub.";
  switch (s.state) {
    case State::kManaged:
      e.row.choices = {"By RecompLauncher"};
      e.row.enabled = false;
      e.row.help = s.message;
      break;
    case State::kIdle:
      e.row.choices = {"Not checked", "Check now"};
      e.row.help = "Pick CHECK NOW and press A to look for a newer version" + from;
      break;
    case State::kChecking:
      e.row.choices = {"Checking"};
      e.row.enabled = false;
      e.row.help = "Looking for a newer version" + from;
      break;
    case State::kLatest:
      e.row.choices = {s.current.empty() ? "Newest is " + s.latest : std::string("Up to date"), "Check again"};
      e.row.help = s.current.empty() ? "The newest release is " + s.latest +
                                           ". This development build is never replaced by GAME UPDATES."
                                     : "This is the newest version (" + s.latest + ").";
      break;
    case State::kAvailable:
      if (s.can_install) {
        e.row.choices = {s.latest + " is out", "Update now"};
        e.row.help = "Version " + s.latest + " is out. Pick UPDATE NOW and press A to download and install it" +
                     from + " Your settings and saves stay.";
      } else {
        e.row.choices = {s.latest + " is out", "Check again"};
        e.row.help = "Version " + s.latest + " is out: get it" + from;
      }
      break;
    case State::kDownloading:
      e.row.choices = {fmt::format("Downloading {}%", s.percent)};
      e.row.enabled = false;
      e.row.help = "Downloading version " + s.latest + from;
      break;
    case State::kReady:
      e.row.choices = {s.latest + " installed", "Restart now"};
      e.row.help = "Version " + s.latest + " is installed and starts the next time the game does. Pick RESTART NOW "
                   "and press A to start it now (a race in progress is lost).";
      break;
    case State::kFailed:
      e.row.choices = {"Failed", "Try again"};
      e.row.help = s.message + " Pick TRY AGAIN and press A.";
      break;
  }
  return e;
}

void ForGameRow(Entry& e) {
  e.row.label = ForGame(e.row.label);
  e.row.help = ForGame(e.row.help);
  for (std::string& c : e.row.choices) {
    c = ForGame(c);
  }
  if (e.row.choices.empty()) {
    e.row.choices.push_back("");
  }
  e.row.index = std::clamp(e.row.index, 0, int(e.row.choices.size()) - 1);
}

std::vector<Entry> Entries(int category, bool defaults) {
  std::vector<Entry> out;
  if (category < 0 || category >= int(std::size(kCategories))) {
    return out;
  }
  if (*kCategories[category].model_page) {
    for (const Row& row : ModelRows(defaults)) {
      // Not offered here: background shader building (objects appear late; the shaders are prepared
      // before the first frame instead) and DualSense HD haptics (needs a DLL the port doesn't ship).
      if (row.key == "new_shaders" || row.key == "hd_haptics") {
        continue;
      }
      if (row.page == kCategories[category].model_page) {
        out.push_back(FromModel(row));
      }
    }
  }
  for (const CvarRow& c : CvarRows()) {
    if (c.category == category && rex::cvar::GetFlagInfo(c.cvar) &&
        (std::string_view(c.cvar) != "update_check" || UpdateCheckOffered())) {
      out.push_back(FromCvar(c, defaults));
    }
    if (category == kSystem && std::string_view(c.cvar) == "forza3_prepare_shaders") {
      out.push_back(FromVersion());
      out.push_back(FromUpdate());
    }
  }
  for (Entry& e : out) {
    ForGameRow(e);
  }
  return out;
}

}  // namespace

void SetPcSettingsModel(rex::ui::SettingsModel* model,
                        std::function<void(std::function<void()>)> run_in_ui,
                        std::filesystem::path settings_path) {
  std::lock_guard lock(g_mutex);
  g_model = model;
  g_run_in_ui = std::move(run_in_ui);
  g_settings_path = std::move(settings_path);
}

namespace {
const char* PausePage(int category) {
  static constexpr const char* kPages[] = {"Display", "Graphics", "Performance", "Audio", "Controls", "Keys", "System"};
  static_assert(std::size(kPages) == std::size(kCategories));
  return kPages[category];
}

// The SDK's page over the settings model, with Forza's texts and choices for the model's rows (FromModel).
class PauseSettings : public rex::ui::PauseMenuSettings {
 public:
  explicit PauseSettings(std::unique_ptr<rex::ui::PauseMenuSettings> inner) : inner_(std::move(inner)) {}

  std::vector<Row> Rows() override {
    std::vector<Row> rows = inner_->Rows();
    choices_.clear();
    for (Row& row : rows) {
      const auto page = std::find_if(std::begin(kCategories), std::end(kCategories),
                                     [&](const Category& c) { return *c.model_page && row.page == c.model_page; });
      // The port's own rows already have their texts; only their page can have the model's name.
      const bool own = std::any_of(CvarRows().begin(), CvarRows().end(),
                                   [&](const CvarRow& c) { return row.key == c.cvar; });
      if (page != std::end(kCategories)) row.page = PausePage(int(page - std::begin(kCategories)));
      if (own) continue;
      rex::ui::SettingsModel::Row from;
      from.key = row.key;
      from.label = row.label;
      from.help = row.help;
      from.choices = row.choices;
      from.index = row.index;
      const Entry e = FromModel(from);
      row.label = e.row.label;
      row.help = e.row.help;
      row.choices = e.row.choices;
      row.index = e.row.index;
      choices_[row.key] = e.model_index;
    }
    return rows;
  }
  void Choose(std::string_view key, int index) override {
    if (const auto it = choices_.find(std::string(key)); it != choices_.end()) {
      if (index < 0 || index >= int(it->second.size())) return;
      index = it->second[size_t(index)];
    }
    inner_->Choose(key, index);
  }
  void Hold(bool hold) override { inner_->Hold(hold); }
  void ChooseKey(std::string_view key, std::string_view bind) override { inner_->ChooseKey(key, bind); }
  bool HasPendingChanges() override { return inner_->HasPendingChanges(); }
  void Apply() override { inner_->Apply(); }
  void Revert() override { inner_->Revert(); }
  bool HasDefaults() override { return inner_->HasDefaults(); }
  void RestoreDefaults() override { inner_->RestoreDefaults(); }

 private:
  std::unique_ptr<rex::ui::PauseMenuSettings> inner_;
  std::map<std::string, std::vector<int>> choices_;  // a model row's key: shown choice -> the model's
};
}  // namespace

std::unique_ptr<rex::ui::PauseMenuSettings> MakePausePcSettings(rex::ui::SettingsModel* model,
                                                                std::filesystem::path settings_path,
                                                                std::filesystem::path defaults_path) {
  rex::ui::PauseMenuExtras extras;
  extras.hide = {"new_shaders", "hd_haptics"};  // as in Entries
  extras.keys_page = PausePage(kButtonsAndKeys);
  extras.settings_path = std::move(settings_path);
  extras.defaults_path = std::move(defaults_path);
  for (const CvarRow& c : CvarRows()) {
    if (c.locked || !rex::cvar::GetFlagInfo(c.cvar) ||
        (std::string_view(c.cvar) == "update_check" && !UpdateCheckOffered())) {
      continue;
    }
    if (c.choices.empty()) {
      extras.keys.push_back({c.label, c.cvar});
      continue;
    }
    rex::ui::PauseMenuExtras::CvarRow row;
    row.cvar = c.cvar;
    row.page = PausePage(c.category);
    row.label = c.label;
    row.help = c.help;
    row.restart = c.restart;
    for (const auto& [shown, value] : c.choices) {
      row.choices.push_back(shown);
      row.values.push_back(value);
    }
    extras.rows.push_back(std::move(row));
  }
  return std::make_unique<PauseSettings>(rex::ui::MakePauseMenuSettings(model, std::move(extras)));
}

std::string PcSettingsEntryText() { return "PC SETTINGS"; }

PcPage PcCategories() {
  PcPage page{"PC SETTINGS", {}};
  for (const Category& c : kCategories) {
    page.rows.push_back({"", c.title, ForGame(c.help), {""}, 0, true});
  }
  return page;
}

std::string PcCategoryTitle(int category) {
  return category >= 0 && category < int(std::size(kCategories)) ? kCategories[category].title : "";
}

std::vector<PcRow> PcStatusRows(int category) {
  std::vector<PcRow> rows;
  std::vector<Entry> entries;
  if (category == kSystem) {
    entries.push_back(FromUpdate());
  } else if (category == kButtonsAndKeys) {
    for (Entry& e : Entries(category, false)) {
      if (e.key) {
        rows.push_back(std::move(e.row));  // ForGameRow done in Entries
      }
    }
  }
  for (Entry& e : entries) {
    ForGameRow(e);
    rows.push_back(std::move(e.row));
  }
  return rows;
}

PcPage PcCategoryPage(int category, bool defaults) {
  if (!defaults && category == kButtonsAndKeys) {
    // Opened (or applied): no keys picked on the page yet.
    rex::input::CancelKeyCapture();
    std::lock_guard lock(g_mutex);
    g_keys_new.clear();
    g_keys_capturing.clear();
  }
  PcPage page{PcCategoryTitle(category), {}};
  for (Entry& e : Entries(category, defaults)) {
    page.rows.push_back(std::move(e.row));
  }
  return page;
}

bool PcHasSettingChanges(int category, const std::vector<int>& indices) {
  const std::vector<Entry> entries = Entries(category, false);
  for (size_t i = 0; i < entries.size() && i < indices.size(); ++i) {
    const Entry& e = entries[i];
    if (e.key) {
      if (e.values[0] != e.current_value) {
        return true;
      }
      continue;
    }
    if (!e.update && e.row.enabled && indices[i] != e.row.index && indices[i] >= 0 &&
        indices[i] < int(e.row.choices.size())) {
      return true;
    }
  }
  return false;
}

bool PcHasUpdateAction(int category, const std::vector<int>& indices) {
  const std::vector<Entry> entries = Entries(category, false);
  for (size_t i = 0; i < entries.size() && i < indices.size(); ++i) {
    if (entries[i].update && entries[i].row.enabled && indices[i] == 1 && entries[i].row.index != 1) {
      return true;
    }
  }
  return false;
}

PcApplyResult PcApplyCategory(int category, const std::vector<int>& indices) {
  PcApplyResult result;
  const std::vector<Entry> entries = Entries(category, false);
  rex::ui::SettingsModel* model;
  std::filesystem::path settings_path;
  {
    std::lock_guard lock(g_mutex);
    model = g_model;
    settings_path = g_settings_path;
  }
  std::vector<std::pair<std::string, int>> model_changes;
  std::vector<std::string> cvars;
  bool restart = false;
  int live_scale = 0;  // the internal resolution changed to this render scale
  for (size_t i = 0; i < entries.size() && i < indices.size(); ++i) {
    const Entry& e = entries[i];
    const int index = indices[i];
    if (e.key) {
      if (e.values[0] != e.current_value) {
        REXLOG_INFO("PC SETTINGS: {} = '{}' (was '{}')", e.row.key, e.values[0], e.current_value);
        rex::cvar::SetFlagByName(e.row.key, e.values[0]);
        cvars.push_back(e.row.key);
      }
      continue;
    }
    if (!e.row.enabled || index == e.row.index || index < 0 || index >= int(e.row.choices.size())) {
      continue;
    }
    if (e.update) {
      if (index == 1) {
        using State = UpdateStatus::State;
        const State state = GetUpdateStatus().state;
        REXLOG_INFO("PC SETTINGS: game updates: {}", e.row.choices[index]);
        if (state == State::kReady) {
          result.restart_now = true;
        } else if (state == State::kAvailable && GetUpdateStatus().can_install) {
          InstallUpdate();
        } else {
          CheckForUpdate();
        }
      }
      continue;
    }
    int w = 0, h = 0;
    if (e.row.key == "resolution" && std::sscanf(e.row.choices[index].c_str(), "%d X %d", &w, &h) == 2) {
      // Applied at once when the GPU state can be rebuilt (the settings model does it): checked below.
      live_scale = w / 1280;
    } else {
      restart = restart || e.restart;
    }
    REXLOG_INFO("PC SETTINGS: {} = {}", e.row.key, e.row.choices[index]);
    if (e.from_model) {
      if (index < int(e.model_index.size())) {
        model_changes.emplace_back(e.row.key, e.model_index[index]);
      }
    } else if (index < int(e.values.size())) {
      rex::cvar::SetFlagByName(e.row.key, e.values[index]);
      cvars.push_back(e.row.key);
    }
  }
  if (model) {
    InUi([model, model_changes]() {
      for (const auto& [key, index] : model_changes) {
        model->Choose(key, index);
      }
      model->SaveAll();
    });
  }
  if (category == kButtonsAndKeys) {
    std::lock_guard lock(g_mutex);
    g_keys_new.clear();
  }
  if (!cvars.empty() && !settings_path.empty()) {
    std::vector<std::string_view> names(cvars.begin(), cvars.end());
    rex::cvar::SaveConfigValues(settings_path, names);
  }
  if (live_scale > 0 && (rex::cvar::Query<int32_t>("draw_resolution_scale_x") != live_scale ||
                         rex::cvar::Query<int32_t>("draw_resolution_scale_y") != live_scale)) {
    restart = true;  // not applied now (the model couldn't): at the next start
  }
  REXLOG_INFO("PC SETTINGS: {} saved ({} changed{})", PcCategoryTitle(category),
              model_changes.size() + cvars.size(), restart ? ", restart needed" : "");
  result.restart = restart;
  return result;
}

void PcKeyRowsPicked(int category, const std::vector<int>& indices) {
  if (category != kButtonsAndKeys) {
    return;
  }
  const std::vector<Entry> entries = Entries(category, false);
  for (size_t i = 0; i < entries.size() && i < indices.size(); ++i) {
    const Entry& e = entries[i];
    if (!e.key) {
      continue;
    }
    std::string cvar = e.row.key;
    std::unique_lock lock(g_mutex);
    const bool waiting = g_keys_capturing == cvar;
    if (indices[i] == 1 && !waiting) {
      g_keys_capturing = cvar;
      lock.unlock();
      REXLOG_INFO("PC SETTINGS: {}: waiting for a key", cvar);
      rex::input::CaptureNextKey([cvar](std::string bind) {
        std::lock_guard lock(g_mutex);
        if (g_keys_capturing != cvar) {
          return;
        }
        g_keys_capturing.clear();
        if (!bind.empty()) {
          g_keys_new[cvar] = bind == "Delete" ? std::string() : bind;
        }
        REXLOG_INFO("PC SETTINGS: {}: key '{}'", cvar, bind.empty() ? "(kept)" : bind);
      });
      return;
    }
    if (indices[i] == 0 && waiting) {
      g_keys_capturing.clear();
      lock.unlock();
      rex::input::CancelKeyCapture();
    }
  }
}

void PcResetKeys(int category) {
  if (category != kButtonsAndKeys) {
    return;
  }
  rex::input::CancelKeyCapture();
  std::lock_guard lock(g_mutex);
  g_keys_capturing.clear();
  for (const CvarRow& c : CvarRows()) {
    if (c.category == kButtonsAndKeys && c.choices.empty() && c.default_value) {
      g_keys_new[c.cvar] = c.default_value;
    }
  }
}

namespace {
std::function<void()> g_quit;
}

void SetPcQuit(std::function<void()> quit) {
  std::lock_guard lock(g_mutex);
  g_quit = std::move(quit);
}

void PcQuitGame() {
  std::function<void()> quit;
  {
    std::lock_guard lock(g_mutex);
    quit = g_quit;
  }
  REXLOG_INFO("PC SETTINGS: quitting");
  if (quit) {
    quit();
  }
}

void PcRestartGame() {
#if defined(_WIN32)
  wchar_t pid[32];
  _snwprintf(pid, 32, L"%lu", GetCurrentProcessId());
  SetEnvironmentVariableW(L"FORZA3_WAIT_PID", pid);
  std::wstring command = GetCommandLineW();
  STARTUPINFOW si = {};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi = {};
  wchar_t dir[MAX_PATH] = {};
  GetCurrentDirectoryW(MAX_PATH, dir);
  const BOOL ok = CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, 0, nullptr, dir, &si, &pi);
  SetEnvironmentVariableW(L"FORZA3_WAIT_PID", nullptr);
  if (!ok) {
    REXLOG_ERROR("PC SETTINGS: couldn't start the game again (error {})", GetLastError());
    return;
  }
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  REXLOG_INFO("PC SETTINGS: restarting");
#endif
  PcQuitGame();
}

void WaitForPreviousInstance() {
#if defined(_WIN32)
  wchar_t pid[32] = {};
  if (!GetEnvironmentVariableW(L"FORZA3_WAIT_PID", pid, 32)) {
    return;
  }
  SetEnvironmentVariableW(L"FORZA3_WAIT_PID", nullptr);
  if (HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, DWORD(_wtoi(pid)))) {
    WaitForSingleObject(process, 30000);
    CloseHandle(process);
  }
#endif
}

}  // namespace forza3
