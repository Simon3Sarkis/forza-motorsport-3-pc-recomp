# Forza Motorsport 3 PC port (ReXGlue recompilation): notes

Plan and rules: [PLAN.md](PLAN.md). Analysis of the game: [docs/ANALYSIS.md](docs/ANALYSIS.md). Stage A (1:1) is in
progress: Phases 0-2 done 2026-12-15 (setup, analysis, clean codegen; the exe links). Next: Phase 3, boot.

## Setup (Phase 0)

- Local git repo `main` (nothing pushed). `.gitignore` keeps out the two disc images, `game/`, `disc2/`,
  `generated/`, `work/`, `out/`, `dist/`, `Xenia Canary/`, `*.xex`, `*.xexp`, `*.log`.
- SDK: `third_party/rexglue-sdk` = `Simon3Sarkis/fifa-street-3-rexglue-sdk`, local branch **`forza3`** made from
  `fifastreet3` at `b529aec1` (v0.10.0-175). Cloned from the FIFA Street 3 checkout (and its thirdparty submodules
  from there too), then the remotes set back to GitHub (`origin` = the fork, `upstream` = rexglue/rexglue-sdk).
  The branch is not on GitHub yet: push it before the main repo's first push.
- Toolchain: `devenv.bat` (VS 2022 Build Tools vcvars64 + LLVM 20.1.8; CMake 3.31.6 and Ninja 1.12.1 from VS).
- Discs extracted with `tools/extract_iso.py` (read only from the images): disc 1 -> `game/` (6.73 GiB, 3,060
  files), disc 2 -> `disc2/` (3.40 GiB, 56 files).

## Phase 1 (2026-12-15)

Full results in [docs/ANALYSIS.md](docs/ANALYSIS.md). Short version:
- Ultimate Collection (USA): title 4D53084D, disc 1 media 6F74359D v0.0.0.8 (2010-08-17), disc 2 media 6E76ABF4.
  Disc 2 = the installer xex + 8 PIRS DLC packages (all-access licences). No title update on the discs.
- Image 0x82000000 size 0xD60000, entry 0x82529DD8, .text 9.5 MB, 32,352 .pdata entries.
- Imports: 326, none missing; 33 stubs, all Live/network/voice or the Io* device group.
- setjmp 0x82534B20 (0x2CC, no .pdata), longjmp 0x825345E0 (0x314); SEH used; XAPI fibers linked in
  (SwitchToFiber 0x82A82210): map with `[rexcrt]` in Phase 2.
- Disc-2 install: SDK `ContentManager::InstallContent()` exists, nothing calls it yet.

## Codegen (Phase 2, 2026-12-15)

`config/forza3_functions.toml` (hand fixes, each with its reason) + `config/forza3_scanned.toml` (generated).
Codegen takes ~12 s (`rexgluerd --force codegen forza3_manifest.toml`, log in `work/codegen.log`).

| Pass | Functions | Problems | Fix |
|---|---|---|---|
| 1 | 39,820 | 15 unresolved tail branches; the SwitchToFiber thunk's target not a function | bounds for 15 leaf functions / thunks without .pdata; the fiber stub and context switch as functions |
| 2 | 39,836 | **0 unresolved**; 4 "cannot seal" warnings; 2.5 MB generated for 0x82A11258 | see below |
| 3 | 40,041 | + 214 scanned functions; second scan: nothing new | |

- **SEH** (`generate_exception_handlers = true`), **setjmp 0x82534B20 / longjmp 0x825345E0** (native).
- **Fibers via `[rexcrt]`**: ConvertThreadToFiber 0x82A7B098, CreateFiber 0x82A7B178, DeleteFiber 0x82A7B258,
  SwitchToFiber 0x82A7B2B8 (thunk to the context switch 0x82A82210, 0x40C bytes incl. VMX128 saves; fiber start
  stub 0x82A82200). ConvertFiberToThread isn't linked. Users: the game's own worker code at 0x8289xxxx-0x828Axxxx
  (next to `CWindowedStreamWorkerThread::Work`) through 0x82AB4C18-0x82AB6AC4.
- **"cannot seal" x4** (0x8254E4B8, 0x825724C8, 0x825728E8, 0x82A980F8): each is the parent of a 0x50-byte C++
  `catch(...)` funclet (destroy array, rethrow via 0x82538110) whose loop-exit branch at funclet+0x44 is also
  attributed to the parent. Checked: every funclet is emitted as its own function with the right code, and every
  parent's code ends inside its own .pdata range. Harmless; left as is.
- **0x82A11258** is a real 110 KB function (.pdata size 0x1ADBC); its C++ (2.5 MB) is over `max_file_size_bytes`
  and gets a file of its own. Expect a slow compile of that file.
- 262 `__builtin_trap()`, all "Switch case out of range" defaults (FS3: 127). **Zero fatal stubs.**
- Scanners (`tools/scan_data_ptrs.py`, `scan_code_ptrs.py`, `pick_missed.py`, ranges from `tools/image.py`): 214
  picked (virtual-call thunks `lwz/mtctr/bctr`, this-adjust thunks), 2,120 rejected by the FS3 rules. Spot-checked
  7. The scanners now also count `rexcrt_*` names as known (else the 3 fiber functions came back as "missed").
- **The exe links** (2026-12-15): `forza3.exe` 60 MB, 0 compile errors (`work/build.log`), with a minimal
  Stage A app (`src/forza3_app.h`: portable paths, RECOMPLAUNCHER_DATA) and `config/forza3.runtime.toml`
  (`gpu_plugin = 'xenos'`, `vsync = true`, 720p, Vulkan). Not run yet.
- New tools: `tools/where.py` (owning .pdata function + disassembly), `tools/branch_refs.py` (direct branches to
  an address).

## SDK changes (branch `forza3` in third_party/rexglue-sdk, on top of b529aec1)

None yet.

## Boot log

Phase 3, 2026-12-15. Runs with `tools/iterate.ps1` / `tools/run_script.ps1`; logs in `work/runs/`, frames in `work/snaps/`.

1. **"Entrypoint XEX not found"**: the app looked for `default.xex` next to the exe. Fix: `OnConfigurePaths` falls back
   to `<exe>\game` when `game_data_root` has no `default.xex` (src/forza3_app.h). Host-side path only.
2. **Rendering at 2x** (log: src_scaled=2560x1440): the SDK's default `draw_resolution_scale_x/y` is 2. Stage A sets 1
   in config/forza3.runtime.toml; the line is gone and frames are 1280x720.
3. **boot1, no input, 75 s**: legal text, ESRB, Turn 10 / Microsoft Game Studios / Dolby logos, the Audi R8 intro
   movie, title screen at ~60 s. No crash. The game then showed its own "BONUS CONTENT: install Disc 2?" prompt, its
   skip confirmation and the RACING GAME EXPERIENCE menu. Checked later: that run had no disc 2 content installed.
4. **Disc 2 install** (src/forza3_disc2.cpp): before launch, each PIRS package in
   `disc2\Content\0000000000000000\4D53084D\00000002\` is unpacked with the SDK's `ContentManager::InstallContent`
   (all 8 in ~15 s, 3.4 GB). Skipped when already there. Switches: `install_disc2` (default true), `disc2_path`
   (default `disc2\` next to the exe; missing = console without the install), `dlc_content_root` (test runs share
   `work\dlc`). The game mounts them as `DLCRoot1:`..`DLCRoot8:` (log: it probes `DLCRootN:\media\dlczips\
   <pack>_pri_65\media\db\patch\`).
5. **boot2: crash right after PRESS START**: `cache:\replay_stream` fails (no device), then a call to guest address
   0 (lr=0x82867978). The SDK registers no `cache:` device on purpose (src/system/runtime.cpp); a retail console with
   a hard drive gives every title its utility partition there, and Xenia mounts it. Fix: src/forza3_devices.cpp
   mounts `<user data>\utility` as `cache:\` (switch `mount_utility_drive`, default true). The game now writes
   `replay_stream` (64 KB) and `main_side_stream` there.
6. **Title screen reads "PRESS (A) TO START"**: START only skips the movie; A starts. Scripts: boot_title.txt,
   first_run.txt.
7. **first1 (A on every screen, fresh profile)**: title -> FORZA MOTORSPORT 3 menu -> RACING GAME EXPERIENCE
   (Casual) -> Audi R8 5.2 FSI quattro showroom -> controller/Rewind loading screen -> PRE RACE (Start race) -> the
   first race (Amalfi-like coast, 8 cars, 2 laps), GO!, timer running for 30 s. **No crash.** With disc 2 installed
   the game no longer offers the disc 2 install.

Open, seen in first1 (to compare with the console before changing anything):
- The race and showroom scenes are very dark, and the car body shows coloured speckle noise. Menus and movies look
  right.
- ~10,000 pairs of "Resolve region is empty" + "PM4_DRAW_INDX_2(3, 8, 2): Failed in backend (edram_mode=6)" per run
  (FIFA Street 3: 0). Likely tied to the dark/noisy 3D.
- `Update:\media\cars\driver` and `update:\media.zip`: the game probes title-update data; we have none.
- `XmaContext 46: input offset 32799 exceeds buffer size 16384` once.
- One "Skipping Vulkan frame presentation due to async placeholder draw usage".

## Phase 4: rendering (2026-12-15, night)

RenderDoc capture of a whole guest frame: run `tools/run_script.ps1 -RenderDoc` with a script line
`set renderdoc_capture_guest_frame true` (SDK cvar, swap to swap). Read the capture with the qrenderdoc scripts in
`tools/rd/` (summary, stages, inputs, drawstate, pixhist). Capture: work/rdc/rd2/frame_capture_2.rdc (race).

- **Empty resolves are harmless**: the game uses predicated tiling (3 bands: rows 0-256, 256-512, 512-720) and
  replays each resolve per band; for the bands it doesn't cover it is outside the scissor, as on the console.
  Failed draws don't stop the command buffer. Logging now reports each distinct empty resolve once.
- **Speckles**: the scene target (guest 7e3, 0..31.875) holds -65504..1992 on the host render-target path
  (RGBA16F, no clamp). Gone with `render_target_path_vulkan=fsi`. To fix for the FBO path (Steam Deck has no FSI).
- **Darkness**: the post chain (downsample -> R32F luminance -> 32x32 exposure read by the final combine's vertex
  shader, bloom 320x192) is all zeros. First zero: event 16806, a downsample of the (fine) resolved scene, runs
  with **depth test on, compare NEVER** (pixel history: nothing passes). Next: log the guest RB_DEPTHCONTROL /
  RB_MODECONTROL for such draws and find why the guest state says NEVER (stale register, predicated write, or a
  console rule that ignores depth without a depth surface).
- Ruled out for the darkness: async shader compilation, resolve readback (fast/full), FSI path.

## Test loop

- `tools/iterate.ps1 [-RunSeconds N] [-SkipCodegen] [-SkipBuild]`: codegen, build, copy DLLs + config, junction
  `game`, run, print the log tail. Stops only the process it started.
- `tools/run_script.ps1 -Script tests\input\<x>.txt [-Name n] [-Save work\saves\<folder>]`: launches with
  `--input_script`, a fresh user-data folder `work/userdata/<n>`, `snap` frames to `work/snaps/<n>/`, log to
  `work/runs/<n>.log`. Waits for and, on a time-out, stops only the process it started (by id).
- Scripts in `tests/input/`: boot.txt (no input, 75 s), boot_start.txt, boot_title.txt, first_run.txt.
- Identity tools: `tools/xex_info.py <xex>`, `tools/stfs_info.py <package>`.

## Tried and wrong

- `async_shader_compilation=false`, `readback_resolve=fast|full`, `readback_memexport=true`,
  `render_target_path_vulkan=fsi`: none fixes the dark 3D (fsi removes the speckles only).
