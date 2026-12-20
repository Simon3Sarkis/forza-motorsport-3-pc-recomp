Forza Motorsport 3 - PC port
============================

A native PC and Steam Deck port of the Xbox 360 Forza Motorsport 3, made by static recompilation
(ReXGlue SDK). By default it plays like the Xbox 360 version (16:9, 1280 x 720, 60 FPS); the PC
options are in PC SETTINGS in the game's menus.

You need your own copy of the game. No game files are included.

Setting it up
-------------
Unpack this folder anywhere and start forza3.exe. The first time, a small setup window opens:

1. Disc 1 (Play Disc): pick its disc image (.iso). Disc 2 (Content Install Disc, the car and
   track packs) is optional; when its .iso sits next to Disc 1's it is filled in by itself. The
   window shows the recommended dump (its name, size and SHA-1). Any dump of the same version
   works: the setup checks the game program on the disc, not the image file. Another game or
   another version is refused before anything is copied.
2. Install location: %LOCALAPPDATA%\Programs\Forza Motorsport 3 unless you pick another folder.
   About 12 GB.
3. Install: copies the program, extracts Disc 1, installs Disc 2's packs, prepares every shader,
   makes the game's icon from your own game files and the Start menu and desktop shortcuts (one
   progress bar, a few minutes). Then Play.

Later starts (the shortcuts) go straight into the game. Your discs aren't needed any more; they
are only read, never changed. Saves, settings and logs stay in the install folder. To remove the
game, delete that folder and the two shortcuts.

Without Disc 2 the game runs as a console where it was never installed (fewer cars and tracks).
To add it later, start the setup again: forza3.exe --forza3_setup_force=true, from the install
folder.

RecompLauncher: it reads recomplauncher.json, asks for both discs (an .iso or a folder each)
and starts the game straight in, without the setup window.

Linux / Steam Deck: no setup window there yet. Put Disc 1's files in a folder named game next to
the AppImage (or next to AppRun in the unpacked folder), or its .iso there, and Disc 2's files in a
folder named disc2 (or its .iso next to Disc 1's); the first start installs Disc 2's packs. Your
settings, saves and logs are in ~/.local/share/forza3.

Only the Ultimate Collection (USA, 12 languages) is supported. Reports welcome (attach the newest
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
Use the Linux build (forza3-...-linux-x86_64.AppImage, or AppRun in the tarball) from Desktop
Mode, or add it to Steam as a non-Steam game. The Windows build also runs under Proton.
