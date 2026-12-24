// forza3 - PC SETTINGS inside the game's own menus (Stage B; switch: pc_settings_menu).
//
// The game has no Options menu: its settings sit in MAIN MENU -> MY PROFILE (CONTROLLER, HUD, AUDIO,
// MULTISCREEN). PC SETTINGS is one more row there and in the main menu, followed there by QUIT (the
// game's own YES / CANCEL / NO popup, then the window closes). It opens the game's own options page - the HUD
// page's screen class (vt 8201B044) with scene 300_C_OPT_ASSISTS_DIFFICULTY - under two screen numbers
// retail never uses: 127 (a debug popup) shows the categories, 180 (a dev watermark) one category's
// settings. On those two the page's rows, texts, SAVE and RESET TO DEFAULT come from here; scrolling,
// the choice arrows, sounds, animations, the help bar and the "unsaved changes" popup stay the game's.
// Nothing reaches the profile: our SAVE goes to forza3_pc_settings.cpp. NOTES.md, "Stage B".

#include <cstdint>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/func.h>

#include "generated/default/forza3_init.h"
#include "forza3_pause.h"
#include "forza3_pc_settings.h"

REXCVAR_DEFINE_BOOL(pc_settings_menu, true, "Forza 3",
                    "PC SETTINGS in MY PROFILE (the game's own option pages with the port's settings)");

namespace {

// Screen table (sub_8232C9A8 fills it, sub_823264E8 creates screen n from entry n).
constexpr uint32_t kListScreen = 127;  // DEBUG_SPINNER_LIST_POPUP: never opened by the retail game
constexpr uint32_t kPageScreen = 180;  // DEV_WATERMARK: never opened by the retail game
constexpr uint32_t kOptionsFactory = 0x82324678;  // the HUD options page (screens 45 / 46)
constexpr uint32_t kOptionsScene = 0x8201E094;    // "300_C_OPT_ASSISTS_DIFFICULTY"
constexpr uint32_t kOptionsSceneInRace = 0x8201E074;  // "300_I_OPT_ASSISTS_DIFFICULTY" (screen 46, from pause)
// MY PROFILE rows (sub_823A3440): 0-9 are the game's, 8 (MULTISCREEN) the last one added.
constexpr uint32_t kLastProfileRow = 8;
constexpr uint32_t kPcProfileRow = 10;
// Options page (vt 8201B044) fields.
constexpr uint32_t kRowVtable = 0x8201BF88;   // 28-byte row: +4 widget, +8 index, +12 number,
                                              // +16 label, +20 description, +24 disabled
constexpr uint32_t kChoiceFloat = 0x82000CE4;  // the float the HUD page passes with every choice
constexpr uint32_t kHelpButtonBar = 0x8201EC1C;  // "COMPONENT_HELP_BUTTON_BAR"
constexpr uint32_t kHelpButtonsTable = 0x820096AC;  // "HelpButtons"
constexpr uint32_t kSidSelect = 12481, kSidBack = 33136;  // HelpButtons: SELECT, BACK
// Main menu (sub_82394068: rows 0-7 top level, 9-28 in sub-lists; routes at screen +324).
constexpr uint32_t kLastMainRow = 7;  // SET DIFFICULTY
constexpr uint32_t kMainPcRow = 40;
constexpr uint32_t kMainQuitRow = 41;
// Popup messages (sub_8232EB98(msg, kind); +12 title, +16 body, +20 buttons: 4 = YES / CANCEL / NO),
// posted with event 118 / 119; the answer comes back to the screen's vtable +68 (kind, payload +8:
// 0 YES, 1 CANCEL, 2 NO). Kinds the game doesn't use:
constexpr uint32_t kQuitPopup = 0x5151;
constexpr uint32_t kRestartPopup = 0x5152;
constexpr uint32_t kApplyPopup = 0x5153;     // "APPLY THESE SETTINGS?" (A / X on a settings page)
constexpr uint32_t kDefaultsPopup = 0x5154;  // "RESTORE THE DEFAULT SETTINGS?" (Y)
// +20 = 3: YES / NO (the layout the game's own two-answer questions use).
constexpr uint32_t kYesNo = 3;
constexpr uint32_t kYesCancelNo = 4;

struct Open {
  uint32_t screen = 0;  // kListScreen or kPageScreen
  int category = 0;
  int focus = 0;
  bool restart_pending = false;  // a restart question still to ask after the download one
  uint32_t ticks = 0;            // frames shown (the status rows are compared every 30)
  forza3::PcPage page;
};

std::mutex g_mutex;
std::map<uint32_t, Open> g_open;  // by screen object
int g_next_category = 0;          // the category the next page screen shows
bool g_building_profile = false;  // MY PROFILE is adding its rows
bool g_building_main = false;     // the main menu is adding its rows
bool g_list_help_bar = false;     // the category page is setting up its help bar
bool g_page_help_bar = false;     // a settings page is setting up its help bar
bool g_from_pause = false;        // PC SETTINGS was opened from the pause menu (in-race pages)
uint32_t g_screen_table = 0;      // the screen table (sub_8232C9A8)

// Our two screens' scene: the front end's or the in-race version. Set before the game asks for the screen
// (it loads the scene ahead of creating it).
void SetPcScene(uint8_t* base, bool in_race) {
  if (!g_screen_table) {
    return;
  }
  for (uint32_t n : {kListScreen, kPageScreen}) {
    *reinterpret_cast<uint32_t*>(base + g_screen_table + 8 + 8 * n) =
        __builtin_bswap32(in_race ? kOptionsSceneInRace : kOptionsScene);
  }
}

// Calls into guest code from a hook. Every register is put back when it goes out of scope; scratch
// memory comes from the guest stack below the hook's frame, the called functions' frames below that.
class Guest {
 public:
  Guest(PPCContext& ctx, uint8_t* base) : ctx_(ctx), base_(base), saved_(ctx) {
    top_ = (ctx.r1.u32 - 0x20) & ~0xFu;
    next_ = scratch_ = top_ - 0x1000;
  }
  ~Guest() { ctx_ = saved_; }
  Guest(const Guest&) = delete;
  Guest& operator=(const Guest&) = delete;

  uint32_t Load(uint32_t a) const { return __builtin_bswap32(*reinterpret_cast<uint32_t*>(base_ + a)); }
  uint16_t Load16(uint32_t a) const { return __builtin_bswap16(*reinterpret_cast<uint16_t*>(base_ + a)); }
  void Store(uint32_t a, uint32_t v) { *reinterpret_cast<uint32_t*>(base_ + a) = __builtin_bswap32(v); }
  void Store8(uint32_t a, uint8_t v) { base_[a] = v; }
  uint8_t Load8(uint32_t a) const { return base_[a]; }

  uint32_t Alloc(uint32_t bytes) {
    const uint32_t p = next_;
    next_ += (bytes + 15) & ~15u;
    if (next_ > top_) {
      REXLOG_ERROR("PC SETTINGS: guest scratch memory used up");
      next_ = p;
      return scratch_;
    }
    return p;
  }

  uint32_t Call(PPCFunc* f, uint32_t a = 0, uint32_t b = 0, uint32_t c = 0, uint32_t d = 0,
                uint32_t e = 0, uint32_t g = 0, uint32_t h = 0) {
    ctx_.r3.u64 = a;
    ctx_.r4.u64 = b;
    ctx_.r5.u64 = c;
    ctx_.r6.u64 = d;
    ctx_.r7.u64 = e;
    ctx_.r8.u64 = g;
    ctx_.r9.u64 = h;
    ctx_.r1.u64 = scratch_ - 0x80;
    ctx_.lr = 0;
    f(ctx_, base_);
    return ctx_.r3.u32;
  }
  uint32_t CallAt(uint32_t address, uint32_t a = 0, uint32_t b = 0, uint32_t c = 0, uint32_t d = 0,
                  uint32_t e = 0) {
    return Call(rex::runtime::ResolveIndirectFunction(address), a, b, c, d, e);
  }
  // obj->vtable[offset / 4](obj, ...)
  uint32_t Virtual(uint32_t obj, uint32_t offset, uint32_t b = 0, uint32_t c = 0, uint32_t d = 0,
                   uint32_t e = 0) {
    return CallAt(Load(Load(obj) + offset), obj, b, c, d, e);
  }
  void SetF1(double v) { ctx_.f1.f64 = v; }

  // The letters of one of the game's text objects, UTF-8: the string itself or its place in the string table of the
  // game's language (vtables 0x82107624, 0x82107660). Both give their characters (UTF-16) by vtable +20.
  std::string Text(uint32_t object) {
    std::string out;
    for (uint32_t p = object ? Virtual(object, 20) : 0; p && out.size() < 120; p += 2) {
      const uint32_t c = Load16(p);
      if (!c) break;
      if (c < 0x80) {
        out += char(c);
      } else if (c < 0x800) {
        out += {char(0xC0 | c >> 6), char(0x80 | (c & 63))};
      } else {
        out += {char(0xE0 | c >> 12), char(0x80 | (c >> 6 & 63)), char(0x80 | (c & 63))};
      }
    }
    return out;
  }

  uint32_t New(uint32_t bytes) { return Call(sub_827800D0, bytes); }

  // A text object holding `text` (refcount 0). The characters are copied into it, so their scratch
  // space is free again afterwards.
  uint32_t NewText(std::string_view text) {
    const uint32_t mark = next_;
    const uint32_t chars = Alloc(uint32_t(text.size() + 1) * 2);
    for (size_t i = 0; i < text.size(); ++i) {
      *reinterpret_cast<uint16_t*>(base_ + chars + i * 2) = __builtin_bswap16(uint8_t(text[i]));
    }
    *reinterpret_cast<uint16_t*>(base_ + chars + text.size() * 2) = 0;
    const uint32_t obj = New(16);
    Call(sub_828AEED8, obj, chars, 0xFFFFFFFFu);
    next_ = mark;
    return obj;
  }
  // A smart pointer (one 4-byte slot) holding `obj`, with a reference of its own.
  uint32_t Holder(uint32_t obj) {
    const uint32_t slot = Alloc(4);
    Store(slot, 0);
    Call(sub_8227E118, slot, obj);
    return slot;
  }
  void Release(uint32_t slot) {
    if (const uint32_t obj = Load(slot)) {
      Store(slot, 0);
      Virtual(obj, 8);
    }
  }
  // A game text by its string table and id.
  uint32_t GameText(uint32_t table, uint32_t sid) {
    const uint32_t slot = Alloc(4);
    Store(slot, 0);
    Call(sub_828AFC40, slot, table, sid);
    return slot;
  }

 private:
  PPCContext& ctx_;
  uint8_t* base_;
  PPCContext saved_;
  uint32_t top_, scratch_, next_;
};

uint32_t ScreenNumber(uint8_t* base, uint32_t screen) {
  return __builtin_bswap16(*reinterpret_cast<uint16_t*>(base + screen + 12));
}
bool IsPcScreen(uint8_t* base, uint32_t screen) {
  const uint32_t n = ScreenNumber(base, screen);
  return n == kListScreen || n == kPageScreen;
}

// Sets one of the page's text fields (+324 description, +336 help title, +348 screen name,
// +360 submenu) as the page does (sub_826FEBE0).
void SetField(Guest& g, uint32_t screen, uint32_t offset, std::string_view text) {
  const uint32_t slot = g.Holder(g.NewText(text));
  g.Call(sub_826FEBE0, screen + offset, slot);
  g.Release(slot);
}

// A row's choices widget (row +4).
uint32_t ChoiceWidget(Guest& g, const forza3::PcRow& r) {
  float choice_float_bits;
  {
    const uint32_t bits = g.Load(kChoiceFloat);
    std::memcpy(&choice_float_bits, &bits, 4);
  }
  const uint32_t widget = g.New(56);
  g.Call(sub_824494A8, widget, 2);
  for (size_t k = 0; k < r.choices.size(); ++k) {
    const uint32_t text = g.Holder(g.NewText(r.choices[k]));
    g.SetF1(choice_float_bits);
    g.Call(sub_824495B0, widget, uint32_t(k), text, 0, uint32_t(k), 0, 1);
    g.Release(text);
  }
  return widget;
}

// The page's rows: our rows into its model (+376), then the model to its list (+372, iface +60).
void BuildRows(Guest& g, uint32_t screen, const forza3::PcPage& page) {
  const uint32_t model = g.Load(screen + 376);
  const uint32_t list = g.Load(screen + 372);
  if (!model || !list) {
    REXLOG_WARN("PC SETTINGS: the page has no list");
    return;
  }
  for (size_t i = 0; i < page.rows.size(); ++i) {
    const forza3::PcRow& r = page.rows[i];
    const uint32_t row = g.New(28);
    g.Store(row + 0, kRowVtable);
    for (uint32_t o = 4; o < 28; o += 4) {
      g.Store(row + o, 0);
    }
    g.Store(row + 12, uint32_t(i));
    g.Call(sub_8227E118, row + 16, g.NewText(r.label));
    g.Call(sub_8227E118, row + 20, g.NewText(r.help));
    g.Store(row + 4, ChoiceWidget(g, r));
    // Locked: no arrows, the value can't change (the game's "locked" option rows).
    bool locked = !r.enabled;
    if (r.lock_row >= 0 && r.lock_row < int(page.rows.size())) {
      for (int c : r.lock_choices) {
        locked = locked || page.rows[r.lock_row].index == c;
      }
    }
    g.Store8(row + 24, locked ? 1 : 0);
    const uint32_t slot = g.Alloc(4);
    g.Store(slot, row);
    g.Call(sub_828528E8, model + 32, slot);
    g.Virtual(row, 44, uint32_t(r.index), 0);  // select the current choice
  }
  g.Virtual(list + 60, 0, model);
}

// The rows' current choices (+8 of each row in the model's list).
std::vector<int> RowIndices(Guest& g, uint32_t screen) {
  std::vector<int> out;
  const uint32_t model = g.Load(screen + 376);
  if (!model) {
    return out;
  }
  for (uint32_t p = g.Load(model + 44), end = g.Load(model + 48); p < end; p += 4) {
    out.push_back(int(g.Load(g.Load(p) + 8)));
  }
  return out;
}

// Rows locked by another row's choice: after a value
// change, lock or unlock them and redraw.
void UpdateLocks(Guest& g, uint32_t screen, const forza3::PcPage& page) {
  const uint32_t model = g.Load(screen + 376);
  if (!model) {
    return;
  }
  const std::vector<int> indices = RowIndices(g, screen);
  const uint32_t begin = g.Load(model + 44);
  bool changed = false;
  for (size_t i = 0; i < page.rows.size() && i < indices.size(); ++i) {
    const forza3::PcRow& r = page.rows[i];
    if (r.lock_row < 0 || r.lock_row >= int(indices.size())) {
      continue;
    }
    bool locked = !r.enabled;
    for (int c : r.lock_choices) {
      locked = locked || indices[r.lock_row] == c;
    }
    const uint32_t row = g.Load(begin + 4 * uint32_t(i));
    const uint8_t now = locked ? 1 : 0;
    if (g.Load8(row + 24) != now) {
      g.Store8(row + 24, now);
      changed = true;
    }
  }
  if (changed) {
    if (const uint32_t list = g.Load(screen + 372)) {
      g.Virtual(list + 60, 40);
    }
  }
}

// The game's popup message (YES / CANCEL / NO) from `screen`; the answer comes back to the screen's
// vtable +68 with `kind`.
void ShowPopup(Guest& g, uint32_t screen, uint32_t kind, std::string_view title, std::string_view body,
               uint32_t buttons = kYesCancelNo) {
  const uint32_t message = g.New(136);
  g.Call(sub_8232EB98, message, kind);
  g.Store(message + 20, buttons);
  const uint32_t t = g.Holder(g.NewText(title));
  g.Call(sub_8227E4D0, message + 12, t);
  g.Release(t);
  const uint32_t b = g.Holder(g.NewText(body));
  g.Call(sub_8227E4D0, message + 16, b);
  g.Release(b);
  const uint32_t slot = g.Alloc(4);
  g.Store(slot, message);
  const uint32_t manager = g.Call(sub_827017E8);
  const bool in_front_end = (g.Virtual(manager, 52) & 0xFF) != 0;
  g.Call(sub_823311F8, screen, in_front_end ? 118 : 119, slot);
}

}  // namespace

// Screen table: our two screen numbers become the options page.
REX_HOOK_RAW(sub_8232C9A8) {
  const uint32_t table = ctx.r3.u32;
  __imp__sub_8232C9A8(ctx, base);
  if (!REXCVAR_GET(pc_settings_menu)) {
    return;
  }
  for (uint32_t n : {kListScreen, kPageScreen}) {
    *reinterpret_cast<uint32_t*>(base + table + 4 + 8 * n) = __builtin_bswap32(kOptionsFactory);
    *reinterpret_cast<uint32_t*>(base + table + 8 + 8 * n) = __builtin_bswap32(kOptionsScene);
  }
  g_screen_table = table;
}

// Screen creation (table, number, parent): our two screens use the in-race version of the options scene
// when opened from the pause menu, as the game's own in-race option pages do.
REX_HOOK_RAW(sub_823264E8) {
  const uint32_t table = ctx.r3.u32, number = ctx.r4.u32 & 0xFFFF;
  // Back in the front end (title 158, main menu 82, MY PROFILE 91): its pages again.
  if (number == 158 || number == 82 || number == 91) {
    g_from_pause = false;
    SetPcScene(base, false);
  }
  if (REXCVAR_GET(pc_settings_menu) && (number == kListScreen || number == kPageScreen)) {
    *reinterpret_cast<uint32_t*>(base + table + 8 + 8 * number) =
        __builtin_bswap32(g_from_pause ? kOptionsSceneInRace : kOptionsScene);
  }
  __imp__sub_823264E8(ctx, base);
}

// MY PROFILE: PC SETTINGS after MULTISCREEN.
REX_HOOK_RAW(sub_823A3440) {
  g_building_profile = REXCVAR_GET(pc_settings_menu);
  __imp__sub_823A3440(ctx, base);
  g_building_profile = false;
}
REX_HOOK_RAW(sub_824530F8) {
  const uint32_t list = ctx.r3.u32, row = ctx.r5.u32;
  __imp__sub_824530F8(ctx, base);
  if (g_building_profile && row == kLastProfileRow) {
    g_building_profile = false;
    Guest g(ctx, base);
    // The callee takes over the reference.
    g.Call(sub_824530F8, list, g.Holder(g.NewText(forza3::PcSettingsEntryText())), kPcProfileRow, 1);
  }
  if (g_building_main && row == kLastMainRow) {
    g_building_main = false;
    Guest g(ctx, base);
    g.Call(sub_824530F8, list, g.Holder(g.NewText(forza3::PcSettingsEntryText())), kMainPcRow, 1);
    g.Call(sub_824530F8, list, g.Holder(g.NewText("QUIT")), kMainQuitRow, 1);
  }
}

// Main menu: PC SETTINGS and QUIT after SET DIFFICULTY (its list is built once), PC SETTINGS routed to
// the category page (routes at +324, set every time).
REX_HOOK_RAW(sub_82394068) {
  const uint32_t screen = ctx.r3.u32;
  g_building_main = REXCVAR_GET(pc_settings_menu);
  __imp__sub_82394068(ctx, base);
  g_building_main = false;
  if (!REXCVAR_GET(pc_settings_menu)) {
    return;
  }
  Guest g(ctx, base);
  const uint32_t route = g.Alloc(8);
  g.Store(route, 1);
  g.Store(route + 4, kListScreen);
  g.Call(sub_823A3980, screen + 324, kMainPcRow, route, 0);
}
// Main menu: a row was chosen. QUIT asks first (the game's popup).
REX_HOOK_RAW(sub_82394FE0) {
  if (ctx.r4.u32 != kMainQuitRow || !REXCVAR_GET(pc_settings_menu)) {
    __imp__sub_82394FE0(ctx, base);
    return;
  }
  Guest g(ctx, base);
  ShowPopup(g, ctx.r3.u32, kQuitPopup, "QUIT", "QUIT FORZA MOTORSPORT 3 AND GO BACK TO THE DESKTOP?");
}
// The menu under the title (screen 158, 120_P_PRE_SPLASH: FORZA MOTORSPORT 3, FREE PLAY, Xbox LIVE
// MARKETPLACE): its list (+328, vtable +92 = add item (id, text, enabled), the callee keeps the text)
// gets PC SETTINGS (id 4) and QUIT (id 5) after the game's (ids 0-3); a chosen item comes to
// sub_823E2E50(screen, id).
constexpr uint32_t kTopPcItem = 4, kTopQuitItem = 5;
// The menu shows 4 rows: PC SETTINGS and QUIT go before Xbox LIVE MARKETPLACE (id 2, an online store that
// doesn't work offline), which becomes the row reached by scrolling.
constexpr uint32_t kTopMarketplaceItem = 2;
bool g_building_title = false;
bool g_building_pause = false;  // the pause screen (sub_823B29D0 below) is adding its rows
REX_HOOK_RAW(sub_823DFF78) {
  g_building_title = REXCVAR_GET(pc_settings_menu);
  __imp__sub_823DFF78(ctx, base);
  g_building_title = false;
}
// That list's add (list, id, text, enabled; the callee keeps the text).
REX_HOOK_RAW(sub_824226B8) {
  if (g_building_pause) {
    std::string label;  // the text comes in a holder
    {
      Guest g(ctx, base);
      label = g.Text(ctx.r5.u32 ? g.Load(ctx.r5.u32) : 0);
    }
    if (label.empty()) REXLOG_WARN("pause menu: no text for item {}", ctx.r4.u32);
    forza3::NotePauseRow(ctx.r4.u32, std::move(label));
  }
  if (g_building_title && ctx.r4.u32 == kTopMarketplaceItem) {
    g_building_title = false;
    const uint32_t list = ctx.r3.u32;
    Guest g(ctx, base);
    g.Call(sub_824226B8, list, kTopPcItem, g.Holder(g.NewText(forza3::PcSettingsEntryText())), 1);
    g.Call(sub_824226B8, list, kTopQuitItem, g.Holder(g.NewText("QUIT")), 1);
  }
  __imp__sub_824226B8(ctx, base);
}
REX_HOOK_RAW(sub_823E2E50) {
  const uint32_t screen = ctx.r3.u32, position = ctx.r4.u32;
  // The list reports the row's position; its id is the value of that entry of the list's choice widget
  // (+300; 56-byte entries from (+32)+12, id at +44).
  uint32_t item = position;
  {
    auto load = [&](uint32_t a) { return __builtin_bswap32(*reinterpret_cast<uint32_t*>(base + a)); };
    const uint32_t list = load(screen + 328);
    const uint32_t widget = list ? load(list + 300) : 0;
    if (widget) {
      const uint32_t begin = load(widget + 32 + 12), end = load(widget + 32 + 16);
      if (begin + 56 * position + 48 <= end) {
        item = load(begin + 56 * position + 44);
      }
    }
  }
  REXLOG_INFO("PC SETTINGS: title menu row {} = item {}", position, item);
  if (!REXCVAR_GET(pc_settings_menu) || (item != kTopPcItem && item != kTopQuitItem)) {
    __imp__sub_823E2E50(ctx, base);
    return;
  }
  Guest g(ctx, base);
  if (item == kTopQuitItem) {
    ShowPopup(g, screen, kQuitPopup, "QUIT", "QUIT FORZA MOTORSPORT 3 AND GO BACK TO THE DESKTOP?");
    return;
  }
  const uint32_t manager = g.Call(sub_827017E8);
  g.Virtual(manager, 64, g.Load(screen + 268), kListScreen, 0, 0xFFFFFFFFu);
}
// Title menu popup answers (vtable +68).
REX_HOOK_RAW(sub_823E2B78) {
  const uint32_t kind = ctx.r4.u32, payload = ctx.r6.u32;
  if (kind != kQuitPopup) {
    __imp__sub_823E2B78(ctx, base);
    return;
  }
  REXLOG_INFO("PC SETTINGS: title menu quit answer {}",
              payload ? __builtin_bswap32(*reinterpret_cast<uint32_t*>(base + payload + 8)) : 99);
  if (payload && __builtin_bswap32(*reinterpret_cast<uint32_t*>(base + payload + 8)) == 0) {
    forza3::PcQuitGame();
  }
}

// Pause menu (screen 95, sub_823B29D0 builds it: list +328, items 0 RESUME .. 7 QUIT RACE): PC SETTINGS
// (item 9) and QUIT (item 8) at the end. A chosen row: vtable +0 event kind 2, row -> item with the list's
// vtable +112.
constexpr uint32_t kPauseQuitItem = 8;
constexpr uint32_t kPausePcItem = 9;
REX_HOOK_RAW(sub_823B29D0) {
  const uint32_t screen = ctx.r3.u32;
  {
    // The session's byte +0D: this race can be paused (sub_822763C0 asks it). A network game goes on behind the menu.
    auto load = [&](uint32_t a) { return __builtin_bswap32(*reinterpret_cast<uint32_t*>(base + a)); };
    const uint32_t holder = load(0x82C2111C), session = holder ? load(holder + 4) : 0;  // sub_8232E0D0
    forza3::BeginPauseRows(session && base[session + 0x0D]);
  }
  g_building_pause = true;
  __imp__sub_823B29D0(ctx, base);
  if (!REXCVAR_GET(pc_settings_menu)) {
    g_building_pause = false;
    return;
  }
  Guest g(ctx, base);
  if (const uint32_t list = g.Load(screen + 328)) {
    // The list shows 8 rows: with REWIND (9 rows) the last one is reached by scrolling. QUIT stays in view
    // (owner's choice), PC SETTINGS is the last.
    g.Virtual(list, 92, kPauseQuitItem, g.Holder(g.NewText("QUIT")), 1);
    g.Virtual(list, 92, kPausePcItem, g.Holder(g.NewText(forza3::PcSettingsEntryText())), 1);
    g.Virtual(list + 60, 40);
  }
  g_building_pause = false;
}
REX_HOOK_RAW(sub_823B4848) {
  const uint32_t screen = ctx.r3.u32, kind = ctx.r4.u32, row = ctx.r6.u32;
  if (kind == 2 && REXCVAR_GET(pc_settings_menu)) {
    Guest g(ctx, base);
    const uint32_t list = g.Load(screen + 328);
    const uint32_t item = list ? g.Virtual(list, 112, row) : 0xFFFFFFFFu;
    if (item == kPauseQuitItem) {
      ShowPopup(g, screen, kQuitPopup, "QUIT",
                "QUIT FORZA MOTORSPORT 3 AND GO BACK TO THE DESKTOP? THIS RACE WILL BE LOST.");
      return;
    }
    if (item == kPausePcItem) {
      g_from_pause = true;
      SetPcScene(base, true);
      g.Virtual(g.Call(sub_827017E8), 64, g.Load(screen + 268), kListScreen, 0, 0xFFFFFFFFu);
      return;
    }
  }
  __imp__sub_823B4848(ctx, base);
}
REX_HOOK_RAW(sub_823B3B90) {
  const uint32_t kind = ctx.r4.u32, payload = ctx.r6.u32;
  if (kind != kQuitPopup) {
    __imp__sub_823B3B90(ctx, base);
    return;
  }
  REXLOG_INFO("PC SETTINGS: pause menu quit answer {}",
              payload ? __builtin_bswap32(*reinterpret_cast<uint32_t*>(base + payload + 8)) : 99);
  if (payload && __builtin_bswap32(*reinterpret_cast<uint32_t*>(base + payload + 8)) == 0) {
    forza3::PcQuitGame();
  }
}

// Main menu popup answers (vtable +68: kind, payload +8 = 0 YES).
REX_HOOK_RAW(sub_82393BF8) {
  const uint32_t kind = ctx.r4.u32, payload = ctx.r6.u32;
  REXLOG_INFO("PC SETTINGS: main menu popup answer kind {:X} payload {:08X}", kind, payload);
  if (kind != kQuitPopup) {
    __imp__sub_82393BF8(ctx, base);
    return;
  }
  if (payload && __builtin_bswap32(*reinterpret_cast<uint32_t*>(base + payload + 8)) == 0) {
    forza3::PcQuitGame();
  }
}
// MY PROFILE's routes (row -> {1, screen}): PC SETTINGS opens the category page.
REX_HOOK_RAW(sub_823A3F10) {
  const uint32_t screen = ctx.r3.u32;
  __imp__sub_823A3F10(ctx, base);
  if (!REXCVAR_GET(pc_settings_menu)) {
    return;
  }
  Guest g(ctx, base);
  const uint32_t route = g.Alloc(8);
  g.Store(route, 1);
  g.Store(route + 4, kListScreen);
  g.Call(sub_823A3980, screen + 656, kPcProfileRow, route, 0);
}

// Options page: which rows the game builds (nonzero = skip the row). Ours: none of its own.
REX_HOOK_RAW(sub_82367878) {
  if (IsPcScreen(base, ctx.r3.u32)) {
    ctx.r3.u64 = 1;
    return;
  }
  __imp__sub_82367878(ctx, base);
}

// Options page set-up (vtable +12): the game's (now empty) list, then our rows.
REX_HOOK_RAW(sub_82369160) {
  const uint32_t screen = ctx.r3.u32;
  __imp__sub_82369160(ctx, base);
  if (!IsPcScreen(base, screen)) {
    return;
  }
  Open open;
  open.screen = ScreenNumber(base, screen);
  {
    std::lock_guard lock(g_mutex);
    open.category = g_next_category;
  }
  open.page = open.screen == kListScreen ? forza3::PcCategories() : forza3::PcCategoryPage(open.category);
  REXLOG_INFO("PC SETTINGS: page {} ({} rows)", open.page.title, open.page.rows.size());
  Guest g(ctx, base);
  BuildRows(g, screen, open.page);
  std::lock_guard lock(g_mutex);
  g_open[screen] = std::move(open);
}

// Options page title and help bar (vtable +20).
REX_HOOK_RAW(sub_823681C0) {
  const uint32_t screen = ctx.r3.u32;
  if (!IsPcScreen(base, screen)) {
    __imp__sub_823681C0(ctx, base);
    return;
  }
  const bool list = ScreenNumber(base, screen) == kListScreen;
  g_list_help_bar = list;
  g_page_help_bar = !list;
  __imp__sub_823681C0(ctx, base);
  g_list_help_bar = false;
  g_page_help_bar = false;
  std::string title;
  {
    std::lock_guard lock(g_mutex);
    title = list ? forza3::PcCategories().title : forza3::PcCategoryTitle(g_next_category);
  }
  Guest g(ctx, base);
  SetField(g, screen, 348, title);
}

// Help bar button (bar, slot, text): 0 A, 1 B, 3 Y. While the category page sets its bar: A SELECT,
// B BACK (the game's own words), no RESET TO DEFAULT.
REX_HOOK_RAW(sub_8242FC30) {
  if (g_page_help_bar && ctx.r4.u32 == 3) {
    // A settings page: Y RESET TO DEFAULT as the game sets it, then X APPLY (slot 2).
    const uint32_t bar = ctx.r3.u32;
    __imp__sub_8242FC30(ctx, base);
    Guest g(ctx, base);
    const uint32_t text = g.Holder(g.NewText("APPLY"));
    g.Call(__imp__sub_8242FC30, bar, 2, text);
    g.Release(text);
    return;
  }
  if (!g_list_help_bar) {
    __imp__sub_8242FC30(ctx, base);
    return;
  }
  const uint32_t bar = ctx.r3.u32, slot = ctx.r4.u32;
  if (slot == 3) {
    return;
  }
  if (slot != 0 && slot != 1) {
    __imp__sub_8242FC30(ctx, base);
    return;
  }
  Guest g(ctx, base);
  const uint32_t text = g.GameText(kHelpButtonsTable, slot == 0 ? kSidSelect : kSidBack);
  g.Call(__imp__sub_8242FC30, bar, slot, text);
  g.Release(text);
}

// A screen posts an event to the menus (118 / 119: show a popup message; payload +12 = its title).
// The unsaved-changes popup of our pages is titled with the page, not with the HUD page's title.
REX_HOOK_RAW(sub_823311F8) {
  const uint32_t screen = ctx.r3.u32, event = ctx.r4.u32, payload = ctx.r5.u32;
  const uint32_t message =
      payload ? __builtin_bswap32(*reinterpret_cast<uint32_t*>(base + payload)) : 0;
  const uint32_t message_kind =
      message ? __builtin_bswap32(*reinterpret_cast<uint32_t*>(base + message + 4)) : 1;
  if ((event == 118 || event == 119) && message_kind == 0 && IsPcScreen(base, screen)) {
    std::string title;
    {
      std::lock_guard lock(g_mutex);
      auto it = g_open.find(screen);
      if (it != g_open.end()) {
        title = it->second.page.title;
      }
    }
    if (!title.empty()) {
      Guest g(ctx, base);
      const uint32_t text = g.Holder(g.NewText(title));
      g.Call(sub_8227E4D0, message + 12, text);
      g.Release(text);
      // The owner's question for leaving with changes (YES applies, NO puts the old settings back,
      // CANCEL stays on the page).
      const uint32_t body = g.Holder(g.NewText("APPLY THESE SETTINGS? NO PUTS THE OLD SETTINGS BACK."));
      g.Call(sub_8227E4D0, message + 16, body);
      g.Release(body);
    }
  }
  __imp__sub_823311F8(ctx, base);
}

// Options page events (vtable +0). Kind 1 from the list = a row got the focus: the description panel.
// Any other source is a value change (the page then has unsaved changes), as the game does it.
REX_HOOK_RAW(sub_823684B0) {
  const uint32_t screen = ctx.r3.u32, kind = ctx.r4.u32, source = ctx.r5.u32, index = ctx.r6.u32;
  if (!IsPcScreen(base, screen)) {
    __imp__sub_823684B0(ctx, base);
    return;
  }
  const uint32_t list = __builtin_bswap32(*reinterpret_cast<uint32_t*>(base + screen + 372));
  if (kind != 1 || !list || source != list + 8) {
    __imp__sub_823684B0(ctx, base);
    forza3::PcPage page;
    int category;
    {
      std::lock_guard lock(g_mutex);
      auto it = g_open.find(screen);
      if (it == g_open.end()) {
        return;
      }
      page = it->second.page;
      category = it->second.category;
    }
    Guest g(ctx, base);
    UpdateLocks(g, screen, page);
    if (ScreenNumber(base, screen) == kPageScreen) {
      // BUTTONS AND KEYS: a key row set to CHANGE waits for a key. The stored rows take the indices, so the
      // status redraw (below) sees the row's change once the key comes (or the wait ends).
      const std::vector<int> indices = RowIndices(g, screen);
      forza3::PcKeyRowsPicked(category, indices);
      std::lock_guard lock(g_mutex);
      auto it = g_open.find(screen);
      if (it != g_open.end()) {
        for (size_t i = 0; i < indices.size() && i < it->second.page.rows.size(); ++i) {
          it->second.page.rows[i].index = indices[i];
        }
      }
    }
    return;
  }
  forza3::PcRow row;
  {
    std::lock_guard lock(g_mutex);
    auto it = g_open.find(screen);
    if (it == g_open.end() || index >= it->second.page.rows.size()) {
      return;
    }
    it->second.focus = int(index);
    row = it->second.page.rows[index];
  }
  Guest g(ctx, base);
  SetField(g, screen, 324, row.help);
  SetField(g, screen, 336, row.label);
  SetField(g, screen, 360, row.label);
}

// Set while a question's YES runs SAVE (ours, or the game's unsaved-changes popup): SAVE doesn't ask again.
thread_local bool g_answering = false;

// The settings page's rows to their defaults (the page then has unsaved changes, as the game's own reset).
void ResetRows(Guest& g, uint32_t screen) {
  Open open;
  {
    std::lock_guard lock(g_mutex);
    auto it = g_open.find(screen);
    if (it == g_open.end() || it->second.screen != kPageScreen) {
      return;
    }
    open = it->second;
  }
  const forza3::PcPage defaults = forza3::PcCategoryPage(open.category, true);
  forza3::PcResetKeys(open.category);
  const uint32_t model = g.Load(screen + 376);
  if (!model) {
    return;
  }
  size_t i = 0;
  for (uint32_t p = g.Load(model + 44), end = g.Load(model + 48); p < end && i < defaults.rows.size();
       p += 4, ++i) {
    g.Virtual(g.Load(p), 44, uint32_t(defaults.rows[i].index), 0);
  }
  if (const uint32_t list = g.Load(screen + 372)) {
    g.Virtual(list + 60, 40);
  }
  g.Store8(screen + 380, 1);
}

// Options page input (r3 screen, r4 the input). The game's page acts on A (action 64, SAVE), B, Y (124,
// RESET TO DEFAULT) and the shoulder buttons; X (121 when pressed, measured in pcx1) does nothing there. On a
// settings page of ours X is APPLY: SAVE as A does it (it asks "APPLY THESE SETTINGS?" first).
constexpr uint32_t kActionXPressed = 121;
constexpr uint32_t kSelectSound = 0x82C76F9C;  // the sound A plays before SAVE (lwz r4, 0x6F9C(0x82C7 << 16))
REX_HOOK_RAW(sub_82368E68) {
  const uint32_t screen = ctx.r3.u32, input = ctx.r4.u32;
  if (IsPcScreen(base, screen) && ScreenNumber(base, screen) == kPageScreen) {
    Guest g(ctx, base);
    const uint32_t list = g.Alloc(4);
    g.Store(list, kActionXPressed);
    if (g.Virtual(screen, 96, input, list, 1)) {
      g.Virtual(screen, 76, g.Load(kSelectSound));
      g.Call(sub_82368A20, screen);
      return;
    }
  }
  __imp__sub_82368E68(ctx, base);
}

// Options page SAVE (A, or YES in the unsaved-changes popup). Categories: open the focused one.
// Settings: apply and save them; the page stays (B leaves).
REX_HOOK_RAW(sub_82368A20) {
  const uint32_t screen = ctx.r3.u32;
  if (!IsPcScreen(base, screen)) {
    __imp__sub_82368A20(ctx, base);
    return;
  }
  Open open;
  {
    std::lock_guard lock(g_mutex);
    auto it = g_open.find(screen);
    if (it == g_open.end()) {
      return;
    }
    open = it->second;
  }
  Guest g(ctx, base);
  const uint32_t manager = g.Call(sub_827017E8);
  if (open.screen == kListScreen) {
    if (open.focus < 0 || open.focus >= int(open.page.rows.size()) || !open.page.rows[open.focus].enabled) {
      return;
    }
    {
      std::lock_guard lock(g_mutex);
      g_next_category = open.focus;
    }
    g.Virtual(manager, 64, g.Load(screen + 268), kPageScreen, 0, 0xFFFFFFFFu);
    return;
  }
  // Apply asks first ("APPLY THESE SETTINGS?" YES / NO), unless this is the answer to a question already
  // (the unsaved-changes popup's YES, or ours). Only GAME UPDATES' action changed: no question.
  const std::vector<int> indices = RowIndices(g, screen);
  if (!g_answering) {
    if (!forza3::PcHasSettingChanges(open.category, indices)) {
      if (!forza3::PcHasUpdateAction(open.category, indices)) {
        return;  // nothing to apply
      }
    } else {
      ShowPopup(g, screen, kApplyPopup, open.page.title, "APPLY THESE SETTINGS?", kYesNo);
      return;
    }
  }
  const forza3::PcApplyResult result = forza3::PcApplyCategory(open.category, indices);
  if (result.restart_now) {
    forza3::PcRestartGame();
    return;
  }
  const bool restart = result.restart;
  // Saved: the page stays open (owner's request), now without unsaved changes.
  g.Store8(screen + 380, 0);
  {
    forza3::PcPage page = forza3::PcCategoryPage(open.category);
    std::lock_guard lock(g_mutex);
    auto it = g_open.find(screen);
    if (it != g_open.end() && page.rows.size() == it->second.page.rows.size()) {
      it->second.page = std::move(page);
    }
  }
  if (restart) {
    ShowPopup(g, screen, kRestartPopup, "RESTART",
              "THE LANGUAGE CHANGES THE NEXT TIME THE GAME STARTS. RESTART THE GAME NOW?");
  }
}

// Options page popup answers (vtable +68: kind, payload +8 = 0 YES, 1 CANCEL, 2 NO). Ours: "restart now".
REX_HOOK_RAW(sub_823690C8) {
  const uint32_t screen = ctx.r3.u32, kind = ctx.r4.u32, payload = ctx.r6.u32;
  if (IsPcScreen(base, screen)) {
    REXLOG_INFO("PC SETTINGS: popup answer kind {:X} answer {}", kind,
                payload ? __builtin_bswap32(*reinterpret_cast<uint32_t*>(base + payload + 8)) : 99);
  }
  const uint32_t answer = payload ? __builtin_bswap32(*reinterpret_cast<uint32_t*>(base + payload + 8)) : 1;
  if (IsPcScreen(base, screen) && (kind == kApplyPopup || kind == kDefaultsPopup)) {
    if (answer != 0) {
      return;  // NO: the changes stay on the page, not applied
    }
    Guest g(ctx, base);
    if (kind == kDefaultsPopup) {
      ResetRows(g, screen);
    }
    g_answering = true;
    g.Call(sub_82368A20, screen);
    g_answering = false;
    return;
  }
  if (kind != kRestartPopup || !IsPcScreen(base, screen)) {
    // The game's unsaved-changes question (leaving with changes): its YES saves through SAVE, which then
    // doesn't ask again; NO leaves with the old settings (nothing was applied).
    const bool ours = IsPcScreen(base, screen);
    g_answering = ours;
    __imp__sub_823690C8(ctx, base);
    g_answering = false;
    return;
  }
  Guest g(ctx, base);
  if (answer == 0) {
    forza3::PcRestartGame();
  }
}

// Options page RESET TO DEFAULT (Y): asks "RESTORE THE DEFAULT SETTINGS?"; YES sets the page's rows to their
// defaults and applies them (ResetRows, then SAVE).
REX_HOOK_RAW(sub_82368C18) {
  const uint32_t screen = ctx.r3.u32;
  if (!IsPcScreen(base, screen)) {
    __imp__sub_82368C18(ctx, base);
    return;
  }
  std::string title;
  {
    std::lock_guard lock(g_mutex);
    auto it = g_open.find(screen);
    if (it == g_open.end() || it->second.screen != kPageScreen) {
      return;
    }
    title = it->second.page.title;
  }
  Guest g(ctx, base);
  ShowPopup(g, screen, kDefaultsPopup, title, "RESTORE THE DEFAULT SETTINGS?", kYesNo);
}

// Screen update (vtable +96, every frame): rows whose state changes on their own (a download's
// progress, game updates, a key row that got its key) are redrawn when it has changed, every 10 frames.
REX_HOOK_RAW(sub_82362908) {
  const uint32_t screen = ctx.r3.u32;
  __imp__sub_82362908(ctx, base);
  if (!IsPcScreen(base, screen)) {
    return;
  }
  int category, focus;
  forza3::PcPage page;
  {
    std::lock_guard lock(g_mutex);
    auto it = g_open.find(screen);
    if (it == g_open.end() || it->second.screen != kPageScreen || ++it->second.ticks % 10 != 0) {
      return;
    }
    category = it->second.category;
    focus = it->second.focus;
    page = it->second.page;
  }
  const std::vector<forza3::PcRow> status = forza3::PcStatusRows(category);
  if (status.empty()) {
    return;
  }
  Guest g(ctx, base);
  const uint32_t model = g.Load(screen + 376);
  if (!model) {
    return;
  }
  const uint32_t begin = g.Load(model + 44);
  const uint32_t count = (g.Load(model + 48) - begin) / 4;
  const uint8_t unsaved = g.Load8(screen + 380);  // a redraw is not a change of the player's
  bool changed = false;
  for (const forza3::PcRow& s : status) {
    for (size_t i = 0; i < page.rows.size() && i < count; ++i) {
      forza3::PcRow& r = page.rows[i];
      if (r.key != s.key ||
          (r.choices == s.choices && r.enabled == s.enabled && r.help == s.help && (!s.key_row || r.index == s.index))) {
        continue;
      }
      const uint32_t row = g.Load(begin + 4 * uint32_t(i));
      g.Store(row + 4, ChoiceWidget(g, s));
      g.Store8(row + 24, s.enabled ? 0 : 1);
      g.Virtual(row, 44, uint32_t(s.index), 0);
      if (int(i) == focus) {
        SetField(g, screen, 324, s.help);
      }
      r = s;
      changed = true;
    }
  }
  if (!changed) {
    return;
  }
  if (const uint32_t list = g.Load(screen + 372)) {
    g.Virtual(list + 60, 40);
  }
  g.Store8(screen + 380, unsaved);
  std::lock_guard lock(g_mutex);
  auto it = g_open.find(screen);
  if (it != g_open.end()) {
    it->second.page = std::move(page);
  }
}

// Options page destructor: forget the page.
REX_HOOK_RAW(sub_823235E8) {
  {
    std::lock_guard lock(g_mutex);
    g_open.erase(ctx.r3.u32);
  }
  __imp__sub_823235E8(ctx, base);
}

namespace forza3 {
// The pause screen's list (COMPONENT_STANDING_LIST): its data source (screen +150) holds one CPrePostCarListDataItem per
// car (vector at +2C). sub_8245A530 fills an item from the race, as the list's own rows ask it to (sub_82437380): holders of
// texts for the place (+4), driver (+8), car (+C), best lap (+10) and total (+14), then the performance index (+18), the car
// class (+1C), the player's own car (+29) and which car it is (+2A). Race mode 5 has no list (HIDELIST, sub_823B3558).
// The items' order is the race's own (sub_822FD9C0): by place, but pair by pair in drag and point-to-point races, where a place
// counts within the pair. Keep it.
PauseStandings ReadPauseStandings(PPCContext& ctx, uint8_t* base, uint32_t screen) {
  constexpr uint32_t kRace = 0x82C21100, kMode = 0x82C37720, kIndexScale = 0x82C78A80, kTexts = 0x82C7AF30;
  constexpr uint32_t kPauseMenu = 0x82026F9C, kInGame = 0x82006CDC, kCarFlow = 0x820201E0, kMain = 0x82007B60;  // tables' names
  PauseStandings out;
  Guest g(ctx, base);
  const uint32_t mode = g.Load(kMode), race = g.Load(kRace), source = g.Load(screen + 0x150);
  if (!mode || g.Load(mode + 0x10) == 5 || !race || !source) return out;
  const uint32_t cars = g.Call(sub_8288FB28, race);
  const uint32_t first_car = g.Load(cars + 0xC), car_count = (g.Load(cars + 0x10) - first_car) / 4;
  const uint32_t begin = g.Load(source + 0x2C), end = g.Load(source + 0x30);
  if (!first_car || !begin || end < begin || end - begin > 4 * 64) return out;
  for (uint32_t p = begin; p < end; p += 4) {
    const uint32_t item = g.Load(p);
    if (!item || g.Load8(item + 0x2A) >= car_count) continue;
    g.Call(sub_8245A530, item);
    PauseStandings::Row row;
    const uint32_t car = g.Load(first_car + 4 * g.Load8(item + 0x2A));
    row.place_number = int(g.Call(sub_823023C0, car) & 0xFF);
    row.eliminated = car && g.Load8(car + 0x92) != 0;  // else, without a time: did not finish (sub_822FEDB0)
    row.place = g.Text(g.Load(item + 0x4));
    row.driver = g.Text(g.Load(item + 0x8));
    row.car = g.Text(g.Load(item + 0xC));
    row.best_lap = g.Text(g.Load(item + 0x10));
    row.total = g.Text(g.Load(item + 0x14));
    row.car_class = int(g.Load(item + 0x1C));
    float index;
    const uint32_t bits = g.Load(item + 0x18);
    std::memcpy(&index, &bits, 4);
    g.SetF1(index);
    row.performance = int(g.Call(sub_827BC9F0, g.Load(kIndexScale)));  // as the class badge (sub_824292E8)
    row.player = g.Load8(item + 0x29) != 0;
    out.rows.push_back(std::move(row));
  }
  // The fifth column: the best lap, or the part of the way done where the start isn't the finish (as sub_823B2E20 picks its title).
  {
    const uint32_t players = g.Load(0x82C2110C), player = players ? g.Call(sub_82482188, players) : 0;
    const uint32_t car = player ? g.Virtual(player, 0x38) : 0, track = car ? g.Load(car + 0x2BB8) : 0;
    out.point_to_point = track && (g.Call(sub_8290E9D0, track) & 0xFF) != 0;
  }
  // The columns' titles in the game's language; one from a table that isn't there stays empty.
  const struct {
    uint32_t table, id;
  } kTitles[] = {{kPauseMenu, 21629}, {kPauseMenu, 54778}, {kCarFlow, 56392},
                 {kMain, 59849},      {kPauseMenu, out.point_to_point ? 60635u : 155u}, {kInGame, 11410}};
  const uint32_t texts = g.Load(kTexts);
  for (size_t i = 0; i < out.titles.size(); ++i) {
    const uint32_t slot = g.GameText(kTitles[i].table, kTitles[i].id);
    const uint32_t text = g.Load(slot);
    const uint32_t table = text ? g.Load8(text + 4) : 0xFF;
    if (texts && table != 0xFF && g.Load(texts + (table + 0x20) * 4)) out.titles[i] = g.Text(text);
    g.Release(slot);
  }
  return out;
}
}  // namespace forza3
