// forza3 - shader preparation before the first frame (see forza3_shader_prep.cpp).
#pragma once

#include <filesystem>

namespace rex {
class Runtime;
}

namespace forza3 {

// Rebuilds the shaders listed in forza3_shader_prep.inc from the player's game (program image, .fxobj
// files, .fxobj entries in the game's zips), checks each against its hash, and appends the missing
// ones and every pipeline whose shaders are then all present to the shader cache. The SDK builds the
// stored pipelines at start. Call after the XEX is loaded and before the cache is (OnPreLaunchModule).
void PrepareShaders(rex::Runtime* runtime);

}  // namespace forza3
