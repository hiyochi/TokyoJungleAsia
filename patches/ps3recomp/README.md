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

Keep `ps3recomp/` next to `tokyojungle/` (the CMake build looks for it there).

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

Applied last (after the 14 patches above) and supports the Asian release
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
- **`cellMsgDialog` SDK type/close semantics (`TJ_REGION_AS` only)**: masks the button field
  with `0x70` (so `0xA1` is OK), validates type bits, auto-answers button dialogs on the next
  sysutil poll, and keeps no-button dialogs open until `Close`/`Abort` (avoids the title's
  `cellMsgDialogClose` retry loop on `DIALOG_NOT_OPENED`).
