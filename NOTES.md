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
- Discs extracted with `tools/extract_iso.py` (read only from the images): disc 1 -> `game/` (6.73 GiB, 3,059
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

Each one has a switch; defaults are the setting that matches the console.

- `853ff0d2` Each distinct empty resolve is logged once; `renderdoc_capture_guest_frame` (debug, off).
- `a3221785` **Texture exp_adjust comes from fetch constant word 3** (was read from the wrong word). Fixed the dark
  3D (shader `kVersion` 13).
- **7e3 output clamp** (`host_render_target_clamp_7e3`, default true): on the host render-target path, colour
  written to a k_2_10_10_10_FLOAT target is clamped to 0..31.875 (alpha 0..1), what the console can store. The host
  target held -65504..1992 without it. No visible change yet; kept because it is what the console does
  (`kVersion` 14; 15 was a reverted experiment, now 16).
- **Explicit invalidations reach unwatched pages** (`physical_invalidate_unwatched`, default true): see "AMD road
  stripes" below. src/system/xmemory.cpp, `PhysicalHeap::TriggerCallbacks`.
- **Read back resolves of chosen sizes** (`readback_resolve_force_size`, "WxH[,WxH]", SDK default empty; Forza's
  config/forza3.runtime.toml sets '32x512'): a resolve whose destination pitch x height matches is copied back
  into guest memory at once, like the console's resolve, even with `readback_resolve=none`. Fixes the road
  streaks (see "Road streaks"). Vulkan only (the D3D12 backend is not used). src/graphics/util/draw.cpp
  (`IsReadbackResolveForcedSize`), vulkan/render_target_cache.cpp, vulkan/command_processor.cpp.
- **Controller recording** (`input_record=PATH`, off by default): writes player 1's real pad as an input script
  (hold/stick/trigger lines on the --input_script clock). Round trip checked: race_quick driven through the
  virtual pad (`--input_backend=sdl --hid_virtual_pad=xbox360`) recorded to 12 lines within ~20 ms of the script
  (rec1); replaying the recording alone reached the race (rec1play, tests/input/rec1_replay.txt). A press can
  show as held longer when the game does not poll (loading). `tools/record_play.ps1 -Name X` plays normally and
  records to work/recordings/X.txt with saves in work/userdata/X.
- `87d9e570` **Depth -> stencil-bit transfers kill unset bits** (bug fix, no switch: the old result matches
  nothing the console does). On GPUs without VK_EXT_shader_stencil_export (NVIDIA; AMD has it and was always
  right) the render-target ownership transfer writes stencil one bit per draw, killing pixels whose bit is 0.
  For a depth source only the stencil texture is bound in that mode, so the code that builds the tested value
  sat behind "is a depth texture bound" and the shader never killed: every transferred stencil came out 255.
  Seen as the **cockpit view**: the game clears EDRAM through a 640-wide 4x MSAA alias (depth 0, stencil 0),
  the 1280x720 2x scene target inherits it, the cockpit marks itself with stencil 10, a full-screen draw sets
  depth 0.5 where stencil != 0 so the world (depth range 0..0.5) cannot overdraw the interior. With 255
  everywhere the windscreen was masked too and showed flat grey (rdcock1 capture; cock3 grey, cockamd1 right on
  the AMD iGPU, cock4 right on the RTX 4090 after the fix). In-race the camera button is RB
  (gamedb.slt ControllerLayouts: RightShoulder = SwitchCamera), tests/input/cockpit_views2.txt.
- **`SettingsModel::DefaultRows()`** (uncommitted): the rows as RestoreDefaults would leave them, computed on
  a copy, nothing applied (PC SETTINGS' RESET TO DEFAULT; RestoreDefaults split into LoadDefaults + apply).
- Debug only, all off by default:
  - `debug_clear_gpu_caches N` (command, for input-script `set`): at the next frame end clear 1 = all GPU caches,
    2 = textures only, 3 = the GPU copy of guest memory only; 4 = compare the GPU copy of guest memory with guest
    memory and log valid pages that differ (with the first differing bytes).
  - `debug_log_texture_loads_range` / `debug_log_shared_memory_range` ("start-end", hex physical): log texture
    loads, uploads and CPU-write invalidations that touch the range, with guest thread and lr.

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
- **Darkness: fixed** (SDK a3221785). The post chain read its textures with the wrong exponent bias: exp_adjust
  is in fetch constant word 3. The "depth compare NEVER" lead was a RenderDoc artefact (the replayed state, not the
  game's).
- Ruled out for the darkness: async shader compilation, resolve readback (fast/full), FSI path.

### Car paint corruption (NVIDIA): NVIDIA shader compiler, conditional texture samples - fixed

Magenta car in the showroom, confetti on the race car, NVIDIA only (AMD clean). Captures: work/rdc/rd3.

- **Nondeterministic**: the same capture replayed twice gives different results (first differing draw 1881,
  ~160 pixels per replay pair). Inputs, constants, textures (all mips) identical.
- Method: tools/rd/shaderedit.py + tools/rd/se_try.sh replace the draw's pixel shader with edited SPIR-V in
  replay and count differing pixels over 4 replays (spirv-as/-val/-dis built from the SDK's own SPIRV-Tools
  sources into work/spvbuild, nothing installed). All 298 dumped shaders pass spirv-val.
- Bisect: fixed LOD for all fetches -> 0 differences; per fetch only the first cube map fetch matters. Its
  derivatives are fine with an interpolant as input, so the gradient values vary; but the inputs themselves are
  deterministic. Changing the shape of the code around it removes it: the never-taken signed-view sample after it
  removed, or given a fixed LOD, or both the unsigned and signed samples made unconditional -> 0 differences.
  Unsigned unconditional alone -> 0 in that draw; still faint stripes and a blue rear window in game.
- Cause (driver 610.88, RTX 4090): NVIDIA's compiler mishandles explicit-gradient samples inside (uniform) branches when another one
  follows. Fix (SDK): `spirv_unsigned_sample_unconditional` and `spirv_signed_sample_unconditional` (both
  default true; unused views have a null descriptor, or a dummy image without nullDescriptor). With both:
  NVIDIA race and showroom match AMD (nvdef1 / amddef1). Cost on the AMD iGPU, race start, 45 s:
  42.0 ms per frame branched vs 41.5 ms unconditional (amdperf_off / amdperf_both) - none measurable.
- Not the cause (each tested, NVIDIA still corrupt): centroid (`debug_vulkan_no_centroid`), uninitialised
  gl_SampleMask (now initialised anyway: `spirv_init_sample_mask`, spec), Invariant colour outputs
  (`debug_spirv_no_invariant_color`), float controls (`debug_spirv_no_float_controls` - changes the pattern to
  orange, not a fix), OpKill, direct host resolve, divergent cube face selection (branchless ALU cube and fetch
  coordinates: no change, reverted), the null descriptor of the unused signed view.

### FSI path: black boxes around road decals (NVIDIA) - open

`render_target_path_vulkan=fsi`: black rectangles around the grid markings and car shadow (also in older runs
exp1fsi). Host path (default) is clean. FSI is not needed on any target GPU now.

### NVIDIA frame time, host vs FSI (RTX 4090, race start, 45 s)

Both locked 60.0 fps, worst frame ~18 ms, one 42.8 ms hitch on host. GPU far from limit; not informative.

### Car shadow box (all GPUs): 16-bit integer resolves and textures - fixed

**Seen:** a dark rectangle on the road around the player's car (and the cars near it), with hard
edges; showroom car too dark, rims almost black. Same on NVIDIA and the AMD iGPU.

**Chain** (RenderDoc, rdshadow): the game draws a top-down height map of the nearby cars into a
k_16_16 render target, resolves it to a k_16_16 texture (1BE83000), blurs it into a second
k_16_16 target and resolves that to 1BF83000; the road and car shaders sample the result. Inside
the map's area the road shader darkens by the map's R channel, which was 0 everywhere -> the box.

**Cause, from the game's own registers** (`debug_log_fixed16_resolves`, fetch constants in the
capture):
- Height map resolve: RB_COPY_DEST_INFO number format 3 (**signed integer**), exponent bias +10;
  read back with fetch constant num_format = **integer**, signed, exp_adjust -15. On the GPU that
  is round(v * 2^10) stored as int16, read as int * 2^-15 = v/32 (the k_16_16 target's +-32
  range becomes +-1).
- The SDK ignored both number formats: the resolve shaders always packed 16-bit destinations as
  clamp(v, 0, 1) * 65535 (everything saturated to 0xFFFF), and texture fetches always returned
  normalized values (raw / 32767, then * 2^-15 -> ~0). The blur pass then produced R = 0.
- Second resolve: number format 0 (unsigned normalized), bias 0: the old packing was already right.

**Fix** (each with its own switch, default on):
- `resolve_16bpc_number_format`: resolves to k_16 / k_16_16 / k_16_16_16_16 follow the
  destination number format (0 unorm as before, 1 snorm, 2 uint, 3 sint). The SDK has only the
  compiled resolve shaders, so `tools/patch_resolve_spirv.py` patches the SPIR-V word arrays in
  `vulkan_spirv/resolve_full_{16,32,64}bpp{,_scaled}_cs.h` (disassemble, add the packing paths,
  reassemble, spirv-val). Off: the CPU passes number format 0, the shaders take the old path.
- `spirv_texture_integer_num_format`: texture fetches with num_format = integer on 8- and
  16-bit-per-component formats return the raw integer (normalized value * 255/127 or
  65535/32767) before exp_adjust. Translator kVersion 21.

**Result:** box gone, shadow map holds the car shapes (height map +-1 range as intended),
showroom car lighting brighter with silver rims; NVIDIA and AMD match (shfix1, shoff1,
shfixamd1, rdshfix). Cost on the AMD iGPU, race_perf: 33.3 ms with vs 33.0 ms without.
Still to compare with console footage: the strength of the soft shadow under the car.

### Playing further (2026-12-15, NVIDIA, default settings)

- **Audio** (audio2, `debug_audio_dump_raw`): 170 s of the guest's own frames, 6 channels all carrying sound, no
  NaN/Inf, sample steps at frame boundaries the same size as elsewhere (no seams), frames arrive at real-time rate
  (`audio_stats`: 187.5/s, no silence chunks after start). Centre channel peaks at 1.54 (392 samples > 1.0): the
  game's mix, not ours. One `XmaContext ... input offset exceeds buffer size` per run, no audible effect measured.
- **Driving** (race_drive.txt): full throttle, 80 s, 60.0 fps, worst 18 ms. Collision with the first-corner wall,
  rewind hint, HUD, braking boards all fine.
- **Pause menu** (race_pause.txt): Resume, Restart, Photo Mode, Audio, HUD, Rewind, Quit Race.
- **Photo Mode** (race_photo_quit.txt): free camera moves and renders correctly; "take photo" shows the logo and
  spinner (saving the photo not checked yet).
- **Quit Race** (race_quit.txt): confirm -> POST-RACE ("You placed 8th") -> Continue -> loading -> PRE-RACE of the same
  intro race. The intro race has to be **finished** to go on; quitting loops back to it (intro_explore.txt).
- **Assists & Difficulty** (assists.txt): game difficulty, autobrake, ABS, stability, traction, shifting, suggested
  line - no steering assist, so a script cannot finish the intro race. D-pad down in a race cycles the telemetry
  pages (works).
- **Restart** (race_restart.txt): pause -> Restart -> confirm -> PRE-RACE -> Start Race.
- **Profile save**: a fresh profile writes ForzaProfile (ForzaProfile, PlayerDatabase, VersionFlags, NeedsAA +
  header) under user data; booting with that save (load_profile.txt, -Save) opens it without the not-found probes.
- Log noise: "Failed in backend" for the harmless empty band resolves (~36,000 lines per 3 min run) is now logged
  for the first 16 per EDRAM mode and every 4096th.

### AMD road stripes: fixed (physical_invalidate_unwatched)

On the AMD GPU about half the runs drew cyan stripes and blocks on the road from the pre-race screen on, then
stayed for the whole run (17 runs: 12 striped). No switch for render targets, stencil export, SNORM, sparse
memory or texture load paths changed the rate. AMD captures don't replay (device lost, no MSAA readback).

How it was found (tests/input/race_clearcache.txt, race_cleartex.txt, race_clearmem.txt, race_comparemem.txt):
- Clearing all GPU caches mid-race made a striped road clean: the game's data is fine, a GPU copy is stale.
- Clearing only textures did not; re-uploading only guest memory did: the GPU copy of guest memory is stale.
- Comparing that copy with guest memory (`debug_clear_gpu_caches 4`): in striped runs only, physical
  1FCA1000-1FCA3FFF differ (121 bytes): a 64x64 k_8 linear texture at 1FCA0000 that the game rewrites ~45 times
  per run. Guest memory has the new bytes, the GPU copy the old ones.
- Logging that range: clean runs see two exact-range invalidations of 1FCA0000+4000 from guest thread B (lr
  826FA0F4); striped runs see one. The second was dropped.

Cause: `EnableAccessCallbacks` never arms a write watch on pages the guest has read-only or inaccessible, but the
upload still marks them valid. If the GPU uploaded the texture in such a window, the game's next explicit
invalidation (file read, decommit, release, protect: all "exact range") found no watched page, and
`TriggerCallbacks` returned before telling the GPU. The next CPU write then went unseen. Timing decides whether
the upload lands in that window, hence random runs and more of them on the slower GPU. Upstream Xenia has the same
early return.

Fix: exact-range invalidations always reach the GPU caches. Faults are not exact-range and only ever hit watched
pages, so they behave as before. Result: AMD 9 runs, 1 striped (amdon6) - was about 1 in 2; NVIDIA unchanged.
Second part: a page uploaded after the game released it (guest no-access, so no watch) and before it was
allocated again was never invalidated either - physical Alloc / AllocFixed / AllocRange with commit now
invalidate their range too (same switch; done after dropping the heap lock, the GPU callback takes the global
lock). With both: AMD 8 runs, 0 striped (amdfx1-8), 7 exact invalidations of the texture range per run.

Still seen by the compare in every run, before and after the fix: 1-5 pages at 142xxxxx-145xxxxx differ (guest
`00 00 04 00 .. 01` patterns, GPU float data). Probably a buffer the CPU is rewriting for the next frame while the
compare runs; not confirmed.

### Compared with console footage (YouTube Fpk5r0SRkj0, 360 playthrough part 1)

- 3:25 grid, 3:34-3:42 first corners, 6:00 intro race: every car casts a **dark sun shadow to its left** on the
  road; the asphalt is smooth dark grey.
- 6:30 CAR SELECT (white showroom): a soft grey shadow under the car.
- Ours (drivefix1, rdroad, rburst1): no sun shadow on the road and none in the showroom - still open after the
  16-bit fix above; and bright dashes/streaks over the asphalt (next section).

### Road streaks (all GPUs, with and without the 16-bit fix) - fixed (readback_resolve_force_size = '32x512')

**Cause (2026-12-15 night, runs striphdr1-5, rbfull1, rbwin1, rbres2-4, rbsize1-3):** at race load a road-detail
baker (state machine `sub_82B01BA8`: state 2 makes 64+64 32x512 k_8_8_8_8 headers and 64+64 32x512 DXT1 headers
through `sub_82B00750` -> `sub_8250DA18` (XGSetTextureHeader) and 64 KB blocks from the pool, heap 32; state 4
`sub_82B01220` renders one strip per step (`sub_82B00FB0`) - 128 steps, 128 GPU resolves of 32x512 fmt 6 into the
k_8_8_8_8 blocks; state 5 `sub_82B019C0` finishes) bakes asphalt grain. The DXT1 strips the road samples are then
filled **from the guest copy of those resolves**. The SDK's default `readback_resolve=none` never copies resolve
results back to guest memory, so the strips were made from whatever the 64 KB blocks held: menu pictures
(the pool reuses the menu track's freed `.gpu` block) -> bright streaks, or zeros -> a clean road with no grain.
- With `readback_resolve=full` every strip holds a complete DXT1 texture (1024 blocks, the tiled positions only,
  identical hash every run: 3E9160D1A2D9BF64 for the strip at 0x09CA0000) and the decoded strip is asphalt grain.
  Without readback the same strip is 340 bytes (zero1-like placement: 32 KB of menu data).
- Reading back only resolves up to 64 KB (`native_render_force_resolve_readback_max_length=65536`, rbwin1) is
  enough: 135 of 135 strip uploads complete, though that run placed the strips at 0x0A13E000 (a streaky spot).
- Only the bake uses 32x512 resolves: in 34 s of driving (rbres3) there are exactly 128, all within 0.4 s at race
  load. So `readback_resolve_force_size = '32x512'` costs 128 GPU drains at race load (bake 0.4 -> 0.6 s) and
  nothing per frame. Result: rbsize1 136/136, rbsize2 132/132, rbsize3 40/40 strip uploads complete; road clean
  with grain at 58-87 mph where zt4 (same script, before) showed heavy streaks at 85 mph.
- Measuring hooks (baker states, strip header bases, a watch armed at race load through env FORZA3_WATCH) are
  kept in work/patches/measure_strip_baker_hook.cpp.
- Which code turns the k_8_8_8_8 blocks into DXT1 was not found: hardware watches on the first block and on a DXT1
  strip through the 0xA, 0xC and 0xE aliases saw no game CPU access during the bake, no resolve targets the DXT1
  range and no memexport draw runs. It reads the guest copy (that is what readback changes); the writer is not
  game code through those aliases.
- The menu track (`uitrack.stx.bin` .gpu, 27 MB, heap 33) is not freed through `sub_826F8B18`, but heap 32 starts
  handing out its whole range at race load (bundle2/3: first heap-32 block inside it at race load, then 675) -
  the game releases that region in bulk. Normal game behaviour; it only decided what the stale data looked like.

**History of the search** (kept for reference):

**Seen:** bright grey dashes all over the asphalt, along the driving direction, worst near the camera; strength
changes between runs (rburst1: whole road whitish). The owner's "flickering road" in the intro race. The console
road at the same spots (3:34-3:42) has none. Same with `resolve_16bpc_number_format=false
spirv_texture_integer_num_format=false` (driveoff1), so not caused by that fix.

**Chain** (rdroad capture, tests/input/rd_drive.txt; pixel 1172,38 of the HDR target):
- One road draw (7772) writes the pixel; streak pixel 0.367 vs neighbour 0.248.
- Its shader adds texture slot 0 straight onto the asphalt colour: r10 = tex0.wxyz, r11.xyz = r10.yzw + c1.xyz
  (c1 = 0.29 grey).
- Slot 0: k_8_8_8_8, 512x512, 10 mips, tiled, swizzle zyxw. Its mip 0 holds exactly the streak pattern (thin
  bright parallel lines on black, all four channels alike). The other road textures are fine: slot 1 tyre marks
  (BC3), slot 2 asphalt (BC3), slot 7 (BC1), slot 11 shadow map.
- The texture is **rendered by the game every frame, not loaded from disc**: logging its memory
  (`debug_log_shared_memory_range`, `debug_log_texture_loads_range`, run rlog1) shows the GPU writing its
  mip levels about 300 times each in 30 s (resolves of 0x40000, 0x10000, 0x4000, 0x1000 bytes = mips 1, 2, 3, 4+),
  and the texture cache reloading the mips 2709 times. Its address changes between runs (09296000 in rdroad,
  09170000 in rlog1).

**Where the streaks come from** (rdroad4 and rdroad6 captures, logs rlog3-rlog8, scmp1, `debug_log_resolves_range`,
`debug_log_texture_loads_size`, `tools/decode_xenos_bc1.py`):
- The 512x512 texture is rebuilt over a four-frame cycle (~66 ms): frame 1 renders and resolves the top 512x256
  of level 0 (EDRAM pitch 560, base 0), frame 2 mip 1, frame 3 the bottom half (base 112), frame 4 mips 2-9.
- The level-0 draw (rdroad4 capture 2, event 2604, viewport 512x256) reads the asphalt (BC3) and **four 32x512 BC1
  strip textures** with four 2x2 transforms (c1-c4), and outputs a weighted difference of strip samples
  (`(r3 - r2)`, `(r5 - r4)` times c5.x, dotted with c6). Strips all zero -> output zero -> clean road.
- The strips are sub-allocated by the game from its own pool (08EF0000+B2F0000, the range it passes to
  `MmSetAddressProtect` at race load) in groups of four as the car moves along the track (~70 loads per drive).
- **Their memory is never written by anyone** - no CPU write, file read, resolve or GPU write logged before or
  after the upload; the GPU copy equals guest memory (`debug_clear_gpu_caches 4`: 0 of 45,322 pages differ).
  They are drawn with whatever the pool held before.
- Where the pool puts them decides the run (6 of 6 logged runs): at 0x11xxxxxx the memory is zero -> **clean
  road, as on the console** (rlog7, zero3, rdroad4, rdroad6); at 0x09xxxxxx-0x0Axxxxxx it still holds menu data -
  decoded, the first strips are pieces of car pictures (red paint, a blue car, chrome; work/texdump_rlog6) ->
  **streaks** (rlog5, rlog6, rlog8, zero1, zero2, scmp1). The placement varies with timing (RenderDoc runs land
  at 0x11 more often).
- Clearing every GPU cache on the grid (tests/input/streak_clear1.txt, stclr1b/c) does not help: the stale data
  is the guest's own.

**2026-12-15 evening** (runs stripw1-8, reads1, decomp1, opens1, gpusec1; tools below):
- The strips are bound through a prebuilt array of D3D texture headers (0x80 apart, at about 0x2EA1xxxx,
  dword0 0x81000002, dword2 0x003FE01F = 32x512) with a {header, data} slot table (0x10000 apart). Neither the
  headers nor the table change while driving (write watches). The draw path is `sub_8279A258` (material
  texture loop) -> `sub_824AE8E8` (SetTexture). All ~130 slots in a run are dirty (stripw1: 0x0A080000-0x0A48F000).
- The track's streamed data is `crownjewel.stx.bin` in Tracks/CrownJewel/bin.zip: a CAFF container
  ("CAFF21.11.05.0034", 41,477,716 bytes, LZX method 21): header 0x190, `.data` 0x4B4C4 (1086 "texture" records:
  format, size, mips), `.gpu` 0x2743000. The game reads all of it at race load (259 reads in 0.5 s: 32 KB chunks
  into two alternating buffers, `sub_828A4D18` zip stream -> `sub_82A826E0`/`sub_82A82CD8` LZX -> memcpy
  `sub_82530850`); every read succeeds (`--debug_log_reads_file`).
- **The decompressed `.gpu` section is in guest memory, correct**: five 16-byte signatures from it (offsets
  0x12020 .. 0x2700000) sit at exactly .gpu base + offset, base = physical 0x0D8AD000 in gpusec1. So file I/O and
  LZX decompression work.
- **The strip textures do not point into it**: the same run uploads strips at 0x0A1B6000, 0x0A242000, 0x0A24A000 -
  a separate pool whose memory nobody writes. So the strips are either a cache that something should fill
  from `.gpu` (a copy we never see - CPU, resolve or memexport), or their headers were built with a wrong base.
- A race restart (hdrw1, tests/input/race_restart.txt) keeps the same strip headers (a write watch on one saw
  nothing) and the same strip addresses (0x0A0F3000-0x0A4DB000 in that run): the pool and its headers are made
  once, at the first race load, and stay unfilled.
- Strip bookkeeping (slot1): the pool hands out 64 KB blocks; a table of 16-byte records (at 0x2E24Fxxx in that
  run, heap, not static) holds {texture header, block base} pairs, e.g. header 0x2E30BA40 -> block 0xA9EF0000.
  The header's dword1 base is that block (+0x52 flags). Records with 6/4 in word 2 point to other block kinds.
- The strips are not stored on disc: none of the 2317 `.bix` textures in the track's bin.zip is 32x512 (sizes
  128x128 .. 2048x512), and the 373 `*_B.bix` entries are 32 KB tails of those. So, as found before, the strips
  are made at run time - or meant to be empty.
- The loaded stx `.gpu` region (0x0D8AD000-0x0FFF0000 in gpusec1) lies inside the same pool range
  (08EF0000+B2F0000). The 1086 `.data` records do not sum to the `.gpu` size under any simple size unit, so their
  layout is still unknown.
- No-DLC check: without Disc 2 installed the game stops at the "install Disc 2?" prompt (nodlc1/2), so a race
  can't be reached that way.
- The textures are made by `sub_824AE568` (D3D CreateTexture: header from `sub_824ADC90`, memory from
  `sub_822991D8` = XMemAlloc -> `sub_826F9278`, which calls a per-thread allocator object (vtable +36) when
  the title has installed one - the game's pool - else the default path; the address goes into dword1 with
  rlwimi). CreateTexture does not clear the memory; the zero_on_commit test showed kernel zeroing doesn't
  reach these blocks, so it is the game's own allocator that hands them out uncleared.
- Not an address-alias problem (alias1): guest virtual 0x09F78000 and 0x49F78000 are not committed, so the
  CPU has no separate view of a strip; the pool exists only as physical memory (0xA/0xC/0xE aliases share it).
- No outside reports of this artefact in Forza 3 under Xenia (web search, 2026-12-15).
- Memory layout (physlog1, SDK `--debug_log_physical_alloc`): at boot the game takes **one physical pool of
  0x14420000 bytes (324 MB) at 0x08080000** plus 0x3800000 at 0x1C4A0000, sets protections on parts of it, and
  never asks the kernel for physical memory again (63 allocations, all at boot or small). Menus and races are
  both carved out of that pool by game code, so no kernel-side zeroing can reach the strips.
- XMemAlloc (`sub_826F9278`): with the flag at 0x82C62A10 = 1 it serves D3D allocations (AllocatorId 128/129;
  CreateTexture passes 0x8C800000 | protect<<28 = physical, 4 KB alignment, no ZeroInitialize) from the
  game's pool allocator `sub_826F8F40`, clearing only when ZeroInitialize is set.
- But the strips are **not** XMemAlloc allocations: logging every XMemAlloc of 16 KB+ in 0x09000000-0x0B000000
  and every one of 1 MB+ (zt7, zt8) shows none covering the strip range (0x09BF0000-0x09FA8000), from boot to
  race. Another part of the game hands out that raw pool memory - most likely its texture-streaming cache,
  which also held the menu car pictures found in stale strips.
- **Parent block found** (pool1, temporary log hook on `sub_826F8808`, the game's pool allocator: r3 allocator
  object from `sub_821E3670`, r4 heap id, r5 size, r6 alignment): 1 s after boot, heap 33 hands out a
  **27 MB block, 0x19C811C bytes at physical 0x0954D000-0x0AF15000** (caller 0x827A6570); in that run every
  strip (0x0A12C000-0x0A579000) lies inside it. It is a long-lived cache that menu pictures and the road strips
  share; nothing writes a strip after it is placed. No file open fails during the race (only optional DLC
  patch folders, fresh-profile files and the absent `update:` device at boot/menus), so no sign of a strip
  load that fails on PC.
- `sub_82788CF0` is a generic "texture from stream" loader (size from the first XGSetTextureHeader call,
  memory from `sub_826F8808` heap 32, data read through the stream's vtable +40, base set by
  `sub_8250DC98`); its four header calls are format variants, not four strips.
- 0x827A6570 is inside `sub_827A6528(this, size)`, an allocator-interface method (heap id at this+24 ->
  `sub_826F8698` heap lookup -> `sub_826F8808`, 4 KB alignment) with no direct callers (called through a
  vtable). The cache that owns the 27 MB block is one level up: log a guest call stack (or the caller's
  LR saved at r1+0x68 after the prologue) for the 0x19C811C allocation.
- **Owner found** (owner1, temporary hook on `sub_827A6528` logging the caller): the 27 MB block is
  allocated by `sub_82A0D2C0` at 0x82A0D478, a resource-bundle loader: it byte-swaps a file header
  (`sub_82B02CB0`), then allocates one block per section (40-byte section entries, alignment in byte 11,
  heap per section, allocator vtable +12). The same call makes four ~1.9 MB blocks (heap 34) and the 27 MB
  one (heap 38 in owner1, 33 in pool1). So the strips sit inside **a section of a bundle loaded at boot** -
  very likely the GPU data of the front-end bundle, which is why stale strips show car pictures.
- Two readings to tell apart next: (a) that bundle is unloaded for the race and a strip cache reuses its
  memory without clearing it (game behaviour; the console would differ only by placement), or (b) the strip
  headers are relocated against the wrong section base (they belong to the track's stx `.gpu`, loaded at
  0x0D8AD000 in gpusec1). Check: log `sub_82A0D2C0` for the stx bundle at race load (section sizes, bases),
  and whether the boot bundle is freed before the strips appear.
- **Which bundles** (bundle1-3, measuring hooks kept in work/patches/measure_bundles_hook.cpp: bundle
  sections from `sub_82A0D2C0`, pool frees `sub_826F8B18`, pool allocs `sub_826F8808`):
  - The 27 MB block is the `.gpu` section of **`Media/Tracks/UITrack/bin.zip` -> `uitrack.stx.bin`** (the menu
    track; .data 0x8D98, .gpu 0x19C7000, 256 KB aligned), loaded at boot at physical 0x0954D000. It is
    **never freed** (680 pool frees in the range, none of it) and stays loaded through the race.
  - The race track's `crownjewel.stx.bin` is loaded at race start: .data 0x4B4C4 at 0x08880D5C, .gpu
    0x2743000 at physical 0x0D87D000 (bundle3). Its reads end at 19:13:31.299 and the first four strips
    are uploaded at 19:13:31.885 with no other track reads between - so the strips belong to the race
    track's stx load, yet they point into UITrack's `.gpu` (0x0A0DA000-0x0A4B8000 in bundle3).
  - The strip bytes are not UITrack's file data at those offsets (0 of 40 strips match: the menus have
    overwritten that part, e.g. car pictures), and CrownJewel's `.gpu` at the same offsets holds other
    textures (sky/scenery when decoded as 32x512 BC1, work/stripchk), so it is not a plain "UITrack base
    instead of CrownJewel base" relocation either. Offsets inside UITrack differ per run (0x6A3000.. in
    zt7, 0xB8D000.. in bundle3).
  - After the strips, the drive streams `crownjewelout.NNNNN.rmb.bin` and `_0x....bix`/`_B.bix` entries
    straight into the other boot block (0x1C4A0000+0x3800000).
- Next: find the code that creates the strip headers right after the stx load (between the last stx read
  and the first strip upload, ~0.6 s): who picks an address inside UITrack's .gpu, and what it was meant
  to copy there (e.g. a CPU or GPU copy from CrownJewel's .gpu that never runs).
- Next (old): find that owner (the strip cache) and how it places strips - whether it is meant
  to clear or fill a block before handing it out, and what decides the place.
- Earlier lead (weaker now): header setup without XMemAlloc goes through the XGSetTextureHeader wrappers
  `sub_8250D9A8`/`DA18`/`DA90`/`DB00`/`DB78`/`DBD8` (-> `sub_8250D7A0` -> `sub_824ADC90`). `sub_82788CF0` calls
  `sub_8250D9A8` four times - the strips come in groups of four - and is the same function as in the stx
  read path (`sub_828A4D18` zip stream <- `sub_82788CF0` <- `sub_82870918`). So the code that streams the
  track's stx data also builds four texture headers. Next: read `sub_82788CF0` - where the header base
  comes from, and whether it should copy (or read) stx data into the strip blocks; then compare with what our
  run does there (a watch on its header writes, or a guest-call log).
- Next: find the code that builds the strip headers at race load (they appear ~1 s before the first strip upload,
  108 s into tests/input/memscan_drive.txt) and where it takes the base from; the 1086 `.data` records are small
  textures (sizes like 32x16 .. 512x512, mips 1-10), none 32x512; `.gpu` also holds other data (meshes).

(The earlier open question - what keeps the strips zero on the console - is answered above: nothing does; the
console fills them from the resolved data.)

### Missing sun shadow on the road - matches the console (owner confirmed the car list)

Traced in the rdroad capture (and checked in rdroad4, rdroad6, rdshfix) and in live runs:
- The road draws (7763 left lane/kerbs, 7772 others) take `min(R, G)` of slot 11, a 256x256 R16G16_UNORM
  shadow-factor map made by a blur pass. **R** = the player car alone: its input is a 512x512 depth render of
  the player car seen from the sun (rdshfix/height_r.png, a clean silhouette); lookup c13-c15 maps the player
  car's position (47.78, -44.63, -698.50) to exactly (0.5, 0.5, 0.5). **G** = the other cars: depth render
  (target 23856, 4 cars) and lookup c16-c18.
- c16-18 = diag(s) * c13-15 + t in every capture, and put the player car at G uv (-1.8, 3.7), outside the map.
  **That is consistent, not a bug**: the G render's matrix (recovered from car parts drawn in both the G pass
  and the main pass) matches c16-18, and its view is centred on the cars ahead ((95..106, -47, -753..-780)),
  fitted to the box the game stores next to it ((108.6, -52.1, -800.4) / (87.0, -42.9, -708.5) in mscan2).
  Replaying the road shader with a player-centred G offset (se7763/fix.spv) was a wrong test - **tried and wrong**.
- Game code (guest memory `tools/memscan.py`/`memdump.py`, write watch `--debug_watch_guest_write`):
  view objects of 240 bytes at 0x40084380 (+0xF0 each); `sub_827B44D0` fits a view to a list of positions +
  radii (box starts at +-FLT_MAX); `sub_827B4958` calls it per view; `sub_82594BC0` builds the lists: view 0 =
  the player car only (count 1), other views = cars from a spatial query within a distance, or **none if byte
  457 of the scene object is set** (view 1 at 0x40084470 is left with an empty box: translation (-0, 3.2e30,
  -FLT_MAX) - possibly an unused view on the console too, not confirmed).
- So the player's sun shadow should come from R. In rdroad, R < 1 only under the rear bumper; the road left of
  the car maps to R uv (0.74, 0.68), just outside the blurred silhouette (u 0.3-0.7). Console frames with the
  same sun/heading are still needed to tell whether our R silhouette is too small/placed wrong or whether the
  blur pass (rdshfix event 3175) loses it.
- **Sun direction is track data, loaded verbatim** (2026-12-15): `sub_828038F8` takes the shadow light
  direction from the track-lighting object (vcall 44 of `52(r31)`): byte +96 = `OverrideShadowLightDirection`,
  +100/+104 = `ShadowEnds` 85/200, +112 = `ShadowLightDirection`, all from the track's TrackSettings.xml. Camino
  Viejo de Montserrat is `Tracks/CrownJewel`: x=0.714145 y=-0.680362 z=-0.164636, exactly what guest memory
  holds (mscan6, 0x43056780). The showroom (`UITrack`) uses the same vector. So the sun is almost straight
  behind the cars on the start straight (3.6 deg off their heading, 43 deg up) on the console too.
- Console grid (3:13-3:14, "GO!"): our green car has its shadow under the body like the console; the console's
  darker patch to the left of the moving green car can't be this sun's shadow and can't be told apart from
  rubbered road at video quality. Not evidence of a bug.
- Car select / showroom: ours (rdgrid1/showroom.png) has the soft dark shadow under the car like the console at
  1:54-2:04 (the only car screen before the first race in the reference video). The owner confirmed (2026-12-15,
  18:10) that the car-list screen now shows the car shadow; only the road is still wrong.
- Red/white boards at the first corner (3:19-3:20): ours (rdcorner1/corner.png) shows the same red boards with
  white arrows as the console - not a bug. Draws 11329/11333 in rdcorner1 are their frames.
- Next: capture at the console's 3:34-3:42 spot (sun on the car's right), check R along the road left of the
  car; compare the blur pass output with its 512x512 input.
- Tools: `tools/rd/spv_debug_out.py` (make a pixel shader output chosen SPIR-V values; RenderDoc's debugger
  can't step these shaders), `tools/rd/shaderedit.py` now also writes the target's raw texels (0.raw),
  `tools/rd/drawstate.py` RD_SHADER=Vertex, `tools/rd/shadowconst.py` (c13-18 of the shadow-map road draws),
  `tools/rd/vpscan.py` (viewport, depth target, RD_NCONST constants per draw), `tools/memscan.py` /
  `tools/memdump.py` (read a running game's guest memory, read-only; guest base is 0x200000000 in current
  builds), SDK `--debug_watch_guest_write=ADDR[:LEN]` (hardware write breakpoint, logs module+offset of the writer and
  five callers; resolve forza3.exe offsets with `llvm-symbolizer --obj=forza3.exe 0x140000000+offset`), SDK
  `--debug_watch_guest_pattern=w1,w2,...@offset[@seconds]` (finds the words in guest 0x00010000-0x7EFFFFFF; `*` matches any word -
  once after the delay, or every 200 ms from start - and watches match+offset; for heap objects that move per
  run), `tools/memfloat.py` (find floats by value, any order/sign), `tools/memmask.py` (find dwords
  under a mask, e.g. texture fetch constants), SDK `--debug_watch_guest_file=PATH` (relative path without spaces;
  the game re-reads 'ADDR[:LEN][:rw]' from it every 250 ms; rw = also reads), SDK `--debug_log_reads_file=TEXT`
  (log NtReadFile/Scatter on matching paths), SDK `--debug_log_physical_alloc` (log MmAllocatePhysicalMemoryEx,
  MmFreePhysicalMemory, MmSetAddressProtect), `tools/zip_lzx_extract.py` + `tools/unlzx.c` (extract an LZX entry
  from a game zip). Note: an SDK-only change relinks
  rexruntimerd.dll but does not copy it next to forza3.exe; copy it from third_party/rexglue-sdk/out/win-amd64.

### Stutter on a first run (owner's drive, log forza3_132)

**2026-12-15 night, measured (memscan_drive, RTX 4090, `debug_log_frame_timing`, runs cold1-4, warm1):**
- The pre-race screens and the first ~2 s of the race run at 30 fps in every run (warm or cold): the game's own
  pacing there, not stutter. Menus also show ~550 frames over 25 ms per run, warm or cold.
- Driving (2.5-32 s after GO): warm cache 4-5 frames over 20 ms; cold cache with the SDK default (async
  pipelines, placeholder, frame held back) 5-9 plus 10-14 held frames; cold with
  `async_shader_compilation = false` 4-5, 0 held (worst pipeline build 16 ms). Same with the NVIDIA driver
  cache off (`__GL_SHADER_DISK_CACHE=0`, cold3/cold4). Now set in config/forza3.runtime.toml.
- Every run, warm or cold, has a ~0.3 s hitch ~7.1-7.3 s after GO (frames of 66, 150, 66 ms): the command
  processor waits for the game (`no_commands_us` 53-131 ms), so it is guest CPU work, not shaders; the scripted
  drive meets the first-corner wall about then. Open: find what the game does there and whether the console
  stalls too.
- **Shader preparation before the first frame (2026-12-15, `forza3_prepare_shaders`, on by default):** the
  game's shaders are Xbox 360 shader containers (0x102A1100 pixel, 0x102A1101 vertex; microcode at container +
  word 1 + the shader record's offset) in .fxobj effect files - 10 loose under Media/Shaders, 752 inside the
  zips (tracks' bin.zip, cars), which are XMemCompress LZX (zip method 21, frames `FF size16 csize16 data`,
  window 128 KB) - and in the program image (engine shaders). 690 distinct shaders in all (493 pixel, 197
  vertex). Pixel shaders are used byte for byte; vertex shaders differ only in vertex fetch words the game
  fills from each model's layout (as in FIFA Street 3). Of the 309 shaders the test/play caches hold, 307 are
  found (2 small vertex shaders are made by the game). `tools/make_shader_prep.py work/shader_scan
  work/xex_image.bin work` writes src/forza3_shader_prep.inc (hashes, locations, the rewritten words, pipeline
  descriptions; no microcode) from every cache under work/; `tools/xmem/extract_fxobj.py game work/shader_scan`
  unpacks the .fxobj files with work/xmemdec.exe (tools/xmem/xmemdec.c, built from the SDK's libmspack);
  work/xex_image.bin is guest 0x82000000.. read from a running game. At start (OnPreLaunchModule)
  src/forza3_shader_prep.cpp rebuilds them from the player's own game (zips read in place, LZX via the SDK's
  lzx_decompress), checks each XXH3 and appends them and the pipelines to the cache; the SDK then builds them.
  cold5 (empty cache, driver cache off): 307 shaders + 1483 pipelines added in 10 ms (80 files read), 1171
  pipelines built from storage in 297 ms, frames that built a pipeline during play 46 -> 13, worst menu frame
  265 -> 85 ms, 0 held. Limits: the files hold the shaders, not the pipelines (shader pair + render states +
  vertex layout + target formats, chosen by game code per draw), so only combinations seen in a session are
  listed. Coverage grows with every test or play session (`tools/record_play.ps1` uses work/cache); regenerate
  the .inc after them.

"[first use] frame held back: a pipeline is still being built" and bursts of 40+ background pipelines (up to
438 ms) at the car-select screen: an empty shader cache. That run used `work/userdata/play/cache` (the default
`<user data>/cache`), which was saved correctly; the next run with the same folder preloads those pipelines. The
warm cache from all test runs is `work\cache`: pass `--cache_root="...\work\cache"` to use it.

### Stutter and frame pacing, 2026-12-18 (owner: "the frame rate does not feel smooth", "0 stutters")

Measured with tests/input/perf_race.txt (Season menus, track loading, pre-race shots, 24 s of racing), RTX 4090,
144 Hz display, `debug_log_frame_timing` + `tools/hitches.py <run>` (slow frames and what they waited on),
`present_cadence_log`, and `forza3_debug_stall_ms` + `tools/stalls.py <run>` (src/forza3_stall_sampler.cpp: each
guest thread's link register every ms while no frame comes, mapped to functions).
- **The race itself:** 60.0 FPS, worst frame 18-22 ms, nothing over 25 ms, no pipeline built during the run (st1).
- **Judder: 60 FPS on a 144 Hz display.** Every frame shown 2 or 3 refreshes (13.9 / 20.8 ms; 360 / 240 of 600,
  cad60): steady 60 that looks uneven. Frame rate Automatic (`frame_rate_even`): 72 FPS there, 599 of 600
  frames 2 refreshes (cad72); 60 on 60 / 120 / 240 Hz. It was the default until 2026-12-19; the owner then chose
  plain 60 by default (Automatic stays a choice in PC SETTINGS, Performance).
- **Load stalls (no_commands: the GPU waits for the game).** End of the track's loading screen 681-714 ms, a
  pre-race shot 345-352 ms (st1, stall1). The game's main thread was in its own name lookups: strstr
  (sub_82532AA0) from a 59-keyword loop (sub_8280A210), and an effect parameter lookup by name
  (sub_822AD570). Done natively, same results (src/forza3_load_speed.cpp, `forza3_native_lookups`): 714 -> 514
  -> 420 -> 388 ms and 352 -> 285 -> 226 -> 195 ms (stall2-4); the rest is spread over many game functions.
  Race pictures the same (st1 / stall4 snaps).
- **Open: the road-strip readbacks at race load** (`readback_resolve_force_size`, 128 resolves on the loading
  screen, 13-41 a frame). Each waits for the GPU (all in-flight fences): ~1.5 ms each in 3 of 5 runs (7 frames
  of ~30 ms), ~19 ms each in 2 (cad72, stall4: 5-8 frames of 0.25-0.8 s, 2.5 s in all). Same present mode in
  all (FIFO relaxed); the presenter shares the queue. Not found yet why.
- Boot / splash frames of 40-130 ms (texture uploads, wait_reg_mem): before the title, static screens.
- **Again 2026-12-19 (hz3, hz4; plain 60 FPS, warm cache, the overlay and key prompts in; RTX 4090).
  Provisional: these took one run slot, so another game's test may have run beside them (since 08:10 timing runs
  take both slots: `run_locked.ps1 -Timing`; hz7 / hz8 below):** race 1348 / 1349 frames, average 16.68 ms, 2 over 20 ms and 1 over 25
  ms per run (hz3 the first race frame, 32 ms, no_commands 25; hz4 race5, 34 ms, wait_reg_mem 28). Track load:
  the readbacks cost 4 frames of 25-35 ms (gpu_fence 19-29 ms); the 0.25-0.8 s case did not come back in
  either run (now `vulkan_present_separate_queue`: the presenter no longer shares the queue the readbacks
  wait on - likely, not proven). End of the loading screen 300-335 ms (was 388), the pre-race shot after it
  122-154 ms (was 195): no_commands (the game's own loading work).
  - The race's one slow frame, sampled (hz5, hz6, `forza3_debug_stall_ms=22`): the main thread (guest thread 8)
    waits in the game's own wait (sub_821E59D0 = NtWaitForSingleObjectEx) while thread 0E runs game code
    (sub_821FC878, sub_821F2928, ...); the other threads idle in their waits. So a frame where the game's own
    worker took longer, not the GPU emulation. The sampler itself adds a few (2-3 race frames over 25 ms with
    it, 1 without): not chased further yet. Open.
  - **Reference (hz7, hz8, both run slots held: no other game on the PC; 2026-12-19 10:00-10:12):** race 1346 /
    1348 frames, average 16.72 / 16.70 ms, p99 18.6 / 18.0 ms, **3 frames over 25 ms in each** (25-67 ms;
    no_commands or wait_reg_mem, i.e. the GPU waiting for the game's own work; one with a 12.8 ms
    vkQueueSubmit call). Not tied to the script's snaps (89-3353 ms after one). So the one-slot runs' "1 a
    run" was luck: about one slow frame every 8 s. Loading-screen end 318 / 320 ms, pre-race shot 172 / 178
    ms, the readbacks 2 frames of 25-31 ms (the 0.25-0.8 s case still absent).
  - `--ignore_thread_priorities=false` (the game's own thread priorities applied, SDK default ignores them),
    hz9 / hz10 / hz11 (both slots): 3, 0, 2 race frames over 25 ms; without (hz7, hz8, hz12): 3, 3, 2. No
    clear difference: left at the SDK default. Where the race stands: 60 FPS, p99 18 ms, 2-3 frames of
    25-67 ms in 22 s of racing, each the GPU waiting for the game's own work. Open.
  - **What the slow frames are (hz13, hz14, 2026-12-19, both slots; `forza3_debug_stall_ms=25` now logs every
    slow frame whole, all threads, and the frame before it; `forza3_debug_slow_calls_ms` times a few game calls;
    both test-only, off by default; with them on there are 5-6 race frames over 25 ms instead of 2-3):**
    - Thread 0E is the game's **render thread** (it runs the job queue the main thread fills, sub_821FB200 /
      sub_821FC878, and the D3D calls). A normal frame's job takes it 15-17 ms, but 30-40 % of its samples are
      in sub_824AAA68, the D3D spin wait on a GPU fence (sub_824B4F78: wait until the fence the GPU writes back
      reaches a value), i.e. the 60 Hz pacing: the GPU is a frame behind and waits for the display.
    - "Starved" frames in hz13 / hz14 (the sampler got 0.05-0.3 samples per ms instead of 0.65, 29 of 68 slow
      frames): **the sampler, not the game** - run time-critical (hz15 / hz16) it had one gap in its wakeups per
      run, at boot (100-118 ms, the PC 7-8 % busy). Nothing holds the whole process during play. The call timer's
      ~30 000 log lines also added slow frames (5-6 a race with it, 1 without).
    - What the remaining slow race frames are (hz13-hz16, 1-3 a race of 30-85 ms): (1) **the game's heap lock**:
      threads 08, 0D and 0E all waiting to enter it (sub_821F2898 / sub_821F2928 / sub_821F29C0, heap 82C62B88)
      while the work under it is short - several threads allocating at once; (2) **a compressor on the main
      thread**: sub_82AB30E0 (a match finder with its window inside a 230 KB state, not the linked zlib's
      layout; likely the XDK's LZX encoder, XMemCompress), reached from sub_8289E3D8 <- sub_82760A40 <-
      sub_827617B0 (database queries): probably the player database being compressed during the race, 30-60 ms
      at a time. Both are the game's own work on the threads it chose; faster would need a native encoder or
      moving the work, not done.
    - Tried: spin on a busy critical section before the kernel wait (an SDK switch, `kernel_cs_min_spin`,
      4000): cs1a / cs2a stock vs cs1b / cs2b spin, both slots: 2 + 2 vs 0 + 3 frames over 25 ms, worst 85 / 30
      vs 21 / 39 ms - no clear difference (the first pair looked like a fix, the second did not). Taken out.
  - **Loading-screen end (~330 ms) and pre-race shot (~190 ms), hz13 / hz14:** not starved (0.6 samples per ms).
    The main thread sits in the job queue's throttle (sub_821FB200: when the queue holds over twice its size it
    yields, NtYieldExecution, until the render thread drains it), and the render thread works through the
    backlog: about half its samples busy-wait for loaded resources (sub_82219B60: lock, check state 4, unlock,
    again, no yield), the rest in the lookups already done natively (sub_822AD570, sub_8280A210 still 15-25 %)
    and resource set-up. 216 / 471 texture loads (61 / 128 MB) land in those frames. So the time is the game's
    loader threads finishing; the console shows the same loading screen (whether it pauses as long there is not
    measured). Open.
- **Shader coverage (2026-12-18, owner: "cover every car and track").** cov1 (a car and track no earlier run
  used) built 41 pipelines during play, 30-160 ms each (the driver compiling new programs; 1 s on the loading
  screen, 50-130 ms hitches in the race). tools/make_coverage_script.py M E [T] writes a Quick Race script
  (manufacturer +M, environment +E, layout +T, 40 s of racing in four cameras and look-back);
  tools/play_builds.py lists the pipelines each run built after the first frames, tools/coverage_gain.py what
  each run's cache added. 41 runs (covb_*, covc_*, covd_*: all 25 environments, 41 manufacturers, 13 second
  layouts) brought the new builds per run from 20-67 down to 0-3.
  - **Disc 2 tracks were never scanned:** Amalfi, Fujimi Kaido, both Nurburgrings and the test tracks are in the
    installed disc 2 packages (Media/DLCZips/*.zip), not in game/. Their .fxobj come from
    `extract_fxobj.py work/dlc/0000000000000000 work/shader_scan/dlc`; the prep list has a source kind 3 (a zip
    inside an installed package, mounted with ContentManager::ResolvePackage as the game does): 459 -> 486 of
    488 shaders.
  - One engine vertex shader (24 words, depth-only and one UI pass, 18 pipelines) is bare microcode in the
    program image, outside any container: the generator now also looks for whole shaders there. 487 of 488.
    The last one (27 words, 1 pipeline) the game assembles in memory; left (it would be game data).
    **Corrected 2026-12-20:** not assembled. It is D3D's own vertex shader at 0x820D5E20 in the program image,
    written into the command stream (IM_LOAD_IMMEDIATE, like D3D's other four small shaders) after D3D rewrites
    7 of its 27 words for the draw (two vertex fetches, words 9-14; two exports, 21 and 23): one over the 25%
    the generator allowed. The SDK's new `debug_log_shader_loads` (first load of each shader: hash, size, from
    memory or inline) and `vulkan_log_new_pipelines` (each pipeline made at a draw: its shaders) found it
    (cold_e21a, sl_e21a: vs 18EA40EB2F76904F, no pixel shader, the pre-race depth pass). The generator now
    finds bare image shaders by their first 8 words and allows 30% rewritten words there: 493 of 493 shaders.
  - **Result with an empty cache (ver3, a car and track no coverage run used):** 487 shaders and 2200 pipelines
    prepared in 46 ms, 1813 created before the title in 320 ms; **1 pipeline built in the whole run** (176 ms,
    the pre-race shot); none in the race. ver1 / ver2 (before the engine shader): 16 each, none in the race.
  - Menu frames of 34-106 ms inside vkQueueSubmit (the call itself; `[frame cpu]` now splits submit into replay /
    queue lock / call): 8 in msub2 and msub4 (empty cache), 0 in msub1, msub3, msub6, msub7, 1 in msub5, at
    different frames each time - not the caches (msub6/8 with NVIDIA's disk cache off: 0 and 3 of another kind).
    Two other programs were using the same GPU during these runs (topspin3.exe, graw2_campaign.exe, ~33%):
    measure again with nothing else on the GPU before chasing it.

### Memory over race restarts - texture cache, bounded (not a leak)

8 restarts each (tests/input/soak_restart8.txt, samples in work/soak*2_mem.csv, 2026-12-15 18:00):
- Default: private memory 2637 -> 3276 MB after the first race (about +80 MB per restart); working set flat
  at about 1.75 GB; handles and threads flat.
- `--texture_cache_memory_limit_soft=64 --texture_cache_memory_limit_soft_lifetime=1`: 2581 -> 2636 MB.
- So the growth is the texture cache keeping textures of earlier races. It is bounded by the SDK defaults
  (soft 2048 MB, evicting textures unused for 300 s above it; hard 4096 MB). Idle in a race it is flat
  (soakidle1). For the Steam Deck (16 GB shared) a lower soft limit may be worth measuring in Phase 5.

## Frame rate: the 30 FPS scenes and higher rates (2026-12-17)

Measured with `--debug_log_frame_timing` and tests/input/sun_compare.txt (menus, pre-race, race; FPS between
the snaps with tools/fps_windows.py) and tests/input/speed_check.txt (race clock every 10 s).
- **Game speed above 60 is right.** At a 120 Hz guest vblank the race clock moves 10.0 s per 10 s (spd120 vs
  spd60) and the race starts at the same moment (pre-race timed by the clock, not by frames).
- **How the game asks for 30.** D3D's present interval (device + 13596, setter sub_824B2C80, Swap
  sub_824AEE50, swap interrupt sub_824AEBF0 with r3 = page | interval << 8 | threshold; the game uses
  threshold 20) is 2 in the Season Play screens, the pre-race shots, the countdown and the first seconds
  of the race (`forza3_log_swap_interval`, swlog1).
- **Tried and wrong:** (1) interval 2 -> 1 in the swap interrupt only: stalls of 1-4 s, then the race stuck
  at 30 (fr60a). (2) interval capped at the setter: no stalls, still 30 there, the GPU idle ~28 ms a frame
  waiting for the CPU (fr60b). (3) the game's vblank callback sub_822580C8 (wakes the main loop every vblank,
  or every second one when its object's byte 1086 / 1085 says so) made to wake every vblank: no change
  (fr60d, fr60f). Something else waits two vblanks; not found.
- **What works** (`forza3_full_rate_scenes`, default on, the owner's ask; off = the console's 30 there):
  the guest vblank runs at twice the frame rate (SDK `vblank_rate_multiplier` = 2, set before the runtime
  starts) and the game's interval 1 becomes 2. fr60g: menus, pre-race and race all 60 (were 30-45 in the
  menus and 30 in pre-race); race clock 2.5 s per 2.5 s. fr120b (Frame rate 120): menus and pre-race 120,
  race 98-119, clock right.
- `smooth_frame_pacing` (Frame pacing: Smooth, default): the swap threshold becomes 100, so a frame a
  little late flips at once instead of waiting a whole refresh (as FIFA Street 3).
- Frame rate row unlocked in PC SETTINGS. (Its top entry read "Unlocked (up to 240)" until 2026-12-21; now 240 FPS
  and Unlocked are two choices, see "Light round".)

## Wide screens: 21:9, 32:9 (2026-12-17)

`aspect_ratio` (PC SETTINGS, Display, "Picture shape": 16:9 / Auto / 21:9 / 32:9; applies at once). Off = 16:9,
nothing changes. src/forza3_widescreen.cpp. The game keeps its 1280 x 720 frame, EDRAM tiles and passes:
- **3D, Hor+.** CPresentationCamera (vtable 0x821027C4) setters each set its dirty byte +464:
  sub_8284DD08 aspect (+256: 16:9 for the 3D views, 1 for reflections, 4.5 for shadows), sub_8284DC58
  field of view (+260, degrees, vertical), sub_8284DD20 four floats at +240. Only 16:9 is replaced
  (cam1 log). The field of view being vertical makes a wider aspect Hor+: wide1 shows the same height
  and more track at the sides, nothing culled at the edges.
- **2D at 16:9 in the middle.** The UI is drawn with its own vertex shaders: the UI element shader
  82321ED337720C45 (a CPU-built matrix, c0.x 0.025 / c1.y 0.0444 = 16:9), the `viewportSize` shaders
  D32E316E339C510D, CB127418E23ED204, 73C84CE3A101035C (default viewportSize 640, 360, 1/640, 1/360 in
  their constant tables), and screen-pixel ones 4BB90314D6B3B88F, 03226A1CCADE6DC9, 7A476A9766579BFD
  (uid1 draw log, `debug_log_draws_ps=*`, tests/input/ui_draws.txt). Post effects (c0 = 1 0 0 1) are
  not in the list. The SDK draws these narrower around their viewport's centre, scissor too
  (`ui_squeeze_vs`, `ui_squeeze_x` = (16/9) / aspect). Menus show the game's clear grey at the sides,
  or the menu's 3D scene where there is one (PC SETTINGS over the main-menu car).
- **Shown wide and sharp.** SDK `present_display_aspect` (the presenter's display shape) and
  `draw_resolution_scale_x_factor` (X scale = Y scale x factor, rounded up, max 7): 21:9 at 1280 x 720
  draws 2560 x 720, at 2560 x 1440 draws 5120 x 1440. The GPU context is rebuilt once at start for it.
- Measured: wide6 (21:9) and wide32 (32:9) menus, pre-race and race at 60 FPS (RTX 4090).
- Tried and wrong: patching the `viewportSize` defaults in the image (wide2): only part of the 2D layer
  uses them; text and clip rectangles came apart. GPU settings set in OnPreSetup do not exist yet
  (SetFlagByName fails): set in OnPostSetup.
- **Scenery at the sides (2026-12-18).** The stands, buildings and trees past the 16:9 view were missing on
  wide pictures (pre-race shots: grandstands gone, their crowd sprites floating; wcull32a). Not the camera
  frustum: its planes (sub_82855918, from CPresentationCamera +256 aspect / +260 FOV) are wide; widening
  them further (`forza3_debug_frustum_aspect_scale`) changed nothing. It is the tracks' visibility lists
  (Ribbon_NN\*.pvs), made for the 16:9 view. The game's own debug option `nopvs` (options object from
  sub_82210D10, byte +1522, read into every track load by sub_8226F5A0) turns them off: `wide_scenery`
  (default on) sets it on wide pictures, from the next track load. Cost (wchk32pvs2 vs wchk32pvsoff, 32:9
  race): 2346 vs 2351 draws a frame, frame times the same (avg 13.9 ms, p99 15.5 ms).
- **Loading screen (2026-12-18).** It is drawn live while it fades in (right), then shown from a capture of
  itself: 2C53E1A563484076/6E57A6E305D5D69B draws the frame copy 1B0E1000 into the frame, that is resolved
  to 1C0C1000 and drawn again (wload32log). Both copies were squeezed, so it ended a quarter wide ("squishes
  and goes tall"). That pair is now `:f` (SDK PlaceUiDraw): a full-frame picture whose texture is a scaled
  resolve (the GPU's own frame) is drawn across as it is; pictures from files (legal splash) keep 16:9; small
  inserts (the spinner, viewport 64+217) are squeezed around the frame's centre, not their viewport's, so
  the spinner sits by the logo instead of at the screen's left. Checked: wtour21a, wtour32b, wfix32a.
- **Same-spot checks (2026-12-19, owner: "the sides are still not rendering ... some graphical issues").**
  tools/make_wide_script.py E [T] writes tests/input/wide_eE.txt (Quick Race, one car, environment +E:
  showroom, pre-race shots, grid, 8 chase shots on fast turns, bumper, hood, cockpit, look-back, rewind,
  pause); tools/wide_compare.py OUT RUN... stacks the same snap of each run at its own shape. Runs wd_e0 and
  wd_e3 at 16:9, 21:9, 32:9 and 16:10, RTX 4090. **Correction (2026-12-19 ~20:50):** wd_e0, wd_e3 and wd_e6
  all raced the same default track (Camino Viejo de Montserrat), not two layouts: with an empty user-data
  folder the game first asks "Racing game experience" and the script's presses were one screen off
  ("b_environment" was already the loading screen). The script now starts from the test save
  work\saves\after_intro1 (as the coverage runs did) on the coverage route's timing, with a snap at each menu
  step. Then (owner's finish list: one or two more tracks): **New York Circuit** (wd_e11b, E 11) and **Sunset
  Peninsula** (wd_e21, E 21) at 16:9, 21:9 and 32:9, each route checked by its menu snaps. Sides filled in
  every shot (New York: buildings, stands, crowd, cars; Sunset: stands, pit buildings, marshals), the HUD at
  the edges, the hint line whole, the mirror and the cockpit right (the cockpit at 32:9 the `wide_cockpit`
  width), rewind and help bars in the middle 16:9 as designed; no access violations in the six runs. Nothing
  new to fix. tests/input/wide_e0/e3/e6.txt are the old (default-track) route, kept for the runs that used
  them. Side scenery present in every
  shot (stands, crowd, buildings, rocks, trees). Found and fixed:
  - **Hint line split** ("Use [rewind] to rewind the race": "Use" at the screen's left, the rest in the
    middle, 21:9 and 32:9). The HUD's corner pieces go to the sides when their centre is past
    `ui_wide_hud_zone` (clip x); "Use" is centred at -0.30, the zone was 0.25. Now 0.42 (the corner
    pieces are at 0.47 and out): wd_e0b, wd_e3_32x9 keep the line together, the corners still at the sides.
  - **Cockpit past 21:9:** the interior models end a little past a 21:9 view, so at 32:9 the track showed
    past the door mirror and the dashboard's end (wd_e0_32x9 g_hood). `wide_cockpit` (default on; PC
    SETTINGS, Display, "Wide screens: cockpit" Fit / Full): while the driver's hands are drawn (their 5
    vertex shaders, Media/Shaders/DriverHands, counted by the SDK's `draw_watch_vs` / `draw_watch_count`;
    hands seen in the last 150 ms) the 3D camera's vertical field of view (sub_8284DC58) is narrowed so the
    view is as wide as at 21:9: 53 -> 31-37 degrees (wd_e0b log: 399 calls, all while the cockpit was
    on screen, 08:44:38-41, plus one in-car pre-race shot; none in chase, bumper, hood). The script's snap
    names are one camera off: wd_e0b g_hood is the cockpit, and it fills the 32:9 screen, nothing past it. The
    first frame after switching in is still the wide one.
- **16:10 (owner: fill it if the camera allows; 2026-12-19).** Filled, Vert+ (`aspect_ratio` 16:10, in PC
  SETTINGS and the launcher; shapes narrower than 16:10 keep bars). The 3D views get aspect 1.6
  (sub_8284DD08) and their vertical field of view widened by (16/9) / 1.6 (sub_8284DC58, main camera: 49.43
  -> 55.02 degrees in the chase view, wd_e0d_16x10), so the width is the 16:9 one and more shows above and
  below. The 2D layer is 0.9 of its height in the middle (SDK `ui_squeeze_y`, the vertical twin of
  ui_squeeze_x, SDK forza3 a57f5359), full-frame layers stretched to the top and bottom (ui_wide_fill), the
  frame shown at 16:10 and drawn with more lines (`draw_resolution_scale_y_factor` 1.111, rounded up by the
  SDK to 2: 1280 x 1440 at internal 1280 x 720; 055aa759). Checked wd_e0d_16x10 against wd_e0_16x9:
  showroom, loading screen, pre-race, grid, 8 chase shots, bumper, hood, cockpit, look-back, rewind, pause;
  the car keeps 76 % of the width in chase, the HUD's corner pieces, mirror and help bars keep their places.
  - **Loading screen labels cut (fixed in the SDK, three parts).** wd_e0d_16x10: the controller's "pause"
    label, the leader lines and the logo's reflection cut by a strip at row ~256, "Rewind" at ~512. Not the
    line scale (the same with 720 lines, tl1); not clip rectangles (draw logs with the scissor registers
    added to the SDK draw log, tl4: none). Forza draws its 2D layer with predicated tiling: three bands,
    window scissors of rows 0-256, 256-512, 512-720 across the whole width, bands 2 and 3 moved to rows 0 by
    window offsets -256 / -512, each band resolved on its own, and each draw issued only in the bands its
    bins name. With fill off the 3D picture showed through at the band edges (tl5). Fixes in the SDK's
    ui_squeeze_y: (1) squeeze around the guest frame's centre (viewport y offset plus window offset), not the
    host viewport's (GetHostViewportInfo clamps a shifted viewport and moves the rest into ndc_offset, so each
    band was squeezed around another row): wd_e0f, the controller in place; (2) a scissor across the whole
    width (a band) keeps its rows, narrower clip rectangles are still mapped: wd_e0g, "Rewind" whole; (3) the
    squeeze applied to the NDC transform (ndc_scale / ndc_offset y, before clipping), not to the viewport: a
    band's viewport shifted out of the target is clamped with the rest in ndc_offset, so geometry squeezed
    into a band's first rows came from outside the clip volume and was clipped (rows 256-265 empty in
    wd_e0g / wd_e0h): wd_e0i_16x10, the labels, leader lines and logo reflection as at 16:9, every other
    same-spot shot unchanged. Width squeezing never crosses a band (they span the whole width), which is why
    21:9 / 32:9 never showed it.
  - The loading spinner (a `:f` inset) is squeezed around its own viewport, not the frame's centre as at 21:9:
    it sits about 1 % of the height lower than the logo's move would put it. Left.
- **HUD rear-view mirror (hood / bumper views), 2026-12-19.** It grew with the screen width: at 16:9 and 32:9 it
  covered the same 34-66 % of the frame (wd_e0 / wd_e0b). wdl_e0_16x9 (tests/input/wide_e0_drawlog.txt: one
  frame's draws in chase, one in the mirror view): the mirror scene is drawn into its own 384 x 128 target with
  its own projection (not the widened main camera, whose 16:9 is the only one replaced), then put on screen by
  one quad, vertex shader FD5E9BBE6622BCC5 with pixel shader FD103DDE03710DCB (screen pixels: c0.x -2/1280,
  c1.y 2/720; texture 384 x 128), drawn only in those views. That pair is now in the squeezed 2D list, centred
  (`:c`), so the mirror keeps its 16:9 size in the middle. Checked wd_e0c_32x9 (hood view): the mirror is
  as wide as at 16:9 (about 32 % of the 16:9 part, 16 % of the 32:9 picture), its picture no longer stretched. wd_e0c_21x9: the same at
  21:9 (about 32 % of the picture's 16:9 part, as at 16:9; before the fix 42 %), the rewind hint in one piece.
- Other open: replays at each shape (the same-spot script has none: a replay needs a finished race); 4:3 (bars);
  art past the menu stage's edges (the game draws none); replays not yet in the same-spot script.

## Anti-aliasing: why there is no 4x / 8x MSAA row (2026-12-17)

The game draws its 3D scene with 2x MSAA and aliases the same EDRAM between a 640-wide 4x view and a
1280-wide 2x view (rd captures, see "Cockpit"). Where a render target sits in EDRAM, and what every
resolve and ownership transfer copies, follows from the guest's sample count; a host 4x / 8x for a guest
2x surface would need its own EDRAM layout through the whole render target cache. Not done: the risk of
broken passes is high and the console has no such mode. Smoother edges come from Internal resolution
(2560 x 1440 and up is supersampling on top of the game's 2x); its help says so.

## Setup: the discs as an .iso or a folder (2026-12-17)

- **Disc 1** (forza3_launcher.cpp `FindGame`): `game_data_root` (command line, or the player's
  forza3.user.toml, where the launcher saves the pick), else `game\` next to the exe, else the first
  .iso next to the exe that isn't Disc 2. An .iso is read in place (the SDK mounts a regular file as a
  DiscImageDevice); nothing is extracted.
- **Disc 2** (`FindDisc2`): `disc2_path` (an .iso or a folder), else `disc2\` next to the exe or next
  to the game folder, else its .iso next to Disc 1's .iso or next to the exe (found by its package
  folder `Content/0000000000000000/4D53084D/00000002`). From an .iso each package is copied to
  `<user data>/disc2_install/<name>` and installed (`ContentManager::InstallContent` takes host paths
  only), then the copy is deleted. Measured (iso1): all 8 packages from the ISO, 1.3-3.4 s each, and
  the race reached from the Disc 1 ISO.
- **Check** (`CheckGame`): default.xex size and FNV-1a 64 of the tested build -> "Ready"; Disc 2's
  installer xex (4169728 bytes, same title ID) -> "This is Disc 2, select Disc 1"; any other xex is
  allowed with a warning (untested version, or not Forza 3), logged with its title ID, version and
  hash. Every start logs `Setup: disc 1 ... - <check>` and `Setup: disc 2 ...`.
  `--forza3_check_setup=true` logs them and exits (0 = playable), no window: checked on Windows and
  in the Linux release (WSL) for the Disc 1 ISO (0), the Disc 2 ISO (2), the extracted folders (0),
  nothing (2).
- **Launcher** (replaced 2026-12-18 by the setup window, next section; removed 2026-12-21, see "Light round"): the SDK LauncherDialog (Select ISO... / Folder..., the settings
  tabs), shown when there is no playable game or `launcher` is on; scripted runs skip it. Its picture shape
  row now comes from the game (new SDK Config/Options `aspect_values`, `aspect_label`,
  `aspect_help`): no 16:10, Forza's label and help. Its look is the SDK's shared theme (made for FIFA
  Street 3's menus), not Forza's.
- RecompLauncher (packaging/recomplauncher.json) still extracts both discs into `game\` and `disc2\`.
- Packages: `tools/make_release.ps1` (Windows zip) and `tools/make_release_linux.sh` (in WSL, after
  `tools/wsl_sync.sh`), with packaging/README.txt for players. Built locally only.

## Setup window: a native installer on the first start (2026-12-18)

Owner's ask (relayed by the coordinator of the four other ports, `F:\Xbox 360 Recomps\RECOMP_BRIEF.md`,
"Owner's installer and native-feel changes"): no configuration window before the game, a small install
window like their ScreenShift app, title just the game's name, icon from the player's own files.
- **SDK** (`forza3` branch): `rex/ui/native_setup.h`, `src/ui/native_setup.cpp`. Win32 + Direct2D /
  DirectWrite drawn in Windows 11 (Fluent) colours and type (Segoe UI Variable, cards, accent buttons,
  toggles), system light/dark and accent colour, dark title bar; the system's file / folder pickers.
  Pages: choose (discs with the recommended dump and the check's result, install location with space
  needed / free, desktop and Start menu toggles), installing (one bar over weighted steps, the current
  step and file), done (Play) or failed (Back). Helpers: `ExtractDiscImage` (DiscImageDevice, keeps
  files already there with the right size, so a stopped install resumes), `CopyFolder`, `RunProgram`
  (child with progress polling, Cancel ends it), `WriteIcon` (crop, square, Lanczos to 16-256 px .ico),
  `MakeShortcut`, `ApplyWindowIcon`. Test switches: `setup_test_choices` ("disc1|disc2|folder": fill and
  press Install, close at the end), `setup_test_snap_dir` (each page as a PNG drawn by the window),
  `setup_test_theme`, `setup_shortcut_folder` (shortcuts there, never the real desktop / Start menu).
- **Game** (`src/forza3_install.cpp`): shown from OnConfigurePaths, before the game window, when no
  playable game is found (`forza3_setup`, default on; `forza3_setup_force` for tests; never in scripted
  runs, the setup's own child runs or under RecompLauncher). Disc 1 check (`CheckDisc1`): title ID,
  version and the default.xex hash; another game, another Forza 3 version or Disc 2 in the Disc 1 slot is
  refused with its own message. Disc 2 (`CheckDisc2`): its installer xex + package folder; optional.
  Steps: copy the program (skips build leftovers, the player's forza3.user.toml, DLSS dll), write
  portable.txt (everything stays in the install folder), extract Disc 1 to `game\`, Disc 2's packs (the
  installed exe with `--build_shaders --forza3_setup_disc2_only --disc2_path=<iso>`: progress file in
  bytes, InstallDisc2Content now returns false on a failed package), shaders (`--build_shaders
  --install_disc2=false`, the SDK's progress file), icon (`DecodeForzaEmblem`: C++ port of
  tools/make_icon.py: Textures.zip entry, XMemCompress chunks -> the SDK's lzx_decompress, tiled DXT5),
  shortcuts, `setup.txt` (kSetupVersion; a later port version that raises it reruns the shaders and
  icon at start). Play: the installed exe is started (or the game goes on in this process when installed
  in place). Run again in the install folder (`--forza3_setup_force=true`): same folder preset, to add
  Disc 2.
- Window title "Forza Motorsport 3" (`GetWindowTitle`); the window icon from `forza3.ico` next to the
  exe (`ApplyGameIcon`). The exe no longer embeds the emblem at build time (`FORZA3_GAME_ICON` default
  OFF, local builds only), so a release exe holds no game art.
- Tested (Disc 1 + Disc 2 ISOs, install to work\setup_t\install1, shortcuts to work\setup_t\shortcuts):
  57 s in all on this PC (NVMe, warm NVIDIA driver cache): 3,059 files, identical names and sizes to
  tools/extract_iso.py's game\; 8 packs installed (1.2-3.6 s
  each); 487 shaders + 2,200 pipelines added, 1,813 built. Pictures work\snaps\setup_install1,
  setup_refuse_light / _dark (the two discs swapped: both refused, Install off). The installed copy
  started without input script went straight to the game: title "Forza Motorsport 3", big and small
  window icons set. Run again in place: 2 s, everything kept.
- Not done: Linux / Steam Deck have no setup window (README says how to lay the discs out); no
  uninstall entry in Windows' Apps list (the README says delete the folder and the two shortcuts).
- **New graphics card or driver** (owner's item 5, same evening): the shader step ("Compiling shaders")
  writes `gpu.txt` = `setup::GpuFingerprint()` (the card the Vulkan backend picks: vendor and device IDs,
  driver version, pipeline cache UUID, name). Every start of an installed copy (setup.txt, scripted runs
  too; `forza3_gpu_check`, default on) compares it; on a difference a small window "Updating shaders for
  your new graphics driver" runs only that step (the headless `--build_shaders` run: pipelines from the
  stored translated shaders and states) and goes straight on into the game (`play_when_done`). Same card
  and driver: no window (the check costs one Vulkan instance, ~50 ms). Install steps now read "Checking
  the disc" (Disc 1 / Disc 2 checked again before anything is copied), "Installing the game", "Compiling
  shaders", "Creating shortcuts".
  Proof (work\setup_t\install1, wide_check race at Sunset, `--debug_log_frame_timing`): gpu.txt faked to
  driver 98950000 (real 98960000) -> the window (work\snaps\gpu_fake1\setup), gpu.txt back to the real
  line, the game ran the race to the end: 15,923 frames, pipelines built 1,813 at start (frame 2, before
  the first game frame, as every start) and 1 during play, at frame 12,991 (track loading screen, a
  154 ms load frame). That one uses shader 18EA40EB2F76904F, the one the game makes while running
  (tools/make_shader_prep.py: "1 cached shaders not found in the game files"), so no install step can
  prepare it; the race itself had 0. Faked device ID: the window again; unchanged: no window.

## Settings: apply, restore, no restarts (owner's round 3 "B", 2026-12-18 evening)

The owner's list for all five ports (F:\Xbox 360 Recomps\RECOMP_BRIEF.md, "Owner's additions ~19:30", B): changes
pending until applied; Apply = X / a button / a key, asking "Apply these settings?" YES / NO; leaving with changes asks
the same and NO puts the old values back; Restore defaults with YES / NO; every setting live, no restart. Forza 3
builds the shared SDK part (ORDER.md "Round 3").

- **Forza's own pages** (forza3_menu.cpp): the game's page already keeps changes until SAVE and asks on leaving. Added:
  - A (SAVE) and **X** ask "APPLY THESE SETTINGS?" (game popup, `+20 = 3` = A YES / B NO, the layout of the game's
    own two-answer questions); YES applies (`g_answering` lets SAVE through), NO leaves the change pending. X arrives
    on the page as action 121 (measured, pcx1: A 64, Y 124, X 121/123/122 press/held/release, LB 115, RB 118),
    which the page ignores; our input hook (`sub_82368E68`) plays A's sound and runs SAVE. Help bar: X APPLY.
  - Y asks "RESTORE THE DEFAULT SETTINGS?"; YES sets the rows to their defaults and applies them.
  - Leaving with changes: the game's YES / CANCEL / NO popup, body now "APPLY THESE SETTINGS? NO PUTS THE OLD
    SETTINGS BACK."; its YES saves without a second question, NO leaves (nothing was applied).
  - pcapply1 (tests/input/pc_apply.txt): FPS counter changed, X -> question, NO -> still pending; A -> question,
    YES -> applied (FPS counter on); changed again, B -> leave question, X (NO) -> left; DISPLAY again shows the
    applied value (FPS), not the discarded one; Y -> question, YES -> defaults applied. Pictures work\snaps\pcapply1.
- **What still restarts**: only LANGUAGE (the game reads the console language once at boot and loads its text
  for it; the popup now says so). Everything the owner listed is live: screen mode, display, refresh (SDK
  ApplyDisplay), internal resolution (render scale, GPU context rebuilt), frame rate (guest vblank follows),
  vsync (new swapchain), picture shape, controller rows, and now speakers and DualSense HD haptics (SDK, below).
- **SDK, shared with the four other ports** (for their in-game `LauncherDialog`, `options.in_game = true`):
  - `SettingsModel::TakeSnapshot` / `RestoreSnapshot` / `ApplyChoices(applied)`: every choice as a list, put back,
    or applied at once (display only when it differs, live cvars, then SaveAll). `hold_`: ApplyDisplay /
    ApplyLive do nothing while the in-game menu holds its changes.
  - In-game menu: changes pending; APPLY (X) button, pad X, key F -> "Apply these settings?" YES / NO. B, Esc,
    Start + Back, BACK TO GAME or QUIT GAME with changes -> the same question; NO = `RestoreSnapshot` (unapply).
    RESTORE DEFAULTS -> "Restore the default settings?" (was: press twice). Left / right or A pick the answer;
    the question takes answers only once the key that opened it is up again (the pad's B reaches ImGui a frame
    after the menu reads it from SDL: it opened the leave question and closed it at once, sdkmenu7).
  - Live now: speakers (`audio_force_stereo` change callback reopens the SDL output, sdl_audio_driver
    `ReopenStream`), DualSense HD haptics (`hid_dualsense_hd_haptics` callback detaches / attaches the last
    DualSense), internal resolution in the SDK menu too (`Options::reset_gpu_context`; the list keeps to the
    game's running mode, whose size another mode can't change live: the game sizes its buffers for its mode at
    start), picture shape (`Options::apply_aspect_ratio`). Row tags in game: only RESTART, for what still needs it.
  - Fixed on the way: a screen mode chosen in game was applied but not kept (SaveForNextStart saved the display
    cvars before the deferred ApplyDisplay set them; now written from the choices: pcapply1 had
    `fullscreen = false` after choosing BORDERLESS, pcapply2 `true`). Left / right on the focused row also before
    ImGui shows its focus (a first d-pad press did nothing, sdkmenu5).
  - Test (the switch and its two scripts were removed 2026-12-21): `--forza3_test_sdk_menu_ms=30000` opened the SDK menu over Forza; `--input_backend=sdl
    --hid_virtual_pad=xbox360` lets the input script drive it; `--present_capture_interval_ms=500` pictures
    include the menu. sdkmenu10 (tests/input/sdk_menu_apply.txt, focus row 5 = FPS counter): change, X, B
    (unanswered), X, A = YES -> applied, saved; change, B -> question, RIGHT + A = NO -> put back, closed, file
    keeps the applied value. sdkmenu11 (sdk_menu_defaults.txt): RESTORE DEFAULTS, YES -> defaults applied and
    saved (borderless, counter off). pcspk1: Forza AUDIO, Speakers changed, X, YES -> "output opened again".


The owner asked for PC Settings inside the game's own options, drawn by the game. Runs optmenu1-6,
pausemenu1 (tests/input/profile_menu.txt, profile_pages.txt, pause_options.txt, from work/saves/after_intro1);
measuring hooks kept in work/patches/measure_ui_hook.cpp.

- **There is no Options menu.** The settings rows sit in MAIN MENU -> MY PROFILE (MESSAGE CENTER, OPPONENTS,
  MY PHOTOS, MY REPLAYS, MY MOVIES, CONTROLLER, HUD, AUDIO, TEAM CREDITS, MULTISCREEN) and in the pause menu
  (RESUME, RESTART, PHOTO MODE, AUDIO, HUD, QUIT RACE).
- **UI**: Anark Gameface scenes (`GAME:\Media\UI\Scenes\UI4\%s.bgf` + .bsg/.fbf, in Media/UI.zip) driven by C++
  screen classes; the code binds named scene parts ("contracts": ANIMATED_SCROLLING_LIST, TUNE_SLIDER,
  COMPONENT_HELP_BUTTON_BAR, TEXT_SCREEN_NAME ...). Lua behaviours are only small helpers.
- **Screens by number**: a table of 181 {factory, scene name} pairs (filled by `sub_8232C9A8`, entry i at
  table + 4 + 8i); `sub_823264E8(table, id, parent)` creates screen `id`. Audio 12 (837_C_OPT_AUDIO, class vt
  8201BFCC), HUD 45 (scene 300_C_OPT_ASSISTS_DIFFICULTY, HUD class vt 8201B044, rows from fixed tables in the
  code), controller 31 (831_C_OPT_CONTROLLER), profile 91 (801_C_PROFILE_MAIN, vt 8201D2D4), pause 95
  (925_PAUSE_MENU), message popup 84. Navigation goes through a shared descriptor (screen number at +34) acted
  on by `sub_82717BA0` -> `sub_82702DD8`; screens post numbered events with `sub_823311F8` / `sub_827007A0`
  (118 = show a popup message, built by `sub_8232EB98`: title +12, body +16).
- **MY PROFILE**: `sub_823A3440` builds the list (80-byte list object at screen+684): per row a text
  (`sub_828AFC40` -> refcounted string object, vt 82107660, string id at +8) and `sub_82453048` /
  `sub_824530F8`(list, text, row id, enabled) (24-byte item, `sub_82452FA8`, enabled byte at +20).
  Row ids: 0 message center, 1 opponents, 2 photos, 3 replays, 4 movies, 5 controller, 6 HUD, 7 audio,
  9 team credits, 8 multiscreen. `sub_823A3F10` routes rows to screens (table at screen+656, {1, screen}):
  0->93, 5->31, 7->12, 6->45, 9->162, 8->87. The main menu uses the same list type (`sub_82393xxx`, ids 0-28,
  with sub-lists).
- **Option data**: gamedb.slt (SQLite, Media/db) - GameOptionCategories (9 AudioOptions, 10 HUDOptions,
  5 ControllerLayout, 7 ControllerAdvancedOptions ...), GameOptionCategoryMap (group, category, option,
  DefValue, isVisible, isLocked), GameOptions, GameOptionValues, GameOptionMap (option -> values),
  ProfileOptionFloatDefaults. Labels are `_&<n>` references into the string tables. Group 4 = ProfileOptions:
  the game's own settings are saved in the profile.
- **Pages seen**: AUDIO = slider rows (category / adjustable option), help bar A SAVE, B CANCEL, Y RESET TO
  DEFAULT, B with changes -> "You have unsaved changes. Do you want to save now?" (A YES, B CANCEL, X NO).
  HUD = choice rows with arrows, scroll bar, description panel. CONTROLLER = choice rows + picture,
  X ADVANCED.
- **Text**: Media/StringTables/<lang>.zip, LSB2 .str tables (UTF-16BE; header count at 0x28, 6-byte {key,
  offset} entries; tools/str_tables.py). Text ids are 16-bit hashes of `IDS_` names (`sub_828AFB40`, with
  collisions). 16 tables: CHS CHT CZ DE DEV EN ES FR HU IT JP KO LOC MX PL RU.
- **Fonts**: vector fonts A/B/D/E + SYM (Media/UI/Fonts.zip, `*_vector_aa.dt`, CAFF containers) and bitmap
  fonts for CHT/JP/KOR (Media/UI/Fonts, `*_charlist.ini` = the glyphs: 1694 / 1529 / 1713). No CHS font.
  Distinct characters in the game's own text: EN 110, FR 124, DE 107, ES 122, IT 116, PL 120, RU 173,
  CZ 136, HU 117, JP 1266, KO 961, CHT 1662 (tools/str_tables.py chars work/strings).
- **Input**: the game knows pads only (no pointer). The SDK's keyboard emulation (`mnk_mode`, `keybind_*`
  cvars) feeds a virtual pad.

### PC SETTINGS, step 1: the Display category (2026-12-16)

src/forza3_menu.cpp (game side, switch `pc_settings_menu`, default on) + src/forza3_pc_settings.cpp (the SDK's
SettingsModel, the launcher's rows, used on the UI thread). Runs pcs1-7, pcsreg1; screenshots
work/snaps/report/pc_settings_display.png.
- MY PROFILE gets row 10 PC SETTINGS after MULTISCREEN (`sub_824530F8` hooked while `sub_823A3440` builds the
  list) and the route 10 -> screen 127 (`sub_823A3F10`, `sub_823A3980`).
- Screens 127 (DEBUG_SPINNER_LIST_POPUP) and 180 (DEV_WATERMARK), never created in any logged run, are pointed
  at the HUD page's factory and scene (`sub_8232C9A8` hooked). 127 = the categories, 180 = one category. On them:
  `sub_82367878` skips all of the HUD's rows; after `sub_82369160` our rows go into the model (28-byte rows, vt
  8201BF88; choice widget `sub_824494A8`(2) + `sub_824495B0` per choice; push `sub_828528E8`(model+32); value
  row vt+44) and the model back to the list (list+60 vt+0); `sub_823681C0` sets the title (+348) and, on 127,
  the help bar reads SELECT / BACK (HelpButtons 12481 / 33136) without Y (`sub_8242FC30` while it runs);
  `sub_823684B0` kind 1 (focus) fills +324 description, +336, +360; `sub_82368A20` (SAVE / popup YES): on 127
  opens screen 180 (manager `sub_827017E8` vt+64(mgr, +268, 180, 0, -1)), on 180 applies + saves and closes
  (vt+56); `sub_82368C18` (Y) puts the rows to `SettingsModel::DefaultRows()` (new SDK method), redraws
  (list+60 vt+40) and marks the page changed (+380); `sub_823311F8` events 118/119: the popup title is the page's.
- Back, the unsaved-changes popup (YES / CANCEL / NO), sounds, scrolling and arrows are the game's own.
- Text objects from the port: `sub_828AEED8`(new(16), UTF-16 string, -1); refcount at +12; `sub_8227E118`
  takes a reference. Calls into guest code go through a helper that restores every register and puts its
  scratch memory below the hook's stack frame.
- Settings file: forza3.user.toml beside the exe (loaded at start, SettingsModel saves there); scripted runs use
  `<user data>\forza3.user.toml` so tests never touch the player's file (pcs5 saved, pcs6/7 started from it
  with the value loaded).
- Greyed-out: the options list has no grey look. Its "locked" rows (+24 of the row; `sub_8243C9C0`) lose
  their arrows and can't change (`sub_8243CBC0`, `sub_8243CDE0`); the not-yet-done categories use that, A does
  nothing on them. The scenes' GRAY_OUT event fired at a row view changed nothing on this scene and the run
  crashed right after (pcs3, read of guest 0x64696666): removed.
- Not done yet: the other six categories, the pause-menu entry, mouse, key prompts, other languages.

### PC SETTINGS, step 2: all categories, capitals (2026-12-16, owner's asks)

- All text on the PC pages in capitals (owner's choice), still limited to the characters the game's own English
  text uses. Category rows open all seven pages (pcsall2: every page opened and scrolled, no crash).
- Rows: the SettingsModel's (Display 5, Graphics 5, Performance 3, Audio 3, Controls 5) and the port's own cvar
  rows (saved with `SaveConfigValues` into the same file): BUTTONS AND KEYS = keyboard controls (`mnk_mode`),
  mouse camera (`mnk_mouse`) and the 22 `keybind_*` keys (shown, locked until press-to-rebind exists; actions
  named after the game's default controller layout); SYSTEM = language (`user_language`, restart) and prepare
  shaders (`forza3_prepare_shaders`, restart). The 24-row page scrolls with the game's scroll bar.
- Internal resolution: the model's resolution row limited to the 720p render scales (1280x720 .. 5120x2880).
  The game's 1080p video mode still draws 1280x720 frames (res1080: boots, title and menus fine, snaps
  1280x720), so its sizes are left out. pcsrs1/2: 2560x1440 saved, next start drew 2560x1440
  (src_scaled=2560x1440).
- Frame rate shown, locked at 60: above 60 the guest vblank runs faster; not checked against Forza's timing.
- Language Japanese saved and used at the next start (pcsrs2): the game's text is Japanese, our capitals render
  in its font, the help bar's SELECT / BACK come out in Japanese (game strings).

### PC SETTINGS, step 3: menus, QUIT, restart, upscaler study (2026-12-16)

- The owner's "settings do nothing": his session (forza3_265.log) saved internal resolution 3840x2160 (restart
  setting, never restarted) and sharpening (acts only with FSR 1 / CAS; upscaling was bilinear). Now: saving a
  restart setting asks "RESTART THE GAME NOW?" (game popup, kind 0x5152; YES = same command line again,
  FORZA3_WAIT_PID makes the new process wait for the old one, then the window closes); sharpening is locked
  while the upscaling is bilinear, live as the upscaling row changes (row +24, list+60 vt+40); upscaling's
  description says it only acts below the screen's size. Menus/text: soft at 1280x720 stretched to 1440p, sharp
  at 2560x1440 (pcsrs2 crop): the internal resolution is the fix.
- Popups of our own: `sub_8232EB98`(new(136), kind), +12 title, +16 body, +20 = 4 (YES / CANCEL / NO), event
  118 (front end) / 119 (in race) via `sub_823311F8`; the answer reaches the screen's vtable +68 (r4 kind, r6
  payload, +8: 0 YES, 1 CANCEL, 2 NO). Calling `sub_826FFBD8` after an in-race popup (as the HUD page does) hid
  the pause menu and unpaused the race on CANCEL (pq2): not used.
- Main menu (career, `sub_82394068`, list global at 82C37C2C built once, routes at screen+324): PC SETTINGS (row
  40, route -> 127) and QUIT (row 41, caught in `sub_82394FE0`, answer in `sub_82393BF8`) after SET DIFFICULTY.
- Title menu (screen 158 120_P_PRE_SPLASH; `sub_823DFF78` builds its list +328, vt+92 add (id, text, enabled)
  into a choice widget at list+300): PC SETTINGS (id 4) and QUIT (id 5); the list scrolls past 4 rows; a choice
  comes to `sub_823E2E50`(screen, row) - the row's id is the widget entry's +44; answers `sub_823E2B78`.
  No doubled rows after FREE PLAY and back (tm3).
- Pause menu (screen 95, `sub_823B29D0`, list +328, items 0-7): QUIT (item 8); a choice is event kind 2 in vtable
  +0 (`sub_823B4848`, row -> item via list vt+112); answers `sub_823B3B90`. YES closes the game (pq1). The in-race
  popup has no box of its own (the game's in-race style), text over the standings.
- Temporal upscalers (study, rdgrid1 capture, SDK research): the race scene is ~2300 draws into one
  EDRAM-shaped 1280x1024 RGBA16F host target, drawn in predicated-tiling bands with MSAA and resolved piece by
  piece; post effects and HUD follow at the same global draw scale; no velocity target. DLSS/FSR 3.1/XeSS need
  a scene-only low-resolution pass (per-target scale in the GPU emulation), jitter in the game's projection,
  motion vectors (depth + camera reprojection, cars need more) - a large SDK project. Licences: DLSS (NVIDIA RTX
  SDK licence 4(e): not usable in a way that makes it subject to an open-source licence) and XeSS (binary,
  unmodified) conflict with shipping inside a GPL-3 release; FidelityFX SDK 1.1.4 (FSR 3.1.4, Vulkan source) is
  MIT; FSR 4.1 is AMD RX 6000+ / Windows only.

### Owner's second round: menus, live settings, updates, icon (2026-12-16)

- Pause menu with REWIND (9 rows, 8 shown): order ... QUIT RACE, QUIT, PC SETTINGS, so QUIT stays in view and PC
  SETTINGS is the row reached by scrolling (owner's choice; prw2).
- Title menu (4 rows shown): PC SETTINGS and QUIT are added before Xbox LIVE MARKETPLACE (the list's add,
  `sub_824226B8` = vtable 8202F4AC +92, hooked only while `sub_823DFF78` builds), so MARKETPLACE scrolls (tm6, tq2).
- A (SAVE) on a category page applies and saves, and the page stays open; B leaves without the unsaved popup.
  Popup answers (restart NO, download) stay on the page too.
- Restart only when needed: vsync and new shaders apply at once (SDK SaveForNextStart sets the cvars; vsync
  reconnects the presenter = new swapchain, tm6). Prepare shaders: next start, no popup. Language and speakers
  still ask.
- 2026-12-18: picture shape, frame rate and 30 FPS scenes apply at once too (live1, live3):
  - Picture shape: SettingsModel::Config::apply_aspect_ratio -> ApplyWideScreenSettings, and a context reset when
    the X render scale changes. 16:9 -> 21:9 from the title menu: title, career menu and race wide (live1).
  - Frame rate: SaveForNextStart sets video_mode_refresh_rate / frame_rate_* and ResolveFrameRateForDisplay; the
    SDK's guest vblank thread re-reads the video mode about 10 times a second and restarts its schedule.
    60 -> 72 FPS from the menu: the race measured 72.0 FPS, the race clock at real time (live3).
  - 30 FPS scenes: vblank_rate_multiplier is hot now; the game's stored present interval (device + 13596, the
    setter only stores r4) is redone from its last request at its next swap, so both change together.
  - Language stays a restart (the console also needs its dashboard for that).
- Internal resolution applies at once (SDK: IGraphicsSystem / CommandProcessor::RequestContextReset; Vulkan
  ResetContext at the end of the next swap = ShutdownContext + SetupContext + shader storage reloaded, ~0.65-1 s).
  First try lost every render-to-texture result the game keeps (the car's paint for a whole race turned to noise,
  plsc1/2): they live only in the GPU's copy of guest memory (and at a scale only in the scaled resolve memory).
  Now, before the shutdown: pages in TextureCache::ScaledResolvedRanges (also GPU-written) are downscaled into
  shared memory (DownscaleScaledResolveToSharedMemory, assumed 32bpp), every GPU-written page is read back and
  written to guest memory after the shutdown (16-25 MB). plsc3: in a race from the pause menu 1x->2x->3x->1x->2x,
  then racing: car intact. lsc1 (title menu), mls1 (main menu with the car shown) clean.
- Status rows redraw on their own: the screen's per-frame update is vtable +96 (`sub_82362908`; +16 is not per
  frame). Every 30 frames the GRAPHICS / SYSTEM status rows (vendor downloads, game updates) are compared and the
  changed ones get a new choices widget (the old one leaks, a few bytes).
- Game updates (src/forza3_update.cpp, after FIFA Street 3's): SYSTEM shows VERSION and GAME UPDATES (check now ->
  checking -> the answer, UPDATE NOW downloads the release's `*-windows-x64.zip` (SHA-256 from GitHub), unpacks with
  tar.exe, puts the files over the program's (in-use files renamed .old, removed at the next start), RESTART NOW).
  Repo Simon3Sarkis/forza-motorsport-3-pc-recomp (doesn't exist yet: upd4 shows "GitHub has no release of this
  game yet"). A build without a VERSION file is a development build and is never replaced. Check at start:
  update_check (off in scripted runs and under RecompLauncher).
- Exe icon: the Forza emblem from the game files (game/Media/UI/Textures.zip, UI4/Common/Forza_Logo3.xds, 320x153
  with alpha), made at build time by tools/make_icon.py (needs Python with Pillow and NumPy; CMake finds one) into
  the build folder. -DFORZA3_GAME_ICON=OFF builds without it (a download must not carry game art). SDL uses the
  exe's first icon for the window and taskbar.

### PC SETTINGS in the pause menu (2026-12-16)

Pause menu: PC SETTINGS (item 9) before QUIT (item 8), opening screen 127 like the other entries. In a race our
two screens use the in-race scene 300_I_OPT_ASSISTS_DIFFICULTY (the game's own in-race HUD page, screen 46:
see-through over the paused race, no description panel). The game loads a screen's scene before it creates it, so
the table's scene names are switched when PC SETTINGS is chosen in the pause menu, and back to 300_C when the title
(158), main menu (82) or MY PROFILE (91) is created; deciding at creation time alone gave the front-end look on the
first opening (ppc2). ppc4: pause -> PC SETTINGS -> DISPLAY -> change, save -> back -> pause menu -> resume; tm5:
title menu still the front-end page. The title menu shows 4 rows: QUIT is the 5th, reached by scrolling.

### Higher internal resolution: right-edge line fixed (2026-12-16)

Owner: "black lines and a purple line to the right" at a higher internal resolution. The restart path works
(rsy1: YES -> new process, src_scaled=2560x1440). Measured at 3x (sc3 snaps, rdsc3 RenderDoc capture of the
2560x1440 swapchain): the last host column (or two) of the game's own frame holds stale pixels (cyan, magenta,
yellow specks; 924-1753 of 2160 rows), presented as the purple line; at 2x every row of column 2559. Cause as in
FIFA Street 3 (its NOTES 20): `draw_resolution_scaled_half_pixel_offset` (half a host pixel) leaves the last host
column uncovered. Off (config/forza3.runtime.toml): last columns match their neighbours at 2x and 3x (sc2hp,
sc3hp), no new rows at the band edges (767/768, 1535/1536 at 3x). Dark lines: none found in menu, race or pause
frames at 2x/3x either way; the paired dark rows in the 3x->1440p swapchain are the menus' own separator lines.
Open: where the owner sees black lines.

### Vendor upscaler files: the player downloads them (2026-12-16)

Owner's choice: DLSS / XeSS are not shipped (licences above); the player gets them from the vendor.
- src/forza3_downloads.cpp: GPU check at first use (own Vulkan instance, the SDK's pick: vulkan_device, else a
  discrete GPU; RTX = NVIDIA + "RTX" in the name; XeSS = VK_EXT_mutable_descriptor_type +
  shaderStorageImageWriteWithoutFormat). Files from the vendors' GitHub, pinned: NVIDIA/DLSS v310.9.16
  lib/Windows_x86_64/rel/nvngx_dlss.dll (58,956,912 bytes, git blob 23c4672e...), intel/xess v3.0.2
  bin/libxess.dll (77,795,704 bytes, git blob 548837c1...). WinHTTP on a thread of its own, git blob SHA-1
  checked (BCrypt) before the file is renamed into place beside the exe; any copy already there counts.
- PC SETTINGS, GRAPHICS: rows NVIDIA DLSS FILES / INTEL XESS FILES: NOT AVAILABLE (locked, why: no RTX / no
  XeSS features), NOT DOWNLOADED + DOWNLOAD (56 MB / 74 MB), DOWNLOADING n%, DOWNLOADED, FAILED + TRY AGAIN.
  DOWNLOAD and A: popup (kind 0x5160 + file) with the licence; YES starts it, then a pending restart question.
  Every description says the upscaler itself isn't in the game yet. dl1: RTX 4090 found, YES -> downloaded and
  checked; dl2: row DOWNLOADED, XeSS popup NO -> nothing downloaded. (The test copy was deleted again.)
- packaging/recomplauncher.json (new, draft for the first release): discs 1/2 (xdvdfs extract into game/ and
  disc2/, checked by title id + a file only that disc has), DLSS as RecompLauncher's own optional input
  (role runtime, shared nvidia.dlss, destination nvngx_dlss.dll: the launcher downloads it from NVIDIA on RTX
  PCs). Valid against the schema (WSL jsonschema); not yet tried in RecompLauncher. XeSS has no launcher input
  type: in-game only. Linux files (libnvidia-ngx-dlss.so) not handled yet.

## Keyboard and controllers, part C step 1 (owner's round 3 "C", 2026-12-19)

SDK: GRAW 2's input layer taken onto `forza3` (08eec254 automatic switching / prompt sets / paddles / bindings page;
GRAW's d27206f3 = Top Spin 3's key command and wheel keys, resolved on graw; 488dcde0 mouse-menu hooks; 2044d462;
70b45b74 background virtual pad; 19f5d606 key capture; dc48749d mnk_invert_y). Two conflicts kept both sides
(launcher_overlay.h Options; mnk driver: GRAW 2's wheel code, Top Spin 3's taken / held keys). New on `forza3`:
`mnk_steer_ramp_ms` and test keys answering a key capture (below).
- **Config** (config/forza3.runtime.toml): `input_backend = 'sdl'` (pads known as themselves, prompts and cursor
  follow the device), `mnk_mode = true` (the keyboard always works next to a pad), and a driving layout taken from
  Forza Horizon 5's PC defaults (its keyboard page, magicgameworld.com; Forza Motorsport 2023's needs a number
  pad): W / Up gas, S / Down brake, A / D and Left / Right steer, Space handbrake, E / Q shift up / down, Shift
  clutch, Tab camera, V look back, R rewind, Escape pause, T / PageUp / PageDown telemetry, number pad free look.
  The same defaults are in src/forza3_pc_settings.cpp (RESTORE DEFAULTS), keep both in step.
- **Menus** (src/forza3_keys.cpp, switch `forza3_keyboard_menus`, default on): the driving layout is wrong in the
  menus (W is the gas, E is B = back, Escape is START). While anything but the race HUD / telemetry is drawn
  (src/forza3_ui_scenes.cpp), arrows / WASD press the d-pad, Return / Space A, Escape / Backspace / right click B,
  Q / PageUp LB, E / PageDown RB, F X (APPLY on PC SETTINGS pages), M START (since 2026-12-22, compiles, NOT RUN; before, no key pressed START in a menu, so
  PAINT's SAVE was out of reach and its prompt said Esc), wheel up / down the d-pad; with no scene at
  all (movies) Return / Space / Escape press START (the intro skips on START only). A key keeps the button it
  started with until let go, and a key held across a switch (Escape opening the pause menu) does nothing until
  let go. Uses the SDK's TakeKey / KeyDown / HoldButtons.
- **Keyboard steering**: keys are on / off, a stick is not. `mnk_steer_ramp_ms` (SDK, default 0) moves the left
  stick's X to full over that time and back as fast; Forza sets 150 (PC SETTINGS, BUTTONS AND KEYS, "Keyboard
  steering": Instant / Smooth / Smoother = 0 / 150 / 300). Not measured against a pad's feel yet: the owner's
  drive decides the default.
- **PC SETTINGS, BUTTONS AND KEYS**: each key row is named for its action (GAS, BRAKE / REVERSE, ...; the help
  says which pad button). Right on a row = CHANGE: the next key, mouse button or wheel notch becomes its key
  (`rex::input::CaptureNextKey`; Delete = none, Escape keeps the old one); applied with the page (X / F, the
  "APPLY THESE SETTINGS?" question), RESTORE DEFAULTS puts Forza's layout back. SDK: InjectKey (input scripts'
  `key`) now answers a waiting capture as a typed key does, so this can be tested by script.
- **Measured** (tests/input/keys_drive.txt, keys_rebind.txt; keyboard only, RTX 4090):
  - keys7: intro skipped with Return, menus with Return to the race, W drives, A / D steer (steer_left /
    steer_right), Escape opens the pause menu and it stays open, Down moves in it, Escape resumes ("keys: driving
    off screen" / "menu buttons 0002" / "2000" / "driving keys").
  - keys8: BUTTONS AND KEYS, GAS -> PRESS A KEY -> G -> F -> "APPLY THESE SETTINGS?" -> Return: `keybind_right_trigger
    = 'G'` in the run's forza3.user.toml; BRAKE -> PRESS A KEY -> Escape: kept 'S,Down'.
- **Found on the way:** every race session draws scene 820217E4 next to CHud, so "only the HUD drawn" was never
  true in hud_map's race (the wide HUD stayed in the middle at 32:9, hud329). Fixed for both uses (HUD map
  section).
- **Mouse (2026-12-19):** right click = B (back), wheel = up / down, left click = A (only with the pointer over
  the game). Pointing at a row of a menu list moves the focus there (`forza3_mouse_rows`, on, PC SETTINGS row;
  src/forza3_menu_mouse.cpp), with the game's own d-pad presses one at a time; a click on another row goes there
  first, then picks it. How (read and measured, see the entries below for the way there):
  - CAnimatedScrollingListCtrl (vtable 8202F4AC): row count +138, focused row +140 (-1 while another list has
    the focus; mp5: it counts 0..6 with the pause menu's DOWN presses), rows (CButtonText, 820199E4) in the
    vector at +11C. Its per-frame call is vt+40, sub_82423880 (hooked).
  - A control's node point: as sub_8270F910 / sub_8270F970 read it (handle sub_823159C8 <- sub_827136F0 from the
    node at control+40, sub_826FD2D8 / sub_826FD350, size sub_826FD3C8; units 1280 x 720 from the centre, y up).
    The first such read in a call returns the reader's fallback (-1.0e29, or a NaN), every later one the real
    point (mr3: read 1 fallback, read 2 -554, 160, the game's own vt+44 / vt+48 also the fallback when first);
    so a read is made and dropped first. Rows' nodes are groups: size 0, and their scene objects' own boxes
    (+188 min, +200 max, as Anark's calculateBoundingBox sub_82733D08 reads them) are empty (mr5, pr2).
  - So where the point sits in the row was measured per layout from the focus bar in snaps: the pause menu (list
    node x -554): the row's top left (bar x 86..313, y 269..299 for row 2's point 86, 268; mp7); the option
    pages (list node x -161: PC SETTINGS, HUD, ...): the category text's right end at the row's middle (bar x
    86..806, y 202..232 for the point 479, 216.5; pr1, mr4). Row spacing comes from the rows (34 on the pause
    menu and PC SETTINGS, 32 on the HUD page). Lists of another layout are left to the keys and the click.
  - **Every menu on the way to a race (2026-12-22):** the title, free play, main and season menus, pre-race and the maker, car, colour,
    environment and track pickers are the same list class (ml_free, mlc_on: `[menu layout]` lines of `forza3_debug_menu_probe`):
    +138 slots, +13C the first slot's item, +140 the focused item, +131 one more slot before the first, +150 the slot the focus is fixed
    to (-1 = none), +154 = 0 sideways. The number of items: the source at +40 asked with vt+4. Sideways cells are 220 wide around the
    item's point; the focused one stays in the middle. The colour picker (screen +144), the title menu (screen +328 / +332) and the
    nested menus (CMenuCtrl: third column's +17C) move their list from the screen's own input function, hooked for them.
  - In a picker the item pointed at slides to the middle; the pointer then means that one until it has moved half a cell. A click beside
    the items does nothing; without a list on screen ("press START") it still goes on.
  - **Seen working, mouse only:** title, free play, maker, car, colour, assists, environment, track, pre-race to START RACE (mouse_e, PC, tests/input/mouse_to_race.txt); main menu, GO RACE, season page,
    CARS, MY CARS and its SELECT AN ACTION box (mcar1, mcar2, Deck, tests/input/mouse_career.txt). A click beside the items did nothing on the title, main,
    maker and action screens. The picture after START RACE was still black (fade): the grid itself wasn't seen.
  - **Event list (SELECT EVENT, CCareerEventSelect 820204D4), read in grid1 on the Deck; mouse support written, NOT BUILT:** another list class, CGridControl
    (820308DC; input call sub_8242E050). +110 focus, +114 the one before, +118 the first cell's item, +11C / +124 lines (22), +120 cells in a line (10), +128 = 0
    lines are columns, +12C / +130 steps (29 x 20), the cells' controls (CEventGridItem 8201A37C) in the vector at +28C, their point is the middle: 119, 199 for the
    first. Items count down the columns. The groups of columns lie 13 further apart. sub_8242D408(grid, item, 0) is where all the grid's own moves end:
    calling it takes the focus to any cell at once (30 d-pad steps of 100 ms would take 3 s).
  - **Full car list (CCarList 82020BC4, X in MY CARS):** the usual list, at 708, 271 once open (clist1); its row 170..1051 x 282..312 for the point 725, 296, rows
    34 apart. In ItemBox, NOT BUILT. The save has one car, so scrolling in it can't be tested with it.
  - Rows the list code doesn't know (ItemBox) take no pointing and no clicks. ASSISTS &
    DIFFICULTY was such a page: its points were first read while it was still opening (480, 218 instead of 536, 224).
  - **Message boxes: a left click never answers a question** (it was A = YES anywhere, also on boxes that sell, delete or quit). The boxes are known by their
    scene's class (kQuestions in forza3_ui_scenes.cpp). Enter / A answers, Escape / B or a right click goes back.
    **A box with OK as its only answer is closed by a click anywhere**: B and a right click do nothing on it, so without that the mouse alone couldn't get past it.
    The boxes keep their answers: CPopupMsgBox {button, answer} pairs at +352, their number at +384; CPopupGeneralMsgBox its message's list (+184 -> +36 / +40,
    44 bytes each, the button first). The other classes in the list always count as a question.
    Run on the Deck, 2026-12-22: the title's QUIT (YES / CANCEL / NO, mmsg1d) and the race's RESTART (YES / NO, mrst2d) stay open after clicks on the text and
    beside it, QUIT also on YES, a right click goes back; "You can't sell the car you are in" (OK, mcar4d) closes. PC: QUIT (msgbox1). Not run: selling another
    car, deleting, saving over, uploads.
    **Clicks on the prompts (written 2026-12-22, compiles, NOT RUN):** a box gets its help bar from sub_82331AB0(scene, name). The bar: a choice widget at +124 with the
    prompts' texts (56-byte entries from (+32)+12, the button's number at +44: 0 A, 1 B, 2 X, 3 Y; sub_8242FC30 adds one) and the controls that show them, laid
    out from left to right with 30 between two by sub_8242F9D0 (52-byte entries from +118; width +100 - +FC + +104, sub_8242F500). To measure in the first run:
    where a prompt's point sits in its height.
    All or nothing: if a prompt can't be read, lies off the screen, over or left of the one before, not on its line, or a button comes twice, there are no
    prompts and a click does nothing (the key log says why). `forza3_debug_prompt_fault` 1 to 7 makes the places wrong for the test (mouse_prompt_faults.txt).
  - PC SETTINGS keeps 12 rows for 7 shown; presses stop when one moves the focus away (a wrap) or twice not
    nearer, so a hidden row is not chased.
  - A new list under a resting pointer keeps its focus: only a move after it appears points (mr3's pause menu
    opened on REWIND under the desktop's own cursor).
  - Read so far (2026-12-19): the Anark runtime keeps its own mouse support: event names onMouseOver /
    onMouseDown / onMouseClick ... (8209F434), Lua functions getMousePosition (sub_8272B338: player, vt+84 ->
    vt+64 -> vt+4 gives a 164-byte input block, x and y its first two floats) and calculateBoundingBox
    (sub_82733D08), registered by sub_8272BC98. Forza's controls keep their scene node at +40; the control
    base's vt+44 / vt+48 (sub_8270F910 / sub_8270F970) give the node's left edge (+172 minus half the width)
    and top (+176 plus half the height). Lists: CAnimatedScrollingListCtrl vtable 8202F4AC, rows
    CMenuListItemCtrl 82031D84 (RTTI). A probe (`forza3_debug_menu_probe`, src/forza3_menu_probe.cpp, mp1) saw
    the pause menu's rows never call the row class's virtuals and the list's +38 move 7-9 but not with the
    focus.
  - The runtime's input object (vtable 8209F414; vt+8 sub_8272F2E0 = mouse x, y and a flag; vt+12 / vt+20
    buttons; vt+16 keys) is never given a mouse by the game: its block stays zero (mp2). Fed the pointer every
    frame (`forza3_debug_anark_mouse`, test only; mp3, tests/input/race_pause_pointer.txt, pixels from the top
    left and from the centre with y up): the block holds it, but the pause menu's focus stays on RESUME with the
    pointer over RESTART, AUDIO, REWIND or QUIT. The scenes don't hit-test their rows themselves (so the focus
    is moved with d-pad presses, above).
  - The probe's 2-second dump once read a list freed by a page change (a guest access violation, mr3, probe
    only); it now reads only objects seen in the last 100 ms.
- **Controllers' own pictures** (PlayStation, Nintendo): not done. No real controller here: DualSense / Switch
  Pro / Steam checks go to the owner.

## Keyboard prompts (2026-12-19, src/forza3_prompts.cpp, `forza3_key_prompts`, PC SETTINGS row)

The help bars and tab hints are small pictures in Media/UI/Textures.zip (UI4/A_Button_F3.xds and the rest; 40 x 30
or 48 x 18, k_8_8_8_8, tiled, 8-in-32; the .xds header is 28 bytes, then the texture fetch constant; tools/xds.py
decodes and encodes them). Nothing is shipped: at start the port reads the player's 30 pictures (A / B / X / Y,
BACK, START, LB / RB, d-pad, page tabs; F3 = light, _I = in-race, _D_ = dim variants), draws a key cap in each
one's own colours (its background kept, the button's body colour as the cap, its letter colour for the label;
letters from a system TrueType font, Arial Bold, through ImGui's stb_truetype), and finds the loaded pictures in
the console's memory by their texels (textures start on 4 KB pages; a 16-byte probe, then the whole picture).
While the keyboard / mouse was used last (SDK PromptFamily) the texels are swapped for the key caps, written
through the console's own address view so the GPU emulation's page watch reloads them; a controller puts them
back. Labels: in the menus A = Enter, B = Esc, X = F, LB / RB = Q / E, the d-pad = arrows; Y, BACK, START =
their bindings (V, R, Esc). Rebinding redraws them.
- kp1 (keyboard-only run, RTX 4090): 30 of 30 read, 8 found in memory at the title, swapped; the pause menu's bar
  reads "Enter SELECT", "Esc RESUME"; kpn19a / pcn19a (bigger letters) the same, PC SETTINGS' bar "Enter SAVE, Esc
  CANCEL, V RESET TO DEFAULT, F APPLY".
- Looking through memory costs 25-135 ms of its own host thread (kpn19a), and it ran every 2 s for good: 22 of the 30
  pictures are never loaded in most places, so one is always missing. Now it backs off (2 s, doubling after each
  look that found nothing new, up to 8 s: at 32 s the race's pictures waited 32 s for their keys, kpn19b; 2 s
  again when a picture moves or the keyboard is picked up) and lets
  other threads run every 16 MB.
- Not covered: the controller pictures in I_Map/I_CAM, P_Map/P_OPT (CONTROLLER page), telemetry Butn_*, the
  triggers (LT / RT: in the menus S / W are the d-pad).

## Controller prompts (2026-12-19, src/forza3_prompts.cpp, `forza3_pad_prompts`, PC SETTINGS row)

Same pictures, same place in memory as the keyboard prompts, chosen by the SDK's PromptFamily (the controller
used last; `input_prompts` pins one, which is how they were tested: no PlayStation or Nintendo pad here).
- **PlayStation:** A / B / X / Y = cross / circle / square / triangle, BACK = Create (an arrow out of a tray, as
  the DualShock's Share), START = Options (three lines), LB / RB = L1 / R1. **Nintendo:** by position, the SDK's
  default (`hid_nintendo_button_labels` off: the game's A is the bottom button, labelled B there): A / B / X / Y
  = B / A / Y / X; with that setting on the letters stay. BACK / START = - / +, LB / RB = L / R. The d-pad keeps
  the game's picture. Steam and Xbox pads: the game's own.
- The button is kept; its letter is painted out (a disc, a stadium for the bumpers, 0.74 of the button's
  outline, filled from around it inwards) and the mark drawn in the letter's colour. Classing pixels by colour
  first left the letters' soft edges (pdump 12:15).
- Found on the way: the in-race pictures have the help bar's divider line in column 0, so pixel (0, 0) is not
  their background. The key caps used it and came out in dark squares (kpn19a / kpn19b pause bar); now the
  background is the border's most common pixel and only the button's own area is redrawn.
- The in-race pictures' divider (column 0, alpha ~0.6) also counted as part of the button and pulled its outline
  up and left (pdump2): columns 0-1 are left out of the outline.
- pcn19c / pcn19d (PlayStation / Nintendo pinned): 8 pictures swapped at the title and in PC SETTINGS (help bar
  "✕ SELECT", "○ BACK"); pdump2 / pdump3: every picture of the three sets checked by eye (the Options mark's three lines run together at the
  in-race size). Real pads: for the owner.

## Performance overlay (2026-12-19, SDK `perf-overlay` 5848bb4e + a9128003 on `forza3`, src/forza3_perf_overlay.cpp)

The SDK's overlay replaces Xenia's FPS counter (same F2 / PC SETTINGS row, now Off / Basic / Advanced) and turns
off the achievement pop-ups. Forza's part: the theme below (white box ~90 %, 1 px black edge at 720p, black
capitals, square corners, the tach's red for the 16.7 ms line) and the HUD areas of the map below per screen kind
(from the UI scenes, forza3_ui_scenes.cpp; no scene for 300 ms = a movie / loading = menus), placed for the picture
shape (16:9 middle layer, wide_hud corner pieces at the sides). `forza3_overlay_screen` forces a kind for tests.
Checked (kp1, wd_e0_32x9, RTX 4090): Basic "60 FPS" top right in the title, pre-race and pause; Advanced (frame
rate, frame time and graph, CPU, GPU use / temperature / power, RAM, VRAM) top right, in the bar above a 32:9
picture in a 16:9 window. Font: the SDK's plain one; the game's faces are triangle meshes (below), not read yet.

## Performance overlay groundwork: HUD map, theme, font (owner's round, 2026-12-19)

For the SDK's shared performance overlay (branch `perf-overlay`, RECOMP_BRIEF "Owner's additions (2026-12-19)"):
where Forza 3's HUD is, so the overlay never covers it, the box style, and the game's font. Pictures: work/snaps/
hud169, hud329 (tests/input/hud_map.txt, new profile's first race, Montserrat) and the earlier wtour169b / wtour21a /
wtour32b (wide_tour.txt, save after_intro1, Ladera). RTX 4090.

### Screen kinds, from the UI scenes drawn (hudsc1 log, `forza3_debug_log_scenes`)
The game side knows each frame's scenes (src/forza3_ui_scenes.cpp), so it can hand the overlay the right list:
| Kind | Scenes (vtables) |
|---|---|
| Race, driving | CHud 8201BC44 + 820217E4 (drawn through the whole race session, not yet named) |
| Telemetry (d-pad, still driving) | 8201D124 + 820217E4 (instead of CHud) |
| Rewinding (BACK) | 82026FFC + 820217E4 |
| Pause | CPauseMenu 82027F64 + 820217E4 |
| Photo mode | 820282E4 + 820217E4 (+ 820227B4 for its popups) |
| Pre-race | CPreRace 820294C4 + 820217E4 |
| Replay | CReplayHud 82029A64 |
| Menus, title, loading | other scenes (title 8202A354, main menus 8201D524, ...); movies: no scene at all |

### HUD rectangles, as fractions of the 16:9 picture (x0, y0) - (x1, y1)
Measured on 1280 x 720 pictures, a few pixels of margin added. Elements that change size (the map follows the
track's shape, the lap block grows a second row) are given at their largest seen.
| Kind | Element | Rectangle | Anchor |
|---|---|---|---|
| Race | Place ("8/8 PLACE") | 0.04, 0.03 - 0.28, 0.11 | left |
| Race | Laps, race time, lap time | 0.74, 0.03 - 0.95, 0.15 | right |
| Race | Track map | 0.04, 0.74 - 0.21, 0.94 | left |
| Race | Speedometer, gear, speed, assist letters | 0.78, 0.69 - 0.96, 0.97 | right |
| Race | Start countdown digit | 0.90, 0.57 - 0.96, 0.68 | right |
| Race | Hint line ("Use BACK to rewind the race") | 0.32, 0.92 - 0.68, 0.98 | centre |
| Race, cockpit view | Rear-view mirror (3D, but don't cover it) | 0.81, 0.08 - 1.00, 0.26 | right |
| Telemetry | Frame: top tabs 0.05,0.04-0.95,0.11; left column 0.05,0.11-0.17,0.90; right column 0.83,0.11-0.95,0.72; bottom bar 0.05,0.90-0.95,0.97 | 0.05, 0.04 - 0.95, 0.97 | centre |
| Rewinding | Bar along the bottom | 0.03, 0.93 - 0.96, 0.99 | centre |
| Pause | Title 0.05,0.06-0.27,0.13; list 0.06,0.27-0.25,0.66; standings 0.28,0.23-0.95,0.66; button help 0.06,0.91-0.30,0.96 | | left |
| Photo mode | Scales and readouts: left 0.04,0.10-0.08,0.98; right 0.92,0.10-0.96,0.98; top readouts 0.04,0.10-0.96,0.15; bottom help and angles 0.04,0.92-0.96,0.99 | | centre |
| Pre-race | Title, list 0.03,0.06-0.25,0.90; button help 0.03,0.95-0.20,0.99 (the rest is the 3D view) | | left |
| Menus | Left panel or full layouts; button help along the bottom, 0.03,0.90-0.60,0.98; top band 0.00,0.00-1.00,0.12 on some (SEASON PLAY) | | |

**Free areas** (16:9): race: the right edge under the lap block, 0.80,0.16 - 0.96,0.55, and the left edge under
the place, 0.04,0.12 - 0.20,0.72. Telemetry: inside its frame, 0.18,0.12 - 0.82,0.88 (3D view). Pause, pre-race,
menus, loading and title: the top-right corner, 0.75,0.03 - 0.96,0.20 (loading: track picture starts at y 0.15 on
the right half; keep the box within 0.03 - 0.14 there). Photo mode: inside the scales, 0.09,0.16 - 0.91,0.90.

### Other shapes
- **16:10 (`aspect_ratio` 16:10):** the 2D layer is 16:9 in the middle of the picture's height: y_out =
  0.05 + 0.9 y, x unchanged (forza3_perf_overlay). **Narrower than 16:10 (4:3, small windows of that shape):**
  Forza keeps a 16:9 picture with bars (forza3_widescreen, as the console). Output y = bar + y x (picture
  height / output height), x unchanged. The bars are free. A small window of any shape: the same fractions (the
  presenter scales the picture); only the box's own size in pixels changes, so it must keep a minimum
  readable size and still stay in the free area (shrink the Advanced panel to Basic if it doesn't fit).
- **Wider (21:9, 32:9, `aspect_ratio`):** all 2D stays a 16:9 layer in the middle, s = (16/9) / shape wide:
  x_out = 0.5 + (x - 0.5) s. Exception, the race HUD with `wide_hud` (default on, "HUD in the corners"): while
  only HUD scenes are drawn, pieces whose centre is in the outer zones keep their distance to the nearer side in
  picture heights and their size: left-anchored x_out = x s, right-anchored x_out = 1 - (1 - x) s (measured:
  place 0.045-0.20 at 21:9 and 0.031-0.133 at 32:9, from 0.047-0.27; speedometer 0.84-0.963 and 0.895-0.975).
  The hint line and the countdown stay with the middle layer. Everything else (telemetry, pause, photo mode,
  pre-race, menus) is the middle layer. So the sides outside the middle 16:9 are free in every kind but the race
  HUD's corners: at 32:9, 0.00 - 0.25 and 0.75 - 1.00 across, except the corner pieces.
- **Fixed in this round:** the race session's extra scene 820217E4 kept "only a HUD drawn" false in every race
  (hud329: the HUD stayed in the middle at 32:9 with wide_hud on; the earlier wtour runs had passed in a race
  where that scene was not drawn yet). It now counts as part of the HUD (src/forza3_ui_scenes.cpp); hud329b: the
  corner pieces at the sides again at 32:9, telemetry / pause / photo mode in the middle.

### Default corner, and where it moves
- **Default: top right.** Free in the menus, title, loading, pre-race, pause and replays. In a race the lap
  block is there: the box goes just under it on the right edge (0.96 right, 0.16 top, room down to 0.55); with
  telemetry up, inside the frame's top right (0.82 right, 0.12 top); in photo mode inside the right scale (0.91
  right, 0.16 top). On wide shapes the same, in output fractions from the rules above (32:9 race with wide_hud: the
  lap block's lower edge, 0.975 right edge; without wide_hud: the free side band, 0.97 right, 0.03 top).
- The Advanced panel (graph and ten values) is ~0.18 wide x 0.36 high at 16:9 at the HUD's text size: it fits in
  every free area above (race right edge 0.16 x 0.39). If a kind's free area is smaller than the box, show Basic
  there.

### Theme (owner: "a small white box with black border and the letters are in black but matches the aesthetic of
the hud elements")
From the HUD's own pieces (c_race1, telemetry, lap block): flat panels with square corners, no rounding, no
shadow; text in capitals for labels and figures in the same face ("LAPS", "PLACE", "race"/"lap" in small lower
case under the time).
- Box: white (#FFFFFF) at ~90 % opacity (the HUD's panels are see-through), square corners, 1 px black border at
  720p (#000000, scales with the picture: 2 px at 1440p, 3 px at 2160p).
- Text: black (#000000). Figures at the race time's size (00:05.479: digits 13 px tall at 720p, 0.018 of the
  picture height, measured on c_race1); labels at the "LAPS" size (capitals 11 px, 0.015) or the small lower-case
  "race" / "lap" size under the time. Basic is one line: "60 FPS".
- Spacing: the lap block's: inner padding ~0.007 of the height (5 px at 720p) left/right and ~0.004 top/bottom,
  rows ~0.022 apart; the box keeps the HUD's outer margin, 0.03 from the top and 0.04 from the side of the 16:9
  picture.
- Graph: a thin black line (1 px at 720p) on the white box, with the 16.7 ms line in the HUD's red (the tach's
  red zone: #F80000 at its brightest, #A81010 shaded, sampled on c_race1) so it reads as Forza's.

### Font (the game's own, never shipped)
- The HUD's text is the game's vector fonts in the player's files: `Media/UI/Fonts.zip` on disc 1 (in the
  install, `<game>/Media/UI/Fonts.zip`). The zip's entries are LZX-compressed (method 21, XMemCompress; the SDK
  has `lzx_decompress`, Forza's tools/zip_lzx_extract.py does the framing). fontmap.xml in the same zip maps the
  names the UI uses to five faces: A, B, D, E ("A_Endurance" / "A_Helvetica" and so on all map to A..E) plus SYM
  (symbols) and the DG1-5 digital gauges' faces (arial, lcd, moire, pf_ronda, quartz).
- Format: `<x>_vector_aa.dt`, a Turn 10 "CAFF 21.11.05.0034" container with a `vfont 12.07.06.0035` header and
  two sections, `.data` (46 KB in d_vector_aa.dt: glyph tables) and `.gpu` (1.9 MB: vertex data). The glyphs are
  ready-made triangle meshes drawn by the game's text shader (anti-aliased edges, hence "_aa"), not outlines.
- Which face the HUD uses is not measured yet (PLACE / LAPS / the figures look like one face; to confirm: log the
  font of the HUD's text draws).
- Loading at run time, two ways: (1) read the face's .dt from the player's Fonts.zip at start (LZX, then the
  .data glyph table and the .gpu meshes), rasterise the needed glyphs (digits, a few letters) into a small atlas
  once, draw from that; (2) at install, write that atlas into the install folder, never into the repo. The
  .data / .gpu layout still has to be read (not done). Fallback: the SDK's plain font when the file is missing or
  unreadable. Other CJK languages use bitmap fonts (Media/UI/Fonts, *_charlist.ini); the overlay only needs
  digits and Latin letters, so face D or A is enough in every language.

## Final check at defaults (2026-12-19 ~21:25, owner's finish list)

final_cold1: one cold run with every setting at its default (no game options but `--fullscreen=false`,
`--audio_volume=0` and the frame log `--debug_log_frame_timing`), an empty shader cache (work\cache_final1),
the test save after_intro1, the Sunset same-spot script (tests/input/wide_e21.txt), both slots, RTX 4090.
- Shader preparation: 487 shaders and 2200 pipelines from the game in 74 ms; **1 pipeline built in play**,
  in the frame of the pre-race shot (as in ver3). That frame is 153 ms, but 123 ms of it is no_commands (the
  game's own work before the shot, 122-154 ms in every run, warm cache too) and its whole submit, the build
  included, 5 ms: **no shader stutter left that a player would see.**
- Frames ([frame cpu] intervals): menus 2255 frames, mean 16.7 ms, 1 over 25 ms (37 ms); race (grid to the
  look-back) 2046 frames, mean 16.7 ms, 1 over 25 ms (38 ms), none over 50 ms; loading 5 over 25 ms, worst
  296 ms (the loading screen's end, the game's own loading work: "What the slow frames are").
- No access violations; the log's 43 errors are the ones every run has (Update: device not found, the empty
  tile resolves). The pictures match the warm run wd_e21_16x9 (only the AI cars differ).
- Slow frames and loading pauses (finish list item 4): no cheap fix found, they stay documented as the game's
  own work (Phase 4, "What the slow frames are": the game's heap lock, a compressor on its main thread, the
  loading screen's end and the pre-race shot).

## Glitch sweep at defaults (2026-12-19 ~22:00, owner's focus 20:40: "not have any graphical glitches")

At 16:9 and 21:9, test save after_intro1, no game options (windowed, muted), RTX 4090:
- **Tracks:** Camino Viejo de Montserrat, New York Circuit, Sunset Peninsula (the same-spot sets above) and
  Amalfi Coast from disc 2 (sw_amalfi, tests/input/sweep_amalfi.txt): chase, bumper, hood, cockpit, look-back,
  rewind, pause. Nothing wrong. FM3 has no rain and no night.
- **Career menus** (sw_menus, sw_menus2; tests/input/sweep_menus2.txt): Season Play (calendar, event), CARS,
  the buy-car flow (manufacturer, car, showroom), PAINT (the paint editor repaints the car), the main menu at
  both shapes. The main menu's background camera passes behind a tree trunk with flowers (m1a): the same at
  both shapes, the game's own camera move.
- **Found: the garage pictures were noise** (MY CARS: the large car picture and the car's tile; sw_menus2
  m2b). The game renders the car, resolves it to 512x256 and 256x128 and reads them back to compress them
  into the profile (ForzaProfile/Thumbnails/Thumbnail_N.xdc, LZX "cxds"); the SDK does not copy resolves
  back by default, so the profile stored whatever the memory held. Measured: repainting and saving the car
  wrote a new picture; with `readback_resolve=full` it shows the red car (gps_full -> gv_full), at defaults
  noise again (gps_default -> gv_default). The resolve log (the SDK's resolve diagnostic now shows the copy
  destination size, `dest=WxH`) has one 512x256 and one 256x128 in the second after "save: yes" and none
  anywhere else in the run (gsl2). Fixed: `readback_resolve_force_size = '32x512,512x256,256x128'`.
  A profile made before the fix keeps its noise pictures until the car is saved again (paint, upgrade);
  the after_intro1 test save is one.

### Menu sweep, the rest (2026-12-20)

One run per main-menu item from the main menu (tests/input/sweep_{upgrade,storefront,leaderboards,profile}.txt,
the intro skipped at 22 s; sw3_*), 16:9, test save after_intro1: UPGRADE (the list, Quick Upgrade's class
choice with its car pictures, the install dialog, cancelled), STOREFRONT and LEADERBOARDS ("cannot connect to
Xbox LIVE", as a console offline), MY PROFILE (statistics, Message Center = the LIVE message, Opponents with
their flags). Nothing wrong; 0 access violations. MY PHOTOS, MY REPLAYS, MY MOVIES (sweep_{photos,replays,
movies}.txt, sw4_*): each says it is empty ("Once you save a photo..."): the test save has none, so their
thumbnails (the risky kind, as the garage's were) are not checked yet: that needs a photo and a replay saved
in a race first.

## Native Linux release (2026-12-20, coordinator's order: as Top Spin 3 NOTES 42)

Built locally only (nothing uploaded or tagged). In WSL Ubuntu 24.04 (/root/forza3, `tools/wsl_sync.sh`),
preset linux-amd64-relwithdebinfo, Clang 20, now `-march=x86-64-v3` (AVX2, as Windows and the manifest).
- `tools/make_release_linux.sh [version]`: one folder (AppRun, forza3.desktop, an original checkered-flag icon
  packaging/forza3-port.png + .DirIcon, recomplauncher.json, README, VERSION, licences, usr/bin: forza3,
  librexruntime / librexgpu-xenos, forza3.toml), `dist/forza3-v0.1.0-linux-x86_64.tar.gz` (26 MB) and
  `dist/forza3-v0.1.0-linux-x86_64.AppImage` (25 MB): a zstd SquashFS of the folder behind the AppImage type-2
  runtime. **Withdrawn 2026-12-20 ~00:45** (coordinator's correction: the owner's OK for the runtime was for Top
  Spin 3 only): the copied runtime and the AppImages made with it are deleted (here and in WSL); the release is
  the tarball, the AppImage waits on the owner (PLAN). The script still makes one if the runtime is put there.
  Needs GLIBC_2.38 at most (all three binaries); RUNPATH $ORIGIN.
- The game folder: game\ (or the Disc 1 .iso) next to the AppImage ($APPIMAGE) or AppRun ($APPDIR), checked
  with the AppImage in a test folder (exit 0, "Setup: disc 1 /tmp/f3rel/game - Ready"); packaging/README.txt says so.
- No portable.txt in it: on Linux without portable.txt the settings (forza3.user.toml) and the logs
  (logs/forza3.log) go with the saves, ~/.local/share/forza3 or RECOMPLAUNCHER_DATA (src/forza3_app.h).
  Windows unchanged.
- Checked in WSL: the folder's AppRun and the AppImage (`--appimage-extract-and-run`) with
  `--forza3_check_setup=true`: exit 0, "Setup: disc 1 ... Ready", logs only in ~/.local/share/forza3/logs
  (the AppImage check was done before it was withdrawn).
  Not run as a game yet (no GPU in WSL): that is the Deck step (deck.lock, after Top Spin 3 and Knights Contract).
- The shader recipe's pipeline records are MSVC's 68 bytes; a Linux build's are 66 (Top Spin 3 NOTES 40, the
  same SDK PipelineDescription, compared): forza3_shader_prep.cpp converts them on non-Windows builds
  (`kLocalPipelineRecordSize`), else a native run would read 0 prepared pipelines.
- Linux code paths: the key caps' font falls back to DejaVu Sans Bold / Liberation Sans Bold / Noto Sans Bold;
  the stall sampler (test tool) is Windows only.
- Manifest: `start.program` forza3.exe, forza3-linux-x86_64.AppImage, AppRun; settings
  `{data}/forza3.user.toml` and logs `{data}/logs` when `{install}/AppRun` exists, else `{install}/...`;
  `system.linux` glibc 2.39, Vulkan 1.1, AVX2. tools/check_manifest.py (Top Spin 3's) passes against the schema.

## RecompLauncher audit 2.1 (2026-12-20, `_shared/RECOMPLAUNCHER-AUDIT.md`)

Closed here: D1 (Linux programs in `start.program`), A5 (AppImage), B6 (`system.linux`), E4 on Linux
(settings and logs in {data}; see "Native Linux release"); I2: `RECOMPLAUNCHER_MODE=bigpicture` starts full
screen unless the command line says otherwise, `RECOMPLAUNCHER_PAD` (playstation / nintendo / xbox) sets the
first prompts while `input_prompts` is auto; G4: under `RECOMPLAUNCHER` an unusable Disc 1 logs why and exits
with code 2 (manifest `exit_codes` "2"), checked: an empty folder as Disc 1 -> exit 2, "Setup: Disc 1 not usable
under RecompLauncher: This folder has no default.xex ..." (rl_exit2c). A configured Disc 1 path that does not
exist still falls back to game\ beside the exe (FindGame, as before).
G1: `saves` = {data}/B13E07DFF9AB6772 (the profile: the SDK's default `user_profile_xuid`, 6.4 MB in a test
save) and {data}/achievements, not all of {data} (that has 3.4 GB of Disc 2 packs in 0000000000000000 and the
utility cache); `folders.saves` still opens {data}.
F1/F2: `config.game_path` = game_data_root; 6 launcher settings in 4 groups, each a PC SETTINGS row with the
game's defaults: Window (fullscreen / fullscreen_mode), Picture shape (aspect_ratio), 30 FPS scenes
(forza3_full_rate_scenes), Keyboard prompts, Controller prompts, Language (user_language); written as flat
keys, as forza3.user.toml is. Schema check: 6 settings, all keys are cvars. Not tried in RecompLauncher itself.
C6/C7: Disc 2 is optional and no longer extracted: `start.args` passes it as `--disc2_path={input:disc2}`
(left out when not picked), read in place as an .iso or a folder; installed packs are skipped on later
starts ("already installed"), so it is read once, not copied twice (3.4 GB).
H1 (`prepare`) not needed: the game prepares its shaders at every start (487+ shaders, 2200 pipelines in under
0.1 s). D4: a start without a usable Disc 1 now ends with exit 2 and a message; the setup window in place
under RecompLauncher is the owner's call.
Open: D4 (see above), C5 (dumps: Redump size + CRC32 of both discs, from the owner or a checked lookup).

## Zero builds on a cold boot (2026-12-20, owner's focus 20:40 point 2)

- The one pipeline final_cold1 built in play (the pre-race shot) was D3D's own depth-pass vertex shader with 7 of
  its 27 words rewritten (see the shader preparation notes, "Corrected 2026-12-20"); now in the recipe.
- Cold runs, every setting at its default, empty caches, test save after_intro1, RTX 4090:
  - cold_e21b, Sunset Peninsula (tests/input/cold_e21.txt = wide_e21.txt plus two early title snaps):
    1832 pipelines created before the title in 423 ms, **0 built in play** (`vulkan_log_new_pipelines`: none),
    mean 16.7 ms, frames over 50 ms only at loads (320 / 173 ms), 0 access violations.
  - cold_e0c, Amalfi Coast from disc 2 (tests/input/cold_e0.txt): **0 built in play**, mean 16.7 ms, frames
    over 50 ms only at the track load (316 ms) and the race load (196 ms), 0 access violations.
- Route note: sweep_amalfi.txt presses START first at 62 s, 40 s after the intro, when the title's attract demo
  may be running; in cold_e0b the press only ended the demo and the route went one screen short (into Season
  Play, Ladera). cold_e0.txt skips the intro at 22 s and moves the rest 34 s earlier.
- final_cold1's `-Cache work\cache_final1` was relative and went to the build folder (the game runs there): it was
  still an empty cache. run_script.ps1 now makes a relative -Cache the project's.

## Title keycap (2026-12-20, owner's screenshot "PRESS [Enter] TO START")

The Enter cap was as wide as the whole 40 px picture and drawn at the button's height, so it touched "PRESS" and
"TO" and sat 2 px high. The game sets the words right against the picture ("PRESS" ends at its column 4, "TO"
starts at 42) and its own A button sat 2 px from "PRESS" and 8 px from "TO", 2 px above the text's centre.
Now (MakeCap): a cap is never wider than the picture less 14% each side, a word's cap is 80% of the button's
height, centred on the text's height, and on the opaque menu pictures 3 px right of the picture's centre (the
gap's centre). tc2_16x9 / tc2_21x9: 5 px on each side, centred on the text; the help bars (Enter / Esc) and the
rewind bar (Enter / R / Esc) keep their room (pc_cap1_16x9 / _21x9). In-race pictures (transparent) unchanged.

## Light round (2026-12-21, coordinator's order: code, reading and builds only; nothing here has been run)

### The unfinished changes left in the tree
- **Old launcher window removed: kept.** The owner's installer order asks for it. The code that went: the SDK `LauncherDialog`
  start window, `launcher`, `forza3_test_sdk_menu_ms`. It left one gap, closed now: on Linux without a playable
  Disc 1 the SDK only wrote to stderr, so the Deck's Game Mode showed nothing. Now a message box says what is
  missing and where it goes, then exit code 2. **Not compiled on Linux yet, not run yet:** `~/forza3-native` with `game/` moved aside, started from
  Game Mode and from a terminal: the box is readable, the exit code is 2; with a disc the game starts as before.
- **Vertex buffers rewritten in place** (vulkan/command_processor.cpp): **dropped**, it had no effect. It cleared only the
  in-sync bits, and IssueDraw then finds the same address and size, sets the bit again and skips the upload. (Copy:
  work/dropped_vertex_insync_bits.patch.) The concern is real, though older than `gpu_skip_unchanged_fetch_constant_writes`: the
  stock check never uploads again while address and size stay the same. Top Spin 3 fixed that (`vulkan_vertex_buffer_skip_same_range`,
  a7732d47) by asking at every draw. Here instead: `vulkan_vertex_buffer_recheck_written` (default **off** = stock). SharedMemory
  counts the CPU's writes to watched memory (`invalidation_generation`) and a slot is looked at again only when that
  count has moved. **Not run yet:** deck_e21 and rts_amalfi's script with it on; the log line `[vertex buffers] N rewritten in
  place` says whether Forza does this at all. No line: leave it off. Lines: compare the snaps and the command thread's
  time (13.1 ms in final3), then decide the default.
- **Storage-image texture loads** (vulkan/texture_cache.cpp): **kept**. It limits the path to tiled textures without a float
  conversion pass (that pass reads the scratch buffer) and takes the scratch buffer only when it is used. Same condition
  as in Top Spin 3 and Knights Contract. No effect at defaults (`vulkan_storage_image_texture_loads` is off). **Not run yet** with it on.

### Frame rate above 60
- **One setting.** `--frame_rate=` display / unlocked / 24 to 240 (SDK, read once at start) sets the four cvars the row
  uses (`video_mode_refresh_rate`, `frame_rate_match_display`, `frame_rate_even`, `frame_rate_unlocked`). Before, `frame_rate`
  wasn't a cvar at all, so `--frame_rate=120` did nothing (pcz120).
- **Row:** Automatic, Match display, the fixed rates to 240 FPS, **Unlocked**. A saved 240 now reads 240 FPS.
- **Unlocked** (`frame_rate_unlocked`; only games that set `game_frame_rate_unlocked` offer it): D3D's own immediate interval
  (0x80000000, which Swap sub_824AEE50 turns into interval 0), so each frame flips when the GPU gets to it. Changing it at the setter keeps D3D's
  CPU and GPU sides in agreement (the fr60a mistake was the swap interrupt alone).
- **What limits it, from the code:** the main loop sub_821F5DE8 waits for the vblank callback's event once a frame (when option
  +1088 is 1 and +2359 is 0). The guest vblank is 240 x 2 = 480 Hz, so at most 480 FPS, and probably 240 in the scenes that wait two
  vblanks. VSync on shows at most the display's rate, whatever the game draws.
- **What is wrong above 60, from the code:** the loop's time step is in whole milliseconds. 16 and 17 ms count as exactly 1/59.94 s
  with the difference carried; every other length is used as it is. So 120 FPS steps 8, 8, 9 ms (up to 8 % off), 240 FPS
  4, 4, 4, 4, 4, 5 (up to 20 %): the speed is right but the motion is uneven though the frames are. `forza3_even_frame_time`
  (default **off**) gives the loop the real frame time, and close to the chosen rate exactly that rate with the
  difference carried, as the game does at 60. At 60 it changes nothing.
- **Not run yet**, PC, sun_compare.txt and speed_check.txt, RTX 4090, `--debug_log_frame_timing=100000 --forza3_log_frame_time=true`:
  1. `--frame_rate=120`, `=144`, `=240`, `=display`, `=unlocked` (VSync off for the last): FPS in menus, pre-race and race;
     no stalls when the row is changed in a race, both ways.
  2. The race clock against real time at 240 and unlocked (spd120 only covers a 240 Hz vblank; 480 Hz has never been run).
  3. At 120 and 144, `--forza3_even_frame_time=true` against false: the `time step` line (mean change should fall from about 0.7 ms at 120 to near 0,
     the two sums equal), race clock 10.0 s per 10 s, and by eye. If all hold, make it the default.
  4. At 60: the `time step` line the same with the switch on and off.

### Uncapped: what it draws and the car's speed (PC, 2026-12-21, RTX 4090, tools/uncapped.ps1, 30 s of a race at Ladera, 1 run each)
- | Run | FPS | Frame median / p99 | Command thread | Race clock per 10 s |
  |---|---|---|---|---|
  | 720p, vblank 480 (g_unl) | 252 | 3.6 / 7.1 ms | 3.84 ms | 10.01 s |
  | 720p, vblank 960 (x4_720_off) | 245 | 3.8 / 7.4 ms | 3.99 ms | **10.09 s** |
  | 720p, vblank 960, vulkan_submit_thread (x4_720_on) | **293** | 3.1 / 6.4 ms | 3.19 ms | 10.08 s |
  | 4K (u_4k_off) | 154 | 6.3 / 9.1 ms | 4.84 ms | 10.00 s |
  | 4K, vulkan_submit_thread (u_4k_on) | 159 | 6.1 / 8.2 ms | 3.78 ms | 10.01 s |
- 720p is held by the command thread; 4K mostly by the GPU. The 480 of u3_720_off_r2 was the main loop's rate, not frames drawn.
- **Tried and wrong: a 960 Hz guest vblank.** No more frames, and the race clock runs 0.9 % fast: the loop counts a step of 0 ms as at
  least 0.1 ms (0x82000B48 = 0.0001), and at 960 Hz about one step in ten is 0 ms.
- The 115 to 127 ms frames in the 4K runs come with the test's own 4K snaps, 16 to 21 ms at 720p.
- **Car speed**, gentle throttle, trigger to the line on the race clock: 22.85 s at 60 (g_60; 22.84 on 17 December at 60 and 120), 23.12 s uncapped
  (g_unl, u_4k_off, u_4k_on: 23.11 to 23.12), 23.07 s at 960 Hz. Full gas: 6.06 s at 60, 5.99 s uncapped.
- **Unlocked updates 360 times a second in a race, 180 in menus** (SDK `game_unlocked_guest_rate` = 180, two vblanks a frame; was 480), with
  steps of whole vblanks (`forza3_even_frame_time`, on above 60 FPS and with Unlocked only). Gentle throttle, trigger to the line
  (tests/input/uncapped.txt; clocks typed in from the snaps, work/crawl.txt):
  | Updates a second | Runs | Mean |
  |---|---|---|
  | 60, the console's (h_60c, h_60c2) | 22.919 / 22.898 | 22.91 s |
  | 120 = 60 FPS as shipped (g_60, h_60r, h_60r2) | 22.846 / 22.855 / 22.859 | 22.85 s |
  | 120, even steps (h_60e, h_60er, h_60er3) | 22.926 / 22.917 / 22.862 | 22.90 s |
  | **360, even steps (h_360_c, h_360r, h_360r2; m_unl: Unlocked as built)** | 22.859 / 22.789 / 22.823 / 22.834 | **22.83 s** |
  | 480, even steps (h_480, h_480r) | 23.025 / 23.001 | 23.01 s |
  | 480, the game's own steps (g_unl, g_240) | 23.117 / 23.111 | 23.11 s |
  360 is 0.03 s from the shipped 60 and 0.08 s (0.4 %) from the console. Even steps at 60 were nearer the console in two runs and the same as shipped
  in the third: not shown to be better, so 60 stays as shipped.
  FPS at 720p: 179 / 233 with 360, 223 / 212 with 480. The runs differ too much for a fine comparison; no sign that 360 costs frames.
- **The hold in menus** (mcap, tests/input/menu_cap.txt, title menu, 720p): 180 FPS held, 360 with `forza3_unlocked_menus`, 179 held again.
- **Why 480 is slower is open.** Guess: the car steps. ceil(step x 359) gives 6 steps of 2.78 ms at the console's 60 and one of 2.78 ms at 360,
  shorter ones at 480. But 120 FPS had the right speed with shorter steps too (17 December), so that isn't the whole of it.
- h_60s (60 FPS, one update a frame, even steps) lost 0.4 % of the race clock: the 16 / 17 ms path drops the carry. Not a shipped combination.
- **4K: `vulkan_storage_image_texture_loads`** (textures drawn by the game are written straight into the image, not through a buffer and a copy;
  acts above 1x only). st4k, tests/input/storage_loads.txt, off / on / off / on in one race, 8 s each: 151 / 210 / 162 / 221 FPS, GPU 6.1 /
  4.5 / 5.9 / 4.3 ms; again (st4k2) 147 / 209 / 164 / 219. Paused at 3840 x 2160 (the game goes on drawing the whole scene, 1834 draws a
  frame): 160 FPS off, 214 on, 0 pixels differ. **On since 2026-12-22** (config/forza3.runtime.toml). Only measured on the RTX 4090.
  Still copied: depth (load shader 35, no variant), textures with mip levels.
- **4K, submission thread off / on, 2 runs each without snaps:** 160.8, 154.7 / 159.9, 160.4 FPS; frames over 18 ms 5, 13 / 11, 7; worst 22.9,
  29.7 / 68.2, 26.8 ms. No gain at 4K, and the long frames come both ways.
- **The game's updates run twice a frame:** with forza3_full_rate_scenes a race wakes the main loop at every vblank, two a frame: 120 updates a
  second at 60 FPS, steps of 8 and 9 ms instead of 1/59.94 s. That stays:
- **Tried and wrong: one update a frame** (`forza3_single_update`, off). Deck, native, deck_e21, 2026-12-21 19:29-20:12:
  | Updates a frame | FPS | Frames over 18 ms | p99 | Power (draws a frame) |
  |---|---|---|---|---|
  | two (su_off1, su_off2) | 59.6 / 59.6 | 50 / 53 of 2748 | 19.0 / 18.6 ms | 11.1 W (1791) / 12.5 W (2260) |
  | one (su_on1, su_on2) | **57.6 / 57.6** | 124 / 130 | **34.1 / 34.2 ms** | 11.4 W (1808) / 10.8 W (1962) |
  The step becomes the console's 1/59.94 s, but more than twice as many frames come late, and by a whole frame; no clear saving. Likely (not
  shown): an update that misses its vblank waits for the second one after it; with two wakes the next is 8 ms away.

### Game speed below 60: no slowdown down to 5 FPS (read from the code)
- Main loop sub_821F5DE8: the step is the real time since the last frame (over 4 s counts as 16 ms).
- Game update sub_821F0D98: step x time scale, limited to **0.2 s**.
- `CPhysicsWorld` (vtable 0x820A375C +60, sub_822163A8): limited to 0.2 s, then ceil(step x 50) equal steps, so none is longer
  than 20 ms and together they are the whole frame. Each car (sub_82203020) again takes ceil(step x 359) steps (0x82C777C0 = 359).
- So a 20 ms frame is 1 world step of 8 car steps, 33 ms 2 of 6, 40 ms 2 of 8, 50 ms 3 of 6; at 60 it is 1 of 6. A slow frame costs more
  physics time but **the game doesn't slow down**; only frames over 200 ms lose time. A PC or Deck that drops to 40 FPS shows
  fewer frames at the right speed.
- Above 60 the car steps change with the frame (120: 3 or 4 a frame, 360 to 480 a second; 240: 2, 480 a second), so handling may differ in tiny ways and physics
  costs somewhat more.
- Tried and wrong: 1/360 in the image is the screen's half height and angles, not a physics step.
- **Not run yet:** speed_check.txt with `--frame_rate=30` and `=24`: the race clock should move 10.0 s per 10 s. (These set the guest vblank;
  real GPU-bound frames of 25 to 40 ms: internal resolution 4x on the RTX 4090, same check.)

### Deck power: the GPU wait
- **`forza3_fence_wait_pause_us`: 100 on Linux now, -1 (stock spin) on Windows.** Deck, native, deck_e21, race of 46 s, shipped
  defaults otherwise (2026-12-21 17:30-17:55, alone on the Deck, power = mean of a reading every 0.5 s, snaps checked):
  | Wait | FPS | Seconds at 60 | Power | Frame p99 | Frames over 18 ms |
  |---|---|---|---|---|---|
  | stock spin (spin3, spin4) | 59.7 / 59.6 | 98 / 96 % | **13.5 / 13.6 W** | 18.0 / 18.8 ms | 28 / 39 of 2750 |
  | 100 us (s100_3, s100_4) | 59.6 / 59.7 | 96 / 98 % | **11.0 / 11.2 W** | 19.1 / 18.5 ms | 57 / 41 |
  | 150 us (s150_3, s150_4) | 59.6 / 59.8 | 93 / 100 % | 11.3 / 11.6 W | 18.3 / 17.9 ms | 29 / 26 |
  The render thread goes from 110 % of a core to about 43 %. 150 us saves no more. Yield (0) saves nothing (yield2: 14.1 W, the thread
  still at 109 %). The first pairs don't settle anything: 14.1 / 13.6 W stock (spin1, spin2), 13.6 / 12.1 W at 100 us (s100_1, s100_2), so
  s100_1 is no better than spin2. Whole-watt readings every 4 s, and s100_1 (race 17:07:57-17:08:43) ran soon after Odyssey's builds.
- **100 us stays, not 150** (two more pairs, 17:56-18:11, alone on the Deck). Averaged power, 4 runs each: 100 us 11.0 / 11.2 / 11.2 / 11.0 W (mean 11.1),
  150 us 11.3 / 11.6 / 11.4 / 11.5 W (mean 11.4). Late frames per run of about 2750, all clean runs:
  | Wait | Over 18 ms | Mean | Over 20 ms, mean |
  |---|---|---|---|
  | stock | 63 / 44 / 28 / 39 | 44 | 18 |
  | 100 us | 22 / 48 / 57 / 41 / 59 / 19 | 41 | 11 |
  | 150 us | 29 / 26 / 36 / 48 | 35 | 12 |
  Runs of one setting differ by up to three times (19-59 at 100 us; the grid of cars changes from run to run), so the difference between the means
  shows nothing; in the two new pairs alone it is 39 at 100 us and 42 at 150. Neither is worse than stock.
- Thrown out: yield1, s150_1, s150_2. Mario Odyssey's game ran on the Deck during all three (run times from that session: 17:04:41-17:05:42,
  17:10:44-17:11:50, 17:12:00-17:17:59; the last ran out of graphics memory and hung the driver). tools/deck/remote_run.sh now waits while anything else runs there and prints OVERLAP
  when something starts during a run; monitor.sh averages the power.
- fp1's "no change" at 50 us was one pair with one whole-watt reading every 4 s.
- Windows stays at -1: a short sleep there takes about 0.5 ms (Top Spin 3's slowdown on the RTX 4090).
- **Not run yet:** the default itself (a new Linux package without the switch on the command line), and a cold first boot with it.

### Submission thread (SDK 613f693b, `vulkan_submit_thread`; on since 2026-12-22)
- Recording the Vulkan command buffer and vkQueueSubmit move from the command thread to "GPU Submit". Deck, native, deck_e21, 2026-12-21 18:21-19:30:
  | Race | FPS | Command thread | Power | Frames over 18 ms | p99 |
  |---|---|---|---|---|---|
  | off (sub_def1-3) | 59.7 / 59.6 / 59.6 | 14.0 / 13.7 / 13.8 ms | 11.2 / 10.9 / 11.0 W | 19 / 52 / 60 | 17.8 / 19.3 / 19.1 ms |
  | on (sub_on1-3) | 59.8 / 59.8 / 59.7 | 12.9 / 12.2 / 12.3 ms | 11.1 / 10.3 / 10.3 W | 10 / 13 / 25 | 17.7 / 17.8 / 17.9 ms |
  | cold, off (sub_cold_def) | 59.6 | 13.9 ms | 10.6 W | 42 | 19.1 ms |
  | cold, on (sub_cold_on) | 59.7 | 12.3 ms | 9.7 W | 36 | 18.6 ms |
- Pictures: menus the same but for up to 0.7 % of the pixels in the animated ones (as between two runs with it off); race and
  cold boot by eye: no fault. The same warnings in the log. Cold: 0 pipelines built in the race, both ways.
  Career tour, off / on (cars2, cars3, 29 pictures): 10 pixel-identical, the others the same picture at another moment of a fade, the
  turntable or scrolling text. Both ended normally.
- Windows, 4K: no gain without the texture switch. With it on, off / on / off / on in one race: 119 / 195 / 194 / 210 (sw4k) and 162 / 219 / 193 /
  145 FPS (sw4k2): what is in view moves the number more than the switch does.
- **Windows, 4K, the same picture every frame** (sp4k, tests/input/submit_paused.txt, 3140 draws a frame, texture switch on), off / on four times over:
  125 / 153, 120 / 136, 111 / 143, 116 / 150 FPS: +23 % on average, p99 shorter in every pair. So "no gain at 4K" above was the test's fault. At 720p (sp720):
  159 / 183, 158 / 181, 154 / 187, 147 / 181 FPS: +19 %, p99 shorter in every pair.
  Pictures, off / on (mouse_e, mouse_f: title to the race start, 26 pictures): the same but for the moment of a fade or a camera move, by eye.
- Both cold runs missed the script's title presses and raced at Ladera instead of Sunset Peninsula: compare them with each other only.
- **Not run yet:** Windows; a race with split screen; a settings change that rebuilds the GPU context while it is on.
- These runs also confirm the fence pause's default without the switch on the command line, warm and cold.

### Linux: career -> CARS -> MY CARS ended the game (fixed 2026-12-22)
- mlc_on, mlc_off and cars1 (Deck, tests/input/deck_menu_sweep.txt) all stopped there with exit 134; cars2 with the fix went through (exit 0, 29 of
  29 pictures). `vulkan_submit_thread` had nothing to do with it.
- MY CARS starts workers that switch fibers (sub_82AB6998 -> SwitchToFiber). A thread object that had ended was destroyed on such a worker, and
  `Fiber::Destroy` cleared the worker's own current fiber: its next switch saved to address 0x80. SDK src/core/fiber_posix.cpp, SDK-FIXES.
- Found by the SDK's new fault report on stderr (seh_posix.cpp) and `addr2line -f -e forza3 <offset>`. "SEH exception caught in sub_8252FF20" alone is
  a thread's normal end.

### Pause menu hooks (forza3_pause_menu, off; src/forza3_pause.cpp)
- The game's screen 95 stays open under ours. Tested without a menu: `forza3_debug_pause_rows` = 5,2,0 opens nothing and chooses those items, 3 s after
  each opening (tests/input/deck_pause_hooks.txt, Deck). pause1 and pause2: the HUD page, RESTART with its question answered NO, RESUME, opening
  again with REWIND in the list, and switching back to the stock menu in the same race all work.
- **Tried and wrong: leaving out sub_826FF8B0 to hide a scene** (pause1). It is the scene's refresh, not its drawing: the menu stayed on screen and
  its standings were empty.
- **Hiding a scene** (pause2): its presentation (scene +8, vtable 0x8209FA90) has two flags the manager sets when it closes a scene, byte 876 (vtable +88) and
  877 (+96). Each alone hides it from the first picture (0.25 s) on; 877 also stops its updates, so 876 is used. The race's HUD and hint line go the
  same way and come back after RESUME.
- Not tried: PHOTO MODE, REWIND, QUIT RACE and QUIT through the hooks, split screen (keeps its own), and a real menu on top.

### Our pause menu
`forza3_pause_menu` (**off**): the SDK's shared pause menu (rex/ui/overlay/pause_menu.h) in Forza's style on the game's own pause screen, which stays open and
hidden under it. forza3_pause.cpp = the game's side, forza3_pause_menu.cpp = the rows, MakePausePcSettings (forza3_pc_settings.cpp) = PC SETTINGS in it.
- The rows are the ones the game's screen adds. Their texts: **wrong until the fix below is built**, always English (dplang1, German: the game asks "NEU STARTEN",
  our row says RESTART). The rows hold a place in the string table (text class 0x82107660), not letters (0x82107624), and the hook read only the
  second kind, falling back to a built-in English list without a word in the log. Both kinds give their characters by vtable +20. The fix is written, NOT BUILT
  (2026-12-22, the PC is reserved until 14:30). The menu's font has U+0020-00FF only, so Polish, Russian, Japanese, Korean and Chinese rows stay English; our own
  words are English everywhere.
- RESTART and QUIT RACE ask the game's own questions (they offer REWIND too); QUIT asks in ours. After a page of the game's the menu comes back on the row it was
  left on. The game builds its screen anew then, so "the race ran in between" tells a new pause from that, not the building.
- While it is up the keyboard layer presses nothing (PauseMenuUp in forza3_keys.cpp): the menu reads keys, mouse and controllers from the window.
- **Run** (2026-12-22): Deck 1920 x 1080 output (dpm1, dpm3) and PC 2560 x 1440 (pm1), virtual controller: every row, all seven settings pages, Discard not
  pressed (B, cancel, was), Apply (volume 90 in the settings file), QUIT with No, photo mode and back, REWIND, QUIT RACE to the post-race screen. 30 frames in a
  row at the opening: none of the game's menu.
- QUIT with Yes ends the program (dplang1, dpwide1, dptall1) and leaves the save intact: only PlayerDatabase's head (its first 1.9 KB) differs from before,
  as after a run ended another way (dpcost2), and a start from that save went into a race (dquitsave1). 21:9 and 16:10 pictures on a 16:9 screen: the menu covers the whole screen, the game keeps its bars.
- Cost while paused, Deck, both menus in turn in one start (dpcost2, tests/input/pause_cost.txt, tools/deck/phase_stats.py): 59.9 FPS with both; command thread
  13.7 and 14.5 ms with ours, 15.8 and 15.7 with the game's; APU 9.7 and 11.8 W against 12.4 and 12.4. One run: no extra cost, not proof of a saving.
- **AUDIO** (daudio1, daudio1b, Deck, tests/input/pause_audio.txt): the game's page opens, a moved slider brings its "unsaved changes" question on B, NO brings ours
  back on AUDIO, a second visit too, and the race goes on after RESUME.
- **Not run yet:** mouse and keyboard on it (pmouse1 queued), the language fix, split screen, a real wide screen.
- `set aspect_ratio` in a script changes nothing by itself (the settings page applies it); give it as a start flag.
- **Standings** (written 2026-12-22, compiles since 2026-12-23, NOT RUN; all by reading): a table in the shared menu (`PauseMenuTable`), shown while the focused row has no page of
  its own, the row's note as one line below. Columns as the game's: place, driver, class (its badge's letter and colour, with the performance index), car, best
  lap, total; the player's line marked. From the game's own data (ReadPauseStandings, forza3_menu.cpp):
  - The screen's list (+14C, COMPONENT_STANDING_LIST) has its data source at +150: a vector at +2C / +30 of one `CPrePostCarListDataItem` (82034448) per car.
    sub_8245A530 fills an item from the race, as the list's rows make it do (sub_82437380): holders of texts at +4 place, +8 driver, +C car, +10 best lap, +14 total;
    +18 performance index (float; shown number = sub_827BC9F0(*82C78A80, index)), +1C class, +29 the player, +2A which of the race's cars. The place as a
    number: the car's byte +6C (sub_823023C0).
  - Titles from the string tables: PauseMenu 21629, 54778, 155; CarFlow 56392; Main 59849; InGame 11410. English where the menu's font lacks the letters.
  - The rows stay in the race's own order (sub_822FD9C0). That is by place, except in drag and point-to-point races (RibbonConfiguration 2 and 3: 70 career races):
    there the cars go in pairs, and a place counts within its pair (1, 2, 1, 2 ...). Sorting by place would mix the pairs.
  - The fifth column is "best lap", or "% complete" (PauseMenu 60635) where the start isn't the finish: sub_8290E9D0 on the player's track (sub_823B2E20 picks).
  - A total can be a word (InGame 27199 DNF, 4107 Eliminated: sub_822FEDB0); English where the font lacks its letters.
  - A race that can't be paused (session +0D clear: a network game) keeps the game's own pause screen: its list goes on changing. By reading.
  - Race mode 5 has no list on the game's screen (it sends HIDELIST, sub_823B3558), so ours has none there either.
  - **Tried and wrong:** the leaderboards' classes (CScoreboardDataItem, CScoreboardListItemCtrl) are not the pause screen's.
- **Split screen keeps the game's own menu**, by reading: our hook sub_823B26A0 stands in CPauseMenu's table only, and only that scene (82027F64) is hidden.

**Not built** in this file = on the local branch `wip-pause`, not on main. Since 2026-12-23 all of it compiles on Windows; none of it has run.

### Review of the unrun code (2026-12-23)
Four independent readers and a second one against each: 26 findings, 23 confirmed in the code, 3 plausible, 0 refuted, before the first run. What to learn from them:
- **A question's click could fail open.** "Is a question up?" went by the age of a note (150 ms), so a click made during a stall found "no question, no list" and pressed
  A = YES. Now: what the last finished frame ended with, until another frame ends; prompts and flag published together, only the front box (the last in the
  manager's list, sub_82702DD8 appends); after a prompt's click the next 400 ms of clicks are ignored (a double click hit the next screen).
- **A click that waited for the focus could stay armed** and pick an item later, without a click, or press A on another one when it gave up. One function drops it now.
- **Addresses are used again:** help bars were remembered by scene address and never forgotten. Now only for question boxes, with the scene's class. The six upload
  classes (WMV, layer group, livery, photo, replay, tuning) never fetch a help bar: no prompts to click, a click on them does nothing.
- A prompt starts at its left marker (+FC), not at the control's point; whether that is 0 can't be read. mmsg compares with the picture (266, 361, 482).
- M stays the player's own key where they bound it to Y, BACK, a trigger, a stick press or the camera.
- In the shared table numbers were cut before names (1024 x 768: "5..." for 532). Now gaps, then the whole table smaller, then names only (`PauseMenuTable::may_cut`).
- **Tests that could not fail:** "the game ended" as proof of YES (a wrong YES ends it too), a waitset 1.5 s after the game was gone, the player always in row 4. The runs
  are judged by tools/hidden_runs.py now, from the order of the clicks and the reasons in the log; planted mistakes are seen (8 of 8).
- run_script.ps1 took the last run's log when a game didn't start, and never gave its exit code. Both fixed.
- **A second look at the fixes themselves found 11 more** (9 confirmed, 2 plausible), so look at fixes too:
  - The photo fix counted calls of sub_822BA3F0 as frames. It is called once per stage (r4 = 1 to 5; 5 takes the request, 2 saves), so the copying would have ended
    before the save, with "done" in the log. It now ends with the save (sub_822B4798), and the run asks the log for the front buffer's own copy.
  - A double click on the race's QUIT: the row's end lies under the question's YES (rows 34 high from y 200, the eighth 438-472; YES 430-466). A question now takes no
    clicks in its first half second and six frames, counted from the moment its scene is made (sub_82702DD8). Run mdbl.
  - The scenes' frame ends with the manager's walk (sub_82701DE8, one manager, one caller); a scene closes in sub_827039D0. A list is gone after 150 ms AND two walks.
  - The list is noted before the game acts on a frame's input: what a d-pad press did shows in the second note after it. The mouse waits for that now.
  - START in the menus is M, or N where M is needed for something else.
- The menu's checks opened a Windows error box on the owner's desktop (a debug build's failed assertion). They can't any more (main.cpp), and run on a desktop that isn't shown
  (work/run_pausetest.sh). What it had found: PlaceRows asked std::clamp for a range from 1 to 0 with an empty list; without effect for players, fixed.
- Left open: the size of the table's letters on the Deck (12.8 pixels for capitals, less with long names) wants a look at its screen.

### Photos (read 2026-12-23, NOT RUN)
- To save a photo the render thread reads the front buffer with the CPU (sub_822B4798: lock, swap red and blue in place, JPG), at the end of the frame after the request
  (sub_822B2850 sets +ABE; sub_822BA3F0 takes it). The SDK leaves resolves on the GPU, so the photo would be old memory. forza3_photo.cpp copies every resolve
  up to the front buffer's size until the save is done (`forza3_photo_readback`, on). 1280x720 in the size list would do it in every frame.
- Two thumbnails with sizes of their own: 416x234 (sub_822B4798) and 224x126 (save popup, sub_823C6DC0), now in `readback_resolve_force_size`.
- `readback_resolve_force_size` compares the destination's pitch x height (RB_COPY_DEST_PITCH) exactly, in the console's pixels at any resolution; Vulkan only; a
  picture resolved in bands counts with the height that is left.
- Fine already: the car's pictures and the design's (the same one), the vinyl group's thumbnail (256x128). Replays have no thumbnail.
- **Maybe wrong, to see in run pcar:** the paint of a race car is drawn at 1024 wide, read back and compressed by the CPU (sub_82760760 -> sub_82298538); that size isn't in the list.
- Known and left: the movie export (WMV) reads the front buffer for every frame; photo mode's focus reads one depth pixel (sub_822B44B8).

### Saving a paint design (open)
PAINT > PAINT CAR > START: "save to current car" / "save to design catalog" (dsgn2, Deck, controller). In the catalog A on "new file..." shows nothing in `snap`
and no file comes of it; each A logs a failed open of `LivCatalog:\1213\`. Probably the game asks for a name (XamShowKeyboardUI) and the SDK's dialog is up:
`snap` takes the game's picture only, and the dialog's code reads keyboard and mouse, no controller. Not confirmed: designs_name.txt takes whole-screen
pictures (written, not run). MY DESIGNS says "No save files found." until then.

### Quick way into a race (tests)
tests/input/quick_race.txt: in the race 48 s after the start on the Deck (dpm2, dpm3), 123 s with fixed times. Each press waits for its screen: SDK script commands
`waitset` / `pressuntilset` on `forza3_debug_scene` (the scenes on screen, set only while an input script runs), and `require forza3_debug_race_frames 60` ends
a run that isn't in a race with exit code 3. Same menus as a player's, nothing skipped; the first car and track. 17 s of the 48 are the start movies, 13 the track.

### Pause menu map
**In.** `CHud` input (sub_823650C0, vtable 8201BC44 +36) and `CTelemetryHud` (sub_823F4C38) open screen **95** through the menu manager
(sub_827017E8, vtable +64) on START, or when the session is already paused. `CPauseMenu` (82027F64) pauses as it is set up
(sub_823B3558): sub_82277120(session, 0), session = sub_8232E0D0(*0x82C2111C). Session +12 = paused, +13 = may be paused; both set: the world isn't stepped.

**Out.** START or B in the menu (sub_823B26A0, actions 72 and 67) and RESUME: sub_82277120(session, 1), sub_82276090(session), then manager vtable +56 (close the
screen).

**Rows** (built by sub_823B29D0 into the list at +328; chosen: sub_823B4848, kind 2). Names of 0 and 2 to 7 from the race's own order on screen:
| Item | Row | What it calls | Shown |
|---|---|---|---|
| 0 | RESUME | as above | always |
| 1 | tuning (never seen on screen) | screen 168, or a question first (popup 11) | modes 17 and 18 only |
| 2 | RESTART | sub_823B3F78: the game's question, with REWIND as an answer | not in mode 14 |
| 3 | PHOTO MODE | screen 97 | not in mode 14, and by sub_82362F00 |
| 4 | AUDIO | screen 13 | unless option +1040 |
| 5 | HUD | screen 46 | unless option +1040 |
| 6 | REWIND | screen 86 | when a rewind is possible (sub_822F30F0) |
| 7 | QUIT RACE | sub_823B43E8: the game's question, with REWIND as an answer | always |
| 9, 8 | PC SETTINGS, QUIT | ours (forza3_menu.cpp): screen 127, our question | always |

Mode = first word of sub_82362B90's object (*0x82C37720 + 16). Modes 14, 17 and 18 have not been matched to names.

**By kind of race.** Race and free play use the same screen 95; only the mode decides the rows. Split screen has its own, `CPauseSplitscreen`
(82028104; items 0, 2, 4 = HUD screen 46, 6 = quit; same pause call), without PC SETTINGS or QUIT today. In a network game session +13 comes from the network
component (sub_822E1F28), so START probably opens the menu while the race goes on: inferred, not seen.

**For a menu of our own.** Keep the game's screen 95 open under it and send its rows' events (kind 2), so pausing, the questions, photo mode and
rewind stay the game's. To hide while it is up: the list (+328), the title (+340), the players' list (+332), the help bar, and the HUD
pieces that stay behind. The game's own questions and screens 13, 46, 86, 97, 168 must still show, and ours must come back when they close.
**Still to see in a run** (`--forza3_debug_log_scenes=true`): which scenes are up in free play and split screen, and the mode numbers.

## Test loop

- `tools/iterate.ps1 [-RunSeconds N] [-SkipCodegen] [-SkipBuild]`: codegen, build, copy DLLs + config, junction
  `game`, run, print the log tail. Stops only the process it started.
- `tools/run_script.ps1 -Script tests\input\<x>.txt [-Name n] [-Save work\saves\<folder>]`: launches with
  `--input_script`, a fresh user-data folder `work/userdata/<n>`, `snap` frames to `work/snaps/<n>/`, log to
  `work/runs/<n>.log`. Waits for and, on a time-out, stops only the process it started (by id).
- Scripts in `tests/input/`: boot.txt (no input, 75 s), boot_start.txt, boot_title.txt, first_run.txt,
  race_quick.txt (fresh profile to the first race, 135 s), rd_race.txt (RenderDoc race frame), showroom_burst.txt,
  race_clearcache / race_cleartex / race_clearmem / race_comparemem (`debug_clear_gpu_caches` 1/2/3/4 mid-race).
- Don't pipe `run_script.ps1` into `Select-Object -First N`: it stops the script early (no log copy, BMP snaps).
  Wait for `forza3` to exit before the next run.
- GPUs here: `vulkan_device=0` RTX 4090 (default), `vulkan_device=1` AMD Radeon 780M iGPU.
  **Owner's rule from 2026-12-19: no more runs on the 780M** (it strains the small GPU). Every game run, shader
  build, tour and measurement uses the RTX 4090; `run_script.ps1` refuses `--vulkan_device` other than 0 and prints
  the log's Vulkan device after each run. The AMD results above (road stripes, cost on the iGPU) are from before the
  rule; don't repeat them there. RenderDoc: leave `RD_GPU` unset or NVIDIA.
- RenderDoc scripts in `tools/rd/` (run with `qrenderdoc --python`, input in RD_* variables): summary, stages,
  inputs, drawstate, drawio, pixhist (RD_N), texinfo, savetex (RD_EVENT list, RD_PIX), drawlist, repro (replay
  twice, compare), mips, depthstate, debugpix. `RD_GPU=AMD|NVIDIA` picks the replay GPU.
- Identity tools: `tools/xex_info.py <xex>`, `tools/stfs_info.py <package>`.

## Tried and wrong

- 16:10 loading screen strip at row 256: issuing the squeezed 2D draws in every tile (a draw packet whose
  predicated-tiling bin check failed let through to IssueDraw, kept only for ui_squeeze_vs shaders): no
  change, rows 256-265 still empty (wd_e0h_16x10). The geometry was clipped, not skipped (fixed by squeezing
  in the NDC transform, "16:10"). Taken out.

- Race slow frames: spinning on a busy critical section before the kernel wait (SDK `kernel_cs_min_spin` 4000,
  cs1a-cs2b, both slots): no clear difference over two pairs (stock 4 frames over 25 ms, spin 3). Taken out.

- Stall sampler at normal priority (hz13 / hz14): its own thread went unscheduled in a slow frame and made it look
  as if the whole process stopped. It runs time-critical now.

- `--debug_log_frame_timing=true` logs nothing (it is a frame count: 20000 for a whole perf_race run), and
  `--cache_root=` with an unquoted path with spaces breaks the run's arguments: run_script.ps1 already passes
  work\cache (hz1, hz2 were wasted).

- Wide cockpit detection by the camera: the 3D camera's field of view is 53 in chase and cockpit alike, and
  its rectangle (sub_8284DD20) changes with every view change, not with the cockpit (wd_e0_32x9 cam log). The
  driver's hands' shaders are what tells it.

- Keyboard layer: "driving" = CHud is the only scene drawn: never true in a race (scene 820217E4 is drawn with it,
  keys1-keys3: W pressed the d-pad in the race). Driving = CHud or telemetry with only 820217E4 beside it.
- Keyboard layer: Return = A at the intro movie: the movie skips on START only, so every later key was one screen
  off (keys1, keys2). And the press that skipped the movie turned into an A as the title appeared (keys4): keys
  keep their first button now.

- Road streaks: `readback_resolve=full` - fixes the strips but stalls on every resolve (bake 0.4 -> 3.7 s, the
  drive scripts drift). `readback_resolve_force_length=65536` - no effect: in the SDK that path sets
  `force_scaled_resolve_sync_only` and its flag is missing from `should_copy`, so it waits for the GPU but never
  copies (vulkan/command_processor.cpp, IssueCopy_ReadbackResolvePath). Left as is; `readback_resolve_force_size`
  is used instead.
- Measuring: a guest stack walk (back chain, LR at sp-8) in hooks on `sub_8250D7A0`/`sub_8250DC98`/`sub_824AE568`
  crashed a game thread (read past a stack top, striphdr1/2). Walk stacks only with a committed-memory check.

- Wide pictures: the HUD to the sides for every draw (`ui_wide_hud` always on, uw21b): the calendar and pause
  menu fell apart, and "PLACE" split from its number. Now only while the game draws nothing but a HUD scene
  (CHud / CReplayHud; src/forza3_ui_scenes.cpp), placed per glyph run.
- Wide pictures: the text shader's c15 for its position (uw21b): left over from another element, unreliable;
  the glyph vertices' own extents are used.

- Sun shadow "90 deg off" (a component swap in the sun direction): wrong - the direction is the track's own
  ShadowLightDirection, loaded as-is (see "Missing sun shadow on the road").
- Road streaks: zero-filling pages on commit (NT semantics; `zero_on_commit`, patch kept in
  work/patches/zero_on_commit.diff) - still streaky in 2 of 3 runs (zero1, zero2): the strips come from the
  game's own pool, not a kernel allocation. Reverted.
- Road streaks: clearing every new D3D XMemAlloc block (AllocatorId 128/129; hook kept in
  work/patches/zero_new_d3d_allocs_hook.cpp) - still 126-131 of 126-131 strips stale in zt4-zt6: the strips
  are not XMemAlloc allocations. Removed.
- Road streaks: clearing all GPU caches on the grid - still streaky (the guest data itself is old).
- `async_shader_compilation=false`, `readback_resolve=fast|full`, `readback_memexport=true`,
  `render_target_path_vulkan=fsi`: none fixes the dark 3D (fsi removes the speckles only).
- NVIDIA paint corruption, no change: 7e3 output clamp, `snorm16_render_target_full_range=false`,
  `native_2x_msaa=false`, hiding the previous-frame scene texture from the paint draws (it is not feedback),
  keeping colour in Function variables with one final store (reverted), `depth_float24_convert_in_pixel_shader`
  (D3D12-only, so that run was a default run - it showed the corruption varies per run).
- AMD road stripes, no change (before the real fix): `snorm16_render_target_full_range=false`,
  `vulkan_sparse_shared_memory=false`, `vulkan_storage_image_texture_loads=true`, ALWAYS instead of NOT_EQUAL for
  depth transfers with stencil export (reverted), turning off VK_EXT_shader_stencil_export (reverted). Single
  runs looked clean several times: the stripes are random per run, so one run proves nothing - use 3+.
- RenderDoc: captures made on the AMD iGPU lose the device on replay about half the time, can't read back MSAA
  images on AMD and won't open on NVIDIA. `tools/rd/rdrun.sh` retries; `RD_GPU=AMD` picks the replay GPU.

## Steam Deck, native build (2026-12-20, ~01:00-01:50, deck.lock)

Deck: SteamOS 3.9.8, TDP and settings untouched. Packages: dist/forza3-deck (Proton, Windows build) and
dist/forza3-deck-linux (native) with tools/deck; game/ (6.8 GB), the Disc 2 packs installed on the PC (work/dlc,
3.4 GB, as `dlc_content_root` in both packages' forza3.toml on the Deck only) and work/saves/after_intro1.
Route: tests/input/deck_e21.txt (cold_e21.txt to the Sunset race, intro skipped, 34 s earlier).
- **dk_cold1 crashed at 13 s** (SIGSEGV in the prompts thread, HoldsAny): it read all physical memory; on Linux
  unallocated / freed pages are PROT_NONE. Fixed (e4ec07d): only pages the physical heap says are readable
  (window refreshed every 16 MB). Windows title cap pixel-identical after it (tc3_16x9 vs tc2_16x9).
- dk_cold2 reached no race: no Disc 2 content on the Deck ("INSERT DISC 2"), and the 62 s START hit the attract demo.
- **dk_cold3, cold** (new cache, MESA_SHADER_CACHE_DISABLE): **0 pipelines built in play**, menus 58.1 FPS (worst
  640 ms = loads), race 56.3 FPS, p99 27 ms, worst 59 ms, APU 14.4 W.
- **Proton (A) vs native (B), warm, race (46 s from the start lights)**, FPS / APU W:
  warm-ups Proton 52.8 / 14.2, native 55.3 / 14.2; A1 49.8 / 14.5, B1 51.4 / 14.1, A2 51.1 / 13.5, B2 54.7 / 14.5,
  B3 54.7 / 14.2. Mean A 50.5, B 53.6: native ~+3 FPS at the same power; menus Proton 56.9 FPS p99 40 ms, native
  58.1 p99 20 ms. 0 builds in play in every run. Neither holds 60 in the race: GPU 550-850 MHz of 1600 with the
  CPU at ~3.2 GHz, so likely CPU-bound (not looked into). tools/deck/ab_proton_native.sh = the batch.
  The Proton package needs runs/ before remote_run.sh (first batch lost its A runs); a Proton unit lingers minutes
  after quit (wineserver), so its log can arrive after remote_run.sh gives up.
- **Launcher-style test** (tools/deck/launcher_test_linux.sh, from Top Spin 3) of forza3-v0.1.0-linux-x86_64.tar.gz:
  pass, nothing written outside {install}/recompdata (logs, cache, profile, forza3.user.toml there). Needed the
  log fix in cfafb97 (scripted runs logged next to the binary). Run 1 stops at the game's own "install Disc 2?"
  (fresh profile, no Disc 2), as a console.
- **Why the race holds ~54 FPS on the Deck (2026-12-20 ~02:00-02:40):** the SDK's **GPU command thread** is the
  bottleneck, not the GPU and not the game's own threads.
  - Thread monitor (dkab_b2, race): GPU Commands ~100-110 % of a core, the game's render thread ~108 %, the rest
    under 52 %. gpu_busy_percent 99-100 % but at 266-1271 MHz (mean ~800 of 1600), APU 14-16 W.
  - Frame log (dkab_b2, 2521 race frames): interval 18.3 ms mean; the command thread's own CPU time 16.8 ms
    mean (p90 22.5 ms) against a 16.7 ms budget; it waits on the GPU fence 0 ms and on the game (wait_reg_mem)
    1.1 ms. 1764 draws a frame (p90 2605), submit 2.5 ms.
  - Stacks (dks1: eu-stack, 40 samples in the race; perf is off for users on SteamOS, so the game now has
    FORZA3_ALLOW_PTRACE=1, as FIFA Street 3, src/forza3_stall_sampler.cpp; tools/deck/stacksample.sh):
    command thread running in 37 of 39: IssueDraw 16 (bindings, texture binding / loads), register writes
    ~13 (ExecutePacketType0 -> CommandProcessor::WriteRegister / VulkanCommandProcessor::WriteRegister: the game's
    PM4 register sets, one value at a time), the rest packet parsing. The render thread (XThreadDEFFE6C0) runs in
    39 of 39, **31 of them in the D3D fence spin (sub_824AAA68 / sub_824B4F78)**: it waits for the command thread
    to write the fence back, spinning (power the GPU's clock then lacks under the APU limit).
  - Also seen: SDK debug hooks from another game in the draw path (TextureCache::DebugIsTeamProfileBackgroundTexture,
    VulkanTextureCache::DebugLogTeamProfileBackgroundGpuEvent), 1-2 samples.
  - Ways to faster (SDK work, not done): cheaper type-0 register writes (batch a run of registers, skip unchanged
    ones' handlers), less per-draw binding work in IssueDraw, drop the debug hooks; the render thread's fence spin
    could yield or sleep (less power, so a higher GPU clock) - a change from stock, so it needs a switch.
    tools/deck/perf_phase.sh is kept for a Deck where perf is allowed (here: "Failure to open any events").


## Deck native 60 FPS: the command thread, cheaper register / bindings / fetch constants (2026-12-20 04:35-06:00, DeepSeek session, deck.lock)
Deck OLED, stock power, native build in ~/forza3-native, route tests/input/deck_e21.txt (race = 46 s from the
start lights), SAVE=1 (save_fresh_profile, Disc 2 packs via dlc_content_root). All numbers: race FPS, % of
seconds at 60, command thread CPU ms/frame (p90), APU W. Every flag below is an SDK cvar; each change was A/B'd
on the Deck (A, B) and the final defaults re-checked on the PC (pcz_final).
- **Baseline (t0_a1/a2, every switch off):** 55.1 fps, 52%, 16.9 ms (20.9), 13.9 W and 55.5 fps, 54%,
  16.2 ms (20.8), 13.8 W; median frame 17.25 ms, mean 18.17 ms, p95 22.5 ms, 964 of 2538 frames over 18 ms,
  18 over 25 ms. Per-second frame counts vary with draws per frame (1334-2905): under 1500 draws ~60 fps
  (~5.5 us/draw), above 2500 draws ~17-22 ms (~7 us/draw) = the command thread's 16.7 ms budget.
- **gpu_batch_type0_writes (SDK forza3 a215fe98, now ON by default):** t0_a1 55.1 / 52% / 16.9 ms (20.9) /
  13.9 W; t0_b1 **59.0 / 80% / 14.1 ms (17.2) / 14.4 W**; t0_a2 55.5 / 54% / 16.2 ms (20.8) / 13.8 W;
  t0_b2 **58.6 / 74% / 14.2 ms (17.7) / 13.4 W**. PC check (pcz_a off / pcz_b on / pcz_a2 off, perf_race,
  after_intro1): interval mean 16.75 / 16.69 / 16.80 ms, p99 18.56 / 18.11 / 18.55 ms, submit 1268 / 1180 /
  1289 us a frame; static snaps pre0, pre3, pre4 pixel-identical (0 px differ); animated snaps differ as much
  off-vs-off (e.g. race3 493k vs 677k vs 669k px over 24) - timing only.
- **gpu_fast_state_register_writes (new, ON by default, e00ef406):** runs and single writes of plain state
  registers (not shader float/bool/loop/fetch constants, not scratch, COHER or DC_LUT gamma ramp registers)
  are stored straight into the register file, skipping CommandProcessor::WriteRegister's per-register checks.
  On top of type0 (fast1): off 58.5 / 72% / 14.4 ms (17.8) / 14.6 W, on **59.2 / 78% / 14.3 ms (16.7) /
  13.8 W**.
- **gpu_skip_unchanged_fetch_constant_writes (existing, ON by default):** unchanged fetch constant dwords no
  longer invalidate texture bindings, the fetch constant buffer and vertex residency (fetch1): off 54.4 / 50%
  / 16.6 ms (22.3) / 14.5 W, on **56.8 / 67% / 15.9 ms (20.2) / 14.3 W**.
- **vulkan_reuse_unchanged_draw_bindings + vulkan_reuse_transient_texture_descriptors +
  vulkan_push_constants_descriptors (existing, ON by default):** on top of type0 + fast state (reus1): off
  58.8 / 80% / 14.1 ms (17.2) / 14.1 W, on **59.0 / 80% / 13.9 ms (16.9) / 13.9 W**.
- **gpu_skip_unchanged_shader_constant_writes (new, default OFF):** skips float/bool constant buffer
  invalidation when a run sets the same values (const1): off 59.5 / 89% / 14.0 ms (16.5) / 13.8 W, on 59.2 /
  83% / 14.2 ms (16.6) / 14.3 W: no gain (Forza's constants change between draws), stays off.
- **PIN_CP=1** (tools/deck/pin_threads.sh: GPU Commands thread on CPU 0, other threads off its SMT sibling;
  on top of the flags, pin1): off 58.9 / 80% / 16.0 ms (17.4) / 14.7 W at 2435 draws, on 59.5 / 89% /
  12.9 ms (16.1) / 13.9 W at 1756 draws - the scenes differed, but CPU work per draw above 2500 draws was
  4.81 us off vs 4.50 us pinned; a proper A/B with the defaults is pin2: draws 1814 vs 1800, off 59.3 fps / 87% / 13.7 ms (16.5) / 13.5 W, pinned 59.5 fps / 93% /
  13.3 ms (16.0) / 14.4 W (small real gain ~0.4 ms CPU, +6 points at 60, power within noise). PIN_CP is the
  test harness's taskset wrapper (tools/deck/pin_threads.sh), not shipped behaviour; the SDK has
  gpu_command_thread_cpu for Linux pinning (not measured here).
- **forza3_fence_wait_pause_us=50 (fp1):** off 59.3 / 83% / 13.5 ms (16.5) / 13.9 W, on 59.3 / 85% /
  13.7 ms (16.5) / 14.3 W: no measurable change with the command thread as the limit; stays -1.
- **Final defaults run (final1, no flags, all of the above on):** 59.3 fps, 83% of seconds at 60, command
  thread 14.3 ms (p90 16.6), 14.7 W (CPU 3253 MHz, GPU 796 MHz busy 92%). Frames: median 16.73 ms, mean
  16.87, p95 17.97, p99 20.74, max 35.9; over 18 ms 129 of 2733 (was 964 of 2538), over 25 ms 9 (was 18),
  over 30 ms 5 (was 4). Still slightly over the 16.67 ms vblank in the high-draw sections (>2500 draws:
  interval 17.12 ms) - ~0.4-0.5 ms of command-thread CPU short of a hard lock there.
- **gpu_command_thread_cpu=0 (SDK Linux thread isolation, pin3 on top of the defaults):** off 59.2 fps /
  78% at 60 / command thread 14.9 ms (16.8) / 14.0 W, on **59.4 fps / 89% / 14.0 ms (16.2) / 14.5 W** (draws
  2122 vs 2038): the same small gain as the manual PIN_CP taskset. Made the Linux default for Forza 3 (ignored
  on Windows and on machines with fewer than 4 CPUs). **Final defaults run final2 (no flags):** 59.4 fps, 89%
  of seconds at 60, command thread 12.9 ms (p90 16.1), 14.3 W, GPU 96% busy at 643 MHz mean; frames median
  16.73 ms, mean 16.83, p95 17.70, p99 19.91, >18 ms 92 of 2739 (was 129 final1 / 964 baseline), >25 ms 6,
  >30 ms 3; only the pre-existing media.zip / empty-resolve-region log lines.
- **PC final (pcz_final, defaults):** locked 60: interval median 16.54 ms, mean 16.66 ms, p99 18.52 ms;
  submit 1050 us a frame (was 1268-1289); static snaps pixel-identical to pcz_a; animated snaps within the
  off-vs-off spread.
- **Where the command thread's CPU goes (profiling build REXGLUE_ENABLE_PERF_COUNTERS=ON in WSL
  out/build/linux-perf, run prof1, same flags):** per frame 1857 draws: pm4 16.98 ms = draw stage 7.73 ms
  (+ copy 0.29 ms in 40 calls) + swap 0.62 ms + guest_wait 3.53 ms + pm4_other 5.11 ms (of which sub_end
  2.70 ms = record/replay 2.10 ms, qsubmit 0.45 ms, 6 submissions a frame; packet parsing and register
  writes ~2.4 ms). Draw stages: tex (RequestTextures/UpdateTextureBindingsImpl) 1.44 ms, bind (UpdateBindings)
  1.23 ms, rt (RenderTargetCache::Update/transfers) 0.88 ms, smp 0.53 ms, vb 0.48 ms, prim 0.36 ms, pso
  0.32 ms, fixfn 0.21 ms, sysconst 0.17 ms, xlat 0.15 ms, subm 0.15 ms, anlz 0.12 ms; ~1.3 ms IssueDraw
  outside the timers. Fast paths hit: samplers 1134/1857 draws, texture descriptors 698/1857.
- **Deep stack sample (ss2, eu-stack -n 30, 45 samples in the race, flags on):** GPU Commands thread spread
  over RequestTextures, UpdateBindings, ExecutePacket parsing, PrimitiveProcessor/SharedMemory::RequestRange,
  PerformTransfersAndResolveClears, DeferredCommandBuffer::WriteCommand/Execute, copy_and_swap; no single new
  hot spot. Next steps for the last 0.5 ms, in order of size: fewer/cheaper deferred commands in
  DeferredCommandBuffer record (2.1 ms), texture descriptor caching by binding set (1.4 ms), sampler fast
  path for shader changes (0.5 ms).
- **Copy-skip (`rt_skip_overwritten_transfers`, cherry-picked from topspin3: 354b4b28, 911be0ec, 52c5fee1;
  default OFF, switch only):** Forza's GPU profile (prof2, defaults, `--vulkan_gpu_timestamp_buckets=true`):
  span mean 15.24 ms (median 16.15, max 17.80): Main 9.1 ms, RtTransfer 4.95, CopyDump 3.70, PassEntry 3.16,
  Copy 3.04, CopyResolveFull32 2.0, TexUpCopy 1.46, TexUpload 1.35, SMUpload 1.12. With the switch on
  (rtskip1_b / rtprof1; 2,049 copies skipped in ~15 s): RtTransfer 4.95 -> 3.83 ms, PassEntry 3.16 -> 2.46,
  span mean 15.24 -> 14.91 ms, median 16.15 -> 15.18, max 17.80 -> 17.78; race rtskip1 A 59.5 fps / 91% /
  13.3 ms / 14.7 W (1802 draws) vs B 59.7 / 93% / 14.1 ms / 14.4 W (2033 draws); rtprof1 59.4 / 91% / 13.9 W
  vs prof2 59.3 / 87% / 14.2 W. PC pcz_rtskip: static snaps pre0/pre3/pre4 pixel-identical, dynamic snaps
  within noise; interval mean 16.663 ms (pcz_final 16.664), p99 18.16 vs 18.52, submit 975 vs 1050 us.
  **Now ON by default** (after the picture sweep): `rts_amalfi` (Amalfi Coast race: chase, bumper, hood,
  cockpit, look-back, rewind, pause; clean by eye), `rts_menus2` / `rts_upgrade` / `rts_menus` (career menus,
  UPGRADE, main menu; static snaps pixel-identical to the before references, 0 px or max 1-3 on fade tails).
  Final no-flags Deck run **final3** (copy-skip default on): **59.7 FPS, 98% of seconds at 60, command thread
  13.1 ms (p90 16.1), APU 13.4 W**; frames median 16.72 ms, mean 16.76, p95 17.54, p99 18.23, >18 ms 34 of
  2750 (baseline 964/2538, final2 92), >25 ms 3 (was 6/18), >30 ms 2; 35,841 copies skipped in the run.
- Tools: work/ab_flag.sh, work/ab_fast.sh, work/ab_reus.sh, work/ab_combo1.sh, work/ab_const1.sh,
  work/ab_pin1.sh, work/ab_fp1.sh, work/ab_pin2.sh (Deck A/B wrappers, not committed); the profiling build
  lives in WSL /root/forza3/out/build/linux-perf only.
- **PC 120 FPS (2026-12-20 13:07, 4K/120 Hz display, RTX 4090):** `--frame_rate=120` alone did NOT change the
  rate (pcz120 stayed 60.0 FPS; the game's frame-rate row is the SDK's `video_mode_refresh_rate`). With
  `--video_mode_refresh_rate=120 --frame_rate_match_display=false --frame_rate_even=false
  --forza3_full_rate_scenes=true` (**pcz120b**, defaults build): **120.0 FPS** over the race, frame interval
  median 8.49 ms, mean 8.34 ms, p95 9.52 ms, p99 10.00 ms; submit median 970 us (vs 1050 at 60); same benign
  error set as budget 60 (44 lines, all ResolvePath/empty region/PM4 baseline); race snaps look right (HUD,
  car, track). VRAM at 120 Hz is the same as at 60: dedicated peak 1380 MB (median 592), shared 163-199 MB,
  working set 1884 MB, private 2935 MB. So Forza already does 120 FPS on PC; the remaining PC work is lower
  VRAM/CPU. (The frame-rate row's "Unlocked" semantics are in pc settings; a plain `--frame_rate` cvar is not
  what selects the rate.)
- **PC VRAM baseline (pcz_mem, 60 Hz, 1280x720 internal, 4K output):** dedicated VRAM peaks **1371 MB**
  (median 592), shared 159 MB, working set 1861 MB, private 2898 MB. New diagnostics (SDK, default off):
  `debug_log_vram_budget_interval_frames=N` logs VMA heap usage / live allocation bytes (textures + render
  targets), texture cache tracked host memory and sparse shared memory committed in device-local memory, so
  the VRAM can be attributed and cut without guessing.
- **VRAM attribution, pass 1 (pcz_vram1 defaults, pcz_vram2 texture cache soft 256 / hard 384 MB, both
  2026-12-20 13:19, 4K display, RTX 4090):** `heap0(DL) use=1363 MB` in both (Windows counter peak 1380 MB).
  **Textures (VMA, includes render targets? no - VMA is used only by the texture cache): 279-286 MB live
  allocations in 312 MB of 64 MB blocks, 804-828 textures, tracked host memory 280-287 MB.** **Sparse shared
  memory (guest RAM resident in device-local): 304 MB** in 68 vkAllocateMemory ranges. Capping the texture
  cache at 256/384 MB changed nothing (285 MB; the race's working set is only ~280 MB and the run is 150 s <
  the 300 s soft lifetime). **~750 MB is outside VMA and sparse**: host render targets (dedicated images of
  VulkanRenderTargetCache, now counted in a new `vram targets:` log line), swapchain/presenter images, and
  misc; a second run (pcz_vram3) measures the render target share.
- **VRAM attribution, pass 2 (pcz_vram3, 13:28, render targets counted):** heap0(DL) 1350 MB = VMA texture
  blocks 312 MB (280 MB live) + sparse shared 300 MB + **host render targets 479 MB in 36 images** + ~259 MB
  other (swapchain/presenter/FXAA/misc). The 36 render targets are built up while the race loads
  (4 at boot 60 MB -> 8 -> 17 -> 26 -> 36) and then stay at 36 (479 MB) for the race.
- **Tried and wrong: pruning host render targets that don't own EDRAM at the end of a frame**
  (`vulkan_rt_prune_threshold_mb=128`, run pcz_prune128, deferred destroy on the submission fence): the
  render-target keys alternate from frame to frame (double-buffered sets: 3-8 RTs, 35-112 MB, become
  "stale" each frame), so pruning detached and recreated them every frame: 4,455 prunes in one run, RT count
  oscillating 17-39, heap0 **1408 MB** (worse than 1350-1363), dedicated peak 1478 MB. The 36 RTs are the
  game's working set, not dead garbage. Prune code removed again; diagnostics kept.
- **VRAM attribution, pass 3 (pcz_present1, 13:42; presenter image logs):** the 3840x2160 mailbox swapchain
  has 3 images (~95 MB), the guest output mailbox 3 x 1280x720 images (~10 MB), and no FXAA source image is
  created at defaults. So of the ~259 MB "other": ~105 MB presenter images, ~10 MB EDRAM buffer, the rest
  (~140 MB) driver-internal / misc (command pools, pipelines, descriptor pools, etc.). Full picture of the
  1350-1380 MB peak: **render targets 479 + guest textures 312 + sparse shared RAM 304 + swapchain/guest
  outputs 105 + EDRAM 10 + misc/driver ~140 MB**.
- **Sparse shared memory chunk size (pcz_sparse20, `--vulkan_sparse_host_gpu_memory_chunk_log2=20` = 1 MB
  instead of the 4 MB default; new SDK cvar `vulkan_sparse_host_gpu_memory_chunk_log2`, default 22 = old
  behaviour, SDK `81142a7e`):** sparse device-local 304 -> **273 MB** (68 -> 186 allocations), heap0
  1354 -> 1319 MB, Windows dedicated peak 1380 -> **1340 MB**; static snaps identical to pcz_final
  (pre0/pre3/pre4), errors the usual benign set. Only ~40 MB saved: kept as an optional switch, not a
  default. Render target image pooling/pruning and texture caps are the only remaining Forza VRAM levers
  (the texture caps are tested in the 3-restart soak pcz_soakbase / pcz_soakcap).
- **Texture cache caps across restarts (pcz_soakbase default vs pcz_soakcap soft 512 MB / lifetime 60 s /
  hard 1024 MB, both 3-restart soak from after_intro1, 13:49 / 13:54):** dedicated peak **1439 MB in both**;
  default run at the end (pcz_soakcap's VRAM log, same on base): VMA live 318 MB in 376 MB blocks, 1202
  textures, cache_host 319 MB, sparse 308 MB, targets 36 / 479 MB. The cap never triggered because the
  3-restart working set stayed below 512 MB. Errors identical (46 benign lines each). So no texture-cap
  change needed for this workload; SDK defaults (2048/4096) stay.
- **Tried and neutral: `vulkan_direct_resolve_fast32=true` + `vulkan_deferred_resolve_clears=true`** (PC A/B
  pcz_buckA defaults vs pcz_buckB flags on, 1440 race frames each, 13:57/14:00): GPU span mean **15.53 vs
  15.56 ms** (median 15.53 vs 15.59, p90 16.42 vs 16.47), CPU interval mean 16.664 vs 16.665 ms; static snaps
  pre0/pre3/pre4 identical; errors 34 benign lines both. buckB log: direct resolve took 1 rect-format
  candidate and rejected 15 by narrow-case-gates (Forza has almost no eligible single-sampled 32bpp fast32
  copies), deferred clears ran (16,384 deferred, 8,675 pass-entry, 7,708 standalone) with no frame-time gain.
  Both stay off.
- **`texture_skip_unchanged_reloads` on Forza (ported from topspin3 7dbbf476 with the written-during-upload
  check / `SharedMemory::IsRangeValid`; off by default, SDK `595f21a3`):** Deck A/B `texskip1` (deck_e21,
  defaults build with both features): A off **59.7 FPS / 98% at 60 / command thread 13.1 ms (p90 16.0) /
  13.9 W / 1732 draws**, B on **59.7 / 98% / 13.3 ms (16.1) / 14.5 W / 1822 draws**. 60 `[texture skip]`
  lines were logged (the debug cap), so Forza does re-upload some byte-identical textures, but the saving is
  not measurable on the Deck: stays off by default (switch kept).

## Steam Deck, 24 December (package of 22 December, old call model; `tools/deck/turn.py run old`)

- **Race** (`dbase1`, one run, on the charger): 59.8 FPS, 10.29 W, processor 3245 MHz, slowest 1 % 51.7 FPS, command thread 12.22 ms, 19 of 2756 frames over 18 ms. As on 22 December.
- **A car painted in the port, then driven** (`dcar1`): its paint is right in the menus, the car list and the race; no noise. The fear came from reading (paint is read back by
  the CPU, 1024 wide). One plain colour on one car; vinyls and decals not tried.
- **The name dialog** (`dname1`; `dpho1` stopped at the same place): the SDK's stock dialog (kernel/xam/xam_ui.cpp) showed, but A, B, START and the d-pad did nothing in it, and
  the game's menus behind it got every press. So no design and no photo could be saved under a new name with a controller. On the console the game gets no input while the
  console's own dialogs are up. Cure: the shared SDK's `xam_dialog_pad` (Top Spin 3), on in our config, false = the old dialogs. NOT RUN here yet.
- **The photo itself** (`dpho1`): no result, there was no file. The run counts as failed, not as the expected "wrong without the fix".
- **The stops** (`turn.py stops`): a program called reaper ends our run within 5 s, nothing starts while one runs, the time limit works, and both work with the PC side gone. A real
  start from Steam was not tried. First attempt wrong: a stand-in started over SSH (setsid too) dies with the connection (SteamOS: KillUserProcesses=yes); systemd-run --user keeps it.
