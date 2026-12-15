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
