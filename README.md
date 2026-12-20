# Forza Motorsport 3: PC port

A static recompilation of the Xbox 360 version of Forza Motorsport 3 (Turn 10 / Microsoft, 2009;
Ultimate Collection, both discs) into a native Windows program, built with a fork of the
[ReXGlue SDK](https://github.com/Simon3Sarkis/fifa-street-3-rexglue-sdk). It is made the same way as the
[FIFA Street 3](https://github.com/Simon3Sarkis/fifa-street-3-pc-recomp) port.

**Work in progress.** There are no releases or downloads yet.

## What it aims for

- **The Xbox 360 game, 1:1:** it plays and looks like it does on the console before anything is added.
- **A native PC install:** a small setup window checks your discs, installs the game, prepares the
  shaders and makes shortcuts. After that it starts like any PC game, under the game's own name and icon.
- **No shader stutter:** every shader for every track is prepared at install, and again after a graphics
  driver update.
- **High resolutions and wide screens:** the display's own resolution, up to 4K and beyond, plus 16:10,
  21:9 and 32:9, filled edge to edge.
- **PC settings in the game's menus:** PC SETTINGS and EXIT GAME, applied without restarting.
- **Smooth frame rates:** 60 FPS and higher. The game's 30 FPS scenes run at the full rate.
- **Keyboard, mouse and controllers:** driving on the arrow keys or WASD; in menus the mouse points at
  rows, clicks and scrolls. Xbox, PlayStation, Switch and Steam controllers, with prompts that match the
  device in use.
- Later: the Steam Deck.

## Where it stands

- Races, menus and the cockpit view work.
- The setup window works. It checks the discs, installs the game, prepares the shaders and makes the
  shortcuts. It redoes the shaders after a driver update.
- Wide screens work: 16:10, 21:9 and 32:9, checked on three tracks.
- PC SETTINGS applies changes without restarting. The game's language is the one exception.
- Keyboard driving, mouse pointing in menus, and keyboard and controller prompts work.
- A first start with every setting at its default and no shader cache keeps 60 FPS in menus and races,
  with no shader built during play (checked on Sunset Peninsula and on Amalfi Coast from disc 2).
- Still open: replays haven't been checked yet (they need a race driven to the finish). A few slow frames
  in races and the pauses at the end of loading screens are the game's own work and aren't fixed.

Details are in [PLAN.md](PLAN.md), [NOTES.md](NOTES.md) and [docs/ANALYSIS.md](docs/ANALYSIS.md).

## Bring your own game

**No game files are in this repository**, and nothing generated from them. You need your own copy of both
discs. [config/supported-discs.json](config/supported-discs.json) lists the version the port is built
from. Clone with `git clone --recurse-submodules`. The SDK is on branch `forza3`.

License: GPL-3.0 (see [LICENSE](LICENSE)). Forza Motorsport 3 belongs to Microsoft. This project is not
affiliated with Microsoft or Turn 10.
