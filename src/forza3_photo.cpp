// forza3 - photos: the picture the game saves has to be in the console's memory (switch: forza3_photo_readback).
//
// To save a photo the render thread reads the finished picture (the front buffer) with the CPU and packs it as a JPG
// (sub_822B4798, at the end of the frame function sub_822BA3F0; asked for by sub_822B2850, which sets a flag that the next
// frame takes). On the console the GPU's copies land in that memory. The SDK leaves them on the GPU by default, so the photo
// would be made from whatever the memory held. Here every copy up to the front buffer's size goes to the CPU too, from the
// request until the frame after it is done; each one waits for the GPU, which costs a moment while the photo is taken.
// Doing that all the time (1280x720 in readback_resolve_force_size) would cost it in every frame.
// The photos' two thumbnails (416x234, 224x126) have sizes of their own: config/forza3.runtime.toml.
// Read in the code (2026-12-23), NOT RUN YET. NOTES.md, "Photos".

#include <atomic>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/func.h>

#include "generated/default/forza3_init.h"

REXCVAR_DEFINE_BOOL(forza3_photo_readback, true, "Forza 3",
                    "Photos: copy the finished picture to the console's memory while one is taken, as the console does. Off = "
                    "the saved photo is made from old memory")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace {
constexpr const char* kSwitch = "native_render_force_resolve_readback_max_length";  // in the GPU plugin
// The front buffer: 0x398000 bytes, in a race in two bands.
constexpr const char* kFrontBuffer = "4194304";
// The frame being drawn when a photo is asked for ends first, the next one saves it, one more to be sure.
constexpr int kFrames = 3;
std::atomic<int> g_frames{0};
}  // namespace

REX_HOOK_RAW(sub_822B2850) {
  if (REXCVAR_GET(forza3_photo_readback)) {
    if (!g_frames.exchange(kFrames)) {
      const bool ok = rex::cvar::SetFlagByName(kSwitch, kFrontBuffer);
      REXLOG_INFO("photo: asked for, the picture goes to memory{}", ok ? "" : " (FAILED: no such switch)");
    }
  }
  __imp__sub_822B2850(ctx, base);
}

REX_HOOK_RAW(sub_822BA3F0) {
  __imp__sub_822BA3F0(ctx, base);
  if (g_frames.load(std::memory_order_relaxed) > 0 && g_frames.fetch_sub(1) == 1) {
    rex::cvar::SetFlagByName(kSwitch, "0");
    REXLOG_INFO("photo: done");
  }
}
