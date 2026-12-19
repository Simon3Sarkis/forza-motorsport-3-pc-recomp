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
//   the SDK's settings menu), wheel -> d-pad up / down, left click -> A. Pointing at a row of a menu list
//   moves the focus there with d-pad presses (forza3_menu_mouse.cpp, switch forza3_mouse_rows); a click on
//   another row waits for the focus to get there, then picks it.
// With no menu scene drawn at all (the intro and other movies), Return / Space / Escape press START instead
// (the movies skip on START, not A).
// Keys it doesn't take (R = BACK, V = Y, Tab = RB, Shift = LB, X = X, ...) keep their bindings.
// While driving, nothing is taken: every key is its binding. Nothing changes with the switch off.

#include "forza3_keys.h"

#include <cmath>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <iterator>
#include <mutex>
#include <string_view>
#include <thread>

#include <rex/cvar.h>
#include <rex/input/input.h>
#include <rex/input/mnk/mnk_input_driver.h>
#include <rex/logging.h>

#include "forza3_menu_mouse.h"

REXCVAR_DECLARE(bool, mnk_mode);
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
    {"LMB", X_INPUT_GAMEPAD_A},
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
  uint16_t pulse = 0;
  int64_t pulse_until = 0, next_pulse = 0, click_until = 0;
  bool click_pending = false;
  while (true) {
    const bool on = REXCVAR_GET(forza3_keyboard_menus) && REXCVAR_GET(mnk_mode);
    const bool menus = on && !g_driving.load(std::memory_order_relaxed);
    const bool switched = menus != menus_before;
    menus_before = menus;
    if (switched && REXCVAR_GET(forza3_debug_log_keys)) {
      REXLOG_INFO("keys: {}", menus ? "menu keys" : "driving keys");
    }
    uint16_t held = 0;
    const int64_t now = NowMs();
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
      target = -1;
    }
    if (pointer && list && (std::fabs(px - last_px) > 0.002f || std::fabs(py - last_py) > 0.002f)) {
      last_px = px;
      last_py = py;
      int row = -1, focus = -1;
      const bool hit = MenuRowUnderPointer(px, py, aspect, &row, &focus);
      if (REXCVAR_GET(forza3_debug_log_keys)) {
        REXLOG_INFO("keys: pointer {:.3f} {:.3f} (aspect {:.3f}): row {} focus {} ({})", px, py, aspect,
                    hit ? row : -1, hit ? focus : MenuListFocus(), MenuListDescription());
      }
      if (hit && row != focus) {
        target = row;
        steps = 0;
        stuck = 0;
      } else if (row >= 0 && row == focus) {
        target = -1;
      }
    }
    if (!pointing) {
      target = -1;
      click_pending = false;
    }
    // No scene for a while: a movie (or a loading screen) is up.
    const bool movie = NowMs() - g_last_scene_ms.load(std::memory_order_relaxed) > 300;
    for (size_t i = 0; i < std::size(kMenuKeys); ++i) {
      const MenuKey& k = kMenuKeys[i];
      bool down = mnk::KeyDown(k.key);
      const bool lmb = std::string_view(k.key) == "LMB";
      // A left click picks only with the pointer over the game (not a click on another window).
      if (down && !pressed[i] && lmb) {
        float cx = 0, cy = 0, ca = 0;
        down = mnk::PointerInWindow(&cx, &cy, &ca);
        // On another row than the focused one: go there first, then pick it.
        int row = -1, focus = -1;
        if (down && pointing && MenuRowUnderPointer(cx, cy, ca, &row, &focus) && row != focus) {
          target = row;
          steps = 0;
          click_pending = true;
          pressed[i] = X_INPUT_GAMEPAD_A;  // held, but its A comes once the focus is there
          continue;
        }
      } else if (down && !lmb && target >= 0 && !ignore[i]) {
        target = -1;  // a key takes over from the pointer
        click_pending = false;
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
      const bool take = on && (menus || ignore[i]);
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
    // Move the focus to the pointed row one press at a time, re-reading where it is after each.
    if (target >= 0) {
      const int focus = MenuListFocus();
      if (focus < 0 || focus == target || steps > 32) {
        if (focus == target && click_pending) {
          click_until = now + 80;
        }
        target = -1;
        click_pending = false;
      } else if (now >= next_pulse) {
        // A row the focus can't reach (an empty one, a greyed-out one the game skips past) or a list that
        // wrapped: stop when a press didn't bring the focus nearer.
        // Away (the list wrapped, or skipped over it) stops at once; no nearer twice (stuck) too.
        if (steps > 0) {
          const int now_off = std::abs(target - focus), before_off = std::abs(target - focus_at_pulse);
          stuck = now_off > before_off ? 2 : now_off == before_off ? stuck + 1 : 0;
        }
        if (stuck >= 2) {
          target = -1;
          click_pending = false;
          stuck = 0;
        }
      }
      if (target >= 0 && now >= next_pulse) {
        focus_at_pulse = focus;
        pulse = target > focus ? X_INPUT_GAMEPAD_DPAD_DOWN : X_INPUT_GAMEPAD_DPAD_UP;
        pulse_until = now + 40;
        next_pulse = now + 100;
        ++steps;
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
  std::call_once(g_thread_once, [] { std::thread(Loop).detach(); });
}

void SetDrivingOnScreen(bool driving) {
  StartKeyboardLayer();
  g_last_scene_ms.store(NowMs(), std::memory_order_relaxed);
  if (g_driving.exchange(driving, std::memory_order_relaxed) != driving &&
      REXCVAR_GET(forza3_debug_log_keys)) {
    REXLOG_INFO("keys: {}", driving ? "driving on screen" : "driving off screen");
  }
}

bool DrivingOnScreen() { return g_driving.load(std::memory_order_relaxed); }

}  // namespace forza3
