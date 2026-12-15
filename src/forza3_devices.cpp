// forza3 - the console's hard-drive utility ("cache") partition as cache:\.
//
// A retail Xbox 360 with a hard drive (which the Ultimate Collection's disc-2 install needs anyway) gives
// every title a utility partition, mounted as cache:\. Forza 3 keeps its replay stream there
// (cache:\replay_stream, opened right after PRESS START). The SDK registers no cache: device on purpose
// (src/system/runtime.cpp: most games handle "device not found"); Forza 3 doesn't: the open fails and the game
// calls a null function pointer (boot log 1, NOTES.md). Xenia mounts it (`mount_cache`).
//
// Switch: mount_utility_drive (default true). The folder is <user data>\utility.

#include "forza3_devices.h"

#include <filesystem>
#include <memory>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/filesystem/devices/host_path_device.h>
#include <rex/filesystem/vfs.h>
#include <rex/logging.h>
#include <rex/runtime.h>

REXCVAR_DEFINE_BOOL(mount_utility_drive, true, "Forza 3",
                    "Mount the console's hard-drive utility partition as cache:\\ (Forza 3 keeps its "
                    "replay stream there)");

namespace forza3 {

void MountUtilityDrive(rex::Runtime* runtime) {
  if (!REXCVAR_GET(mount_utility_drive)) {
    REXLOG_INFO("forza3: utility drive not mounted (mount_utility_drive = false)");
    return;
  }
  const auto folder = runtime->user_data_root() / "utility";
  std::error_code ec;
  std::filesystem::create_directories(folder, ec);
  // Its own device path: \Device\Harddisk0\Cache0 is taken by the SDK's NullDevice.
  constexpr const char* kMount = "\\Device\\Forza3Utility";
  auto device = std::make_unique<rex::filesystem::HostPathDevice>(kMount, folder, false);
  if (!device->Initialize() || !runtime->file_system()->RegisterDevice(std::move(device))) {
    REXLOG_ERROR("forza3: mounting the utility drive at {} failed", rex::path_to_utf8(folder));
    return;
  }
  runtime->file_system()->RegisterSymbolicLink("cache:", kMount);
  REXLOG_INFO("forza3: utility drive cache:\\ -> {}", rex::path_to_utf8(folder));
}

}  // namespace forza3
