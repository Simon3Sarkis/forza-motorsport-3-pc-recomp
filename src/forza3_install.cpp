// forza3 - setup: a small install window on the first start, as a PC game's setup (Windows).
//
// The owner's ask (2026-12-18): no configuration window before the game; the settings live in PC SETTINGS.
// The first start shows a small window (SDK rex/ui/native_setup.h) that asks for Disc 1 (and Disc 2, optional)
// and where to install, checks the discs' game program against the one this port is made from (another
// game or version is refused before anything is copied), then: copies the port's files there, extracts
// Disc 1 into game\, installs Disc 2's car and track packs and prepares every shader (two runs of the
// installed exe, headless, with a progress file), makes the icon from the game's own Forza emblem and the
// Start menu and desktop shortcuts, and ends with Play. setup.txt in the install folder marks it done;
// later starts go straight into the game. The window comes back only when a port update needs part of the
// install redone (kSetupVersion), or when no playable game is found.
//
// Switches: forza3_setup (false: never show it), forza3_setup_force (tests: show it even with a game),
// the SDK's setup_* test switches (setup_test_choices, setup_shortcut_folder, setup_test_snap_dir).

#include "forza3_install.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/platform.h>
#include <rex/system/lzx.h>
#include <rex/ui/native_setup.h>

#include "forza3_launcher.h"

#if REX_PLATFORM_WIN32
#include <windows.h>
#endif

REXCVAR_DEFINE_BOOL(forza3_setup, true, "Forza 3",
                    "Show the setup window (discs, install location, shortcuts) when no playable game is "
                    "found, and after an update that has to redo part of the install");
REXCVAR_DEFINE_BOOL(forza3_setup_force, false, "Forza 3/Debug",
                    "Tests: show the setup window even when a playable game is found");
REXCVAR_DEFINE_BOOL(forza3_gpu_check, true, "Forza 3",
                    "Installed copies: when the graphics card or driver changed since the shaders were compiled "
                    "(gpu.txt), compile them again in a small window before the game starts");
REXCVAR_DEFINE_BOOL(forza3_setup_disc2_only, false, "Forza 3/Debug",
                    "Setup's own run: install disc 2's car and track packs (disc2_path), then end");

namespace forza3 {

namespace fs = std::filesystem;
namespace setup = rex::ui::setup;

namespace {

constexpr const char* kGameName = "Forza Motorsport 3";
// Raised when a port update needs part of the install done again (setup.txt holds the last one done).
constexpr int kSetupVersion = 1;
constexpr const char* kMarker = "setup.txt";

constexpr const char* kDisc1Name =
    "Forza Motorsport 3 - Ultimate Collection (USA) (En,Ja,Fr,De,Es,It,Zh,Ko,Pl,Ru,Cs,Hu) (Disc 1) (Play Disc).iso";
constexpr const char* kDisc2Name =
    "Forza Motorsport 3 - Ultimate Collection (USA) (En,Ja,Fr,De,Es,It,Zh,Ko,Pl,Ru,Cs,Hu) (Disc 2) (Content "
    "Install Disc).iso";
constexpr uint64_t kDiscSize = 7838695424ull;  // both (config/supported-discs.json)

// ---- Zip entry (stored, or Xbox XMemCompress LZX = method 21) ----

uint16_t Le16(const uint8_t* p) {
  return uint16_t(p[0] | p[1] << 8);
}
uint32_t Le32(const uint8_t* p) {
  return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}
uint32_t Be32(const uint8_t* p) {
  return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | uint32_t(p[3]);
}

bool ReadAt(FILE* f, uint64_t offset, void* out, size_t size) {
#if REX_PLATFORM_WIN32
  const bool seek = _fseeki64(f, int64_t(offset), SEEK_SET) == 0;
#else
  const bool seek = fseeko(f, off_t(offset), SEEK_SET) == 0;
#endif
  return seek && fread(out, 1, size, f) == size;
}

std::string ReadZipEntry(const fs::path& zip, const std::string& name, std::vector<uint8_t>* out) {
  FILE* f = rex::filesystem::OpenFile(zip, "rb");
  if (!f) {
    return fmt::format("{} can't be opened.", rex::path_to_utf8(zip));
  }
  struct Closer {
    FILE* f;
    ~Closer() { fclose(f); }
  } closer{f};
  std::error_code ec;
  const uint64_t size = fs::file_size(zip, ec);
  // End of central directory: in the last 64 KB + 22 bytes.
  const uint64_t tail_size = std::min<uint64_t>(size, 65536 + 22);
  std::vector<uint8_t> tail(static_cast<size_t>(tail_size));
  if (!ReadAt(f, size - tail_size, tail.data(), tail.size())) {
    return "The game's Textures.zip can't be read.";
  }
  size_t eocd = std::string::npos;
  for (size_t i = tail.size() - 22 + 1; i-- > 0;) {
    if (Le32(&tail[i]) == 0x06054b50) {
      eocd = i;
      break;
    }
  }
  if (eocd == std::string::npos) {
    return "The game's Textures.zip has no directory.";
  }
  const uint32_t dir_size = Le32(&tail[eocd + 12]);
  const uint32_t dir_offset = Le32(&tail[eocd + 16]);
  std::vector<uint8_t> dir(dir_size);
  if (!ReadAt(f, dir_offset, dir.data(), dir.size())) {
    return "The game's Textures.zip directory can't be read.";
  }
  for (size_t p = 0; p + 46 <= dir.size();) {
    if (Le32(&dir[p]) != 0x02014b50) {
      break;
    }
    const uint16_t method = Le16(&dir[p + 10]);
    const uint32_t csize = Le32(&dir[p + 20]);
    const uint32_t usize = Le32(&dir[p + 24]);
    const uint16_t nlen = Le16(&dir[p + 28]), elen = Le16(&dir[p + 30]), clen = Le16(&dir[p + 32]);
    const uint32_t local = Le32(&dir[p + 42]);
    const std::string entry_name(reinterpret_cast<const char*>(&dir[p + 46]), nlen);
    p += 46 + nlen + elen + clen;
    if (entry_name != name) {
      continue;
    }
    uint8_t header[30];
    if (!ReadAt(f, local, header, sizeof(header)) || Le32(header) != 0x04034b50) {
      return "The game's Textures.zip is damaged.";
    }
    const uint64_t data_at = uint64_t(local) + 30 + Le16(&header[26]) + Le16(&header[28]);
    std::vector<uint8_t> comp(csize);
    if (!ReadAt(f, data_at, comp.data(), comp.size())) {
      return "The game's Textures.zip can't be read.";
    }
    if (method == 0) {
      *out = std::move(comp);
      return {};
    }
    if (method != 21) {
      return fmt::format("The emblem in Textures.zip is stored in an unknown way ({}).", method);
    }
    // XMemCompress chunks: [FF, usize (BE16), csize (BE16)] or [csize (BE16)] (usize 0x8000), then LZX.
    std::vector<uint8_t> raw;
    for (size_t q = 0; q + 2 <= comp.size();) {
      size_t cs;
      if (comp[q] == 0xFF) {
        if (q + 5 > comp.size()) {
          break;
        }
        cs = size_t(comp[q + 3]) << 8 | comp[q + 4];
        q += 5;
      } else {
        cs = size_t(comp[q]) << 8 | comp[q + 1];
        q += 2;
      }
      if (cs == 0 || q + cs > comp.size()) {
        break;
      }
      raw.insert(raw.end(), comp.begin() + q, comp.begin() + q + cs);
      q += cs;
    }
    out->assign(usize, 0);
    if (lzx_decompress(raw.data(), raw.size(), out->data(), out->size(), 0x20000, nullptr, 0) != 0) {
      return "The emblem in Textures.zip can't be unpacked.";
    }
    return {};
  }
  return "The game's Textures.zip has no Forza emblem.";
}

// Xenos tiled address of a block (x, y) in a texture `pitch` blocks wide, (1 << bpb_log2) bytes per block.
uint32_t TiledOffset(uint32_t x, uint32_t y, uint32_t pitch, uint32_t bpb_log2) {
  pitch = (pitch + 31) & ~31u;
  const uint32_t macro = ((x >> 5) + (y >> 5) * (pitch >> 5)) << (bpb_log2 + 7);
  const uint32_t micro = ((x & 7) + ((y & 0xE) << 2)) << bpb_log2;
  const uint32_t offset = macro + ((micro & ~0xFu) << 1) + (micro & 0xF) + ((y & 1) << 4);
  return ((offset & ~0x1FFu) << 3) + ((y & 16) << 7) + ((offset & 0x1C0) << 2) +
         ((((((y & 8) >> 2) + (x >> 3)) & 3)) << 6) + (offset & 0x3F);
}

}  // namespace

std::string DecodeForzaEmblem(const fs::path& game_dir, std::vector<uint8_t>* rgba, int* width, int* height) {
  std::vector<uint8_t> d;
  const fs::path zip = game_dir / "Media" / "UI" / "Textures.zip";
  if (std::string error = ReadZipEntry(zip, "UI4/Common/Forza_Logo3.xds", &d); !error.empty()) {
    return error;
  }
  // 52-byte D3DTexture header, then tiled DXT5 data in 8-in-16 byte order.
  if (d.size() < 0x34 || Be32(&d[0]) != 3) {
    return "The Forza emblem isn't a texture.";
  }
  const uint32_t w0 = Be32(&d[0x1C]), w1 = Be32(&d[0x20]), w2 = Be32(&d[0x24]);
  const uint32_t format = w1 & 63, endian = (w1 >> 6) & 3;
  const int w = int(w2 & 0x1FFF) + 1, h = int((w2 >> 13) & 0x1FFF) + 1;
  const uint32_t pitch = ((w0 >> 22) & 0x1FF) * 32;
  if (format != 20 || endian != 1 || !(w0 >> 31)) {
    return fmt::format("The Forza emblem has an unexpected format ({}, {}).", format, endian);
  }
  std::vector<uint8_t> raw(d.begin() + 0x34, d.end());
  for (size_t i = 0; i + 1 < raw.size(); i += 2) {
    std::swap(raw[i], raw[i + 1]);
  }
  rgba->assign(size_t(w) * h * 4, 0);
  for (int by = 0; by < (h + 3) / 4; ++by) {
    for (int bx = 0; bx < (w + 3) / 4; ++bx) {
      const size_t o = TiledOffset(uint32_t(bx), uint32_t(by), pitch / 4, 4);
      if (o + 16 > raw.size()) {
        return "The Forza emblem is cut short.";
      }
      const uint8_t a0 = raw[o], a1 = raw[o + 1];
      int ap[8] = {a0, a1};
      if (a0 > a1) {
        for (int i = 1; i <= 6; ++i) {
          ap[i + 1] = ((7 - i) * a0 + i * a1) / 7;
        }
      } else {
        for (int i = 1; i <= 4; ++i) {
          ap[i + 1] = ((5 - i) * a0 + i * a1) / 5;
        }
        ap[6] = 0;
        ap[7] = 255;
      }
      uint64_t ab = 0;
      for (int i = 0; i < 6; ++i) {
        ab |= uint64_t(raw[o + 2 + i]) << (8 * i);
      }
      const uint16_t c0 = Le16(&raw[o + 8]), c1 = Le16(&raw[o + 10]);
      const uint32_t idx = Le32(&raw[o + 12]);
      const int p0[3] = {(c0 >> 11) * 255 / 31, ((c0 >> 5) & 63) * 255 / 63, (c0 & 31) * 255 / 31};
      const int p1[3] = {(c1 >> 11) * 255 / 31, ((c1 >> 5) & 63) * 255 / 63, (c1 & 31) * 255 / 31};
      int pal[4][3];
      for (int c = 0; c < 3; ++c) {
        pal[0][c] = p0[c];
        pal[1][c] = p1[c];
        pal[2][c] = (2 * p0[c] + p1[c]) / 3;
        pal[3][c] = (p0[c] + 2 * p1[c]) / 3;
      }
      for (int i = 0; i < 16; ++i) {
        const int y = by * 4 + i / 4, x = bx * 4 + i % 4;
        if (y < h && x < w) {
          uint8_t* px = &(*rgba)[(size_t(y) * w + x) * 4];
          const int* c = pal[(idx >> (2 * i)) & 3];
          px[0] = uint8_t(c[0]);
          px[1] = uint8_t(c[1]);
          px[2] = uint8_t(c[2]);
          px[3] = uint8_t(ap[(ab >> (3 * i)) & 7]);
        }
      }
    }
  }
  *width = w;
  *height = h;
  return {};
}

bool SetupDisc2Only() {
  return REXCVAR_GET(forza3_setup_disc2_only);
}

#if !REX_PLATFORM_WIN32

bool RunSetup(const fs::path&, bool, fs::path*) {
  return true;
}
void ApplyGameIcon(void*) {}

#else

namespace {

int ReadMarker(const fs::path& dir) {
  int version = 0;
  if (FILE* f = rex::filesystem::OpenFile(dir / kMarker, "rb")) {
    if (fscanf(f, "%d", &version) != 1) {
      version = 0;
    }
    fclose(f);
  }
  return version;
}

std::string WriteMarker(const fs::path& dir) {
  FILE* f = rex::filesystem::OpenFile(dir / kMarker, "wb");
  if (!f) {
    return "Couldn't write setup.txt in the install folder.";
  }
  fprintf(f, "%d\n", kSetupVersion);
  return fclose(f) == 0 ? std::string() : std::string("Couldn't write setup.txt in the install folder.");
}

setup::DiscCheck ToCheck(const rex::ui::LauncherDialog::GameCheck& c) {
  return {c.ok, c.message};
}

// "<done> <total>" from a progress file (0 0 if none yet).
void ReadProgress(const fs::path& file, uint64_t* done, uint64_t* total) {
  *done = *total = 0;
  if (FILE* f = rex::filesystem::OpenFile(file, "rb")) {
    unsigned long long d = 0, t = 0;
    if (fscanf(f, "%llu %llu", &d, &t) == 2) {
      *done = d;
      *total = t;
    }
    fclose(f);
  }
}

std::string MakeIcon(const fs::path& install) {
  std::vector<uint8_t> rgba;
  int w = 0, h = 0;
  if (std::string error = DecodeForzaEmblem(install / "game", &rgba, &w, &h); !error.empty()) {
    return error;
  }
  if (!setup::WriteIcon(rgba, w, h, install / "forza3.ico")) {
    return "Couldn't write the icon (forza3.ico).";
  }
  REXLOG_INFO("Setup: icon made from the game's Forza emblem ({}x{})", w, h);
  return {};
}

constexpr const char* kGpuFile = "gpu.txt";

std::string ReadGpuFile(const fs::path& dir) {
  std::string line;
  if (FILE* f = rex::filesystem::OpenFile(dir / kGpuFile, "rb")) {
    char buffer[512] = {};
    if (fgets(buffer, sizeof(buffer), f)) {
      line = buffer;
    }
    fclose(f);
  }
  while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) {
    line.pop_back();
  }
  return line;
}

// The driver-side step: the installed exe builds every stored pipeline (headless, the SDK's progress
// file), then the graphics card and driver they were built for go to gpu.txt.
setup::Step ShaderStep(const fs::path& install) {
  return {"Compiling shaders", 2.0, [=](setup::StepContext& ctx) {
            const fs::path exe = install / "forza3.exe";
            const fs::path progress = install / "setup_progress.txt";
            std::error_code ec;
            fs::remove(progress, ec);
            ctx.Detail("Reading the game's shaders");
            std::string error = setup::RunProgram(
                exe,
                {"--build_shaders=true", "--install_disc2=false",
                 "--shader_build_progress_file=" + rex::path_to_utf8(progress)},
                install, ctx, [&]() {
                  uint64_t done, total;
                  ReadProgress(progress, &done, &total);
                  if (total) {
                    ctx.Progress(double(done) / double(total));
                    ctx.Detail(fmt::format("{} of {} compiled", done, total));
                  }
                });
            fs::remove(progress, ec);
            if (!error.empty()) {
              return error;
            }
            const std::string gpu = setup::GpuFingerprint();
            if (FILE* f = rex::filesystem::OpenFile(install / kGpuFile, "wb")) {
              fprintf(f, "%s\n", gpu.c_str());
              fclose(f);
            }
            REXLOG_INFO("Setup: shaders compiled for {}", gpu);
            return std::string();
          }};
}

std::vector<setup::Step> MakeSteps(const setup::Choices& c, const fs::path& exe_dir, bool update_only) {
  const fs::path install = c.install_dir;
  const fs::path exe = install / "forza3.exe";
  const fs::path progress = install / "setup_progress.txt";
  std::vector<setup::Step> steps;
  if (!update_only) {
    // Again just before copying: the disc may have changed since it was picked.
    const fs::path disc1_check = c.discs[0];
    const fs::path disc2_check = c.discs.size() > 1 ? c.discs[1] : fs::path();
    steps.push_back({"Checking the disc", 0.05, [=](setup::StepContext& ctx) {
                       ctx.Detail(rex::path_to_utf8(disc1_check.filename()));
                       auto check = CheckDisc1(disc1_check);
                       if (check.ok && !disc2_check.empty()) {
                         ctx.Detail(rex::path_to_utf8(disc2_check.filename()));
                         check = CheckDisc2(disc2_check);
                       }
                       ctx.Progress(1.0);
                       return check.ok ? std::string() : check.message;
                     }});
    steps.push_back({"Installing the game", 0.3, [=](setup::StepContext& ctx) {
                       std::string error = setup::CopyFolder(
                           exe_dir, install, {"licenses"},
                           {"forza3.user.toml", "forza3.ico", "setup.txt", "setup_progress.txt", "*.iso", "*.pdb",
                            "*.ilk", "*.exp", "*.lib", "*.bin", "*.part", "*.ninja", ".ninja_deps", ".ninja_log",
                            "*.cmake", "*.rc", "*.in", "*.pc", "CMakeCache.txt", "compile_commands.json",
                            "nvngx_dlss.dll"},
                           ctx);
                       if (!error.empty()) {
                         return error;
                       }
                       std::error_code ec;
                       if (!fs::exists(exe, ec)) {
                         return std::string("The program (forza3.exe) isn't in the install folder.");
                       }
                       // Saves, settings and logs stay in the install folder (one folder to keep or delete).
                       if (!fs::exists(install / "portable.txt", ec)) {
                         if (FILE* f = rex::filesystem::OpenFile(install / "portable.txt", "wb")) {
                           fclose(f);
                         }
                       }
                       return std::string();
                     }});
    const fs::path disc1 = c.discs[0];
    steps.push_back({"Installing the game", 6.7, [=](setup::StepContext& ctx) {
                       return setup::ExtractDiscImage(disc1, install / "game", ctx);
                     }});
    if (c.discs.size() > 1 && !c.discs[1].empty()) {
      const fs::path disc2 = c.discs[1];
      steps.push_back({"Installing the game", 3.4, [=](setup::StepContext& ctx) {
                         std::error_code ec;
                         fs::remove(progress, ec);
                         ctx.Detail("Starting");
                         std::string error = setup::RunProgram(
                             exe,
                             {"--build_shaders=true", "--forza3_setup_disc2_only=true",
                              "--disc2_path=" + rex::path_to_utf8(disc2),
                              "--shader_build_progress_file=" + rex::path_to_utf8(progress)},
                             install, ctx, [&]() {
                               uint64_t done, total;
                               ReadProgress(progress, &done, &total);
                               if (total) {
                                 ctx.Progress(double(done) / double(total));
                                 ctx.Detail(fmt::format("Disc 2's car and track packs: {} of {}",
                                                        setup::FormatBytes(done), setup::FormatBytes(total)));
                               }
                             });
                         fs::remove(progress, ec);
                         return error;
                       }});
    }
  }
  steps.push_back(ShaderStep(install));
  const bool desktop = c.desktop_shortcut, start_menu = c.start_menu_shortcut;
  steps.push_back({"Creating shortcuts", 0.2, [=](setup::StepContext& ctx) {
                     ctx.Detail("Icon");
                     std::string error = MakeIcon(install);
                     if (!error.empty()) {
                       return error;
                     }
                     const fs::path icon = install / "forza3.ico";
                     const std::string lnk = std::string(kGameName) + ".lnk";
                     if (start_menu) {
                       ctx.Detail("Start menu");
                       error = setup::MakeShortcut(setup::StartMenuFolder() / fs::u8path(lnk), exe, icon, kGameName);
                       if (!error.empty()) {
                         return error;
                       }
                     }
                     if (desktop) {
                       ctx.Detail("Desktop");
                       error = setup::MakeShortcut(setup::DesktopFolder() / fs::u8path(lnk), exe, icon, kGameName);
                       if (!error.empty()) {
                         return error;
                       }
                     }
                     ctx.Progress(1.0);
                     return WriteMarker(install);
                   }});
  return steps;
}

bool StartInstalled(const fs::path& install) {
  const fs::path exe = install / "forza3.exe";
  std::wstring cmd = L"\"" + exe.wstring() + L"\"";
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, install.c_str(), &si, &pi)) {
    REXLOG_ERROR("Setup: couldn't start {} ({})", rex::path_to_utf8(exe), GetLastError());
    return false;
  }
  REXLOG_INFO("Setup: started the installed game (pid {})", pi.dwProcessId);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return true;
}

}  // namespace

bool RunSetup(const fs::path& exe_dir, bool scripted, fs::path* game_path) {
  const bool test = !rex::cvar::GetFlagByName("setup_test_choices").empty();
  // RecompLauncher installs the discs itself (packaging/recomplauncher.json).
  const char* recomp_launcher = std::getenv("RECOMPLAUNCHER");
  if ((recomp_launcher && *recomp_launcher) || !REXCVAR_GET(forza3_setup) ||
      rex::cvar::GetFlagByName("build_shaders") == "true" || rex::cvar::GetFlagByName("forza3_check_setup") == "true") {
    return true;
  }
  const bool playable = CheckGame(*game_path).ok;
  const int marker = ReadMarker(exe_dir);
  // An installed copy (scripted runs too): a new graphics card or driver gets its pipelines before play.
  if (playable && marker >= kSetupVersion && !test && !REXCVAR_GET(forza3_setup_force)) {
    if (!REXCVAR_GET(forza3_gpu_check)) {
      return true;
    }
    const std::string gpu = setup::GpuFingerprint();
    const std::string saved = ReadGpuFile(exe_dir);
    if (gpu.empty() || gpu == saved) {
      return true;
    }
    REXLOG_INFO("Setup: graphics card or driver changed ({} -> {}): updating the shaders",
                saved.empty() ? std::string("none saved") : saved, gpu);
    setup::Options update;
    update.game_name = kGameName;
    update.window_title = kGameName;
    update.intro = "Updating shaders for your new graphics driver.";
    update.run_at_once = true;
    update.play_when_done = true;
    update.preset.install_dir = exe_dir;
    update.make_steps = [exe_dir](const setup::Choices&) { return std::vector<setup::Step>{ShaderStep(exe_dir)}; };
    const setup::Outcome outcome = setup::Run(update, nullptr);
    return outcome != setup::Outcome::kClosed;
  }
  if (scripted && !test) {
    return true;
  }
  const bool update = playable && marker > 0 && marker < kSetupVersion;
  if (playable && !update && !REXCVAR_GET(forza3_setup_force) && !test) {
    return true;
  }

  setup::Options options;
  options.game_name = kGameName;
  options.intro = "Installs the game from your own discs. The discs are only read.";
  options.discs.push_back({"Disc 1 (Play Disc)", kDisc1Name, kDiscSize, "EE396E6A010E32379157EA7EC07D1C279418BB74",
                           false, ""});
  options.discs.push_back({"Disc 2 (Content Install Disc)", kDisc2Name, kDiscSize,
                           "B1E0DF56B040DF2FA5EEEE5211A0604E378BD7D9", true,
                           "Without it the game has fewer cars and tracks, as a console where Disc 2 was never "
                           "installed. It can be added later by running the setup again."});
  options.check_disc = [](size_t slot, const fs::path& p) {
    return ToCheck(slot == 0 ? CheckDisc1(p) : CheckDisc2(p));
  };
  options.find_disc = [](size_t slot, const fs::path& other) {
    return slot == 0 ? FindDisc1Image(other.parent_path()) : FindDisc2Image(other.parent_path());
  };
  options.space_needed = [](const setup::Choices& c) {
    uint64_t bytes = uint64_t(1536) << 20;  // shaders, saves, logs
    if (!c.discs.empty() && !c.discs[0].empty()) {
      bytes += setup::DiscImageBytes(c.discs[0]);
    }
    if (c.discs.size() > 1 && !c.discs[1].empty()) {
      bytes += setup::DiscImageBytes(c.discs[1]);
    }
    return bytes;
  };
  options.make_steps = [exe_dir, update](const setup::Choices& c) { return MakeSteps(c, exe_dir, update); };
  options.done_text =
      "Start it from the Start menu or the desktop. Your discs aren't needed any more. The options are in PC "
      "SETTINGS in the game's menus.";
  options.preset.discs.resize(2);
  if (update) {
    options.run_at_once = true;
    options.preset.install_dir = exe_dir;
    options.preset.desktop_shortcut = false;  // kept as they are
    options.preset.start_menu_shortcut = false;
    options.intro = "Updating the install for this version of the port.";
  } else {
    // Run again where it is installed (to add Disc 2, or to repair): the same folder (files already there
    // with the right size are kept).
    if (marker > 0) {
      options.preset.install_dir = exe_dir;
    }
    // Disc images next to the program are filled in.
    options.preset.discs[0] = FindDisc1Image(exe_dir);
    options.preset.discs[1] = FindDisc2Image(exe_dir);
  }

  setup::Choices chosen;
  const setup::Outcome outcome = setup::Run(options, &chosen);
  switch (outcome) {
    case setup::Outcome::kUnavailable:
      return playable;
    case setup::Outcome::kClosed:
      return false;
    case setup::Outcome::kPlay:
      break;
  }
  std::error_code ec;
  if (fs::equivalent(chosen.install_dir, exe_dir, ec)) {
    if (!update) {
      *game_path = exe_dir / "game";
    }
    return true;
  }
  StartInstalled(chosen.install_dir);
  return false;
}

void ApplyGameIcon(void* native_window) {
  setup::ApplyWindowIcon(native_window, rex::filesystem::GetExecutableFolder() / "forza3.ico");
}

#endif

}  // namespace forza3
