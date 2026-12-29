# Technical Notes

## Game Information

- **Title:** Tokyo Jungle
- **Game IDs:** NPUA80523 (NA PSN), NPEA00275 (EU PSN), NPHA80203 (Asia PSN) / BCAS20233 (Asia disc, same EBOOT), BCAS20219 (JP disc)
- **Content ID:** UP9000-NPUA80523_00-TOKYOJUNGLE00001 (US PSN); EP9000-NPEA00275_00-00000020120613AR (EU PSN); HP9000-NPHA80203_00-00000020120410AR (Asia PSN, reference); Asia disc `BCAS20233` is `CATEGORY=DG` (disc, no PSN `.rap`)
- **Developer:** Crispy's / Japan Studio
- **Engine:** Unknown / proprietary
- **Native Resolution:** 720p (1280x720)
- **Frame Rate:** 30fps target
- **SDK Version:** 3.70
- **License Type:** US/EU PSN: NPDRM (requires `.rap`). **Asia disc `BCAS20233`:** disc SELF `EBOOT.BIN`, **no `.rap` required** to decrypt via RPCS3, and **no `tj.edat`**.
- **Asian v1.00 EBOOT.ELF (verified):** 3,876,472 bytes, SHA-256 `3bd39981ea90e504e29276855c3abc8a0dbf697ba4d7d3cd49547c70b44236c3`; `EBOOT.BIN` SHA-256 `c7624ac80a1f9301c951f637bb95e87aac69e9c523003428b656607269e591d9` (see [GAME_INPUT_HASHES.md](GAME_INPUT_HASHES.md)).

## Binary Analysis Results

### ELF Structure

| Property | Value |
|----------|-------|
| Format | ELF64 Big-Endian PPC64 |
| Entry Point | 0x3428F0 (function descriptor in .data) |
| Code Segment | 0x10000 - 0x336268 (~3.1 MB, RX) |
| Data Segment | 0x340000 - 0x3BED80 (~520 KB file, ~9.2 MB virtual) |
| BSS | 0x3BED80 - 0xC0E208 (~8.5 MB) |
| Section Names | Stripped (all zeros in string table) |

### Code Statistics

- **24,372 functions** discovered by aggressive function finder
- **2,882 functions** detected by simple boundary analysis
- **825,498 lines** of disassembly
- **2,255,297 lines** of generated C code (135 MB)
- **318 NID imports** across 24 PS3 modules

### Imported Modules (24 total, 318 functions)

#### Critical for Boot
| Module | Functions | Purpose |
|--------|-----------|---------|
| sysPrxForUser | 17 | Core system: threads, mutexes, memory, printf |
| cellSysmodule | 4 | Module loading/unloading |
| cellSysutil | 21 | System callbacks, video output config |
| cellGame | 7 | Game data/save management, boot check |
| sys_fs | 17 | Filesystem operations |

#### Graphics (THE BIG CHALLENGE)
| Module | Functions | Purpose |
|--------|-----------|---------|
| cellGcmSys | 33 | RSX command buffers, display, tiling, memory mapping |
| cellResc | 15 | Resolution scaling engine |
| cellFont | 30 | Font rendering (UI text, menus) |
| cellFontFT | 1 | FreeType backend init |

Key GCM functions used:
- `cellGcmInit`, `cellGcmSetDisplayBuffer`, `cellGcmSetFlip` — display setup
- `cellGcmMapMainMemory`, `cellGcmMapEaIoAddress` — memory mapping
- `cellGcmSetTile`, `cellGcmBindTile`, `cellGcmSetZcull` — tiled rendering
- `cellGcmGetControlRegister`, `cellGcmSetPrepareFlip` — command buffer control

#### Audio
| Module | Functions | Purpose |
|--------|-----------|---------|
| cellAudio | 11 | Audio port management, mixing |

All 11 functions resolved: Init, Quit, PortOpen/Close/Start/Stop, GetPortConfig, SetPortLevel, event queues.

#### Input
| Module | Functions | Purpose |
|--------|-----------|---------|
| sys_io | 16 | Controller (cellPad) and keyboard input |

#### Media Playback
| Module | Functions | Purpose |
|--------|-----------|---------|
| cellSail | 32 | Video/media player (cutscenes, intros) |
| cellPamf | 2 | Media format parsing |

**Note:** cellSail is a high-level media player (not cellVdec/cellAdec as initially expected). This is actually easier to HLE since we can just decode with FFmpeg.

#### SPU
| Module | Functions | Purpose |
|--------|-----------|---------|
| cellSpurs | 32 | SPU task scheduling and management |

32 SPURS functions = heavy SPU usage. Likely for:
- Audio mixing/effects
- Physics/collision
- Particle systems
- AI pathfinding

#### Network/PSN (Can be stubbed)
| Module | Functions | Purpose |
|--------|-----------|---------|
| sceNp | 32 | PlayStation Network |
| sceNpTrophy | 9 | Trophy system |
| sceNpCommerce2 | 16 | PS Store (DLC purchases) |
| cellNetCtl | 4 | Network control |
| cellHttp | 6 | HTTP client |
| cellSsl | 3 | SSL/TLS |
| sys_net | 2 | Network sockets |
| cellSysutilNpEula | 1 | EULA dialog |

73 functions total that can be safely stubbed to return "no network" / "success".

#### Misc
| Module | Functions | Purpose |
|--------|-----------|---------|
| cellRtc | 5 | Real-time clock (in-game time progression) |
| cellL10n | 2 | Localization (character encoding) |

## Game Asset Structure

```
USRDIR/
├── EBOOT.BIN              (3.7 MB - encrypted game executable)
├── data/
│   ├── edge/              (Animal models & textures - ~400 files)
│   │   ├── em_*.pac       (Model data - beagle, bear, cat, deer, etc.)
│   │   ├── em_*.tex       (Texture data - 340KB each)
│   │   └── ee_*.pad       (Common effect data)
│   ├── map/               (Level geometry)
│   │   ├── shibuya*.bd    (Shibuya district maps)
│   │   ├── sewer*.bd      (Sewer level maps)
│   │   └── menu/          (Menu backgrounds)
│   ├── snd/               (Sound/music - .sgd format)
│   │   ├── *_tj_stage*.sgd  (Stage BGM)
│   │   ├── *_tj_battle*.sgd (Battle music)
│   │   ├── *_tj_menu*.sgd   (Menu music)
│   │   └── *_tj_ending.sgd  (Ending theme)
│   ├── lang/              (Localization)
│   │   ├── EN/            (English)
│   │   ├── FC/            (French Canadian?)
│   │   ├── PU/            (Portuguese?)
│   │   └── SU/            (Spanish?)
│   ├── region/            (Region-specific data)
│   ├── save/              (Save data templates)
│   ├── *.pac              (Packed archives)
│   ├── *.bin              (Binary data)
│   ├── *.dat              (Data tables)
│   └── load_*.pam         (Loading screen videos - PAMF format)
├── MANUAL/                (Digital manual - DDS textures)
├── PARAM.SFO              (Game metadata)
├── ICON0.PNG              (Game icon)
└── PIC1.PNG               (Background image)
```

### Observations
- ~50+ animal species as separate model files in `edge/`
- PAMF format for video (load screens) — handled by cellSail
- SGD format for audio — Sony's proprietary sound format
- Custom `.pac` archive format — may need reverse engineering
- 4 language directories suggest multi-language support

### Asian asset layout differences (`BCAS20233` / `NPHA80203` v1.00)

The `data/` tree above is the North American layout. In the Asian release `USRDIR` uses uppercase
`USRDIR/DATA` on disc (the VFS is case-insensitive on Windows) and differs in these ways:

- **No `tj.edat`** anywhere: resources are read directly from loose files and `.pac`/`.pam` archives in `USRDIR/DATA`.
- **Languages are `lang/CH` and `lang/KO` only** (no `EN`/`FC`/`PU`/`SU`):
  - `CH` = Traditional Chinese (`CELL_SYSUTIL_LANG_CHINESE_T` = 10), e.g. `strData_CH.pac`, `clg_txtCHI.pac`, `map_info_CH.gtf`, `titleTexPack_CH.pac`.
  - `KO` = Korean (`CELL_SYSUTIL_LANG_KOREAN` = 9), e.g. `clg_txtHAN.pac` (Hangul text).
- Two Asian disc ISOs compared byte-by-byte: `Tokyo Jungle (Asia) (Zh,Ko).iso` (2.34 GB, includes `PS3_UPDATE/PS3UPDAT.PUP` 4.11 host firmware, `PARAM.SFO` title `TOKYO JUNGLE`, `PS3_SYSTEM_VER 04.1100`) and `NPHA80203.iso` (2.09 GB repack, Chinese title `港版-東京叢林[動作類]`, `PS3_SYSTEM_VER 03.5500`, extra `PARAM.SFO.BCAS20233` and a root-level third-party `.pkg`). Both have `TITLE_ID = BCAS20233`, `APP_VER 01.00`, the **byte-identical `EBOOT.BIN`**, and 947 files with identical content; only **7 filenames** differ (`-` vs `_`, e.g. `EO_ERC-0031_PAC.PAD` vs `EO_ERC_0031_PAC.PAD`, `B-TONE.SGD` vs `B_TONE.SGD`) with identical content hashes. Neither contains a 1.01 update.

### Asian PPU address mapping & multi-region build options

The AS `EBOOT` has **7,464 `.opd` function descriptors** and **TOC `0x00359220`** (same as US), the same
import NIDs / HLE slots (no `fix_import_slots.py` changes), and 18 byte-identical SPU programs shifted by
`-0x580` in embedded-image file offsets. Hand-written US addresses are translated via `TJ_ADDR()` and
`TJ_TOC_OFF()` (see `scripts/tj_region.py` and `src/tj_region.h`):

| CMake / environment option | Values and effect |
|---|---|
| `-DTJ_REGION=US\|EU\|AS` (and matching `TJ_REGION` env for Python) | Defines `TJ_REGION_EU` / `TJ_REGION_AS` and `TJ_TITLE_ID`; defaults `TJ_DEFAULT_LANGUAGE` (1 / 18 / 10), `TJ_SAVE_DIR_PREFIX` (`BCAS20233-AUTO-` for AS), and shifts hand-written addresses and `post_lift.py` constants. |
| `-DPS3RECOMP_DIR=<dir>` or env `PS3RECOMP_DIR` / `PS3RECOMP_TOOLS` | Locate a patched `ps3recomp` checkout outside `../ps3recomp` (scripts and `fuse_spu_loops.py` honour these too). |
| `TJ_SYSTEM_LANGUAGE` (0–19) / `TJ_ENTER_BUTTON_ASSIGN` (0=○, 1=×) | Runtime overrides for `cellSysutilGetSystemParamInt` language and confirm-button assignment (Asia default `○` = 0). |
| `TJ_FONT_FILE` / `TJ_FONT_HANGUL_FILE` | Override primary CJK font or Korean Hangul companion face (name in Windows `Fonts` or full path). |
| `TJ_FONT_HINTING` / `TJ_FONT_GAMMA` | Windows `cellFont` GDI TrueType hinting (`0` falls back to `stb_truetype`, default on) and alpha gamma LUT (default `0.50` to cancel the game's premultiplied `alpha^2` text blend; `1.0` disables). |
| `PS3_HDD_GAME_ALIASES` | Comma-separated extra `/dev_hdd0/game/<id>` aliases mapped to the game root (set automatically to `NPHA80203,BCAS20233` for AS). |
| `AUDIO_DOWNMIX` / `AUDIO_LIMITER` | `0` disables the CE-imported ITU-R 7.1 downmix / 1 ms peak limiter respectively (diagnostic comparison). |
| `PS3_HLE_CALLTRACE` (+ `_FILTER`, `_WIN`, `_MAX`) | Writes `ps3-calltrace/1` JSONL for differential comparison against RPCS3 (see [HLE_TRACE_DIFF.md](HLE_TRACE_DIFF.md)). |
| `TJ_OUTPUT_MONITOR=1` / `TJ_OUTPUT_WIDTH` + `TJ_OUTPUT_HEIGHT` | Present output size independent of internal render scale (`TJ_RENDER_SCALE` stays integer ×1/×2/×3). Requires `TJ_DISABLE_MLAA=1` (`tj-fsr1.patch`). |
| `TJ_OVERLAY_LANG=zh\|en` | Override in-game F1/F2 overlay language (Simplified Chinese or English); otherwise follows `TJ_UI_LANG`, then `[launcher] ui_lang` in `TJ_OPTIONS_FILE`, then OS UI language (`tj-overlay-zh.patch`). |
| `TJ_OUTPUT_RES` (`monitor` / `WxH` / `internal`) and ini `[video] output_res` | Target output resolution of the post-render resampling channel (`tj-output-resample.patch`). Priority: `TJ_OUTPUT_MONITOR` / `TJ_OUTPUT_WIDTH`+`HEIGHT` > `TJ_OUTPUT_RES` > `TJ_OPTIONS_FILE` `[video] output_res` / `output_width`+`output_height` / `output_monitor=1`. |
| `TJ_OUTPUT_ASPECT` (`fit` / `stretch`) and ini `[video] output_aspect` | Aspect handling when output aspect differs from internal (`tj-ultrawide-output.patch`): `fit` (default) keeps aspect with centered black bars (pillarbox/letterbox); `stretch` fills the target back buffer. Overridden automatically to full stretch while Hor+ is actively widening. |
| `TJ_HORPLUS=1` / ini `[video] horplus=1` | Experimental horizontal FOV widening, off by default. For wider outputs, the renderer and the main-scene SPU geometry job share `k = internal_aspect / output_aspect` for projection and culling. Presenting at the target width restores 3D proportions. The standalone launcher saves the preference on Play. See `patches/ps3recomp/README.md`. |
| `TJ_ANISO` / ini `[video] aniso` (`0` or `2..16`) | Opt-in forced anisotropic filtering on non-comparison linear fragment samplers (`tj-hq-enhancements.patch`). |
| `TJ_LOD_BIAS` / ini `[video] lod_bias` (`-2..2` or `auto`) | Opt-in mipmap LOD bias delta; `auto` uses `-0.5 * log2(scale)` when `TJ_RENDER_SCALE > 1`. |
| `TJ_SMAA_ULTRA=1` (`TJ_SMAA_PRESET=ultra`) / ini `[game] smaa_ultra=1` | Switches `SMAA.hlsl` from `SMAA_PRESET_HIGH` to `SMAA_PRESET_ULTRA`. |
| `TJ_POST_SHARP` / ini `[game] post_sharp` (`0..100`) | Standalone RCAS sharpening pass for `SMAA`, `FXAA` or `Off` (F1 `Extra sharp`). Skipped at `0`. |
| `TJ_COLOR_GRADE` / ini `[game] color_grade` (`0..3`) | Post-FX color/contrast preset (`0` Off, `1` Vivid, `2` Crisp, `3` Custom via `TJ_COLOR_CONTRAST` / `SAT` / `GAMMA` / `VIBRANCE` / `LIFT` / `GAIN`; F1 `Color grade`). |
| `TJ_SHADOW_SCALE` / ini `[video] shadow_scale` (`1`, `2`, `4`) | Scales the 1024×1024 shadow zeta independently of `TJ_RENDER_SCALE`. |
| `TJ_OFFRT_SCALE` / ini `[video] offrt_scale` (`1..3`) | Scales eligible `RGBA8`/`RGBA16F` offscreen RTs (`logical_w >= 320`, `logical_h >= 180`), excluding packed views. |
| `TJ_BACKBUFFER_10BIT=1` / ini `[video] backbuffer_10bit=1` | Requests `DXGI_FORMAT_R10G10B10A2_UNORM` for the swap chain and back-buffer-targeting PSOs (automatic fallback to `R8G8B8A8_UNORM`). |
| `TJ_VBLANK_SOURCE` / `TJ_PRESENT_PHASE` (launcher ini `[video] vblank_source` = `auto` / `qpc` / `display`) | Engine reads these env vars directly. When `scale > 1`, the launcher sets them from `[video] vblank_source`: `auto` (default) sets `display` + `TJ_PRESENT_PHASE=1` only on primary-refresh multiples of 60 above 60 Hz (`>=120` and `%60==0`), and otherwise clears both so the engine's QPC 60 Hz cadence drives VBlank. `qpc` forces QPC; `display` forces display lock. At `scale=1` the launcher does not touch these vars. Also listed in `recomplauncher.json` as Advanced `vblank_source`. |
| `TJ_TEXTURE_WRITE_WATCH` (`0`/`1`/`2`, launcher sets `1`) | Write-watch texture snapshot shortcut (`1` = `reuse-clean-pages`); `0` disables the write-stamp shortcut and forces snapshot byte comparison (`vp_snapshot_bytes_equal`) per lookup — keep `1` (see A/B in `docs/TESTING.md`). |
| `TJ_TEX_DUMP=1` / `TJ_TEX_REPLACE=1` / `TJ_TEX_DIR` (ini `[video] tex_dump` / `tex_replace` / `tex_dir`) | Runtime DDS texture hash dump & replacement (`DXT1`/`DXT3`/`DXT5`/`RGBA8`/`BGRA8`, DX10 `BC1`/`BC2`/`BC3`/`BC7`/`RGBA8`, arbitrary upscaled dims and mip chains). |
| `TJ_TROPHY_DIR` | Folder where ps3recomp `sceNpTrophy` stores `<commId>.json` unlock files. The launcher sets it to `engine/savedata/trophies` (inside `recomplauncher.json` `saves`) so trophy unlocks are backed up/synced; our bridge reads the same folder to report prior unlocks via `rl_ach_native_earlier`. |
| `RL_SESSION` | Set by RecompLauncher to a named pipe (`\\.\pipe\...`) for Recomp Achievements. When non-empty, `src/tj_achievements.cpp` initializes `rl_achievements` (`console = "ps3"`), sends `native_list` from `TROPHY.TRP`, and reports live trophy unlocks via `rl_ach_native` over `\\.\pipe` messages. Inherited by `tokyojungle.exe` from `TokyoJungle.exe`. |
| `RL_ACH_TEST` (+ `RL_ACH_TEST_LOG`) and `TJ_ACH_TEST_UNLOCK` | Local Test Mode without RecompLauncher (ignored by SDK when `RL_SESSION` is set). `RL_ACH_TEST` points to a list JSON (or `1`), `RL_ACH_TEST_LOG` chooses the log file. Test-only bridge trigger `TJ_ACH_TEST_UNLOCK=0,9` (+ `TJ_ACH_TEST_DELAY_MS`) fires sample `rl_ach_native` events inside the running game; only honored when `RL_ACH_TEST` is set and `RL_SESSION` is absent. |

Patch stack (22 patches applied in order to pinned `ps3recomp` `d7fff845aca42b5083791801a01d150f5f0ec18c`):
the upstream 14 patches, then `tj-asia.patch` (15th), `tj-ce-imports.patch` (16th), `tj-fsr1.patch` (17th,
AMD FSR 1 EASU + RCAS and decoupled present output size), `tj-overlay-zh.patch` (18th, bilingual overlay),
`tj-output-resample.patch` (19th, arbitrary target output resampling + Catmull-Rom bicubic filter),
`tj-ultrawide-output.patch` (20th, aspect-preserving ultrawide output), `tj-horplus.patch` (21st,
experimental opt-in Hor+ FOV widening) and `tj-hq-enhancements.patch` (22nd, opt-in AF, LOD bias,
SMAA Ultra, standalone RCAS/color grade, shadow/OffRT scaling, 10-bit swap chain and DDS texture override).
Full per-patch descriptions are in [`patches/ps3recomp/README.md`](../patches/ps3recomp/README.md).

## Engine input fingerprint and incremental build cache

Bundled builds no longer use the whole-repo Git commit to decide whether `engine\tokyojungle.exe`
needs rebuilding. `scripts/tj_engine_fingerprint.ps1` (pure read-only, outputs one 64-hex line)
computes two deterministic SHA-256 digests over sorted `relative/path=file_sha256` lines:

- **`Build` fingerprint** (written to `<DataRoot>\engine\version.txt` by bundled `tj_build_all.ps1`):
  covers the Lift inputs below plus hand-written `src/` files (`src/gen/` excluded because
  `fix_import_slots.py` regenerates it deterministically from hashed `analysis/` + ps3recomp tools),
  `third_party/`, `CMakeLists.txt` and `scripts/tj_build_all.ps1`, plus a `bundled=` toolchain flag
  (`zig` vs `clang-cl`).
- **`Lift` fingerprint** (recorded in `.build\engine-build\.tj-lift`): covers `scripts/**/*.py`,
  `tools/**/*.py` (includes `nid_database` callers / helpers), `analysis/`, `patches/ps3recomp/`
  (ps3recomp patches also run `fuse_spu_loops.py`'s pinned SPU runtime contract check), `requirements.txt`,
  the `$PinnedRecomp` commit parsed from `tj_build_all.ps1`, region (`AS`/`US`/`EU`), and the SHA-256 of
  the decrypted `input\EBOOT.ELF`. Excludes `src/` so hand-written C++-only changes skip Python re-lifting.

Shared with `launcher.c`: bundled `engine_current()` runs
`source\tokyojungle\scripts\tj_engine_fingerprint.ps1 -EngineDir <engine> -Bundled` via a hidden
`powershell.exe` with a 15 s timeout (kills hung child, pipes drained with `PeekNamedPipe` loops),
extracts the bounded 64-hex token and compares it case-insensitively with `engine\version.txt`.
When the bundled script is absent (non-bundled source checkouts or tests), it falls back to the legacy
`g_commit` prefix comparison; non-bundled builds keep writing commit `$Head` into `engine\version.txt`.

Persistent locations under `<DataRoot>\.build` (outside `source\`, which self-update replaces):
- `generated/`: the real lifted-source directory; `<repo>/generated` is a directory junction to it
  (existing real `generated` dirs are migrated via `robocopy /MOVE`). PS 5.1 cleanup only ever removes
  link contents via `$genStore` or link-only `[IO.Directory]::Delete($genLink, $false)`; `remove_tree_w`
  in C already deletes reparse points without recursing.
- `engine-build/`: CMake `-B` Ninja build dir (with `.tj-built` and `.tj-lift` stamps). `-Rebuild`
  forces lift + clean build-dir semantics as an escape hatch; otherwise `buildStale` runs CMake
  configure + Ninja build without deleting `generated/`, CMake cache, or `.obj` files.

## RPCS3 Compatibility Notes

RPCS3 wiki status: **Playable**

Known issues under emulation:
- Washed-out graphics on Vulkan (OpenGL works) — RSX command handling differences
- Map text rendering issues — font/texture coordinate problems
- Occasional audio cutouts — cellAudio timing issues

## Architecture Notes

### Entry Point Analysis
The ELF entry (0x3428F0) is a PPC64 function descriptor table in the data segment:
- Contains pairs of (function_address, TOC_pointer)
- The actual code entry is loaded from the descriptor
- TOC (Table of Contents) at 0x359220 — used for global data access

### Stack Convention
Functions follow standard PPC64 ABI:
- `stdu r1, -N(r1)` — create stack frame
- `mflr r0; std r0, N(r1)` — save return address
- `ld r0, N(r1); mtlr r0; blr` — restore and return
