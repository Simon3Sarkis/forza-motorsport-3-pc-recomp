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

#include <cstdint>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/func.h>

#include "generated/default/forza3_init.h"
#include "forza3_frame_pacing.h"

REXCVAR_DEFINE_BOOL(forza3_full_rate_scenes, true, "Forza 3",
                    "Scenes the game draws at 30 FPS (pre-race, countdown, some menus) run at the full "
                    "frame rate (off = 30 FPS there, as on the console). Applies at the next start.")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

// Read by the SDK's settings model (Frame pacing row: Console / Smooth).
REXCVAR_DEFINE_BOOL(smooth_frame_pacing, true, "Forza 3",
                    "A frame that misses its vblank is shown at once instead of waiting for the next one "
                    "(off = as on the console: a late frame waits a whole refresh)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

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
namespace {
bool g_double_vblank = false;
}

REX_HOOK_RAW(sub_824B2C80) {
  if (g_double_vblank && ctx.r4.u32 <= 1) {
    ctx.r4.u64 = 2;
  }
  __imp__sub_824B2C80(ctx, base);
}

namespace forza3 {
// Called before the runtime starts (Forza3App::OnPreSetup): the vblank rate is read once at start.
void ApplyFrameRateSettings() {
  g_double_vblank = REXCVAR_GET(forza3_full_rate_scenes);
  rex::cvar::SetFlagByName("vblank_rate_multiplier", g_double_vblank ? "2" : "1");
  REXLOG_INFO("forza3: full-rate scenes {} (guest vblank x{})", g_double_vblank ? "on" : "off",
              g_double_vblank ? 2 : 1);
}
}  // namespace forza3

REX_HOOK_RAW(sub_824AEBF0) {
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
