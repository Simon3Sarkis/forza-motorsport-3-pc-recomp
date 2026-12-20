// forza3 - ReXGlue Recompiled Project (Forza Motorsport 3, Xbox 360)
//
// The app: paths, the player's settings file, PC SETTINGS (forza3_pc_settings, forza3_menu) and game updates
// (forza3_update).

#pragma once

#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <thread>
#include <chrono>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/input/active_device.h>
#include <rex/rex_app.h>
#include <rex/ui/overlay/launcher_overlay.h>
#include <rex/ui/window.h>
#include <rex/ui/windowed_app_context.h>

#include "forza3_devices.h"
#include "forza3_disc2.h"
#include "forza3_frame_pacing.h"
#include "forza3_install.h"
#include "forza3_keys.h"
#include "forza3_prompts.h"
#include "forza3_launcher.h"
#include "forza3_widescreen.h"
#include "forza3_stall_sampler.h"
#include "forza3_pc_settings.h"
#include "forza3_shader_prep.h"
#include "forza3_update.h"

class Forza3App : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static bool UnderRecompLauncher() {
    const char* v = std::getenv("RECOMPLAUNCHER");
    return v && *v && std::strcmp(v, "0") != 0;
  }

  static std::unique_ptr<rex::ui::WindowedApp> Create(rex::ui::WindowedAppContext& ctx) {
    return std::unique_ptr<Forza3App>(new Forza3App(ctx, "forza3", forza3_PPCImageConfig));
  }

  // Portable layout: a relative game folder resolves next to the exe, and portable.txt beside the exe
  // keeps saves and caches there too. Started by RecompLauncher (RECOMPLAUNCHER_DATA): saves there,
  // shader cache in its cache subfolder (left out of save backups). An explicitly set user_data_root /
  // cache_root (test runs pass per-run folders) always wins.
  void OnConfigurePaths(rex::PathConfig& paths) override {
    // Started by "restart now" (PC SETTINGS): the old game ends first (it holds the saves and the GPU).
    forza3::WaitForPreviousInstance();
    // After an update: the files it renamed (.old) go now that the old game has ended.
    forza3::UpdaterStartup();
    const auto exe_dir = rex::filesystem::GetExecutableFolder();
    if (std::filesystem::exists(exe_dir / "portable.txt")) {
      if (!rex::cvar::HasNonDefaultValue("user_data_root")) {
        paths.user_data_root = exe_dir / "userdata";
      }
      if (!rex::cvar::HasNonDefaultValue("cache_root")) {
        paths.cache_root = paths.user_data_root / "cache";
      }
    }
    if (const char* data = std::getenv("RECOMPLAUNCHER_DATA"); data && *data) {
      const std::filesystem::path data_dir = std::filesystem::u8path(data);
      if (!rex::cvar::HasNonDefaultValue("user_data_root")) {
        paths.user_data_root = data_dir;
      }
      if (!rex::cvar::HasNonDefaultValue("cache_root")) {
        paths.cache_root = data_dir / "cache";
      }
    }
    // The player's settings (PC SETTINGS) on top of the shipped forza3.toml: forza3.user.toml beside the
    // exe. Scripted runs (tests) keep theirs in their own user data folder, so they never touch the
    // player's file. Command-line values still win.
    user_settings_path_ = IsScriptedRun() ? paths.user_data_root / "forza3.user.toml"
                                          : exe_dir / "forza3.user.toml";
#if !REX_PLATFORM_WIN32
    // Linux: beside the program is an AppImage's usr/bin (read only when mounted, replaced by updates), so
    // without portable.txt the settings and the logs go with the saves (~/.local/share/forza3, or
    // RECOMPLAUNCHER_DATA). Windows unchanged.
    if (!std::filesystem::exists(exe_dir / "portable.txt")) {
      std::error_code ec;
      std::filesystem::create_directories(paths.user_data_root, ec);
      user_settings_path_ = paths.user_data_root / "forza3.user.toml";  // scripted runs: theirs already
      if (rex::cvar::Query<std::string>("log_file").empty()) {
        std::filesystem::create_directories(paths.user_data_root / "logs", ec);
        rex::cvar::SetFlagFromCommandLine("log_file",
                                          rex::path_to_utf8(paths.user_data_root / "logs" / "forza3.log"));
      }
    }
#endif
    paths.config_path = user_settings_path_;
    rex::cvar::LoadConfig(user_settings_path_);
    // RecompLauncher's big-picture mode (a TV, the Deck's Game Mode): full screen, unless the command line
    // says otherwise.
    if (const char* mode = std::getenv("RECOMPLAUNCHER_MODE");
        mode && std::strcmp(mode, "bigpicture") == 0 &&
        rex::cvar::GetFlagSource("fullscreen") != rex::cvar::Source::kCommandLine) {
      rex::cvar::SetFlagFromCommandLine("fullscreen", "true");
    }
    // Disc 1 (forza3_launcher): game_data_root from the command line or the player's settings, else game\
    // next to the exe (the setup puts it there), else a Disc 1 .iso next to the exe.
#if REX_PLATFORM_WIN32
    paths.game_data_root = forza3::FindGame(exe_dir);
#else
    // Linux: the program is in usr/bin of the release folder or inside the AppImage, so game\ (or the .iso)
    // goes next to the AppImage file ($APPIMAGE, set by its runtime) or next to AppRun ($APPDIR); next to the
    // program itself as before (a build folder, the Deck test package).
    std::filesystem::path game_base = exe_dir;
    if (const char* appimage = std::getenv("APPIMAGE"); appimage && *appimage) {
      game_base = std::filesystem::u8path(appimage).parent_path();
    } else if (const char* appdir = std::getenv("APPDIR"); appdir && *appdir) {
      game_base = std::filesystem::u8path(appdir);
    }
    paths.game_data_root = forza3::FindGame(game_base);
#endif
    // No playable game (the first start): the setup window (forza3_install), before the game's window.
    // Closed, or the installed copy started in this one's place: this process ends here.
    if (!forza3::RunSetup(exe_dir, IsScriptedRun(), &paths.game_data_root)) {
      std::exit(0);
    }
  }

  // Just the game's name: no version, build or other numbers (the owner's ask).
  std::string GetWindowTitle() const override { return "Forza Motorsport 3"; }

  // The old launcher (the SDK's settings window): no longer before the game (settings live in PC SETTINGS;
  // the setup window asks for the discs, forza3_install). Kept only where that window doesn't exist (Linux /
  // Steam Deck) and there is no playable game, or when `launcher` is turned on.
  std::optional<rex::PathConfig> OnFinalizePaths(const rex::PathConfig& defaults,
                                                 std::function<void(rex::PathConfig)> resume) override {
    const auto check = forza3::CheckGame(defaults.game_data_root);
    const auto disc2 = forza3::FindDisc2(defaults.game_data_root);
    // In every log, so a report says which discs it ran from.
    REXLOG_INFO("Setup: disc 1 {} - {}", rex::path_to_utf8(defaults.game_data_root), check.message);
    REXLOG_INFO("Setup: disc 2 {}", disc2.empty() ? std::string("not found") : rex::path_to_utf8(disc2));
    if (rex::cvar::Query<bool>("forza3_check_setup")) {
      std::exit(check.ok ? 0 : 2);  // the check only (tests, support): no window, no game
    }
    if (!check.ok && UnderRecompLauncher()) {
      // RecompLauncher chose the discs: no setup window or picker here, so say why and end (exit code 2,
      // explained in recomplauncher.json) instead of starting without a game.
      REXLOG_ERROR("Setup: Disc 1 not usable under RecompLauncher: {}", check.message);
      rex::FlushLogging();
      std::exit(2);
    }
    if (IsScriptedRun() || (check.ok && !rex::cvar::Query<bool>("launcher")) || !imgui_drawer()) {
      return defaults;
    }
#if REX_PLATFORM_WIN32
    if (!rex::cvar::Query<bool>("launcher")) {
      return defaults;  // the setup was closed without a game: nothing to show here
    }
#endif
    rex::ui::LauncherDialog::Options options;
    options.title = "Forza Motorsport 3";
    options.subtitle = "PC port";
    options.game_path = defaults.game_data_root;
    options.settings_path = user_settings_path_;
    options.defaults_path = rex::filesystem::GetExecutableFolder() / "forza3.toml";
    options.picker_hint =
        "Select Forza Motorsport 3 Disc 1 (Play Disc): the disc image (.iso), read as it is, or a folder "
        "with its files. Disc 2 (car and track packs) is found by itself when its .iso is next to Disc 1's.";
    // As in PC SETTINGS (forza3_pc_settings): no 16:10, Forza keeps 16:9 with bars there.
    options.aspect_values = {"16:9", "auto", "16:10", "21:9", "32:9"};
    options.aspect_label = "Picture shape";
    options.aspect_help = forza3::kPictureShapeHelp;
    auto play = [this, defaults, resume](const std::filesystem::path& game) {
      rex::PathConfig paths = defaults;
      paths.game_data_root = game;
      // After the launcher's last frame: the runtime starts outside the UI drawer.
      app_context().CallInUIThreadDeferred([this, paths, resume]() {
        launcher_.reset();
        resume(paths);
      });
    };
    auto quit = [this]() {
      app_context().CallInUIThreadDeferred([this]() {
        launcher_.reset();
        app_context().QuitFromUIThread();
      });
    };
    launcher_ = std::make_unique<rex::ui::LauncherDialog>(imgui_drawer(), window(), std::move(options),
                                                          forza3::CheckGame, std::move(play), std::move(quit));
    return std::nullopt;
  }

  void OnPostSetup() override {
    // The GPU's settings exist once the graphics system is up. A wide or tall picture rebuilds the GPU
    // context once, before the first frame, for its X or Y render scale.
    if (forza3::ApplyWideScreenSettings() && runtime() && runtime()->graphics_system()) {
      runtime()->graphics_system()->RequestContextReset();
    }
    forza3::StartStallSampler(runtime());
    // RecompLauncher's controller hint: the prompts start as that pad's (until another device is used).
    if (const char* pad = std::getenv("RECOMPLAUNCHER_PAD"); pad && UnderRecompLauncher() &&
        rex::cvar::Query<std::string>("input_prompts") == "auto") {
      if (std::strcmp(pad, "playstation") == 0) {
        rex::input::NoteInputUsed(rex::input::InputFamily::kPlayStation);
      } else if (std::strcmp(pad, "nintendo") == 0) {
        rex::input::NoteInputUsed(rex::input::InputFamily::kNintendo);
      } else if (std::strcmp(pad, "xbox") == 0) {
        rex::input::NoteInputUsed(rex::input::InputFamily::kXbox);
      }
    }
    forza3::StartKeyboardLayer();
    forza3::StartKeyPrompts(runtime());
    if (!window()) {
      return;
    }
    // The icon the setup made from the game's own files (none is shipped).
    forza3::ApplyGameIcon(window()->GetNativeWindowHandle());
    // PC SETTINGS in the game's menus: the launcher's settings, used on the UI thread.
    rex::ui::SettingsModel::Config config;
    config.settings_path = user_settings_path_;
    config.defaults_path = rex::filesystem::GetExecutableFolder() / "forza3.toml";
    config.in_game = true;
    // A new internal resolution (render scale) applies at once: the GPU state is rebuilt with it.
    config.reset_gpu_context = [this]() {
      return runtime() && runtime()->graphics_system() && runtime()->graphics_system()->RequestContextReset();
    };
    // A new picture shape applies at once too: the wide-picture settings, then (when the X render scale
    // changes) the GPU state rebuilt as for the internal resolution.
    config.apply_aspect_ratio = [this]() {
      const std::string factor = rex::cvar::GetFlagByName("draw_resolution_scale_x_factor"),
                        factor_y = rex::cvar::GetFlagByName("draw_resolution_scale_y_factor");
      forza3::ApplyWideScreenSettings();
      if ((rex::cvar::GetFlagByName("draw_resolution_scale_x_factor") != factor ||
           rex::cvar::GetFlagByName("draw_resolution_scale_y_factor") != factor_y) &&
          runtime() &&
          runtime()->graphics_system()) {
        runtime()->graphics_system()->RequestContextReset();
      }
    };
    settings_ = std::make_unique<rex::ui::SettingsModel>(window(), std::move(config));
    forza3::SetPcSettingsModel(
        settings_.get(),
        [this](std::function<void()> task) { app_context().CallInUIThreadDeferred(std::move(task)); },
        user_settings_path_);
    // QUIT (main and pause menus) and "restart now": as closing the window.
    forza3::SetPcQuit([this]() {
      app_context().CallInUIThreadDeferred([this]() {
        if (auto* w = window()) {
          w->RequestClose();
        }
      });
    });
    // GAME UPDATES (PC SETTINGS, SYSTEM): the check at start, when it's on.
    forza3::StartUpdateCheck(IsScriptedRun());
    // Test only: the SDK's in-game settings menu over the game (forza3_test_sdk_menu_ms).
    if (const int ms = rex::cvar::Query<int32_t>("forza3_test_sdk_menu_ms"); ms > 0 && imgui_drawer()) {
      test_menu_thread_ = std::thread([this, ms]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(ms));
        app_context().CallInUIThreadDeferred([this]() { OpenSdkTestMenu(); });
      });
    }
  }

  void OpenSdkTestMenu() {
    if (launcher_) {
      return;
    }
    rex::ui::LauncherDialog::Options options;
    options.title = "PC SETTINGS";
    options.subtitle = "SDK in-game menu (test)";
    options.settings_path = user_settings_path_;
    options.defaults_path = rex::filesystem::GetExecutableFolder() / "forza3.toml";
    options.in_game = true;
    options.in_game_note = "Test menu.";
    options.reset_gpu_context = [this]() {
      return runtime() && runtime()->graphics_system() && runtime()->graphics_system()->RequestContextReset();
    };
    auto close = [this]() {
      app_context().CallInUIThreadDeferred([this]() {
        launcher_.reset();
        SetGuestInputBlocked(false);
        REXLOG_INFO("Test: SDK in-game menu closed");
      });
    };
    launcher_ = std::make_unique<rex::ui::LauncherDialog>(
        imgui_drawer(), window(), std::move(options), forza3::CheckGame,
        [close](const std::filesystem::path&) { close(); }, close);
    SetGuestInputBlocked(true);
    REXLOG_INFO("Test: SDK in-game menu opened");
  }

  ~Forza3App() override {
    if (test_menu_thread_.joinable()) {
      test_menu_thread_.join();
    }
    forza3::SetPcQuit({});
    forza3::SetPcSettingsModel(nullptr, {}, {});
  }

  // Before the runtime starts: the guest vblank rate is read once, when its thread starts.
  void OnPreSetup(rex::RuntimeConfig& config) override {
    (void)config;
    forza3::ApplyFrameRateSettings();
  }

  // Runtime built, XEX loaded, game not started yet: give it what a retail console with a hard drive has
  // (the utility partition, disc 2's DLC installed).
  void OnPreLaunchModule() override {
    forza3::MountUtilityDrive(runtime());
    const bool disc2_ok = forza3::InstallDisc2Content(runtime());
    if (forza3::SetupDisc2Only()) {
      // The setup's own run: only disc 2's packs.
      REXLOG_INFO("Setup: disc 2 packs {}", disc2_ok ? "installed" : "failed");
      rex::FlushLogging();
      std::_Exit(disc2_ok ? 0 : 3);
    }
    forza3::PrepareShaders(runtime());
  }

 private:
  static bool IsScriptedRun() { return !rex::cvar::Query<std::string>("input_script").empty(); }

  std::filesystem::path user_settings_path_;
  std::unique_ptr<rex::ui::LauncherDialog> launcher_;
  std::unique_ptr<rex::ui::SettingsModel> settings_;
  std::thread test_menu_thread_;
};
