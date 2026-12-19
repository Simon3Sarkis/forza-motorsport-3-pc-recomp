// forza3 - pointing at menu rows with the mouse (switch forza3_mouse_rows, PC SETTINGS row).
//
// Forza's vertical menu lists (CAnimatedScrollingListCtrl, vtable 8202F4AC) keep their row count at +138, the
// focused row at +140 (-1 while the list isn't the focused one) and their rows (CButtonText controls) in the
// vector at +11C. Each control's scene node (control+40) has a point (the control base's vt+44 / vt+48 reader,
// sub_8270F910: 1280 x 720 units from the centre, y up); the rows' nodes are groups with no size of their own,
// so where the point sits in a row's box was measured per layout from the focus bar in snaps (LayoutOf). The
// list's per-frame call (vt+40, sub_82423880) notes the focused list and its rows' points here; forza3_keys.cpp
// moves the focus to the row under the pointer with the game's own d-pad presses, so scrolling, sounds and
// skipped rows stay the game's. Lists of another layout (the main menu's columns, other classes) are left to the
// keys and the click. NOTES.md, "Mouse".

#include "forza3_menu_mouse.h"

#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>

#include <fmt/format.h>
#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/func.h>
#include <rex/runtime.h>

#include "generated/default/forza3_init.h"

REXCVAR_DEFINE_BOOL(forza3_mouse_rows, true, "Forza 3",
                    "With keyboard controls on, pointing at a row of a menu list moves the focus there (the "
                    "game's own up / down); off = the mouse only clicks, scrolls and goes back")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace forza3 {
void MenuProbeNote(PPCContext& ctx, uint8_t* base, const char* fn, uint32_t obj);  // forza3_menu_probe.cpp

namespace {
constexpr uint32_t kListVt = 0x8202F4AC;
constexpr int kMaxRows = 24;

// The two row layouts measured (menu units, 1280 x 720 from the top left): where a row's node point sits in
// the row's box (its focus bar), told apart by the list node's own x.
enum class Layout { kUnknown, kPause, kOptions };
Layout LayoutOf(double list_x) {
  // The pause menu: the point is the row's top left corner (bar 86..313 x 269..299 for the point 86, 268; mp7).
  if (std::fabs(list_x - (640.0 - 554.0)) < 3.0) return Layout::kPause;
  // The option pages (PC SETTINGS, HUD, ...): the category text's right end at the row's middle (bar 86..806 x
  // 202..232 for the point 479, 216.5; pr1, mr4).
  if (std::fabs(list_x - (640.0 - 161.0)) < 3.0) return Layout::kOptions;
  return Layout::kUnknown;
}

struct FocusedList {
  uint32_t list = 0;
  int count = 0, focus = -1;
  Layout layout = Layout::kUnknown;
  double row_x[kMaxRows] = {}, row_y[kMaxRows] = {};  // each row's node point (menu units, top left)
  int64_t seen_ms = 0;
};
std::mutex g_mutex;
FocusedList g_list;

int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}
uint32_t Load(uint8_t* base, uint32_t a) { return __builtin_bswap32(*reinterpret_cast<uint32_t*>(base + a)); }
bool Valid(double v) { return v > -2000.0 && v < 2000.0; }
}  // namespace

NodeRectangle ReadNodeRect(PPCContext& ctx, uint8_t* base, uint32_t control) {
  // As the control base does (sub_8270F910): a handle (sub_823159C8) filled from the node at control+40
  // (sub_827136F0), then left (sub_826FD2D8), top (sub_826FD350), size (sub_826FD3C8), the handle dropped.
  NodeRectangle r;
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
  auto f32 = [&](uint32_t a) {
    const uint32_t v = Load(base, a);
    float f;
    std::memcpy(&f, &v, 4);
    return double(f);
  };
  call(sub_823159C8, tmp);
  call(sub_827136F0, Load(base, control + 40), tmp);
  call(sub_826FD2D8, tmp);
  r.left = c.f1.f64;
  call(sub_826FD350, tmp);
  r.top = c.f1.f64;
  std::memset(base + wp, 0, 8);
  call(sub_826FD3C8, tmp, wp, hp);
  r.w = f32(wp);
  r.h = f32(hp);
  call(sub_826FDBD8, tmp);
  return r;
}

bool MenuRowUnderPointer(float x, float y, float aspect, int* row, int* focus) {
  FocusedList l;
  {
    std::lock_guard lock(g_mutex);
    l = g_list;
  }
  if (!l.list || l.layout == Layout::kUnknown || NowMs() - l.seen_ms > 150 || l.count < 2) return false;
  // The menus fill a 16:9 picture in the middle of the window (bars or the wide layer's sides around it).
  constexpr double k169 = 16.0 / 9.0;
  double mx = x, my = y;
  if (aspect > k169 + 0.01) mx = (x - 0.5) * aspect / k169 + 0.5;
  if (aspect > 0 && aspect < k169 - 0.01) my = (y - 0.5) * k169 / aspect + 0.5;
  const double px = mx * 1280.0, py = my * 720.0;
  const double pitch = std::fabs(l.row_y[1] - l.row_y[0]);
  if (pitch < 10.0 || pitch > 80.0) return false;
  for (int r = 0; r < l.count; ++r) {
    double left, right, top;
    if (l.layout == Layout::kPause) {
      left = l.row_x[r];
      right = l.row_x[r] + 228.0;
      top = l.row_y[r];
    } else {
      left = l.row_x[r] - 393.0;
      right = l.row_x[r] + 327.0;
      top = l.row_y[r] - pitch / 2.0;
    }
    if (px >= left && px < right && py >= top && py < top + pitch) {
      *row = r;
      *focus = l.focus;
      return true;
    }
  }
  return false;
}

int MenuListFocus() {
  std::lock_guard lock(g_mutex);
  return g_list.list && NowMs() - g_list.seen_ms <= 150 ? g_list.focus : -1;
}
uint32_t MenuListId() {
  std::lock_guard lock(g_mutex);
  return g_list.list && NowMs() - g_list.seen_ms <= 150 ? g_list.list : 0;
}

std::string MenuListDescription() {
  FocusedList l;
  {
    std::lock_guard lock(g_mutex);
    l = g_list;
  }
  return fmt::format("list {:08X}, {} rows, focus {}, layout {}, row 0 at {:.0f} {:.0f}, row 1 at {:.0f} {:.0f}, {} ms ago",
                     l.list, l.count, l.focus, int(l.layout), l.row_x[0], l.row_y[0], l.row_x[1], l.row_y[1],
                     NowMs() - l.seen_ms);
}
}  // namespace forza3

// The list's per-frame call: note the focused list (and give the test probe its look).
REX_HOOK_RAW(sub_82423880) {
  using namespace forza3;
  const uint32_t list = ctx.r3.u32;
  MenuProbeNote(ctx, base, "sub_82423880", list);
  if (REXCVAR_GET(forza3_mouse_rows) && list && Load(base, list) == kListVt) {
    const int count = int32_t(Load(base, list + 0x138));
    const int focus = int32_t(Load(base, list + 0x140));
    const uint32_t begin = Load(base, list + 0x11C), end = Load(base, list + 0x120);
    FocusedList l;
    bool ok = focus >= 0 && count >= 2 && count <= kMaxRows && begin && end >= begin + 4 * uint32_t(count);
    if (ok) {
      // The first node read of a call gives the reader's fallback (the getter's -1.0e29 or a NaN; mr3, pr1),
      // the next ones the real point: one read to start, thrown away.
      ReadNodeRect(ctx, base, list);
      const NodeRectangle lr = ReadNodeRect(ctx, base, list);
      l.layout = Valid(lr.left) ? LayoutOf(640.0 + lr.left) : Layout::kUnknown;
      for (int r = 0; ok && r < count; ++r) {
        const uint32_t row = Load(base, begin + 4 * r);
        const NodeRectangle rr = row ? ReadNodeRect(ctx, base, row) : NodeRectangle{};
        ok = row && Valid(rr.left) && Valid(rr.top);
        l.row_x[r] = 640.0 + rr.left;
        l.row_y[r] = 360.0 - rr.top;
      }
    }
    std::lock_guard lock(g_mutex);
    if (ok) {
      l.list = list;
      l.count = count;
      l.focus = focus;
      l.seen_ms = NowMs();
      g_list = l;
    } else if (g_list.list == list) {
      g_list.list = 0;
    }
  }
  __imp__sub_82423880(ctx, base);
}
