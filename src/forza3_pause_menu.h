#pragma once

#include <memory>

namespace rex::ui {
class PauseMenu;
}

// The SDK's pause menu (rex/ui/overlay/pause_menu.h) on the game's pause screen (forza3_pause.h). UI thread, both.
namespace forza3 {
void ConnectPauseScreen(std::unique_ptr<rex::ui::PauseMenu> menu);
void DisconnectPauseScreen();
}  // namespace forza3
