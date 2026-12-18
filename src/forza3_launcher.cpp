// forza3 - setup: the player's discs, as a disc image (.iso, read in place, nothing extracted) or as an
// extracted folder, whichever they have.
//
// Disc 1 (Play Disc) is the game; the launcher asks for it the first time and saves the choice in
// forza3.user.toml (game_data_root). Disc 2 (Content Install Disc) is found by itself: a disc2\ folder
// next to the exe or next to the game folder, or its .iso next to Disc 1's .iso (or next to the exe); disc2_path names it
// otherwise. Its car and track packs are installed on the first start (forza3_disc2.cpp).
// RecompLauncher extracts both discs into game\ and disc2\ (packaging/recomplauncher.json).

#include "forza3_launcher.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <span>
#include <string>
#include <vector>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/filesystem/devices/disc_image_device.h>
#include <rex/filesystem/entry.h>
#include <rex/filesystem/file.h>
#include <rex/logging.h>
#include <rex/system/xtypes.h>

REXCVAR_DEFINE_BOOL(launcher, false, "Forza 3",
                    "Show the old launcher (game discs and settings) before the game starts. Off: the setup "
                    "window asks for the discs on the first start and the settings are in PC SETTINGS. "
                    "Linux / Steam Deck still show it when there is no game");
REXCVAR_DEFINE_BOOL(forza3_check_setup, false, "Forza 3",
                    "Log which discs would be used (and the check of disc 1), then exit: 0 = playable");
REXCVAR_DECLARE(std::string, disc2_path);

namespace forza3 {

namespace fs = std::filesystem;

namespace {

// Disc 1's default.xex this port was recompiled from (Ultimate Collection, USA, version 0.0.0.8; SHA-1
// A0B5A258..., config/supported-discs.json): size and FNV-1a 64.
constexpr uint64_t kXexSize = 13250560;
constexpr uint64_t kXexFnv1a64 = 0x8ac9eff00e979d4dull;
constexpr uint32_t kTitleId = 0x4D53084D;
// Disc 2's default.xex is its installer program (4169728 bytes); the packages are in kPackageDir.
constexpr uint64_t kDisc2XexSize = 4169728;
constexpr const char* kPackageDir = "Content/0000000000000000/4D53084D/00000002";

uint64_t Fnv1a64(std::span<const uint8_t> data) {
  uint64_t h = 0xcbf29ce484222325ull;
  for (uint8_t b : data) {
    h = (h ^ b) * 0x100000001b3ull;
  }
  return h;
}

uint32_t ReadBe32(const std::vector<uint8_t>& d, size_t at) {
  return at + 4 <= d.size() ? uint32_t(d[at]) << 24 | uint32_t(d[at + 1]) << 16 | uint32_t(d[at + 2]) << 8 |
                                  uint32_t(d[at + 3])
                            : 0;
}

// Title ID and version from the XEX2 execution info header (key 0x00040006); 0 if absent.
void ReadExecutionInfo(const std::vector<uint8_t>& xex, uint32_t& title_id, uint32_t& version) {
  title_id = version = 0;
  const uint32_t count = ReadBe32(xex, 0x14);
  for (uint32_t i = 0; i < count && i < 64; ++i) {
    const size_t entry = 0x18 + size_t(i) * 8;
    if (ReadBe32(xex, entry) == 0x00040006) {
      const size_t info = ReadBe32(xex, entry + 4);
      version = ReadBe32(xex, info + 4);
      title_id = ReadBe32(xex, info + 12);
      return;
    }
  }
}

bool IsIso(const fs::path& p) {
  std::string ext = p.extension().string();
  for (auto& c : ext) {
    c = char(std::tolower(static_cast<unsigned char>(c)));
  }
  return ext == ".iso";
}

// default.xex of a folder or disc image (empty on failure); *image_ok false if the file is no disc image.
std::vector<uint8_t> ReadXex(const fs::path& path, bool* image_ok) {
  std::vector<uint8_t> xex;
  *image_ok = true;
  std::error_code ec;
  if (fs::is_directory(path, ec)) {
    const auto xex_path = path / "default.xex";
    FILE* f = rex::filesystem::OpenFile(xex_path, "rb");
    if (f) {
      xex.resize(size_t(fs::file_size(xex_path, ec)));
      xex.resize(fread(xex.data(), 1, xex.size(), f));
      fclose(f);
    }
    return xex;
  }
  rex::filesystem::DiscImageDevice device("\\Device\\LauncherCheck", path);
  if (!device.Initialize()) {
    *image_ok = false;
    return xex;
  }
  rex::filesystem::Entry* entry = device.ResolvePath("default.xex");
  rex::filesystem::File* file = nullptr;
  if (!entry || XFAILED(entry->Open(0x80000000 /* GENERIC_READ */, &file)) || !file) {
    return xex;
  }
  xex.resize(entry->size());
  size_t read = 0;
  if (XFAILED(file->ReadSync(std::span<uint8_t>(xex), 0, &read)) || read != xex.size()) {
    xex.clear();
  }
  file->Destroy();
  return xex;
}

// A Disc 2 image: has the package folder.
bool IsDisc2Image(const fs::path& iso) {
  rex::filesystem::DiscImageDevice device("\\Device\\Disc2Check", iso);
  return device.Initialize() && device.ResolvePath(kPackageDir) != nullptr;
}

std::vector<fs::path> IsosIn(const fs::path& dir) {
  std::vector<fs::path> isos;
  std::error_code ec;
  if (dir.empty() || !fs::is_directory(dir, ec)) {
    return isos;
  }
  for (const auto& entry : fs::directory_iterator(dir, ec)) {
    if (IsIso(entry.path()) && entry.is_regular_file(ec)) {
      isos.push_back(entry.path());
    }
  }
  std::sort(isos.begin(), isos.end());
  return isos;
}

std::string Disc2Line(const fs::path& game_path) {
  const fs::path disc2 = FindDisc2(game_path);
  if (disc2.empty()) {
    return " Disc 2 (car and track packs) not found: put its .iso next to Disc 1's, or its files in a "
           "disc2 folder next to the game, to install them.";
  }
  return fmt::format(" Disc 2 found ({}): its car and track packs are installed on the first start.",
                     rex::path_to_utf8(disc2.filename()));
}

rex::ui::LauncherDialog::GameCheck CheckXex(const std::vector<uint8_t>& xex, const fs::path& path) {
  if (xex.size() < 4 || std::memcmp(xex.data(), "XEX2", 4) != 0) {
    return {false, "This has no Xbox 360 game executable (default.xex)."};
  }
  uint32_t title_id, version;
  ReadExecutionInfo(xex, title_id, version);
  if (title_id == kTitleId && xex.size() == kDisc2XexSize) {
    return {false,
            "This is Disc 2 (Content Install Disc). Select Disc 1 (Play Disc); Disc 2 is found by "
            "itself when its .iso is next to Disc 1's."};
  }
  const uint64_t hash = Fnv1a64(xex);
  if (xex.size() == kXexSize && hash == kXexFnv1a64) {
    return {true, "Ready: Forza Motorsport 3 Ultimate Collection (USA), the version this port was made "
                  "and tested with." + Disc2Line(path)};
  }
  // Logged so a report of how it ran says which version it was.
  REXLOG_WARN("Game check: untested version: title {:08X}, version {:08X}, default.xex {} bytes, FNV-1a 64 "
              "{:016x}",
              title_id, version, xex.size(), hash);
  const std::string id = fmt::format("title {:08X}, version {:08X}", title_id, version);
  if (title_id != kTitleId) {
    return {true,
            fmt::format("Untested: this isn't Forza Motorsport 3 ({}). This port is made from the Ultimate "
                        "Collection (USA); another game will not run. You can still try it.",
                        id),
            true};
  }
  return {true,
          fmt::format("Untested version of Forza Motorsport 3 ({}). This port is made from the Ultimate "
                      "Collection (USA); another version may not start or may not work correctly. You can "
                      "still try it.",
                      id) +
              Disc2Line(path),
          true};
}

}  // namespace

fs::path FindGame(const fs::path& exe_dir) {
  std::error_code ec;
  // 1. The command line or the player's settings file.
  fs::path configured = rex::cvar::Query<std::string>("game_data_root");
  if (!configured.empty()) {
    configured = configured.is_relative() ? exe_dir / configured : configured;
    if (fs::exists(configured, ec)) {
      return configured;
    }
  }
  // 2. An extracted game folder next to the exe.
  if (fs::is_regular_file(exe_dir / "game" / "default.xex", ec)) {
    return exe_dir / "game";
  }
  // 3. A Disc 1 image next to the exe (not Disc 2's).
  for (const auto& iso : IsosIn(exe_dir)) {
    if (!IsDisc2Image(iso)) {
      return iso;
    }
  }
  return configured;
}

fs::path FindDisc2(const fs::path& game_path) {
  std::error_code ec;
  const fs::path exe_dir = rex::filesystem::GetExecutableFolder();
  if (std::string configured = REXCVAR_GET(disc2_path); !configured.empty()) {
    fs::path p = fs::u8path(configured);
    return p.is_relative() ? exe_dir / p : p;
  }
  if (fs::is_directory(exe_dir / "disc2" / kPackageDir, ec)) {
    return exe_dir / "disc2";
  }
  // Extracted discs side by side: disc2\ next to the game folder.
  if (!game_path.empty() && fs::is_directory(game_path, ec) &&
      fs::is_directory(game_path.parent_path() / "disc2" / kPackageDir, ec)) {
    return game_path.parent_path() / "disc2";
  }
  std::vector<fs::path> dirs;
  if (!game_path.empty() && fs::is_regular_file(game_path, ec)) {
    dirs.push_back(game_path.parent_path());
  }
  dirs.push_back(exe_dir);
  for (const auto& dir : dirs) {
    for (const auto& iso : IsosIn(dir)) {
      if (iso != game_path && IsDisc2Image(iso)) {
        return iso;
      }
    }
  }
  return {};
}

namespace {

std::string VersionText(uint32_t v) {
  return fmt::format("{}.{}.{}.{}", (v >> 28) & 0xF, (v >> 24) & 0xF, (v >> 8) & 0xFFFF, v & 0xFF);
}

}  // namespace

rex::ui::LauncherDialog::GameCheck CheckDisc1(const fs::path& path) {
  std::error_code ec;
  if (path.empty() || !fs::exists(path, ec)) {
    return {false, "This file can't be found."};
  }
  bool image_ok = true;
  const std::vector<uint8_t> xex = ReadXex(path, &image_ok);
  if (!image_ok) {
    return {false, "This file isn't an Xbox 360 game disc image."};
  }
  if (xex.size() < 4 || std::memcmp(xex.data(), "XEX2", 4) != 0) {
    return {false, "This disc image has no Xbox 360 game on it (no default.xex), or it couldn't be read."};
  }
  uint32_t title_id, version;
  ReadExecutionInfo(xex, title_id, version);
  const uint64_t hash = Fnv1a64(xex);
  REXLOG_INFO("Setup check: title {:08X}, version {}, default.xex {} bytes, FNV-1a 64 {:016x}", title_id,
              VersionText(version), xex.size(), hash);
  if (title_id == kTitleId && xex.size() == kDisc2XexSize) {
    return {false, "This is Disc 2 (Content Install Disc). Select Disc 1 (Play Disc) here."};
  }
  if (title_id != kTitleId) {
    return {false, fmt::format("This isn't Forza Motorsport 3 (its title ID is {:08X}). This port runs Forza "
                               "Motorsport 3 Ultimate Collection (USA) only.",
                               title_id)};
  }
  if (xex.size() != kXexSize || hash != kXexFnv1a64) {
    return {false, fmt::format("This is another version of Forza Motorsport 3 (version {}, a different game "
                               "program). This port is made from the Ultimate Collection (USA) and runs that "
                               "version only.",
                               VersionText(version))};
  }
  return {true, "Forza Motorsport 3 Ultimate Collection (USA), version " + VersionText(version) +
                    ": the version this port is made from."};
}

rex::ui::LauncherDialog::GameCheck CheckDisc2(const fs::path& path) {
  std::error_code ec;
  if (path.empty() || !fs::is_regular_file(path, ec)) {
    return {false, "This file can't be found."};
  }
  bool image_ok = true;
  const std::vector<uint8_t> xex = ReadXex(path, &image_ok);
  if (!image_ok) {
    return {false, "This file isn't an Xbox 360 game disc image."};
  }
  uint32_t title_id = 0, version = 0;
  ReadExecutionInfo(xex, title_id, version);
  if (title_id == kTitleId && xex.size() == kXexSize) {
    return {false, "This is Disc 1 (Play Disc). Select Disc 2 (Content Install Disc) here, or leave it out."};
  }
  if (title_id != kTitleId || xex.size() != kDisc2XexSize || !IsDisc2Image(path)) {
    return {false, "This isn't Forza Motorsport 3 Ultimate Collection's Disc 2 (Content Install Disc)."};
  }
  return {true, "Disc 2 (Content Install Disc): its car and track packs are installed with the game."};
}

fs::path FindDisc1Image(const fs::path& dir) {
  for (const auto& iso : IsosIn(dir)) {
    if (CheckDisc1(iso).ok) {
      return iso;
    }
  }
  return {};
}

fs::path FindDisc2Image(const fs::path& dir) {
  for (const auto& iso : IsosIn(dir)) {
    if (IsDisc2Image(iso)) {
      return iso;
    }
  }
  return {};
}

rex::ui::LauncherDialog::GameCheck CheckGame(const fs::path& path) {
  std::error_code ec;
  if (path.empty() || !fs::exists(path, ec)) {
    return {false,
            "The game can't be found. Select your Forza Motorsport 3 Disc 1 (Play Disc): the disc image "
            "(.iso) or a folder with its files."};
  }
  bool image_ok = true;
  const std::vector<uint8_t> xex = ReadXex(path, &image_ok);
  if (!image_ok) {
    return {false, "This file isn't an Xbox 360 game disc image."};
  }
  if (xex.empty()) {
    return {false, fs::is_directory(path, ec)
                       ? "This folder has no default.xex. Select the folder Disc 1 was extracted to, or "
                         "the disc image."
                       : "This disc image has no Xbox 360 game executable, or couldn't be read."};
  }
  return CheckXex(xex, path);
}

}  // namespace forza3
