// forza3 - optional vendor files the player downloads (see forza3_downloads.h).

#include "forza3_downloads.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/logging.h>

#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <winhttp.h>
#endif

namespace forza3 {

namespace {

struct File {
  Extra extra;
  const char* name;      // shown to the player
  const char* file;      // beside the exe
  const char* url;       // the vendor's own release
  uint64_t size;
  const char* git_sha1;  // git blob hash of the file (GitHub's own listing)
  const char* licence;
};

// NVIDIA/DLSS v310.9.16 and intel/xess v3.0.2 (GitHub API, 2026-12-16).
constexpr File kFiles[] = {
    {Extra::kDlss, "NVIDIA DLSS", "nvngx_dlss.dll",
     "https://raw.githubusercontent.com/NVIDIA/DLSS/v310.9.16/lib/Windows_x86_64/rel/nvngx_dlss.dll", 58956912,
     "23c4672e4a31ef303e8f98ff4f0d146bd1718ccf", "the NVIDIA RTX SDK licence (github.com/NVIDIA/DLSS)"},
    {Extra::kXess, "INTEL XESS", "libxess.dll",
     "https://raw.githubusercontent.com/intel/xess/v3.0.2/bin/libxess.dll", 77795704,
     "548837c12b215d189884d54db0a480cd3bf2bfd1", "the Intel Simplified Software License (github.com/intel/xess)"},
};

const File& FileOf(Extra extra) { return kFiles[extra == Extra::kDlss ? 0 : 1]; }

std::mutex g_mutex;
struct Running {
  bool active = false;
  int percent = 0;
  std::string failed;
};
Running g_running[2];

std::filesystem::path TargetPath(const File& f) { return rex::filesystem::GetExecutableFolder() / f.file; }

GpuInfo QueryGpu() {
  GpuInfo info;
#if defined(_WIN32)
  HMODULE vulkan = LoadLibraryW(L"vulkan-1.dll");
  if (!vulkan) {
    return info;
  }
  auto get_instance_proc =
      reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(vulkan, "vkGetInstanceProcAddr"));
  auto create_instance =
      get_instance_proc ? reinterpret_cast<PFN_vkCreateInstance>(get_instance_proc(nullptr, "vkCreateInstance"))
                        : nullptr;
  VkInstance instance = VK_NULL_HANDLE;
  VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.pApplicationName = "forza3 GPU check";
  app.apiVersion = VK_API_VERSION_1_1;
  VkInstanceCreateInfo create = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  create.pApplicationInfo = &app;
  if (create_instance && create_instance(&create, nullptr, &instance) == VK_SUCCESS) {
    auto enumerate = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(
        get_instance_proc(instance, "vkEnumeratePhysicalDevices"));
    auto properties = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(
        get_instance_proc(instance, "vkGetPhysicalDeviceProperties"));
    auto features = reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures>(
        get_instance_proc(instance, "vkGetPhysicalDeviceFeatures"));
    auto extensions = reinterpret_cast<PFN_vkEnumerateDeviceExtensionProperties>(
        get_instance_proc(instance, "vkEnumerateDeviceExtensionProperties"));
    auto destroy = reinterpret_cast<PFN_vkDestroyInstance>(get_instance_proc(instance, "vkDestroyInstance"));
    uint32_t count = 0;
    enumerate(instance, &count, nullptr);
    std::vector<VkPhysicalDevice> devices(count);
    enumerate(instance, &count, devices.data());
    // The SDK's pick (src/ui/vulkan/vulkan_provider.cpp): vulkan_device, else discrete before integrated.
    int chosen = -1;
    const int forced = rex::cvar::Query<int32_t>("vulkan_device");
    if (forced >= 0 && forced < int(count)) {
      chosen = forced;
    } else {
      int best = -1;
      for (uint32_t i = 0; i < count; ++i) {
        VkPhysicalDeviceProperties p;
        properties(devices[i], &p);
        const int score = p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU     ? 2
                          : p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 1
                                                                                   : 0;
        if (score > best) {
          best = score;
          chosen = int(i);
        }
      }
    }
    if (chosen >= 0) {
      VkPhysicalDeviceProperties p;
      properties(devices[chosen], &p);
      info.name = p.deviceName;
      info.vendor = p.vendorID;
      info.rtx = p.vendorID == 0x10DE && std::strstr(p.deviceName, "RTX") != nullptr;
      VkPhysicalDeviceFeatures f;
      features(devices[chosen], &f);
      uint32_t n = 0;
      extensions(devices[chosen], nullptr, &n, nullptr);
      std::vector<VkExtensionProperties> ext(n);
      extensions(devices[chosen], nullptr, &n, ext.data());
      bool mutable_descriptors = false;
      for (const auto& e : ext) {
        if (!std::strcmp(e.extensionName, "VK_EXT_mutable_descriptor_type") ||
            !std::strcmp(e.extensionName, "VK_VALVE_mutable_descriptor_type")) {
          mutable_descriptors = true;
        }
      }
      info.xess = mutable_descriptors && f.shaderStorageImageWriteWithoutFormat;
    }
    destroy(instance, nullptr);
  }
  FreeLibrary(vulkan);
#endif
  REXLOG_INFO("PC SETTINGS: GPU '{}' vendor {:04X}, RTX {}, XeSS {}", info.name, info.vendor, info.rtx, info.xess);
  return info;
}

#if defined(_WIN32)
std::wstring Wide(const std::string& s) {
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
  std::wstring w(size_t(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
  return w;
}

// GET https://<url> into `sink`; redirects followed. The HTTP status (0: no answer, -1: cut short).
int HttpGet(const std::string& url, const std::function<bool(const char*, size_t)>& sink,
            const std::function<void(uint64_t, uint64_t)>& progress) {
  URL_COMPONENTS parts = {};
  parts.dwStructSize = sizeof(parts);
  wchar_t host[256] = {}, path[2048] = {}, extra[2048] = {};
  parts.lpszHostName = host;
  parts.dwHostNameLength = DWORD(std::size(host));
  parts.lpszUrlPath = path;
  parts.dwUrlPathLength = DWORD(std::size(path));
  parts.lpszExtraInfo = extra;
  parts.dwExtraInfoLength = DWORD(std::size(extra));
  const std::wstring wurl = Wide(url);
  if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &parts) || parts.nScheme != INTERNET_SCHEME_HTTPS) {
    return 0;
  }
  const std::wstring full_path = std::wstring(path) + extra;
  HINTERNET session = WinHttpOpen(L"forza3-pc", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                                  WINHTTP_NO_PROXY_BYPASS, 0);
  if (!session) {
    return 0;
  }
  WinHttpSetTimeouts(session, 15000, 15000, 15000, 60000);
  int status_out = 0;
  HINTERNET connect = WinHttpConnect(session, host, parts.nPort, 0);
  HINTERNET request = connect ? WinHttpOpenRequest(connect, L"GET", full_path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                                   WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)
                              : nullptr;
  if (request && WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
      WinHttpReceiveResponse(request, nullptr)) {
    DWORD status = 0, size = sizeof(status);
    WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                        &status, &size, WINHTTP_NO_HEADER_INDEX);
    status_out = int(status);
    uint64_t total = 0;
    wchar_t length[32] = {};
    DWORD length_size = sizeof(length);
    if (WinHttpQueryHeaders(request, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX, length,
                            &length_size, WINHTTP_NO_HEADER_INDEX)) {
      total = _wcstoui64(length, nullptr, 10);
    }
    if (status == 200) {
      uint64_t got = 0;
      std::vector<char> chunk(1 << 16);
      DWORD read = 0;
      while (WinHttpReadData(request, chunk.data(), DWORD(chunk.size()), &read) && read > 0) {
        got += read;
        if (!sink(chunk.data(), read)) {
          status_out = -1;
          break;
        }
        progress(got, total);
      }
      if (status_out == 200 && total && got != total) {
        status_out = -1;
      }
    }
  }
  if (request) WinHttpCloseHandle(request);
  if (connect) WinHttpCloseHandle(connect);
  WinHttpCloseHandle(session);
  return status_out;
}

// Git's blob hash: SHA-1 of "blob <size>\0" and the bytes, as GitHub lists it.
class GitSha1 {
 public:
  explicit GitSha1(uint64_t size) {
    BCryptOpenAlgorithmProvider(&alg_, BCRYPT_SHA1_ALGORITHM, nullptr, 0);
    BCryptCreateHash(alg_, &hash_, nullptr, 0, nullptr, 0, 0);
    const std::string header = fmt::format("blob {}", size);
    Add(header.c_str(), header.size() + 1);
  }
  ~GitSha1() {
    if (hash_) BCryptDestroyHash(hash_);
    if (alg_) BCryptCloseAlgorithmProvider(alg_, 0);
  }
  void Add(const char* data, size_t size) { BCryptHashData(hash_, (PUCHAR)data, ULONG(size), 0); }
  std::string Hex() {
    unsigned char digest[20] = {};
    BCryptFinishHash(hash_, digest, sizeof(digest), 0);
    std::string out;
    for (unsigned char c : digest) out += fmt::format("{:02x}", c);
    return out;
  }

 private:
  BCRYPT_ALG_HANDLE alg_ = nullptr;
  BCRYPT_HASH_HANDLE hash_ = nullptr;
};
#endif

void Download(Extra extra) {
  const File& f = FileOf(extra);
  const int slot = extra == Extra::kDlss ? 0 : 1;
  std::string failure;
#if defined(_WIN32)
  const std::filesystem::path target = TargetPath(f);
  std::filesystem::path partial = target;
  partial += ".download";
  REXLOG_INFO("PC SETTINGS: downloading {} from {}", f.name, f.url);
  {
    std::ofstream out(partial, std::ios::binary | std::ios::trunc);
    GitSha1 sha(f.size);
    uint64_t written = 0;
    const int status = out ? HttpGet(
                                 f.url,
                                 [&](const char* data, size_t size) {
                                   written += size;
                                   if (written > f.size) return false;
                                   sha.Add(data, size);
                                   out.write(data, std::streamsize(size));
                                   return bool(out);
                                 },
                                 [&](uint64_t got, uint64_t total) {
                                   std::lock_guard lock(g_mutex);
                                   g_running[slot].percent = int(100 * got / (total ? total : f.size));
                                 })
                           : 0;
    out.close();
    const std::string hash = sha.Hex();
    if (status != 200) {
      failure = status == 0 ? "No connection to GitHub." : fmt::format("GitHub answered {}.", status);
    } else if (written != f.size || hash != f.git_sha1) {
      failure = "The file isn't the expected one.";
      REXLOG_WARN("PC SETTINGS: {} has {} bytes, hash {}", f.name, written, hash);
    }
  }
  std::error_code ec;
  if (failure.empty()) {
    std::filesystem::rename(partial, target, ec);
    if (ec) {
      failure = "Couldn't save the file beside the game.";
    }
  }
  if (!failure.empty()) {
    std::filesystem::remove(partial, ec);
  }
#else
  failure = "Only on Windows for now.";
#endif
  {
    std::lock_guard lock(g_mutex);
    g_running[slot].active = false;
    g_running[slot].failed = failure;
  }
  if (failure.empty()) {
    REXLOG_INFO("PC SETTINGS: {} downloaded and checked ({})", f.name, TargetPath(f).string());
  } else {
    REXLOG_WARN("PC SETTINGS: {} download failed: {}", f.name, failure);
  }
}

}  // namespace

const GpuInfo& Gpu() {
  static const GpuInfo info = QueryGpu();
  return info;
}

std::string ExtraName(Extra extra) { return FileOf(extra).name; }
std::string ExtraLicence(Extra extra) { return FileOf(extra).licence; }
std::string ExtraSizeText(Extra extra) { return fmt::format("{} MB", (FileOf(extra).size + 524288) >> 20); }

ExtraStatus GetExtraStatus(Extra extra) {
  const File& f = FileOf(extra);
  const int slot = extra == Extra::kDlss ? 0 : 1;
  ExtraStatus s;
  {
    std::lock_guard lock(g_mutex);
    if (g_running[slot].active) {
      s.state = ExtraStatus::State::kDownloading;
      s.percent = g_running[slot].percent;
      return s;
    }
    if (!g_running[slot].failed.empty()) {
      s.state = ExtraStatus::State::kFailed;
      s.message = g_running[slot].failed;
      return s;
    }
  }
  std::error_code ec;
  // Any copy beside the exe counts (RecompLauncher's setup may have put another version there).
  if (std::filesystem::file_size(TargetPath(f), ec) > (1u << 20) && !ec) {
    s.state = ExtraStatus::State::kReady;
    return s;
  }
  const GpuInfo& gpu = Gpu();
  if (extra == Extra::kDlss && !gpu.rtx) {
    s.state = ExtraStatus::State::kUnavailable;
    s.message = "Requires an NVIDIA RTX graphics card" + (gpu.name.empty() ? std::string(".")
                                                                           : "; this PC draws on " + gpu.name + ".");
    return s;
  }
  if (extra == Extra::kXess && !gpu.xess) {
    s.state = ExtraStatus::State::kUnavailable;
    s.message = "Requires a graphics card with the Vulkan features XeSS needs (Intel Arc, NVIDIA RTX 20, AMD RX 6000 "
                "or newer).";
    return s;
  }
  s.state = ExtraStatus::State::kMissing;
  return s;
}

void StartExtraDownload(Extra extra) {
  const ExtraStatus status = GetExtraStatus(extra);
  if (status.state != ExtraStatus::State::kMissing && status.state != ExtraStatus::State::kFailed) {
    return;
  }
  const int slot = extra == Extra::kDlss ? 0 : 1;
  {
    std::lock_guard lock(g_mutex);
    g_running[slot] = {true, 0, {}};
  }
  std::thread([extra]() { Download(extra); }).detach();
}

}  // namespace forza3
