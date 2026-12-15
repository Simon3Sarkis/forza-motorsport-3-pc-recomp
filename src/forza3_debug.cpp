// forza3 - testing aids (no effect on the game unless used).
//
// renderdoc_capture: when the game was started under RenderDoc (renderdoccmd capture ...), capture the next
// frame. Input scripts fire it at a chosen moment with `set renderdoc_capture 1`.

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ui/renderdoc_api.h>

namespace {
void TriggerRenderDocCapture() {
  auto api = rex::ui::RenderDocAPI::CreateIfConnected();
  if (!api) {
    REXLOG_WARN("forza3: renderdoc_capture: RenderDoc is not attached");
    return;
  }
  api->api_1_0_0()->TriggerCapture();
  REXLOG_INFO("forza3: renderdoc_capture: next frame will be captured");
}
}  // namespace

REXCVAR_DEFINE_COMMAND(renderdoc_capture, []() { TriggerRenderDocCapture(); }, "Forza 3",
                       "Testing: capture the next frame in RenderDoc (when started under RenderDoc)");
