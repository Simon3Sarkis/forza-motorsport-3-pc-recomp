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

// What the pointer (x, y: 0..1 of the window; aspect: its width / height) is on.
struct PointedItem {
  enum class Hit { kNoList, kNoItem, kItem };
  Hit hit = Hit::kNoList;  // kNoList: no list had the focus in the last 150 ms
  int index = -1;          // the item, counted as the list's focus is
  int focus = -1;
  bool sideways = false;  // left / right move the focus
  bool slides = false;    // the focused item stays in place, the others move under the pointer
};
PointedItem MenuItemUnderPointer(float x, float y, float aspect);
// The pointer in the menus' units, 1280 x 720 from the top left.
void MenuUnits(float x, float y, float aspect, double* mx, double* my);
// The focused list's focus now (-1 = no list seen in the last 150 ms).
int MenuListFocus();
// The focused list seen in the last 150 ms (0 = none): a new one means a new menu or page.
uint32_t MenuListId();
// A message box or another question answered with A is up (forza3_ui_scenes.cpp notes it every frame): a left click
// must not answer it.
void NoteQuestionBox();
bool QuestionBoxUp();
// The noted list, for the key log.
std::string MenuListDescription();
}  // namespace forza3
