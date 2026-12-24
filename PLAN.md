## Resume here: PAUSED on 2026-12-24, 03:02, on the owner's word (all ports; Twisted Metal has the PC and the Deck)

**Nothing of ours runs or waits:** no PC run, no build, WSL off, no `deck.lock`. Start again only on the coordinator's word (`locks/quiet-owner-pause.lock` gone, end of ORDER.md).
All work is committed on the local branch `wip-pause`, here and in `third_party/rexglue-sdk` (c1382839). Nothing pushed. Nothing of `wip-pause` has run in the game yet.

1. **PC, 16 hidden runs** (the build is frozen in work/bin_hidden: 2026-12-24 01:23, with everything up to the name dialog). First `python tools/hidden_runs.py run mmsg` alone. If it
   passes: `run mflt mdbl mprm mlde mlru`, then `run pten ptde ptru pmou paud` (report), then `run mevt kpnt`, then `run pcar phot dnam`. Leave the seat between groups. What each
   decides: `hidden_runs.py list`, and points 1 to 5 of the section below.
2. **Steam Deck, part B** (90 minutes at most): `bash work/deck_partB.sh > work/deck_partB.txt 2>&1` in the background. It waits for `deck.lock`, takes it, and does in this order:
   `turn.py stops`; `push large dist/deck_large`; `push small dist/deck_small`; warm-ups `dw_l dw_s`; E1's pairs `dlarge1 dsmall1 dsmall2 dlarge2 dsmall3 dlarge3 dlarge4 dsmall4`; `menu`
   (dcost3 dpten dptde dpaud); `mouse` (dmmsg dmflt dmprm dmdbl dmevt dmlde dmlru); `saves` (dphot dname2 dpcar). E1's figures go to the coordinator at once: they decide for all five
   games. Afterwards look at each work/snaps/NAME/sheet.png, delete `deck.lock`, write to the next session and the coordinator. "Before" side: `dbase1`, NOTES, "Steam Deck, 24 December".
3. **The two packages** (built 02:50 and 02:59, not on the Deck yet): `dist/deck_large` = old call model, `dist/deck_small` = E1. Both STAMP.txt: `main c8c7d43dac5c sdk c1382839d8ea d41d8cd9`.
   E1 is only work/e1.patch, applied inside WSL; it goes into our SDK if the pairs speak for it. A change in src/, config/ or the SDK makes both packages old: `bash work/e1_queue.sh` again.
4. **Then:** what has passed goes to `main` in pieces, SDK first; the shared dialog fixes (`shared-fixes`, `xam_dialog_fit_picture`) once they have run; NOTES' "NOT RUN" marks.

## Before the pause (2026-12-23, evening): details of the runs

Allowed now (ORDER.md, 2026-12-23 20:10): reading, code, Windows builds through `_shared/build_turn.py`, git. No game start before the coordinator's word, and then only
hidden (`--test_run_hidden=true`); no Linux builds while the owner plays; the Deck in turns (ORDER.md, 22:42).

**Where the work is.** `main` = has run. Local branch **`wip-pause`** (here and in `third_party/rexglue-sdk`) = compiles on Windows, has NEVER RUN: standings table in the
shared pause menu, rows in the game's language, clicks on a question's prompts, event list and car list by mouse, M = START in menus, photos copied to memory, the
hidden switch. Reviewed twice before its first run: 26 and 11 findings, all fixed but one small point (NOTES, "Review of the unrun code").

**When runs are allowed** (`python tools/hidden_runs.py list` says what each decides and when it passes; each takes 1 to 2 minutes, 7 at most):
1. `python tools/hidden_runs.py freeze` (copies the build to work/bin_hidden), then `run mmsg`: only if it passes, clicks on prompts can be trusted at all.
2. `run mflt mdbl mprm mlde mlru`: wrong places, a double click on QUIT, the race's question, German, Russian.
3. `run pten ptde ptru pmou paud`: standings, languages, 21:9, mouse and keys, AUDIO.
4. `run mevt kpnt`: event list and car list, M = SAVE when painting.
5. `run pcar phot dnam`: a painted car on a track, a photo, the name dialog. These explore: look at the pictures.
6. What works goes to `main` in pieces (SDK first); the shared table and `PauseMenuRow::focus` also to a local `pause-menu` branch; SDK-FIXES.md; tell the coordinator.
7. The Deck (about 2 hours, after the coordinator's word; `deck.lock` with a first line that begins with "Forza 3"): `python tools/deck/turn.py list`, then `stops` first of all. Part `old` needs no
   new build. The rest needs `work/e1_build.sh` first (WSL, never while the owner plays: the same code with the old and the new call model, E1), then `turn.py push large
   dist/deck_large`, `push small dist/deck_small`, `run pairs menu mouse saves`. **Done on 2026-12-24, 00:54 to 01:11: `stops` (all five work on the Deck) and part `old`** (NOTES,
   "Steam Deck, 24 December"): the old package races as before, a painted car is right, the name dialog can't be answered with a controller.
   **Both Linux packages are built (2026-12-24, 02:59, first try): dist/deck_large and dist/deck_small, same source, NOT RUN.** Next: `stops`, both `push`, `run pairs menu mouse
   saves` in our next turn on the Deck. Calls in forza3: large 2 straight / 344,458 through a register or memory, small 305,640 / 41,164.
8. **The name dialog** (photos and designs can't be saved under a new name with a controller): fixed with the shared SDK's `xam_dialog_pad` (three commits from Top
   Spin 3 on `wip-pause`, on in config/forza3.runtime.toml), compiles, NOT RUN here. `dphot` and `dnam` / `phot` need a build with it, on the PC also a new `freeze`. A dialog of
   our own was written before we knew of that one: SDK branch `name-dialog`, parked, for the SDK session to pick from.
   Coming from the SDK session (branch `shared-fixes`, not built or run on 2026-12-24): `xam_dialog_fit_picture` (scales with the picture; turn it on for Forza), dialogs made in the
   UI thread together with fence and callback (today one answered within about 100 ms of opening is freed too early), at most buffer_length - 1 letters. Take them once they have run.

Build: `python "F:/Xbox 360 Recomps/_shared/build_turn.py" --label forza3_win -- cmd //c "I:\Xbox 360 Recomp\Forza Motorsport 3\work\build_win.cmd"` (from Git Bash `//c`, or
`MSYS_NO_PATHCONV=1` and `/c`; a plain `/c` opens an empty cmd and "succeeds"). The shared menu's checks: work/build_pausetest.cmd the same way, then `bash work/run_pausetest.sh`.

**Open before our pause menu goes on by default:** the runs under 3. **Never seen:** the boxes for selling a car (the test save has one car and 2,420 CR), deleting and
saving over (need a named design: dnam first), a race that is a drag or point-to-point one (places count within a pair, the fifth column is "% complete").

## Handoff (DeepSeek, 2026-12-20)

Paused at 02:40 on 2026-12-20, when the owner's weekly Claude limit reached 98%. Read
`F:\Xbox 360 Recomps\DEEPSEEK-HANDOFF.md` first (setup, the owner's rules, run slots, Deck lock). This block is
Forza's part. All work is committed: main here, SDK branch `forza3` in `third_party/rexglue-sdk` (127f7f0c).
The coordinator pushes; never push, tag, release or post without the owner's OK. No lock is held.

**Where Forza stands.** Stage A (1:1) and Stage B (PC options) are done on Windows. On Windows: 60 FPS at
defaults, 0 shaders built on a cold boot. The native Linux tarball is built (`tools/make_release_linux.sh`) and
runs on the Steam Deck: cold boot 0 builds, race ~54 FPS. RecompLauncher manifest: audit 2.1 done except D4/C5
(below). NOTES.md has everything, newest sections at the end: "Steam Deck, native build",
"RecompLauncher audit 2.1", "Native Linux release".

**Update 2026-12-20 13:20 (DeepSeek, later session):** the command-thread fixes landed and are default ON
(`gpu_batch_type0_writes`, `gpu_fast_state_register_writes`, `gpu_skip_unchanged_fetch_constant_writes`,
`vulkan_reuse_unchanged_draw_bindings`, `vulkan_reuse_transient_texture_descriptors`,
`vulkan_push_constants_descriptors`, `gpu_command_thread_cpu=0` Linux), plus `rt_skip_overwritten_transfers`
(copy-skip, now default ON after the venue/menu picture sweep). Final no-flags Deck run **final3**: 59.7 FPS,
98% of race seconds at 60, command thread 13.1 ms (p90 16.1), APU 13.4 W, frames >18 ms 34 of 2750 (baseline
964/2538). PC: **120 FPS verified** (pcz120b: 120.0 FPS, interval mean 8.34 ms, p99 10.0 ms; needs
`--video_mode_refresh_rate=120 --frame_rate_match_display=false --frame_rate_even=false
--forza3_full_rate_scenes=true`), VRAM baseline **1371 MB dedicated** at 60 and 120 Hz; new VRAM attribution
cvar `debug_log_vram_budget_interval_frames` (off by default). NOTES "Deck native 60 FPS..." tail. Section 1
below is kept for history; the remaining Deck item is the last ~0.4 ms + watts toward 10 W.

**Owner's focus now: native Linux at 60 FPS and low watts on the Deck.**

### 1. Deck race at ~54 FPS: the SDK's GPU command thread (main open item)

**What was found** (NOTES "Why the race holds ~54 FPS on the Deck"):
- **The command thread is the bottleneck.** The thread ("GPU Commands") uses 16.8 ms of CPU per race frame
  (p90 22 ms) against a 16.7 ms budget, at ~1,760 draws a frame. It waits on the GPU fence 0 ms and on the game
  1.1 ms. The GPU reads 99-100% busy at ~800 of 1600 MHz while the APU is at its 14-16 W limit.
- **Stack samples** (eu-stack, 39 in the race): IssueDraw 16, type-0 register writes ~13
  (CommandProcessor::ExecutePacketType0 -> WriteRegister per value), packet parsing the rest.
- **The render thread spins:** the game's render thread spends 31 of 39 samples in the D3D fence spin,
  sub_824B4F78 -> sub_824AAA68, waiting for the command thread.

**Baseline to beat** (t0_a1, native, every new switch off): 55.1 FPS, 52% of seconds at 60, command thread
16.9 ms/frame (p90 20.9), 13.9 W. Older native runs: 51.4 / 54.7 / 54.7 FPS. Proton: 50.5.

**Fix plan.** Each step behind a switch, off by default until a Deck A/B proves it:

a. **Batch type-0 register runs.** BUILT, NOT MEASURED. SDK switch `gpu_batch_type0_writes` (default false).
   - **Code:** `third_party/rexglue-sdk/src/graphics/command_processor.cpp`. In
     `CommandProcessor::ExecutePacketType0`, a run (not write_one_reg, count > 1) goes through
     `WriteRegisterRangeFromRing` -> `VulkanCommandProcessor::WriteRegistersFromMem`
     (src/graphics/vulkan/command_processor.cpp ~2692). That function copies float / bool-loop / fetch
     constants at once with one invalidation, and falls back to WriteRegister for other ranges.
   - **Next:** a Deck A/B, A off and B on (the t0 batch was stopped after t0_a1). If a1/b1/a2/b2 show it
     faster, check pictures on the PC, then 60 FPS on the PC, then make it the default and write it in
     `_shared/SDK-FIXES.md`.
   - **Also worth a look:** how many type-0 writes are constants versus other registers. If most are other
     registers, the next step is skipping the unchanged ones: compare with `register_file_->values[index]`
     before the Vulkan handler, for registers whose handler only sets dirty flags.
b. **Cut IssueDraw's per-draw binding work.** Not started.
   - **Where:** `VulkanCommandProcessor::IssueDraw` (src/graphics/vulkan/command_processor.cpp),
     `UpdateBindings`, and `VulkanTextureCache::UpdateTextureBindingsImpl` (src/graphics/vulkan/texture_cache.cpp
     ~2650-2720).
   - **What already exists:** fast-path counters (kDrawTextureFastPathDraws, kDrawSamplerFastPathDraws).
   - **Next:** get more eu-stack samples with deeper stacks (`eu-stack -n 0`) to see which part of IssueDraw
     costs, then skip work when the bindings are unchanged since the last draw.
c. **Stray team-profile debug hooks.** Done without a switch (behaviour unchanged): the draws cvar is now read
   directly, not looked up by name, in `TextureCache::DebugIsTeamProfileBackgroundTexture`
   (src/graphics/pipeline/texture/cache.cpp). The other call sites were already gated by a cheap cvar.
d. **A pause in the render thread's fence spin.** DONE 2026-12-21: 100 us on Linux, Deck race 13.5 -> 11.1 W at the same FPS (NOTES "Deck power: the GPU wait"). Forza switch
   `forza3_fence_wait_pause_us` (-1 = stock spin, the Windows default; 0 = yield; N = sleep N µs; Linux default 100).
   - **Code:** `src/forza3_fence_wait.cpp`, a REX_HOOK_RAW on sub_824AAA68.
   - **Goal:** less CPU power, so a higher GPU clock under the APU limit.
   - **Next:** the new Linux package without the switch on the command line, and a cold first boot with it.

**How to measure on the Deck.**
- **Lock and routine:** take `F:\Xbox 360 Recomps\_shared\locks\deck.lock` (one line: who, what, time), and
  share the Deck with Top Spin 3 and Knights Contract. Never change the Deck's TDP or settings.
- **Deck layout:** `~/forza3-native` (the native package), `~/forza3` (the Proton package, `game/`, `dlc/`
  = the Disc 2 packs, `save_fresh_profile`). Both forza3.toml there have a `dlc_content_root` line; keep it
  when updating.
- **Update the Deck build** (after building in WSL):
  ```bash
  MSYS_NO_PATHCONV=1 wsl -d Ubuntu-24.04 -u root -- bash -c 'bash "/mnt/i/Xbox 360 Recomp/Forza Motorsport 3/tools/wsl_sync.sh" >/dev/null && cd /root/forza3 && cmake --build out/build/linux-amd64-relwithdebinfo && bash tools/make_deck_package_linux.sh && cd dist && tar -czf "/mnt/i/Xbox 360 Recomp/Forza Motorsport 3/dist/forza3-deck-linux.tar.gz" forza3-deck-linux'
  scp dist/forza3-deck-linux.tar.gz deck@192.168.1.82:
  ssh deck@192.168.1.82 'rm -rf /tmp/f3pkg && mkdir /tmp/f3pkg && tar -C /tmp/f3pkg -xzf forza3-deck-linux.tar.gz && cp /tmp/f3pkg/forza3-deck-linux/forza3 /tmp/f3pkg/forza3-deck-linux/*.so forza3-native/ && chmod +x forza3-native/forza3'
  ```
- **One run**, Git Bash, about 3.5 min; the results land in work/runs/<name>.log and .mon.txt:
  ```bash
  SAVE=1 RUN=run_native.sh DEST=forza3-native bash tools/deck/remote_run.sh t0_b1 tests/input/deck_e21.txt --debug_log_frame_timing=100000 --gpu_batch_type0_writes=true
  ```
- **A/B batch:** `bash tools/deck/ab_type0.sh` (A B A B for gpu_batch_type0_writes; copy and change the flag for the
  others), then `python tools/deck/race_stats.py t0_a1 t0_b1 t0_a2 t0_b2`.
- **Stack samples:** start the run with `RUN_ENV=FORZA3_ALLOW_PTRACE=1 NO_MONITOR=1` and, at the same time,
  `ssh deck@192.168.1.82 'cd forza3-native && bash tools/deck/stacksample.sh runs/X.stacks race 40 0.4'`. perf
  doesn't work on SteamOS for users.

**How to check the PC** (run slots, always):
```powershell
.\tools\run_locked.ps1 -What 'Forza3 ...' -MaxWaitMinutes 90 -Run { .\tools\run_script.ps1 -Script tests\input\perf_race.txt -Name pc_x -Timeout 200 -Save work\saves\after_intro1 -GameArgs '--gpu_batch_type0_writes=true','--debug_log_frame_timing=100000' }
```
- **Same-spot pictures:** compare work/snaps/<run> with an earlier run of the same script, switch off.
- **Windows build:** `cmd //c '.\devenv.bat cmake --build out/build/win-amd64-relwithdebinfo > work\build.log 2>&1'`

### 2. Smaller open items
- **RecompLauncher D4:** should the launcher show the game's setup window when Disc 1 is missing? Now: exit
  code 2 with a message. The owner's call.
- **RecompLauncher C5:** the Redump size and CRC32 of both discs, from the owner or a checked lookup. Never
  guess them.
- **Linux AppImage:** waits on the owner's OK for the AppImage runtime for Forza (given for Top Spin 3 only).
  Put it at tools/appimage/runtime-x86_64 and run `bash tools/make_release_linux.sh 0.1.0` in WSL.
- **Photo / replay thumbnails:** not checked; the test save has no photo or replay.
- **On the Deck, a fresh profile without Disc 2:** the game asks to install Disc 2, as a console does. The
  Deck runs use the PC-installed packs (`dlc_content_root`).

## DeepSeek session (2026-12-20 04:35-06:00): the command thread is much faster; race 55 -> 59.3 FPS, PC locked 60

- **Done and pushed (main here, SDK `forza3` a215fe98 + e00ef406):**
  - `gpu_batch_type0_writes` **on by default**: Deck race 55.1/55.5 -> 59.0/58.6 FPS, command thread
    16.9/16.2 -> 14.1/14.2 ms, 52/54% -> 80/74% of seconds at 60. PC still locked 60, static snaps identical.
  - `gpu_fast_state_register_writes` (new) **on by default**: +0.7 FPS, p90 17.8 -> 16.7 ms, 14.6 -> 13.8 W.
  - `gpu_skip_unchanged_fetch_constant_writes` (existing) **on by default**: 54.4 -> 56.8 FPS, 16.6 -> 15.9 ms.
  - `vulkan_reuse_unchanged_draw_bindings`, `vulkan_reuse_transient_texture_descriptors`,
    `vulkan_push_constants_descriptors` (existing) **on by default**: 58.8 -> 59.0 FPS, 14.1 -> 13.9 ms.
  - `gpu_command_thread_cpu = 0` (SDK Linux thread isolation) now the Linux default too (pin3: 59.4 vs 59.2
    FPS, 89% vs 78% at 60, command thread 14.0 vs 14.9 ms).
  - `rt_skip_overwritten_transfers` (cherry-picked from topspin3) **on by default** after venue/menu picture
    sweeps (`rts_amalfi`, `rts_menus2`, `rts_upgrade`, `rts_menus`): cuts RtTransfer 4.95 -> 3.83 ms, GPU
    span 15.24 -> 14.91 ms, 0.3 W.
  - All on (final3, Deck, no flags): **59.7 FPS, 98% of seconds at 60, command thread 13.1 ms (p90 16.1),
    13.4 W; frames > 18 ms 34 of 2750 (was 964 of 2538), > 25 ms 3 (was 18), > 30 ms 2**; median frame
    16.72 ms, mean 16.76 ms, p95 17.54 ms, p99 18.23 ms. PC (pcz_final / pcz_rtskip): locked 60, interval
    mean 16.66 ms, p99 18.5 -> 18.2 ms, submit 1268 -> 1050 -> 975 us.
  - Profile (perf-counter build, prof1): command thread 7.73 ms draw stage (tex 1.44, bind 1.23, rt 0.88,
    smp 0.53, vb 0.48...), deferred record 2.10 ms, parsing ~2.4 ms, qsubmit 0.45 ms. See NOTES.
- **Tried, no gain (switches stay off):** `gpu_skip_unchanged_shader_constant_writes` (new, default off;
  59.2 vs 59.5 FPS), `forza3_fence_wait_pause_us=50` (59.3 both), `PIN_CP=1` (confounded first test; `pin2`
  A/B with defaults running).
- **Left for the hard 60 lock on the Deck:** the high-draw sections (>2500 draws, ~17.1 ms a frame) need
  ~0.5 ms less command-thread CPU. Next, in order of profile size: deferred command record (2.1 ms), texture
  descriptor caching by binding set (1.4 ms), sampler fast path across shader changes (0.5 ms). Re-check PC
  pictures + timing after each. Other open items from the handoff block remain: RecompLauncher D4/C5, AppImage
  runtime (owner OK), photo/replay thumbnails, Disc 2 on a fresh Deck profile.

# Forza Motorsport 3 (Xbox 360) PC port: plan

Written 2026-12-15. Two stages, in this order and never mixed:

1. **Stage A: 1:1.** A Windows exe that runs the Xbox 360 game exactly as the console does. No changes, no extras.
2. **Stage B: a native-feeling PC port.** Only after Stage A passes its gate (section 6) and the owner signs off.

Method: static recompilation of the game's PowerPC `default.xex` to C++ with the ReXGlue SDK (our fork, the one
FIFA Street 3 shipped on), linked against its Xbox 360 runtime (kernel, XAM, Xenos GPU on Vulkan/D3D12, XMA audio).
Template: the finished FIFA Street 3 port (`F:\Fifa Street 3`, github.com/Simon3Sarkis/fifa-street-3-pc-recomp).

Statements about Forza 3's internals marked **(expected)** were written before Phase 1; what the files showed is in
[docs/ANALYSIS.md](docs/ANALYSIS.md) (2026-12-15: title 4D53084D, Ultimate Collection v0.0.0.8, disc 2 = 8 DLC
packages, 359 Hz physics, `.zip`/LZX archives, SQLite database, FMOD + XMA audio, Bink movies, fibers, SEH).

---

## 1. Where we start (checked on this PC, 2026-12-15)

| Item | State |
|---|---|
| Project folder | `I:\Xbox 360 Recomp\Forza Motorsport 3` (not `F:\Forza Motorsport 3` as the brief suggests). Not a git repo yet. 420 GB free on I: |
| Disc images (owner's, in the project folder) | **Forza Motorsport 3 - Ultimate Collection (USA)**, 2 discs, 7,838,695,424 bytes each. Not opened yet. |
| Disc 1 (Play Disc) SHA-1 | `ee396e6a010e32379157ea7ec07d1c279418bb74` |
| Disc 2 (Content Install Disc) SHA-1 | `b1e0df56b040df2fa5eeee5211a0604e378bd7d9` |
| Xenia Canary | `Xenia Canary\` in the project folder: a copy of the FIFA Street 3 one (its `recent.toml` still names that ISO). Already set up for accuracy: `vsync = true`, `draw_resolution_scale_x/y = 1`, `readback_resolve = "none"`. |
| Visual Studio 2022 Build Tools | Present (`vcvars64.bat`) |
| LLVM/Clang | 20.1.8 in `C:\Program Files\LLVM` |
| CMake, Ninja | 3.31.6 and 1.12.1, the ones inside VS Build Tools (on PATH after `vcvars64.bat`, as in FS3's `devenv.bat`) |
| Python | 3.12.10, with `capstone` 5.0.7 and `pillow` 13.0.0 (FS3's tools need both) |
| Git, GitHub CLI | 2.56.1, gh 2.103.3 |
| WSL | Ubuntu 24.04 (stopped). `jsonschema` there not checked yet. |
| Local AI helper | `F:\AI\scripts\local_helper.py` (the desktop "Local AI" shortcut runs the same scripts). For bulk work only (see 4.12). |

**Nothing needs installing as far as I can see.** Phase 0 confirms it by building the `rexglue` tool.

## 2. What I need from you

1. **OK on this plan**, then OK to start Phase 0 (create the project files, `git init` locally, add the SDK submodule
   and make a local `forza3` branch in it from `fifastreet3`) and Phase 1 (extract both discs to `game/`, a copy).
2. **Repo name and licence.** Suggestion: `Simon3Sarkis/forza-motorsport-3-pc-recomp`, GPL-3.0 like FIFA Street 3
   (its files come from Skate1Recompiled, GPL-3). The SDK branch `forza3` lives in the existing fork
   `fifa-street-3-rexglue-sdk` unless you want a new fork. All local until you say otherwise.
3. **Title update and DLC.** The Ultimate Collection likely already carries the DLC on disc 2 and may ship a newer
   `default.xex` **(expected)**. If you own a title update file (`.xexp` / TU package) or a real console save, say
   where. I won't download any.
4. **The 1:1 reference.** Is there a real console capture you trust (yours, or which YouTube channels)? Otherwise:
   Xenia Canary set up for accuracy plus 2009-2010 hardware footage (no 4K/60 uploads: those are emulators).
5. **A racing wheel**, if you have one (which model), for the wheel and force-feedback rows. Without one, the wheel is
   checked through the pretend controller and the game's own wheel detection only.
6. **Play tests**: you play, I measure. Same split as FIFA Street 3.

## 3. What each reference project gives us

| Project | Use it for | Notes |
|---|---|---|
| **FIFA Street 3 port** (`F:\Fifa Street 3`) | **Main template.** Layout, manifest, `config/` split (functions / scanned / runtime), `tools/` (ISO extract, `iterate.ps1`, `run_script.ps1`, scanners, `snapsheet.py`, `imgdiff.py`, frame-timing and audio checks, Deck scripts, release scripts), `tests/input/` scripts, NOTES.md boot log, PARITY.md, launcher, PC SETTINGS page, updater, RecompLauncher hooks | Our own, GPL-3. Code that names FIFA (menu data, button art, menu script hooks) is game-specific: rewrite, don't copy. |
| **SDK fork** (`fifa-street-3-rexglue-sdk`, branch `fifastreet3`, head `b529aec1`) | The recompiler and runtime: input scripts (`snap`, `set`, `quit`), `hid_virtual_pad`, `present_capture_interval_ms`, SDL controllers, launcher and settings overlay, frame pacing (`vblank_from_display`, `frame_rate_even`), shader prebuild, Vulkan work cuts | New local branch `forza3` from `fifastreet3`. Forza-only fixes go there as small, documented commits. |
| [fm4-static-recomp](https://github.com/i2kiselev/fm4-static-recomp) | **Method** from the closest game (Turn 10, same engine family): see 3.1 | BSD-3, ShiftGlue SDK. **We stay on ReXGlue.** Ideas only, no code copied unless its licence fits and it's credited. |
| [rexglue-sdk upstream](https://github.com/rexglue/rexglue-sdk), docs.rexglue.com | Fixes newer than our fork | Pull single fixes when Forza needs them, not whole updates. |
| [Skate1Recompiled](https://github.com/cookingwithsimon/Skate1Recompiled) | Where FS3's layout and tools came from | GPL-3. |
| [Condemned2Recomp](https://github.com/psxrestore/Condemned2Recomp) | Function config split; **title-update handling** (`.xexp`) | BSD-3. Read before Phase 1's TU decision. |
| [PGR4_2026](https://github.com/tazzkiller/PGR4_2026) | Another racing game: `analysis.toml`, setjmp/longjmp, SEH funclets, CRT mapping, import audit | **No licence: read, copy nothing.** |

### 3.1 From fm4-static-recomp (method)

Read at v0.3.3 (2026-12-13), through the GitHub API; nothing cloned or run. **ShiftGlue is itself a fork of
ReXGlue** (via Pinyon Shift, the Forza Horizon port): same `rex::` namespace, `rexglue codegen`, same analysis TOML
keys. So its method carries over almost one to one. It has nothing on Forza 3 (its issue "FM3?" says maybe later).

| Idea | How FM4 does it | What we do |
|---|---|---|
| Supported discs | `config/supported-discs.json`: title ID, per release media ID + code image + SHA-256 of every extracted file; disc 2 as a list of STFS packages with size and SHA-256. No ISO hash, no TU. | Same shape, plus the ISO SHA-1s and version/region the brief asks for. |
| Code-image check | Build is tied to one `default.xex` (SHA-256 at build time); at run time, before the module starts, the game folder's `default.xex` is hashed and a mismatch stops with a message box. | Same, in our app's path hook. |
| Disc 2 / DLC | Disc 2 is STFS packages, installed through the SDK `ContentManager` into the user data's `<title>/00000002` (marketplace content); DLC licence bits set to all. | Expect the same for FM3: Phase 1 checks disc 2's layout. |
| Title update | Not applied. | We decide in Phase 1 (section 5). |
| Debug / A-B options | `DEBUG_OPTIONS.md`: console pacing on/off, vblank overrides, a physics CSV log (`fm4_physics_log`), hook census, draw skip/log, resolve dumps, readback switches, XMA fix switches, each one an option. | A `docs/DEBUG_OPTIONS.md` from day one, every switch listed with its default. |
| Honest FPS | Counts **guest frames submitted** (not host presents), over ≥250 ms windows; real pacing from a per-frame trace (guest swap / consumed / present timestamps). Disabled an SDK dialog that caused extra presents. | Our counter and `frame_stats.py` report guest frames and host presents separately. |
| Scripted routes | Lines `<start s> <duration s> <controls>`; `@event` re-anchors times to a game event fired from a hook (e.g. a screen appearing); screen known from logged UI strings; routes push against a list's edge first, then count. | Our fork's input scripts plus **event anchors** (wait for a screen, not a clock): fixes FS3's wall-clock drift. |
| Codegen | Scripts add every "not in any function" target and pointer-only code; hand `[[switch_tables]]`; setjmp/longjmp hooks; `[rexcrt]` maps the CRT's fibers to host fibers; a list of audio functions exempt from FMA emulation; ~50 mid-asm hooks. | Same tools idea; FS3's scanners first. Check FM3 for fibers. |
| Engine facts (FM4) | Car physics **359 Hz** (`PhysicsSettings.ini`), substeps per tick from the real frame time; main loop once per vblank (every 2nd in menus); main thread is the CPU bottleneck; audio is **FMOD over XMA**; archives are `.zip` with LZX (method 21) members; game database `gamedb.slt` (SQLite); MSAA via predicated tiling chosen by render scenario; car thumbnails need resolve readback. | All **(expected)** for FM3; Phase 1 confirms each. |
| Licence | BSD-3; SDK BSD-3 with LGPL FFmpeg/libmspack, GPL-2 binutils in the code generator; some game-derived data files. | We copy no code or data from it. |

## 4. Lessons that apply from day one

From FIFA Street 3 (NOTES.md there), checked first before debugging anything ourselves:

1. **SDK fixes already in our fork**: the generated PCH includes `rex/platform/exceptions.h` (SEH titles); `<excpt.h>`
   at file scope; `PM4_CONTEXT_UPDATE` and the XMA next-buffer message at debug; input scripts, `snap`, `set`.
   Runtime config needs `gpu_plugin = 'xenos'`.
2. **Pacing**: `vsync = false` fires vblank at 1000 Hz and a vblank-paced game runs fast. Keep `vsync = true`, lock the
   guest vblank to the display (`vblank_from_display`). NVIDIA blocked `vkQueueSubmit` ~16 ms with immediate/mailbox
   present in borderless: FIFO fixed it. Raise the Windows timer resolution (1 ms waits became 16 ms).
3. **Even motion**: 60 FPS can't be even on 144/165 Hz; the "Automatic" frame rate is in the fork already. Don't rely on
   switching the display's refresh rate (Windows 11 fakes it on G-Sync displays).
4. **Renderer choice is measured, not assumed.** FS3: D3D12 washed players out, Vulkan was right; host render targets
   vs FSI compared per scene; host was faster on the Deck. Forza does the same comparison in Phase 3-5.
5. **CPU reads of GPU-drawn images** come back black unless resolve readback is on for them. Forza candidates
   **(expected)**: photo mode, the paint/vinyl editor preview, car thumbnails, storefront/garage pictures, replays'
   saved thumbnails.
6. **Byte-offset jump tables with no bounds check** in the function itself: pin as `[[switch_tables]]` with the size
   the callers enforce.
7. **Missed-function scan rules**: data pointers only to a valid first instruction; lis/addi pointers only when their
   first instruction touches no r14-r31; never inside a function .pdata already covers.
8. **Test-loop traps**: wall-clock input timing drifts, so start scripts from a saved profile and leave 5-6 s between
   menu presses; quote paths with spaces (this project's path has two); don't name a tool after a Python module;
   `PrintWindow` / `SetForegroundWindow` block on the game's window thread; stopping the task that launched the game
   kills the game.
9. **Pictures through the game**: input-script `snap` and `present_capture_interval_ms`, never screen copies.
10. **Wide pictures**: the game may have no memory for more than 1920x1080 of pixels: draw fewer lines at a larger
    GPU draw scale. Wider views show where the world model ends: fill it.
11. **Releases**: Windows by the release script, Linux in WSL Ubuntu 24.04 (glibc 2.39 = SteamOS). Push the SDK fork
    before the main repo; full commit sha in `gh release create --target`; check hashes after upload.
12. **Local AI helper** (`F:\AI\scripts\local_helper.py`): for 20+ similar items (describing snap sheets, sorting
    log lines or player reports, summarising long logs). Not for debugging, reverse engineering or code. Its answers
    are spot-checked. **Never running during a game, FPS, stutter or timing test**: `--stop` before those.

Rules for the whole project (from the brief): ask before installing anything and before every commit to a public
place, push, release or public post; no game files in the repo or a release; test copies only (never the disc images,
real saves or other projects); measured, not guessed; compare with the console before "fixing"; every change from
stock behaviour has a switch; a "Tried and wrong" list in NOTES.md; stop only programs I started, by process id; don't
change system settings; **performance baseline: the Steam Deck at 1280x720, locked 60** (or the console's own rate in
modes that run lower). **From 2026-12-19, owner: every run on the PC uses the RTX 4090, never the integrated Radeon 780M**
(it strains the small GPU); the Deck itself is the low-end check.

## 5. Stage A: the 1:1 port

Rules for all of Stage A: stock game code, no hooks that change behaviour, the console's own render size (1280x720
**(expected)**), original frame rate and pacing, `vsync = true`, controller (and wheel) input only, no added UI. Only
fixes that make the PC result match the console, each written down with its evidence and behind a switch.

### Phase 0: setup
- `git init` (local); `.gitignore` for `game/`, `generated/`, `work/`, `out/`, `dist/`, `*.iso`, `*.xex`, `*.xexp`,
  `*.log`, `/Xenia Canary/`, and the two disc images in the project folder.
- From the FS3 layout: `forza3_manifest.toml`, `CMakeLists.txt`, `CMakePresets.json`, `devenv.bat`, `config/`
  (`forza3_functions.toml`, `forza3_scanned.toml`, `forza3.runtime.toml`), `src/` (main, app, hooks), `tools/`
  (the game-independent ones, with paths and ranges made parameters), `tests/input/`, `docs/`, `packaging/`.
- SDK: `third_party/rexglue-sdk` submodule = the fork, new local branch `forza3` from `fifastreet3`.
- **Done when:** the `rexglue` tool builds and runs on this PC.

### Phase 1: know the game
- Extract both discs to `game/` (copies; the images stay untouched). Confirm from the files: two discs, what disc 2
  holds and how the console installs it (an STFS content package, or a disc-install cache **(expected)**), whether a
  title update or DLC is present or needed, and what "Ultimate Collection" changes over the 2009 disc.
- `config/supported-discs.json`: title ID, media ID, version, region, disc number, SHA-1 of
  each image and of `default.xex` (and any `.xexp`). Other images are refused (or, as FS3 ended up doing, allowed with
  an "untested" warning: your call at release time).
- `rexgluerd dump-xex`: image base, size, sections, entry point, compression/encryption, imports. Audit every kernel
  and XAM import against the SDK (implemented / stub / missing). Content, install and marketplace calls
  (`XamContent*`, `XamShowMarketplace*`, `XContent*`), user/profile, storage-device and Live calls matter most here.
- Find setjmp/longjmp, SEH (`__C_specific_handler`, `RtlUnwind`), extra modules (`.xexp`, other XEX, `.dll`-style
  XEX), threads the game creates and their affinities.
- **1:1 target, decided with you:** what a patched retail console with disc 2 installed runs, unless the files give a
  reason not to.
- Data: archives (`.zip` with LZX members, as FM4 **(expected)**), movie format, audio (FMOD over XMA, as FM4
  **(expected)**), game database (SQLite `gamedb.slt` in FM4), save format
  (profile, garage, liveries, replays, photos), how the installed disc-2 content is read at runtime.
- Engine facts to measure, not assume: physics tick (FM4: 359 Hz from `PhysicsSettings.ini`, substeps from the real frame time **(expected)**), render size and MSAA, frame rate per mode
  (race, menus, showroom, photo mode, replays, split screen), thread layout, predicated tiling, memexport use.
- Reference set captured in Xenia Canary (and footage list) for the scenes in section 6.
- **Done when:** `docs/ANALYSIS.md` holds all of the above.

### Phase 2: clean codegen
- Codegen; fix unresolved calls in `config/forza3_functions.toml`: setjmp/longjmp without .pdata, leaf functions
  reached by tail branches, this-adjust thunks, byte-offset jump tables without a bounds check (pin as
  `[[switch_tables]]` with the size the callers enforce). FS3's scanners (`scan_data_ptrs.py`, `scan_code_ptrs.py`,
  `pick_missed.py`) pointed at this game's .text, rules from 4.7. Second scan finds nothing new.
- A title update, if it is the target, means codegen against the patched image (Condemned 2 / PGR4 show how).
- **Done when:** zero unresolved calls, zero fatal stubs, the exe links.

### Phase 3: boot
- Crashes one by one with the guest backtrace, in a numbered boot log in NOTES.md.
- **Scripted loop on day one:** `tools/iterate.ps1` (codegen, build, copy, run, log tail), `tools/run_script.ps1`
  (launch with `--input_script`, fresh user-data folder per run under `work/userdata/`, `snap` frames, log copied to
  `work/runs/`), `snapsheet.py`. A change is tested before and after in minutes.
- Disc 2 content mounted the way the console sees it once installed (decided in Phase 1).
- **Done when:** the intro movies play and the title screen shows with no crash.

### Phase 4: everything works
In this order, each with a `tests/input/` route and a PARITY.md row:
1. Front end: profile, menus, the online items failing as on a console without Xbox Live.
2. **One race start to finish** (quick race, one car, one track): grid, countdown, laps, finish, results.
3. Audio: engines, tyres, music, crowd, menu sounds; no XMA errors.
4. All movies.
5. Controller and rumble; the **Xbox 360 wheel** with force feedback, if the game supports it (and how it asks for it).
6. Profile and saves: create, save, quit, load; garage, settings, career progress.
7. Every offline mode: career (season play), quick race / free play, time trial, drift, and the rest the menus offer.
8. Car and track list **including disc-2 content and DLC**.
9. Paint and vinyl editor, photo mode, replays (watch, save, load), storefront/auction failing offline as on console.
10. Split screen (2 players).
- **Done when:** every row in `docs/PARITY.md` works, and two hours of play have no crash.

### Phase 5: prove 1:1
Work through the gate in section 6. Each difference is fixed, or shown to be the original look with reference
evidence. You sign off; I don't declare it.

### Phase 6: package
- A portable folder: exe, runtime DLLs (incl. `rexgpu-xenos`), the VC++ runtime, `forza3.toml`, README, licences,
  `VERSION`, `recomplauncher.json`. **No game files.** Tested from a clean folder elsewhere before any release.

## 6. The 1:1 gate (Stage A is finished only when all of these hold)

| Area | Check | Evidence |
|---|---|---|
| Picture | Same-spot screenshots match the reference at the console's resolution: geometry, textures, car paint and reflections, lighting, shadows, post effects (bloom, motion blur if any), HUD, fonts | Side-by-side sets: menus, garage/showroom, several tracks, cockpit/bumper/chase cams, replays, photo mode |
| Movies | Every movie plays, right colours, in sync | List of all movie files, each ticked |
| Audio | Engines (per car class), tyres, collisions, music, crowd, menu sounds; right pitch and mix, no crackle or drift | Recordings vs reference; no XMA errors in the log |
| Timing | Same frame rate per mode and same game speed as the console | Stopwatch: **lap times and race clocks vs console footage**; frame-time logs |
| Physics | Same car behaviour | **A replayed recorded input gives the same lap time** (if the game is deterministic; Phase 1 finds out) and the same lap as the console footage where we can match setups |
| Input | All buttons, sticks, triggers (analog throttle/brake), rumble; wheel and force feedback if supported; no added latency beyond the display's | Scripted input tests, latency measurement |
| Saves | Create, save, load; a real console save loads here if you have one | Save round trip |
| Stability | No crash, no hang, no frame over 2x target in a 2-hour session; memory flat | Hitch log, committed-memory log |
| Content | Every mode, car, track and DLC reachable | Checklist |

## 7. Stage B: a native-feeling PC port

Starts only after your sign-off on section 6. Rule kept for good: **every option's default reproduces the Xbox 360
exactly.** A new feature is an option, never a changed default.

### The recipe (every option, the same way, as in FS3)
1. A setting in `forza3.user.toml` (a cvar) whose default is the console behaviour.
2. **The same row in three places with the same choices**: the in-game settings page (inside the game's own menus),
   the game's launcher, and `packaging/recomplauncher.json` (`set` per choice, `defaults` = the game's default).
   Add a row to one and you add it to all three.
3. A 1:1 A/B test: option off = console picture/behaviour (freeze a frame under the pause menu, snap, switch on, snap,
   switch off, snap: "back off" equals defaults pixel for pixel, `tools/imgdiff.py`).
4. A release-notes line: what it does, its default, applies now or at restart.

### Likely options (order decided with you after Stage A)
| Option | Notes |
|---|---|
| Resolution and render scale | FS3's rows; check the half-pixel-offset seam fix applies here |
| Aspect ratio 16:10 / 21:9 / 32:9, HUD at the edges | Field of view per camera; fill where the world model ends |
| Frame rate above 60 at the real game speed | **Hardest item.** With a fixed physics tick the simulation must stay at the console rate (interpolated presentation) or every step must scale. Measure lap times vs 60 FPS; never changes the default |
| Upscaling (FSR 1 / CAS), anti-aliasing, texture filtering | From the fork |
| Controllers (SDL), keyboard | Step 1 done (NOTES "Keyboard and controllers"): SDL pads, keyboard driving (FH5 layout) and menus, steering smoothing, key rows in PC SETTINGS; keyboard prompts (key caps drawn into the game's button pictures, NOTES "Keyboard prompts"); mouse clicks and wheel. PlayStation / Nintendo prompts (NOTES "Controller prompts"). Pointing at menu rows moves the focus (`forza3_mouse_rows`, NOTES "Mouse") |
| Performance overlay (owner, 2026-12-19) | Done: SDK overlay taken on `forza3`; Forza's theme and HUD areas per screen (NOTES "Performance overlay"). Open: the game's own font |
| Wide screens, same-spot checks (owner, 2026-12-19) | Hint line, HUD mirror and 32:9 cockpit fixed; side scenery checked at 21:9 and 32:9 on Camino Viejo de Montserrat, New York Circuit and Sunset Peninsula (NOTES "Same-spot checks"); 16:10 filled, Vert+ (NOTES "16:10"; SDK ui_squeeze_y with the predicated-tiling fix). Open: replays (owner: needs a race driven to the finish) |
| Final check at defaults (owner's finish list, 2026-12-19) | Done: one cold run, every setting at its default, empty shader cache: 60 FPS in menus and race, 1 pipeline built in play (the pre-race shot), pictures as the warm run (NOTES "Final check at defaults"). 2026-12-20: that one prepared too, **0 built in play** on Sunset and on Amalfi (disc 2) from an empty cache (NOTES "Zero builds on a cold boot"). Slow race frames and loading pauses stay documented as the game's own work |
| **Racing wheels with force feedback** | SDL haptics / DirectInput FFB mapped from the game's own wheel output |
| Settings page in the game's menus, in-app updater, Linux and Steam Deck builds | As FS3 |
| Native Linux release (2026-12-20) | Done locally: tarball from WSL (NOTES "Native Linux release"), disc check passes. **AppImage: waiting on the owner's OK for the AppImage runtime for this game** (given for Top Spin 3 only); the script makes it once tools/appimage/runtime-x86_64 is there, the manifest already names it; Deck (2026-12-20): cold boot 0 builds in play; race native 53.6 FPS vs Proton 50.5 at ~14.3 W (neither 60: the SDK's GPU command thread is the bottleneck, 16.8 ms of CPU a frame, IssueDraw + register writes; the render thread spins on its fence; fixes are SDK work, open); launcher-style test passes (NOTES "Steam Deck, native build") |
| RecompLauncher audit 2.1 (2026-12-20) | Done except D4 (setup window in place: owner's call) and C5 (disc dumps): NOTES "RecompLauncher audit 2.1"; not tried in RecompLauncher itself |

### RecompLauncher (from the first release on)
- `packaging/recomplauncher.json` from FS3's. **The schema supports several discs and an update**: inputs with role
  `disc` (ids `disc1`, `disc2`, labels "Disc 1"/"Disc 2", a `check` on each, no `game` input) and role `update`
  (and `dlc`). Each is passed to the program by its own argument (`--disc1={input:disc1}`). The schema notes "no
  multidisc hashing", so the game checks the discs itself. Both discs, `check.ids` = this game's title ID,
  `--launcher=false`, `{install}/forza3.user.toml` with `game_path`, saves and logs folders.
- `RECOMPLAUNCHER=1`: saves to `RECOMPLAUNCHER_DATA`, shader cache to its `cache` subfolder; an explicit
  `user_data_root` / `cache_root` still wins; the game's own update check and its "check at start" row are off and the
  Updates page says RecompLauncher updates the game (FS3: `src/fifastreet3_app.h`, `src/fifastreet3_update.cpp`).
- Every release (Windows and Linux) carries `recomplauncher.json`; before each release: validate against the schema
  (WSL `python3` + `jsonschema`) and check the JSON parses. Listing in the catalog: ask you first.

## 8. Risks

- **Size and speed.** Forza 3 is a much bigger, more CPU-heavy game than FIFA Street 3 (several busy threads, a fast
  physics tick **(expected)**). A locked 60 at 720p on the Steam Deck is the target and may be the hardest part of
  Stage A, not Stage B. Profile early (Phase 3), on the Deck as well as the PC.
- **Disc 2 install.** If the game expects installed content in a specific package form, we must present disc 2 the
  same way (and RecompLauncher must pass both discs). Found in Phase 1.
- **Title update.** If the 1:1 target needs one and the Ultimate Collection doesn't already include it, codegen works
  on the patched image, and RecompLauncher needs an `update` input.
- **SDK gaps**: content/marketplace, storage-device, wheel/force-feedback and Live calls may be stubs. Found in the
  import audit; fixed in the `forza3` branch as small patches.
- **GPU**: heavy use of resolves, predicated tiling, MSAA and maybe memexport; readback paths for photos and liveries
  cost frame time. Renderer path chosen by comparison against the reference, as in FS3.
- **Determinism**: if physics isn't deterministic across runs, the "same lap from recorded input" check becomes a
  statistical one (lap-time spread vs Xenia's and the console's).
- **Nothing here has been run yet.**
