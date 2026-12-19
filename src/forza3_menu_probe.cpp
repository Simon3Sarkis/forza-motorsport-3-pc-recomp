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

#include "generated/default/forza3_init.h"

REXCVAR_DEFINE_BOOL(forza3_debug_menu_probe, false, "Forza 3/Debug",
                    "Testing: log the game's menu rows and lists every 2 s (positions, fields)")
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

void Note(PPCContext& ctx, uint8_t* base, const char* fn, uint32_t obj) {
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
