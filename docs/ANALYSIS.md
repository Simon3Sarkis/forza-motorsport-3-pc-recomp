# Forza Motorsport 3: analysis (Phase 1)

Everything here was read from the owner's discs on 2026-12-15 unless marked **(to check)**. Tools:
`tools/extract_iso.py`, `tools/xex_info.py`, `tools/stfs_info.py`, `tools/import_audit.py`, `tools/sections.py`,
`tools/ppcdis.py`, `rexgluerd dump-xex` (SDK branch `forza3`, b529aec1). The release list with every hash is
`config/supported-discs.json`.

## 1. The discs

**Forza Motorsport 3 Ultimate Collection (USA)**, two discs, 12 languages (En, Ja, Fr, De, Es, It, Zh, Ko, Pl, Ru,
Cs, Hu). Both images 7,838,695,424 bytes; game partition at 0xFD90000 (XGD2).

| | Disc 1: Play Disc | Disc 2: Content Install Disc |
|---|---|---|
| ISO SHA-1 | EE396E6A010E32379157EA7EC07D1C279418BB74 | B1E0DF56B040DF2FA5EEEE5211A0604E378BD7D9 |
| Files | 3,060, 6.73 GiB (`game/`) | 56, 3.40 GiB (`disc2/`) |
| `default.xex` | 13,250,560 bytes, SHA-1 A0B5A2581016E7097A7EEABB8221A3B90D93FA85 | 4,169,728 bytes, SHA-1 4D6CC11138B74FD42DA052D8AE51B4879FA9FC3A |
| What the xex is | The game | The content installer (XUI app, no game code) |
| Title ID | 4D53084D | 4D53084D |
| Media ID | 6F74359D | 6E76ABF4 |
| Version / base | 0.0.0.8 / 0.0.0.8 | 0.0.0.8 / 0.0.0.8 |
| Disc | 1 of 2 | 2 of 2 |
| PE timestamp | 2010-08-17 10:01 UTC | 2010-08-17 09:07 UTC |
| XDK | 2.0.8276 | 2.0.8276 |

Both xex list the same 8 "multidisc media IDs": BBDA5224 D4850B87 3F8BBCD3 **6F74359D** CB4499F0 83974A7F 9EF3E72A
**6E76ABF4**: four two-disc releases (other regions / the 2009 release) that accept each other's disc 2 **(to check
which is which)**. Both discs carry the same `$SystemUpdate` (console dashboard update, not used).

### Disc 2: the DLC, as console content packages

`disc2/Content/0000000000000000/4D53084D/00000002/`: 8 **PIRS** packages, content type `00000002` (marketplace
content), title 4D53084D, each with an all-access licence (`FFFFFFFFFFFFFFFF`), so no licence patch is needed (FM4's
port had to rewrite its licences).

| File | Name | Size |
|---|---|---|
| 4D53084D0CCF0013 | Asian Car Pack | 464,404,480 |
| 4D53084D0CCF0014 | European Car Pack | 445,763,584 |
| 4D53084D0CCF0015 | American Car Pack | 340,860,928 |
| 4D53084D0CCF0030 | Forza Ultimate Car Pack 1 | 340,512,768 |
| 4D53084D0CCF0035 | Forza Ultimate Car Pack 2 | 429,031,424 |
| 4D53084D0CCF0040 | Forza Ultimate Car Pack 3 | 310,706,176 |
| 4D53084D0CCF0045 | Forza Ultimate Track Pack | 500,408,320 |
| 4D53084D0CCF0060 | Road Racing Track Pack | 767,758,336 |

Disc 2 also has the installer's UI (`Media/UI`, fonts, per-language `Disc2Strings.str`, pack pictures).

**How the console reads it:** the installer copies the packages to the hard drive's content folder; the game then
finds them with `XamContentCreateEnumerator` (type 00000002) and mounts each with `XamContentCreateEx`, both
implemented in the SDK. The SDK's content manager lists installed content as **folders** (Xenia's layout:
`content/<xuid>/<title>/00000002/<name>/` plus `Headers/00000002/<name>.header`), and already has
`ContentManager::InstallContent(package)`, which unpacks one STFS/PIRS package into that layout. Nothing calls it
yet. **Plan:** the port installs the 8 packages from disc 2 (folder or image) into its own user-data folder on first
start (or when disc 2 is given), checked against `supported-discs.json`, and the disc-2 xex is never run.
`GameTunableSettings.ini` has `UIFlow\NumberOfDiscs 2`; the game imports `XamSwapDisc` (implemented) **(to check:
whether it ever asks for disc 2)**.

### Title update and DLC

- No title update on either disc, no `.xexp`. The game xex is version 0.0.0.8 built 2010-08-17, after the last
  Forza 3 DLC, and it carries all of it on disc 2. **Whether Microsoft served a title update for media 6F74359D is not
  known** (none is on the discs; we won't download one). **Proposed 1:1 target: this disc 1 as it is, with all 8
  disc-2 packages installed**, which is what a retail Ultimate Collection console runs after the install. Decision is
  the owner's.
- Other DLC beyond these 8 packages: none expected (the Ultimate Collection includes all of them) **(to check against
  the game's own list in `gamedb.slt`)**.

## 2. The code image

`rexgluerd dump-xex game\default.xex work\xexdump` -> `work/xexdump/default_82000000_00D60000.bin`.

| | |
|---|---|
| Image | 0x82000000, size 0xD60000; encrypted + compressed (module flags 0x00000001) |
| Entry point | 0x82529DD8 |
| .text | 821E0000-82B67BCC (**9.5 MB**: about twice FIFA Street 3) |
| Other code | `_TEXT` 82B67C00-82B67F9C, `.embsec_` 82B68000-82B6CE18, `PAGELK` 82B6D000-82B6D984, `BINK` 82B6DA00-82B7E128 |
| .pdata | 8219A400-821D9700: **32,352 entries** (FS3: 14,375) |
| Data | `.rdata` 82000600-8219A304, `.data` 82B80400-82CE78C8, `.tls` 82CE7C00-82CE9421, `BINKCONS`/`BINKBSS`/`BINKDATA`, `.XBMOVIE` |
| Libraries (XDK 2.0.8276) | D3D9, D3DX9, XGRAPHC, XONLINE, XBOXKRNL, XMP, XAPILIB, LIBCMT, XHV2, MDISC, XPARTY, XAUD, XAPOBA, XAUDIO2, XMCORE, **XFFB** (force feedback) |

`tools/image.py` holds these numbers for the disassembly and scanner tools.

### Imports (`tools/import_audit.py`, full list `work/import_audit_all.txt`)

326 imports: xboxkrnl.exe 206 (182 implemented, 13 variables, 11 stubs), xam.xex 120 (98 implemented, 22 stubs).
**None missing.**

- xboxkrnl stubs: `IoCheckShareAccess`, `IoCompleteRequest`, `IoDeleteDevice`, `IoDismountVolume`,
  `IoInvalidDeviceRequest`, `IoRemoveShareAccess`, `IoSetShareAccess`, `NtCancelIoFile`, `ObIsTitleObject`,
  `ObReferenceObject`, `RtlUpcaseUnicodeChar`. The Io* group is the same FIFA Street 3 ran fine with (a device
  driver the title registers, `IoCreateDevice` is implemented). **`ObReferenceObject` and `RtlUpcaseUnicodeChar`
  are worth watching** if anything odd appears.
- xam stubs: Xbox Live networking (`NetDll_WSA*`, `NetDll_XNet*`, `getsockopt` ...), `XNetLogonGetTitleID`, Live UI
  (`XamShowFriendsUI`, `XamShowGamerCardUIForXUID`, `XamShowMarketplaceUI`), `XamVoiceSubmitPacket`,
  `XamSwapCancel`. All are online or voice: expected for "a console without Xbox Live".
- Implemented and important here: `XamContent*` (saves, DLC), `XamUser*` / `XamUserReadProfileSettings`,
  `XamShowDeviceSelectorUI`, `XamInputGetCapabilities` / `GetState` / **`SetState`** (rumble, and the wheel's force
  feedback through the XFFB library **(to check how)**), `XamSwapDisc`, `XMA*` (16 calls), `XAudio*`, `Vd*`,
  `KeSetAffinityThread`, `KeTls*`, `XexLoadImage` / `XexGetProcedureAddress` **(to check: does it load another
  module at run time?)**.

### setjmp / longjmp, SEH, fibers

- **setjmp 0x82534B20**, size 0x2CC, **no .pdata**: hook check at +0 (`lis r4,0x82CE / lwz r0,0x72D8(r4) /
  bnectr`), then saves LR, CR, f14-f31 from 0(r3). **longjmp 0x825345E0**, .pdata size 0x314. Same layout and sizes
  as FIFA Street 3's and PGR4's CRT routines.
- **SEH**: imports `__C_specific_handler`, `RtlUnwind`, `RtlCaptureContext`, `RtlRaiseException`: codegen needs
  `generate_exception_handlers = true` (the SDK fixes FS3 needed are already in the fork).
- **Fibers**: XAPI's `SwitchToFiber` is linked in (0x82A82210, no .pdata: saves r14-r31, f14-f31, CR, LR into the
  current thread's fiber, `r13+0x100 -> +0x164`, loads the target's from r3). Forza 4's port maps the XAPI fiber
  calls to host fibers; **our SDK supports the same** (`[rexcrt]` `ConvertThreadToFiber`, `ConvertFiberToThread`,
  `CreateFiber`, `SwitchToFiber` in `src/kernel/crt/threading.cpp`). Phase 2: find the four addresses and who calls
  them (likely a library: XAudio2/XMCORE or Bink **(to check)**). A second context restore at 0x82A9194C (lfd f14-f31 from
  r4+0x198), right after the end of .pdata function 0x82A918F0 and not covered by .pdata, is to identify.
- **Extra modules**: none on disc (one `default.xex`). `XexLoadImage` is imported **(to check)**.

## 3. The data

| Kind | Format | Where |
|---|---|---|
| Archives | `.zip` with LZX members (compression method 21) and a few stored ones; index `Media/zipmanifest.xml` | Cars (316 on disc 1), Wheels, Tracks (`<track>/bin.zip`), `UI.zip`, `Livery.zip`, `Spectators.zip` |
| Game database | SQLite 3 `Media/DB/gamedb.slt` (177 tables, `Data_Car` 510 rows incl. DLC) | read with Python's sqlite3, read only |
| Tracks | 17 on disc 1: AmalfiGP, Autopark, Catalunya, CrownJewel, LagunaSeca, LeMans, MapleValley, Motegi, Mugello, NewYork, RoadAmerica, RoadAtlanta, Sebring, Silverstone, SunsetInfield, Suzuka, Tsukuba; more in the 2 track packs | `Media/Tracks` |
| Movies | **Bink** (`.bik`): Photosensitive, MSGS / Turn 10 / Forza intro / Dolby, Saving and loading animations (9 files). Bink is linked into the game (`BINK*` sections): decoded by recompiled game code, nothing for the SDK | `Media/UI/Videos` |
| Audio | **FMOD** event projects (`.fev`, 39) and sound banks (`.fsb`, 379; FSB3 and FSB4), music as **XMA** RIFF files (79) | `Media/Audio` |
| Shaders | `.fxobj` (cars, driver hands, track, effects) | `Media/Shaders` |
| Physics | `Media/Physics/PhysicsSettings.ini`: **`CarPhysicsUpdateHz 359`** (as FM4), `TimeScale 1`, `SlowMotionTimeScale 0.2` | |
| Force feedback | `Media/ControllerFFB.ini` (spring, damper, friction, inertia and dynamic-force scales) and `Media/ControllerRumble.xml` | the game supports a force-feedback wheel |
| Saves | Profile schema `Media/ProfileSchema/ForzaProfile.sch`, `Arcade.sch`, `calendar.cal`; written through `XamContentCreateEx` (saved-game content) **(to check: sizes, one or several files, what replays/photos/liveries write)** | |
| Tunables | `Media/GameTunableSettings/*.ini/.xml`: drift scoring, race winnings, `UIFlow\NumberOfDiscs 2` | |

## 4. Engine facts still to measure (Phase 3 onward)

Physics tick confirmed at 359 Hz in the data; how the main loop turns frame time into substeps (FM4: from the real
frame time) **(to check)**. Render size and MSAA, predicated tiling, frame rate per mode (race, menus, showroom,
photo mode, replays, split screen), thread layout and affinities, memexport use, which resolves the CPU reads (photo
mode, livery editor, car thumbnails), and whether the physics is deterministic from recorded input.

## 5. Reference

`Xenia Canary\` (a copy of FIFA Street 3's, already set for accuracy: vsync on, scale 1, readback off). Next: point
it at this game, install the 8 disc-2 packages there too (Xenia's "Install content"), and capture the reference set.
Hardware footage list: to collect (2009-2010 720p uploads only; 4K/60 uploads are emulators).
