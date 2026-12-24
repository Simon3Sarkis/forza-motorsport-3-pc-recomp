// forza3 - keyboard prompts (switch forza3_key_prompts): while the keyboard and mouse were used last, the
// game's own button pictures show the keys instead (Enter, Esc, F, Q, E, ...); a controller puts them back.
//
// The game draws its help bars and tab hints with small textures from Media/UI/Textures.zip (UI4/A_Button_F3.xds
// and the rest: 40 x 30, 32-bit, Xenos tiled; NOTES "Keyboard prompts"). Nothing of them is shipped: this reads
// the player's own pictures from the zip, draws a key cap in each one's colours (the letters with a TrueType font
// of the system), and finds the loaded pictures in the console's memory by their texels (a GPU texture starts on a
// 4 KB boundary). Swapping their texels in place makes the GPU emulation reload them (the pages are watched), so
// every screen that shows a prompt shows the key, at the game's own place and size.
// The labels are what the key does on the screen: in the menus (forza3_keyboard_menus) A = Enter, B = Esc, X = F,
// START = M, LB / RB = Q / E, the d-pad = the arrows; Y and BACK are their bindings (V, R by default).
// Off, or with a controller in use, the pictures are the game's own.
// Controllers (forza3_pad_prompts): a PlayStation pad shows its own marks in the same pictures (cross, circle,
// square, triangle; L1 / R1; Create / Options), a Nintendo pad its letters (by position: the game's A is the
// bottom button, labelled B there, unless hid_nintendo_button_labels) and L / R, - / +. The button's body is
// kept; only its letter is painted out and the new mark drawn in the letter's colour.

#include "forza3_prompts.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <rex/cvar.h>
#include <rex/input/active_device.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/xmemory.h>

#include "forza3_keys.h"
#include "forza3_shader_prep.h"

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "imstb_truetype.h"

REXCVAR_DECLARE(bool, forza3_keyboard_menus);
REXCVAR_DECLARE(std::string, keybind_y);
REXCVAR_DECLARE(std::string, keybind_back);
REXCVAR_DECLARE(std::string, keybind_start);
REXCVAR_DECLARE(std::string, keybind_a);
REXCVAR_DECLARE(std::string, keybind_b);
REXCVAR_DECLARE(std::string, keybind_x);
REXCVAR_DECLARE(std::string, keybind_left_shoulder);
REXCVAR_DECLARE(std::string, keybind_right_shoulder);

REXCVAR_DEFINE_BOOL(forza3_key_prompts, true, "Forza 3",
                    "Keyboard prompts: while the keyboard and mouse were used last, the game's button "
                    "pictures show the keys (Enter, Esc, ...). Off = the controller's buttons always")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(forza3_pad_prompts, true, "Forza 3",
                    "Controller prompts: with a PlayStation or Nintendo controller in use, the game's button "
                    "pictures show that controller's buttons (cross, circle...; Nintendo's letters). Off = "
                    "Xbox buttons always")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_BOOL(forza3_debug_log_prompts, false, "Forza 3/Debug",
                    "Log the keyboard prompts' pictures: found in memory, swapped, put back");
REXCVAR_DEFINE_STRING(forza3_debug_prompts_dump, "", "Forza 3/Debug",
                      "Testing: write each key cap picture (.xds, as the game's) into this folder");

namespace forza3 {
namespace {

enum class Button { kA, kB, kX, kY, kBack, kStart, kLB, kRB, kDpad, kDpadUpDown, kDpadLeftRight, kDpadLeft,
                    kDpadRight };

enum class Style {
  kCap,  // a round button on its own background: drawn as a key cap
  kTab,  // a page-tab hint: arrows and letters; only the letters (columns text_x0..text_x1) change
};

struct PromptTexture {
  const char* entry;
  Button button;
  Style style;
  int text_x0 = 0, text_x1 = 0;
};

constexpr PromptTexture kTextures[] = {
    {"UI4/A_Button_F3.xds", Button::kA, Style::kCap},
    {"UI4/A_Button_D_F3.xds", Button::kA, Style::kCap},
    {"UI4/A_Button_I.xds", Button::kA, Style::kCap},
    {"UI4/B_Button_F3.xds", Button::kB, Style::kCap},
    {"UI4/B_Button_D_F3.xds", Button::kB, Style::kCap},
    {"UI4/B_Button_I.xds", Button::kB, Style::kCap},
    {"UI4/X_Button_F3.xds", Button::kX, Style::kCap},
    {"UI4/X_Button_D_F3.xds", Button::kX, Style::kCap},
    {"UI4/X_Button_I.xds", Button::kX, Style::kCap},
    {"UI4/Y_Button_F3.xds", Button::kY, Style::kCap},
    {"UI4/Y_Button_D_F3.xds", Button::kY, Style::kCap},
    {"UI4/Y_Button_I.xds", Button::kY, Style::kCap},
    {"UI4/Back_Button_F3.xds", Button::kBack, Style::kCap},
    {"UI4/Back_Button_I.xds", Button::kBack, Style::kCap},
    {"UI4/Start_Button_F3.xds", Button::kStart, Style::kCap},
    {"UI4/Start_Button_D_F3.xds", Button::kStart, Style::kCap},
    {"UI4/Start_Button_I.xds", Button::kStart, Style::kCap},
    {"UI4/LBumper_I.xds", Button::kLB, Style::kCap},
    {"UI4/RBumper_F3.xds", Button::kRB, Style::kCap},
    {"UI4/RBumper_I.xds", Button::kRB, Style::kCap},
    {"UI4/D_Pad_Button_F3.xds", Button::kDpad, Style::kCap},
    {"UI4/D_Pad_I.xds", Button::kDpad, Style::kCap},
    {"UI4/D_Pad_I_UpDown.xds", Button::kDpadUpDown, Style::kCap},
    {"UI4/D_Pad_I_Left_Right.xds", Button::kDpadLeftRight, Style::kCap},
    {"UI4/D_Pad_I_Left.xds", Button::kDpadLeft, Style::kCap},
    {"UI4/D_Pad_I_Right.xds", Button::kDpadRight, Style::kCap},
    // Page tabs (48 x 18): chevrons and "LB" / "RB"; the letters' columns measured on the pictures.
    {"UI4/Common/Tab_Button_LB.xds", Button::kLB, Style::kTab, 23, 45},
    {"UI4/Common/Tab_Button_LBH.xds", Button::kLB, Style::kTab, 5, 27},
    {"UI4/Common/Tab_Button_RB.xds", Button::kRB, Style::kTab, 23, 48},
    {"UI4/Common/Tab_Button_RBH.xds", Button::kRB, Style::kTab, 0, 18},
};
constexpr size_t kCount = std::size(kTextures);
constexpr const char* kTexturesZip = "game:\\Media\\UI\\Textures.zip";
constexpr size_t kHeaderSize = 52;  // .xds: 28 bytes, then the texture fetch constant (6 words)

// ---- Xenos texture layout (k_8_8_8_8, tiled, 8-in-32 byte order) ----
uint32_t TiledOffset(uint32_t x, uint32_t y, uint32_t pitch) {
  constexpr uint32_t lb = 2;  // log2 of 4 bytes per texel
  pitch = (pitch + 31) & ~31u;
  const uint32_t macro = ((x >> 5) + (y >> 5) * (pitch >> 5)) << (lb + 7);
  const uint32_t micro = ((x & 7) + ((y & 0xE) << 2)) << lb;
  const uint32_t offset = macro + ((micro & ~0xFu) << 1) + (micro & 0xF) + ((y & 1) << 4);
  return ((offset & ~0x1FFu) << 3) + ((y & 16) << 7) + ((offset & 0x1C0) << 2) +
         ((((((y & 8) >> 2) + (x >> 3)) & 3)) << 6) + (offset & 0x3F);
}
uint32_t BE32(const uint8_t* p) {
  return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}

struct Rgba {
  float r = 0, g = 0, b = 0, a = 0;
};

struct Image {
  int w = 0, h = 0, pitch = 0;
  bool tiled = false, swap = false;
  std::vector<Rgba> px;
  Rgba& at(int x, int y) { return px[size_t(y) * w + x]; }
  const Rgba& at(int x, int y) const { return px[size_t(y) * w + x]; }
};

bool Decode(const std::vector<uint8_t>& file, Image& im) {
  if (file.size() < kHeaderSize) return false;
  const uint32_t d0 = BE32(&file[28]), d1 = BE32(&file[32]), d2 = BE32(&file[36]);
  if ((d1 & 63) != 6) return false;  // k_8_8_8_8 only
  im.swap = ((d1 >> 6) & 3) == 2;
  im.w = int(d2 & 0x1FFF) + 1;
  im.h = int((d2 >> 13) & 0x1FFF) + 1;
  im.pitch = int((d0 >> 22) & 0x1FF) * 32;
  im.tiled = (d0 >> 31) != 0;
  im.px.assign(size_t(im.w) * im.h, {});
  for (int y = 0; y < im.h; ++y) {
    for (int x = 0; x < im.w; ++x) {
      const size_t o = kHeaderSize + size_t(im.tiled ? TiledOffset(x, y, im.pitch) : uint32_t(y * im.pitch + x) * 4);
      if (o + 4 > file.size()) return false;
      const uint8_t* q = &file[o];
      // Stored as A R G B in a big-endian word (8-in-32: the bytes in this order).
      const uint8_t a = im.swap ? q[0] : q[3], r = im.swap ? q[1] : q[2], g = im.swap ? q[2] : q[1],
                    b = im.swap ? q[3] : q[0];
      im.at(x, y) = {r / 255.f, g / 255.f, b / 255.f, a / 255.f};
    }
  }
  return true;
}

// The texels of `im` laid out as the file's (the same size as file minus the header).
std::vector<uint8_t> Encode(const std::vector<uint8_t>& file, const Image& im) {
  std::vector<uint8_t> t(file.begin() + kHeaderSize, file.end());
  auto u8 = [](float v) { return uint8_t(std::clamp(int(std::lround(v * 255.f)), 0, 255)); };
  for (int y = 0; y < im.h; ++y) {
    for (int x = 0; x < im.w; ++x) {
      const size_t o = size_t(im.tiled ? TiledOffset(x, y, im.pitch) : uint32_t(y * im.pitch + x) * 4);
      const Rgba& c = im.at(x, y);
      const uint8_t a = u8(c.a), r = u8(c.r), g = u8(c.g), b = u8(c.b);
      uint8_t* q = &t[o];
      if (im.swap) {
        q[0] = a, q[1] = r, q[2] = g, q[3] = b;
      } else {
        q[3] = a, q[2] = r, q[1] = g, q[0] = b;
      }
    }
  }
  return t;
}

float Lum(const Rgba& c) { return 0.299f * c.r + 0.587f * c.g + 0.114f * c.b; }
Rgba Mix(const Rgba& a, const Rgba& b, float t) {
  return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
}

// ---- Letters: a TrueType font of the system ----
struct Font {
  std::vector<uint8_t> data;
  stbtt_fontinfo info{};
  bool ok = false;
};
Font& TheFont() {
  static Font font;
  static std::once_flag once;
  std::call_once(once, [] {
    const char* windir = std::getenv("WINDIR");
    std::vector<std::filesystem::path> paths;
    if (windir) {
      for (const char* f : {"arialbd.ttf", "segoeuib.ttf", "tahomabd.ttf", "arial.ttf", "tahoma.ttf"}) {
        paths.push_back(std::filesystem::path(windir) / "Fonts" / f);
      }
    }
#ifndef _WIN32
    // Linux / SteamOS: the bold sans faces the distributions ship (SteamOS has Noto and DejaVu).
    for (const char* f : {"/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
                          "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf",
                          "/usr/share/fonts/dejavu/DejaVuSans-Bold.ttf",
                          "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
                          "/usr/share/fonts/liberation/LiberationSans-Bold.ttf",
                          "/usr/share/fonts/noto/NotoSans-Bold.ttf",
                          "/usr/share/fonts/truetype/noto/NotoSans-Bold.ttf"}) {
      paths.push_back(f);
    }
#endif
    for (const auto& p : paths) {
      FILE* f = nullptr;
#ifdef _WIN32
      _wfopen_s(&f, p.c_str(), L"rb");
#else
      f = fopen(p.c_str(), "rb");
#endif
      if (!f) continue;
      std::error_code ec;
      font.data.resize(size_t(std::filesystem::file_size(p, ec)));
      font.data.resize(fread(font.data.data(), 1, font.data.size(), f));
      fclose(f);
      if (!font.data.empty() && stbtt_InitFont(&font.info, font.data.data(), 0)) {
        font.ok = true;
        REXLOG_INFO("forza3: keyboard prompts drawn with {}", p.filename().string());
        return;
      }
    }
    REXLOG_WARN("forza3: no system font for the keyboard prompts (they stay the controller's)");
  });
  return font;
}

// Coverage (0..1) of `text` at pixel height `px`, w x h, centred in (x0..x1, y0..y1).
void DrawText(Image& im, const std::string& text, float px, float x0, float x1, float y0, float y1,
              const Rgba& color, bool alpha_only) {
  Font& font = TheFont();
  if (!font.ok || text.empty()) return;
  // Shrink until it fits across.
  float scale = 0, width = 0;
  for (;; px -= 0.5f) {
    scale = stbtt_ScaleForPixelHeight(&font.info, px);
    width = 0;
    for (size_t i = 0; i < text.size(); ++i) {
      int adv = 0, lsb = 0;
      stbtt_GetCodepointHMetrics(&font.info, text[i], &adv, &lsb);
      width += adv * scale;
      if (i + 1 < text.size()) width += stbtt_GetCodepointKernAdvance(&font.info, text[i], text[i + 1]) * scale;
    }
    if (width <= (x1 - x0) || px <= 6.f) break;
  }
  int ascent = 0, descent = 0, gap = 0;
  stbtt_GetFontVMetrics(&font.info, &ascent, &descent, &gap);
  // Centre the capitals' height (the ascent less the accent room, about 0.72 of the ascent).
  int cx0, cy0, cx1, cy1;
  stbtt_GetCodepointBitmapBox(&font.info, 'H', scale, scale, &cx0, &cy0, &cx1, &cy1);
  const float cap_h = float(cy1 - cy0);
  const float baseline = (y0 + y1) * 0.5f + cap_h * 0.5f;
  float pen = (x0 + x1) * 0.5f - width * 0.5f;
  for (size_t i = 0; i < text.size(); ++i) {
    const int c = static_cast<unsigned char>(text[i]);
    int adv = 0, lsb = 0;
    stbtt_GetCodepointHMetrics(&font.info, c, &adv, &lsb);
    const float sub_x = pen - std::floor(pen);
    int bx0, by0, bx1, by1;
    stbtt_GetCodepointBitmapBoxSubpixel(&font.info, c, scale, scale, sub_x, 0, &bx0, &by0, &bx1, &by1);
    const int gw = bx1 - bx0, gh = by1 - by0;
    if (gw > 0 && gh > 0) {
      std::vector<uint8_t> glyph(size_t(gw) * gh);
      stbtt_MakeCodepointBitmapSubpixel(&font.info, glyph.data(), gw, gh, gw, scale, scale, sub_x, 0, c);
      const int ox = int(std::floor(pen)) + bx0, oy = int(std::lround(baseline)) + by0;
      for (int y = 0; y < gh; ++y) {
        for (int x = 0; x < gw; ++x) {
          const int tx = ox + x, ty = oy + y;
          if (tx < 0 || ty < 0 || tx >= im.w || ty >= im.h) continue;
          const float k = glyph[size_t(y) * gw + x] / 255.f;
          if (k <= 0) continue;
          Rgba& d = im.at(tx, ty);
          if (alpha_only) {
            d = {color.r, color.g, color.b, std::max(d.a, k * color.a)};
          } else {
            d = Mix(d, {color.r, color.g, color.b, std::max(d.a, color.a)}, k);
          }
        }
      }
    }
    pen += adv * scale;
    if (i + 1 < text.size()) pen += stbtt_GetCodepointKernAdvance(&font.info, c, text[i + 1]) * scale;
  }
}

// A filled triangle (anti-aliased by 4x4 samples) pointing `dir` (0 up, 1 down, 2 left, 3 right).
void DrawArrow(Image& im, float cx, float cy, float size, int dir, const Rgba& color) {
  auto inside = [&](float x, float y) {
    float u = x - cx, v = y - cy;  // into the arrow's frame: pointing up
    if (dir == 1) v = -v;
    if (dir == 2) std::swap(u, v);
    if (dir == 3) { std::swap(u, v); v = -v; }
    // Up triangle: apex (0, -size/2), base y = +size/2, half width size/2.
    if (v > size * 0.5f || v < -size * 0.5f) return false;
    const float half = (v + size * 0.5f) * 0.5f;
    return std::abs(u) <= half;
  };
  for (int y = 0; y < im.h; ++y) {
    for (int x = 0; x < im.w; ++x) {
      int n = 0;
      for (int sy = 0; sy < 4; ++sy)
        for (int sx = 0; sx < 4; ++sx) n += inside(x + (sx + 0.5f) / 4, y + (sy + 0.5f) / 4);
      if (n) im.at(x, y) = Mix(im.at(x, y), {color.r, color.g, color.b, std::max(im.at(x, y).a, color.a)}, n / 16.f);
    }
  }
}

// The picture's background: its most common border pixel. Not pixel (0, 0): the in-race pictures have the help
// bar's divider in column 0 (a dark line), which painted the key caps into dark squares (kpn19a / kpn19b).
Rgba Background(const Image& im) {
  std::vector<std::pair<uint32_t, int>> seen;
  Rgba best{};
  int best_n = 0;
  auto note = [&](int x, int y) {
    const Rgba& c = im.at(x, y);
    const uint32_t key = (uint32_t(c.r * 255) << 24) | (uint32_t(c.g * 255) << 16) | (uint32_t(c.b * 255) << 8) |
                         uint32_t(c.a * 255);
    for (auto& [k, n] : seen)
      if (k == key) {
        if (++n > best_n) best_n = n, best = c;
        return;
      }
    seen.push_back({key, 1});
    if (best_n == 0) best_n = 1, best = c;
  };
  for (int x = 0; x < im.w; ++x) note(x, 0), note(x, im.h - 1);
  for (int y = 0; y < im.h; ++y) note(0, y), note(im.w - 1, y);
  return best;
}
// Whether a pixel belongs to the button (on an opaque background: another colour; else: more opaque than its
// glow, the in-race buttons' bodies are ~0.6 alpha, their glow under 0.4).
bool ButtonPixel(const Rgba& c, const Rgba& bg) {
  return bg.a > 0.5f ? std::abs(Lum(c) - Lum(bg)) > 0.02f : c.a > 0.45f;
}

// Fills the pixels for which inside(x, y) holds (4 x 4 samples a pixel) with `color`.
template <typename F>
void FillShape(Image& im, const Rgba& color, F inside) {
  for (int y = 0; y < im.h; ++y) {
    for (int x = 0; x < im.w; ++x) {
      int n = 0;
      for (int sy = 0; sy < 4; ++sy)
        for (int sx = 0; sx < 4; ++sx) n += inside(x + (sx + 0.5f) / 4, y + (sy + 0.5f) / 4);
      if (n) im.at(x, y) = Mix(im.at(x, y), {color.r, color.g, color.b, std::max(im.at(x, y).a, color.a)}, n / 16.f);
    }
  }
}

float SegmentDistance(float px, float py, float ax, float ay, float bx, float by) {
  const float vx = bx - ax, vy = by - ay, wx = px - ax, wy = py - ay;
  const float t = std::clamp((wx * vx + wy * vy) / std::max(vx * vx + vy * vy, 1e-6f), 0.f, 1.f);
  const float dx = wx - t * vx, dy = wy - t * vy;
  return std::sqrt(dx * dx + dy * dy);
}

// Controller marks drawn in place of a button's letter, centred on (cx, cy), sized by the button's height h.
enum class Mark { kNone, kText, kCross, kCircle, kSquare, kTriangle, kMinus, kPlus, kOptions, kCreate };

void DrawMark(Image& im, Mark mark, const std::string& text, float cx, float cy, float h, float x0, float x1,
              const Rgba& color) {
  const float w = std::max(1.3f, h * 0.075f);  // half the stroke
  auto lines = [&](std::initializer_list<std::array<float, 4>> segs) {
    FillShape(im, color, [&](float x, float y) {
      for (const auto& g : segs)
        if (SegmentDistance(x, y, cx + g[0], cy + g[1], cx + g[2], cy + g[3]) <= w) return true;
      return false;
    });
  };
  const float r = h * 0.2f;
  switch (mark) {
    case Mark::kText:
      DrawText(im, text, h * 0.62f, x0, x1, cy - h * 0.5f, cy + h * 0.5f, color, false);
      break;
    case Mark::kCross:
      lines({{-r, -r, r, r}, {-r, r, r, -r}});
      break;
    case Mark::kCircle:
      FillShape(im, color, [&](float x, float y) {
        const float d = std::sqrt((x - cx) * (x - cx) + (y - cy) * (y - cy));
        return std::abs(d - r * 1.05f) <= w;
      });
      break;
    case Mark::kSquare:
      lines({{-r * 0.9f, -r * 0.9f, r * 0.9f, -r * 0.9f}, {r * 0.9f, -r * 0.9f, r * 0.9f, r * 0.9f},
             {r * 0.9f, r * 0.9f, -r * 0.9f, r * 0.9f}, {-r * 0.9f, r * 0.9f, -r * 0.9f, -r * 0.9f}});
      break;
    case Mark::kTriangle: {
      const float t = r * 1.15f;
      lines({{0, -t, t * 0.866f, t * 0.5f}, {t * 0.866f, t * 0.5f, -t * 0.866f, t * 0.5f},
             {-t * 0.866f, t * 0.5f, 0, -t}});
      break;
    }
    case Mark::kMinus:
      lines({{-r, 0, r, 0}});
      break;
    case Mark::kPlus:
      lines({{-r, 0, r, 0}, {0, -r, 0, r}});
      break;
    case Mark::kOptions:  // three lines, as on the DualSense's button
      lines({{-r, -r * 0.7f, r, -r * 0.7f}, {-r, 0, r, 0}, {-r, r * 0.7f, r, r * 0.7f}});
      break;
    case Mark::kCreate:  // an arrow up out of a tray, as DualShock's Share
      lines({{0, -r, 0, r * 0.35f}, {0, -r, -r * 0.55f, -r * 0.45f}, {0, -r, r * 0.55f, -r * 0.45f},
             {-r, r * 0.2f, -r, r}, {-r, r, r, r}, {r, r, r, r * 0.2f}});
      break;
    case Mark::kNone:
      break;
  }
}

// The same button with another mark: the button's letter painted out (filled from the button's own pixels
// around it), then the mark drawn in the letter's colour.
Image Relabel(const Image& orig, Mark mark, const std::string& text) {
  Image im = orig;
  const Rgba bg = Background(orig);
  std::vector<uint8_t> part(size_t(im.w) * im.h, 0);
  std::vector<std::pair<float, Rgba>> body;
  int bx0 = im.w, by0 = im.h, bx1 = -1, by1 = -1;
  for (int y = 0; y < im.h; ++y) {
    for (int x = 0; x < im.w; ++x) {
      const Rgba& c = orig.at(x, y);
      if (x < 2 || !ButtonPixel(c, bg)) continue;  // columns 0-1: the help bar's divider, not the button
      part[size_t(y) * im.w + x] = 1;
      body.push_back({Lum(c), c});
      bx0 = std::min(bx0, x), by0 = std::min(by0, y), bx1 = std::max(bx1, x), by1 = std::max(by1, y);
    }
  }
  if (body.size() < 20) return im;
  std::sort(body.begin(), body.end(), [](auto& a, auto& b) { return a.first < b.first; });
  const float median = body[body.size() / 2].first;
  const bool dark_button = median < 0.5f;
  Rgba letter = dark_button ? body[body.size() * 97 / 100].second : body[body.size() * 3 / 100].second;
  letter.a = 1.f;
  const float h = float(by1 - by0 + 1), cx = (bx0 + bx1 + 1) * 0.5f, cy = (by0 + by1 + 1) * 0.5f;
  // The letter: everything inside the button's outline, a disc (a stadium for the bumpers) 0.74 of its size
  // (classing pixels by colour left the letters' soft edges, pdump 12:15), filled from around it inwards.
  const float bw = float(bx1 - bx0 + 1), r = std::min(bw, h) * 0.5f * 0.74f;
  const float straight = std::max(0.f, bw * 0.5f - std::min(bw, h) * 0.5f);
  std::vector<uint8_t> grown(part.size(), 0);
  for (int y = 0; y < im.h; ++y)
    for (int x = 0; x < im.w; ++x) {
      const float dx = std::max(0.f, std::abs(x + 0.5f - cx) - straight), dy = y + 0.5f - cy;
      if (dx * dx + dy * dy <= r * r) grown[size_t(y) * im.w + x] = 1;
    }
  for (int pass = 0; pass < 64; ++pass) {
    bool any = false;
    std::vector<uint8_t> next = grown;
    Image filled = im;  // read from this pass's start: no streaks from filling in place
    for (int y = 0; y < im.h; ++y) {
      for (int x = 0; x < im.w; ++x) {
        if (!grown[size_t(y) * im.w + x]) continue;
        Rgba sum{};
        int n = 0;
        for (int dy = -1; dy <= 1; ++dy)
          for (int dx = -1; dx <= 1; ++dx) {
            const int xx = x + dx, yy = y + dy;
            if (xx < 0 || yy < 0 || xx >= im.w || yy >= im.h || grown[size_t(yy) * im.w + xx]) continue;
            const Rgba& c = im.at(xx, yy);
            sum.r += c.r, sum.g += c.g, sum.b += c.b, sum.a += c.a, ++n;
          }
        if (n) {
          filled.at(x, y) = {sum.r / n, sum.g / n, sum.b / n, sum.a / n};
          next[size_t(y) * im.w + x] = 0;
        } else {
          any = true;
        }
      }
    }
    im = std::move(filled);
    grown.swap(next);
    if (!any) break;
  }
  DrawMark(im, mark, text, cx, cy, h, float(bx0) + h * 0.12f, float(bx1 + 1) - h * 0.12f, letter);
  return im;
}

// A key cap in the picture's own colours: its background kept, the button's body colour as the cap, the
// button's letter colour for the label.
Image MakeCap(const Image& orig, const std::string& label, Button button) {
  Image im = orig;
  const Rgba bg = Background(orig);
  // The button: pixels that differ from the background.
  std::vector<std::pair<float, Rgba>> body;
  int bx0 = orig.w, by0 = orig.h, bx1 = -1, by1 = -1;
  for (int y = 0; y < orig.h; ++y) {
    for (int x = 0; x < orig.w; ++x) {
      const Rgba& c = orig.at(x, y);
      if (x < 2 || !ButtonPixel(c, bg)) continue;  // columns 0-1: the help bar's divider, not the button
      body.push_back({Lum(c), c});
      bx0 = std::min(bx0, x), by0 = std::min(by0, y), bx1 = std::max(bx1, x), by1 = std::max(by1, y);
    }
  }
  if (body.size() < 20) return im;
  std::sort(body.begin(), body.end(), [](auto& a, auto& b) { return a.first < b.first; });
  const Rgba median = body[body.size() / 2].second;
  const bool dark_button = Lum(median) < 0.5f;
  // The letter: the far end from the body (light letters on dark buttons, dark on light ones).
  Rgba letter = dark_button ? body[body.size() * 97 / 100].second : body[body.size() * 3 / 100].second;
  letter.a = 1.f;
  Rgba fill = median;
  fill.a = 1.f;
  Rgba edge = dark_button ? Mix(fill, {1, 1, 1, 1}, 0.25f) : Mix(fill, {0, 0, 0, 1}, 0.3f);
  // Clear the button and its glow (the rest kept: the in-race pictures' divider line in column 0), then a rounded
  // rectangle as tall as it was and as wide as the label needs.
  {
    const int pad = int(std::lround((by1 - by0 + 1) * 0.3f));
    for (int y = std::max(0, by0 - pad); y <= std::min(im.h - 1, by1 + pad); ++y)
      for (int x = std::max(2, bx0 - pad); x <= std::min(im.w - 1, bx1 + pad); ++x) im.at(x, y) = bg;
  }
  const float button_h = float(by1 + 1 - by0);
  const bool arrows = button >= Button::kDpad;
  const bool word = label.size() > 1 && !arrows;
  // Centred on the text's height: the menu and title pictures (opaque background, 40 x 30) have the button 2 px
  // (of its 26 rows) above the centre of the text beside it (title: button rows 487-512, "PRESS" 496-507; help
  // bar: 657-682, "SELECT" 666-677, wtour169b / sw_menus2); a round button hides it, a flat key cap looked raised
  // (owner, 2026-12-19). The in-race pictures (transparent) are centred on their text already (665-679 / 667-677).
  // A word's cap is a little lower than the button, as a key beside the letters.
  const float centre_y = (by0 + by1 + 1) * 0.5f + (bg.a > 0.9f ? button_h * 0.077f : 0.f);
  const float h = word ? button_h * 0.8f : button_h;
  const float top = centre_y - h * 0.5f, bottom = centre_y + h * 0.5f;
  const float text_px = word ? h * 0.58f : h * 0.66f;
  float want = h;  // a square key for one letter or arrows
  if (word) {
    Font& font = TheFont();
    if (font.ok) {
      const float scale = stbtt_ScaleForPixelHeight(&font.info, text_px);
      float wd = 0;
      for (char c : label) {
        int adv = 0, lsb = 0;
        stbtt_GetCodepointHMetrics(&font.info, c, &adv, &lsb);
        wd += adv * scale;
      }
      want = std::max(h, wd + h * 0.45f);
    }
  }
  // Never wider than the picture less an even margin: the game sets the words right against the picture's edges
  // ("PRESS [A] TO START": the 40 px picture fills the 38 px gap), so a cap the full width touched them
  // (owner's title screenshot). The label shrinks to fit (DrawText).
  const float margin = std::round(im.w * 0.14f);
  const float wdt = std::min(want, float(im.w) - 2.f * margin);
  // Even space on both sides: the title's gap ("PRESS" ends at picture column 4, "TO" starts at 42; tc_16x9) is
  // centred 3 px right of the picture's centre (the game's own button sat 2 px from "PRESS", 8 px from "TO"). The
  // help bars' words follow the picture, which has room to spare on its left. Transparent (in-race) pictures: centred.
  const float centre_x = im.w * 0.5f + (bg.a > 0.9f ? 3.f : 0.f);
  const float left = std::max(0.f, centre_x - wdt * 0.5f), right = std::min(float(im.w), left + wdt);
  const float radius = h * 0.22f;
  auto sdf = [&](float x, float y) {  // signed distance to the rounded rectangle (negative inside)
    const float cx = (left + right) * 0.5f, cy = (top + bottom) * 0.5f;
    const float hx = (right - left) * 0.5f - radius, hy = h * 0.5f - radius;
    const float qx = std::abs(x - cx) - hx, qy = std::abs(y - cy) - hy;
    const float ox = std::max(qx, 0.f), oy = std::max(qy, 0.f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.f) - radius;
  };
  for (int y = 0; y < im.h; ++y) {
    for (int x = 0; x < im.w; ++x) {
      const float d = sdf(x + 0.5f, y + 0.5f);
      const float cover = std::clamp(0.5f - d, 0.f, 1.f);
      if (cover <= 0) continue;
      // A little lighter at the top, as the game's buttons.
      const float t = (y + 0.5f - top) / h;
      Rgba c = Mix(fill, dark_button ? Mix(fill, {0, 0, 0, 1}, 0.25f) : Mix(fill, {0, 0, 0, 1}, 0.12f), t);
      const float e = std::clamp(1.5f - std::abs(d + 0.75f) * 1.2f, 0.f, 1.f);  // the 1 px edge
      c = Mix(c, edge, e * 0.9f);
      im.at(x, y) = Mix(bg, c, cover);
    }
  }
  const float cy = (top + bottom) * 0.5f;
  if (arrows) {
    const float s = h * 0.26f, d = h * 0.24f, cx = (left + right) * 0.5f;
    if (button == Button::kDpad || button == Button::kDpadUpDown) {
      DrawArrow(im, cx, cy - d, s, 0, letter);
      DrawArrow(im, cx, cy + d, s, 1, letter);
    }
    if (button == Button::kDpad || button == Button::kDpadLeftRight || button == Button::kDpadLeft) {
      DrawArrow(im, cx - d, cy, s, 2, letter);
    }
    if (button == Button::kDpad || button == Button::kDpadLeftRight || button == Button::kDpadRight) {
      DrawArrow(im, cx + d, cy, s, 3, letter);
    }
  } else {
    DrawText(im, label, text_px, left + h * 0.15f, right - h * 0.15f, top, bottom, letter, false);
  }
  return im;
}

// A page-tab hint with new letters in the letters' columns.
Image MakeTab(const Image& orig, const std::string& label, int x0, int x1) {
  Image im = orig;
  Rgba color{};
  float best = 0;
  for (int y = 0; y < im.h; ++y) {
    for (int x = x0; x < std::min(x1, im.w); ++x) {
      if (im.at(x, y).a > best) best = im.at(x, y).a, color = im.at(x, y);
      im.at(x, y).a = 0;
    }
  }
  if (best <= 0) return orig;
  DrawText(im, label, float(im.h) * 0.95f, float(x0), float(std::min(x1, im.w)), 0, float(im.h), color, true);
  return im;
}

// ---- The labels ----
std::string FirstKey(const std::string& bind, const char* fallback) {
  std::string l = rex::input::KeyLabel(bind);
  if (l.empty()) return fallback;
  if (l == "Escape") return "Esc";
  if (l == "Return") return "Enter";
  if (l == "Backspace") return "Bksp";
  return l;
}
std::string Label(Button b) {
  const bool menus = REXCVAR_GET(forza3_keyboard_menus);
  switch (b) {
    case Button::kA: return menus ? "Enter" : FirstKey(REXCVAR_GET(keybind_a), "A");
    case Button::kB: return menus ? "Esc" : FirstKey(REXCVAR_GET(keybind_b), "B");
    case Button::kX: return menus ? "F" : FirstKey(REXCVAR_GET(keybind_x), "X");
    case Button::kY: return FirstKey(REXCVAR_GET(keybind_y), "Y");
    case Button::kBack: return FirstKey(REXCVAR_GET(keybind_back), "Back");
    case Button::kStart: {
      // Escape, the driving layout's START, goes back in the menus: never shown for START there.
      const std::string_view key = forza3::MenuStartKey();
      return !menus ? FirstKey(REXCVAR_GET(keybind_start), "Start") : key.empty() ? "Start" : std::string(key);
    }
    case Button::kLB: return menus ? "Q" : FirstKey(REXCVAR_GET(keybind_left_shoulder), "LB");
    case Button::kRB: return menus ? "E" : FirstKey(REXCVAR_GET(keybind_right_shoulder), "RB");
    default: return "";
  }
}

// What a PlayStation / Nintendo pad shows for a button (kNone: the game's own picture).
struct PadLabel {
  Mark mark = Mark::kNone;
  std::string text;
};
PadLabel PlayStationLabel(Button b) {
  switch (b) {
    case Button::kA: return {Mark::kCross, ""};
    case Button::kB: return {Mark::kCircle, ""};
    case Button::kX: return {Mark::kSquare, ""};
    case Button::kY: return {Mark::kTriangle, ""};
    case Button::kBack: return {Mark::kCreate, ""};
    case Button::kStart: return {Mark::kOptions, ""};
    case Button::kLB: return {Mark::kText, "L1"};
    case Button::kRB: return {Mark::kText, "R1"};
    default: return {};
  }
}
PadLabel NintendoLabel(Button b) {
  // By position (the SDK's default): the game's A is the bottom button, which Nintendo labels B.
  const bool by_label = rex::cvar::Query<bool>("hid_nintendo_button_labels");
  switch (b) {
    case Button::kA: return by_label ? PadLabel{} : PadLabel{Mark::kText, "B"};
    case Button::kB: return by_label ? PadLabel{} : PadLabel{Mark::kText, "A"};
    case Button::kX: return by_label ? PadLabel{} : PadLabel{Mark::kText, "Y"};
    case Button::kY: return by_label ? PadLabel{} : PadLabel{Mark::kText, "X"};
    case Button::kBack: return {Mark::kMinus, ""};
    case Button::kStart: return {Mark::kPlus, ""};
    case Button::kLB: return {Mark::kText, "L"};
    case Button::kRB: return {Mark::kText, "R"};
    default: return {};
  }
}
// The picture for a pad family: empty = the game's own.
std::vector<uint8_t> PadPicture(const std::vector<uint8_t>& file, const PromptTexture& t, const PadLabel& l) {
  if (l.mark == Mark::kNone) return {};
  Image im;
  if (!Decode(file, im)) return {};
  if (t.style == Style::kTab) return Encode(file, MakeTab(im, l.text.empty() ? "" : l.text, t.text_x0, t.text_x1));
  return Encode(file, Relabel(im, l.mark, l.text));
}

// ---- In memory ----
struct Slot {
  std::vector<uint8_t> file;      // the player's picture (header + texels)
  std::vector<uint8_t> original;  // its texels
  std::vector<uint8_t> keys;      // the key cap's texels
  std::vector<uint8_t> ps, nin;   // PlayStation / Nintendo texels (empty: the game's own picture)
  bool nin_by_label = false;      // hid_nintendo_button_labels when `nin` was drawn
  std::string label;
  size_t probe = 0;               // offset of 16 bytes that tell this picture from others
  std::vector<uint32_t> found;    // physical addresses where it is loaded
};

std::once_flag g_once;

size_t ProbeOffset(const std::vector<uint8_t>& t) {
  // The 16 bytes (on a 16-byte boundary) with the most different byte values.
  size_t best = 0;
  int best_n = -1;
  for (size_t o = 0; o + 16 <= t.size() && o < 4096; o += 16) {
    std::array<bool, 256> seen{};
    int n = 0;
    for (size_t i = 0; i < 16; ++i) n += !seen[t[o + i]], seen[t[o + i]] = true;
    if (n > best_n) best_n = n, best = o;
  }
  return best;
}

// Writes `data` at physical address `a` through the console's address view the game allocated it in (the
// views alias the same memory; a write through one that isn't allocated there faults). The GPU watches its
// textures' pages through these views, so it reloads the picture. False if no view holds it.
bool WriteGuest(rex::memory::Memory* memory, uint32_t a, const std::vector<uint8_t>& data) {
  for (uint32_t view : {0xA0000000u, 0xC0000000u, 0xE0000000u}) {
    const uint32_t v = view | a;
    auto* heap = memory->LookupHeap(v);
    if (!heap) continue;
    bool ok = true;
    for (uint32_t page = v & ~4095u; page < v + data.size(); page += 4096) {
      rex::memory::HeapAllocationInfo info{};
      if (!heap->QueryRegionInfo(page, &info) || !(info.state & rex::memory::kMemoryAllocationCommit) ||
          !(info.protect & rex::memory::kMemoryProtectWrite)) {
        ok = false;
        break;
      }
    }
    if (!ok) continue;
    std::memcpy(memory->TranslateVirtual(v), data.data(), data.size());
    return true;
  }
  return false;
}

// Whether memory at p holds one of the slot's pictures (`probe` bytes first, then all of it).
bool Holds(const uint8_t* p, const Slot& s, const std::vector<uint8_t>& t) {
  return !t.empty() && std::memcmp(p + s.probe, t.data() + s.probe, 16) == 0 && std::memcmp(p, t.data(), t.size()) == 0;
}
bool HoldsAny(const uint8_t* p, const Slot& s) {
  return Holds(p, s, s.original) || Holds(p, s, s.keys) || Holds(p, s, s.ps) || Holds(p, s, s.nin);
}

// Whether physical [a, a + n) may be read. Linux: pages the game hasn't allocated, or has freed, are PROT_NONE in
// the host and reading them faults (dk_cold1, the first native Deck run); Windows keeps the whole physical view
// readable. The physical heap's page table follows every allocation, protection change and free of the views.
bool Readable(rex::memory::VirtualHeap* heap, uint32_t a, size_t n) {
  return n && heap->QueryRangeAccess(a, a + uint32_t(n) - 1) != rex::memory::PageAccess::kNoAccess;
}

void Loop(rex::Runtime* runtime) {
  auto* memory = runtime->memory();
  std::vector<Slot> slots(kCount);
  size_t loaded = 0;
  for (size_t i = 0; i < kCount; ++i) {
    Slot& s = slots[i];
    Image im;
    if (!ReadGameZipEntry(runtime, kTexturesZip, kTextures[i].entry, s.file) || !Decode(s.file, im)) {
      REXLOG_WARN("forza3: keyboard prompts: {} not read", kTextures[i].entry);
      s.file.clear();
      continue;
    }
    s.original.assign(s.file.begin() + kHeaderSize, s.file.end());
    s.probe = ProbeOffset(s.original);
    s.ps = PadPicture(s.file, kTextures[i], PlayStationLabel(kTextures[i].button));
    ++loaded;
  }
  REXLOG_INFO("forza3: keyboard prompts: {} of {} button pictures read", loaded, kCount);
  if (!loaded || !TheFont().ok) return;
  uint8_t* const phys = memory->physical_membase();
  rex::memory::VirtualHeap* const phys_heap = memory->GetPhysicalHeap();
  size_t max_size = 0;
  for (const Slot& s : slots) max_size = std::max(max_size, s.original.size());
  // Looking through memory costs 25-135 ms of one host thread (kpn19a), and some pictures are never loaded at
  // all, so it backs off: 2 s, then twice as long after each look that found nothing new, up to 8 s; back to
  // 2 s when a known picture moves or another family's pictures are wanted.
  int64_t last_scan = 0, interval_ms = 2000;
  size_t last_hits = 0;
  int was_kind = -1;
  bool first_pass = true;
  while (true) {
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    // Which pictures: 0 the game's, 1 keys, 2 PlayStation, 3 Nintendo.
    const rex::input::InputFamily family = rex::input::PromptFamily();
    int kind = 0;
    if (family == rex::input::InputFamily::kKeyboardMouse && REXCVAR_GET(forza3_key_prompts)) kind = 1;
    if (family == rex::input::InputFamily::kPlayStation && REXCVAR_GET(forza3_pad_prompts)) kind = 2;
    if (family == rex::input::InputFamily::kNintendo && REXCVAR_GET(forza3_pad_prompts)) kind = 3;
    if (kind != was_kind) {
      interval_ms = 2000;
      last_scan = 0;
      if (REXCVAR_GET(forza3_debug_log_prompts)) REXLOG_INFO("prompts: pictures for {}", rex::input::InputFamilyName(family));
    }
    was_kind = kind;
    // New labels (a key rebound, Nintendo's label setting): put the originals back first, then redraw.
    const bool nin_by_label = rex::cvar::Query<bool>("hid_nintendo_button_labels");
    for (size_t i = 0; i < kCount; ++i) {
      Slot& s = slots[i];
      if (s.file.empty()) continue;
      const PromptTexture& t = kTextures[i];
      if (first_pass || s.nin_by_label != nin_by_label) {
        for (uint32_t a : s.found)
          if (Readable(phys_heap, a, s.original.size()) && Holds(phys + a, s, s.nin)) WriteGuest(memory, a, s.original);
        s.nin = PadPicture(s.file, t, NintendoLabel(t.button));
        s.nin_by_label = nin_by_label;
      }
      const std::string label = Label(t.button);
      if (!s.keys.empty() && label == s.label) continue;
      for (uint32_t a : s.found)
        if (Readable(phys_heap, a, s.original.size()) && Holds(phys + a, s, s.keys)) WriteGuest(memory, a, s.original);
      Image im;
      Decode(s.file, im);
      const Image cap = t.style == Style::kTab ? MakeTab(im, label, t.text_x0, t.text_x1) : MakeCap(im, label, t.button);
      s.keys = Encode(s.file, cap);
      s.label = label;
      if (const std::string dir = REXCVAR_GET(forza3_debug_prompts_dump); !dir.empty()) {
        std::string name = t.entry;
        std::replace(name.begin(), name.end(), '/', '_');
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::u8path(dir), ec);
        const std::pair<const char*, const std::vector<uint8_t>*> outs[] = {{"", &s.keys}, {"ps_", &s.ps}, {"nin_", &s.nin}};
        for (const auto& [prefix, texels] : outs) {
          if (texels->empty()) continue;
          if (FILE* f = fopen((dir + "/" + prefix + name).c_str(), "wb")) {
            fwrite(s.file.data(), 1, kHeaderSize, f);
            fwrite(texels->data(), 1, texels->size(), f);
            fclose(f);
          }
        }
      }
      if (REXCVAR_GET(forza3_debug_log_prompts)) REXLOG_INFO("prompts: {} = '{}'", t.entry, label);
    }
    first_pass = false;
    // Where the pictures are: the known places still hold them, else look again (see interval_ms).
    bool missing = false, moved = false;
    for (Slot& s : slots) {
      if (s.file.empty()) continue;
      moved |= std::erase_if(s.found, [&](uint32_t a) {
                 return !Readable(phys_heap, a, s.original.size()) || !HoldsAny(phys + a, s);
               }) != 0;
      missing |= s.found.empty();
    }
    const int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::steady_clock::now().time_since_epoch()).count();
    if (moved) interval_ms = 2000;
    if (kind != 0 && missing && now - last_scan > interval_ms) {
      last_scan = now;
      const auto scan_start = std::chrono::steady_clock::now();
      for (Slot& s : slots) s.found.clear();
      size_t hits = 0;
      constexpr uint32_t kEnd = 0x1FFF0000u, kPage = 4096;
      // Unreadable pages before each page of the current 16 MB (and the largest picture past it): read again
      // every 16 MB, so a page freed during the look is seen within a few ms.
      std::vector<uint32_t> bad_before;
      uint32_t window = 0;
      const auto readable = [&](uint32_t from, size_t n) {
        const size_t i0 = (from - window) / kPage, i1 = (from + n - 1 - window) / kPage + 1;
        return i1 < bad_before.size() && bad_before[i1] == bad_before[i0];
      };
      for (uint32_t a = 0; a < kEnd; a += kPage) {
        if ((a & 0xFFFFFF) == 0) {
          if (a) std::this_thread::yield();  // every 16 MB: let the game's threads run
          window = a;
          const uint64_t end = std::min<uint64_t>(kEnd, uint64_t(a) + 0x1000000u + max_size + kPage);
          bad_before.assign(1, 0);
          for (uint64_t q = a; q < end; q += kPage)
            bad_before.push_back(bad_before.back() + !Readable(phys_heap, uint32_t(q), kPage));
        }
        if (!readable(a, 1)) continue;
        const uint8_t* p = phys + a;
        for (Slot& s : slots) {
          if (s.file.empty() || a + s.original.size() > kEnd || !readable(a, s.original.size())) continue;
          if (HoldsAny(p, s)) {
            s.found.push_back(a);
            ++hits;
          }
        }
      }
      interval_ms = hits > last_hits ? 2000 : std::min<int64_t>(interval_ms * 2, 8000);
      last_hits = hits;
      if (REXCVAR_GET(forza3_debug_log_prompts)) {
        REXLOG_INFO("prompts: looked through memory: {} pictures ({} us, next in {} ms)", hits,
                    std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() -
                                                                          scan_start).count(),
                    interval_ms);
      }
    }
    // Show the wanted pictures (through the console's address view, so the GPU sees the change).
    size_t changed = 0;
    for (Slot& s : slots) {
      const std::vector<uint8_t>* to = &s.original;
      if (kind == 1 && !s.keys.empty()) to = &s.keys;
      if (kind == 2 && !s.ps.empty()) to = &s.ps;
      if (kind == 3 && !s.nin.empty()) to = &s.nin;
      for (uint32_t a : s.found) {
        if (!Readable(phys_heap, a, to->size()) || std::memcmp(phys + a, to->data(), to->size()) == 0 ||
            !HoldsAny(phys + a, s))
          continue;
        if (WriteGuest(memory, a, *to)) {
          ++changed;
        } else if (REXCVAR_GET(forza3_debug_log_prompts)) {
          REXLOG_INFO("prompts: {:08X} is in no writable view", a);
        }
      }
    }
    if (changed && REXCVAR_GET(forza3_debug_log_prompts)) {
      REXLOG_INFO("prompts: {} pictures -> {}", changed, kind == 0 ? "buttons" : kind == 1 ? "keys" : kind == 2 ? "playstation" : "nintendo");
    }
  }
}

}  // namespace

void StartKeyPrompts(rex::Runtime* runtime) {
  if (!runtime || !runtime->memory()) return;
  std::call_once(g_once, [runtime] { std::thread(Loop, runtime).detach(); });
}

}  // namespace forza3
