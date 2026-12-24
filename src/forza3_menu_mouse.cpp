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
#include <chrono>
#include <cmath>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include <fmt/format.h>
#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/input/input.h>
#include <rex/logging.h>
#include <rex/ppc/func.h>
#include <rex/runtime.h>

#include "generated/default/forza3_init.h"

REXCVAR_DEFINE_INT32(forza3_debug_prompt_fault, 0, "Forza 3/Debug",
                     "Makes the places read for a question's prompts wrong, to see that a click then does nothing: 1 = one can't be "
                     "read, 2 = off the screen, 3 = over each other, 4 = not on one line, 5 = the same button twice, 6 = from right "
                     "to left, 7 = one missing");
REXCVAR_DEFINE_BOOL(forza3_mouse_rows, true, "Forza 3",
                    "With keyboard controls on, pointing at a row of a menu list moves the focus there (the "
                    "game's own up / down); off = the mouse only clicks, scrolls and goes back")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace forza3 {
void MenuProbeNote(PPCContext& ctx, uint8_t* base, const char* fn, uint32_t obj);  // forza3_menu_probe.cpp
void GridProbeNote(PPCContext& ctx, uint8_t* base, uint32_t grid);

namespace {
constexpr uint32_t kListVt = 0x8202F4AC;
constexpr uint32_t kTextItem = 0x820199E4, kSpinnerItem = 0x820330D4;
constexpr int kMaxItems = 32;
constexpr uint32_t kEventCell = 0x8201A37C;  // CEventGridItem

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
  uint32_t walk = 0;  // g_walks then
};
std::mutex g_mutex;
FocusedList g_list;

// The event list (CGridControl, vtable 820308DC): cells in lines of +120 (there: columns of 10, numbered downwards), the first one's
// item at +118, the focus at +110, the cells' controls in the vector at +28C. A cell's point is its middle; the groups of columns lie
// further apart, so each place is read. Guest thread, but for the copy under g_mutex.
struct Grid {
  uint32_t grid = 0;
  int focus = -1, total = 0;
  double half_w = 0, half_h = 0;
  std::vector<Item> items;
  int64_t seen_ms = 0, read_ms = 0;
  uint32_t walk = 0;
};
Grid g_grid;
uint32_t g_go_grid = 0;  // RequestFocus
int g_go_item = -1;
uint32_t g_walks = 0;  // the scenes' frames so far
uint32_t g_notes = 0;  // of lists and grids

// A question's prompts: the help bar's (below).
struct Prompt {
  double left = 0, top = 0, right = 0, bottom = 0;
  uint16_t button = 0;
};
struct Question {
  bool up = false;
  uint32_t scene = 0;
  int64_t since_ms = 0;  // the first time it was up,
  int frames = 0;        // and the walks since
  std::vector<Prompt> prompts;
  const char* problem = "";  // why there are none
};
Question g_question;    // what the last walk over the scenes ended with
Question g_next;        // the walk going on; guest thread only
uint32_t g_question_serial = 0;
constexpr int64_t kNewQuestionMs = 500;
constexpr int kNewQuestionFrames = 6;
// The help bars of question boxes, by scene: the scene's vtable, the bar and the bar's vtable. Memory is used again after a
// scene is gone, so all three must still be as noted.
struct Bar {
  uint32_t scene_vt = 0, bar = 0, bar_vt = 0;
};
std::map<uint32_t, Bar> g_bars;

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
  if (std::fabs(list_x - 708.0) < 3.0) {  // CAR LIST (MY CARS, X): 170..1051 x 282..312 for 725, 296 once it has opened (clist1)
    *box = {box->index, x - 555.0, y - pitch / 2.0, x + 326.0, y + pitch / 2.0};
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

namespace {
// Whether a list or grid has gone (under g_mutex). Not by time alone: in a stall nothing is noted, and a click then found "no list
// here", which means A.
template <typename T>
bool Gone(const T& l) {
  return NowMs() - l.seen_ms > 150 && g_walks - l.walk >= 2;
}
}  // namespace

PointedItem MenuItemUnderPointer(float x, float y, float aspect) {
  PointedItem p;
  std::lock_guard lock(g_mutex);
  if (g_grid.grid && !Gone(g_grid)) {
    p.hit = PointedItem::Hit::kNoItem;
    if (NowMs() - g_grid.seen_ms > 150) return p;  // a stall
    p.focus = g_grid.focus;
    p.direct = true;
    double gx, gy;
    MenuUnits(x, y, aspect, &gx, &gy);
    for (const Item& b : g_grid.items) {
      if (gx >= b.left && gx < b.right && gy >= b.top && gy < b.bottom) {
        p.hit = PointedItem::Hit::kItem;
        p.index = b.index;
        break;
      }
    }
    return p;
  }
  const FocusedList& l = g_list;
  if (!l.list || Gone(l)) return p;
  p.hit = PointedItem::Hit::kNoItem;
  if (NowMs() - l.seen_ms > 150) return p;  // a stall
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
  if (g_grid.grid && !Gone(g_grid)) return g_grid.focus;
  return g_list.list && !Gone(g_list) ? g_list.focus : -1;
}
uint32_t MenuListId() {
  std::lock_guard lock(g_mutex);
  if (g_grid.grid && !Gone(g_grid)) return g_grid.grid;
  return g_list.list && !Gone(g_list) ? g_list.list : 0;
}
uint32_t MenuListNotes() {
  std::lock_guard lock(g_mutex);
  return g_notes;
}

void RequestFocus(uint32_t list, int item) {
  std::lock_guard lock(g_mutex);
  g_go_grid = list;
  g_go_item = item;
}

// A wrong place could turn a click into the wrong answer, YES at worst. So all of them must be read and look like a line of prompts
// (ProblemWith), or there are none and a click does nothing; `problem` says why.
static const char* ProblemWith(const std::vector<Prompt>& prompts) {
  unsigned seen = 0;
  for (size_t i = 0; i < prompts.size(); ++i) {
    const Prompt& p = prompts[i];
    if (!(p.left >= 0.0 && p.right <= 1280.0 && p.top >= 0.0 && p.bottom <= 720.0)) return "off the screen";
    if (seen & p.button) return "a button twice";
    seen |= p.button;
    if (i == 0) continue;
    if (std::fabs(p.top - prompts[i - 1].top) > 2.0) return "not on one line";
    if (p.left < prompts[i - 1].right) return "over each other";
  }
  return prompts.empty() ? "no prompts" : nullptr;
}

// The prompts of a scene's help bar ("A YES  B NO"). The bar (sub_82331AB0 gives it to its scene, hooked below) keeps the prompts'
// texts in a choice widget (+124: 56-byte entries from (+32)+12, the button's number at +44: A, B, X, Y) and lays them out from left
// to right (sub_8242F9D0) as controls in 52-byte entries from +118. A control is seen from its left marker (local x at +FC) to its
// text's end: +100 - +FC + +104 wide (sub_8242F500, sub_8242F480). Its place on the screen, across and up, is still to be measured.
static std::vector<Prompt> ReadPrompts(PPCContext& ctx, uint8_t* base, uint32_t scene, const char** problem) {
  constexpr uint16_t kButtons[] = {rex::input::X_INPUT_GAMEPAD_A, rex::input::X_INPUT_GAMEPAD_B, rex::input::X_INPUT_GAMEPAD_X,
                                   rex::input::X_INPUT_GAMEPAD_Y};
  std::vector<Prompt> prompts;
  uint32_t bar = 0;
  *problem = "no help bar";
  {
    std::lock_guard lock(g_mutex);
    const auto it = g_bars.find(scene);
    if (it == g_bars.end() || it->second.scene_vt != Load(base, scene)) return prompts;
    bar = it->second.bar;
    if (Load(base, bar) != it->second.bar_vt) return prompts;
  }
  const uint32_t widget = Load(base, bar + 0x124), first = Load(base, bar + 0x118), last = Load(base, bar + 0x11C);
  *problem = "the help bar's lists";
  if (!widget || !first || last <= first || (last - first) % 52 != 0 || last - first > 52 * 16) return prompts;
  const uint32_t text = Load(base, widget + 44), text_end = Load(base, widget + 48);
  if (!text || text_end <= text || (text_end - text) % 56 != 0) return prompts;
  const uint32_t count = (text_end - text) / 56;
  *problem = "fewer places than prompts";
  if (count > (last - first) / 52) return prompts;
  const int fault = REXCVAR_GET(forza3_debug_prompt_fault);
  *problem = "a prompt can't be read";
  auto f32 = [&](uint32_t a) {
    const uint32_t v = Load(base, a);
    float f;
    std::memcpy(&f, &v, 4);
    return double(f);
  };
  ReadNodeRect(ctx, base, bar);  // the first read of a call is a fallback
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t control = Load(base, first + 52 * i), number = Load(base, text + 56 * i + 44);
    if (!control || number >= std::size(kButtons) || (fault == 1 && i + 1 == count)) return {};
    const NodeRectangle r = ReadNodeRect(ctx, base, control);
    const double marker = f32(control + 0xFC), width = f32(control + 0x100) - marker + f32(control + 0x104);
    if (!Valid(r.left) || !Valid(r.top) || !Valid(marker) || !(width > 0.0 && width < 1000.0)) return {};
    const double x = 640.0 + r.left + marker, y = 360.0 - r.top;
    prompts.push_back({x - 8.0, y - 18.0, x + width + 8.0, y + 18.0, kButtons[number]});  // 30 lie between two prompts
  }
  for (size_t i = 0; fault > 1 && i < prompts.size(); ++i) {
    Prompt& p = prompts[i];
    const double w = p.right - p.left;
    if (fault == 2) p.left += 1100.0;
    if (fault == 3 && i > 0) p.left = prompts[0].left + 10.0 * double(i);
    if (fault == 4 && i > 0) p.top += 40.0, p.bottom += 40.0;
    if (fault == 5) p.button = prompts[0].button;
    if (fault == 6) p.left = 1280.0 - p.right;
    p.right = p.left + w;
  }
  if (fault == 7) prompts.pop_back();
  *problem = prompts.size() != count ? "a prompt is missing" : ProblemWith(prompts);
  if (*problem) prompts.clear();
  return prompts;
}

void NoteBox(PPCContext& ctx, uint8_t* base, uint32_t scene, bool only_ok) {
  Question q;
  q.up = !only_ok;
  q.scene = scene;
  if (q.up) {
    const char* problem = "forza3_mouse_rows is off";
    if (REXCVAR_GET(forza3_mouse_rows)) q.prompts = ReadPrompts(ctx, base, scene, &problem);
    q.problem = problem ? problem : "";
  }
  // The manager appends new scenes to its list (sub_82702DD8) and walks it from the start (sub_82701DE8): the last box is in front.
  g_next = std::move(q);
}

void EndBoxFrame() {
  std::lock_guard lock(g_mutex);
  ++g_walks;
  if (g_next.up) {
    if (g_question.up && g_question.scene == g_next.scene) {
      g_next.since_ms = g_question.since_ms;
      g_next.frames = g_question.frames + 1;
    } else {
      g_next.since_ms = NowMs();
      ++g_question_serial;
    }
  }
  g_question = std::move(g_next);
  g_next = {};
}

// A question's scene was made: it can take input before the first walk over the scenes sees it.
static void NoteQuestionMade(uint32_t scene) {
  std::lock_guard lock(g_mutex);
  g_question = {};
  g_question.up = true;
  g_question.scene = scene;
  g_question.since_ms = NowMs();
  g_question.problem = "just opened";
  ++g_question_serial;
}

// A scene closes. After it there may be no walk for a while (a movie): neither its question nor a list may stay on.
static void NoteSceneClosed(uint32_t scene) {
  std::lock_guard lock(g_mutex);
  if (g_question.scene == scene) g_question = {};
  g_bars.erase(scene);
  g_walks += 2;
}

bool QuestionUp() {
  std::lock_guard lock(g_mutex);
  return g_question.up;
}
uint32_t QuestionSerial() {
  std::lock_guard lock(g_mutex);
  return g_question_serial;
}

// The click that opened a question may be a double click, and its place may lie under YES (the pause menu's QUIT does).
static bool NewQuestion() { return NowMs() - g_question.since_ms < kNewQuestionMs || g_question.frames < kNewQuestionFrames; }

QuestionHit QuestionUnderPointer(float x, float y, float aspect, uint16_t* button) {
  double mx, my;
  MenuUnits(x, y, aspect, &mx, &my);
  std::lock_guard lock(g_mutex);
  if (!g_question.up) return QuestionHit::kNoQuestion;
  if (NewQuestion()) return QuestionHit::kNothing;
  for (const Prompt& p : g_question.prompts) {
    if (mx >= p.left && mx < p.right && my >= p.top && my < p.bottom) {
      *button = p.button;
      return QuestionHit::kPrompt;
    }
  }
  return QuestionHit::kNothing;
}

std::string PromptsDescription() {
  std::lock_guard lock(g_mutex);
  if (g_question.up && NewQuestion()) return " none: just opened";
  std::string s;
  for (const Prompt& p : g_question.prompts) {
    s += fmt::format(" [{:04X} {:.0f}..{:.0f} x {:.0f}..{:.0f}]", p.button, p.left, p.right, p.top, p.bottom);
  }
  return s.empty() ? fmt::format(" none: {}", g_question.problem) : s;
}

std::string MenuListDescription() {
  FocusedList l;
  {
    std::lock_guard lock(g_mutex);
    if (g_grid.grid && !Gone(g_grid)) {
      return fmt::format("grid {:08X}, {} of {} items known, focus {}, cells {:.1f} x {:.1f}", g_grid.grid, g_grid.items.size(),
                         g_grid.total, g_grid.focus, g_grid.half_w * 2, g_grid.half_h * 2);
    }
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
  l.walk = g_walks;
  ++g_notes;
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

namespace {
// Notes a grid of event cells, and takes its focus to the item asked for (RequestFocus).
void NoteGrid(PPCContext& ctx, uint8_t* base, uint32_t grid) {
  if (!REXCVAR_GET(forza3_mouse_rows) || !grid) return;
  const uint32_t begin = Load(base, grid + 0x28C), end = Load(base, grid + 0x290);
  if (!begin || end <= begin || end - begin > 4 * 512) return;
  const uint32_t cell = Load(base, begin);
  if (!cell || Load(base, cell) != kEventCell) return;  // other grids: not measured
  const int count = int((end - begin) / 4), line = int32_t(Load(base, grid + 0x120)), first = int32_t(Load(base, grid + 0x118));
  if (line <= 0 || first < 0) return;
  int total = 0;
  if (const uint32_t source = Load(base, grid + 0x40)) {
    PPCContext c = ctx;
    c.r1.u64 = (ctx.r1.u32 - 0x100) & ~0xFu;
    c.r3.u64 = source;
    c.r4.u64 = 0;
    c.lr = 0;
    rex::runtime::ResolveIndirectFunction(Load(base, Load(base, source) + 4))(c, base);
    total = c.r3.s32;
  }
  int go = -1;
  {
    std::lock_guard lock(g_mutex);
    if (g_go_grid == grid) go = g_go_item;
    g_go_grid = 0;
  }
  if (go >= first && go - first < count && go < total && go != int32_t(Load(base, grid + 0x110))) {
    // As the grid's own moves do (sub_8242D5A0 ...): the old cell's highlight off, the new one's on, the screen told. No scrolling.
    PPCContext c = ctx;
    c.r1.u64 = (ctx.r1.u32 - 0x100) & ~0xFu;
    c.r3.u64 = grid;
    c.r4.u64 = uint32_t(go);
    c.r5.u64 = 0;
    c.lr = 0;
    sub_8242D408(c, base);
  }
  // The cells stay where they are; their places are read again every quarter of a second (each read is a handful of calls).
  const int64_t now = NowMs();
  std::vector<Item> items;
  double half_w = 0, half_h = 0;
  const bool read = g_grid.grid != grid || now - g_grid.read_ms > 250 || now - g_grid.seen_ms > 150;
  if (read) {
    ReadNodeRect(ctx, base, grid);  // the first read of a call is a fallback
    std::vector<Item> points;
    for (int i = 0; i < count && first + i < total; ++i) {
      const uint32_t item = Load(base, begin + 4 * i);
      if (!item) continue;
      const NodeRectangle r = ReadNodeRect(ctx, base, item);
      if (!Valid(r.left) || !Valid(r.top)) continue;
      Item p;
      p.index = first + i;
      p.left = 640.0 + r.left;
      p.top = 360.0 - r.top;
      points.push_back(p);
    }
    // A cell's size: the smallest step to another one, across and down.
    double step_x = 0, step_y = 0;
    for (size_t i = 0; i < points.size(); ++i) {
      for (size_t k : {i + 1, i + size_t(line)}) {
        if (k >= points.size()) continue;
        const double dx = std::fabs(points[k].left - points[i].left), dy = std::fabs(points[k].top - points[i].top);
        if (dx > 4.0 && dy < 1.0 && (step_x == 0 || dx < step_x)) step_x = dx;
        if (dy > 4.0 && dx < 1.0 && (step_y == 0 || dy < step_y)) step_y = dy;
      }
    }
    if (step_x > 0 && step_y > 0) {
      half_w = step_x / 2.0;
      half_h = step_y / 2.0;
      for (Item& p : points) {
        const double x = p.left, y = p.top;
        p.left = x - half_w;
        p.right = x + half_w;
        p.top = y - half_h;
        p.bottom = y + half_h;
      }
      items = std::move(points);
    }
  }
  std::lock_guard lock(g_mutex);
  if (read) {
    g_grid.items = std::move(items);
    g_grid.half_w = half_w;
    g_grid.half_h = half_h;
    g_grid.read_ms = now;
  }
  g_grid.grid = grid;
  g_grid.focus = int32_t(Load(base, grid + 0x110));
  g_grid.total = total;
  g_grid.seen_ms = now;
  g_grid.walk = g_walks;
  ++g_notes;
}
}  // namespace

// The grid's input call, every frame while it has the focus.
REX_HOOK_RAW(sub_8242E050) {
  const uint32_t grid = ctx.r3.u32;
  GridProbeNote(ctx, base, grid);
  NoteGrid(ctx, base, grid);
  __imp__sub_8242E050(ctx, base);
}
// The scene manager (one: sub_827017E8): makes a scene and appends it to its list; walks the list once a frame, a call of
// sub_826FF8B0 for each (forza3_ui_scenes.cpp); closes a scene.
REX_HOOK_RAW(sub_82702DD8) {
  __imp__sub_82702DD8(ctx, base);
  if (const uint32_t scene = ctx.r3.u32; scene && IsQuestionClass(Load(base, scene))) NoteQuestionMade(scene);
}
REX_HOOK_RAW(sub_82701DE8) {
  __imp__sub_82701DE8(ctx, base);
  EndBoxFrame();
}
REX_HOOK_RAW(sub_827039D0) {
  NoteSceneClosed(ctx.r4.u32);
  __imp__sub_827039D0(ctx, base);
}
// A scene fetches its help bar (scene, name) when it opens: the bar. Kept for question boxes only (about 50 classes come here). Six
// question classes never do (the uploads: WMV, layer group, livery, photo, replay, tuning): no prompts, a click on them does nothing.
REX_HOOK_RAW(sub_82331AB0) {
  const uint32_t scene = ctx.r3.u32;
  __imp__sub_82331AB0(ctx, base);
  const uint32_t bar = ctx.r3.u32, scene_vt = scene ? Load(base, scene) : 0;
  if (!IsQuestionClass(scene_vt)) return;
  std::lock_guard lock(g_mutex);
  if (bar) {
    g_bars[scene] = {scene_vt, bar, Load(base, bar)};
  } else {
    g_bars.erase(scene);
  }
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
