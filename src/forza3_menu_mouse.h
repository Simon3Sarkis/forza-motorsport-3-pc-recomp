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
  bool direct = false;    // a grid: RequestFocus takes the focus there, no d-pad presses
};
PointedItem MenuItemUnderPointer(float x, float y, float aspect);
// The pointer in the menus' units, 1280 x 720 from the top left.
void MenuUnits(float x, float y, float aspect, double* mx, double* my);
// The focused list's focus now (-1 = no list), as last noted: once per input frame, before the game acts on that frame's input.
int MenuListFocus();
// The focused list (0 = none): a new one means a new menu or page. A list is gone when it wasn't noted for 150 ms and two of
// the scenes' frames: in a stall it stays.
uint32_t MenuListId();
// Counts the notes: tells whether the game has read a press since.
uint32_t MenuListNotes();
// Message boxes and other questions that A answers: a left click must not answer one by accident. forza3_ui_scenes.cpp
// notes every box of a frame's walk over the scenes (guest thread); the last one is in front. What the walk ended with
// counts until another walk ends or the box closes, so a stall can't make a question look gone. A question counts from the
// moment its scene is made, and takes no clicks in its first half second. `only_ok`: one answer, no question.
bool IsQuestionClass(uint32_t vtable);  // forza3_ui_scenes.cpp
void NoteBox(PPCContext& ctx, uint8_t* base, uint32_t scene, bool only_ok);
void EndBoxFrame();
bool QuestionUp();
uint32_t QuestionSerial();  // another one for each new question
enum class QuestionHit { kNoQuestion, kNothing, kPrompt };
// What a click there does: kPrompt = `button` (X_INPUT_GAMEPAD_A ... _Y).
QuestionHit QuestionUnderPointer(float x, float y, float aspect, uint16_t* button);
// Takes the focus of grid `list` to `item` in the game's next input frame.
void RequestFocus(uint32_t list, int item);
// The noted list, for the key log.
std::string MenuListDescription();
std::string PromptsDescription();
}  // namespace forza3
