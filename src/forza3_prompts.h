// forza3 - keyboard prompts: the game's button pictures show the keys while the keyboard is in use
// (see forza3_prompts.cpp).
#pragma once

namespace rex {
class Runtime;
}

namespace forza3 {

// Reads the button pictures from the player's Textures.zip and starts the thread that swaps them in the
// console's memory. Once, after the game's files are mounted (OnPostSetup).
void StartKeyPrompts(rex::Runtime* runtime);

}  // namespace forza3
