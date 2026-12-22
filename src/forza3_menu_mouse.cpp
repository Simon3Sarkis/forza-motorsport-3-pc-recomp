// forza3 - pointing at menu rows with the mouse (switch forza3_mouse_rows, PC SETTINGS row).
//
// Every menu on the way to a race is a CAnimatedScrollingListCtrl (vtable 8202F4AC): upright rows (title, main menu,
// pre-race, pause, option pages) or sideways cells (makers, cars, colours, environments, tracks; style +154 = 0).
// It keeps its visible slots at +138, the first one's item at +13C, the focused item at +140 (-1 = no focus), the
// slot the focus is fixed to at +150 (-1 = none), one more slot before the first with +131, and its item controls
// in the vector at +11C. Each control's scene node (control+40) has a point (sub_8270F910: 1280 x 720 units from
// the centre, y up); the items' nodes are groups with no size of their own, so where the point sits in an item's
// box was measured per layout from the focus bar in snaps (ItemBox). The list's input call (vt+40, sub_82423880)
// runs every frame it has the focus and notes it here; forza3_keys.cpp moves the focus to the item under the
// pointer with the game's own d-pad presses, so scrolling, sounds and skipped rows stay the game's. NOTES.md, "Mouse".

#include "forza3_menu_mouse.h"

#include <algorithm>
#include <atomic>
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
constexpr uint32_t kTextItem = 0x820199E4, kSpinnerItem = 0x820330D4;
constexpr int kMaxItems = 32;

struct Item {
  int index = -1;  // in the whole list, as the list's focus
  double left = 0, top = 0, right = 0, bottom = 0;  // menu units, 1280 x 720 from the top left
};
struct FocusedList {
  uint32_t list = 0;
  int focus = -1, total = 0, count = 0;
  bool sideways = false, slides = false;
  Item items[kMaxItems];  // empty for a layout that isn't known
  double list_x = 0, list_y = 0, x0 = 0, y0 = 0;
  int64_t seen_ms = 0;
};
std::mutex g_mutex;
FocusedList g_list;

// Where an item's box lies around its node's point, from the focus bars in snaps (ml_free, mp7, pr1). False for a
// layout not measured: nothing there is pointed at.
bool ItemBox(uint32_t vt, bool sideways, double list_x, double x, double y, double pitch, Item* box) {
  if (sideways) {
    // Pictures (makers, cars, environments, tracks): the point is the cell's middle (cell 531..749 x 169..354 for
    // the point 640, 260). The colours: narrow cells side by side.
    const double half_h = pitch > 100.0 ? 92.0 : 24.0;
    *box = {box->index, x - pitch / 2.0, y - half_h, x + pitch / 2.0, y + half_h};
    return true;
  }
  if (vt == kTextItem && std::fabs(x - 86.0) < 3.0) {
    // Pause, pre-race (32 apart): 86..313. Main menu, season page (34 apart): 86..330.
    *box = {box->index, x, y, x + (pitch < 33.0 ? 228.0 : 245.0), y + pitch};
    return true;
  }
  if (vt == kTextItem && std::fabs(x - 472.0) < 3.0) {  // title menu: 472..799
    *box = {box->index, x, y, x + 328.0, y + pitch};
    return true;
  }
  if (std::fabs(list_x - 479.0) < 3.0) {
    // The option pages (PC SETTINGS, HUD, ...): the category text's right end at the row's middle (bar 86..806 x
    // 202..232 for the point 479, 216.5).
    *box = {box->index, x - 393.0, y - pitch / 2.0, x + 327.0, y + pitch / 2.0};
    return true;
  }
  if (vt == kSpinnerItem) {  // ASSISTS & DIFFICULTY: 143..863 x 209..239 for 536, 224 once it has opened (mouse_d)
    *box = {box->index, x - 393.0, y - pitch / 2.0, x + 327.0, y + pitch / 2.0};
    return true;
  }
  if (std::fabs(list_x - 606.0) < 3.0) {  // SELECT AN ACTION (MY CARS): 267..951 x 228..258 for 606 and y 242 (mcar1)
    *box = {box->index, list_x - 339.0, y - pitch / 2.0, list_x + 345.0, y + pitch / 2.0};
    return true;
  }
  return false;
}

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

void MenuUnits(float x, float y, float aspect, double* mx, double* my) {
  // The menus fill a 16:9 picture in the middle of the window (bars or the wide layer's sides around it).
  constexpr double k169 = 16.0 / 9.0;
  double ux = x, uy = y;
  if (aspect > k169 + 0.01) ux = (x - 0.5) * aspect / k169 + 0.5;
  if (aspect > 0 && aspect < k169 - 0.01) uy = (y - 0.5) * k169 / aspect + 0.5;
  *mx = ux * 1280.0;
  *my = uy * 720.0;
}

PointedItem MenuItemUnderPointer(float x, float y, float aspect) {
  PointedItem p;
  std::lock_guard lock(g_mutex);
  const FocusedList& l = g_list;
  if (!l.list || NowMs() - l.seen_ms > 150) return p;
  p.hit = PointedItem::Hit::kNoItem;
  p.focus = l.focus;
  p.sideways = l.sideways;
  p.slides = l.slides;
  double px, py;
  MenuUnits(x, y, aspect, &px, &py);
  for (int i = 0; l.focus >= 0 && i < l.count; ++i) {
    const Item& b = l.items[i];
    if (px >= b.left && px < b.right && py >= b.top && py < b.bottom) {
      p.hit = PointedItem::Hit::kItem;
      p.index = b.index;
      break;
    }
  }
  return p;
}

int MenuListFocus() {
  std::lock_guard lock(g_mutex);
  return g_list.list && NowMs() - g_list.seen_ms <= 150 ? g_list.focus : -1;
}
uint32_t MenuListId() {
  std::lock_guard lock(g_mutex);
  return g_list.list && NowMs() - g_list.seen_ms <= 150 ? g_list.list : 0;
}

std::atomic<int64_t> g_question_ms{-10000};
void NoteQuestionBox() { g_question_ms.store(NowMs(), std::memory_order_relaxed); }
bool QuestionBoxUp() { return NowMs() - g_question_ms.load(std::memory_order_relaxed) <= 150; }

std::string MenuListDescription() {
  FocusedList l;
  {
    std::lock_guard lock(g_mutex);
    l = g_list;
  }
  return fmt::format("list {:08X} at {:.0f} {:.0f}, {} of {} items known, focus {}, {}{}, first at {:.0f} {:.0f}, {} ms ago",
                     l.list, l.list_x, l.list_y, l.count, l.total, l.focus, l.sideways ? "sideways" : "upright",
                     l.slides ? ", sliding" : "", l.x0, l.y0, NowMs() - l.seen_ms);
}
}  // namespace forza3

namespace {
using namespace forza3;
// Notes the list that has the focus: its items' places and numbers. A list without a focus (just opening) or of a
// layout not known is noted without items: a click then does nothing.
void NoteList(PPCContext& ctx, uint8_t* base, uint32_t list) {
  if (!REXCVAR_GET(forza3_mouse_rows) || !list || Load(base, list) != kListVt) return;
  FocusedList l;
  l.list = list;
  l.focus = int32_t(Load(base, list + 0x140));
  l.sideways = Load(base, list + 0x154) == 0;
  l.slides = int32_t(Load(base, list + 0x150)) >= 0;  // the focus stays in place, the items move under it
  // The number of items, as the list asks its source (sub_824216D0).
  if (const uint32_t source = Load(base, list + 0x40)) {
    PPCContext c = ctx;
    c.r1.u64 = (ctx.r1.u32 - 0x100) & ~0xFu;
    c.r3.u64 = source;
    c.r4.u64 = Load(base, list + 0x44);
    c.lr = 0;
    rex::runtime::ResolveIndirectFunction(Load(base, Load(base, source) + 4))(c, base);
    l.total = c.r3.s32;
  }
  const int slots = int32_t(Load(base, list + 0x138));
  const int before = base[list + 0x131] ? 1 : 0;
  const int first = int32_t(Load(base, list + 0x13C)) - before;
  const uint32_t begin = Load(base, list + 0x11C), end = Load(base, list + 0x120);
  int nodes = begin && end > begin ? int(std::min<uint32_t>((end - begin) / 4, kMaxItems)) : 0;
  // An upright list keeps rows it doesn't show (PC SETTINGS: 12 for 7).
  if (!l.sideways) nodes = std::min(nodes, slots + before);
  if (l.focus >= 0 && slots > 0 && nodes > 0) {
    // The first node read of a call gives the reader's fallback (the getter's -1.0e29 or a NaN; mr3, pr1),
    // the next ones the real point: one read to start, thrown away.
    ReadNodeRect(ctx, base, list);
    const NodeRectangle lr = ReadNodeRect(ctx, base, list);
    double x[kMaxItems], y[kMaxItems];
    uint32_t vt[kMaxItems];
    int n = 0;
    for (; n < nodes; ++n) {
      const uint32_t item = Load(base, begin + 4 * n);
      if (!item) break;
      const NodeRectangle r = ReadNodeRect(ctx, base, item);
      if (!Valid(r.left) || !Valid(r.top)) break;
      vt[n] = Load(base, item);
      x[n] = 640.0 + r.left;
      y[n] = 360.0 - r.top;
    }
    // Slid off the screen (the colour picker does after 5 s, to show the car): no list, so a click brings it back.
    if (n && (y[0] > 720.0 || y[0] < 0.0)) return;
    if (n && Valid(lr.left)) {
      l.list_x = 640.0 + lr.left;
      l.list_y = 360.0 - lr.top;
      l.x0 = x[0];
      l.y0 = y[0];
      // The smallest step between neighbours (the assists page has a gap after its first row).
      double pitch = 0;
      for (int i = 1; i < n; ++i) {
        const double step = std::fabs(l.sideways ? x[i] - x[i - 1] : y[i] - y[i - 1]);
        if (step > 8.0 && (pitch == 0 || step < pitch)) pitch = step;
      }
      if (pitch == 0) pitch = l.sideways ? 220.0 : 34.0;
      for (int i = 0; i < n; ++i) {
        Item box;
        box.index = first + i;
        if (box.index < 0 || box.index >= l.total) continue;
        if (ItemBox(vt[i], l.sideways, l.list_x, x[i], y[i], pitch, &box)) l.items[l.count++] = box;
      }
    }
  }
  l.seen_ms = NowMs();
  std::lock_guard lock(g_mutex);
  g_list = l;
}
}  // namespace

// The list's input call, every frame while it has the focus (and the test probe's look at it).
REX_HOOK_RAW(sub_82423880) {
  const uint32_t list = ctx.r3.u32;
  MenuProbeNote(ctx, base, "sub_82423880", list);
  NoteList(ctx, base, list);
  __imp__sub_82423880(ctx, base);
}

// Screens that read their input themselves and move their list from there.
namespace {
void NoteScreenList(PPCContext& ctx, uint8_t* base, const char* fn, uint32_t list) {
  if (!list) return;
  MenuProbeNote(ctx, base, fn, list);
  NoteList(ctx, base, list);
}
// A nested menu (CMenuCtrl): the third of its columns (+60) is the current one, with its list at +17C.
void NoteMenuColumn(PPCContext& ctx, uint8_t* base, const char* fn, uint32_t menu) {
  if (!menu) return;
  const uint32_t begin = Load(base, menu + 0x60), end = Load(base, menu + 0x64);
  if (!begin || end < begin + 12) return;
  if (const uint32_t column = Load(base, begin + 8)) NoteScreenList(ctx, base, fn, Load(base, column + 0x17C));
}
}  // namespace

// The colour picker (CCarColorSelect).
REX_HOOK_RAW(sub_82348450) {
  NoteScreenList(ctx, base, "sub_82348450", Load(base, ctx.r3.u32 + 0x144));
  __imp__sub_82348450(ctx, base);
}
// The title menu (CSplash): one list for the menu, one for its submenus.
REX_HOOK_RAW(sub_823E0DF8) {
  const uint32_t screen = ctx.r3.u32;
  if (!base[screen + 713]) {
    const uint32_t list = Load(base, screen + (Load(base, screen + 352) == 0 ? 328 : 332));
    // At "press START" the list isn't up yet: a click goes on there.
    if (list && int32_t(Load(base, list + 0x140)) >= 0) NoteScreenList(ctx, base, "sub_823E0DF8", list);
  }
  __imp__sub_823E0DF8(ctx, base);
}
// The main menu (CMainMenu) and MY PROFILE (CMyProfile).
REX_HOOK_RAW(sub_82393168) {
  NoteMenuColumn(ctx, base, "sub_82393168", Load(base, ctx.r3.u32 + 348));
  __imp__sub_82393168(ctx, base);
}
REX_HOOK_RAW(sub_8239F6F8) {
  NoteMenuColumn(ctx, base, "sub_8239F6F8", Load(base, ctx.r3.u32 + 680));
  __imp__sub_8239F6F8(ctx, base);
}
