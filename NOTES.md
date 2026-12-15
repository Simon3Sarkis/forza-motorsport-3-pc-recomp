# Forza Motorsport 3 PC port (ReXGlue recompilation): notes

Plan and rules: [PLAN.md](PLAN.md). Analysis of the game: [docs/ANALYSIS.md](docs/ANALYSIS.md). Stage A (1:1) is in
progress: Phase 0 and Phase 1 started 2026-12-15.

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

## SDK changes (branch `forza3` in third_party/rexglue-sdk, on top of b529aec1)

None yet.

## Boot log

Not started.

## Test loop

- `tools/iterate.ps1 [-RunSeconds N] [-SkipCodegen] [-SkipBuild]`: codegen, build, copy DLLs + config, junction
  `game`, run, print the log tail. Stops only the process it started.
- `tools/run_script.ps1 -Script tests\input\<x>.txt [-Name n] [-Save work\saves\<folder>]`: launches with
  `--input_script`, a fresh user-data folder `work/userdata/<n>`, `snap` frames to `work/snaps/<n>/`, log to
  `work/runs/<n>.log`. Waits for and, on a time-out, stops only the process it started (by id).
- Identity tools: `tools/xex_info.py <xex>`, `tools/stfs_info.py <package>`.

## Tried and wrong

(empty)
