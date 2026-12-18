// forza3 - Disc 2 ("Content Install Disc"): install its 8 DLC packages as a retail console does.
//
// On the console, disc 2's installer copies the PIRS packages in Content/0000000000000000/4D53084D/00000002/
// to the hard drive; the game then finds them with XamContentCreateEnumerator (marketplace content) and mounts
// them with XamContentCreateEx. The 1:1 target is a console with this install done (docs/ANALYSIS.md), so
// before the game starts each package is unpacked once into the SDK's content tree with
// ContentManager::InstallContent (the layout Xenia uses: a folder per package plus a .header file).
//
// Where disc 2 is: forza3_launcher.cpp FindDisc2 (disc2_path, a disc2\ folder next to the exe, or its .iso
// next to disc 1's .iso or the exe). From an .iso each package is copied to a temporary file in the user
// data, installed and deleted (the image itself is only read). None found: no install, the game runs as a
// console without disc 2 installed.
//
// Switches:
//   disc2_path          disc 2: its .iso or the extracted folder (default: found as above).
//   install_disc2       false: never install (as a console where the player skipped the install).
//   dlc_content_root    where marketplace content lives (default: the SDK's content tree in the user-data
//                       folder). Test runs share one folder (work\dlc) so 3.6 GB isn't unpacked every run.

#include "forza3_disc2.h"

#include <chrono>
#include <cstdio>
#include <span>
#include <vector>
#include <filesystem>
#include <string>
#include <system_error>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/filesystem/devices/disc_image_device.h>
#include <rex/filesystem/entry.h>
#include <rex/filesystem/file.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xam/content_manager.h>
#include <rex/system/xcontent.h>

#include "forza3_launcher.h"

REXCVAR_DEFINE_BOOL(install_disc2, true, "Forza 3",
                    "Install the DLC packages of disc 2 before the game starts (as the console's installer)");
REXCVAR_DEFINE_STRING(disc2_path, "", "Forza 3",
                      "Disc 2: its .iso or extracted folder (default: a disc2 folder next to the exe, or "
                      "its .iso next to disc 1's .iso or the exe)");
REXCVAR_DEFINE_STRING(dlc_content_root, "", "Forza 3",
                      "Folder for installed DLC (default: the content folder in the user data)");

namespace forza3 {

namespace fs = std::filesystem;

namespace {
constexpr uint32_t kTitleId = 0x4D53084D;
const char* kPackageDir = "Content/0000000000000000/4D53084D/00000002";

// Copies a file of the disc image to a host file; false on failure.
bool CopyOut(rex::filesystem::Entry* entry, const fs::path& to) {
  rex::filesystem::File* file = nullptr;
  if (XFAILED(entry->Open(0x80000000 /* GENERIC_READ */, &file)) || !file) {
    return false;
  }
  FILE* out = rex::filesystem::OpenFile(to, "wb");
  bool ok = out != nullptr;
  std::vector<uint8_t> buffer(8 << 20);
  for (size_t offset = 0; ok && offset < entry->size();) {
    const size_t want = std::min(buffer.size(), entry->size() - offset);
    size_t read = 0;
    ok = !XFAILED(file->ReadSync(std::span<uint8_t>(buffer.data(), want), offset, &read)) && read == want &&
         fwrite(buffer.data(), 1, want, out) == want;
    offset += want;
  }
  if (out) {
    ok = fclose(out) == 0 && ok;
  }
  file->Destroy();
  return ok;
}

bool Installed(rex::system::xam::ContentManager* content, const std::string& name) {
  rex::system::xam::XCONTENT_AGGREGATE_DATA data;
  data.device_id = 1;  // HDD
  data.content_type = rex::system::XContentType::kMarketplaceContent;
  data.title_id = kTitleId;
  data.xuid = 0;
  data.set_file_name(name);
  return content->ContentExists(0, data);
}

// Progress for the setup window (forza3_install.cpp): "<bytes done> <bytes total>" in the file it named.
void WriteProgress(uint64_t done, uint64_t total) {
  const std::string file = rex::cvar::GetFlagByName("shader_build_progress_file");
  if (file.empty()) {
    return;
  }
  if (FILE* f = rex::filesystem::OpenFile(fs::u8path(file), "wb")) {
    fprintf(f, "%llu %llu\n", static_cast<unsigned long long>(done), static_cast<unsigned long long>(total));
    fclose(f);
  }
}

bool Install(rex::system::xam::ContentManager* content, const fs::path& package, const std::string& name) {
  const auto start = std::chrono::steady_clock::now();
  const auto result = content->InstallContent(package);
  const auto ms =
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
  if (result == 0) {
    REXLOG_INFO("forza3: installed disc 2 package {} in {} ms", name, ms);
    return true;
  }
  REXLOG_ERROR("forza3: installing disc 2 package {} failed: {:08X}", name, result);
  return false;
}
}  // namespace

bool InstallDisc2Content(rex::Runtime* runtime) {
  auto* content = runtime->kernel_state()->content_manager();
  if (std::string root = REXCVAR_GET(dlc_content_root); !root.empty()) {
    content->SetContentTypeRoot(rex::system::XContentType::kMarketplaceContent, fs::u8path(root));
    REXLOG_INFO("forza3: DLC content root {}", root);
  }
  if (!REXCVAR_GET(install_disc2)) {
    REXLOG_INFO("forza3: disc 2 install off (install_disc2 = false)");
    return true;
  }
  const fs::path disc2 = FindDisc2(runtime->game_data_root());
  std::error_code ec;
  if (disc2.empty() || !fs::exists(disc2, ec)) {
    REXLOG_INFO("forza3: no disc 2 found: the game runs without its content installed");
    return true;
  }
  if (fs::is_regular_file(disc2, ec)) {
    // A disc image: read in place; each package goes through a temporary file next to the installed content.
    rex::filesystem::DiscImageDevice device("\\Device\\Disc2", disc2);
    rex::filesystem::Entry* dir = device.Initialize() ? device.ResolvePath(kPackageDir) : nullptr;
    if (!dir) {
      REXLOG_WARN("forza3: {} is not disc 2 (no {}): nothing installed", rex::path_to_utf8(disc2), kPackageDir);
      return false;
    }
    const fs::path temp_dir = runtime->user_data_root() / "disc2_install";
    bool ok = true;
    uint64_t total = 0, done = 0;
    for (const auto& child : dir->children()) {
      total += child->size();
    }
    WriteProgress(0, total);
    for (const auto& child : dir->children()) {
      const std::string name = child->name();
      done += child->size();
      if (Installed(content, name)) {
        REXLOG_INFO("forza3: disc 2 package {} already installed", name);
        WriteProgress(done, total);
        continue;
      }
      fs::create_directories(temp_dir, ec);
      const fs::path temp = temp_dir / name;
      if (CopyOut(child.get(), temp)) {
        ok = Install(content, temp, name) && ok;
      } else {
        REXLOG_ERROR("forza3: reading disc 2 package {} from {} failed", name, rex::path_to_utf8(disc2));
        ok = false;
      }
      fs::remove(temp, ec);
      WriteProgress(done, total);
    }
    fs::remove(temp_dir, ec);
    return ok;
  }
  const fs::path packages = disc2 / kPackageDir;
  if (!fs::is_directory(packages, ec)) {
    REXLOG_INFO("forza3: no disc 2 packages in {}: the game runs without its content installed",
                rex::path_to_utf8(disc2));
    return true;
  }
  bool ok = true;
  for (const auto& entry : fs::directory_iterator(packages, ec)) {
    if (!entry.is_regular_file()) {
      continue;
    }
    const std::string name = rex::path_to_utf8(entry.path().filename());
    if (Installed(content, name)) {
      REXLOG_INFO("forza3: disc 2 package {} already installed", name);
      continue;
    }
    ok = Install(content, entry.path(), name) && ok;
  }
  return ok;
}

}  // namespace forza3
