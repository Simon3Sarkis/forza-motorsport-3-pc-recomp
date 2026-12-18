// forza3 - updates from the project's GitHub releases (PC SETTINGS, SYSTEM: GAME UPDATES), after FIFA
// Street 3's updater.
//
// Check: one request to GitHub for the newest release (pre-releases count too), compared with the VERSION
// file next to the program. Nothing is downloaded without the player: UPDATE NOW downloads the release's
// Windows zip (*-windows-x64.zip), checks it against the SHA-256 GitHub lists for it, unpacks it with
// Windows' own tar.exe and puts its files over the program's (files in use are renamed to .old first and
// removed at the next start). Settings (forza3.user.toml), saves, the shader cache and the game files are
// not in a release, so they stay. RESTART NOW starts the new version (PcRestartGame). Started by
// RecompLauncher, the row only says that RecompLauncher updates the game.

#pragma once

#include <cstdint>
#include <string>

namespace forza3 {

struct UpdateStatus {
  enum class State { kIdle, kChecking, kLatest, kAvailable, kDownloading, kReady, kFailed, kManaged };
  State state = State::kIdle;
  std::string current;   // this program's version ("" = a development build)
  std::string latest;    // after a check: the newest release's version
  bool can_install = false;  // kAvailable: the release has a Windows zip this program can install
  int percent = 0;       // kDownloading
  std::string message;   // kFailed / kManaged
};

UpdateStatus GetUpdateStatus();
// Changes whenever the status does (to redraw the row).
uint32_t UpdateGeneration();

// The first thing at start: remove the files an update renamed (.old) if they are free now.
void UpdaterStartup();
// The check at start (update_check on, not scripted, not RecompLauncher, a VERSION file), on its own thread.
void StartUpdateCheck(bool scripted);
// Both on threads of their own; nothing happens while one runs.
void CheckForUpdate();
void InstallUpdate();
bool UpdateCheckOffered();  // false when RecompLauncher updates the game

// Version comparison: "v0.1.0" > "0.0.1"; a "-suffix" is ignored.
bool IsNewerVersion(const std::string& candidate, const std::string& current);

}  // namespace forza3
