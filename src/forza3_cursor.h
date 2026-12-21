// Forza Motorsport 3's menu cursor: flat and hard-edged, the header's dark grey with the focus bar's orange-red.
// Drawn from code, no game art.
#pragma once
#include <rex/ui/menu_cursor.h>

namespace forza3 {

inline rex::ui::MenuCursorStyle MakeMenuCursor() {
  using Layer = rex::ui::MenuCursorLayer;
  const std::vector<std::array<float, 2>> arrow = {{0.0f, 0.0f}, {0.0f, 0.96f}, {0.27f, 0.70f}, {0.68f, 0.70f}};
  const std::vector<std::array<float, 2>> bar = {{0.0f, 0.0f}, {0.0f, 0.96f}, {0.115f, 0.85f}, {0.115f, 0.118f}};
  rex::ui::MenuCursorStyle style;
  style.normal = {
      Layer{arrow, 0.03f, 0.07f, 0.015f, 0.025f, {0, 0, 0, 90}, {0, 0, 0, 90}},
      Layer{arrow, 0.036f, 0, 0, 0, {255, 255, 255, 255}, {255, 255, 255, 255}},
      Layer{arrow, 0, 0, 0, 0, {62, 62, 62, 255}, {62, 62, 62, 255}},
      Layer{bar, 0, 0, 0, 0, {240, 48, 16, 255}, {240, 48, 16, 255}},
  };
  style.pressed = {
      Layer{arrow, 0.03f, 0.07f, 0.015f, 0.025f, {0, 0, 0, 90}, {0, 0, 0, 90}},
      Layer{arrow, 0.036f, 0, 0, 0, {255, 255, 255, 255}, {255, 255, 255, 255}},
      Layer{arrow, 0, 0, 0, 0, {240, 48, 16, 255}, {240, 48, 16, 255}},
      Layer{bar, 0, 0, 0, 0, {62, 62, 62, 255}, {62, 62, 62, 255}},
  };
  return style;
}

}  // namespace forza3
