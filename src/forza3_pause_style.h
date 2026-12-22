// Forza Motorsport 3's pause menu style: a white sheet down the left side, a dark grey header, thin
// grey lines between the rows, the focus an orange-red bar with white text. Flat, no glow,
// capitals. Copy it into the game's src and give MakePauseMenuStyle's result to
// rex::ui::PauseMenuConfig.
#pragma once

#include <rex/ui/overlay/pause_menu_style.h>

namespace pause_styles::forza3 {

inline rex::ui::PauseMenuStyle MakePauseMenuStyle() {
  using namespace rex::ui::pause_menu;
  constexpr Color kSheet = 0xF7F7F6FF, kHeader = 0x3E3E3EFF, kInk = 0x2B2B2BFF, kLine = 0xC4C4C2FF;
  const Colors focus = Down(0xF8401CFF, 0xE22A0AFF);
  PauseMenuStyle s;
  s.uppercase = true;

  auto& l = s.layout;
  l.row_height = 58;
  l.row_gap = 1;
  l.row_padding = 22;
  l.title_top = 96;
  l.title_height = 76;
  l.title_x = 22;
  l.title_in_column = true;
  l.rows_top = 208;
  l.panel_top = 96;
  l.panel_gap = 84;
  l.panel_padding = 34;
  l.tab_gap = 0;
  l.setting_gap = 1;
  l.footer_height = 62;
  l.footer_bottom = 0;
  l.slide = 40;

  s.title = {34, 0xFFFFFFFF};
  s.row = {21, kInk};
  s.row_focused = {21, 0xFFFFFFFF};
  s.row_open = {21, 0xFFFFFFFF};
  s.panel_title = {24, kInk};
  s.help = {19, 0x3A3A3AFF};
  s.tab = {16, 0x5C5C5CFF};
  s.tab_open = {16, 0xFFFFFFFF};
  s.setting = {18, kInk};
  s.setting_focused = {18, 0xFFFFFFFF};
  s.value = {18, kInk};
  s.value_focused = {18, 0xFFFFFFFF};
  s.restart = {12, 0xD03010FF};
  s.restart_focused = {12, 0xFFFFFFE0};
  s.table_head = {15, 0x5C5C5CFF};
  s.table_cell = {16, kInk};
  s.table_marked = {16, 0xD8300CFF};
  s.box_title = {26, kInk};
  s.box_text = {19, 0x3A3A3AFF};
  s.button = {20, kInk};
  s.button_focused = {20, 0xFFFFFFFF};
  s.footer = {17, 0xF0F0F0FF};

  s.scrim = {Fill({}, Flat(0x10101078))};

  // The sheet runs from the window's left edge and top to its bottom; the header lies on it, with a
  // notch pointing at the rows.
  s.column = {
      Fill({Far(44), WindowNear(), Far(58), WindowFar()}, Across(0x00000048, 0x00000000)),
      Fill({WindowNear(), WindowNear(), Far(44), WindowFar()}, Flat(kSheet)),
      Fill({WindowNear(), Near(-112), Far(44), Near(-36)}, Flat(kHeader)),
      Polygon({{Near(22), Near(-36)}, {Near(50), Near(-36)}, {Near(36), Near(-22)}}, Flat(kHeader)),
      Fill({Near(0), Near(-1), Far(0), Near(0)}, Flat(kLine)),
      Fill({Near(0), Far(4), Far(0), Far(5)}, Flat(kLine)),
  };
  s.row_part = {Fill({Near(0), Far(0), Far(0), Far(1)}, Flat(kLine))};
  s.row_focused_part = {
      Fill({WindowNear(), Near(0), Far(44), Far(0)}, focus),
      Fill({Near(0), Near(17), Near(6), Far(-17)}, Flat(0xFFFFFFFF)),
  };
  s.row_open_part = {
      Fill({WindowNear(), Near(0), Far(44), Far(0)}, Flat(kHeader)),
      Fill({Near(0), Near(17), Near(6), Far(-17)}, Flat(0xF03010FF)),
  };

  const Shapes sheet = {
      Glow(Inset(0), Flat(0x00000058), 12),
      Fill({}, Flat(kSheet)),
  };
  s.help_panel = sheet;
  s.help_panel.push_back(Fill({Near(0), Near(0), Near(8), Far(0)}, Flat(kHeader)));
  s.help_panel.push_back(Fill({Near(34), Near(72), Far(-34), Near(73)}, Flat(kLine)));
  s.help_panel.push_back(Fill({Near(34), Near(76), Far(-34), Near(77)}, Flat(kLine)));
  s.settings_panel = sheet;
  s.box = sheet;
  s.box.push_back(Fill({Near(0), Near(0), Far(0), Near(8)}, Flat(kHeader)));
  s.box_scrim = {Fill({}, Flat(0x101010A0))};

  s.tabs_part = {
      Fill({}, Flat(0xE2E2E0FF)),
      Fill({Near(0), Far(0), Far(0), Far(3)}, Flat(kHeader)),
  };
  s.tab_open_part = {Fill({}, Flat(kHeader))};
  s.setting_part = {Fill({Near(0), Far(0), Far(0), Far(1)}, Flat(kLine))};
  s.setting_focused_part = {Fill({}, focus)};
  s.settings_help = {
      Fill({}, Flat(0xE8E8E6FF)),
      Fill({Near(0), Near(0), Near(6), Far(0)}, Flat(kHeader)),
  };
  // The standings; the player's line in the focus's colour on grey, not a second focus bar.
  s.table_marked_part = {
      Fill({}, Flat(0xE8E8E6FF)),
      Fill({Near(0), Near(0), Near(6), Far(0)}, Flat(0xF03010FF)),
      Fill({Near(0), Far(0), Far(0), Far(1)}, Flat(kLine)),
  };
  s.button_part = {Fill({}, Flat(0xE2E2E0FF)), Outline({}, Flat(kLine), 1)};
  s.button_focused_part = {Fill({}, focus)};

  s.footer_part = {
      Fill({WindowNear(), Near(0), WindowFar(), WindowFar()}, Flat(0x2C2C2CFF)),
      Fill({WindowNear(), Near(0), WindowFar(), Near(1)}, Flat(0x707070FF)),
  };

  s.arrow = 0x8A8A88FF;
  s.arrow_focused = 0xFFFFFFFF;
  s.track = 0xD2D2D0FF;
  s.track_focused = 0xFFFFFF60;
  s.mark = 0x8A8A88FF;
  s.mark_focused = 0xFFFFFFFF;
  s.scroll_track = 0xD8D8D6FF;
  s.scroll_thumb = 0x6A6A68FF;
  s.key_fill = 0xF2F2F1FF;
  s.key_edge = 0x808080FF;
  s.key_text = kInk;
  s.pad_fill = 0x161616FF;
  s.pad_edge = 0xFFFFFF60;
  return s;
}

}  // namespace pause_styles::forza3
