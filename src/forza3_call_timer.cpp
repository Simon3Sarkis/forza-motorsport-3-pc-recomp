// forza3 - testing: how long some of the game's own calls take, to find what a slow frame waited on.
//
// With forza3_debug_slow_calls_ms > 0, every call to the functions below that takes at least that long is
// logged with the guest thread and the time ("[slow call]"), to be matched with the frame timing log. The
// functions: the game's heap (its allocator's critical-section paths and the CRT allocation path that can ask
// the kernel for memory), the kernel memory request itself, and the game's own wait (NtWaitForSingleObjectEx).
// Off by default; for test runs only (NOTES "Stutter and frame pacing").

#include <chrono>
#include <cstdint>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/func.h>
#include <rex/system/xthread.h>

#include "generated/default/forza3_init.h"

REXCVAR_DEFINE_INT32(forza3_debug_slow_calls_ms, 0, "Forza 3/Debug",
                     "Testing: log every call of the game's heap, memory and wait functions that takes at least "
                     "this many ms, with its thread (0 = off)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace {
int64_t NowUs() {
  return std::chrono::duration_cast<std::chrono::microseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}
uint32_t ThreadId() {
  auto* t = rex::system::XThread::GetCurrentThread();
  return t ? t->thread_id() : 0;
}
}  // namespace

#define FORZA3_TIMED(fn, what)                                                                        \
  REX_HOOK_RAW(fn) {                                                                                  \
    const int32_t limit_ms = REXCVAR_GET(forza3_debug_slow_calls_ms);                                \
    if (limit_ms <= 0) {                                                                              \
      __imp__##fn(ctx, base);                                                                         \
      return;                                                                                         \
    }                                                                                                 \
    const uint32_t r3 = ctx.r3.u32, r4 = ctx.r4.u32, lr = uint32_t(ctx.lr);                           \
    const int64_t t0 = NowUs();                                                                       \
    __imp__##fn(ctx, base);                                                                           \
    const int64_t us = NowUs() - t0;                                                                  \
    if (us >= int64_t(limit_ms) * 1000) {                                                             \
      REXLOG_INFO("[slow call] " #fn " ({}) {:.1f} ms thread {:08X} from {:08X} r3 {:08X} r4 {:08X}", \
                  what, us / 1000.0, ThreadId(), lr, r3, r4);                                         \
    }                                                                                                 \
  }

FORZA3_TIMED(sub_821F29C0, "heap, locked")
FORZA3_TIMED(sub_821F2928, "heap, locked")
FORZA3_TIMED(sub_821F2898, "heap, locked")
FORZA3_TIMED(sub_825305A8, "CRT allocation")
FORZA3_TIMED(sub_8252C700, "kernel memory request")
FORZA3_TIMED(sub_821E59D0, "wait")
FORZA3_TIMED(sub_821FC878, "worker")
