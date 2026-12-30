# Status

[Back to the README](../README.md)

Races, menus, two-disc setup, wide screens, 60 FPS and stutter-free shaders work on Windows, while full career play, replays and Steam Deck polish remain open. As of version work in progress. The numbers are our own estimates, not measurements: they say how finished a part is, with what is still open.

The overall bar in the README is the weighted mean of the areas (their share stands in the heading), and an area is the weighted mean of its parts: x1 an extra, x2 important, x3 essential.

✅ done · 🔧 in progress · 🗺️ planned

### Core game (45%)

| | Part | Progress | Weight | What it means |
|---|---|---|---|---|
| 🔧 | **Races and career** | ![70%](progress/70.svg) | x3 | Menus, races and cockpit view play like the Xbox 360 version on Windows. Replays, car sell and delete prompts, saved designs and playing a full career through to the end have not been checked yet. |
| 🔧 | **Graphics** | ![90%](progress/90.svg) | x3 | Tracks, cars and menus match the console look on Windows. Photo and replay thumbnails still need checking. |
| 🔧 | **Two-disc install** | ![90%](progress/90.svg) | x2 | The setup window checks both discs, installs the game, prepares shaders and makes shortcuts, redoing shaders after a driver update. On Steam Deck, a fresh profile still asks to install Disc 2. |
| 🔧 | **Sound and saves** | ![90%](progress/90.svg) | x2 | Car, track and menu audio and profile saves work in tested runs. Saved designs and long-term career saves still need checking. |

### Platforms and input (15%)

| | Part | Progress | Weight | What it means |
|---|---|---|---|---|
| 🔧 | **Windows** | ![85%](progress/85.svg) | x3 | Runs smoothly on Windows at 60 FPS and 120 FPS with setup and PC options in place. No public download is out yet. |
| 🔧 | **Steam Deck and Linux** | ![75%](progress/75.svg) | x3 | Native Linux build runs on Steam Deck near 60 FPS with no shader stutter. A small dip remains in the heaviest track sections, and final Linux packaging is still open. |
| 🔧 | **Keyboard, mouse and controllers** | ![80%](progress/80.svg) | x2 | Keyboard driving, Xbox, PlayStation, Switch and Steam controllers, matching prompts and mouse pointing in menus work. Mouse control in event and car lists and dialog prompts is still in progress. |
| 🗺️ | **Racing wheels** | ![0%](progress/0.svg) | x1 | Force-feedback support for racing wheels is planned. |

### Performance (15%)

| | Part | Progress | Weight | What it means |
|---|---|---|---|---|
| ✅ | **No shader stutter** | ![100%](progress/100.svg) | x3 | Every shader is prepared at install and rebuilt after a driver update, with zero shaders built during play on Windows and Steam Deck. |
| 🔧 | **60 FPS and higher rates** | ![85%](progress/85.svg) | x3 | Holds 60 FPS in menus and races and supports 120 FPS with full-rate scenes on Windows. A few slow race frames and pauses at the end of loading screens come from the game itself and are not fixed. |
| 🔧 | **Steam Deck speed** | ![75%](progress/75.svg) | x2 | Races hold 60 FPS almost the whole time on Steam Deck. The busiest track sections still dip slightly below 60 FPS. |

### Graphics options (12%)

| | Part | Progress | Weight | What it means |
|---|---|---|---|---|
| 🔧 | **Resolution and wide screens** | ![90%](progress/90.svg) | x3 | High resolutions up to 4K and 16:10, 21:9 and 32:9 fill the screen edge to edge with cockpit and mirror fixes. Wide screens have not been checked in replays yet. |
| ✅ | **Upscaling and image quality** | ![100%](progress/100.svg) | x2 | Display, resolution, render scale, FSR 1 and CAS upscaling, anti-aliasing and texture filtering options work in PC SETTINGS. |
| 🔧 | **Performance overlay** | ![85%](progress/85.svg) | x1 | Game-styled overlay stays clear of the HUD on every screen. Using the game's own font for the overlay is still open. |

### Player features (13%)

| | Part | Progress | Weight | What it means |
|---|---|---|---|---|
| 🔧 | **In-game PC SETTINGS and Exit** | ![95%](progress/95.svg) | x3 | PC SETTINGS and EXIT GAME live inside the game's menus and apply changes without restarting, except for game language. |
| 🔧 | **Pause menu** | ![45%](progress/45.svg) | x2 | A cleaner pause menu is in progress with audio done. Race standings, multiple languages, wide screens and mouse and keyboard control are not finished yet. |
| 🔧 | **RecompLauncher** | ![80%](progress/80.svg) | x2 | Two-disc support is mostly ready. Missing-disc behaviour and a run inside RecompLauncher itself remain open. |
