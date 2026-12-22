// forza3 - frame pacing: the scenes the game draws at 30 FPS, and late frames.
//
// sub_824AEBF0 is the XDK D3D swap interrupt (the same library code FIFA Street 3 hooks as sub_8250A518).
// r3 = new front buffer page (bits 12-31) | swap interval (bits 8-11) | "present immediate threshold" (0-7,
// percent of a vblank period). The flip happens at last flip vblank + interval; a frame later than that
// flips at once only while it is less than `threshold` % into the vblank, else it waits for the next one.
// - The game asks interval 2 (30 FPS) for the pre-race shots, the countdown and the first seconds of the
//   race, and some menus; 1 elsewhere. Measured 2026-12-17 (spd60 / spd120, NOTES "Frame rate"): the race
//   clock follows real time at a 120 Hz guest vblank (10.0 s per 10 s), so the game keeps its speed when it
//   is shown more often.
// - The game leaves the threshold at 0: a frame 0.1 ms late waits a whole vblank, which at 120+ FPS turns
//   a steady rate into a 1-2-1 refresh pattern.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/func.h>

#include <atomic>

#include "generated/default/forza3_init.h"
#include "forza3_frame_pacing.h"
#include "forza3_stall_sampler.h"

REXCVAR_DEFINE_BOOL(forza3_full_rate_scenes, true, "Forza 3",
                    "Scenes the game draws at 30 FPS (pre-race, countdown, some menus) run at the full "
                    "frame rate (off = 30 FPS there, as on the console)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

// Read by the SDK's settings model (Frame pacing row: Console / Smooth).
REXCVAR_DEFINE_BOOL(smooth_frame_pacing, true, "Forza 3",
                    "A frame that misses its vblank is shown at once instead of waiting for the next one "
                    "(off = as on the console: a late frame waits a whole refresh)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

// NOTES "Uncapped": with it and 360 updates a second the car is as fast as at 60 (without: 1.2 % slower at a crawl).
REXCVAR_DEFINE_BOOL(forza3_even_frame_time, true, "Forza 3",
                    "Above 60 FPS, the game's time step is the real frame time instead of whole "
                    "milliseconds (8, 8, 9 ms at 120 FPS). At 60 and below nothing changes (off = as the game does it)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

// Off: on the Steam Deck it lost 2 FPS and doubled the late frames (NOTES "The game's updates run twice a frame").
REXCVAR_DEFINE_BOOL(forza3_single_update, false, "Forza 3",
                    "With full-rate scenes, the game updates once per frame at a fixed frame rate, as on the console "
                    "(off = twice in races up to 180 FPS; above that always once: 480 updates a second made the "
                    "car about 1 % slow)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_BOOL(forza3_unlocked_menus, false, "Forza 3",
                    "The Unlocked frame rate also holds in menus and before the first one (thousands of frames a "
                    "second there). Off = at most 180 FPS in them, Unlocked in races")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_BOOL(forza3_log_frame_time, false, "Forza 3/Debug",
                    "Log the game's time step every 600 frames: smallest, largest, mean change from one frame "
                    "to the next, and the sum against the real time");

REXCVAR_DEFINE_BOOL(forza3_log_swap_interval, false, "Forza 3/Debug",
                    "Log each change of the swap interval and threshold the game asks for");

// sub_824B2C80: D3D's present interval setter (device + 13596 = r4: 0 / 1 = every vblank, 2 = every
// second one, 4 = every third, 0x80000000 = immediate); D3D's Swap (sub_824AEE50) turns it into the
// interval above. Changing it here keeps the CPU and GPU sides of D3D in agreement: changing only the
// swap interrupt's interval stalled for seconds and left the race at 30 FPS (fr60a).
//
// The interval alone is not what holds those scenes at 30: capped to 1 they stayed at 30 with the GPU
// idle ~28 ms a frame waiting for the CPU (fr60b), and making the game's own vblank callback
// (sub_822580C8, which wakes its main loop every vblank or every second one) wake every vblank changed
// nothing either (fr60d/f). Something else in the game waits two vblanks there. At a 120 Hz guest vblank
// they ran at 60 at their normal speed (fr120a: the race started at the same moment). So with
// forza3_full_rate_scenes the guest vblank runs at twice the frame rate (SDK vblank_rate_multiplier = 2)
// and interval 1 becomes 2: the race stays at the chosen rate, the 30 FPS scenes reach it.
//
// The setter only stores r4 at device + 13596. Switched while the game runs, the multiplier changes at
// once (the SDK's vblank follows it) and the stored interval is redone from the game's last request on
// the game's next swap (below), so the two change together.
namespace {
std::atomic<bool> g_double_vblank{false};
std::atomic<bool> g_unlocked{false};
std::atomic<bool> g_menus{true};  // a menu is up, or nothing yet (boot): SetMenusOnScreen
std::atomic<bool> g_held{true};   // Unlocked, but held at the guest vblank's 180 because of g_menus
std::atomic<bool> g_interval_stale{false};
std::atomic<uint32_t> g_device{0};
std::atomic<uint32_t> g_requested_interval{1};

// Unlocked (SDK frame_rate_unlocked): D3D's own "immediate" interval, which reaches the swap interrupt as 0:
// each frame is flipped when the GPU gets to it. The guest vblank still wakes the main loop, 360 times a second
// (game_unlocked_guest_rate 180, two a frame with full-rate scenes), so that is the most it can draw. In menus and
// while booting the game also swaps outside that loop, 4000 to 7000 times a second (u3_720_off_r2): there the
// interval stays as for a fixed 180.
constexpr uint32_t kIntervalImmediate = 0x80000000u;

uint32_t HostInterval(uint32_t requested) {
  if (g_unlocked.load() && !g_held.load() && (requested <= 1 || g_double_vblank.load())) {
    return kIntervalImmediate;
  }
  return g_double_vblank.load() && requested <= 1 ? 2 : requested;
}

void ApplyFullRateScenes() {
  const bool on = REXCVAR_GET(forza3_full_rate_scenes);
  rex::cvar::SetFlagByName("vblank_rate_multiplier", on ? "2" : "1");
  if (g_double_vblank.exchange(on) != on) {
    g_interval_stale = true;
  }
  REXLOG_INFO("forza3: full-rate scenes {} (guest vblank x{})", on ? "on" : "off", on ? 2 : 1);
}

void ApplyUnlocked() {
  const bool on = rex::cvar::Query<bool>("frame_rate_unlocked");
  if (g_unlocked.exchange(on) != on) {
    g_interval_stale = true;
    REXLOG_INFO("forza3: frame rate {}", on ? "unlocked" : "held");
  }
}

// The time step for this update, for rates where the game would use whole milliseconds. As the game does it for
// 60 (sub_821F5DE8): an update close to a whole number of guest vblanks (which wake the main loop) counts as exactly
// that long, and the difference is carried until it is worth a correction, so the sum always follows the real time.
double EvenFrameTime(double game_seconds, uint32_t game_ms) {
  using clock = std::chrono::steady_clock;
  static clock::time_point last{};
  static double carry = 0.0;
  const auto now = clock::now();
  const double real = std::chrono::duration<double>(now - last).count();
  last = now;
  // 16 and 17 ms are the game's own 1/59.94 s. Far from the game's clock: the game was held (a menu, a load) or
  // its limit applied (over 4 s counts as 16 ms).
  if (game_ms == 16 || game_ms == 17 || std::abs(real - game_seconds) > 0.0025) {
    carry = 0.0;
    return game_seconds;
  }
  // The SDK's own limits for the guest vblank.
  const double vblank = std::clamp(rex::cvar::Query<double>("video_mode_refresh_rate"), 24.0, 240.0) *
                        (g_double_vblank.load(std::memory_order_relaxed) ? 2.0 : 1.0);
  const double period = std::max(std::round(real * vblank), 1.0) / vblank;
  const double near = std::min(0.001, 0.25 / vblank);
  carry += real - period;
  if (std::abs(real - period) <= near && std::abs(carry) <= near) {
    return period;
  }
  const double step = std::max(period + carry, 0.0001);
  carry = 0.0;
  return step;
}

void LogFrameTime(double step) {
  using clock = std::chrono::steady_clock;
  static clock::time_point start{};
  static double low = 1.0, high = 0.0, change = 0.0, sum = 0.0, last = 0.0;
  static uint32_t frames = 0;
  const auto now = clock::now();
  if (frames) {
    low = std::min(low, step);
    high = std::max(high, step);
    change += std::abs(step - last);
    sum += step;
  } else {
    start = now;
  }
  last = step;
  if (++frames > 600) {
    REXLOG_INFO("forza3: time step {:.3f} to {:.3f} ms, mean change {:.3f} ms, {:.3f} s counted in {:.3f} s",
                low * 1000.0, high * 1000.0, change / 600.0 * 1000.0, sum,
                std::chrono::duration<double>(now - start).count());
    low = 1.0;
    high = change = sum = 0.0;
    frames = 0;
  }
}
}  // namespace

REX_HOOK_RAW(sub_824B2C80) {
  g_device = ctx.r3.u32;
  g_requested_interval = ctx.r4.u32;
  ctx.r4.u64 = HostInterval(ctx.r4.u32);
  __imp__sub_824B2C80(ctx, base);
}

namespace forza3 {
void SetMenusOnScreen(bool menus) { g_menus.store(menus, std::memory_order_relaxed); }

// Before the runtime starts (Forza3App::OnPreSetup), and again whenever forza3_full_rate_scenes changes.
void ApplyFrameRateSettings() {
  ApplyFullRateScenes();
  ApplyUnlocked();
  static bool registered = false;
  if (!registered) {
    registered = true;
    rex::cvar::RegisterChangeCallback("forza3_full_rate_scenes", [](std::string_view, std::string_view) { ApplyFullRateScenes(); });
    rex::cvar::RegisterChangeCallback("frame_rate_unlocked", [](std::string_view, std::string_view) { ApplyUnlocked(); });
  }
}
}  // namespace forza3

// The game's vblank callback: wakes the main loop (its event at 0x82C21C34) every vblank in races, every second one
// in the 30 FPS scenes, counting them at 0x82C21C3C (0 after each wake). With forza3_full_rate_scenes there are two
// vblanks a frame, so a race updated twice per frame drawn: 120 times a second at 60 FPS (g_60, 2026-12-21). Here
// the first vblank after a wake only counts; the game's own code wakes the loop at the second in every scene.
// Unlocked keeps every vblank: there the updates have to keep ahead of the frames drawn.
REX_HOOK_RAW(sub_822580C8) {
  constexpr uint32_t kVblankCount = 0x82C21C3C;
  // Above 180 always: 480 updates a second slowed the car by 1.1 % at a crawl (g_240, NOTES "Uncapped").
  const bool once = REXCVAR_GET(forza3_single_update) || rex::cvar::Query<double>("video_mode_refresh_rate") > 180.5;
  if (once && g_double_vblank.load(std::memory_order_relaxed) &&
      !(g_unlocked.load(std::memory_order_relaxed) && !g_held.load(std::memory_order_relaxed)) &&
      REX_LOAD_U32(kVblankCount) == 0) {
    REX_STORE_U32(kVblankCount, 1);
    REX_STORE_U32(kVblankCount + 4, uint32_t(REX_QUERY_TIMEBASE()));  // the last vblank's time (sub_822BA3F0 reads it)
    return;
  }
  __imp__sub_822580C8(ctx, base);
}

// The main loop (sub_821F5DE8) asks this right after it has turned the frame's milliseconds (r30) into its time
// step (f31); 0 = the normal case, where it rounds 16 and 17 ms to 1/59.94 s and uses anything else as it is.
REX_HOOK_RAW(sub_821F6AF8) {
  const bool frame_step = uint32_t(ctx.lr) == 0x821F6004;
  __imp__sub_821F6AF8(ctx, base);
  if (!frame_step || (ctx.r3.u32 & 0xFF)) {
    return;
  }
  const double even = EvenFrameTime(ctx.f31.f64, ctx.r30.u32);  // always asked, so it knows the last frame
  if (REXCVAR_GET(forza3_even_frame_time) &&
      (g_unlocked.load(std::memory_order_relaxed) || rex::cvar::Query<double>("video_mode_refresh_rate") > 60.5)) {
    ctx.f31.f64 = double(float(even));
  }
  if (REXCVAR_GET(forza3_log_frame_time)) {
    LogFrameTime(ctx.f31.f64);
  }
}

REX_HOOK_RAW(sub_824AEBF0) {
  forza3::NoteSwap();
  const bool held = g_menus.load(std::memory_order_relaxed) && !REXCVAR_GET(forza3_unlocked_menus);
  if (g_held.exchange(held) != held && g_unlocked.load()) {
    g_interval_stale = true;
  }
  if (g_interval_stale.exchange(false)) {
    if (const uint32_t device = g_device.load()) {
      REX_STORE_U32(device + 13596, HostInterval(g_requested_interval.load()));
    }
  }
  uint32_t value = ctx.r3.u32;
  if (REXCVAR_GET(forza3_log_swap_interval)) {
    static uint32_t last = ~0u;
    static uint32_t count = 0;
    ++count;
    if ((value & 0xFFF) != last) {
      REXLOG_INFO("forza3: swap {} interval {} threshold {} (was 0x{:03X})", count, (value >> 8) & 0xF,
                  value & 0xFF, last);
      last = value & 0xFFF;
    }
  }
  if (REXCVAR_GET(smooth_frame_pacing)) {
    value = (value & ~0xFFu) | 100u;
  }
  ctx.r3.u64 = value;
  __imp__sub_824AEBF0(ctx, base);
}
