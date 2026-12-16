// forza3 - ReXGlue Recompiled Project (Forza Motorsport 3, Xbox 360)
//
// Stage A (1:1) app: only what is needed to start the game. No launcher, settings page or updater yet
// (those come from the FIFA Street 3 port in Stage B / for the first release).

#pragma once

#include <cstdlib>
#include <filesystem>
#include <memory>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/rex_app.h>
#include <rex/ui/windowed_app_context.h>

#include "forza3_devices.h"
#include "forza3_disc2.h"
#include "forza3_shader_prep.h"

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
  }

  // Runtime built, XEX loaded, game not started yet: give it what a retail console with a hard drive has
  // (the utility partition, disc 2's DLC installed).
  void OnPreLaunchModule() override {
    forza3::MountUtilityDrive(runtime());
    forza3::InstallDisc2Content(runtime());
    forza3::PrepareShaders(runtime());
  }
};
