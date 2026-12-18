// forza3 - ReXGlue Recompiled Project (Forza Motorsport 3, Xbox 360)
//
// The app: paths, the player's settings file, PC SETTINGS (forza3_pc_settings, forza3_menu) and game updates
// (forza3_update).

#pragma once

#include <cstdlib>
#include <filesystem>
#include <memory>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/rex_app.h>
#include <rex/ui/overlay/launcher_overlay.h>
#include <rex/ui/window.h>
#include <rex/ui/windowed_app_context.h>

#include "forza3_devices.h"
#include "forza3_disc2.h"
#include "forza3_frame_pacing.h"
#include "forza3_widescreen.h"
#include "forza3_pc_settings.h"
#include "forza3_shader_prep.h"
#include "forza3_update.h"

class Forza3App : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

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
    if (paths.game_data_root.is_relative()) {
      paths.game_data_root = exe_dir / paths.game_data_root;
    }
    // No game_data_root given (or it holds no default.xex): the extracted disc 1 in game\ next to the exe.
    if (!std::filesystem::exists(paths.game_data_root / "default.xex") &&
        std::filesystem::exists(exe_dir / "game" / "default.xex")) {
      paths.game_data_root = exe_dir / "game";
    }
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
    paths.config_path = user_settings_path_;
    rex::cvar::LoadConfig(user_settings_path_);
  }

  void OnPostSetup() override {
    // The GPU's settings exist once the graphics system is up. A wide picture rebuilds the GPU context
    // once, before the first frame, for its X render scale.
    if (forza3::ApplyWideScreenSettings() && runtime() && runtime()->graphics_system()) {
      runtime()->graphics_system()->RequestContextReset();
    }
    if (!window()) {
      return;
    }
    // PC SETTINGS in the game's menus: the launcher's settings, used on the UI thread.
    rex::ui::SettingsModel::Config config;
    config.settings_path = user_settings_path_;
    config.defaults_path = rex::filesystem::GetExecutableFolder() / "forza3.toml";
    config.in_game = true;
    // A new internal resolution (render scale) applies at once: the GPU state is rebuilt with it.
    config.reset_gpu_context = [this]() {
      return runtime() && runtime()->graphics_system() && runtime()->graphics_system()->RequestContextReset();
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
  }

  ~Forza3App() override {
    forza3::SetPcQuit({});
    forza3::SetPcSettingsModel(nullptr, {}, {});
  }

  // Runtime built, XEX loaded, game not started yet: give it what a retail console with a hard drive has
  // (the utility partition, disc 2's DLC installed).
  // Before the runtime starts: the guest vblank rate is read once, when its thread starts.
  void OnPreSetup(rex::RuntimeConfig& config) override {
    (void)config;
    forza3::ApplyFrameRateSettings();
  }

  void OnPreLaunchModule() override {
    forza3::MountUtilityDrive(runtime());
    forza3::InstallDisc2Content(runtime());
    forza3::PrepareShaders(runtime());
  }

 private:
  static bool IsScriptedRun() { return !rex::cvar::Query<std::string>("input_script").empty(); }

  std::filesystem::path user_settings_path_;
  std::unique_ptr<rex::ui::SettingsModel> settings_;
};
