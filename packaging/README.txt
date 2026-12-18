Forza Motorsport 3 - PC port
============================

A native PC and Steam Deck port of the Xbox 360 Forza Motorsport 3, made by static recompilation
(ReXGlue SDK). By default it plays like the Xbox 360 version (16:9, 1280 x 720, 60 FPS); the PC
options are in PC SETTINGS in the game's menus.

You need your own copy of the game. No game files are included.

Setting it up
-------------
Unpack this folder anywhere (it keeps its saves and logs inside it). Then give it your discs in
whichever form you have them:

1. Disc images (.iso), read as they are, nothing extracted:
   - Start the game (Windows: forza3.exe, Linux / Steam Deck: ./forza3). The first time it asks
     for Disc 1 (Play Disc): pick its .iso. Or put the .iso next to the program and it is found
     by itself.
   - Disc 2 (Content Install Disc, the car and track packs): put its .iso next to Disc 1's .iso
     (or next to the program). It is found by itself and installed on the first start, as the
     console's installer does (about 3.6 GB, into the saves folder; a few seconds per pack).

2. Extracted folders:
   - Disc 1's files (default.xex, Media) in a folder named game next to the program, or any
     folder you pick the first time.
   - Disc 2's files (Content) in a folder named disc2 next to the program or next to the game
     folder.

3. RecompLauncher: it reads recomplauncher.json, asks for both discs (an .iso or a folder each)
   and starts the game straight in.

Without Disc 2 the game runs as a console where it was never installed (fewer cars and tracks).

Only the Ultimate Collection (USA, 12 languages) is tested. The start screen says when a disc is
another version: it may not start or may not work correctly. Reports welcome (attach the newest
file from logs\, it names the discs used: the "Setup:" lines).

Options (PC SETTINGS)
---------------------
In the game's main and pause menus; every option applies when you save it, except Language
(next start). The defaults are the Xbox 360 picture, except three that remove its slowdowns and
judder: 30 FPS scenes (Full rate), frame pacing (Smooth) and frame rate (Automatic: 60 FPS as on
the console, or 72 on a 144 Hz display, where 60 can't be shown evenly). Set them to Console / 60
FPS for the console's behaviour.
- Display: screen mode, display, refresh rate, vsync, picture shape (16:9, Auto, 21:9, 32:9:
  wider shapes show more to the sides; menu backgrounds reach the screen's sides, the race HUD
  sits in its corners, menu text stays in the 16:9 middle), FPS counter.
- Graphics: internal resolution (1280 x 720 as on the console, 2560 x 1440, 3840 x 2160, ...:
  sharper, and smoother edges on top of the game's own 2x anti-aliasing), texture filtering.
- Performance: frame rate (60 as on the console, up to 240, or matched to your display; the game
  keeps its normal speed), 30 FPS scenes (the menus and pre-race shots the game draws at 30 FPS:
  at the full frame rate, or at 30 as on the console), frame pacing, display type (fixed or
  variable refresh).
- Audio: volume, stereo or 5.1.
- Controller, buttons and keys: vibration, DualSense trigger effects and light bar, stick
  deadzone, Nintendo button layout, keyboard controls and keys.
- System: language, shader preparation, version and game updates.

Steam Deck
----------
Use the Linux build (./forza3) from Desktop Mode, or add it to Steam as a non-Steam game. The
Windows build also runs under Proton.
