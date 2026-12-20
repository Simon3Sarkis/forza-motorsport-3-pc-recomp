// forza3 - shader preparation before the first frame (see forza3_shader_prep.h).
//
// The port's shader cache has two files per GPU path: 4D53084D.xsh (guest shader microcode, each
// keyed by the XXH3 of its big-endian words) and 4D53084D.<fbo|fsi>.vk.xpso (pipeline descriptions:
// shader hashes plus render states). At start the SDK builds every pipeline listed there. A new
// player's cache is empty, so without this each shader and pipeline is built the first time a scene
// shows it.
//
// tools/make_shader_prep.py turns the caches of test and play sessions into forza3_shader_prep.inc:
// for each shader, where its microcode is in the game (the program image, a loose .fxobj effect file
// or an .fxobj inside a zip) and the few words the game rewrites at run time (vertex fetch
// instructions, set from each model's vertex layout); and the pipeline descriptions. Here those
// shaders are rebuilt from the player's own game, each checked against its hash, and appended to the
// cache with the pipelines that use them. No game data is in the .inc.

#include "forza3_shader_prep.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <span>
#include <string>
#include <vector>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/filesystem/entry.h>
#include <rex/filesystem/file.h>
#include <rex/filesystem/vfs.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/kernel_state.h>
#include <rex/system/lzx.h>
#include <rex/system/xam/content_manager.h>
#include <rex/system/xcontent.h>
#include <rex/system/xmemory.h>

#define XXH_INLINE_ALL
#include <xxhash.h>

REXCVAR_DEFINE_BOOL(forza3_prepare_shaders, true, "Forza Motorsport 3",
                    "Build the game's shaders from its files before the first frame (no stutter "
                    "while each is first used). Off: each builds the first time a scene shows it")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

namespace forza3 {
namespace {

struct PrepSource {
  uint32_t kind;      // 0 program image, 1 loose file, 2 zip entry, 3 zip entry in an installed disc 2 package
  const char* path;   // game path of the file or zip (kind 3: package name\\zip path in it)
  const char* entry;  // zip entry name
};
struct PrepShader {
  uint64_t hash;
  uint32_t type;  // 0 vertex, 1 pixel (the cache's ShaderStoredHeader bit)
  uint32_t source;
  uint32_t byte_offset;
  uint32_t dword_count;
  uint32_t patch_first;
  uint32_t patch_count;
};
struct PrepPatch {
  uint32_t word;
  uint32_t value;
};

#include "forza3_shader_prep.inc"

constexpr size_t kPipelineRecordSize = 68;  // description hash + PipelineDescription, as recorded (MSVC)
// This build's own record: the Itanium C++ ABI (Clang / GCC on Linux) packs the description's 45 bits of
// render-state flags into 6 bytes where MSVC uses two 4-byte units, so there the description is 58 bytes,
// not 60. The recipe (recorded on Windows) is converted on writing: the 2 padding bytes after byte 42 of the
// description go and the hash is recomputed (Top Spin 3 NOTES 40: a native Deck run's records equal the
// converted ones; the same SDK description).
#ifdef _WIN32
constexpr size_t kLocalPipelineRecordSize = kPipelineRecordSize;
#else
constexpr size_t kLocalPipelineRecordSize = 66;
#endif
constexpr uint32_t kGenericRead = 0x80000000;
constexpr uint32_t kXMemWindow = 128 * 1024;  // XMemCompress default (the game's zips, method 21)

uint16_t LE16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }
uint32_t LE32(const uint8_t* p) {
  return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

// An open game file, read in pieces.
class GameFile {
 public:
  GameFile(rex::filesystem::VirtualFileSystem* vfs, const char* path) {
    entry_ = vfs->ResolvePath(path);
    if (entry_ && (XFAILED(entry_->Open(kGenericRead, &file_)) || !file_)) {
      file_ = nullptr;
    }
  }
  ~GameFile() {
    if (file_) file_->Destroy();
  }
  bool ok() const { return file_ != nullptr; }
  size_t size() const { return entry_ ? entry_->size() : 0; }
  bool Read(size_t offset, size_t n, std::vector<uint8_t>& out) {
    out.resize(n);
    size_t got = 0;
    return file_ && offset + n <= size() &&
           !XFAILED(file_->ReadSync(std::span<uint8_t>(out), offset, &got)) && got == n;
  }

 private:
  rex::filesystem::Entry* entry_ = nullptr;
  rex::filesystem::File* file_ = nullptr;
};

// The game's zips: stored (0) or XMemCompress LZX (21) entries.
class GameZip {
 public:
  GameZip(rex::filesystem::VirtualFileSystem* vfs, const char* path) : file_(vfs, path) {
    if (!file_.ok() || file_.size() < 22) return;
    const size_t tail = std::min<size_t>(file_.size(), 22 + 0xFFFF);
    std::vector<uint8_t> t;
    if (!file_.Read(file_.size() - tail, tail, t)) return;
    for (size_t i = tail - 22 + 1; i-- > 0;) {
      if (LE32(&t[i]) != 0x06054B50) continue;
      const uint32_t cd_size = LE32(&t[i + 12]), cd_offset = LE32(&t[i + 16]);
      std::vector<uint8_t> cd;
      if (!file_.Read(cd_offset, cd_size, cd)) return;
      for (size_t p = 0; p + 46 <= cd.size();) {
        if (LE32(&cd[p]) != 0x02014B50) break;
        const uint16_t name_len = LE16(&cd[p + 28]), extra = LE16(&cd[p + 30]),
                       comment = LE16(&cd[p + 32]);
        if (p + 46 + name_len > cd.size()) break;
        Item item;
        item.method = LE16(&cd[p + 10]);
        item.compressed = LE32(&cd[p + 20]);
        item.size = LE32(&cd[p + 24]);
        item.local = LE32(&cd[p + 42]);
        items_[std::string(reinterpret_cast<const char*>(&cd[p + 46]), name_len)] = item;
        p += 46 + name_len + extra + comment;
      }
      return;
    }
  }

  bool Extract(const std::string& name, std::vector<uint8_t>& out) {
    const auto it = items_.find(name);
    if (it == items_.end()) return false;
    const Item& item = it->second;
    std::vector<uint8_t> local, data;
    if (!file_.Read(item.local, 30, local) || LE32(local.data()) != 0x04034B50) return false;
    const size_t start = size_t(item.local) + 30 + LE16(&local[26]) + LE16(&local[28]);
    if (!file_.Read(start, item.compressed, data)) return false;
    if (item.method == 0) {
      out = std::move(data);
      return out.size() == item.size;
    }
    if (item.method != 21) return false;
    // Frames: [0xFF, u16 BE frame size, u16 BE compressed size] or [u16 BE compressed size]; the
    // LZX data of all frames is one stream.
    std::vector<uint8_t> joined;
    joined.reserve(data.size());
    for (size_t p = 0; p + 2 <= data.size();) {
      size_t c;
      if (data[p] == 0xFF) {
        if (p + 5 > data.size()) break;
        c = (size_t(data[p + 3]) << 8) | data[p + 4];
        p += 5;
      } else {
        c = (size_t(data[p]) << 8) | data[p + 1];
        p += 2;
      }
      if (!c || p + c > data.size()) break;
      joined.insert(joined.end(), data.begin() + p, data.begin() + p + c);
      p += c;
    }
    out.assign(item.size, 0);
    return lzx_decompress(joined.data(), joined.size(), out.data(), out.size(), kXMemWindow,
                          nullptr, 0) == 0;
  }

 private:
  struct Item {
    uint16_t method = 0;
    uint32_t compressed = 0, size = 0, local = 0;
  };
  GameFile file_;
  std::map<std::string, Item> items_;
};

std::vector<uint8_t> ReadWholeFile(const std::filesystem::path& path) {
  std::vector<uint8_t> data;
  FILE* f = rex::filesystem::OpenFile(path, "rb");
  if (!f) return data;
  std::error_code ec;
  data.resize(size_t(std::filesystem::file_size(path, ec)));
  data.resize(fread(data.data(), 1, data.size(), f));
  fclose(f);
  return data;
}

// Opens a cache file for appending. Its header must match `header` (a new file gets it); a truncated
// last record is cut off. `valid` gets the file's records (after the header).
FILE* OpenCacheForAppend(const std::filesystem::path& path, std::span<const uint8_t> header,
                         std::vector<uint8_t>& valid,
                         const std::function<size_t(std::span<const uint8_t>)>& record_size) {
  std::vector<uint8_t> data = ReadWholeFile(path);
  valid.clear();
  if (!data.empty()) {
    if (data.size() < header.size() ||
        std::memcmp(data.data(), header.data(), header.size()) != 0) {
      return nullptr;  // another storage version: the SDK starts it over, leave it to the SDK
    }
    size_t p = header.size();
    while (p < data.size()) {
      const size_t n = record_size(std::span<const uint8_t>(data).subspan(p));
      if (!n || p + n > data.size()) break;
      p += n;
    }
    valid.assign(data.begin() + header.size(), data.begin() + p);
    if (p != data.size()) {
      std::error_code ec;
      std::filesystem::resize_file(path, p, ec);
      if (ec) return nullptr;
    }
  }
  FILE* f = rex::filesystem::OpenFile(path, "ab");
  if (f && data.empty()) fwrite(header.data(), 1, header.size(), f);
  return f;
}

size_t ShaderRecordSize(std::span<const uint8_t> d) {
  if (d.size() < 12) return 0;
  uint32_t word;
  std::memcpy(&word, d.data() + 8, 4);
  return 12 + size_t(word & 0x7FFFFFFF) * 4;
}

}  // namespace

bool ReadGameZipEntry(rex::Runtime* runtime, const char* zip_path, const std::string& entry,
                      std::vector<uint8_t>& out) {
  if (!runtime || !runtime->file_system()) return false;
  GameZip zip(runtime->file_system(), zip_path);
  return zip.Extract(entry, out);
}

void PrepareShaders(rex::Runtime* runtime) {
  if (!REXCVAR_GET(forza3_prepare_shaders) || !runtime || !runtime->file_system() ||
      runtime->cache_root().empty()) {
    return;
  }
  auto* vfs = runtime->file_system();
  const auto start = std::chrono::steady_clock::now();
  const auto dir = runtime->cache_root() / "shaders" / "shareable";
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);

  std::vector<uint8_t> existing;
  FILE* xsh = OpenCacheForAppend(dir / "4D53084D.xsh", kPrepXshHeader, existing, ShaderRecordSize);
  if (!xsh) {
    REXLOG_WARN("forza3: shader preparation skipped (the shader cache file can't be used)");
    return;
  }
  std::set<uint64_t> have;
  for (size_t p = 0; p < existing.size();) {
    uint64_t hash;
    std::memcpy(&hash, existing.data() + p, 8);
    have.insert(hash);
    p += ShaderRecordSize(std::span<const uint8_t>(existing).subspan(p));
  }

  // Missing shaders, grouped by source (a zip is opened once for all its entries).
  std::map<uint32_t, std::vector<const PrepShader*>> by_source;
  for (const PrepShader& s : kPrepShaders) {
    if (!have.count(s.hash)) by_source[s.source].push_back(&s);
  }
  size_t added_shaders = 0, failed_shaders = 0, files_read = 0;
  struct Package {
    std::string root;
    std::unique_ptr<rex::system::xam::ContentPackage> mount;  // unmounted when done
  };
  std::map<std::string, Package> packages;  // before the zips: they read through these mounts
  std::map<std::string, std::unique_ptr<GameZip>> zips;
  std::vector<uint8_t> blob, ucode;
  const uint8_t* image = runtime->memory()->TranslateVirtual(kPrepImageBase);
  for (const auto& [source_index, list] : by_source) {
    const PrepSource& source = kPrepSources[source_index];
    const uint8_t* base = nullptr;
    size_t size = 0;
    if (source.kind == 0) {
      base = image;
      size = SIZE_MAX;
    } else if (source.kind == 1) {
      GameFile file(vfs, source.path);
      if (file.ok() && file.Read(0, file.size(), blob)) {
        base = blob.data();
        size = blob.size();
        ++files_read;
      }
    } else {
      std::string path = source.path;
      if (source.kind == 3) {
        // Mounted the way the game opens it (XContentCreate), under a root name of our own.
        const std::string_view full(source.path);
        const size_t cut = full.find('\\');
        const std::string package(full.substr(0, cut));
        auto [it, added] = packages.try_emplace(package);
        if (added && runtime->kernel_state()) {
          it->second.root = "f3prep" + std::to_string(packages.size());
          rex::system::xam::XCONTENT_AGGREGATE_DATA data;
          data.device_id = 1;  // HDD
          data.content_type = rex::system::XContentType::kMarketplaceContent;
          data.title_id = 0x4D53084D;
          data.xuid = 0;
          data.set_file_name(package);
          it->second.mount =
              runtime->kernel_state()->content_manager()->ResolvePackage(it->second.root, 0, data);
          if (!it->second.mount) {
            REXLOG_INFO("forza3: shader preparation: disc 2 package {} not installed", package);
          }
        }
        path = it->second.mount && cut != std::string_view::npos
                   ? it->second.root + ":" + std::string(full.substr(cut))
                   : std::string();
      }
      auto& zip = zips[source.path];
      if (!zip) zip = std::make_unique<GameZip>(vfs, path.c_str());
      if (zip->Extract(source.entry, blob)) {
        base = blob.data();
        size = blob.size();
        ++files_read;
      }
    }
    for (const PrepShader* s : list) {
      const size_t bytes = size_t(s->dword_count) * 4;
      if (!base || size_t(s->byte_offset) + bytes > size) {
        ++failed_shaders;
        continue;
      }
      ucode.assign(base + s->byte_offset, base + s->byte_offset + bytes);
      for (uint32_t i = 0; i < s->patch_count; ++i) {
        const PrepPatch& patch = kPrepPatches[s->patch_first + i];
        if (patch.word >= s->dword_count) continue;
        uint8_t* w = ucode.data() + size_t(patch.word) * 4;
        w[0] = uint8_t(patch.value >> 24);
        w[1] = uint8_t(patch.value >> 16);
        w[2] = uint8_t(patch.value >> 8);
        w[3] = uint8_t(patch.value);
      }
      if (XXH3_64bits(ucode.data(), ucode.size()) != s->hash) {
        ++failed_shaders;  // another game version: this shader builds when first used
        continue;
      }
      const uint32_t word = s->dword_count | (s->type << 31);
      fwrite(&s->hash, 8, 1, xsh);
      fwrite(&word, 4, 1, xsh);
      fwrite(ucode.data(), 1, ucode.size(), xsh);
      have.insert(s->hash);
      ++added_shaders;
    }
  }
  fclose(xsh);

  // Pipelines whose shaders are all in the cache now.
  size_t added_pipelines = 0;
  auto add_pipelines = [&](const char* file, std::span<const uint8_t> header,
                           std::span<const uint8_t> records, size_t count) {
    std::vector<uint8_t> present;
    FILE* f = OpenCacheForAppend(dir / file, header, present, [](std::span<const uint8_t> d) {
      return d.size() >= kLocalPipelineRecordSize ? kLocalPipelineRecordSize : size_t(0);
    });
    if (!f) return;
    std::set<uint64_t> present_hashes;
    for (size_t p = 0; p + kLocalPipelineRecordSize <= present.size(); p += kLocalPipelineRecordSize) {
      uint64_t hash;
      std::memcpy(&hash, present.data() + p, 8);
      present_hashes.insert(hash);
    }
    for (size_t i = 0; i < count; ++i) {
      const uint8_t* r = records.data() + i * kPipelineRecordSize;
      uint64_t hash, vs, ps;
      std::memcpy(&vs, r + 8, 8);
      std::memcpy(&ps, r + 24, 8);
      uint8_t local[kPipelineRecordSize];
      if constexpr (kLocalPipelineRecordSize == kPipelineRecordSize) {
        std::memcpy(local, r, kPipelineRecordSize);
      } else {
        std::memcpy(local + 8, r + 8, 42);
        std::memcpy(local + 8 + 42, r + 8 + 44, kPipelineRecordSize - 8 - 44);
        const uint64_t local_hash = XXH3_64bits(local + 8, kLocalPipelineRecordSize - 8);
        std::memcpy(local, &local_hash, 8);
      }
      std::memcpy(&hash, local, 8);
      if (present_hashes.count(hash) || !have.count(vs) || (ps && !have.count(ps))) continue;
      fwrite(local, 1, kLocalPipelineRecordSize, f);
      ++added_pipelines;
    }
    fclose(f);
  };
  add_pipelines("4D53084D.fbo.vk.xpso", kPrepXpsoHeaderFbo, kPrepPipelinesFbo,
                kPrepPipelineCountFbo);
  add_pipelines("4D53084D.fsi.vk.xpso", kPrepXpsoHeaderFsi, kPrepPipelinesFsi,
                kPrepPipelineCountFsi);

  const double ms =
      std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
  if (added_shaders || added_pipelines || failed_shaders) {
    REXLOG_INFO("forza3: shader preparation: {} shaders and {} pipelines added from the game "
                "({} files read, {} not matching this game version), {:.0f} ms",
                added_shaders, added_pipelines, files_read, failed_shaders, ms);
  }
}

}  // namespace forza3
