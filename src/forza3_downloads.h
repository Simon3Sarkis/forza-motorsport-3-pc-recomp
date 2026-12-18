// forza3 - optional vendor files the player downloads (NVIDIA DLSS, Intel XeSS).
//
// They are closed-source and not ours to ship in this GPL-3 project, so the player gets them from the
// vendor: from PC SETTINGS (a DOWNLOAD choice, the vendor's licence shown first) or RecompLauncher's
// setup (its nvidia.dlss input). Each file is fetched from the vendor's own GitHub release, checked
// against its known size and git hash, and only then put beside the exe.

#pragma once

#include <string>

namespace forza3 {

// The graphics card the game draws on (the same pick as the SDK's: vulkan_device, else a discrete GPU).
struct GpuInfo {
  std::string name;
  uint32_t vendor = 0;     // PCI vendor id (0x10DE NVIDIA, 0x1002 AMD, 0x8086 Intel)
  bool rtx = false;        // an NVIDIA RTX card (DLSS needs its tensor cores)
  bool xess = false;       // XeSS on Vulkan: VK_EXT_mutable_descriptor_type + storage image write without format
};
const GpuInfo& Gpu();

enum class Extra { kDlss, kXess };

struct ExtraStatus {
  enum class State { kUnavailable, kMissing, kDownloading, kReady, kFailed };
  State state = State::kMissing;
  int percent = 0;        // kDownloading
  std::string message;    // kUnavailable / kFailed: why
};

ExtraStatus GetExtraStatus(Extra extra);
std::string ExtraName(Extra extra);         // "NVIDIA DLSS"
std::string ExtraLicence(Extra extra);      // the licence the player accepts by downloading
std::string ExtraSizeText(Extra extra);     // "57 MB"
// Starts the download on a thread of its own (nothing happens if it's running, there or unavailable).
void StartExtraDownload(Extra extra);

}  // namespace forza3
