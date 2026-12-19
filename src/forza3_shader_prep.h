// forza3 - shader preparation before the first frame (see forza3_shader_prep.cpp).
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace rex {
class Runtime;
}

namespace forza3 {

// Rebuilds the shaders listed in forza3_shader_prep.inc from the player's game (program image, .fxobj
// files, .fxobj entries in the game's zips), checks each against its hash, and appends the missing
// ones and every pipeline whose shaders are then all present to the shader cache. The SDK builds the
// stored pipelines at start. Call after the XEX is loaded and before the cache is (OnPreLaunchModule).
void PrepareShaders(rex::Runtime* runtime);

// One entry of a game zip (stored or XMemCompress LZX), read through the game's file system
// ("game:\\Media\\UI\\Textures.zip"). False if the zip or the entry can't be read.
bool ReadGameZipEntry(rex::Runtime* runtime, const char* zip_path, const std::string& entry,
                      std::vector<uint8_t>& out);

}  // namespace forza3
