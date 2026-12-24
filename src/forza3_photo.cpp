// forza3 - photos: the picture the game saves has to be in the console's memory (switch: forza3_photo_readback).
//
// To save a photo the render thread reads the finished picture (the front buffer) with the CPU and packs it as a JPG
// (sub_822B4798, at the end of the frame function sub_822BA3F0; asked for by sub_822B2850, which sets a flag that the next
// frame takes). On the console the GPU's copies land in that memory. The SDK leaves them on the GPU by default, so the photo
// would be made from whatever the memory held. Here every copy up to the front buffer's size goes to the CPU too, from the
// request until the save is done; each one waits for the GPU, which costs a moment while the photo is taken.
// Doing that all the time (1280x720 in readback_resolve_force_size) would cost it in every frame.
// The photos' two thumbnails (416x234, 224x126) have sizes of their own: config/forza3.runtime.toml.
// Read in the code (2026-12-23), NOT RUN YET. NOTES.md, "Photos".

#include <mutex>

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
constexpr int kWait = 120;  // frames, in case no save comes
std::mutex g_mutex;
bool g_on = false;
int g_waited = 0;

void Off(const char* why) {
  rex::cvar::SetFlagByName(kSwitch, "0");
  g_on = false;
  REXLOG_INFO("photo: {}", why);
}
}  // namespace

// A photo is asked for (any thread).
REX_HOOK_RAW(sub_822B2850) {
  if (REXCVAR_GET(forza3_photo_readback)) {
    std::lock_guard lock(g_mutex);
    g_waited = 0;
    if (!g_on) {
      g_on = rex::cvar::SetFlagByName(kSwitch, kFrontBuffer);
      if (g_on) REXLOG_INFO("photo: asked for, pictures go to memory");
      else REXLOG_ERROR("photo: FAILED, the GPU plugin has no {}", kSwitch);
    }
  }
  __imp__sub_822B2850(ctx, base);
}

// The save: it locks the front buffer, which waits for the GPU, and reads it.
REX_HOOK_RAW(sub_822B4798) {
  __imp__sub_822B4798(ctx, base);
  std::lock_guard lock(g_mutex);
  if (g_on) Off("saved from the copied picture");
  else REXLOG_WARN("photo: saved from memory the picture was not copied to");
}

// The render thread's frame, called once for each of its stages (r4 = 1 to 5): 5 takes the request over, 2 draws the end of the
// picture and saves.
REX_HOOK_RAW(sub_822BA3F0) {
  const uint32_t stage = ctx.r4.u32;
  __imp__sub_822BA3F0(ctx, base);
  if (stage != 2) return;
  std::lock_guard lock(g_mutex);
  if (g_on && ++g_waited >= kWait) Off("no save came, copying ends");
}
