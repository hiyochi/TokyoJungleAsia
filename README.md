# Tokyo Jungle Recomp

**English** | [简体中文](README.zh-CN.md)

<p align="center"><a href="https://recomplauncher.com/game/tokyojungleasia"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a></p>

<p align="center"><i>The badge above is this fork's own RecompLauncher store entry (Asian, US and EU v1.00). Prefer a standalone folder without RecompLauncher? Use this fork's <a href="https://github.com/hiyochi/TokyoJungleAsia/releases/latest">GitHub Releases</a> — see <a href="#about-this-fork-tokyojungleasia">About this fork</a> below.</i></p>

A native Windows port of **Tokyo Jungle** (PS3, 2012), made by **static recompilation** with
[ps3recomp](https://github.com/sp00nznet/ps3recomp). The game's PowerPC code (PPU) and its 18 SPU
programs are translated to C/C++ and compiled on your PC. A native runtime stands in for the PS3's
system software, sound and input, and the PS3's graphics (RSX) run on Direct3D 12. Nothing is
emulated at run time.

## About this fork (TokyoJungleAsia)

This repository is a **fork of [sumeriangod/TokyoJungleRecomp](https://github.com/sumeriangod/TokyoJungleRecomp)**
maintained by [hiyochi](https://github.com/hiyochi). Everything below the intro bullets (title screen,
controls, 2K/4K, SMAA, launcher's normal options, etc.) comes from that upstream project and stays
supported for the US (`NPUA80523`) and European (`NPEA00275`) PSN releases. **What this fork adds on top:**
(简体中文说明请直接看 [README.zh-CN.md](README.zh-CN.md).)

**Quick links:**
[Get it on RecompLauncher](https://recomplauncher.com/game/tokyojungleasia) ·
[Download latest Release](https://github.com/hiyochi/TokyoJungleAsia/releases/latest) ·
[简体中文 README](README.zh-CN.md) ·
[Asia input hashes](docs/GAME_INPUT_HASHES.md) · [HLE trace / RPCS3 diff guide](docs/HLE_TRACE_DIFF.md)

| Fork addition | What you get |
|---|---|
| **Asian release support (`TJ_REGION=AS`)** | Supports Asian PSN (`NPHA80203`) and Asian disc (`BCAS20233`) **v1.00** (`APP_VER 01.00`), which share the same decrypted `EBOOT.ELF` (SHA-256 `3bd39981ea90…36c3`). Also handles repackaged disc ISOs whose file name says `NPHA80203.iso` but whose internal `PARAM.SFO` says `BCAS20233` (both IDs map to `AS`). Updated 1.01/1.02 executables are rejected by the SHA-256 check. |
| **No `.rap`, no `tj.edat` for Asia** | The Asian disc `EBOOT.BIN` is a disc SELF that RPCS3 decrypts **without any license file**, and assets live directly under `USRDIR/DATA` with **no `tj.edat`**. The build script, `fix_import_slots.py` (0 slot changes needed for AS) and `launcher.ini` logic all treat `.rap` and `tj.edat` as US/EU-only. |
| **Traditional Chinese & Korean text, no missing glyphs** | Asian data ships `lang/CH` (Traditional Chinese) and `lang/KO` (Korean) only. The launcher's **Language** selector adds `繁體中文` (`CELL_SYSUTIL_LANG_CHINESE_T` = 10, default on Chinese Windows) and `한국어` (9). `cellFont` system fallback under `TJ_REGION_AS` tries Microsoft JhengHei (`msjh.ttc`) first, then `msyh.ttc`, `simsun.ttc`, and borrows missing **Hangul** syllables from a Korean companion face (`malgun.ttf` / `gulim.ttc`). Override with `TJ_FONT_FILE` / `TJ_FONT_HANGUL_FILE`. |
| **Native Asian console behaviour** | `○` (Circle) confirms in menus by default (keyboard `F`; `Space` / Cross does not confirm). Switch to `×` with `[game] enter_button=1` in `launcher.ini` or `TJ_ENTER_BUTTON_ASSIGN=1` (read in `cellSysutilGetSystemParamInt` for `ENTER_BUTTON_ASSIGN`; language is likewise read there for `CELL_SYSUTIL_SYSTEMPARAM_ID_LANG` via `tj_system_language()`). |
| **Disc reads straight from extracted folder** | `PS3_HDD_GAME_ALIASES` (set to `NPHA80203,BCAS20233`) plus VFS path mappings resolve `/dev_hdd0/game/NPHA80203` and `/dev_hdd0/game/BCAS20233` onto the extracted game root, so the disc's HDD-install check passes without installing ~2 GB. Save directory prefix is `BCAS20233-AUTO-` (matching the game's embedded prefix) with atomic save transactions. Also fixes read-only `fsync` returning `EBADF` (`failed to sync file`), reports 64 GB free HDD space in `cellGame` checks, and applies SDK-correct `cellMsgDialog` type/close semantics (`TJ_REGION_AS`) that eliminate `DIALOG_NOT_OPENED` close loops. |
| **ISO & folder-friendly build and setup UI** | The launcher itself works straight from a disc **`.iso` or an extracted folder** (`v0.1.1+`): clicking **Game ISO or folder** lets you pick either one, and on startup it auto-fills an extracted folder next to the launcher (including `gamedata\<name>`) or an `.iso` next to the launcher or one folder above it. It reads `PARAM.SFO` directly out of the ISO9660 image in C to label `NPHA80203` / `BCAS20233`, shows `License not required` and enables **Build the game** without unpacking anything by hand (and remembers the extracted folder via `launcher.ini` for future launches). Underneath, `scripts/extract_iso.py` (stdlib Python) pulls `PS3_GAME` into `gamedata\<iso name>` (skipping `PS3_UPDATE` and stray root PKGs), and `scripts/tj_build_all.ps1` accepts `-Iso <file>`, `-Game <dir-or-.iso>` (game folder, `PS3_GAME`, outer `PS3_GAME` parent or `.iso` file), `-Ps3Recomp <dir>` and `PS3RECOMP_DIR` / `PS3RECOMP_TOOLS` env overrides. It always updates `launcher.ini` `game=` to the resolved folder, caps parallel compile jobs by RAM, and adds a Windows SDK lib fallback for sandboxed shells. |
| **GitHub Actions prebuilt release bundle** | `.github/workflows/release.yml` builds the self-contained one-click build bundle (`TokyoJungle-Recomp-<version>-Windows-x64.zip` + `SHA256SUMS.txt`) via `scripts/make_release.ps1`. Zip brings the launcher, this source tree, pinned `ps3recomp` with all **24 patches** applied, and portable zig 0.14.1, CPython 3.12 (with `requirements.txt`), CMake, Ninja and FFmpeg 9.1 — **no Visual Studio, Git or winget needed** on the player's PC, and **no game data inside**. Release gates before publishing: pure-Python tests, copyrighted-filename blacklist scan, `COMMIT` / patch-stamp checks, bundled Python `-I` import test, and a real CMake + bundled-zig compilation of `ps3recomp_runtime` (`TJ_REGION=AS`). |
| **Fixes & tools from `dysasm/ps3recomp-ce`** | Patch #16 `tj-ce-imports.patch` ports standalone CE fixes without replacing SPURS / draw engine / pacing: proper ITU-R 7.1 downmix + 1 ms lookahead peak limiter (the game opens an 8-channel port; `AUDIO_DOWNMIX=0` / `AUDIO_LIMITER=0` opt out), WASAPI `GetService`/`Start` failure cleanup so streams reopen cleanly, `cellGcmGetLastFlipTime` in **microseconds** from the same clock as `sys_time_get_system_time` (verified live within ~53 µs over 2.6 s), and Sony's default GCM FIFO word sizes (`cmdSize/4`, `0x2000`). Also adds opt-in HLE / syscall JSONL tracing (`PS3_HLE_CALLTRACE`, renamed from CE's `PS3_CALLTRACE` to avoid colliding with the loader's legacy indirect-call counter) and the full RPCS3 differential toolkit under `tools/hle_trace/` (including `make_imports_json.py` for retail EBOOTs). |
| **SAIL `userParam` callback fix** | Found by running the new live HLE tracer on the title: `cellSailPlayerBoot` receives a non-zero `userParam` (the player's wrapper object), which `PLAYER_CALL_COMPLETED` was dropping. `src/main.cpp` now echoes `userParam` back in callback `param1` for `Boot` / `OpenStream` / `CloseStream` / `Start` / `Stop`, as Sony's `libSail` does. |
| **Unified multi-region address tables & tests** | `scripts/tj_region.py` and `src/tj_region.h` hold matching `AS_SHIFTS` / `AS_EXACT` and `TJ_TOC_OFF()` tables (`src` hardcoded guest addresses and TOC offsets are wrapped in `TJ_ADDR` / `TJ_TOC_OFF`). Cross-checked: all **578** vector-compare PCs map to the exact instruction + registers on the Asian ELF, C and Python tables agree, and 18/18 SPU fingerprints match. New tests: `tests/test_asia_region.py` (incl. compiled AS dialog test), `tests/test_ce_imports.py`, `tests/test_hle_diff.py`, `tests/test_audio_stereo.c`. |

![Tokyo Jungle running natively, the title screen](assets/title-screen.gif)

- **US and European PSN releases**: North America and Europe, with the European release's 13 languages
  (Italian, French, German, Spanish...) and a language choice for both
- **Asian release (this fork)**: Asian PSN (`NPHA80203`) and Asian disc (`BCAS20233`) v1.00, with
  Traditional Chinese and Korean text, CJK font fallback plus a Korean glyph companion face, and
  no `.rap` license file or `tj.edat` needed
- **60 FPS, 2K and 4K, with FSR 1**: SMAA, FXAA or **AMD FSR 1** (EASU spatial upscale + RCAS sharpening) smoothing/upscaling and an FPS counter
- **Recomp Achievements bridge (experimental)**: when launched through [RecompLauncher](https://recomplauncher.com), reports the game's **native PS3 trophies** (13 in the Asian set) to Recomp Achievements for unlock toasts, Beaten/Mastered and profiles (see [Recomp Achievements](#recomp-achievements-experimental))
- **PC controls**: keyboard, mouse buttons, Xbox and PlayStation controllers, remappable in the
  game; menus show your keys instead of PS3 buttons
- **Safer saves**: a save that fails keeps the previous one
- **Built with a double-click**: the launcher builds the game from your copy with the tools in the zip

Tokyo Jungle was a digital-only PS3 exclusive whose studios are gone, and the PS3 store is closing.
This project started as a fork of [SilvioDiaz/tokyojungle](https://github.com/SilvioDiaz/tokyojungle),
the port started by [sp00nznet](https://github.com/sp00nznet), and is now developed on its own: see
[Credits](#credits).

> **Made with AI.** Upstream's changes (the European release, the launcher, 4K, the in-game options,
> SMAA and the build) were written by an AI agent (Claude), directed and play-tested by a person.
> This fork's Asian support, CE-import integration, CI workflow and documentation were likewise written
> with AI assistance and verified by automated tests and scripted on-device runs.

> **You need your own copy of the game.** This repository contains no game data: no code, assets,
> text or license files from Tokyo Jungle. You point the launcher at your own copy, and everything
> made from it is generated on your machine.

## Play it

You need Windows 10/11 (64-bit), about 10 GB free, and **your own copy** of Tokyo Jungle, v1.00
(without the 1.01 update): the North American (`NPUA80523`) or European (`NPEA00275`) PSN release
with its license file (`.rap`), or the Asian release (`NPHA80203` PSN / `BCAS20233` disc), whose
disc `EBOOT.BIN` decrypts through RPCS3 **without a `.rap`** and has no `tj.edat`.

**In RecompLauncher (easiest):** open this fork's [RecompLauncher store page](https://recomplauncher.com/game/tokyojungleasia)
(**Tokyo Jungle Recomp (Asia)** by `hiyochi`) and press Set Up. Don't confuse it with upstream's `tokyojungle`
(`SilvioDiaz`) or `tokyojunglerecomp` (`sumeriangod`) entries. RecompLauncher handles setup, settings, updates and save backups.

**Standalone prebuilt bundle (no RecompLauncher needed):** get
`TokyoJungle-Recomp-<version>-Windows-x64.zip` from this fork's
[Releases page](https://github.com/hiyochi/TokyoJungleAsia/releases/latest) (you can verify it with
`SHA256SUMS.txt`). Do **not** use upstream's prebuilt zip for Asia — the packages on
[upstream's releases page](https://github.com/sumeriangod/TokyoJungleRecomp/releases) only support US/EU.

This fork's zip is the self-contained one-click build bundle described in
[About this fork](#about-this-fork-tokyojungleasia). Its entries (`TokyoJungle.exe`, `source\`, `tools\`,
…) sit at the root of the zip, so Windows' **Extract All…** unpacks them into a new subfolder named after
the zip — that's fine (see step 2 below). For example, if you put the zip and your ISO in
`E:\game\Tokyo Jungle`:

```powershell
Expand-Archive -LiteralPath "E:\game\Tokyo Jungle\TokyoJungle-Recomp-*.zip" -DestinationPath "E:\game\Tokyo Jungle\app"
```

Then either use the GUI (steps 1–4) or run one PowerShell command with `-Bundled` (below):

1. **Start `app\TokyoJungle.exe`** (double-click it, or run `.\TokyoJungle.exe` inside `app`).
2. **Game ISO or folder:** you can pick a disc **`.iso`** directly — no manual extraction needed — or an
   extracted folder (`PARAM.SFO` and `USRDIR` inside, a `PS3_GAME` folder, or its parent). Click the button
   to choose **Choose a game ISO (.iso)…** or **Choose an extracted game folder…**.
   In `v0.1.1+` the launcher also **fills this in automatically** when an extracted folder sits next to it
   (including `gamedata\<name>`), or an `.iso` sits next to it or one folder above it — so the layout above
   (zip unpacked into `app\`, ISO in `E:\game\Tokyo Jungle`) is pre-selected for you.
3. **License:** for the Asian release the launcher shows `License: not required for this release` and
   skips `.rap` completely. For US/EU `.iso` or folders it finds your `.rap` next to the image/folder, one
   folder above, next to `TokyoJungle.exe`, or in RPCS3 (see
   [Troubleshooting](#troubleshooting)); otherwise add it with the License button:
   `UP9000-NPUA80523_00-TOKYOJUNGLE00001.rap` (North America) or
   `EP9000-NPEA00275_00-00000020120613AR.rap` (Europe).
4. **Build the game** and wait. The build unpacks an `.iso` (to `gamedata\<iso name>` inside the launcher's
   folder), decrypts and compiles it. The first build takes **5–30 minutes**; the window shows the step it
   is on. When it's done, the normal [launcher window](#the-launcher) appears: pick the resolution and
   press **Play**.

**Straight from PowerShell on the release zip (skip the GUI and manual ISO extraction):**

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File "E:\game\Tokyo Jungle\app\source\tokyojungle\scripts\tj_build_all.ps1" `
  -Root "E:\game\Tokyo Jungle\app" -Bundled -Iso "E:\game\Tokyo Jungle\Tokyo Jungle (Asia) (Zh,Ko).iso"
```

- **Always pass `-Bundled`** when running `source\tokyojungle\scripts\tj_build_all.ps1` from a release zip:
  it tells the script to use the zip's `tools\` and pre-patched `source\ps3recomp` and not to install
  anything with winget/Git. Omitting it runs the source-checkout path (which wants Git, LLVM and Visual
  Studio Build Tools via winget). Also pass `-Root` = the extracted zip root (the folder containing
  `tools\` and `source\`) — `engine\`, `TokyoJungle.exe` and `launcher.ini` end up there.
- `-Iso` points to your `.iso`; `-Game` also accepts an `.iso` file, an extracted game folder or `PS3_GAME`.
- RPCS3: without `-Rpcs3`, the script checks `C:\Emulator\PS3\rpcs3.exe`, `%ProgramFiles%\RPCS3\rpcs3.exe`
  and `.build\rpcs3\rpcs3.exe`, and otherwise downloads an isolated portable RPCS3 into `.build\rpcs3`
  (it does not touch an RPCS3 installed elsewhere such as `D:\shiro\rpcs3`). If you pass
  `-Rpcs3 <path-to-rpcs3.exe>`, that RPCS3 runs in its own folder and writes its `log\` / `dev_hdd0\`
  there; copy RPCS3 into `.build\rpcs3` first if you want your main emulator directory left untouched.

To build straight from a source checkout with an `.iso` instead,
see [Building directly from an ISO](#building-directly-from-an-iso-or-powershell-this-fork) below.

**Updates (built-in check and one-click self-upgrade for standalone release bundles):** when the
launcher window is shown, `TokyoJungle.exe` checks `hiyochi/TokyoJungleAsia` GitHub Releases in the
background (never blocks launch on network; set `[launcher] check_updates=0` in `launcher.ini` to turn
this off). If a newer official release tag is found, the **Updates** button turns into a green
**Update now** button and a status line shows the new version. Click it (or click **Updates** to check
on demand) to download the release zip, verify it against the release's `SHA256SUMS.txt` with SHA-256,
unpack it into `.build\` staging, replace only release-managed entries (`source`, `tools`,
`TokyoJungle.exe`, `recomplauncher.json`, `LICENSE`, `THIRD-PARTY.txt`, `version.txt` — with rollback if
any step fails) and restart the launcher. A progress window shows download/verify/extract progress and
can cancel before installation starts. Saves (`engine\savedata`), `launcher.ini`, `controls.ini`, shader
cache, `gamedata\` (extracted ISOs), `.iso`/`.rap` files and `.build` caches are left untouched; after the
restart the launcher compares `engine`'s content fingerprint and skips rebuilding for launcher-only
releases (showing **Build the game** only when engine inputs changed; saves and settings stay). Run `TokyoJungle.exe --check-update` to force the window
open and check even when "start directly" is enabled. Upgrade logs go to `logs\launcher-update.log`.
**Update check anti-403 and optional token auth:** for the default official feed, version detection
first reads the HTTP 302 `Location` of `https://github.com/hiyochi/TokyoJungleAsia/releases/latest`
(a web redirect, **not** GitHub's REST API, so it consumes none of the 60 req/h unauthenticated
per-IP API quota that shared proxy/VPN exit IPs often exhaust into `HTTP 403`) and constructs official
`github.com/.../releases/download/<tag>/` zip and `SHA256SUMS.txt` URLs from the validated tag. If that
fails (unless cancelled by the user), it falls back to the REST JSON API and, when set, sends
`GH_TOKEN` or `GITHUB_TOKEN` (in that priority order) as a `Bearer` token (5,000 req/h token quota).
**Token safety:** the `Authorization` header is attached **only** on HTTPS requests whose host is
exactly `api.github.com` — never on redirects to `github.com` HTML/downloads, CDN hosts
(`objects.githubusercontent.com`), loopback test servers, or non-HTTPS URLs — and is never logged.
Also fixed a WinHTTP bug where `WINHTTP_DISABLE_REDIRECTS` was set on the session handle and ignored:
it is now set per request handle, so manual redirect handling and cancel checks are authoritative.
On non-200 API responses, the error log records `x-ratelimit-remaining` and GitHub's `message` text
so rate-limit 403s are distinguishable from IP blocks.
Self-update never overwrites Git source checkouts (`.git` present) or RecompLauncher-managed copies.
A RecompLauncher install is recognised both from `RECOMPLAUNCHER` environment variables when launched by
it and persistently from RecompLauncher's `library.json` (`%APPDATA%\com.recomplauncher.app\library.json`,
portable `<exe dir>\data\library.json` including running portable copies, or default `<SystemDrive>:\Recomp Library`
fallback) and its `.recomplauncher-game-update` swap folder. So even if a RecompLauncher download is started
by double-clicking `TokyoJungle.exe` directly (no RecompLauncher environment), it makes **zero** update network
requests, hides the **Updates** button and shows only a small read-only status line pointing to
RecompLauncher's **Updates** tab / game page (and update settings there), whose
atomic swap updater records the new release tag and file hashes, keeps saves and settings, and re-runs `prepare`
for the new tag (our `--prepare` also rebuilds when `engine\version.txt`'s engine-input fingerprint differs, skipping launcher-only releases).
`--prepare` exits straight to the build before any update initialisation. Unzipping a new release over an old
standalone copy manually still works; launchers from older releases need one manual upgrade first to get the
self-update button.

**With [RecompLauncher](https://recomplauncher.com):** `recomplauncher.json` points to
`hiyochi/TokyoJungleAsia`, passes the official `recomplauncher.json` JSON Schema, and follows the SDK for
Full Support (`start.opens = "game"`):

- **Inputs:** `game` accepts either a disc **`.iso`** or an extracted game folder (or `PS3_GAME`)
  (checked as `PS3_DISC.SFB` on ISO root, `USRDIR/EBOOT.BIN` + Title ID on folders), plus an optional
  `.rap` row for US/EU copies (Asian copies never need it). `game` also lists `dumps` for the verified-copy
  badge from Redump <http://redump.org/disc/87385/> (Asia disc `BCAS20233` / `BCKS 10217`, v01.00,
  green `[!]` status, size `2,342,518,784` bytes, CRC32 `f6765a66`): a matching `.iso` shows the verified
  badge after setup (a non-matching copy still works). `prepare` and `start` pass `--game={input:game}`
  and `--rap={input:rap}` as single arguments, and wrong inputs print `wrong-input <id> <reason>`.
- **Straight to game:** `start` passes `-play` and declares `"opens": "game"`, so Play in RecompLauncher
  always skips this fork's settings window — even if **Settings Window** is set to *Show*. Double-click
  `TokyoJungle.exe` directly if you want that window.
- **Delete the `.iso` after building (`keeps_copy`):** `.iso` images are unpacked into `gamedata\` and
  recorded in `launcher.ini`. Once built, the game starts even if the `.iso` is deleted, and update rebuilds
  (`prepare` without `-Game`) find the kept extracted folder from `launcher.ini` `[paths] game=` or `gamedata\`
  (printing `progress 1 Already built` and exiting 0 when already current).
- **Settings on the RecompLauncher page:** internal resolution, window/full screen, target output
  resolution (720p, 900p, 1080p, 21:9 `2560x1080`, 1440p, 21:9 `3440x1440`, 4K), **Smoothing / Upscaling**
  (Off = Catmull-Rom bicubic, FXAA, SMAA, **FSR 1**) and FSR 1 **Sharpening** slider (enabled for FSR 1),
  FPS counter, skip intro, volume, game text language, **launcher & F1/F2 menu language** (`launcher/ui_lang`),
  button prompts, vibration, **keyboard bindings** (edits `{data}/controls.ini` — `recompdata\controls.ini` — `[keyboard]` directly,
  in sync with F2), plus an **Advanced** group with ultrawide aspect (`fit`/`stretch`) and experimental
  Hor+ FOV. Changes made in F1 in game are reflected back on RecompLauncher's page.
- **Exit codes, logs, mods:** `exit_codes` explains exit code 1 (missing build, non-SSSE3 CPU, VM init failure);
  `folders.logs` points at `logs\` so crash reports include the newest `.log`; `"mods": false` keeps any
  store-side Mods tab off this release.
- **Store listing:** this fork is listed as [Tokyo Jungle Recomp (Asia)](https://recomplauncher.com/game/tokyojungleasia)
  (catalog id `tokyojungleasia`, `repo` `hiyochi/TokyoJungleAsia` in `pc-catalog-web.json`). Install and update it
  straight from RecompLauncher: Easy Setup, straight-to-game Play, store-page settings, save backups/sync and
  release updates are managed by RecompLauncher. The separate `tokyojungle` (`SilvioDiaz`) and `tokyojunglerecomp`
  (`sumeriangod`) entries are upstream builds — pick `tokyojungleasia` for the Asian release.

### Building directly from an ISO or PowerShell (this fork)

From the repository root you can pass
a PS3 disc `.iso` straight to the build script — it extracts `PS3_GAME` with `scripts/extract_iso.py`
(standard-library Python only) into `gamedata\<iso name>` and builds without needing a `.rap`:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\tj_build_all.ps1 `
    -Root (Get-Location) -Iso "Tokyo Jungle (Asia) (Zh,Ko).iso" -Rpcs3 <path-to-rpcs3.exe-or-folder>
```

`-Game <path>` also accepts a disc `.iso` file, an extracted game folder (any name), a `PS3_GAME`
folder, or a parent folder containing `PS3_GAME`. (Inside a release zip, run the same script with
`-Root <extracted zip root> -Bundled` as shown in [Play it](#play-it) instead.) For this Fork's
repository URL the setup script clones `hiyochi/TokyoJungleAsia` (override with `TJ_REPO`).

**If something goes wrong,** press **Build log** (a build problem) or **Logs** (a game problem), and
see [Troubleshooting](#troubleshooting). Still stuck?
[Open an issue](https://github.com/hiyochi/TokyoJungleAsia/issues) and attach the
log: `build.log` for the build, the files that **Logs** opens for the game.

<details>
<summary><b>What the build does</b></summary>

1. Uses the tools that come in the zip (`tools\`): the [zig](https://ziglang.org) C/C++ compiler,
   Python, CMake, Ninja and FFmpeg (for the movies). Nothing is installed and no administrator
   permission is needed.
2. Takes this project and ps3recomp (at the commit this port was made for, with the port's
   patches) from the zip's `source\`. When building from a `.iso`, extracts `PS3_GAME` with
   `scripts\extract_iso.py` into `gamedata\<iso name>` first (skipped if already extracted).
3. Decrypts `EBOOT.BIN` (and `tj.edat` for US/EU; Asia has no `tj.edat` and its disc SELF needs no `.rap`)
   through RPCS3. Unless `-Rpcs3` is given, RPCS3 is looked for in `C:\Emulator\PS3\rpcs3.exe`,
   `%ProgramFiles%\RPCS3\rpcs3.exe` and `.build\rpcs3\rpcs3.exe`; otherwise (or if it can't decrypt),
   the latest portable build is downloaded into `.build\rpcs3` from the
   [official RPCS3 releases](https://github.com/RPCS3/rpcs3-binaries-win) and checked by SHA-256.
   From RecompLauncher only that downloaded copy is used, and the decrypted `tj.edat` goes in
   `engine\`: your game folder isn't changed.
   The decrypted EBOOT must match the tested one byte for byte
   ([hashes](docs/GAME_INPUT_HASHES.md)).
4. Recompiles the PS3 code (PPU) and the 18 SPU programs to C, then compiles everything.
5. Leaves `TokyoJungle.exe` (launcher) and `engine\` (the game) in your folder.

The `.build` folder holds the decrypt cache, the persistent `generated` sources (`source\tokyojungle\generated`
is a directory junction into `.build\generated`) and the Ninja build cache in `.build\engine-build`.
Keep them to get fast incremental updates; deleting `.build` is safe once `engine\` is built, but the next
build will re-lift and recompile from scratch.
Your extracted game folder is left as it was, except `USRDIR\data\tj.edat`, which is replaced by
its decrypted contents (the original is kept as `tj.edat.original`).

</details>

## The launcher

Until the game is built, `TokyoJungle.exe` shows the setup screen of [Play it](#play-it). Then it
opens a window before the game, with your copy's own `PIC1.PNG` art on top:

| Option | Choices |
|---|---|
| **Internal render resolution** | 1280×720 (×1, lightest) · 2560×1440 (×2, 2K) · 3840×2160 (×3, 4K; listed on 4K monitors when resampled output is off). The internal scene rendering size. |
| **Output resolution (resample target)** | `<` `>` selector (click halves or Left/Right keys): `Same as internal render (off)` (default) · `Monitor native (1:1)` · `1280 × 720 (720p)` · `1600 × 900 (900p)` · `1920 × 1080 (1080p)` · `2560 × 1080 (21:9)` · `2560 × 1440 (1440p / 2K)` · `3440 × 1440 (21:9)` · `3840 × 2160 (4K)`. Ultrawide targets keep the 16:9 aspect with side bars by default (`[video] output_aspect=stretch` fills instead). Works in both windowed and full screen (windowed client fits the work area while the back buffer stays at the exact target size). Saved as `[video] output_res` in `launcher.ini`. |
| **Display** | Window · Full screen (any monitor) |
| **Language** | The languages your copy has: English, French, Spanish, Portuguese (North America); English, French, German, Italian, Spanish, Dutch, Portuguese, Russian, Finnish, Swedish, Danish, Norwegian, Polish (Europe); Traditional Chinese (`lang/CH`) and Korean (`lang/KO`) (Asia). Starts on your Windows language when the game has it. |
| **Show the FPS counter** | Frames per second in the top-left corner. In the game, **F1** (Options) turns it on and off too; both places keep the same choice. |
| **Skip the intro** | Goes straight to the title screen, without the logos and the title animation. Also in the game's Options (**F1**). |
| **Start the game directly next time** | Skips the window. Hold **Shift** while opening it to see the window again. |
| **FSR 1 to screen native resolution (one-click preset)** | Checking sets the target output to `Monitor native`, selects full screen and queues Smoothing = `FSR 1` — all in memory only, written to `launcher.ini` **only on Play / OK**. Quitting with Esc / Quit never leaves partial `smoothing` edits behind on disk. Unchecking only restores `Same as internal render` and **keeps your current Smoothing filter** instead of forcing `SMAA`, and it never overrides a later Windowed selection at launch. The checked state is derived on load from the actual `output_res` and `smoothing` keys (so switching filters in F1 never leaves a stale checkmark). For independent target sizes use the **Output resolution** selector and pick the filter in F1. |
| **Saves** · **Logs** | **Saves** opens the saves folder (`engine\savedata` standalone, `{data}/savedata` under RecompLauncher); **Logs** opens the launcher's built-in live log viewer on `logs\stdout.log` (switch tabs for `build.log` / `stderr.log` / `dlc.log`, or **Open folder** to open `logs\` in Explorer). |
| **DLC** | Adds your own DLC `.pkg` packages (several at once) without touching the game folder or recompiling. See [DLC](#dlc). |
| **Updates** | Checks GitHub Releases for a newer official version; when one is available it becomes **Update now** and self-upgrades the standalone release bundle after verification (see [Updates](#play-it)). |

Enter plays, Esc quits, Tab moves between the buttons.

**Launcher's own UI language:** this fork's launcher (`launcher.c`) shows Simplified Chinese on Simplified
Chinese Windows and English on other Windows systems, independently of the game's **Language** option.
Override with `[launcher] ui_lang=zh` / `en` / `auto` in `launcher.ini`, or temporarily with the
`TJ_UI_LANG=zh` / `en` environment variable (higher priority than `launcher.ini`). Reopen the launcher
for the change to apply. RecompLauncher's own setup UI still uses `recomplauncher.json` strings (English).

Command line (handy for Steam shortcuts): `-play` uses the saved choice, `-2k` forces 2560×1440,
`-4k` forces 3840×2160 full screen (on a 4K monitor), `-fullscreen` forces full screen, and
`--check-update` opens the launcher window and checks for release updates immediately.

### DLC

The DLC button on the settings screen (in the **Saves / Logs** row) takes one or more `.pkg` files.
Each `.pkg` needs **its own license `.rap` next to it**, named after the DLC's content ID inside the
package (`UP9000-...` for North American DLC, `EP9000-...` for European DLC, `HP9000-NPHA80203_...` for
Asian DLC). If you play on RPCS3, the `.rap` is in RPCS3's `dev_hdd0\home\00000001\exdata` folder.

The launcher decrypts each package's `dlcNNNN.edat` with RPCS3 into `engine\dlc` (or
`<RECOMPLAUNCHER_DATA>\engine\dlc` under RecompLauncher's `recompdata` data directory) and the runtime
(`tj-edat-file.patch`, `TJ_DLC_DIR`) checks that folder first and falls back to the game folder for
anything not imported there. Your game folder isn't changed and importing DLC never recompiles the
game; to remove a DLC, delete its file from that folder. Upstream tested one DLC (North American Homo
Erectus) in the European game; all 21 DLC file names and decrypted headers are checked by the importer.

- **First time after updating from a pre-DLC build:** `TJ_DLC_DIR` lives in the patched ps3recomp runtime,
  so run `TokyoJungle.exe --rebuild` once to rebuild the game engine with it (later DLC additions need no rebuild).
- **From RecompLauncher:** Play keeps straight-to-game (`-play`). Once the game is built, **hold Shift while
  starting the game from RecompLauncher** to open the settings window and use the **DLC** button.
- **Logs and RPCS3 downloads:** progress and errors are written to `dlc.log` (`logs\dlc.log` in data mode,
  next to `TokyoJungle.exe` otherwise), visible in **Logs -> dlc.log**. DLC import skips base-game input
  checks and Git updates; under RecompLauncher it uses only the portable RPCS3 in `.build\rpcs3` unless you
  have explicitly allowed downloading RPCS3.

### Resolution and smoothing

The game renders internally at the PS3's 1280×720 multiplied by a whole number: ×1 (1280×720), ×2 (2560×1440)
or ×3 (3840×2160) — internal rendering has no non-integer ratio. The **post-render resampling channel**
(`tj-fsr1.patch` + `tj-output-resample.patch`) decouples the swap-chain back buffer size (target output
resolution) from the internal size:

`internal scene (integer × 1280×720) -> display surface -> resampling channel (FSR 1 / SMAA / FXAA / Catmull-Rom bicubic) -> target output back buffer -> screen`

- **Target output resolutions:** the launcher selector offers internal (no resample), monitor native 1:1,
  720p, 900p, 1080p, 21:9 (2560×1080), 1440p/2K, 21:9 (3440×1440) and 4K presets. Arbitrary `WxH` sizes (including 16:10 like `1920x1200`) also work
  via `launcher.ini` `[video] output_res=1920x1080` (`monitor` / `internal` also accepted; or `output_width` +
  `output_height`, or `output_monitor=1`) and environment variables `TJ_OUTPUT_RES=1920x1080` (`monitor`/`native`
  or `internal`/`off`), `TJ_OUTPUT_WIDTH` + `TJ_OUTPUT_HEIGHT`, or `TJ_OUTPUT_MONITOR=1`. Priority: explicit
  `TJ_OUTPUT_MONITOR`/`WIDTH`/`HEIGHT` > `TJ_OUTPUT_RES` > ini `[video]`. All require `TJ_DISABLE_MLAA=1`
  (the launcher sets this by default).
- **Resample filter:** chosen with in-game **F1 Smoothing**: `FSR 1` (EASU + RCAS sharpening — best for upscaling),
  `SMAA` (AA at internal size then scaled blend to output), `FXAA`, or `Off` (now **Catmull-Rom bicubic**
  resampling via 4 bilinear taps instead of plain bilinear — exact 1:1 pass-through). All four modes write into the
  target back buffer (full frame or the aspect-preserved inner rect); game history readbacks use the raw display surface.
- **21:9 ultrawide modes:** on a 3440×1440 (or 2560×1080) monitor, pick `Monitor native (1:1)` or the
  `3440 × 1440 (21:9)` target preset, then use the Hor+ checkbox or choose an aspect mode in `launcher.ini [video]` (all work with FSR 1, SMAA, FXAA and Off bicubic):
  - **Default `fit` (aspect bars, artifact-free)**: 16:9 is centered inside 3440×1440 as a `2560×1440` inner rect
    (`440px` pure-black bars on each side). Nothing stretches and no layer seams appear. `output_aspect=fit` (default).
  - **`output_aspect=stretch` (stretch fill)**: stretches the 16:9 frame horizontally to fill 21:9 (objects look wide — not recommended).
  - **Experimental Hor+ true FOV widening (select Hor+ FOV next to Output Resolution, set `horplus=1` under `[video]`, or env `TJ_HORPLUS=1`)**: widens horizontal
    field of view without stretching 3D geometry — characters, vehicles and buildings keep natural proportions
    while more of the world is revealed on left and right, and cinematic letterbox bars span the full width.
    How: per-draw `vp_posscale.x` is multiplied by exact `k = internal_aspect / output_aspect` (e.g. `0.7442` for
    1280×720 -> 3440×1440) on main-scene VP draws so the 16:9 internal buffer holds an X-compressed wider-FOV scene,
    and Hor+ automatically engages full-buffer present stretch (no manual `output_aspect` needed) which cancels `k`
    for 3D proportions. Internal RSX surface sizes and depth values are untouched. When target output is not wider
    than internal (e.g. a 1920×1080 target), Hor+ stays inactive automatically.
    The setting defaults to off. Selecting Play saves the checkbox. A nonempty `TJ_HORPLUS` overrides it.
    Full-width scrolling title tiles use the same scale. Some HUD elements stay in the central 16:9 area.
    The dog in the opening tutorial now stays visible past the original 16:9 edge during the camera pan.
    Pre-rendered movies may stretch. Disable Hor+ and choose `fit` to preserve their original proportions.
- With resampled output active, the legacy restriction that 3x internal rendering needs a 4K monitor is lifted
  (e.g. 3840×2160 internal downsampled via FSR 1 to a 1920×1080 output target).

| Your screen | Pick | Why |
|---|---|---|
| 1080p | 2560×1440 | Drawn at 1440p and shrunk to your screen (supersampling): sharper than a plain 1080p image. |
| 1440p | 2560×1440 | Your screen's own resolution. |
| 4K | 3840×2160 | Full screen, one game pixel per screen pixel. |
| Any, with a weak graphics card (e.g. a laptop's integrated graphics) | 1280×720 | The lightest; in full screen Windows stretches it to fill the monitor. |

**4K only on 4K monitors (when output follows internal):** the legacy present path needs a 4K output monitor
for 3x (3840×2160), so the launcher lists 3840×2160 internal resolution only on at least a 4K monitor when no
resample target is set. With an Output resolution target (`monitor` or a `WxH` preset, `TJ_OUTPUT_RES` or
`TJ_OUTPUT_MONITOR=1` / `TJ_OUTPUT_WIDTH`+`HEIGHT`) a resample pass renders into the target back buffer, so
the 3x internal restriction is lifted (e.g. `[video] scale=3` internal 4K downsampled to a 1080p target).

**Smoothing** (in the game, **F1**): Off, FXAA, **SMAA** (the default) or **FSR 1**. SMAA keeps
more detail than FXAA and replaces the PS3's own MLAA, which the port skips because it was the
slowest part of each frame. With `FSR 1`, **Sharpening** in F1 sets RCAS sharpness (`0%`–`100%`,
default `50%`, saved as `[game] sharpness` in `launcher.ini`). F1 also exposes **Extra sharp**
(standalone RCAS sharpening for `SMAA`, `FXAA` or `Off`, `[game] post_sharp`) and **Color grade**
(`Off` / `Vivid` / `Crisp` / `Custom`, `[game] color_grade`).

**VBlank timing source (`vblank_source`):** when internal render resolution is above 720p
(`[video] scale=2` or `3`), `launcher.ini`'s `[video] vblank_source` selects what drives emulated
60 Hz VBlank ticks (also exposed in RecompLauncher under **Advanced → VBlank Sync Source**; applies
at launch, no effect at `scale=1` which already defaults to QPC):

- **`auto` (default):** uses the **QPC rational 60 Hz cadence** on **60 Hz and non-multiple-of-60**
  monitors (e.g. 59, 75, 144 Hz), and display-locked vblanks (`TJ_VBLANK_SOURCE=display` +
  `TJ_PRESENT_PHASE=1`, aligning Present to the `divisor`) only on **60-multiple high-refresh outputs**
  (120 / 180 / 240 Hz).
- **`qpc`:** always uses the QPC 60 Hz cadence.
- **`display`:** always locks VBlank to `IDXGIOutput::WaitForVBlank` (pre-v0.5.2 behavior at `scale > 1`).

Why `auto` on 60 Hz: on a 60 Hz monitor with borderless DWM composition, `display`-locked ticks were
not phase-aligned with windowed `Present(1,0)` delivery. A hands-on A/B (RTX 3060 Ti, i5-12600KF,
1080p 60 Hz, 2560×1440 internal → 1080p FSR 1) measured `present→complete` at ~11.8 ms median with
`display` vs ~2.8 ms with QPC, plus intermittent `fallback_no_tick_50ms` watchdog fallbacks and
51–60 FPS wobble; QPC held gameplay at ~60 FPS (P95 present interval 19.7 ms → 17.5 ms). Numbers are
recorded in [docs/TESTING.md](docs/TESTING.md).

**Keep texture write-watch on (`TJ_TEXTURE_WRITE_WATCH`, launcher default `1`):** it enables
clean-page texture snapshot reuse. Forcing it to `0` removes the write-stamp shortcut so textures are
byte-compared and copied instead of reused, dropping 3D gameplay to ~20–23 FPS in A/B runs.

**Optional HQ rendering knobs (all default off, zero overhead):** `launcher.ini` / env vars also
support forced anisotropic filtering (`[video] aniso=16` / `TJ_ANISO`), mipmap LOD bias
(`[video] lod_bias=auto` / `TJ_LOD_BIAS`), `SMAA_PRESET_ULTRA` (`[game] smaa_ultra=1` /
`TJ_SMAA_ULTRA`), shadow map scaling (`[video] shadow_scale=2` / `TJ_SHADOW_SCALE`), safe offscreen
RT scaling (`[video] offrt_scale=2` / `TJ_OFFRT_SCALE`), a 10-bit swap chain
(`[video] backbuffer_10bit=1` / `TJ_BACKBUFFER_10BIT`), and runtime DDS texture dump/replacement
(`tex_dump` / `tex_replace` / `tex_dir`). See [docs/TECHNICAL.md](docs/TECHNICAL.md) and
[patches/ps3recomp/README.md](patches/ps3recomp/README.md).

**FSR 1 upscaling:** the launcher toggle **AMD FSR 1 upscaling to the screen** renders internally
at the Resolution above (×1, ×2 or ×3 of 1280×720) and presents through AMD FSR 1 (EASU spatial
upscaler + RCAS sharpening, MIT, in `third_party/fsr1/`) into a swap chain sized to the monitor's
physical pixels — no DXGI stretch in between. For example on a 1080p screen: 1280×720 internal ->
FSR 1 -> 1920×1080 (a 1.5x ratio, FSR's Quality sweet spot), or 2560×1440 internal -> FSR 1 downsampled
to 1920×1080. Because the swap chain is output-sized in this mode, `TJ_OUTPUT_MONITOR=1` (or explicit
`TJ_OUTPUT_WIDTH` + `TJ_OUTPUT_HEIGHT`, with `TJ_DISABLE_MLAA=1`) also lifts the old restriction that
3x internal rendering needs a 4K monitor (3x internal can downsample to a smaller screen). When
Smoothing is `Off` but internal and output sizes differ, the output uses Catmull-Rom bicubic resampling.

**Why FSR 1, and no DLSS or FSR 2/3:** DLSS and FSR 2/3 are *temporal* upscalers/frame generators.
They require per-pixel motion vectors, jittered camera projection matrices and depth/exposure data
that a PS3 game's RSX command stream does not produce, so feeding them a post-processed frame would
cause heavy ghosting and smearing on fast camera turns and alpha-tested grass/fur. DLSS additionally
requires NVIDIA's proprietary NGX SDK and `nvngx_dlss.dll` under a separate license that cannot simply
be bundled in an MIT repository. FSR 1 is purely spatial (single frame, no motion vectors, no external
DLL, runs on any vendor's GPU) and handles alpha-tested foliage without temporal ghosting. On NVIDIA
GPUs, driver-level NIS or DSR in the NVIDIA App remains an independent alternative.

![Grass at the PS3's 720p (left) and in 2K mode (right)](assets/grass-720p-vs-2k.png)

*Left: the PS3's 720p. Right: 2K mode.*

## Controls

Keyboard, mouse buttons, Xbox-style controllers and PlayStation ones (DualSense and DualShock 4, over
USB or Bluetooth) all work. Press **F2** in game (or **Back + Start** on a controller) to change any
key or button; changes save to `engine\controls.ini` (`{data}/controls.ini` under RecompLauncher) and apply right away.

**F1** opens the in-game Options: FPS counter, smoothing (off, FXAA, SMAA or FSR 1), Sharpening (for FSR 1),
button prompts, vibration, volume, skip intro and Quit to desktop. **F2** opens Controls (24 actions).
Changes apply at once and are remembered (`launcher.ini`).

**F3** opens a separate **Cheats** page in the same bilingual overlay (press F3 to open/switch/close, or
cycle pages with LB/RB on a controller; Up/Down to select, Left/Right/A to change; F3 cannot be bound as a
game key). Opening any overlay page blocks game input but does not pause the game, so press Start to pause
first. Entries:
- **Infinite Health**: tops current HP back up to maximum whenever it drops (never lowers buffed HP).
- **Never Hungry**: tops the hunger/stomach gauge (`+0x188`) back up to its max (`+0x18C`) without touching `NeverSubFood` (that debug flag skips prey subtraction), so prey and food are still consumed normally and give calories.
- **Infinite Stamina**: enables the game's built-in `NeverStaminaOut` flag.
- **Move Speed** (`1x` to `2x` in `0.1x` steps): a frame-level hook inserted by `post_lift.py` into the character movement update (`func_0006A4EC` at `loc_0006A660`) scales the speed term in the player's displacement formula before collision, leaving NPCs, global time and audio untouched.
- **Strong Attack**: enables the game's built-in `StrongMode` flag (massive attack damage).
- **Zero Toxicity**: keeps the toxicity meter at `0`.
- **Refill Health & Food** (action, press twice to confirm): refills HP and stomach once without leaving
  any toggle on.

Cheats are **session-only and default to Off**: they are never written to `launcher.ini` or save settings
and are cleared when the game exits. Save with care while cheats are enabled (survival-time trophies can
become trivial to earn). **Recomp Achievements fairness:** when the bridge is active (`RL_SESSION` or `RL_ACH_TEST`),
any real cheat value change (toggles or Move Speed) or a successful **Refill Health & Food** press marks the current
session **Casual** via `rl_ach_casual("cheats")` (sent at most once per process from the 15 ms cheat worker; redundant
sets or a failed refill on a menu do not trigger it). Casual unlocks and toasts still happen, but cannot count as
Ranked scores; Casual is sticky for the rest of the session, so restart the game for a clean Ranked run. The backend
is `src/tj_cheats.cpp` (15 ms worker for HP/stomach/toxicity plus the in-frame `tj_move_speed_mult` hook that checks player-struct pointers; bounds-checked `vm_read/write` and TOC-resolved addresses with range validation), the UI patch is `tj-cheat-menu.patch`, and tests
are in `tests/test_cheat_menu.py`.

**Bilingual F1/F2 overlay (English / Simplified Chinese):** the in-game overlay follows the launcher's
`[launcher] ui_lang` (`zh`/`en`/`auto`) and the Windows UI language (Simplified Chinese on Simplified
Chinese Windows, English otherwise). Force it with `TJ_OVERLAY_LANG=zh` or `TJ_OVERLAY_LANG=en` (priority:
`TJ_OVERLAY_LANG` > `TJ_UI_LANG` > `launcher.ini` `ui_lang` > OS UI language). Chinese mode renders UTF-8
strings via `DrawTextW` with Microsoft YaHei; English mode keeps the original Segoe UI look. Option keys,
stored indices and ini values never change with display language (`tj-overlay-zh.patch`, 18th patch).

### Recomp Achievements (experimental)

The port links [Recomp Achievements](https://github.com/elripalda/RecompAchievements) (official library at
pinned commit `493eca89`, vendored in `third_party/recomp-achievements/`, Recomp Achievements License 1.0):

- **Source: PS3 native trophies (`source: "native"`, `console: "ps3"`)**: the PS3 game already calls
  `sceNpTrophyUnlockTrophy`. `src/tj_achievements.cpp` installs context-aware NID hooks (`0x8CEEDD21` for
  unlock, `0x1197B52C` for `RegisterContext`) that **pass straight through to ps3recomp's own handlers** (no
  extra ps3recomp patch). The Asian pack (`TROPHY.TRP`) has **13 non-platinum trophies** (1 gold, 3 silver,
  9 bronze; **id 0 is the Gold trophy "King of the Jungle" and there is no platinum**, so id 0 is reported).
- **Localized names and descriptions**: `src/tj_trp.h` reads the player's own `TROPDIR/*/TROPHY.TRP` at
  runtime (plain UTF-8 SFM XML segments) and picks SFM strings for the game language (`TJ_SYSTEM_LANGUAGE`
  or `launcher.ini` `game/language`: Traditional Chinese `TROP_10`, Korean `TROP_09`, Japanese `TROP_00`,
  English `TROP.SFM`, falling back to English per entry). These go to RecompLauncher via `rl_ach_native_define`,
  so toasts and achievement names work immediately **even before a hosted list is published**.
- **Ranked vs Casual honesty**: after the trophy context registers, saved unlocks from ps3recomp's JSON
  store are reported once per process with `rl_ach_native_earlier` (RecompLauncher keeps them as Casual,
  never Ranked); only live unlocks use `rl_ach_native`. The launcher sets `TJ_TROPHY_DIR` to
  `<data>/savedata/trophies` (`{data}/savedata/trophies` under RecompLauncher, `engine\savedata\trophies` standalone), inside `recomplauncher.json` `saves` (`{data}/savedata`), so trophy progress
  rides along with backups/cloud saves.
- **Zero effect outside RecompLauncher**: nothing is initialized and no thread is created unless
  `RL_SESSION` (passed by RecompLauncher) or `RL_ACH_TEST` is present in the environment.
- **Hosted list files**: `tools/achievements/ps3-native-list.json` (`scripts/gen_achievement_list.py`) uses raw PS3
  trophy IDs `0–12` and is the canonical native list. `tools/achievements/ps3-hosted-list.json` (derived from
  `ps3-native-list.json`; exact mapping checked by `test_02b_hosted_upload_list_mapping`) is the **upload variant for the hosted list**:
  - Platform rule: list item IDs must be positive and PS3 lists conventionally omit `id 0` as platinum, but this set has
    **no platinum and trophy 0 is Gold King of the Jungle**. The hosted variant therefore keeps existing online list IDs
    `1–9, 11, 12` unchanged (preserving existing player unlocks), restores `id 10` (`World Debut`) with `bonus: true`, adds
    `id 13` with `"native": 0` for the Gold trophy (RecompLauncher's `ach.rs` maps unlocks via `"native"`), and restores
    `type: "win"` on list `id 1` so **Beaten** and offline **Mastered** work.
  - **How to publish the fix**: the new Hub v2 hides this editor, so open the **classic Hub on the PC tab**
    <https://recomplauncher.com/hub?classic=1&tab=pc> (sign in as `hiyochi` via GitHub). On the **Tokyo Jungle Recomp (Asia)**
    card, expand the **Achievements** foldout below **Edit its page** and **AI use** (click it to load the current JSON).
    In the raw **List (JSON)** box paste the full contents of `tools/achievements/ps3-hosted-list.json`,
    tick **Live**, and press **Check and save**. **Do not** use List Builder's file Import button — its client-side importer
    drops the `native` field. Check the message list below the form for errors/warnings. After saving, verify
    `https://recomplauncher.com/api/ach.php?a=game&game=tokyojungleasia` has `len(achievements) == 13` (`count: 12` and
    `points: 95` exclude bonus), `can_beat: true`, one `bonus: true` item (id 10) and one `win` item (id 1). Note the public
    summary endpoint omits `"native"` in each
    item's JSON output; the launcher fetches the full `list` JSON which carries `"native"`. If server validation rejects
    `"native"` on a PS3 native list, send the error text to the Recomp Achievements team on Discord for a manual rule fix.
- **Test Mode and status**: `RL_ACH_TEST=<list.json>` (with optional `RL_ACH_TEST_LOG=<path>`) runs the
  official library Test Mode without RecompLauncher. Checked by `tests/test_recomp_achievements.py` (TRP
  parser, production bridge + real SDK library over a real Windows named pipe, list JSON checks) and real
  game runs in Test Mode and standalone mode (see `docs/TESTING.md`). **Not yet tested inside a real
  RecompLauncher client session or against its live server** — the fork is listed, but a store-installed
  session and live score submission have not been run yet.
- **Leaderboards status (not configured yet)**: on `sceNpScoreRecordScoreAsync` (`r4` board id, `r5` 64-bit score clamped to
  `int32_t` for the SDK's `rl_ach_lboard`), static trace of the lifted code (`0x25EF44` import stub → `0x1607D0` → `0x163460` →
  `func_00115BA8`) shows the board id is a `0..63` index into a 64-entry table of board configs (`0xE8` bytes each), chosen by
  the game's submission state machine — **do not guess `leaderboards[].id` values in the hosted list** (keep them empty until
  observed). To observe real IDs and magnitudes offline without RecompLauncher, run with `RL_ACH_TEST=1` and
  `RL_ACH_TEST_LOG=<path>` and trigger a score submission: Test Mode logs each `lboard` as `Leaderboard #<ID>: <value>`.
  Then add matching `id` entries with `format: "score"` under **Leaderboards** in the classic Hub editor. Live score
  submission in a real session is still unverified.

| Action | Keyboard | Controller |
|--------|----------|------------|
| Move | W A S D | Left stick |
| Dodge | Arrow keys | Right stick |
| Jump | Space or Z | A |
| Eat / mark / carry | F | B |
| Claw attack | E | X |
| Pack: fight / decoy | V | Y |
| Creep / Bite | Left Ctrl / Left Shift | LB / RB |
| Roar | Caps Lock | Right stick click |
| Pack commands | 1 | LT |
| Pause, map / Info | Enter / Backspace | Start / Back |
| Items, menus | Numpad 8 / 2 / 4 / 6 | D-pad |

On the Asian release, **menus confirm with ○** (`F` on the keyboard, or Circle on a PlayStation
pad; `Space` / Cross does not confirm there). Set `[game] enter_button=1` in `launcher.ini` (or
`TJ_ENTER_BUTTON_ASSIGN=1`) to switch menu confirmation to `×` instead.

The first connected controller is player 1, whatever slot Windows gives it (with Steam open,
the real pad often isn't in the first slot). To quit, close the window, press Alt+F4 or pick
Quit to desktop in the Options (F1, press it twice); a save in progress finishes first.

On a PlayStation controller, A, B, X and Y are Cross, Circle, Square and Triangle, LB/RB are L1/R1,
LT/RT are L2/R2, Back is Create (Share) or the touchpad and Start is Options. With both kinds of
controller connected, the one you used last counts.

The game shows the buttons you are using: your PC keys with keyboard and mouse, A, B, X, Y, LB, RB...
with an Xbox controller, and the original PS3 buttons with a PlayStation one. F1 > Button prompts
set to PS3 always keeps the original ones. The pause menu's own Controls page still draws a PS3 pad.

![The game's PS3 button prompts and the PC key prompts that replace them](assets/pc-key-prompts.png)

![The in-game Controls screen](assets/controls-screen.jpg)

## Troubleshooting

| Problem | What to do |
|---|---|
| The build stops with an error | Press **Build log** to open the built-in live log viewer inside the launcher (refreshes every second; never locks the file or opens Notepad). Press **Build the game** again after fixing it; finished steps are skipped. |
| "the license is missing" (US/EU only; Asian releases never need a `.rap`) | Put your `.rap` in the game folder, or add it with the button. If you play the game on RPCS3, RPCS3 keeps it in its `dev_hdd0\home\00000001\exdata` folder; the launcher finds it there by itself when RPCS3 is in `C:\Emulator\PS3`, `Program Files\RPCS3` or Scoop, or has a shortcut named RPCS3 on the Desktop or in the Start menu. |
| "has no USRDIR\EBOOT.BIN and PARAM.SFO" | Choose the extracted game folder itself, the one with `PARAM.SFO` and `USRDIR` inside. |
| "RPCS3 did not decrypt the EBOOT" | US/EU: the `.rap` isn't this copy's license (`UP9000-NPUA80523_00-TOKYOJUNGLE00001` or `EP9000-NPEA00275_00-00000020120613AR`). Asia: pass the v1.00 Asian copy's `EBOOT.BIN` (its disc SELF needs no `.rap`). |
| "the decrypted EBOOT is not the supported one" | A different game version: supported are v1.00 of `NPUA80523`, `NPEA00275` and Asian `NPHA80203`/`BCAS20233` without updates. |
| Chinese/Korean text missing or blank | The Asian build tries `msjh.ttc` / `msyh.ttc` / `simsun.ttc` and a `malgun.ttf` Hangul fallback. Set `TJ_FONT_FILE` (and optionally `TJ_FONT_HANGUL_FILE`) to a Windows `.ttf`/`.ttc` path or font file name. |
| Confirm button (`○` vs `×`) wrong in a prompt | Asia defaults to `○` confirm (`TJ_ENTER_BUTTON_ASSIGN=0`). Set `[game] enter_button=1` in `launcher.ini` or `TJ_ENTER_BUTTON_ASSIGN=1` for `×` confirm. |
| Movies are skipped | `engine\ffmpeg.exe` is missing; build again with `TokyoJungle.exe --rebuild`. |
| The controller does nothing | Click the game window once (input only goes to the focused window). |
| Loud 5.1/7.1 audio crackles on big sounds | The default 7.1 downmix + peak limiter prevents hard clipping. To compare against the old path, set `AUDIO_DOWNMIX=0` and/or `AUDIO_LIMITER=0` in the environment. |
| Anything else | Logs of the last session are in `logs\stdout.log` and `logs\stderr.log`; [open an issue on this fork](https://github.com/hiyochi/TokyoJungleAsia/issues) with them. For comparing firmware calls against RPCS3, the opt-in HLE/syscall trace and diff tools are documented in [docs/HLE_TRACE_DIFF.md](docs/HLE_TRACE_DIFF.md) (`PS3_HLE_CALLTRACE`). |

**Smart incremental updates:** bundled launchers (including RecompLauncher's `--prepare`) check `engine\version.txt` against an **engine input fingerprint** computed by `scripts/tj_engine_fingerprint.ps1` (hashing `patches/ps3recomp`, hand-written `src/` excluding build-regenerated `src/gen`, `scripts/*.py`, `tools/**/*.py`, `third_party`, `CMakeLists.txt`, the pinned ps3recomp commit, region, toolchain and the game `EBOOT.ELF`) instead of the whole-repo Git commit:

- **Launcher-only, docs or release-note commits** produce the same fingerprint, so after updating (or running `--prepare`) the engine is accepted as current and **rebuilt 0 times**. Upgrading from an older release (`v0.5.2` or earlier) performs one full build to migrate into persistent caches and record the fingerprint; all later updates benefit.
- **Hand-written `src/` C++-only changes** leave the separate **Lift** fingerprint unchanged, so the Python PPU/SPU lift steps are skipped and Ninja incrementally recompiles in `.build\engine-build`.
- **Codegen script, ps3recomp patch (re-verifies `fuse_spu_loops`'s pinned runtime contract) or game input changes** trigger Python lifting / contract checks followed by compilation.
- **Persistent caches across self-update:** lifted sources live in `<DataRoot>\.build\generated` (the `generated` entry in the repo folder is a directory junction to it) and CMake's build tree lives in `<DataRoot>\.build\engine-build` — both outside `source\`, which self-update replaces wholesale. Removing the link never deletes its target.

To rebuild from scratch (including a forced Python PPU/SPU lift), start `TokyoJungle.exe --rebuild` (from a command line or a shortcut). Non-bundled Git checkouts (`.build\tokyojungle`) keep the legacy commit checkout and commit comparison.

## Status

**Playable.** Windows only.

| Feature | Status |
|---|---|
| Survival mode | Played start to finish: a **102-year run** (about 2 hours) with no crash or freeze |
| Frame rate | **60 FPS**, including big fights |
| Movies, player and animal models, menus, sound, PC controls | Work in builds made by the launcher |
| North American release (`NPUA80523`, PSN) | Supported, tested (upstream) |
| European release (`NPEA00275`, PSN) | Supported, tested (upstream) |
| Asian release (`NPHA80203` PSN / `BCAS20233` disc) | Supported by this fork (`TJ_REGION=AS`): tested on `BCAS20233` v1.00 (boot, title, CH/KO text, Survival gameplay, saves) |
| Japanese disc (`BCAS20219`) | Not supported |
| Story mode, save and reload across sessions, local 2-player | Not checked yet |
| Steam Deck / Proton | Not tested |

**Asian release notes:** Asian v1.00 (`NPHA80203` and `BCAS20233` share the same decrypted `EBOOT.ELF`)
ships `lang/CH` (Traditional Chinese) and `lang/KO` (Korean) data under `USRDIR/DATA` and has no
`tj.edat`. The disc SELF decrypts without a `.rap`. The build defaults to Traditional Chinese
(`lang/CH`) with a Chinese primary system font and a Korean `malgun.ttf` fallback for Hangul, maps
both `/dev_hdd0/game/NPHA80203` and `/dev_hdd0/game/BCAS20233` onto the extracted folder so the disc
skips its HDD-install step, and uses `○` confirm and the `BCAS20233-AUTO-` save prefix. Use the
launcher's **Language** selector to switch between Chinese and Korean.

![The game's Stats screen after the run: Max years survived 102](assets/stats-102-years.jpg)

## How it works

```
EBOOT.BIN ──RPCS3 + your .rap──► EBOOT.ELF
    │
    ├── PPU code ──ppu_lifter──► C++ (≈7,900 functions)  ┐
    └── 18 SPU programs ──spu_lifter──► C                ├─► zig (clang) ─► tokyojungle.exe
                       ps3recomp runtime (HLE OS, RSX → D3D12, audio, input) ┘
```

1. **Recompile.** The game's PowerPC (PPU) and SPU code is translated to C/C++.
2. **Build.** That code is compiled into a native x86-64 program together with the
   [ps3recomp](https://github.com/sp00nznet/ps3recomp) runtime, which reimplements the PS3's
   operating system, graphics, sound and input.
3. **Play.** The result is an ordinary Windows program that reads the game's data from your copy.

More in [docs/ABOUT.md](docs/ABOUT.md).

<details>
<summary><b>What this project adds to the build</b></summary>

Building from the original instructions failed on a clean machine, because the port was made with
newer ps3recomp tools and steps than they listed. This project scripts all of it:

- `patches/ps3recomp/tj-build-fixes.patch`: ps3recomp fixes from after the pinned commit —
  the find_functions call-target pass; the SPU lifter's `bi $rN` classification, non-r0 link
  returns and `orbi`/`xorhi`/`xorbi` decoding (without it the player model renders as a spike);
  `find_spu_functions --raw` — plus the first connected XInput pad as player 1, full screen on
  any monitor, the real-hardware save-data callback error (new saves unlock the first Survival
  animals) and audio that reopens the Windows output when the device resets or changes and
  plays on 5.1/7.1 outputs (`TJ_AUDIO_CHANNELS=3..8` forces a channel count); and a GPU command
  reader that skips commands at an unmapped address instead of freezing the game
  (`TJ_TEST_GPU_HANG=1` forces one ~40 s in, to check).
- `src/tj_font_queue.cpp` (hook added by `scripts/post_lift.py`): the game's text thread could
  miss a request and leave old words on map labels; it now draws any request still queued.
- `scripts/tj_extract_spu_images.py`: the 18 SPU programs are inside `EBOOT.ELF`; they are cut out
  by fingerprint (no run-time capture needed). `scripts/tj_lift_spu.py` lifts them.
- `scripts/tj_split_fixups.py`: the parts of `gen_stubs.py` that still matter, for the lifter's
  split output.
- `scripts/fix_import_slots.py`: takes import names the NID database lacks from `src/main.cpp`
  (without `cellSailPlayerInitialize2` the movies show a white screen).
- `src/recomp_bridge.h`: room for all 554 HLE handlers (the limit was 512).
- `tools/launcher/launcher.c`: the launcher; `scripts/tj_build_all.ps1`: the build.
- The European release: `scripts/tj_region.py` and `src/tj_region.h` shift the port's hand-written
  North American addresses to the European EBOOT (same program, parts of the code and read-only
  data moved); `scripts/region_map.py check` verifies every one of them against both EBOOTs.
  The game's language is the PS3 system language the launcher passes (`TJ_SYSTEM_LANGUAGE`,
  read by `cellSysutilGetSystemParamInt`; `patches/ps3recomp/tj-region.patch`).
- 4K: `patches/ps3recomp/tj-render-4k.patch` lets the renderer use 3x (3840×2160) when it plays full
  screen on a monitor with at least that many pixels, where no downscale is needed.
- FPS counter: `patches/ps3recomp/tj-fps-osd.patch` draws it through the Controls screen's
  overlay path and adds it to the in-game Options page (F1), which saves it to the launcher's
  `launcher.ini` (`TJ_SHOW_FPS`, `TJ_OPTIONS_FILE`).
- In-game options: `patches/ps3recomp/tj-options.patch` puts Options on F1 and Controls on F2
  (F1 opens the options in the other recomps too) and adds smoothing (FXAA), keyboard prompts,
  vibration and master volume, kept in `launcher.ini` under `[game]`.
- SMAA: `patches/ps3recomp/tj-smaa.patch` adds it as the third Smoothing choice (the default),
  using the official SMAA in `third_party/smaa`; `CMakeLists.txt` turns `SMAA.hlsl` into a C array
  for the renderer. If SMAA cannot start, the game falls back to FXAA.
- Quit to desktop: `patches/ps3recomp/tj-quit.patch` adds it to the Options page. It asks for a
  second press, then closes the window like Alt+F4.
- Decrypted tj.edat elsewhere: `patches/ps3recomp/tj-edat-file.patch` reads the game's `tj.edat` from
  `TJ_EDAT_FILE` when it is set. The launcher sets it to `engine\tj.edat` when a RecompLauncher build
  left it there, so that build never writes into the player's game folder.
- PlayStation controllers: `patches/ps3recomp/tj-pad-sony.patch` reads DualSense and DualShock 4 pads
  through Windows' HID (no driver or library) and hands them to the game as Xbox ones. Cut down from
  `pad_hid_sony.c` in [JonathanDC64/ps3recomp](https://github.com/JonathanDC64/ps3recomp) (MIT).
- Button prompts: `patches/ps3recomp/tj-xbox-prompts.patch` adds the Xbox buttons, drawn on the game's own
  button pictures, and covers every language of both releases (before, only the PC keys, and only in
  the pictures of the American English copy). `src/tj_prompt_text.cpp` does the same in the text.
- Skip intro: `patches/ps3recomp/tj-skip-intro.patch` adds it to the Options page, and
  `tj_title_skip_intro` in `src/tj_crt_overrides.cpp` takes the title straight to the step the game
  itself uses when a button is pressed after the logos.
- Asian release: `patches/ps3recomp/tj-asia.patch` adds CJK primary + Hangul fallback system fonts
  (`TJ_FONT_FILE`, `TJ_FONT_HANGUL_FILE`), `PS3_HDD_GAME_ALIASES` VFS mapping so the disc reads
  straight from the extracted folder without installing (its HDD check under `NPHA80203` maps onto
  `BCAS20233` data), read-only `fsync` no-ops, 64 GB free HDD space in `cellGame` checks and SDK
  `cellMsgDialog` close semantics. `scripts/tj_region.py` and `src/tj_region.h` hold the US -> AS
  address and TOC-offset table (`TJ_REGION=AS`), and `TJ_SAVE_DIR_PREFIX` selects the Asian save
  prefix `BCAS20233-AUTO-`. `tests/test_asia_region.py` checks the tables against the Asian ELF.
- Audio & GCM fidelity and HLE diff tooling (from `ps3recomp-ce`): `patches/ps3recomp/tj-ce-imports.patch`
  fixes the 8-channel downmix crackling/clipping with a proper ITU-R fold + peak limiter, checks WASAPI
  `Start` failures cleanly, returns `cellGcmGetLastFlipTime` in microseconds (same clock as
  `sys_time_get_system_time`) and reports Sony's default GCM FIFO word sizes. It also adds opt-in HLE/syscall
  JSONL tracing (`PS3_HLE_CALLTRACE`) and the RPCS3 differential comparison tools under `tools/hle_trace/`
  — see [docs/HLE_TRACE_DIFF.md](docs/HLE_TRACE_DIFF.md). (Running that tracer on the title caught
  `cellSail` `PLAYER_CALL_COMPLETED` dropping the caller's `userParam`; `src/main.cpp` now echoes it
  back in `param1` for Boot/OpenStream/CloseStream/Start/Stop, as Sony's libSail does.)
- AMD FSR 1 and decoupled output size (this fork): `patches/ps3recomp/tj-fsr1.patch` (17th patch)
  adds official AMD FSR 1 (`third_party/fsr1`, MIT; CMake embeds `ffx_a.h`/`ffx_fsr1.h` as C arrays
  and shaders compile via `tj_shader_compile_cached`) to the D3D12 present pass, plus optional
  screen-native output size independent of the integer internal render scale (`TJ_OUTPUT_MONITOR`,
  `TJ_OUTPUT_WIDTH`/`TJ_OUTPUT_HEIGHT`). The launcher adds an FSR 1 toggle (`[video] fsr`), and F1
  Smoothing gains `FSR 1` plus a `Sharpening` option (`[game] sharpness`). Checked by
  `tests/test_fsr1_shader.py` (D3DCompile compile, CPU constants, clean full-stack apply).
- Bilingual F1/F2 overlay (this fork): `patches/ps3recomp/tj-overlay-zh.patch` (18th patch) adds Simplified
  Chinese / English support to the in-game Options and Controls overlay in `libs/input/cellPad.c`
  (`TJ_OVERLAY_LANG`, `TJ_UI_LANG`, `launcher.ini [launcher] ui_lang` or OS language; `DrawTextW` + Microsoft
  YaHei for Chinese, `Segoe UI` for English). Checked by `tests/test_overlay_zh.py` and `tests/pad_slots`.
- Post-render output resampling channel (this fork): `patches/ps3recomp/tj-output-resample.patch` (19th patch)
  generalizes the target output resolution sources (`TJ_OUTPUT_RES`, ini `[video] output_res` / `output_width` /
  `output_height` / `output_monitor`), fits windowed clients to the work area at any target size while keeping
  the exact target back buffer, lifts the 3x internal monitor restriction whenever resampling is active, and
  upgrades the plain resample filter (`Smoothing = Off` and fallback) to Catmull-Rom bicubic. The launcher adds
  the **Output resolution (resample target)** selector (`[video] output_res`). Checked by
  `tests/test_output_resample.py`.
- Ultrawide 21:9 aspect-preserved output (this fork): `patches/ps3recomp/tj-ultrawide-output.patch` (20th patch)
  adds inner-viewport aspect-fit math and pure-black bar clearing across FSR 1 (with EASU/RCAS offset constants),
  SMAA and FXAA, selectable via `[video] output_aspect` / `TJ_OUTPUT_ASPECT` (`fit` default, `stretch` to fill).
  The launcher adds `2560 × 1080 (21:9)` and `3440 × 1440 (21:9)` presets. Checked by `tests/test_ultrawide_output.py`.
- Experimental Hor+ FOV widening is off by default. The 21st patch, `patches/ps3recomp/tj-horplus.patch`,
  shares the horizontal scale between main-scene draws and the SPU geometry job generated by
  `scripts/tj_lift_spu.py`. Presenting at the target width restores 3D proportions. For manual upgrades,
  regenerate the SPU sources and recompile after applying the patch. See `tests/test_horplus.py`.
- Separate F3 Cheat menu (this fork): the 24th patch, `patches/ps3recomp/tj-cheat-menu.patch` (applied after
  the 23rd patch `tj-flipgov-region.patch`), adds a third overlay page `PAD_OVL_PAGE_CHEATS` and a separate
  `cellPad_overlay_register_cheat` list (does not crowd F1 Options), handles `VK_F3` in WndProc, supports
  LB/RB page cycling, F3 binding exclusion and bilingual drawing. Cheat memory writes live in `src/tj_cheats.cpp`.
- Optional HQ rendering enhancements (this fork): the 22nd patch, `patches/ps3recomp/tj-hq-enhancements.patch`
  (paired with `postfx_ps` in `third_party/fsr1/tj_fsr1_wrap.h`), adds opt-in forced anisotropic filtering,
  mipmap LOD bias, `SMAA_PRESET_ULTRA`, standalone RCAS sharpening and color grading (F1 **Extra sharp** /
  **Color grade**), shadow map scaling, safe offscreen RT scaling, a 10-bit swap chain with `RGBA8` fallback,
  and runtime DDS texture hash dump/replacement. Checked by `tests/test_hq_enhancements.py`.

</details>

## Building

The launcher's build ([Play it](#play-it)) is the normal way. These are the steps it runs, by hand.
You need CMake, Ninja, LLVM (clang-cl), Visual Studio 2022 Build Tools and Python 3.10+, plus the
decrypted `EBOOT.ELF` and `PARAM.SFO` of your copy.

```bash
git clone https://github.com/sp00nznet/ps3recomp.git
git clone https://github.com/hiyochi/TokyoJungleAsia.git tokyojungle   # this fork (upstream sumeriangod lacks the AS and CE-import patches)
cd ps3recomp && git checkout d7fff845aca42b5083791801a01d150f5f0ec18c
git apply ../tokyojungle/patches/ps3recomp/ps3recomp-tokyojungle-2026-10-17.patch
git apply ../tokyojungle/patches/ps3recomp/tj-build-fixes.patch
git apply ../tokyojungle/patches/ps3recomp/tj-region.patch
git apply ../tokyojungle/patches/ps3recomp/tj-render-4k.patch
git apply ../tokyojungle/patches/ps3recomp/tj-fps-osd.patch
git apply ../tokyojungle/patches/ps3recomp/tj-savedata-atomic.patch
git apply ../tokyojungle/patches/ps3recomp/tj-zig.patch
git apply ../tokyojungle/patches/ps3recomp/tj-options.patch
git apply ../tokyojungle/patches/ps3recomp/tj-smaa.patch
git apply ../tokyojungle/patches/ps3recomp/tj-quit.patch
git apply ../tokyojungle/patches/ps3recomp/tj-edat-file.patch
git apply ../tokyojungle/patches/ps3recomp/tj-pad-sony.patch
git apply ../tokyojungle/patches/ps3recomp/tj-xbox-prompts.patch
git apply ../tokyojungle/patches/ps3recomp/tj-skip-intro.patch
git apply ../tokyojungle/patches/ps3recomp/tj-asia.patch
git apply ../tokyojungle/patches/ps3recomp/tj-ce-imports.patch
git apply ../tokyojungle/patches/ps3recomp/tj-fsr1.patch
git apply ../tokyojungle/patches/ps3recomp/tj-overlay-zh.patch
git apply ../tokyojungle/patches/ps3recomp/tj-output-resample.patch
git apply ../tokyojungle/patches/ps3recomp/tj-ultrawide-output.patch
git apply ../tokyojungle/patches/ps3recomp/tj-horplus.patch
git apply ../tokyojungle/patches/ps3recomp/tj-hq-enhancements.patch
git apply ../tokyojungle/patches/ps3recomp/tj-flipgov-region.patch
git apply ../tokyojungle/patches/ps3recomp/tj-cheat-menu.patch
cd ../tokyojungle
pip install -r requirements.txt
cp /path/to/EBOOT.ELF /path/to/PARAM.SFO input/
export TJ_REGION=US   # EU: export TJ_REGION=EU; Asia NPHA80203/BCAS20233: export TJ_REGION=AS (add matching -DTJ_REGION=...)
python scripts/analyze.py
python scripts/fix_import_slots.py
python scripts/tj_split_fixups.py
python scripts/tj_extract_spu_images.py
python scripts/tj_lift_spu.py
python -I scripts/fuse_spu_loops.py --apply
cmake -B build-clang -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl -DTJ_REGION=${TJ_REGION:-US}
cmake --build build-clang
```

`TJ_REGION` must be set in the environment for `analyze.py` / `post_lift.py` (`US`, `EU` or `AS`) and match
CMake's `-DTJ_REGION`. By default scripts find `ps3recomp` next to this repository (`../ps3recomp`); set
`PS3RECOMP_DIR` (and `PS3RECOMP_TOOLS` to `<dir>/tools`) or pass `-DPS3RECOMP_DIR=<dir>` to CMake to use
a checkout elsewhere. `fuse_spu_loops.py` also accepts `--runtime <ps3recomp>/runtime/spu`.

Run it with `scripts\launch_tokyojungle.ps1 -Run -Recommended -GameData <game folder>`
(add `-RenderScale 2 -DisplayVBlank -PresentPhase` for 2K). Movies need `ffmpeg.exe` next to
`tokyojungle.exe` or on `PATH`. US/EU need the decrypted `tj.edat` in place of the encrypted one (or
`TJ_EDAT_FILE` pointing to it); the Asian release has no `tj.edat` and skips it.

Tested game files (SHA-256 and the Redump disc they came from):
[docs/GAME_INPUT_HASHES.md](docs/GAME_INPUT_HASHES.md).
More: [docs/TESTING.md](docs/TESTING.md) (play-test log), [docs/HISTORY-2026-09.md](docs/HISTORY-2026-09.md).

## Repository layout

| Path | Contents |
|---|---|
| `src/` | the game-specific runtime code: entry point, HLE glue, overrides, the save transactions |
| `scripts/` | the recompile steps, the full build (`tj_build_all.ps1`) and the release zip (`make_release.ps1`) |
| `patches/ps3recomp/` | this port's changes to ps3recomp, applied in order by the build |
| `tools/launcher/` | the launcher (`TokyoJungle.exe`) |
| `tools/hle_trace/` | opt-in HLE/syscall trace & RPCS3 diff tools (`make_imports_json.py`, `calltrace.py`, `hle_diff.py`, `rpcs3_probe/`) |
| `.github/` | GitHub Actions release workflow (`workflows/release.yml`) and release notes template |
| `third_party/` | libraries with their own licenses (SMAA, AMD FSR 1, Recomp Achievements SDK + rcheevos/cJSON) |
| `tests/` | native tests and analysis scripts |
| `docs/`, `assets/` | documentation, game file hashes, screenshots and the icon |
| `README.zh-CN.md` | Simplified Chinese README for this fork |

Never commit game files or anything made from them: the decrypted EBOOT, `tj.edat`, the `.rap`,
`generated/` or a built `engine` folder.

## Credits

- **Original port and ps3recomp:** [sp00nznet](https://github.com/sp00nznet).
- **Renderer, 60 FPS and 2K, pacing, stability and controls** (August–October 2026), play-tested
  by [LasVola](https://github.com/LasVola).
- **Automatic build, launcher and build fixes:** [Silvio Diaz](https://github.com/SilvioDiaz).
- **Save transactions** (a failed save keeps the previous one; `src/tj_savedata_transaction.cpp`,
  `docs/SAVEDATA-TRANSACTIONS.md`): [MatyMeatBoy](https://github.com/MatyMeatBoy).
- **This project** (European release and languages, new launcher, 4K, FPS counter, in-game options,
  SMAA): [sumeriangod](https://github.com/sumeriangod).
- **CE-imported audio/GCM fixes and HLE diff tooling:** [dysasm/ps3recomp-ce](https://github.com/dysasm/ps3recomp-ce)
  (authors include Dysasm, Pepa Drozd, Jonathan Del Corpo, soyjxck, tekulvw; exact commits traced in
  `patches/ps3recomp/README.md` and `docs/HLE_TRACE_DIFF.md`).
- **This fork** (`NPHA80203` / `BCAS20233` support, ISO build flow, CJK fonts, CI releases): maintained by
  [hiyochi](https://github.com/hiyochi), with AI-assisted implementation.
- Movies are decoded with [FFmpeg](https://ffmpeg.org); decryption uses [RPCS3](https://rpcs3.net).
  Neither is included in this repository.
- Anti-aliasing: [SMAA](https://github.com/iryoku/smaa) by Jorge Jimenez, Jose I. Echevarria,
  Belen Masia, Fernando Navarro and Diego Gutierrez.
- Spatial upscaling and sharpening: [AMD FidelityFX Super Resolution 1.0 (FSR 1)](https://github.com/GPUOpen-Effects/FidelityFX-FSR)
  by Advanced Micro Devices, Inc.
- Achievement channel: [Recomp Achievements](https://github.com/elripalda/RecompAchievements) (elripalda),
  including rcheevos and cJSON.

## Legal

This is an unofficial fan project, not affiliated with or endorsed by Sony, Japan Studio or
Crispy's. **Tokyo Jungle** is a trademark of Sony Interactive Entertainment. **No game data is
included, and none must be shared:** every player builds from their own legally owned copy. Don't
upload the built `engine` folder, `EBOOT.ELF` or anything in `generated/`; they are made from the
game.

## License

Tokyo Jungle Recomp is licensed under the [MIT License](LICENSE).

It builds on code under other licenses, which keep their own terms:

- [ps3recomp](https://github.com/sp00nznet/ps3recomp) (MIT), which the build takes at a pinned commit
  and patches with `patches/ps3recomp/`
- [SMAA](https://github.com/iryoku/smaa) (MIT, `third_party/smaa/LICENSE.txt`)
- [AMD FSR 1](https://github.com/GPUOpen-Effects/FidelityFX-FSR) (MIT, `third_party/fsr1/LICENSE.txt`, pinned commit `a21ffb8f6c13233ba336352bdff293894c706575`)
- [Recomp Achievements SDK](https://github.com/elripalda/RecompAchievements) (Recomp Achievements License 1.0,
  `third_party/recomp-achievements/LICENSE`, pinned commit `493eca89f4951a6055008bcdba83e00ed39aeae5`; bundled
  rcheevos and cJSON are MIT, licenses under `third_party/recomp-achievements/sdk/third_party/`)

The release zip lists the tools it ships with their licenses in `THIRD-PARTY.txt`. The license
covers this project's own code only. It grants no rights to Sony's game, code or assets, or to
anything generated from your copy.

<div align="center">

**Let's keep Tokyo Jungle alive.**

</div>
