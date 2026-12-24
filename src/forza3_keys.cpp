// forza3 - the keyboard in races and in the menus (switch forza3_keyboard_menus).
//
// The game knows only the pad. The SDK keyboard driver (mnk_mode) presses pad buttons for keys
// (keybind_* in forza3.toml: the driving layout, as Forza Horizon 5 on PC, with the arrows driving too).
// A racing layout is wrong in the menus, though: W / Up are the gas (right trigger), E is shift up (the B
// button, "back" in the menus), Escape is START. So while anything but the race HUD is on screen
// (forza3_ui_scenes: the menus, pre-race, pause, replays, loading), this takes those keys away from the
// bindings and presses the menu buttons itself:
//   arrows / WASD -> d-pad, Return / Space -> A, Escape / Backspace / right click -> B,
//   Q / PageUp -> LB, E / PageDown -> RB (the game's page tabs), F -> X (APPLY on PC SETTINGS pages, as
//   the SDK's settings menu), M (or N) -> START (SAVE when painting; Escape, its driving key,
//   goes back here), wheel -> d-pad up / down, left click -> A. Pointing at a row of a menu list
//   moves the focus there with d-pad presses (forza3_menu_mouse.cpp, switch forza3_mouse_rows); a click on
//   another row waits for the focus to get there, then picks it.
// With no menu scene drawn at all (the intro and other movies), Return / Space / Escape press START instead
// (the movies skip on START, not A).
// Keys it doesn't take (R = BACK, V = Y, Tab = RB, Shift = LB, X = X, ...) keep their bindings.
// The mouse cursor is up only while a menu is and the mouse was used last (CursorState).
// While driving, nothing is taken: every key is its binding. Nothing changes with the switch off.

#include "forza3_keys.h"

#include <algorithm>
#include <cmath>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <iterator>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>

#include <rex/cvar.h>
#include <rex/input/active_device.h>
#include <rex/input/input.h>
#include <rex/input/mnk/mnk_input_driver.h>
#include <rex/logging.h>

#include "forza3_menu_mouse.h"
#include "forza3_pause.h"

REXCVAR_DECLARE(bool, mnk_mode);
REXCVAR_DECLARE(bool, mnk_mouse);
REXCVAR_DECLARE(bool, forza3_mouse_rows);

REXCVAR_DEFINE_BOOL(forza3_keyboard_menus, true, "Forza 3",
                    "In the menus the arrows / WASD move, Return / Space pick, Escape / Backspace / right "
                    "click go back, Q / E change pages; in races every key is its binding. Off = the "
                    "bindings everywhere");
REXCVAR_DEFINE_BOOL(forza3_debug_log_keys, false, "Forza 3/Debug",
                    "Log the keyboard layer's changes (driving / menus, menu buttons held)");

namespace forza3 {
namespace {

namespace mnk = rex::input::mnk;
using namespace rex::input;

std::atomic<bool> g_driving{false};
std::atomic<int64_t> g_last_scene_ms{0};  // when forza3_ui_scenes last finished a frame of scenes

int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}
std::once_flag g_thread_once;
std::mutex g_cursor_mutex;
std::function<void(bool)> g_cursor_switch;
int g_cursor_shown = -1;  // as last told to g_cursor_switch; -1 = not told yet


// START in the menus is M, or N where the player has put M on something that has no other key there; with both taken, none.
// Worked out when a binding changes (its setting is only safe to read there), read by this thread and the prompts'.
constexpr const char* kStartKeys[] = {"M", "N"};
constexpr const char* kNeededInMenus[] = {"keybind_y",            "keybind_back",         "keybind_lstick_press", "keybind_rstick_press",
                                          "keybind_left_trigger", "keybind_right_trigger", "keybind_rstick_up",    "keybind_rstick_down",
                                          "keybind_rstick_left",  "keybind_rstick_right"};
std::atomic<uint32_t> g_key_used[std::size(kStartKeys)] = {};  // by which of those, a bit for each
bool HasKey(std::string_view bind, std::string_view key) {
  for (size_t i = 0; i < bind.size();) {
    const size_t end = std::min(bind.find(',', i), bind.size());
    std::string_view one = bind.substr(i, end - i);
    while (!one.empty() && one.front() == ' ') one.remove_prefix(1);
    while (!one.empty() && one.back() == ' ') one.remove_suffix(1);
    if (one.size() == key.size() && std::equal(one.begin(), one.end(), key.begin(),
                                               [](char a, char b) { return (a & ~0x20) == (b & ~0x20); })) {
      return true;
    }
    i = end + 1;
  }
  return false;
}
void WatchBindings() {
  for (size_t n = 0; n < std::size(kNeededInMenus); ++n) {
    auto note = [n](std::string_view, std::string_view bind) {
      for (size_t k = 0; k < std::size(kStartKeys); ++k) {
        if (HasKey(bind, kStartKeys[k])) g_key_used[k].fetch_or(1u << n);
        else g_key_used[k].fetch_and(~(1u << n));
      }
    };
    rex::cvar::RegisterChangeCallback(kNeededInMenus[n], note);
    note({}, rex::cvar::GetFlagByName(kNeededInMenus[n]));
  }
}
// The key's place in kStartKeys, their number = none.
size_t StartKey() {
  size_t k = 0;
  while (k < std::size(kStartKeys) && g_key_used[k].load(std::memory_order_relaxed)) ++k;
  return k;
}

struct MenuKey {
  const char* key;
  uint16_t button;
};
constexpr MenuKey kMenuKeys[] = {
    {"Up", X_INPUT_GAMEPAD_DPAD_UP},         {"W", X_INPUT_GAMEPAD_DPAD_UP},
    {"Down", X_INPUT_GAMEPAD_DPAD_DOWN},     {"S", X_INPUT_GAMEPAD_DPAD_DOWN},
    {"Left", X_INPUT_GAMEPAD_DPAD_LEFT},     {"A", X_INPUT_GAMEPAD_DPAD_LEFT},
    {"Right", X_INPUT_GAMEPAD_DPAD_RIGHT},   {"D", X_INPUT_GAMEPAD_DPAD_RIGHT},
    {"Return", X_INPUT_GAMEPAD_A},           {"Space", X_INPUT_GAMEPAD_A},
    {"Escape", X_INPUT_GAMEPAD_B},           {"Backspace", X_INPUT_GAMEPAD_B},
    {"RMB", X_INPUT_GAMEPAD_B},              {"Q", X_INPUT_GAMEPAD_LEFT_SHOULDER},
    {"PageUp", X_INPUT_GAMEPAD_LEFT_SHOULDER}, {"E", X_INPUT_GAMEPAD_RIGHT_SHOULDER},
    {"PageDown", X_INPUT_GAMEPAD_RIGHT_SHOULDER}, {"WheelUp", X_INPUT_GAMEPAD_DPAD_UP},
    {"WheelDown", X_INPUT_GAMEPAD_DPAD_DOWN}, {"F", X_INPUT_GAMEPAD_X},
    {"M", X_INPUT_GAMEPAD_START},            {"N", X_INPUT_GAMEPAD_START},
    {"LMB", X_INPUT_GAMEPAD_A},
};

// Whether the mouse cursor should be up now (SetCursorSwitch).
class CursorState {
 public:
  void Update(int64_t now) {
    float x = 0, y = 0;
    if (mnk::PointerInWindow(&x, &y) && (std::fabs(x - x_) > 0.0005f || std::fabs(y - y_) > 0.0005f)) {
      // The first position is where the pointer happened to be: not a move.
      if (x_ >= 0) mouse_last_ = true;
      x_ = x;
      y_ = y;
    }
    for (const char* key : {"LMB", "RMB", "WheelUp", "WheelDown"}) {
      if (mnk::KeyDown(key)) mouse_last_ = true;
    }
    for (const MenuKey& k : kMenuKeys) {
      const std::string_view name = k.key;
      if (name != "LMB" && name != "RMB" && !name.starts_with("Wheel") && mnk::KeyDown(k.key)) mouse_last_ = false;
    }
    if (IsController(LastUsedInput())) mouse_last_ = false;
    const bool menu = !g_driving.load(std::memory_order_relaxed) &&
                      now - g_last_scene_ms.load(std::memory_order_relaxed) <= 300;
    // With the mouse on the camera the SDK keeps the pointer itself.
    if (REXCVAR_GET(mnk_mouse)) return;
    const int show = menu && mouse_last_ ? 1 : 0;
    std::lock_guard lock(g_cursor_mutex);
    if (g_cursor_switch && show != g_cursor_shown) {
      g_cursor_shown = show;
      if (REXCVAR_GET(forza3_debug_log_keys)) REXLOG_INFO("keys: mouse cursor {}", show ? "shown" : "hidden");
      g_cursor_switch(show != 0);
    }
  }

 private:
  bool mouse_last_ = false;
  float x_ = -1, y_ = -1;
};

void Loop() {
  bool menus_before = false;
  uint16_t last_held = 0;
  uint16_t pressed[std::size(kMenuKeys)] = {};  // the button each key pressed when it went down
  bool ignore[std::size(kMenuKeys)] = {};       // held across a switch: does nothing until let go
  bool taken[std::size(kMenuKeys)] = {};
  // Pointing (forza3_menu_mouse): the row to move to, the d-pad press under way, a click waiting for it.
  float last_px = -1, last_py = -1;
  uint32_t last_list = 0;
  int target = -1, steps = 0, focus_at_pulse = -1, stuck = 0;
  bool sideways = false, direct = false;
  // In a list whose items slide under the pointer, the item pointed at has moved to the middle: the pointer means
  // that one until it has itself moved half an item on.
  bool anchored = false, anchor_reached = false;
  double anchor_x = 0, anchor_y = 0;
  uint16_t pulse = 0;
  int64_t pulse_until = 0, next_pulse = 0, click_until = 0;
  auto go_to = [&](const PointedItem& p, float x, float y, float a) {
    target = p.index;
    steps = 0;
    stuck = 0;
    sideways = p.sideways;
    direct = p.direct;
    if (direct) next_pulse = 0;
    anchored = p.slides;
    anchor_reached = true;
    MenuUnits(x, y, a, &anchor_x, &anchor_y);
  };
  CursorState cursor;
  bool click_pending = false;
  int64_t no_clicks_until = 0;
  uint32_t last_question = 0;
  // A press is known to have worked, or not, only two notes of the list after it ended.
  uint32_t notes_after_pulse = 0;
  bool pulse_over = true;
  constexpr size_t kLmb = std::size(kMenuKeys) - 1;
  static_assert(std::string_view(kMenuKeys[kLmb].key) == "LMB");
  // A click that waited for the focus is over without picking: the button, still down, must not become an A now.
  auto drop_click = [&] {
    if (click_pending && pressed[kLmb]) {
      ignore[kLmb] = true;
      pressed[kLmb] = 0;
    }
    click_pending = false;
    target = -1;
  };
  while (true) {
    const bool on = REXCVAR_GET(forza3_keyboard_menus) && REXCVAR_GET(mnk_mode);
    // Our own pause menu reads keys and mouse from the window itself: nothing is pressed for the game then.
    const bool menus = on && !g_driving.load(std::memory_order_relaxed) && !PauseMenuUp();
    const bool switched = menus != menus_before;
    menus_before = menus;
    if (switched && REXCVAR_GET(forza3_debug_log_keys)) {
      REXLOG_INFO("keys: {}", menus ? "menu keys" : "driving keys");
    }
    uint16_t held = 0;
    const int64_t now = NowMs();
    cursor.Update(now);
    const bool pointing = menus && REXCVAR_GET(forza3_mouse_rows);
    float px = 0, py = 0, aspect = 0;
    const bool pointer = pointing && mnk::PointerInWindow(&px, &py, &aspect);
    // A new list (a menu opened, a page changed) under a resting pointer keeps its own focus: only a move
    // after it is seen points.
    const uint32_t list = pointing ? MenuListId() : 0;
    if (list != last_list) {
      last_list = list;
      if (pointer) {
        last_px = px;
        last_py = py;
      }
      drop_click();
      anchored = false;
    }
    if (pointer && list && (std::fabs(px - last_px) > 0.002f || std::fabs(py - last_py) > 0.002f)) {
      last_px = px;
      last_py = py;
      if (anchored) {
        double mx, my;
        MenuUnits(px, py, aspect, &mx, &my);
        if (std::fabs(mx - anchor_x) > 110.0 || std::fabs(my - anchor_y) > 90.0) anchored = false;
      }
      if (!anchored) {
        const PointedItem p = MenuItemUnderPointer(px, py, aspect);
        if (REXCVAR_GET(forza3_debug_log_keys)) {
          REXLOG_INFO("keys: pointer {:.3f} {:.3f} (aspect {:.3f}): item {} focus {} ({})", px, py, aspect, p.index,
                      p.focus, MenuListDescription());
        }
        if (p.hit == PointedItem::Hit::kItem) {
          if (click_pending && p.index != target) drop_click();  // the pointer has left the item clicked
          if (p.index != p.focus) {
            go_to(p, px, py, aspect);
          } else if (!click_pending) {  // else the click goes off below, once the focus is known to stay
            target = -1;
          }
        }
      }
    }
    if (!pointing) drop_click();
    // A new question: nothing that was meant for what was there before may answer it.
    if (const uint32_t question = QuestionSerial(); question != last_question) {
      last_question = question;
      if (QuestionUp()) {
        drop_click();
        if (pressed[kLmb]) {
          ignore[kLmb] = true;
          pressed[kLmb] = 0;
        }
        click_until = pulse_until = 0;
      }
    }
    const size_t start_key = StartKey();
    // No scene for a while: a movie (or a loading screen) is up.
    const bool movie = NowMs() - g_last_scene_ms.load(std::memory_order_relaxed) > 300;
    for (size_t i = 0; i < std::size(kMenuKeys); ++i) {
      const MenuKey& k = kMenuKeys[i];
      bool down = mnk::KeyDown(k.key);
      const bool lmb = std::string_view(k.key) == "LMB";
      // A left click picks only with the pointer over the game (not a click on another window).
      if (down && !pressed[i] && !ignore[i] && lmb) {
        float cx = 0, cy = 0, ca = 0;
        down = mnk::PointerInWindow(&cx, &cy, &ca);
        uint16_t button = 0;
        const QuestionHit question = down && menus ? QuestionUnderPointer(cx, cy, ca, &button) : QuestionHit::kNoQuestion;
        if (down && menus && now < no_clicks_until) {
          // The second click of a double click: the box it was meant for is gone, and what is there now didn't ask for it.
          if (REXCVAR_GET(forza3_debug_log_keys)) REXLOG_INFO("keys: click right after a prompt's, ignored");
          ignore[i] = true;
        } else if (question != QuestionHit::kNoQuestion) {
          // A click on one of its prompts presses that button, a click anywhere else nothing.
          drop_click();
          pressed[i] = pointing ? button : uint16_t(0);
          if (REXCVAR_GET(forza3_debug_log_keys)) {
            REXLOG_INFO("keys: click on a message box, button {:04X} (prompts{})", pressed[i], PromptsDescription());
          }
          if (pressed[i]) no_clicks_until = now + 400;
          else ignore[i] = true;  // until it is let go
        } else if (down && pointing) {
          // On another item than the focused one: go there first, then pick it. On none of a menu's items: nothing.
          // On a screen without a list ("press START") a click goes on.
          const PointedItem p = MenuItemUnderPointer(cx, cy, ca);
          const bool same = anchored && p.hit != PointedItem::Hit::kNoList;
          if (same ? !anchor_reached : p.hit == PointedItem::Hit::kNoItem) {
            if (REXCVAR_GET(forza3_debug_log_keys)) {
              REXLOG_INFO("keys: click on no item ({})", MenuListDescription());
            }
            ignore[i] = true;  // until it is let go
          } else if (same ? target >= 0 : p.hit == PointedItem::Hit::kItem && p.index != p.focus) {
            if (!same) go_to(p, cx, cy, ca);
            click_pending = true;
            pressed[i] = X_INPUT_GAMEPAD_A;  // held, but its A comes once the focus is there
            continue;
          }
        }
      } else if (down && !lmb && !ignore[i]) {
        if (target >= 0) drop_click();  // a key takes over from the pointer
        if (k.button & (X_INPUT_GAMEPAD_DPAD_UP | X_INPUT_GAMEPAD_DPAD_DOWN | X_INPUT_GAMEPAD_DPAD_LEFT | X_INPUT_GAMEPAD_DPAD_RIGHT)) {
          anchored = false;  // the list slides on: the pointer means what is under it again
        }
      }
      if (lmb && down && click_pending) {
        continue;
      }
      // A key held while the game goes from the race to a menu or back (Escape opening the pause menu)
      // did its job there: it does nothing here until it is let go (else Escape closes the menu again).
      if (switched && down) {
        ignore[i] = true;
      }
      if (!down) {
        ignore[i] = false;
        pressed[i] = 0;
      }
      const bool not_ours = k.button == X_INPUT_GAMEPAD_START &&
                            (start_key == std::size(kStartKeys) || std::string_view(k.key) != kStartKeys[start_key]);
      if (not_ours) down = false;
      const bool take = on && (menus || ignore[i]) && !not_ours;
      if (take != taken[i]) {
        mnk::TakeKey(k.key, take);
        taken[i] = take;
      }
      if (!menus || ignore[i] || !down) {
        continue;
      }
      // A key keeps the button it pressed until it is let go (a movie ending under it doesn't turn its
      // START into an A).
      if (!pressed[i]) {
        const bool skip = movie && (k.button == X_INPUT_GAMEPAD_A || k.button == X_INPUT_GAMEPAD_B) &&
                          std::string_view(k.key) != "RMB";
        pressed[i] = skip ? uint16_t(X_INPUT_GAMEPAD_START) : k.button;
      }
      held |= pressed[i];
    }
    // Move the focus to the pointed row one press at a time, re-reading where it is after each: the list is noted before the
    // game acts on a frame's input, so what a press did shows in the second note after it.
    if (!pulse_over && now >= pulse_until) {
      pulse_over = true;
      notes_after_pulse = MenuListNotes();
    }
    const bool settled = pulse_over && (steps == 0 || MenuListNotes() - notes_after_pulse >= 2);
    if (target >= 0) {
      const int focus = MenuListFocus();
      if (focus < 0 || steps > 32) {
        drop_click();  // not reached
        anchored = false;
      } else if (focus == target) {
        if (settled) {
          if (click_pending && !QuestionUp()) click_until = now + 80;
          click_pending = false;
          target = -1;
        }
      } else if (settled && now >= next_pulse) {
        // A row the focus can't reach (an empty one, a greyed-out one the game skips past) or a list that
        // wrapped: stop when a press didn't bring the focus nearer.
        // Away (the list wrapped, or skipped over it) stops at once; no nearer twice (stuck) too.
        if (steps > 0) {
          const int now_off = std::abs(target - focus), before_off = std::abs(target - focus_at_pulse);
          stuck = now_off > before_off ? 2 : now_off == before_off ? stuck + 1 : 0;
        }
        if (stuck >= 2) {
          drop_click();
          anchor_reached = false;
          stuck = 0;
        } else {
          focus_at_pulse = focus;
          if (direct) {
            RequestFocus(list, target);  // a grid goes there at once; asked again until it has
            stuck = 0;
            notes_after_pulse = MenuListNotes();
          } else {
            pulse = target > focus ? (sideways ? X_INPUT_GAMEPAD_DPAD_RIGHT : X_INPUT_GAMEPAD_DPAD_DOWN)
                                   : (sideways ? X_INPUT_GAMEPAD_DPAD_LEFT : X_INPUT_GAMEPAD_DPAD_UP);
            pulse_until = now + 40;
            pulse_over = false;
          }
          next_pulse = now + 100;
          ++steps;
        }
      }
    }
    if (now < pulse_until) held |= pulse;
    if (now < click_until) held |= X_INPUT_GAMEPAD_A;
    if (held != last_held) {
      mnk::HoldButtons(held);
      if (REXCVAR_GET(forza3_debug_log_keys)) {
        REXLOG_INFO("keys: menu buttons {:04X}", held);
      }
      last_held = held;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(4));
  }
}

}  // namespace

void StartKeyboardLayer() {
  std::call_once(g_thread_once, [] {
    WatchBindings();
    std::thread(Loop).detach();
  });
}

void SetDrivingOnScreen(bool driving) {
  StartKeyboardLayer();
  g_last_scene_ms.store(NowMs(), std::memory_order_relaxed);
  if (g_driving.exchange(driving, std::memory_order_relaxed) != driving &&
      REXCVAR_GET(forza3_debug_log_keys)) {
    REXLOG_INFO("keys: {}", driving ? "driving on screen" : "driving off screen");
  }
}

std::string_view MenuStartKey() {
  const size_t k = StartKey();
  return k < std::size(kStartKeys) ? kStartKeys[k] : "";
}

void SetCursorSwitch(std::function<void(bool)> show) {
  std::lock_guard lock(g_cursor_mutex);
  g_cursor_switch = std::move(show);
  g_cursor_shown = -1;
}

bool DrivingOnScreen() { return g_driving.load(std::memory_order_relaxed); }

}  // namespace forza3
