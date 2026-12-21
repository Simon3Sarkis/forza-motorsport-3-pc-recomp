// forza3 - the render thread's wait for the GPU, with a pause between checks (Linux: on; Windows: stock).
//
// D3D waits for a GPU fence by spinning: sub_824B4F78 (wait until the fence the GPU writes back reaches a value)
// calls sub_824AAA68 until it returns 0. One call is 32 `db16cyc` (on the console ~512 cycles of the thread
// giving its core's issue slots to the other hardware thread; nothing in the recompiled code), then the state
// checks and the 5 s GPU-hang timeout; 1 = keep waiting. On the Steam Deck the render thread spends ~80 % of its
// samples in this loop (dks1, NOTES "Steam Deck, native build") while the SDK's command thread is the bottleneck:
// a whole core spinning, power the GPU's clock then lacks under the APU limit.
//
//   forza3_fence_wait_pause_us   -1: stock (spin). 0: yield the thread after each check. N > 0: sleep N us.
//
// Linux default 100: on the Steam Deck the race takes 11.1 W instead of 13.5 at the same 59.7 FPS (NOTES "Deck power:
// the GPU wait"). Windows stays stock: its shortest sleep is about 0.5 ms, which slowed Top Spin 3 down.

#include <chrono>
#include <thread>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/ppc/func.h>

#include "generated/default/forza3_init.h"

#if defined(_WIN32)
#define FORZA3_FENCE_PAUSE_DEFAULT -1
#else
#define FORZA3_FENCE_PAUSE_DEFAULT 100
#endif

REXCVAR_DEFINE_INT32(forza3_fence_wait_pause_us, FORZA3_FENCE_PAUSE_DEFAULT, "Forza 3",
                     "The render thread's GPU fence wait: -1 spins as the game does, 0 yields the thread after "
                     "each check, N sleeps N microseconds (less power on a power-limited PC or Steam Deck)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REX_HOOK_RAW(sub_824AAA68) {
  __imp__sub_824AAA68(ctx, base);
  const int32_t pause_us = REXCVAR_GET(forza3_fence_wait_pause_us);
  if (pause_us < 0 || ctx.r3.u32 == 0) return;  // stock, or the wait is over / timed out
  if (pause_us == 0) {
    std::this_thread::yield();
  } else {
    std::this_thread::sleep_for(std::chrono::microseconds(pause_us));
  }
}
