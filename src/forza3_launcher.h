// forza3 - setup: where the game's discs are (an .iso, read in place, or an extracted folder) and the check
// the launcher shows. See forza3_launcher.cpp.

#pragma once

#include <filesystem>

#include <rex/ui/overlay/launcher_overlay.h>

namespace forza3 {

// Disc 1: game_data_root (command line or the player's settings), else an extracted game\ folder next to
// the exe, else a Disc 1 image (.iso) next to the exe. Empty if none.
std::filesystem::path FindGame(const std::filesystem::path& exe_dir);

// Disc 2 (car and track packs): disc2_path if set (an .iso or a folder), else a disc2\ folder next to the
// exe or next to the game folder, else a Disc 2 image (.iso) next to Disc 1's image or next to the exe.
// Empty if none.
std::filesystem::path FindDisc2(const std::filesystem::path& game_path);

// Whether a disc image or folder holds Forza Motorsport 3's Disc 1, and which version. The version this
// port was recompiled from is "ready"; another is allowed with a warning (it may not start).
rex::ui::LauncherDialog::GameCheck CheckGame(const std::filesystem::path& path);

}  // namespace forza3
