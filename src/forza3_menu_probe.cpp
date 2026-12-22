// forza3 - testing: what the game's menu lists hold, to point at menu rows with the mouse.
//
// With forza3_debug_menu_probe on, the menu-row controls (CMenuListItemCtrl, vtable 82031D84) and the
// scrolling lists (CAnimatedScrollingListCtrl, 8202F4AC) and menus (CMenuCtrl, 820320DC) are noted from their virtual calls; every 2 s the log
// gets how often each virtual ran and, per object seen, its two node floats (control vt+44 / vt+48) and its
// first words, to tell which field is the focus and where each row sits. Off by default; tests only.

#include <chrono>
#include <cstring>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/func.h>
#include <rex/runtime.h>

#include <rex/input/mnk/mnk_input_driver.h>

#include "generated/default/forza3_init.h"

REXCVAR_DEFINE_BOOL(forza3_debug_menu_probe, false, "Forza 3/Debug",
                    "Testing: log the game's menu rows and lists every 2 s (positions, fields)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_BOOL(forza3_debug_anark_mouse, false, "Forza 3/Debug",
                    "Testing: give the menus' runtime (Anark) the mouse pointer every frame, to see whether its "
                    "scenes answer it themselves")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);
REXCVAR_DEFINE_INT32(forza3_debug_anark_mouse_mode, 0, "Forza 3/Debug",
                     "Testing: the pointer's coordinates for forza3_debug_anark_mouse: 0 = pixels of 1280 x 720 "
                     "from the top left, 1 = from the centre with y up")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace {
constexpr uint32_t kItemVt = 0x82031D84, kListVt = 0x8202F4AC, kMenuVt = 0x820320DC;
std::mutex g_mutex;
std::map<uint32_t, int64_t> g_objects;  // object -> last seen (ms)
std::map<std::string, int> g_calls;
int64_t g_last_log = 0;
bool g_in_probe = false;

int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}
uint32_t Load(uint8_t* base, uint32_t a) { return __builtin_bswap32(*reinterpret_cast<uint32_t*>(base + a)); }

double CallFloat(PPCContext& ctx, uint8_t* base, uint32_t obj, uint32_t offset) {
  PPCContext c = ctx;
  c.r3.u64 = obj;
  c.r1.u64 = ((ctx.r1.u32 - 0x40) & ~0xFu) - 0x400;
  c.lr = 0;
  c.f1.f64 = 0;
  rex::runtime::ResolveIndirectFunction(Load(base, Load(base, obj) + offset))(c, base);
  return c.f1.f64;
}

// A control's node rectangle as the control base reads it (sub_8270F910): a handle (sub_823159C8) filled from
// the node at control+40 (sub_827136F0), then left (sub_826FD2D8), top (sub_826FD350) and the size
// (sub_826FD3C8: width, height), the handle dropped (sub_826FDBD8).
struct Rect {
  double left = 0, top = 0, w = 0, h = 0;
  uint32_t object = 0;  // the scene object the handle names (handle+4 -> +4), as sub_826FD2D8 reads it
};
Rect NodeRect(PPCContext& ctx, uint8_t* base, uint32_t control) {
  Rect r;
  const uint32_t tmp = ((ctx.r1.u32 - 0x40) & ~0xFu) - 0x100, wp = tmp + 0x40, hp = tmp + 0x44;
  PPCContext c = ctx;
  auto call = [&](PPCFunc* f, uint32_t a, uint32_t b = 0, uint32_t d = 0) {
    c.r3.u64 = a;
    c.r4.u64 = b;
    c.r5.u64 = d;
    c.r1.u64 = tmp - 0x400;
    c.lr = 0;
    f(c, base);
  };
  call(sub_823159C8, tmp);
  call(sub_827136F0, Load(base, control + 40), tmp);
  call(sub_826FD2D8, tmp);
  r.left = c.f1.f64;
  if (const uint32_t h4 = Load(base, tmp + 4)) r.object = Load(base, h4 + 4);
  call(sub_826FD350, tmp);
  r.top = c.f1.f64;
  *reinterpret_cast<uint32_t*>(base + wp) = 0;
  *reinterpret_cast<uint32_t*>(base + hp) = 0;
  call(sub_826FD3C8, tmp, wp, hp);
  auto f32 = [&](uint32_t a) {
    const uint32_t v = Load(base, a);
    float f;
    std::memcpy(&f, &v, 4);
    return double(f);
  };
  r.w = f32(wp);
  r.h = f32(hp);
  call(sub_826FDBD8, tmp);
  return r;
}

uint32_t CallU32(PPCContext& ctx, uint8_t* base, uint32_t obj, uint32_t offset) {
  PPCContext c = ctx;
  c.r3.u64 = obj;
  c.r1.u64 = ((ctx.r1.u32 - 0x40) & ~0xFu) - 0x400;
  c.lr = 0;
  rex::runtime::ResolveIndirectFunction(Load(base, Load(base, obj) + offset))(c, base);
  return c.r3.u32;
}

// The Anark player (sub_8272AEC8's result): its input block as getMousePosition (sub_8272B338) reads it,
// player vt+84 -> vt+64 -> vt+4, once every 2 s.
int64_t g_last_player_log = 0;
uint32_t g_anark_input = 0;  // the runtime's input object (vtable 8209F414)
int64_t g_last_feed = 0;

// The runtime's input object vt+8 (sub_8272F2E0): mouse x (f1), y (f2), r6 a flag byte (+165).
void FeedPointer(PPCContext& ctx, uint8_t* base) {
  if (!REXCVAR_GET(forza3_debug_anark_mouse) || !g_anark_input) return;
  const int64_t now = NowMs();
  if (now - g_last_feed < 8) return;
  g_last_feed = now;
  float px, py;
  if (!rex::input::mnk::PointerInWindow(&px, &py)) return;
  double x = px * 1280.0, y = py * 720.0;
  if (REXCVAR_GET(forza3_debug_anark_mouse_mode) == 1) x -= 640.0, y = 360.0 - y;
  PPCContext c = ctx;
  c.r3.u64 = g_anark_input;
  c.f1.f64 = x;
  c.f2.f64 = y;
  c.r6.u64 = 1;
  c.r1.u64 = ((ctx.r1.u32 - 0x40) & ~0xFu) - 0x400;
  c.lr = 0;
  rex::runtime::ResolveIndirectFunction(Load(base, Load(base, g_anark_input) + 8))(c, base);
}
void NotePlayer(PPCContext& ctx, uint8_t* base, uint32_t player) {
  if (!REXCVAR_GET(forza3_debug_menu_probe) || !player || g_in_probe) return;
  std::lock_guard lock(g_mutex);
  const int64_t now = NowMs();
  if (now - g_last_player_log < 2000) return;
  g_last_player_log = now;
  g_in_probe = true;
  const uint32_t a = CallU32(ctx, base, player, 84);
  const uint32_t b = a ? CallU32(ctx, base, a, 64) : 0;
  const uint32_t block = b ? CallU32(ctx, base, b, 4) : 0;
  if (b && Load(base, b) == 0x8209F414) g_anark_input = b;
  std::string words;
  for (uint32_t k = 0; block && k < 164; k += 4) words += fmt::format(" {:08X}", Load(base, block + k));
  REXLOG_INFO("[menu probe] anark player {:08X} (vt {:08X}) vt84 {:08X} (vt {:08X}) vt64 {:08X} (vt {:08X}) "
              "input {:08X}:{}",
              player, Load(base, player), a, a ? Load(base, a) : 0, b, b ? Load(base, b) : 0, block, words);
  g_in_probe = false;
}

void Note(PPCContext& ctx, uint8_t* base, const char* fn, uint32_t obj) {
  if (!g_in_probe) FeedPointer(ctx, base);
  if (!REXCVAR_GET(forza3_debug_menu_probe) || g_in_probe) return;
  const uint32_t vt = obj ? Load(base, obj) : 0;
  std::lock_guard lock(g_mutex);
  ++g_calls[fn];
  const int64_t now = NowMs();
  if (vt == kItemVt || vt == kListVt || vt == kMenuVt) g_objects[obj] = now;
  if (now - g_last_log < 2000) return;
  g_last_log = now;
  g_in_probe = true;
  std::string calls;
  for (const auto& [n, c] : g_calls) calls += fmt::format(" {}x{}", n, c);
  REXLOG_INFO("[menu probe] calls:{}", calls);
  g_calls.clear();
  for (auto it = g_objects.begin(); it != g_objects.end();) {
    const uint32_t o = it->first;
    const uint32_t cls = Load(base, o);
    // Only objects alive now: a page change frees some within the 100 ms (run mouse_c read one and stopped the game).
    if (now - it->second > 100 || (cls != kItemVt && cls != kListVt && cls != kMenuVt)) {
      it = g_objects.erase(it);
      continue;
    }
    const bool item = cls == kItemVt, menu = cls == kMenuVt;
    std::string words;
    for (uint32_t k = 4; k < (item ? 0x80u : menu ? 0x200u : 0x400u); k += 4)
      words += fmt::format(" {:08X}", Load(base, o + k));
    if (menu) {
      REXLOG_INFO("[menu probe] menu {:08X}:{}", o, words);
    } else if (item) {
      const double a = CallFloat(ctx, base, o, 44), b = CallFloat(ctx, base, o, 48);
      REXLOG_INFO("[menu probe] item {:08X} f44 {:.2f} f48 {:.2f}:{}", o, a, b, words);
    } else {
      REXLOG_INFO("[menu probe] list {:08X}:{}", o, words);
      // The rows: count +138, focus +140, their controls in the vector at +11C.
      const uint32_t count = Load(base, o + 0x138), begin = Load(base, o + 0x11C), end = Load(base, o + 0x120);
      std::string rows;
      for (uint32_t r = begin; r && r < end && r < begin + 4 * 32; r += 4) {
        const uint32_t row = Load(base, r);
        if (!row) continue;
        const Rect rr = NodeRect(ctx, base, row);
        if (r == begin + 4) {  // the second row's own words (a width for the hit test?)
          std::string rw;
          for (uint32_t k = 4; k < 0x110; k += 4) rw += fmt::format(" {:08X}", Load(base, row + k));
          REXLOG_INFO("[menu probe] row {:08X}:{}", row, rw);
        }
        rows += fmt::format(" [{:08X} {:.0f},{:.0f} {:.0f}x{:.0f}", row, rr.left, rr.top, rr.w, rr.h);
        if (rr.object) {  // the object's position (+172, +176) and its box (+188 min, +200 max), byte +9
          auto f = [&](uint32_t k) {
            const uint32_t v = Load(base, rr.object + k);
            float x;
            std::memcpy(&x, &v, 4);
            return x;
          };
          rows += fmt::format(" obj {:08X} on {} at {:.1f},{:.1f} box {:.1f},{:.1f},{:.1f}..{:.1f},{:.1f},{:.1f}",
                              rr.object, base[rr.object + 9], f(172), f(176), f(188), f(192), f(196), f(200),
                              f(204), f(208));
        }
        rows += "]";
      }
      const Rect lr = NodeRect(ctx, base, o);
      REXLOG_INFO("[menu probe] list {:08X} rows {} focus {} rect left {:.1f} top {:.1f} w {:.1f} h {:.1f}:{}", o,
                  count, int32_t(Load(base, o + 0x140)), lr.left, lr.top, lr.w, lr.h, rows);
    }
    ++it;
  }
  g_in_probe = false;
}
}  // namespace

namespace {
// Every list, picker, grid and spinner with the input focus, once per change: class, direction, counts, focus and
// each item's node point (menu units from the top left), to measure the layouts forza3_menu_mouse.cpp points at.
std::map<uint32_t, std::string> g_layouts;
void NoteLayout(PPCContext& ctx, uint8_t* base, uint32_t o) {
  if (!REXCVAR_GET(forza3_debug_menu_probe) || !o) return;
  std::lock_guard lock(g_mutex);
  const uint32_t vt = Load(base, o);
  auto word = [&](uint32_t k) { return int32_t(Load(base, o + k)); };
  std::string key = fmt::format("{:08X}", vt);
  const uint32_t end = vt == 0x820330D4 ? 0x1C0u : 0x184u;
  for (uint32_t k = 0x110; k < end; k += 4) key += fmt::format(" {:X}", Load(base, o + k));
  if (g_layouts[o] == key) return;
  if (g_layouts.size() > 200) g_layouts.clear();
  g_layouts[o] = key;
  std::string items;
  // The container's item vector is at +E0 of it: +11C with the container at +3C, +18C with it at +AC.
  const uint32_t at = vt == 0x820330D4 ? 0x18Cu : 0x11Cu;
  const uint32_t begin = Load(base, o + at), stop = Load(base, o + at + 4);
  NodeRect(ctx, base, o);  // the first read of a call is a fallback
  const Rect lr = NodeRect(ctx, base, o);
  for (uint32_t r = begin; r && r < stop && r < begin + 4 * 48; r += 4) {
    const uint32_t item = Load(base, r);
    if (item < 0x40000000u && item > 0x1000u) {
      const Rect rr = NodeRect(ctx, base, item);
      items += fmt::format(" [{:08X} {:.0f},{:.0f}]", Load(base, item), 640.0 + rr.left, 360.0 - rr.top);
    } else {
      items += fmt::format(" [{:08X}]", item);
    }
  }
  REXLOG_INFO("[menu layout] {:08X} class {:08X} slots {} first {} focus {} style {} fixed {} at {:.0f},{:.0f}:{}; words {}", o,
              vt, word(0x138), word(0x13C), word(0x140), word(0x154), word(0x150), 640.0 + lr.left, 360.0 - lr.top,
              items, key);
}
}  // namespace

namespace forza3 {
void MenuProbeNote(PPCContext& ctx, uint8_t* base, const char* fn, uint32_t obj) {
  Note(ctx, base, fn, obj);
  NoteLayout(ctx, base, obj);
}
void GridProbeNote(PPCContext& ctx, uint8_t* base, uint32_t grid) { NoteLayout(ctx, base, grid); }
}  // namespace forza3

#define FORZA3_PROBE(fn)                     \
  REX_HOOK_RAW(fn) {                         \
    const uint32_t obj = ctx.r3.u32;         \
    Note(ctx, base, #fn, obj);               \
    __imp__##fn(ctx, base);                  \
  }

FORZA3_PROBE(sub_82434B38)
FORZA3_PROBE(sub_82434710)
FORZA3_PROBE(sub_82434F60)
FORZA3_PROBE(sub_82434FE0)
FORZA3_PROBE(sub_82434758)
FORZA3_PROBE(sub_82434790)
FORZA3_PROBE(sub_82424858)
FORZA3_PROBE(sub_824230E0)
FORZA3_PROBE(sub_82421458)
FORZA3_PROBE(sub_82421D20)
FORZA3_PROBE(sub_82422318)
// sub_82423880 (the list's per-frame call) is hooked in forza3_menu_mouse.cpp, which calls MenuProbeNote.
FORZA3_PROBE(sub_82434F10)
FORZA3_PROBE(sub_82436660)
FORZA3_PROBE(sub_82435C50)
FORZA3_PROBE(sub_82434B88)
FORZA3_PROBE(sub_82434BC0)
FORZA3_PROBE(sub_82435CB8)
FORZA3_PROBE(sub_82435430)
FORZA3_PROBE(sub_82434BF8)

// The spinner's input call (vt+28, as sub_82423880 is the list's; the grid's is hooked in forza3_menu_mouse.cpp too).
REX_HOOK_RAW(sub_8243CDE0) {
  NoteLayout(ctx, base, ctx.r3.u32);
  __imp__sub_8243CDE0(ctx, base);
}

REX_HOOK_RAW(sub_8272AEC8) {
  __imp__sub_8272AEC8(ctx, base);
  const uint32_t player = ctx.r3.u32;
  NotePlayer(ctx, base, player);
  ctx.r3.u64 = player;
}
