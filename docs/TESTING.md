# Testing and performance

Every result below comes from hands-on play unless it says otherwise.

## Play-tested

Every result here comes from someone actually playing the game, not from a script:

| Date | Session | Result |
|------|---------|--------|
| 2026-10-11 | Survival, busy areas | Map labels and text render correctly |
| 2026-10-12 | Survival, several runs | Menus and HUD fixed (they used to flicker or vanish) |
| 2026-10-13 | ~13 min Survival | 29-30 FPS in busy areas, no HUD loss, game saved normally |
| 2026-10-13 | ~22 min Survival | Exposed a rare command-ring deadlock (freeze), since fixed |
| 2026-10-13 | ~14 min full run | No freeze; game saved during play |
| **2026-10-14** | **2 h 10 min, 102 in-game years** | **30.0 FPS average, 99.7% of frames on time, no crash or freeze** |

Between the hands-on runs, every build was also checked with an automated hidden
run: boot, menus, into Survival, frame rate and error checks.

## VBlank source and texture write-watch A/B (2026-12-29)

Hands-on A/B on one machine and one display: i5-12600KF, RTX 3060 Ti, AOC 1920×1080 **60 Hz** monitor
(`[TJ-VBLANK-SOURCE] ... refresh_hz=60 divisor=1`), Asia v1.00 (`BCAS20233`), `scale=2` (2560×1440 internal)
→ `output_res=monitor` (1920×1080), `smoothing=3` (FSR 1), `sharpness=25`, `fullscreen=1` (`borderless`),
`output_res` resampling on. Each mode was launched directly against `engine/tokyojungle.exe` with the
launcher's full `recommended` environment and real saves, with `TJ_FLIP_TIMELINE=1` enabled (pure
timestamps, no thread sampling/suspension; ring of the last 1024 completed flips dumped on window close).
Per-second FPS uses `TJ-PERF` windows and frame intervals come from `TJ-PRESENT-INTERVAL` `durations_us`.

| Mode | `TJ_VBLANK_SOURCE` | `TJ_TEXTURE_WRITE_WATCH` | Result summary |
|---|---|---|---|
| `Base` | `display` (+ `TJ_PRESENT_PHASE=1`) | `1` | P50 interval 16.82 ms, P95 **19.71 ms**, P99 **23.73 ms**; 9 frames >50 ms (max **900.8 ms**); gameplay windows fluctuated between 51 and 60 FPS |
| `NoWatch` | `display` | **`0`** | 3D gameplay (`draws` ~350–450) locked at **17–24 FPS**, P50 interval **41.42 ms** (`watch_hits_total=0`, no `lp_*` reuse stats) |
| `QpcVblank` | `qpc` (env unset) | `1` | **28 of 29 gameplay seconds at 59–60 FPS** even with `draws` up to 567; P50 **16.68 ms**, P95 **17.49 ms**, P99 **19.69 ms**, 0 frames >100 ms (max 69.9 ms) |
| `Clean` | `qpc` (env unset) | **`0`** | Same write-watch slowdown: 3D gameplay **17–24 FPS**, P50 interval **43.21 ms** — vblank source made no difference with write-watch off |

Per-stage flip timings from `TJ-FLIP-TIMELINE` (last 1024 completed flips per run):

- `Base` (`display`): publish→take P50 0.01 ms, take→present P50 1.6 ms, **present→complete P50 11.77 ms / P95 14.95 ms / P99 15.48 ms**.
- `QpcVblank` (`qpc`): publish→take P50 0.0 ms, take→present P50 12.13 ms (presenter naturally paces Present to the QPC cadence), **present→complete P50 2.8 ms / P95 7.42 ms / P99 8.23 ms**.
- An earlier uninstrumented run with `display` also logged two `TJ-VBLANK-SOURCE event=fallback_no_tick_50ms` transitions (measured rate 48.5 / 49.5 MHz, `irregular=1`, then `event=resume` at 54.9 MHz), rebasing QPC cadence mid-session.

Conclusions that drove the code change:

1. On 60 Hz borderless DWM presentation, `display`-locked VBlank (`IDXGIOutput::WaitForVBlank` thread) left
   `present→complete` hovering near one refresh interval and intermittently missed 50 ms of display ticks,
   causing visible judder even when the GPU and CPU were far from saturated. `qpc` restored tight ~60 FPS pacing.
   Consequently `launcher.c` now defaults `[video] vblank_source` to `auto`: QPC on 60 Hz / non-60-multiple outputs
   and `display` only on 60-multiple >=120 Hz outputs (`divisor >= 2`, where `TJ_PRESENT_PHASE=1` applies).
   The `auto` selection table (60/59/75/144/165/120/180/240 Hz, explicit `qpc`/`display` overrides, `scale=1` no-op)
   is unit-tested in `tests/test_launcher_iso.c`; **120/240 Hz `auto` behavior was not play-tested on real high-refresh hardware**.
2. `TJ_TEXTURE_WRITE_WATCH=0` must stay off the user's optimization list: it disables clean-page snapshot reuse
   (`mode=reuse-clean-pages`), dropping 3D gameplay to ~22 FPS regardless of vblank source.
3. Runs were ~1–2 minute user-controlled sessions (not identical movement paths); comparisons use per-stage
   distributions and `TJ-PERF` gameplay windows rather than single-second averages that include loads or stalls.

## Frame pacing (2-hour run, 2026-10-14)

| Measure | Result |
|---------|--------|
| Gameplay frames | 219,510 over 7,310 s |
| Average frame rate | **30.0 FPS** (the game's native rate) |
| Frames on time (37 ms or less) | **99.7%** |
| Frames over 45 ms | 21 in two hours (first-sight shaders, area loads) |
| Median / 99th percentile frame time | 33.3 ms / 35.7 ms |

The day before, the same measurement gave 27 FPS with 26-29% of frames late.

## Asian release checks (`NPHA80203` / `BCAS20233`, `TJ_REGION=AS`) — 2026-12-28

Scripted verification runs (key-driven sessions with window captures and log inspection,
not a long human play-through), from `Tokyo Jungle (Asia) (Zh,Ko).iso` (`BCAS20233`, v1.00); `NPHA80203.iso` in the repo root was also verified to unpack to an identical-content `BCAS20233` v1.00 tree and run from `gamedata\NPHA80203` via `TokyoJungle.exe -play`:

| Check | Result |
|-------|--------|
| ISO extraction & decryption (`scripts/extract_iso.py` + RPCS3 `--decrypt`, no `.rap`) | `EBOOT.ELF` SHA-256 `3bd39981…`, `fix_import_slots.py` 318 names resolved (58 slots already right, 0 unknown), 18/18 SPU fingerprints matched and lifted/fused, `post_lift.py` 25/25 hooks applied |
| Address map (`tests/test_asia_region.py`) | All 578 vector-compare PCs map to the exact compare instruction and registers on the Asian ELF; Python and C tables match; `TJ_REGION_AS` `cellMsgDialog` semantics test passes |
| End-to-end build (`scripts/tj_build_all.ps1`) | Two clean builds (incl. fresh `ps3recomp` at `d7fff845` + 15 patches) produced `engine\tokyojungle.exe` and `TokyoJungle.exe`; `TokyoJungle.exe -play` started the game and exited cleanly (`rc=0`) |
| Boot, title and Survival (`TJ_SYSTEM_LANGUAGE=10`) | Booted to title at 60 FPS, loaded `lang/CH` data, intro CG rendered Chinese subtitle "人類，消失了。", Survival tutorial (`教學模式`) and playable city gameplay ran at ~57–60 FPS with no model spikes (18 lifted SPU programs working) and `cellFont` Chinese objective text ("在不被狼發現的情況下移動到指定的地點") rendered cleanly via `msjh.ttc` |
| Confirm button (`○`/`×`) | Cross (`Space`) did not confirm on the main menu; Circle (`F`) confirmed into Survival — native Asian `○` confirm |
| Korean (`TJ_SYSTEM_LANGUAGE=9`) | Loaded `lang/KO` (`clg_txtHAN.pac`); Hangul `cellFont` objective text ("늑대에게 들키지 말고 지정된 포인트까지 이동하라.") rendered cleanly via the `malgun.ttf` companion face |
| Saves and runtime errors | `BCAS20233-AUTO-` first save created atomically (`SYS-DATA` 228,832 bytes + `ICON0.PNG` + `PARAM.SFO`); zero `failed to sync file`, zero `cellMsgDialogClose` retry loop and zero unimplemented-import errors across sessions; graceful `WM_CLOSE` exits with code 0 |
| Launcher (`TokyoJungle.exe`) | Normal settings screen shows `PIC1.PNG` and `繁體中文` in the language selector; setup screen labels the disc `Asian disc release (BCAS20233).`, disables the `.rap` row ("License not required") and enables **Build the game** without a `.rap` |
| Launcher direct `.iso` input (`v0.1.1`, `tests/test_launcher_iso.py`) | Compiled C harness (`#include`s `launcher.c`, built with zig 0.14.1) passes: reads `PARAM.SFO` from synthetic ISO9660 images (with `;1` versions, sector-crossing records, `PS3_UPDATE` present) for `BCAS20233` / `NPHA80203` / `NPUA80523` / `NPEA00275`, rejects non-1.00 IDs and non-ISO `.iso` files, and passes on the real 2.34 GB `E:\game\Tokyo Jungle\Tokyo Jungle (Asia) (Zh,Ko).iso`; `auto_find_game_input` priority order verified across 4 layouts (same-dir ISO, parent-dir ISO with launcher in `app\`, extracted folder preferred over ISO, `gamedata\<name>` folder). Live GUI smoke (`zig cc -municode` release build): placed launcher in `.build\user_sim\app\` and ISO one level up → window auto-filled the ISO, showed `Asian disc release (BCAS20233). ISO: extracted automatically on build.`, `License: not required for this release` and an enabled green **Build the game** button; clean `WM_CLOSE` exit (`rc=0`) |

| Built-in live log viewer (`Build log` / `Logs` buttons) | Replaced external `ShellExecute` to Notepad with in-window read-only multiline `RICHEDIT50W` (`Msftedit.dll` `LoadLibrary`, `TM_PLAINTEXT`, `EM_SETBKGNDCOLOR` opaque dark background — plain `ES_READONLY EDIT` let stale sibling pixels bleed through; `RICHEDIT50W` verified clean in real-screen captures). Delta append by byte offset (`EM_REPLACESEL` under `WM_SETREDRAW` off + `RDW_ERASE` full repaint), UTF-8 cross-chunk carry + cross-chunk CRLF normalization (`prev_cr` state; fixed `\r`|\n split double-CR caught by unit test), BOM strip, file-truncation reset, 1s `WM_TIMER`, `FILE_SHARE_READ|WRITE|DELETE` read handle. Two entry points: setup `Build log` (`build.log`) and Play `Logs` (`stdout.log` tab + `build.log` / `stdout.log` / `stderr.log` tabs); tabs, `Back`/`Esc`, `Go to latest`, `Open folder` (Explorer folder open); enlarged window restores exact rect on return; build success/fail protocol and `--prepare` untouched. Unit tests: UTF-8 all split points + byte-by-byte + `log_should_follow`. Live GUI smoke (background writer appending 200 mixed Chinese/ASCII lines): BOM stripped, initial len 39, live growth while running, scroll position held at first_visible=10 across background appends (and second run 12→12, 9→9), `Go to latest` jumped to 173/203, tab switching OK, Esc/Back returned to exact original width (576px), clean `rc=0` exits. Bilingual real-screen screenshots verified (opaque dark box, active green tab highlight, YaHei/Consolas fonts, zero ghost pixels after opaque `STATIC` brush fix) |
| `build.log` openable during build (`Build log` → Notepad fix) | Root cause: `... \| Add-Content $Log` held `build.log` open with a reader-blocking lock for the entire pipeline (measured: 39/42 probes failed with `ERROR_SHARING_VIOLATION` (Win32 error 32) from t=0.75s to pipeline end — the whole compile). Replaced all pipeline `Add-Content` log writes in `tj_build_all.ps1` with `Add-LogStream` / `Write-LogLine` (`IO.FileStream` `FileShare.ReadWrite` + `AutoFlush` per line, closed via `Dispose` in `finally`/`end`) and updated `k_setup_ps1`'s `Log-Run` in `launcher.c` likewise. Added `ValueFromPipeline` to `Add-LogStream` (fixed via unit test). Regression `tests/test_log_sharing.py` (AST-loads real functions and runs `Run()`): 0 lock failures across live pipeline, lines visible while child still running. Live real-Notepad test (`notepad.exe build.log` launched mid-compile): opened cleanly with `build.log - Notepad` title, status bar `UTF-8`, content displayed up to current line, zero lock dialogs (screenshot verified); writer completed with `rc=0` |
| Launcher UI localization (English / Simplified Chinese) | `tests/test_launcher_iso.py` C harness verifies all 72 `StrId` entries are non-empty in both `g_str_en` and `g_str_zh`, exact `S_BTN_BUILD` strings, and `TJ_UI_LANG` > `launcher.ini [launcher] ui_lang` > Simplified-Chinese-Windows-auto priority. GUI smoke (`zig cc -municode`) with synthetic `BCAS20233` ISO: Chinese setup screen (`TJ_UI_LANG=zh`, Microsoft YaHei UI fonts, no tofu, layout clean), Chinese settings window via `launcher.ini` `ui_lang=zh` (shows `开始游戏` / `繁體中文` selector / checkboxes), English setup screen (`TJ_UI_LANG=en`), all clean `WM_CLOSE` `rc=0`. Protocol check: running with `TJ_UI_LANG=zh` on an already-built tree, `TokyoJungle.exe --prepare` still prints exact ASCII `progress 1 Already built` (`rc=0`). |

CE-import checks (2026-12-28): built cleanly via `tj_build_all.ps1` (16 patches applied from fresh `d7fff845`).
`tests/test_hle_diff.py` (23 tests) and `tests/test_ce_imports.py` (including `tests/test_audio_stereo.c` for
downmix/limiter and `make_imports_json.py`) pass. Live runs (`TokyoJungle.exe -play` and Survival gameplay):
clean `rc=0` exits with tracing off and on; `PS3_HLE_CALLTRACE` wrote valid `ps3-calltrace/1` JSONL consumed
by `hle_diff.py --imports --coverage`; `cellGcmGetLastFlipTime` deltas over 2.6167 s of gameplay advanced by
2,616,755 µs vs 2,616,702 µs wall (`t_us`), confirming microseconds; `cellSailPlayerBoot` `userParam`
(`0xB58970`) was echoed back in `event=2:1` `param1` and the game still reached 60 FPS 3D Survival (`教學模式`).
Long multi-year Survival runs, Story mode completion and v1.01 updated binaries were not tested on the Asian build.

FSR 1 / decoupled output checks (2026-12-28, 17th patch `tj-fsr1.patch`): clean-room `git apply` of all 17
patches from `$Patches` on fresh `d7fff845` succeeds (`tests/test_fsr1_shader.py`). FSR 1 shaders (`fsr_vs`,
`easu_ps`, `rcas_ps`, `blit_ps`) compile cleanly via `d3dcompiler_47.dll` `D3DCompile` with zero warnings;
CPU `FsrEasuCon` / `FsrRcasCon` constants verified. `rsx_d3d12_backend.c` and full `tokyojungle.exe` build
with `clang-cl` (MSVC) and `rsx_d3d12_backend.c` also builds with bundled `zig cc` (mingw-w64, 0 FSR warnings);
launcher builds with both `zig cc` and `clang-cl`. Live runs on an RTX 3060 Ti / 1920×1080 monitor (Asian
`NPHA80203`, `TJ_REGION=AS`) all exited with `rc=0` at 60 FPS: 720p internal -> FSR 1 to 1920×1080, 1440p
internal -> FSR 1 downsample to 1920×1080, 720p -> SMAA at 1080p output, and 720p -> linear resample
(`Smoothing=Off`); Survival tutorial gameplay screenshots showed clean grass/wolf edges and native 1080p
UI/FPS overlay. With `D3D12_DBG=1` + `D3D12_IQ=1` the D3D12 debug layer reported 0 errors (`sev=0`/`sev=1`)
and 0 barrier/hazard messages for FSR 1 frames. End-to-end launcher UI test (zh + en) verified the FSR 1
toggle button repaints green, selects `Full screen`, writes `smoothing=3`, saves `[video] fsr=1` on Play and
launches the game with FSR 1 active. The CI Python test gates (`test_hle_diff`, `test_log_sharing`,
`test_launcher_iso`, `test_launcher_update`) plus `test_ce_imports` and `test_fsr1_shader` all pass.

Bilingual F1/F2 overlay checks (2026-12-28, 18th patch `tj-overlay-zh.patch`): clean-room `git apply` of
all 18 patches on fresh `d7fff845` succeeds and matches the local trees byte-for-byte. `tests/test_overlay_zh.py`
compiles a `cellPad.c` harness via `zig cc`, verifies language priority (`TJ_OVERLAY_LANG` > `TJ_UI_LANG` >
`TJ_OPTIONS_FILE` `ui_lang`), verifies every registered option label/help and all action labels have Chinese
translations, and renders real 1024×640 GDI bitmaps for Chinese/English Options & Controls (Xbox and PS hints).
Original `tests/pad_slots/main.c` harness also compiles and passes (`pad_slots: ok`). Live game runs on the
patched `engine/tokyojungle.exe` (`rc=0` both) confirmed Chinese F1 (`游戏选项`) and F2 (`按键设置`) pages and
forced-English F1 (`TJ_OVERLAY_LANG=en`) render sharply with Microsoft YaHei / Segoe UI without text clipping.

Post-render resampling channel checks (2026-12-28, 19th patch `tj-output-resample.patch`): clean-room `git apply`
of all 19 patches on fresh `d7fff845` passes; `tests/test_output_resample.py` verifies `tj_output_parse_wh_str`
bounds via a compiled C harness, Catmull-Rom weight sums (== 1) and 1:1 identity, and full patch order.
Launcher builds cleanly with both `zig cc` and `clang-cl`; game `tokyojungle.exe` builds and runs on an RTX 3060 Ti:
1) ini-only `[video] output_res=1920x1080` (no `TJ_OUTPUT_*` env), Smoothing Off -> Catmull-Rom bicubic pass
   `(1280x720 -> 1920x1080)`, borderless 1920×1080 1:1, D3D12 debug layer 0 `sev<=1` errors, `rc=0`;
2) windowed `TJ_OUTPUT_RES=2560x1440` + FSR 1 -> back buffer 2560×1440 while window client auto-fits work area to
   1765×993 (16:9 preserved), `rc=0`;
3) internal 3x (`TJ_RENDER_SCALE=3`, 3840×2160) on a 1080p monitor with `TJ_OUTPUT_RES=1920x1080` + FSR 1 ->
   `3840x2160 -> 1920x1080` pass recorded, `rc=0`;
4) custom `TJ_OUTPUT_RES=1600x900` (×1.25 ratio) + SMAA -> exact 1600×900 window client and back buffer, full frame
   centered without corner cropping, `rc=0`. Launcher GUI test: Output resolution selector steps through presets
   via Left/Right, saves `output_res=1920x1080` to `launcher.ini` on Play, launches the game into the 1920×1080
   resampling channel at 60 FPS, and closes cleanly (`rc=0`).

Ultrawide / aspect-preserving output checks (2026-12-28, 20th patch `tj-ultrawide-output.patch`): clean-room apply
of all 20 patches on fresh `d7fff845` passes (`tests/test_ultrawide_output.py`). Six live GPU runs at target
3440×1440 from 1280×720 internal in a fitted 21:9 window (client 1904×797) all exited `rc=0`:
- FSR 1 + RCAS, FSR 1 EASU-only (`sharpness=0`), Catmull-Rom bicubic (`Smoothing=Off`), SMAA and FXAA all computed
  `inner 2560x1440 at +440,+0 inside 3440x1440` and measured identical screenshot content spans (`content=[243..1660]`,
  fraction `0.7447` vs theoretical `2560/3440 = 0.7442`) with pure-black side bars (`max RGB sum` = 0 on both sides).
  FSR-only and EASU-only screenshots matched pixel placement (verifying `c3.zw` EASU origin plumbing).
- Bicubic with `D3D12_DBG=1` + `D3D12_IQ=1` reported 0 `sev<=1` errors (clear-to-black bars + inner draw).
- `TJ_OUTPUT_ASPECT=stretch` filled the whole target (`inner 3440x1440`, measured span `[0..1903]`, fraction 1.0000).

GPU checks for experimental Hor+ (2026-12-28, 21st patch `tj-horplus.patch`)
confirmed the default fit behavior (`horplus=0`, target 3440×1440 still
logs `aspect-fit inner 2560x1440 at +440,+0` and uses pillarbox, `rc=0`). With `[video] horplus=1` (no manual
`output_aspect`) at target 3440×1440: log shows `[tj-horplus] active (experimental): k=0.7442 (internal 1280x720
-> target 3440x1440), full present stretch engaged` and FSR 1 pass into `inner 3440x1440` (no pillarbox);
screenshot at gameplay shows dog at identical natural proportions as the unstretched 16:9 picture while extra
world (truck rear + tail lights on right, street/grass extension on left) fills the 21:9 width with clean
full-width letterbox bars; with `D3D12_DBG=1` + `D3D12_IQ=1` D3D12 errors `sev<=1` = 0 (`rc=0`). With `TJ_HORPLUS=1`
and 16:9 target 1920×1080 Hor+ does not activate (no `[tj-horplus]` log, normal 1080p pass, `rc=0`).
Repeat the visual comparison with the Asian build at 1280×720 internal and FSR 1.
Use a window with 3440×1440 output and Hor+ off as the control. Enable Hor+ and
repeat at 3440×1440 and 5120×1440. Check the target size in the log because the
desktop may scale the window. The two active runs reported k=0.7442 and k=0.5000.
Watch the moving title clouds near the right edge. The previous vertical seam was
absent at both widths after classifying adjacent tiles by span and depth.
Enter Survival and watch the opening tutorial pan toward the blue car. Compare
the crosswalk and the rightmost dog as the camera moves. The dog previously disappeared
near the original 16:9 edge while its shadow stayed visible. After regenerating
`geometryjob17`, verify that the dog itself remains visible beyond that edge.
Measure the edge at the client center plus `client_height × 8/9`, excluding window chrome.
In the 1904-pixel-wide client, the dog was still fully visible 175 pixels past the edge
at 3440×1440 and 251 pixels past it at 5120×1440. These are sample positions in the
scaled window. The two output resolutions were confirmed in the FSR 1 log.

`tests/test_horplus.py` checks patch order and clean application of all 21 patches.
With Zig available it compiles the renderer functions and generated SPU hook together
and checks draw classification, scale sharing, inactive cases and shadow-pass exclusion.

### Opt-in HQ rendering enhancements (2026-12-28)

- Added the 22nd patch `patches/ps3recomp/tj-hq-enhancements.patch` (all options default to off/neutral).
- `cmake --build build-clang --target tokyojungle -j 8` built and linked cleanly with Clang 23.1.7.
- `git apply --check patches/ps3recomp/tj-hq-enhancements.patch` succeeded on top of the 21-patch baseline.
- `tests/test_hq_enhancements.py` (3/3 OK) compiled all 5 HLSL entry points (`fsr_vs`, `easu_ps`,
  `rcas_ps`, `blit_ps`, `postfx_ps`) via `d3dcompiler_47.dll`, verified patch registration, and ran
  a compiled C DDS dump/replace/negative-cache round-trip test for `libs/video/rsx_tex_override.h`.
- Existing video regressions remained green: `test_fsr1_shader.py` (4/4), `test_overlay_zh.py` (2/2),
  `test_output_resample.py` (2/2), `test_ultrawide_output.py` (2/2), and `test_horplus.py` (4/4).
- Live in-game smoke check (`2026-12-28`, `TokyoJungle.exe -play` with relative
  `[paths] game=gamedata\NPHA80203`, `scale=2`, `output_res=monitor`, `aniso=16`,
  `lod_bias=auto`, `shadow_scale=2`, `backbuffer_10bit=1`, `smaa_ultra=1`, `post_sharp=25`,
  `color_grade=1`):
  - Caught and fixed a real D3D12 bug when `backbuffer_10bit=1` (`R10G10B10A2_UNORM`):
    `render_frame` previously attempted a raw `CopyTextureRegion` from the `R8G8B8A8_UNORM`
    display surface into the `R10G10B10A2_UNORM` swap chain, failing `command-list close` with
    `E_INVALIDARG (0x80070057)`. Skipping the raw copy when swap-chain format != `RGBA8`
    (and routing `display_history_commit` + fallback blit through the display surface / shader)
    eliminated the error completely.
  - After rebuilding, live run reached the **Crispy's!** logo cleanly at **60.00 FPS**
    (`2560x1440 (2x)` internal -> `1920x1080` monitor output, `1765x993` window client) with
    `HALT_OR_CMD_ERR_COUNT=0` and clean `WM_CLOSE` exit:
    - `[tj-hq] 10-bit swap chain active (R10G10B10A2_UNORM)`
    - `[tj-hq] shadow map scale: 2x`
    - `[tj-hq] forced anisotropic filtering: 16x`
    - `[tj-hq] mip LOD bias delta: -0.500`
    - `[tj-hq] SMAA preset: ULTRA` and `[tj-smaa] first SMAA present pass recorded (2560x1440)`
    - `[tj-fsr1] ready` and `[tj-hq] first post-FX pass recorded (rcas=25% grade=1)`
  - Standalone `offrt_scale=2`, `tex_dump`/`tex_replace` live gameplay capture, and full
    in-game visual inspection of Survival shadows remain to be checked interactively.

### GitHub Actions release (`v0.1.0`, 2026-12-28)

- Workflow `.github/workflows/release.yml` (`Release`) builds the `scripts/make_release.ps1` bundle on
  `windows-latest` and runs pre-publish gates: pure-Python tests, game/copyrighted filename blacklist
  scan (0 hits), `COMMIT` and 16-patch `.tj-patched` checks, bundled Python `-I` imports and a real CMake
  + bundled zig 0.14.1 build of `ps3recomp_runtime` (`TJ_REGION=AS`).
- The first run's post step failed on an unnecessary pip cache folder after the release itself had already
  been created; a second re-run hit a stalled `gh release upload --clobber` stream (which deletes the old zip
  before uploading). Uploads now use a process-level timeout + 3 retries and swap temporary-named assets in
  by `PATCH` rename after byte-size verification. The next run
  ([run 52164097704](https://github.com/hiyochi/TokyoJungleAsia/actions/runs/52164097704)) finished with
  **all 13 steps `success`**.
- Independently re-downloaded `TokyoJungle-Recomp-v0.1.0-Windows-x64.zip` from the published Release:
  size `221,268,596` bytes, SHA-256 `ef5611bd77189d99db924c34ffceb8581aa903a3d52ed8cca5f6f2ac93b67dd2`
  matches `SHA256SUMS.txt` and GitHub's asset digest. Inside, `source/tokyojungle/COMMIT` equals the commit
  tagged by `v0.1.0` (`06d2708627339a9f7b636e592d86f3e082da6dbd`), and all 28,192 entries contain zero game
  files (`EBOOT*`, `tj.edat`, `PARAM.SFO`, `*.iso`, `*.rap`, `*.elf` all absent).

## How it got here (September → October 2026)

- **Renderer.** Prefix replay with GPU ownership, plus early texture-label publication with a batch cap.
- **HUD.** 384 texture slots; the HUD used to vanish when 96 ran out.
- **Long-session freeze.** A 4096-entry vertex-shader cache with a hash index replaced a cache that filled up after about 13 minutes and froze the game.
- **Anti-aliasing.** The PS3's SPU MLAA job, the biggest single slowdown, is skipped and replaced by a host FXAA pass.
- **Shader hitches.** An on-disk shader cache and background shader compiling cut the worst first-sight hitch from 678 ms to 161 ms. Vertex conversion runs on 8 threads.
- **Command ring.** A libgcm-style FIFO recycle fixed a deadlock in very large frames.
- **Guest hot paths.** Environment checks that ran thousands of times a second are now cached. That removed almost all of the remaining late frames.
- **Window.** Alt no longer freezes the game, and closing the window ends the game cleanly, waiting for any save in progress.
- **PC controls.** An in-game Controls screen (F2) rebinds every key, mouse button and controller button.

### Recomp Achievements bridge (2026-12-28, RTX 3060 Ti)

Recomp Achievements SDK pinned at commit `493eca89f4951a6055008bcdba83e00ed39aeae5` (`third_party/recomp-achievements/`,
RetroAchievements part disabled). Verified at three levels:

1. **Offline unit & Windows named-pipe protocol test** (`tests/test_recomp_achievements.py`, 4 tests, also run in CI's
   launcher test step with zig):
   - `src/tj_trp.h` parses the real `gamedata/NPHA80203/TROPDIR/NPWR01344_00/TROPHY.TRP`: 13 trophies in order 0..12,
     grades `0:'G'`, `1..3:'S'`, `4..12:'B'` (no platinum, id 0 is Gold), Traditional Chinese `TROP_10` (`叢林之王`,
     `全球首次亮相`), Korean `TROP_09` (`정글 킹`), English `TROP.SFM` (`King of the Jungle`, `World Debut`), numeric XML
     entity `&#x0a;` decoded and whitespace normalized; malformed magic/short header rejected safely.
   - Production `src/tj_achievements.cpp` linked with the real `rl_achievements` SDK sources (zig C/C++), with stub
     ps3recomp originals and `ps3_hle_register_ctx`, talking to a Python `ctypes` Windows named pipe server over
     `RL_SESSION`:
     - `hello` has `console: "ps3"`, `sdk: 1`, `memory: false`, no `game` field; `native_list` carries 13 entries with
       Chinese titles and `gamerscore` 40/15/5 (mapping to 25/10/5 points via launcher's `gamerscore_points`).
     - Saved trophy `9` in `NPWR01344.json` is reported as `native` with `earlier: true` after `RegisterContext` hook.
     - Live unlocks of `12` and `0` are reported without `earlier`; `0` is not filtered as platinum; a runtime return of
       `ALREADY_UNLOCKED` (`0x8055160A`) emits no `native` message; `ctx->gpr[3]` return code and guest EA in the
       `platinumId` pointer slot pass through unchanged.
     - Standalone mode (no `RL_SESSION` / `RL_ACH_TEST`, with `TJ_ACH_TEST_UNLOCK` deliberately set) starts no worker
       thread and never touches the pipe.
   - `tools/achievements/ps3-native-list.json` structure verified (13 items, one `win` at id 1, `bonus` only on online id 10,
     all points in 5/10/25) and byte-identical to `scripts/gen_achievement_list.py` output.
2. **Real game in official Test Mode** (`engine/tokyojungle.exe` with `RL_ACH_TEST=tools/achievements/ps3-native-list.json`,
   `RL_ACH_TEST_LOG=<tmp>`, `TJ_ACH_TEST_UNLOCK=0,9`, isolated `TJ_TROPHY_DIR` pre-seeded with unlocked trophy `4`):
   - Game exit code 0 on clean window close. Stderr logs `loaded 13 trophies ... (lang=10)` and
     `[tj-ach] Recomp Achievements started (RL_ACH_TEST, 13 trophies defined, console ps3)`, and real in-game
     `sceNpTrophyRegisterContext` hit our HLE hook and reported saved trophy 4:
     `Native achievement 4 (already had it: kept, never Ranked)` in `RL_ACH_TEST_LOG`.
   - `RL_ACH_TEST_LOG` also records `List: 13 achievements, memory rules running: 0` (no list problems), `Native list: 13 achievements`,
     `Native achievement 0` and `Native achievement 9`.
3. **Real game standalone** (no `RL_SESSION`, no `RL_ACH_TEST`, `TJ_ACH_TEST_UNLOCK=0` set to test the double guard):
   - Exit code 0; zero `[tj-ach]` log lines; no `rl_achievements_test.log` written; original `[sceNpTrophy]` HLE runs normally.

Both `clang-cl` (full `tokyojungle` link) and `zig` MinGW (objects + `rl_achievements.a`) compile cleanly. Launcher rebuilt
with `TJ_TROPHY_DIR=engine\savedata\trophies` (`saves` entry `{install}/engine/savedata` already backs this up).
**Not yet tested in a real RecompLauncher client session or against Recomp Achievements servers**: the fork is now
listed as `tokyojungleasia` (`https://recomplauncher.com/game/tokyojungleasia`), but a store-installed session and
live score submission have not been run yet. Public hosted-list check on 2026-12-30 (`/api/ach.php?a=game&game=tokyojungleasia`)
returned only 11 entries (ids 1–9, 11, 12; 70 points), missing trophy `0` and `10` and with `can_beat: false`.

The August-September development notes are kept in
[docs/HISTORY-2026-09.md](HISTORY-2026-09.md). They cover the boot, the stalled
game-clock counter and the first frames.
