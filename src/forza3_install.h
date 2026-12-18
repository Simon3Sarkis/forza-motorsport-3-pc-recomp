// forza3 - setup: the small install window on the first start (Windows), the game's icon from the
// player's own files, the installed layout. See forza3_install.cpp.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace forza3 {

// Called first thing at start (OnConfigurePaths). Without a playable game (or after a port update
// that has to redo part of the install) a player's start shows the setup window. Returns true when
// this process goes on into the game (*game_path may be updated), false when it should end (setup
// closed, or the installed copy was started in its place). Scripted runs and the setup's own child
// runs never show it.
bool RunSetup(const std::filesystem::path& exe_dir, bool scripted, std::filesystem::path* game_path);

// The icon the setup made from the game's files (forza3.ico next to the exe) on the game window.
void ApplyGameIcon(void* native_window);

// The red/grey Forza "F" emblem the game's UI draws (Media/UI/Textures.zip, UI4/Common/Forza_Logo3.xds),
// decoded to RGBA. Returns an error message or "".
std::string DecodeForzaEmblem(const std::filesystem::path& game_dir, std::vector<uint8_t>* rgba, int* width,
                              int* height);

// Setup's own child run (--forza3_setup_disc2_only): true while installing disc 2's packs and nothing
// else (OnPreLaunchModule ends the process after them).
bool SetupDisc2Only();

}  // namespace forza3
