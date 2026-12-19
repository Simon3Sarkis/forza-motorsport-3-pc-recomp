// forza3 - pointing at menu rows with the mouse: see forza3_menu_mouse.cpp.
#pragma once
#include <cstdint>
#include <string>

#include <rex/ppc/context.h>

namespace forza3 {
// A control's node rectangle in the menus' own units: 1280 x 720 from the centre, y up (left, top; the size is
// 0 for group nodes such as lists).
struct NodeRectangle {
  double left = 0, top = 0, w = 0, h = 0;
};
NodeRectangle ReadNodeRect(PPCContext& ctx, uint8_t* base, uint32_t control);

// The row under the pointer (x, y: 0..1 of the window; aspect: its width / height) in the focused menu list
// seen in the last 150 ms, and that list's focus. False when the pointer is over no row of one.
bool MenuRowUnderPointer(float x, float y, float aspect, int* row, int* focus);
// The focused list's focus now (-1 = no list seen in the last 150 ms).
int MenuListFocus();
// The focused list seen in the last 150 ms (0 = none): a new one means a new menu or page.
uint32_t MenuListId();
// The noted list, for the key log.
std::string MenuListDescription();
}  // namespace forza3
