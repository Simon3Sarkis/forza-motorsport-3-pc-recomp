// forza3 - Disc 2 ("Content Install Disc"): install its 8 DLC packages as a retail console does.
//
// On the console, disc 2's installer copies the PIRS packages in Content/0000000000000000/4D53084D/00000002/
// to the hard drive; the game then finds them with XamContentCreateEnumerator (marketplace content) and mounts
// them with XamContentCreateEx. The 1:1 target is a console with this install done (docs/ANALYSIS.md), so
// before the game starts each package is unpacked once into the SDK's content tree with
// ContentManager::InstallContent (the layout Xenia uses: a folder per package plus a .header file).
//
// Switches:
//   disc2_path          the extracted disc 2 folder (default: disc2\ next to the exe). Empty or missing: no
//                       install, the game runs as a console without disc 2 installed.
//   install_disc2       false: never install (as a console where the player skipped the install).
//   dlc_content_root    where marketplace content lives (default: the SDK's content tree in the user-data
//                       folder). Test runs share one folder (work\dlc) so 3.6 GB isn't unpacked every run.

#include "forza3_disc2.h"

#include <chrono>
#include <filesystem>
#include <string>
#include <system_error>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xam/content_manager.h>
#include <rex/system/xcontent.h>

REXCVAR_DEFINE_BOOL(install_disc2, true, "Forza 3",
                    "Install the DLC packages of disc 2 before the game starts (as the console's installer)");
REXCVAR_DEFINE_STRING(disc2_path, "", "Forza 3",
                      "Extracted disc 2 folder (default: disc2 next to the exe)");
REXCVAR_DEFINE_STRING(dlc_content_root, "", "Forza 3",
                      "Folder for installed DLC (default: the content folder in the user data)");

namespace forza3 {

namespace fs = std::filesystem;

namespace {
constexpr uint32_t kTitleId = 0x4D53084D;
const char* kPackageDir = "Content/0000000000000000/4D53084D/00000002";

fs::path Disc2Folder() {
  std::string configured = REXCVAR_GET(disc2_path);
  fs::path folder = configured.empty() ? rex::filesystem::GetExecutableFolder() / "disc2"
                                       : fs::u8path(configured);
  if (folder.is_relative()) {
    folder = rex::filesystem::GetExecutableFolder() / folder;
  }
  return folder;
}
}  // namespace

void InstallDisc2Content(rex::Runtime* runtime) {
  auto* content = runtime->kernel_state()->content_manager();
  if (std::string root = REXCVAR_GET(dlc_content_root); !root.empty()) {
    content->SetContentTypeRoot(rex::system::XContentType::kMarketplaceContent, fs::u8path(root));
    REXLOG_INFO("forza3: DLC content root {}", root);
  }
  if (!REXCVAR_GET(install_disc2)) {
    REXLOG_INFO("forza3: disc 2 install off (install_disc2 = false)");
    return;
  }
  const fs::path packages = Disc2Folder() / kPackageDir;
  std::error_code ec;
  if (!fs::is_directory(packages, ec)) {
    REXLOG_INFO("forza3: no disc 2 at {}: the game runs without its content installed",
                rex::path_to_utf8(Disc2Folder()));
    return;
  }
  for (const auto& entry : fs::directory_iterator(packages, ec)) {
    if (!entry.is_regular_file()) {
      continue;
    }
    const std::string name = rex::path_to_utf8(entry.path().filename());
    rex::system::xam::XCONTENT_AGGREGATE_DATA data;
    data.device_id = 1;  // HDD
    data.content_type = rex::system::XContentType::kMarketplaceContent;
    data.title_id = kTitleId;
    data.xuid = 0;
    data.set_file_name(name);
    if (content->ContentExists(0, data)) {
      REXLOG_INFO("forza3: disc 2 package {} already installed", name);
      continue;
    }
    const auto start = std::chrono::steady_clock::now();
    const auto result = content->InstallContent(entry.path());
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now() - start).count();
    if (result == 0) {
      REXLOG_INFO("forza3: installed disc 2 package {} in {} ms", name, ms);
    } else {
      REXLOG_ERROR("forza3: installing disc 2 package {} failed: {:08X}", name, result);
    }
  }
}

}  // namespace forza3
