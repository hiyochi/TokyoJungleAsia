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

## Full patch order (16 patches)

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
  - EDAT (klicensee) reads for the title's own `tj.edat`;
  - fonts, PAMF movies, pad input, and cached hot-path environment lookups;
  - audio: larger shared-mode buffer and MMCSS priority against crackle on alt-tab.
- **Tests**: native unit tests under `libs/video/tests`, `runtime/*/tests` and `tests/`.

## `tj-asia.patch`

15th patch (applied after `tj-skip-intro.patch`, before `tj-ce-imports.patch`). Supports the Asian release (`TJ_REGION=AS`):
(`NPHA80203` PSN / `BCAS20233` disc, `TJ_REGION=AS`) without changing US/EU behavior
where it would differ:

- **CJK font fallback (`libs/font/cellFont.c`)**: under `TJ_REGION_AS` tries Traditional
  Chinese Windows faces (`msjh.ttc`, `msyh.ttc`, `simsun.ttc`, …) first, honours
  `TJ_FONT_FILE` (explicit path or a font file name in Windows' `Fonts` folder) on all
  releases, and borrows Hangul glyphs from a Korean companion face (`TJ_FONT_HANGUL_FILE`,
  else `malgun.ttf` / `gulim.ttc`) only when the primary face has no glyph.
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

16th and last patch (applied after `tj-asia.patch`). Selective imports from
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
