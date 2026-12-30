<p align="center"><img src="docs/banner.jpg" alt="Forza Motorsport 3 on PC" width="100%"></p>

<p align="center">
<a href="#where-it-stands"><img src="docs/buttons/where-it-stands.svg" alt="Where it stands" height="40"></a>
<a href="#what-it-aims-for"><img src="docs/buttons/what-it-aims-for.svg" alt="What it aims for" height="40"></a>
<a href="#bring-your-own-game"><img src="docs/buttons/bring-your-own-game.svg" alt="Bring your own game" height="40"></a>
<a href="docs/STATUS.md"><img src="docs/buttons/status.svg" alt="Status" height="40"></a>
<a href="https://github.com/Simon3Sarkis/forza-motorsport-3-pc-recomp/issues"><img src="docs/buttons/report-a-problem.svg" alt="Report a problem" height="40"></a>
</p>

<p align="center"><a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a><br><sub>This port is not listed there yet: it has no release so far.</sub></p>

<p align="center"><a href="docs/STATUS.md"><img src="docs/progress/panel.svg" alt="83% overall: Core game 84%, Platforms and input 71%, Performance 88%, Graphics options 92%, Player features 76%" width="100%"></a><br><sub>Our own estimates, not measurements. What each number stands for: <a href="docs/STATUS.md">Status</a></sub></p>

**Forza Motorsport 3: PC port** is a static recompilation of the Xbox 360 version of Forza Motorsport 3 (Turn 10 / Microsoft, 2009; Ultimate Collection, both discs) into a native Windows program, built with a fork of the [ReXGlue SDK](https://github.com/Simon3Sarkis/fifa-street-3-rexglue-sdk). It is made the same way as the [FIFA Street 3](https://github.com/Simon3Sarkis/fifa-street-3-pc-recomp) port.

> [!IMPORTANT]
> **Bring your own game.** No game files are in this repository, and nothing generated from them. You need your own copy of both discs.

> [!WARNING]
> **Work in progress.** There are no releases or downloads yet.

<img src="docs/divider.svg" alt="" width="100%">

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

<img src="docs/divider.svg" alt="" width="100%">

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

<img src="docs/divider.svg" alt="" width="100%">

## Bring your own game

**No game files are in this repository**, and nothing generated from them. You need your own copy of both
discs. [config/supported-discs.json](config/supported-discs.json) lists the version the port is built
from. Clone with `git clone --recurse-submodules`. The SDK is on branch `forza3`.

License: GPL-3.0 (see [LICENSE](LICENSE)). Forza Motorsport 3 belongs to Microsoft. This project is not
affiliated with Microsoft or Turn 10.
