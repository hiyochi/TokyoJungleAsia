# ps3recomp changes used by this port

`ps3recomp-tokyojungle-2026-10-17.patch` holds every runtime change this port
needs, as one patch against
[sp00nznet/ps3recomp](https://github.com/sp00nznet/ps3recomp) commit
`d7fff845aca42b5083791801a01d150f5f0ec18c`.

```bash
git clone https://github.com/sp00nznet/ps3recomp.git
cd ps3recomp
git checkout d7fff845aca42b5083791801a01d150f5f0ec18c
git apply ../tokyojungle/patches/ps3recomp/ps3recomp-tokyojungle-2026-10-17.patch
```

Keep `ps3recomp/` next to `tokyojungle/` by default, or point the build at another checkout with
`-DPS3RECOMP_DIR=<dir>` to CMake, the `PS3RECOMP_DIR` / `PS3RECOMP_TOOLS` environment variables, or
`tj_build_all.ps1 -Ps3Recomp <dir>` (which also passes `--runtime <dir>/runtime/spu` to `fuse_spu_loops.py`).

## Full patch order (23 patches)

Applied in this order on top of pinned `d7fff845aca42b5083791801a01d150f5f0ec18c` (parsed from
`scripts/tj_build_all.ps1` `$Patches` by both `make_release.ps1` and CI):

1. `ps3recomp-tokyojungle-2026-10-17.patch`
2. `tj-build-fixes.patch`
3. `tj-region.patch`
4. `tj-render-4k.patch`
5. `tj-fps-osd.patch`
6. `tj-savedata-atomic.patch`
7. `tj-zig.patch`
8. `tj-options.patch`
9. `tj-smaa.patch`
10. `tj-quit.patch`
11. `tj-edat-file.patch`
12. `tj-pad-sony.patch`
13. `tj-xbox-prompts.patch`
14. `tj-skip-intro.patch`
15. `tj-asia.patch` (described below)
16. `tj-ce-imports.patch` (described below)
17. `tj-fsr1.patch` (described below)
18. `tj-overlay-zh.patch` (described below)
19. `tj-output-resample.patch` (described below)
20. `tj-ultrawide-output.patch` (described below)
21. `tj-horplus.patch` (described below)
22. `tj-hq-enhancements.patch` (described below)
23. `tj-flipgov-region.patch` (described below)

Main areas (137 files):

- **RSX → Direct3D 12 renderer** (`libs/video/rsx_d3d12_backend.c`, `cellGcmSys.c`):
  - full geometry/texture/render-target path;
  - prefix replay with GPU ownership and early texture-label publication;
  - 384 texture slots, a 4096-entry vertex-shader cache and an on-disk shader cache;
  - background shader compiling, multi-threaded vertex conversion and a host FXAA present pass;
  - a libgcm-style FIFO ring recycle and an Alt-key menu-loop fix;
  - 60 FPS: the game's own 30/60 flip governor held at 60, display-locked vblank and present pacing;
  - 2K render scale (`TJ_RENDER_SCALE=2`, 2560x1440) with a DPI-aware window;
  - heavy-scene speedups: per-draw vertex decode plan, label-scan memo, deferred texture write-watch proofs
    (one query per distinct texture per FIFO window), GPU-edge no-wait;
  - PC key prompts drawn into the game's button atlases (`PS3RECOMP_PROMPT_ART`).
- **SPURS / SPU** (`libs/spurs`, `runtime/spu`): job chains, job guards, workload dispatch, reusable job contexts and the reservation and main-write gates.
- **System** (`libs/system`, `runtime/syscalls`, `runtime/ppu`):
  - save data, with an in-flight guard so a window close never cuts a save;
  - EDAT (klicensee) reads for the title's own `tj.edat`, plus `TJ_DLC_DIR` (11th patch, `tj-edat-file.patch`):
    decrypted DLC `.edat` files imported by the launcher's DLC button are looked up in `TJ_DLC_DIR` first
    (`/USRDIR/data/dlc/<file>`), falling back to the game folder when that file isn't there;
  - fonts, PAMF movies, pad input, and cached hot-path environment lookups;
  - audio: larger shared-mode buffer and MMCSS priority against crackle on alt-tab.
- **Tests**: native unit tests under `libs/video/tests`, `runtime/*/tests` and `tests/`.

## `tj-asia.patch`

15th patch (applied after `tj-skip-intro.patch`, before `tj-ce-imports.patch`). Supports the Asian release (`TJ_REGION=AS`):
(`NPHA80203` PSN / `BCAS20233` disc, `TJ_REGION=AS`) without changing US/EU behavior
where it would differ:

- **CJK font fallback & hinted rendering (`libs/font/cellFont.c`)**: under `TJ_REGION_AS` tries
  Traditional Chinese Windows faces (`msjh.ttc`, `msyh.ttc`, `simsun.ttc`, …) first, honours
  `TJ_FONT_FILE` (explicit path or a font file name in Windows' `Fonts` folder) on all
  releases, and borrows Hangul glyphs from a Korean companion face (`TJ_FONT_HANGUL_FILE`,
  else `malgun.ttf` / `gulim.ttc`) only when the primary face has no glyph. On Windows, uses
  GDI TrueType hinting (`GetGlyphOutlineW` with `GGO_GRAY8_BITMAP`), scales glyphs by EM
  height (`stbtt_ScaleForMappingEmToPixels` / `lfHeight = -scale_y`, matching PS3
  `cellFontSetScalePixel` and FreeType `FT_Set_Pixel_Sizes`), maps `cellFontSetEffectWeight`
  (`1.5f` -> `FW_BOLD`) via Unicode lookup for BMP characters so weight switches never mix
  glyph-ID tables, and applies a `TJ_FONT_GAMMA` lookup table (default `0.50`) to cancel the
  game's premultiplied `alpha^2` blending. Set `TJ_FONT_HINTING=0` to fall back to
  `stb_truetype`, or `TJ_FONT_GAMMA=1.0` to disable alpha gamma correction.
- **HDD game-data aliases (`runtime/ppu/ppu_fs.cpp`)**: `PS3_HDD_GAME_ALIASES` lists extra
  title ids that resolve to `PS3_HDD_GAME_ROOT` — the Asia disc (`BCAS20233`) checks its HDD
  game-data directory under `NPHA80203`, and the port sets `NPHA80203,BCAS20233` so the disc
  install is skipped and reads straight from the extracted game folder.
- **Read-only `fsync` no-op (`ppu_fs.cpp`, `sys_fs.c`)**: on Windows `_commit()` fails with
  `EBADF` on read-only descriptors; PS3 `fsync` succeeds. The title `fsync`s files it only read.
- **64 GB reported free HDD space (`cellGame.c`)**: `cellGameBootCheck`/`cellGameDataCheck`
  used to report 1 GB, which fails the disc install size check (~1.9 GB) if triggered.
- **Confirm button assignment (`libs/system/cellSysutil.c`, `TJ_REGION_AS`)**:
  `CELL_SYSUTIL_SYSTEMPARAM_ID_ENTER_BUTTON_ASSIGN` returns `tj_enter_button_assign()` (0 = `○` Circle by
  default, `TJ_ENTER_BUTTON_ASSIGN=1` switches to `×`); US/EU keep `CROSS` as before. (Our bundled Python
  `src/hle_imports.h` param path also calls `tj_enter_button_assign()`.)
- **`cellMsgDialog` SDK type/close semantics (`TJ_REGION_AS` only)**: masks the button field
  with `0x70` (so `0xA1` is OK), validates type bits, auto-answers button dialogs on the next
  sysutil poll, and keeps no-button dialogs open until `Close`/`Abort` (avoids the title's
  `cellMsgDialogClose` retry loop on `DIALOG_NOT_OPENED`).


## `tj-ce-imports.patch`

16th patch (applied after `tj-asia.patch`, before `tj-fsr1.patch` and `tj-overlay-zh.patch`). Selective imports from
[dysasm/ps3recomp-ce](https://github.com/dysasm/ps3recomp-ce) that stand on their own without
CE's rewritten SPURS/draw-engine/pacing stack, each traced to its upstream commit:

- **Differential HLE / syscall call trace (`runtime/ppu/ppu_calltrace.h`, `ppu_hle.cpp`,
  `ppu_loader.cpp`, from CE `46db2375`)**: `PS3_HLE_CALLTRACE=<file>` writes `ps3-calltrace/1`
  JSONL for every HLE call and lv2 syscall (including early-return syscalls via RAII), with
  pre/post guest memory windows on pointer arguments, filters and a record cap. Off by
  default (one load + branch per call). Renamed from CE's `PS3_CALLTRACE` to avoid colliding
  with the loader's legacy `PS3_CALLTRACE` indirect-call counter. Pairs with
  `tools/hle_trace/` and `docs/HLE_TRACE_DIFF.md`.
- **7.1 downmix + peak limiter (`libs/audio/audio_stereo.h`, `cellAudio.c`, CE `ba52d8a0`
  and `4e21f03e`)**: the game opens 8-channel `cellAudio` ports; the old fold added centre,
  LFE and surrounds at full levels (up to ~3x full scale per side) and hard-clipped the sum.
  Now downmixes with ITU-R BS.775 / -3 dB proportions (`AUDIO_DOWNMIX=0` restores the old
  fold) and runs a 1 ms lookahead peak limiter at 0.98 ceiling with 80 ms release
  (`AUDIO_LIMITER=0` restores bare clipping). Non-finite port levels are zeroed so NaN never
  poisons the mix.
- **WASAPI open failure cleanup (`cellAudio.c`, CE `00ea042f`)**: `GetService` or `Start`
  failure now releases all stream resources via `audio_backend_shutdown()` and returns
  failure so the mixer thread retries reopening instead of keeping an unstarted stream.
- **GCM clock and default FIFO word sizes (`cellGcmSys.c`, `ppu_sysprx.cpp`, CE `ddb5e987`
  and `e4397e3b`)**: `cellGcmGetLastFlipTime` returns microseconds from the same
  boot-anchored clock (`ps3_system_time_us()`) as `sys_time_get_system_time` instead of
  nanoseconds (the game passes its result to `cellSailGraphicsAdapterUpdateAvSync` whose
  timestamp is in µs); `cellGcmGetDefaultCommandWordSize` returns `cmdSize / 4` from
  `cellGcmInit` and `cellGcmGetDefaultSegmentWordSize` returns `0x2000` as Sony's
  `libgcm_sys` does.

## `tj-fsr1.patch`

17th patch (applied after `tj-ce-imports.patch`), touching only
`libs/video/rsx_d3d12_backend.c`. Adds AMD FSR 1 spatial scaling and decoupled present
output size (`TJ_FSR1` defined by the project's `CMakeLists.txt`):

- **Smoothing = `FSR 1`** (fourth Smoothing choice, ini `[game] smoothing=3`): runs official
  FSR 1 EASU (edge-adaptive spatial upscale from `third_party/fsr1/ffx_a.h` + `ffx_fsr1.h`)
  from the selected internal display surface to the back buffer size, then RCAS sharpening
  (`FsrRcasCon` constants computed on CPU with `A_CPU`, `FsrRcasF` with `FSR_RCAS_DENOISE`).
  Two pixel-shader passes (`vs_5_0`/`ps_5_0` via `tj_shader_compile_cached`), fullscreen
  triangle, root constants `b0` (`uint4 c0..c3`) + `t0` SRV + `s0` linear clamp sampler.
  Sharpening `0%` skips RCAS and draws EASU straight to the back buffer.
- **Sharpening option** in the F1 Options page (`[game] sharpness`, 0/25/50/75/100, default 50):
  maps 0%..100% to RCAS stops `2.0..0.0` (`exp2(-stops)` linear scale).
- **Decoupled output size**: `TJ_OUTPUT_MONITOR=1` (monitor physical pixels from
  `EnumDisplaySettings`) or `TJ_OUTPUT_WIDTH`/`TJ_OUTPUT_HEIGHT` sets the swap-chain/back
  buffer size `out_w x out_h` independently of internal display surfaces (`width*scale` x
  `height*scale`). Requires `TJ_DISABLE_MLAA=1`. `s_d3d.out_scaled` marks the size mismatch;
  `display_history` still copies the un-filtered display surface (never the back buffer), and
  with Smoothing=Off (or fallback) `blit_ps` linear-resamples the full frame to the back buffer.
  Relaxes the 3x internal render-scale restriction (3840x2160 internal allowed on smaller
  monitors when present resampling is active, e.g. 4K internal supersampled to 1080p via FSR 1).
  With no `TJ_OUTPUT_*` set, every legacy 1x/2x/3x path behaves exactly as before.

## `tj-overlay-zh.patch`

18th patch (applied after `tj-fsr1.patch`), touching only `libs/input/cellPad.c`.
Adds Simplified Chinese / English support to the in-game F1 Options and F2 Controls overlay:

- **Language selection (`pad_ovl_lang_zh`, cached once)**:
  `TJ_OVERLAY_LANG=zh|en` > `TJ_UI_LANG=zh|en` > `TJ_OPTIONS_FILE` ini `[launcher] ui_lang`
  (`zh`/`en`) > Windows UI language (Simplified Chinese Windows defaults to Chinese, others
  default to English). Switching language never changes ini keys, option indices or stored values.
- **Translation (`pad_ovl_tr`)**: maps registered option labels/help strings (`FPS counter`,
  `Smoothing`, `Sharpening`, etc.), common values (`Off`/`On`/`Auto`/`Quit`), all 24 action labels,
  column headers and binding prompts to Simplified Chinese; unmapped strings (`SMAA`, `FXAA`,
  `FSR 1`, percentages, keyboard key names, gamepad button names) pass through unchanged.
- **Rendering**: `pad_ovl_text` converts UTF-8 to UTF-16 and calls `DrawTextW` (ASCII strings are
  unaffected); fonts use `Microsoft YaHei` in Chinese mode and `Segoe UI` in English mode.
  Status messages (`saved` / `press again` / binding statuses) localize their format strings and
  arguments. `cellPad_overlay_register_option` ABI and all callers are unchanged.

## `tj-output-resample.patch`

19th patch (applied after `tj-overlay-zh.patch`), touching only
`libs/video/rsx_d3d12_backend.c` (with the Catmull-Rom `blit_ps` shader in
`third_party/fsr1/tj_fsr1_wrap.h`). Generalizes the post-render resampling channel to
an arbitrary target output resolution:

- **Unified target size sources (`tj_output_query_size`)**, in priority order:
  `TJ_OUTPUT_MONITOR=1` (monitor physical pixels) -> `TJ_OUTPUT_WIDTH` + `TJ_OUTPUT_HEIGHT` ->
  `TJ_OUTPUT_RES` (`monitor`/`native`, `internal`/`off` to explicitly disable, or `1920x1080`
  `WxH` string) -> `TJ_OPTIONS_FILE` ini `[video]` keys (`output_monitor=1`,
  `output_res` string, or `output_width`/`output_height` ints). Accepts any `WxH` between
  64 and 16384 within D3D12 texture limits (still requires `TJ_DISABLE_MLAA=1`).
  `internal` (or env `TJ_OUTPUT_RES=internal` / `off`) cleanly disables the override.
  `tj_output_resample_requested()` also uses this check so 3x internal render scale
  (3840x2160) is allowed whenever a resampling output size is configured.
- **Window fit at any output size**: `scaled_window` in `create_window` now covers any
  `out_w`/`out_h` override, so a windowed client (e.g. 4K target on a 1080p screen) shrinks
  to the monitor work area at the target's aspect ratio while the swap chain / back buffer
  stays at the exact target resolution.
- **Bicubic default resample filter**: the linear-blend fallback (`blit_ps`, used by
  `Smoothing = Off` and as fallback when `out_scaled` is set) is upgraded from bilinear
  to 4-bilinear-fetch Catmull-Rom bicubic (`tj_cubic_w`), with exact texel pass-through
  at 1:1. `FSR 1`, `SMAA` and `FXAA` Smoothing modes also all write into the target
  `out_w x out_h` back buffer.

## `tj-ultrawide-output.patch`

20th patch (applied after `tj-output-resample.patch`), touching only
`libs/video/rsx_d3d12_backend.c` (plus offset plumbing in `third_party/fsr1/tj_fsr1_wrap.h`
and ultrawide presets in `tools/launcher/launcher.c`). Adds aspect-preserving pillarbox /
letterbox to the output resampling channel for ultrawide (21:9) or otherwise mismatched
target aspect ratios:

- **Inner viewport (`d3d12_present_inner_viewport`)**: computes the centered `vw x vh`
  rect inside the `out_w x out_h` back buffer matching the internal display surface's
  aspect ratio (integer math: e.g. 16:9 internal into 3440x1440 -> `2560x1440` at `+440,+0`;
  into 2560x1080 -> `1920x1080` at `+320,+0`). Matching aspect ratios return the full
  `out_w x out_h` rect unchanged.
- **Mode selection (`tj_output_aspect_fit`)**: `TJ_OUTPUT_ASPECT` env > `[video] output_aspect`
  in `TJ_OPTIONS_FILE` ini; `stretch` fills the whole back buffer, `fit` (default when set or
  when unset — pillarbox is only non-full when aspects differ) preserves aspect. This is
  output-channel scaling/letterboxing only, not a Hor+ change to RSX 3D frusta (internal RSX
  surfaces and guest viewports remain integer multiples of 1280x720).
- **All four filters**: FSR 1 EASU+RCAS renders into an inner-sized `mid` texture (`vw x vh`)
  or straight into the inner back-buffer viewport (`sharpness=0`), passing the back-buffer
  origin in unused constant slots (`c3.zw` for EASU, `c1.xy` for RCAS) and subtracting it
  from `i.pos.xy` in `tj_fsr1_wrap.h`. `mid` textures (`mip` pass) in SMAA stay input-sized and
  only SMAA pass 3's back-buffer viewport/scissor use the inner rect; FXAA's `aa_vp`/`aa_sc`
  likewise. `d3d12_present_clear_bb_bars` clears the full back buffer to black once per frame
  whenever inner != full so bars never contain stale pixels.

## `tj-horplus.patch`

Apply this 21st patch after `tj-ultrawide-output.patch`. For manual builds, regenerate
SPU sources with `scripts/tj_lift_spu.py`, run the usual loop fusion and rebuild the
engine. The standard build script runs these steps when the patch changes.

- **Enable**: `TJ_HORPLUS=1` environment variable or `horplus=1` under `[video]` in the
  `TJ_OPTIONS_FILE` ini (`launcher.ini`); default is `0` (off — `tj_horplus_k()` returns
  `1.0f` and both `vp_posscale.x` and `tj_output_aspect_fit` behave identically to patch 20).
- **Shared horizontal scale**. After successful D3D12 initialization, `tj_horplus_configure()`
  publishes `k = (gw * oh) / (gh * ow)` for wider outputs, with a minimum of 0.2.
  `tj_horplus_k()` reads this atomic value for draw recording, presentation and SPU workers.
  It returns 1 before initialization, after shutdown, when disabled or on narrower and 16:9 outputs.
  When `k < 0.9999f`, `tj_output_aspect_fit()` returns 0 to fill the back buffer.
- **SPU culling**. In `geometryjob17` at `0x4660`, the lifter scales all four components
  of the clip X row loaded from job offset `+0xE0` into `r8`, including translation.
  The packed viewport at `+0xD4` must be 1280×720. This leaves the 1024×1024 shadow
  pass, local store and other matrix rows unchanged. A missing or ambiguous load fails the lift.
- **Per-draw clip-X compression (`vpx[0] = k`)**: in `vp_record_cb`, for draws targeting the
  main display with a full 16:9 viewport (`dr->vp_w >= 1280`, aspect within 1/36 of 16:9)
  selected by `tj_horplus_should_scale`, `vp_posscale.x` becomes `k` instead of `1.0f`. The
  decompiled VP epilogue computes `ndc_x = k * (clip.x / w)`, pulling horizontal FOV wider by
  `1/k` while leaving `y`, `z`, `w` and depth untouched. The present stretch back to target
  width cancels `k` for 3D proportions.
- **2D layers and limits**. The classifier examines 3–2048 vertices with constant Z, unit W
  and XY coordinates within [-4, 4]. A span of at least 1.985 in X preserves full width
  when depth testing is off or the Y span is below 0.5. This keeps adjacent scrolling
  tiles together even when one extends to X = 3. Small HUD pieces stay in the central
  16:9 area. Movies may stretch. Other culling paths have not been verified.
  See `docs/TESTING.md` for the camera pan check and
  `tests/test_horplus.py`.

## `tj-hq-enhancements.patch`

22nd patch (applied after `tj-horplus.patch`). Adds opt-in image-quality enhancements across
`libs/video/rsx_d3d12_backend.c`, `libs/input/cellPad.c`, and the new header
`libs/video/rsx_tex_override.h` (paired with `postfx_ps` in `third_party/fsr1/tj_fsr1_wrap.h`):

- **Forced anisotropic filtering (`TJ_ANISO` / ini `[video] aniso`, `0` or `2..16`)**: raises
  `MaxAnisotropy` and selects `D3D12_FILTER_ANISOTROPIC` on non-comparison linear fragment samplers.
- **Mipmap LOD bias (`TJ_LOD_BIAS` / ini `[video] lod_bias`, float in `[-2, 2]` or `auto`)**:
  `auto` applies `-0.5 * log2(scale)` when `TJ_RENDER_SCALE > 1`.
- **SMAA Ultra (`TJ_SMAA_ULTRA=1` or `TJ_SMAA_PRESET=ultra` / ini `[game] smaa_ultra=1`)**:
  switches `SMAA.hlsl` from `SMAA_PRESET_HIGH` to `SMAA_PRESET_ULTRA`.
- **Standalone RCAS & color grade (`postfx_ps`, separate `post_mid` target)**: F1 options
  `Extra sharp` (`TJ_POST_SHARP` / `[game] post_sharp`, `0..100`) and `Color grade`
  (`TJ_COLOR_GRADE` / `[game] color_grade`: `0` Off, `1` Vivid, `2` Crisp, `3` Custom via
  `TJ_COLOR_CONTRAST` / `TJ_COLOR_SAT` / `TJ_COLOR_GAMMA` / `TJ_COLOR_VIBRANCE` / `TJ_COLOR_LIFT` / `TJ_COLOR_GAIN`).
  Skipped with zero GPU cost when neutral.
- **Shadow map scaling (`TJ_SHADOW_SCALE` / ini `[video] shadow_scale`, `1`, `2`, `4`)**:
  scales the 1024×1024 shadow zeta independently of `TJ_RENDER_SCALE` (with `rs_zeta_identity_scale`,
  `rs_record_raster_scale` and `rs_bound_raster_scale` updated accordingly).
- **Safe offscreen RT scaling (`TJ_OFFRT_SCALE` / ini `[video] offrt_scale`, `1..3`)**:
  scales eligible `RGBA8` / `RGBA16F` offscreen RTs (`logical_w >= 320`, `logical_h >= 180`),
  excluding packed views (`r->scale > 1`).
- **10-bit swap chain (`TJ_BACKBUFFER_10BIT=1` / ini `[video] backbuffer_10bit=1`)**:
  requests `DXGI_FORMAT_R10G10B10A2_UNORM` for the swap chain and back-buffer-targeting PSOs
  (with automatic fallback to `R8G8B8A8_UNORM`).
- **Runtime texture dump & DDS replacement (`libs/video/rsx_tex_override.h`)**:
  `TJ_TEX_DUMP=1` / `[video] tex_dump=1`, `TJ_TEX_REPLACE=1` / `[video] tex_replace=1`,
  `TJ_TEX_DIR=<dir>` / `[video] tex_dir=<dir>` (default `textures`). Supports `DXT1`/`DXT3`/`DXT5`,
  `RGBA8`, `BGRA8` (swapped to `RGBA8`), and `DX10` headers (`BC1`/`BC2`/`BC3`/`BC7`/`RGBA8`)
  with arbitrary upscaled dimensions and mip chains.

## `tj-flipgov-region.patch`

23rd patch (applied after `tj-hq-enhancements.patch`), touching only
`libs/video/cellGcmSys.c`. Wraps the four hardcoded US flip-governor guest addresses
(`0x003B439Cu` `CheckFlipMode30`, `0x003B43A0u` `Flip30ModeLimitNum`, `0x00C0410Cu` mode `N`,
and `0x00C0411Cu` ahead counter) in `TJ_ADDR(...)` so the Asian release (`TJ_REGION=AS`) reads
and updates its real addresses (`0x003B42ECu`, `0x003B42F0u`, `0x00C0408Cu`, `0x00C0409Cu`)
instead of silently failing to promote back to 60 FPS and overwriting unrelated data at
`0x003B43A0u`.
