// forza3 - testing: what the game's menu lists hold, to point at menu rows with the mouse.
//
// With forza3_debug_menu_probe on, the menu-row controls (CMenuListItemCtrl, vtable 82031D84) and the
// scrolling lists (CAnimatedScrollingListCtrl, 8202F4AC) are noted from their virtual calls; every 2 s the log
// gets how often each virtual ran and, per object seen, its two node floats (control vt+44 / vt+48) and its
// first words, to tell which field is the focus and where each row sits. Off by default; tests only.

#include <chrono>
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
constexpr uint32_t kItemVt = 0x82031D84, kListVt = 0x8202F4AC;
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
  if (vt == kItemVt || vt == kListVt) g_objects[obj] = now;
  if (now - g_last_log < 2000) return;
  g_last_log = now;
  g_in_probe = true;
  std::string calls;
  for (const auto& [n, c] : g_calls) calls += fmt::format(" {}x{}", n, c);
  REXLOG_INFO("[menu probe] calls:{}", calls);
  g_calls.clear();
  for (auto it = g_objects.begin(); it != g_objects.end();) {
    if (now - it->second > 2000) {
      it = g_objects.erase(it);
      continue;
    }
    const uint32_t o = it->first;
    const bool item = Load(base, o) == kItemVt;
    std::string words;
    for (uint32_t k = 4; k < (item ? 0x80u : 0x140u); k += 4) words += fmt::format(" {:08X}", Load(base, o + k));
    if (item) {
      const double a = CallFloat(ctx, base, o, 44), b = CallFloat(ctx, base, o, 48);
      REXLOG_INFO("[menu probe] item {:08X} f44 {:.2f} f48 {:.2f}:{}", o, a, b, words);
    } else {
      REXLOG_INFO("[menu probe] list {:08X}:{}", o, words);
    }
    ++it;
  }
  g_in_probe = false;
}
}  // namespace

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
FORZA3_PROBE(sub_82423880)

REX_HOOK_RAW(sub_8272AEC8) {
  __imp__sub_8272AEC8(ctx, base);
  const uint32_t player = ctx.r3.u32;
  NotePlayer(ctx, base, player);
  ctx.r3.u64 = player;
}
