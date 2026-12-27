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

The August-September development notes are kept in
[docs/HISTORY-2026-09.md](HISTORY-2026-09.md). They cover the boot, the stalled
game-clock counter and the first frames.
