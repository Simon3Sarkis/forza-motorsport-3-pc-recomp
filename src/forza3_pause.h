#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <rex/ppc/context.h>

// The game's side of a pause menu of our own (forza3_pause.cpp). The menu itself is the SDK's (branch pause-menu),
// connected through PauseMenuHost; without a host, or with forza3_pause_menu off, the game's pause screen is as it was.
namespace forza3 {

struct PauseRow {
  enum class Place { kResume, kGame, kLeave, kQuit };
  uint32_t item;  // the game's item number (NOTES "Pause menu map")
  std::string label;
  Place place;
};

// The race's standings, as the game's own pause screen shows them beside its rows.
struct PauseStandings {
  struct Row {
    int place_number = 0;
    std::string place, driver, car, best_lap, total;  // the game's texts, UTF-8
    int car_class = 0;                                // CarClasses.Id: 0 F ... 6 S, 7 R3, 8 R2, 9 R1, 10 X
    int performance = 0;
    bool player = false;
    bool eliminated = false;
  };
  std::array<std::string, 6> titles;  // place, driver, class, car, best lap (point to point: % complete), total
  bool point_to_point = false;
  std::vector<Row> rows;              // empty: this race has none
};
// Guest thread, with the pause screen (forza3_menu.cpp).
PauseStandings ReadPauseStandings(PPCContext& ctx, uint8_t* base, uint32_t screen);

struct PauseMenuHost {
  // Guest thread. The game has paused, or the pause screen has the focus again after one of its own questions or
  // pages: show these rows. A chosen row calls ChoosePauseRow(item). `first`: a new pause, the
  // race ran since the last time.
  std::function<void(std::vector<PauseRow>, PauseStandings, bool first)> open;
  // Guest thread. The game left the pause by itself.
  std::function<void()> close;
  // Any thread. True from open until the menu has faded out.
  std::function<bool()> up;
  // Guest thread, every frame.
  std::function<void()> run;
};

// UI thread, before the first race; {} takes it away.
void SetPauseMenuHost(PauseMenuHost host);
// Any thread: the pause screen acts on this row the next time it reads its input, as if chosen in its own list.
void ChoosePauseRow(uint32_t item);

// From the other hooks (guest thread).
// forza3_menu.cpp: the pause screen adds a row to its list, with this text ("" = not readable: ours is used).
void NotePauseRow(uint32_t item, std::string label);
// Any thread: our menu is up (until it has faded out) and takes keys, mouse and controllers itself.
bool PauseMenuUp();
void BeginPauseRows(bool can_pause);                         // forza3_menu.cpp: it starts building its list
bool HidesPauseScene(uint32_t vtable);         // forza3_ui_scenes.cpp: don't draw this scene now
void NotePauseFrame(bool pause_scene, bool driving);  // forza3_ui_scenes.cpp: a frame's scenes are known
}  // namespace forza3
