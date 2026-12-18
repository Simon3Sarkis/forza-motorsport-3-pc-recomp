// forza3 - PC SETTINGS: the port's settings, shown on the game's own option pages.

#include "forza3_pc_settings.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <future>
#include <memory>
#include <mutex>
#include <string_view>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ui/overlay/launcher_overlay.h>

#include "forza3_downloads.h"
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
    {"DISPLAY", "Display", "Screen mode, monitor, refresh rate, vsync and the FPS counter."},
    {"GRAPHICS", "Graphics", "Internal resolution, anti-aliasing, texture filtering and upscaling."},
    {"PERFORMANCE", "Performance", "Frame rate, display type and shader building."},
    {"AUDIO", "Audio", "Volume and speakers."},
    {"CONTROLS", "Controller", "Vibration, trigger effects, light bar and stick deadzone."},
    {"BUTTONS AND KEYS", "", "Keyboard controls and the keys of each controller button."},
    {"SYSTEM", "", "Language, shader preparation, the version and game updates."},
};
constexpr int kGraphics = 1;
constexpr int kButtonsAndKeys = 5;
constexpr int kSystem = 6;

// A row of the port's own: a cvar and the values its choices stand for.
struct CvarRow {
  int category;
  const char* cvar;
  const char* label;
  const char* help;
  std::vector<std::pair<const char*, const char*>> choices;  // {shown, cvar value}
  bool restart = false;
  bool locked = false;  // shown, not changeable (yet)
};

const std::vector<CvarRow>& CvarRows() {
  static const std::vector<CvarRow> rows = [] {
    std::vector<CvarRow> r;
    const std::vector<std::pair<const char*, const char*>> off_on = {{"Off", "false"}, {"On", "true"}};
    r.push_back({kButtonsAndKeys, "mnk_mode", "Keyboard controls",
                 "Play with the keyboard: the keys below stand for the controller's buttons.", off_on});
    r.push_back({kButtonsAndKeys, "mnk_mouse", "Mouse camera",
                 "With keyboard controls on, the mouse moves the right stick (free look).", off_on});
    struct Key {
      const char* cvar;
      const char* label;
      const char* help;
    };
    // What each button does in the game's default controller layout (CONTROLLER LAYOUT, layout 1).
    static constexpr Key kKeys[] = {
        {"keybind_right_trigger", "Right trigger", "Gas."},
        {"keybind_left_trigger", "Left trigger", "Brake."},
        {"keybind_a", "A button", "Handbrake; select in the menus."},
        {"keybind_b", "B button", "Shift up; back in the menus."},
        {"keybind_x", "X button", "Shift down."},
        {"keybind_y", "Y button", "Look straight back."},
        {"keybind_left_shoulder", "Left bumper", "Clutch."},
        {"keybind_right_shoulder", "Right bumper", "Switch camera."},
        {"keybind_lstick_left", "Left stick left", "Steer left."},
        {"keybind_lstick_right", "Left stick right", "Steer right."},
        {"keybind_lstick_up", "Left stick up", "Up in the menus."},
        {"keybind_lstick_down", "Left stick down", "Down in the menus."},
        {"keybind_rstick_up", "Right stick up", "Free look."},
        {"keybind_rstick_down", "Right stick down", "Free look."},
        {"keybind_rstick_left", "Right stick left", "Free look."},
        {"keybind_rstick_right", "Right stick right", "Free look."},
        {"keybind_dpad_up", "D-pad up", "Toggle telemetry."},
        {"keybind_dpad_down", "D-pad down", "Toggle telemetry."},
        {"keybind_dpad_left", "D-pad left", "Left in the menus."},
        {"keybind_dpad_right", "D-pad right", "Right in the menus."},
        {"keybind_start", "Start", "Pause."},
        {"keybind_back", "Back", "Rewind."},
    };
    for (const Key& k : kKeys) {
      r.push_back({kButtonsAndKeys, k.cvar, k.label, k.help, {}, false, true});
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
  int extra = -1;        // a vendor file's row (forza3::Extra): choice 1 = download it
  bool update = false;   // GAME UPDATES: choice 1 = its action (check, install, restart)
  bool restart = false;  // applies at the next start
  bool from_model = false;
  std::vector<int> model_index;   // from_model: choice -> the model row's choice
  std::vector<std::string> values;  // a cvar row: choice -> cvar value
};

std::mutex g_mutex;
rex::ui::SettingsModel* g_model = nullptr;
std::function<void(std::function<void()>)> g_run_in_ui;
std::filesystem::path g_settings_path;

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
                 "console; larger is sharper and needs a faster GPU. Changes when you save: the picture "
                 "stops for a moment while the graphics are rebuilt.";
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
  } else if (row.key == "volume") {
    e.row.help = "Everything the game plays. Music, effects and engine sounds also have their own levels in "
                 "MY PROFILE, AUDIO.";
  } else if (row.key == "frame_rate") {
    // Above 60 the game's vblank runs faster; not checked with Forza's timing yet (PLAN, Stage B).
    e.row.enabled = false;
    e.row.help = "60 FPS, as on the console. Higher rates are not checked with this game yet.";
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
  const std::string value = CvarValue(c.cvar, defaults);
  if (c.choices.empty()) {
    // A key binding: the keys as they are ("Semicolon,Space" -> "SEMICOLON OR SPACE").
    std::string keys = value.empty() ? std::string("None") : value;
    for (size_t p = keys.find(','); p != std::string::npos; p = keys.find(',')) {
      keys.replace(p, 1, " or ");
    }
    e.row.choices.push_back(keys);
    e.values.push_back(value);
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

// A vendor file's row: its state, and DOWNLOAD while it isn't there.
Entry FromExtra(Extra extra) {
  Entry e;
  e.extra = int(extra);
  const bool dlss = extra == Extra::kDlss;
  e.row.key = dlss ? "extra:dlss" : "extra:xess";
  e.row.label = ExtraName(extra) + " files";
  const std::string what = dlss ? "NVIDIA's DLSS upscaler" : "Intel's XeSS upscaler";
  const std::string not_yet = dlss ? " DLSS itself isn't in the game yet." : " XeSS itself isn't in the game yet.";
  const ExtraStatus s = GetExtraStatus(extra);
  switch (s.state) {
    case ExtraStatus::State::kUnavailable:
      e.row.choices = {"Not available"};
      e.row.enabled = false;
      e.row.help = s.message + not_yet;
      break;
    case ExtraStatus::State::kMissing:
      e.row.choices = {"Not downloaded", "Download (" + ExtraSizeText(extra) + ")"};
      e.row.help = what + ", downloaded from " + (dlss ? "NVIDIA" : "Intel") +
                   " when you pick DOWNLOAD and press A; you accept " + ExtraLicence(extra) + "." + not_yet;
      break;
    case ExtraStatus::State::kDownloading:
      e.row.choices = {fmt::format("Downloading {}%", s.percent)};
      e.row.enabled = false;
      e.row.help = what + ", downloading from " + (dlss ? "NVIDIA" : "Intel") + "." + not_yet;
      break;
    case ExtraStatus::State::kReady:
      e.row.choices = {"Downloaded"};
      e.row.enabled = false;
      e.row.help = what + " is beside the game." + not_yet;
      break;
    case ExtraStatus::State::kFailed:
      e.row.choices = {"Failed", "Try again"};
      e.row.help = s.message + " Pick TRY AGAIN and press A." + not_yet;
      break;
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
      if (row.page == kCategories[category].model_page) {
        out.push_back(FromModel(row));
      }
    }
  }
  if (category == kGraphics) {
    out.push_back(FromExtra(Extra::kDlss));
    out.push_back(FromExtra(Extra::kXess));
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
  // Sharpening only acts with AMD FSR 1 or AMD CAS: locked while the upscaling is bilinear (choice 0).
  for (size_t i = 0; i < out.size(); ++i) {
    if (out[i].row.key != "sharpening") {
      continue;
    }
    for (size_t k = 0; k < out.size(); ++k) {
      if (out[k].row.key == "upscaling") {
        out[i].row.lock_row = int(k);
        out[i].row.lock_choices = {0};
        out[i].row.help += " Only with AMD FSR 1 or AMD CAS upscaling.";
      }
    }
  }
  for (Entry& e : out) {
    if (e.row.key == "upscaling") {
      e.row.help += " Only acts when the internal resolution is smaller than your screen.";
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
  if (category == kGraphics) {
    entries.push_back(FromExtra(Extra::kDlss));
    entries.push_back(FromExtra(Extra::kXess));
  } else if (category == kSystem) {
    entries.push_back(FromUpdate());
  }
  for (Entry& e : entries) {
    ForGameRow(e);
    rows.push_back(std::move(e.row));
  }
  return rows;
}

PcPage PcCategoryPage(int category, bool defaults) {
  PcPage page{PcCategoryTitle(category), {}};
  for (Entry& e : Entries(category, defaults)) {
    page.rows.push_back(std::move(e.row));
  }
  return page;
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
    if (!e.row.enabled || index == e.row.index || index < 0 || index >= int(e.row.choices.size())) {
      continue;
    }
    if (e.extra >= 0) {
      result.download = index == 1 ? e.extra : result.download;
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

std::string PcDownloadQuestion(int extra) {
  const Extra x = Extra(extra);
  return ForGame(fmt::format("Download {} ({}) from {} now? By downloading you accept {}.", ExtraName(x),
                             ExtraSizeText(x), x == Extra::kDlss ? "NVIDIA" : "Intel", ExtraLicence(x)));
}

void PcStartDownload(int extra) { StartExtraDownload(Extra(extra)); }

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
