/* TokyoJungle.exe -- launcher with a settings screen (Windows, and SteamOS via Proton).
 *
 * A dark window with the game's own art (PIC1.PNG from the player's game folder) where
 * the player picks the resolution (1280x720 or 2560x1440) and window/full screen and can
 * open the saves and logs folders. It remembers the choice in launcher.ini, then does
 * what `scripts\launch_tokyojungle.ps1 -Run -Recommended` does without PowerShell: sets
 * the same environment, starts the recompiled game and waits for it (so Steam sees the
 * game as running until it closes).
 *
 * Folder layout, relative to this launcher:
 *   NPUA80523\                  extracted game (USRDIR, PARAM.SFO, PIC1.PNG)
 *   engine\  or build\tokyojungle\
 *       tokyojungle.exe  or build-clang\tokyojungle.exe (+ ffmpeg.exe for movies)
 *       input\EBOOT.ELF, input\PARAM.SFO, controls.ini, savedata\
 *   logs\                        created; stdout.log / stderr.log
 *   launcher.ini                 created; the saved choice
 *
 * Command line: -play starts with the saved choice without the window,
 * -2k forces 2560x1440, -4k forces 3840x2160 full screen (on a 4K monitor),
 * -fullscreen forces full screen. Holding Shift while
 * starting shows the window even when "start directly" was ticked.
 * The launcher's own window is English on non-Chinese Windows and Simplified Chinese
 * on Simplified Chinese Windows: override with [launcher] ui_lang=zh / en / auto in
 * launcher.ini, or temporarily with the TJ_UI_LANG=zh / en environment variable.
 *
 * Until the game is built (or after a new release), a setup screen picks a game .iso or an
 * extracted game folder and its license and runs the build (ISOs are unpacked by the build
 * script into gamedata\). A .iso or extracted folder next to this launcher (or a .iso one
 * folder above, when this launcher sits in a subfolder) is filled in automatically. From a
 * source checkout the build clones Git into .build\; from the release zip it uses the bundled
 * source\ and tools\.
 *   --rebuild         builds again from scratch (the setup screen, then -Rebuild)
 *
 * Release self-update (standalone release zips only, not git checkouts or RecompLauncher):
 *   When the window is shown, checks GitHub Releases in the background (unless [launcher]
 *   check_updates=0 in launcher.ini). A newer tag turns the Updates button into Update now.
 *   Downloads the release zip, verifies SHA256SUMS.txt with SHA-256, unpacks to .build\
 *   staging, replaces only release-managed files/dirs with rollback on failure, and restarts
 *   this launcher; saves, settings, engine\, gamedata\ and .iso/.rap files stay. The game is
 *   rebuilt on next start when its version changed. --check-update opens the window and checks
 *   immediately (even with dont_ask=1 / -play). Logs go to logs\launcher-update.log.
 *   RecompLauncher-owned installs always defer to RecompLauncher's own updater: recognised via
 *   RECOMPLAUNCHER* env vars, its library.json (%APPDATA%\com.recomplauncher.app or portable
 *   <dir>\data\library.json) and .recomplauncher-game-update, so direct double-click launches of a
 *   RecompLauncher install neither self-update nor contact GitHub. --prepare exits to the build
 *   before any update initialisation.
 *
 * For RecompLauncher (recomplauncher.json), only used when passed:
 *   --game <folder>   the extracted game folder or a .iso file, anywhere (instead of
 *                     [paths] game=); also --game=<path>
 *   --rap=<file>      the game's .rap license, anywhere (the build's first choice)
 *   --prepare         runs the build on that folder with no window and passes its
 *                     "progress 0.4 Text" lines through on stdout; when engine\ is already
 *                     built from this version and that folder, prints
 *                     "progress 1 Already built" and builds nothing
 */
#define WIN32_LEAN_AND_MEAN
#ifndef UNICODE            /* zig's -municode defines them already */
#define UNICODE
#define _UNICODE
#endif
#define COBJMACROS
#include <windows.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <wincodec.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <richedit.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <tlhelp32.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define MAXP 1024

enum { ID_RES_720 = 101, ID_RES_2K, ID_RES_4K, ID_WINDOWED, ID_FULLSCREEN, ID_LANG, ID_FPS,
       ID_INTRO, ID_SKIP, ID_FSR, ID_HORPLUS, ID_OUT_RES, ID_SAVES, ID_LOGS, ID_DLC, ID_QUIT, ID_PLAY,
       ID_FOLDER, ID_RAP, ID_BUILD, ID_BUILDLOG,   /* the setup screen */
       /* built-in live log view (replaces opening build.log in an external editor) */
       ID_LOG_BACK, ID_LOG_TAB_BUILD, ID_LOG_TAB_STDOUT, ID_LOG_TAB_STDERR, ID_LOG_TAB_DLC,
       ID_LOG_LATEST, ID_LOG_FOLDER, ID_LOG_EDIT, ID_LOG_INFO,
       ID_UPDATE,
       ID_HQ,
       ID_HQ_ANISO, ID_HQ_LOD, ID_HQ_SHADOW, ID_HQ_OFFRT, ID_HQ_SHARP, ID_HQ_GRADE,
       ID_HQ_SMAA_ULTRA, ID_HQ_BB10, ID_HQ_TEX_REP, ID_HQ_TEX_DUMP, ID_HQ_RESET, ID_HQ_OK,
       ID_LAST };
#define ID_TIMER_LOG 2
#define ID_TIMER_UPD 3

typedef struct {
    int scale;       /* 1: 1280x720, 2: 2560x1440, 3: 3840x2160 (full screen on a 4K monitor) */
    int fullscreen;  /* 0: window, 1: borderless full screen */
    int skip;        /* 1: start directly next time */
    int show_fps;    /* 1: FPS counter in the game ([game] show_fps; F1 in game saves it too) */
    int skip_intro;  /* 1: no logos before the title ([game] skip_intro; F1 in game saves it too) */
    int fsr;         /* 1: monitor-native FSR 1 preset state ([video] fsr); never overrides fullscreen */
    int smooth_val;  /* [game] smoothing value to write when smooth_dirty is 1 */
    int smooth_dirty;/* 1: ID_FSR preset queued a smoothing change for save_settings() (memory-only until then) */
    int horplus;     /* saved preference, effective only on wider targets */
    wchar_t out_res[24]; /* post-render resample target: internal | monitor | "1920x1080" ([video] output_res) */
    int language;    /* PS3 system language (CELL_SYSUTIL_LANG_*), -1: not chosen yet */
    /* Opt-in HQ enhancements (tj-hq-enhancements.patch). */
    int aniso;           /* 0 (default), 2, 4, 8, 16 ([video] aniso) */
    wchar_t lod_bias[16];/* "" (default), "auto", "-0.5", "-1.0" ([video] lod_bias) */
    int shadow_scale;    /* 1, 2, 4 ([video] shadow_scale) */
    int offrt_scale;     /* 1, 2, 3 ([video] offrt_scale) */
    int smaa_ultra;      /* 0/1 ([game] smaa_ultra) */
    int post_sharp;      /* 0, 25, 50, 75, 100 ([game] post_sharp) */
    int color_grade;     /* 0 Off, 1 Vivid, 2 Crisp, 3 Custom ([game] color_grade) */
    int backbuffer_10bit;/* 0/1 ([video] backbuffer_10bit) */
    int tex_replace;     /* 0/1 ([video] tex_replace) */
    int tex_dump;        /* 0/1 ([video] tex_dump) */
} Settings;

/* The game's language folders (USRDIR\data\lang\<code>, named after the text files inside:
 * IT holds clg_txtITA.pac) and the PS3 system language that makes the game pick each one.
 * The launcher lists only the folders the player's copy has. */
typedef struct { const wchar_t* code; const wchar_t* name; int ps3; WORD win; } Language;
static const Language g_all_langs[] = {
    { L"EN", L"English",                 1,  LANG_ENGLISH },    /* North America */
    { L"UK", L"English",                 18, LANG_ENGLISH },    /* Europe */
    { L"FR", L"Fran\x00E7" L"ais",       2,  LANG_FRENCH },
    { L"FC", L"Fran\x00E7" L"ais",       2,  LANG_FRENCH },     /* French (Canada) */
    { L"GE", L"Deutsch",                 4,  LANG_GERMAN },
    { L"IT", L"Italiano",                5,  LANG_ITALIAN },
    { L"SP", L"Espa\x00F1" L"ol",        3,  LANG_SPANISH },
    { L"SU", L"Espa\x00F1" L"ol",        3,  LANG_SPANISH },    /* Latin American */
    { L"DU", L"Nederlands",              6,  LANG_DUTCH },
    { L"PR", L"Portugu\x00EA" L"s",      7,  LANG_PORTUGUESE },
    { L"PU", L"Portugu\x00EA" L"s",      17, LANG_PORTUGUESE }, /* Brazilian */
    { L"RU", L"\x0420\x0443\x0441\x0441\x043A\x0438\x0439", 8, LANG_RUSSIAN },
    { L"FI", L"Suomi",                   12, LANG_FINNISH },
    { L"SW", L"Svenska",                 13, LANG_SWEDISH },
    { L"DA", L"Dansk",                   14, LANG_DANISH },
    { L"NO", L"Norsk",                   15, LANG_NORWEGIAN },
    { L"PO", L"Polski",                  16, LANG_POLISH },
    { L"CH", L"\x7E41\x9AD4\x4E2D\x6587",   10, LANG_CHINESE },   /* Traditional Chinese (Asia) */
    { L"KO", L"\xD55C\xAD6D\xC5B4",          9, LANG_KOREAN },    /* Korean (Asia) */
};
#define MAX_LANGS (sizeof g_all_langs / sizeof g_all_langs[0])
static const Language* g_langs[MAX_LANGS];  /* the ones in the game folder */
static int g_lang_count;

static wchar_t g_base[MAXP];
static wchar_t g_data[MAXP];       /* RECOMPLAUNCHER_DATA (or {install}\recompdata), else g_base */
static wchar_t g_ini[MAXP];
static wchar_t g_paths_ini[MAXP];  /* local-only [paths] game= file (not cloud-synced) in data mode */
static wchar_t g_saves[MAXP];
static wchar_t g_logs[MAXP];
static wchar_t g_art[MAXP];   /* the game's PIC1.PNG */
static int g_data_mode;       /* 1: all mutable runtime/build files live under g_data */
static int g_allow_rpcs3_dl;  /* --allow-rpcs3-download (from RecompLauncher prepare.options) */
static Settings g_settings;
static int g_play;

/* Setup screen, shown instead of the settings when the game isn't built yet, was built from
 * another version of the code, or its folder moved: the game folder, its license, then the
 * build with a progress bar. */
static int g_setup;                  /* 1: the window shows the setup steps */
static int g_update;                 /* 1: engine\ is from another version of the code */
static int g_rebuild;                /* --rebuild: regenerate and recompile everything */
static wchar_t g_game[MAXP];         /* the chosen game folder, "" if none */
static const wchar_t* g_release;     /* L"NPUA80523" / L"NPEA00275"; NULL: g_game isn't one */
static wchar_t g_rap[MAXP];          /* the license found for it, "" if none */
static const wchar_t* g_arg_rap;     /* --rap=<file>, passed on to the build; NULL if not given */
static HANDLE g_build_job;           /* the build and everything it starts: closing it stops them */
static int g_building, g_build_ok, g_build_failed;
static double g_build_frac;
static wchar_t g_build_step[256], g_build_error[512];
static ULONGLONG g_build_start;
/* DLC import on the settings screen (reuses build_start / WM_BUILD_* with an explicit flag). */
static wchar_t g_dlc[8 * MAXP];      /* picked DLC .pkg paths, '|' between them */
static wchar_t g_dlc_result[1024], g_dlc_error[1024];
static int g_dlc_running, g_dlc_cancelled;
#define WM_BUILD_PROGRESS (WM_APP + 1)  /* wp: fraction x 1000, lp: malloc'd wide text */
#define WM_BUILD_DONE     (WM_APP + 2)  /* wp: the build's exit code */

/* Built-in live log view state (shared by draw_button, settings_proc and log helpers). */
static int g_log_view;               /* 1: log view controls are shown */
static int g_log_source;             /* 0: build.log, 1: stdout.log, 2: stderr.log, 3: dlc.log */
static HWND g_log_edit;
static unsigned long long g_log_off; /* file bytes consumed so far */
static unsigned char g_log_carry[8]; /* incomplete trailing UTF-8 sequence bytes */
static int g_log_carry_n;
static int g_log_prev_cr;
static int g_log_follow = 1;
static RECT g_log_prev_rect;
static HFONT g_log_font;
static HBRUSH g_log_edit_brush;

/* The commit of this repository the launcher builds: the release and build scripts pass
 * -DTJ_COMMIT=<sha>. A launcher compiled by hand has none: it builds the latest code and
 * takes any engine\. */
#define TJ_STR2(x) #x
#define TJ_STR(x) TJ_STR2(x)
#ifdef TJ_COMMIT
static const char g_commit[] = TJ_STR(TJ_COMMIT);
#else
static const char g_commit[] = "";
#endif
#ifdef TJ_VERSION
static const char g_build_version[] = TJ_STR(TJ_VERSION);
#else
static const char g_build_version[] = "";
#endif

/* Release self-update state (independent of g_update, which is the engine rebuild flag). */
#define UPDATE_REPO "hiyochi/TokyoJungleAsia"
#define UPDATE_API_URL L"https://api.github.com/repos/" L"hiyochi/TokyoJungleAsia" L"/releases/latest"
#define UPDATE_WEB_LATEST_URL L"https://github.com/hiyochi/TokyoJungleAsia/releases/latest"
#define WM_UPDATE_CHECKED  (WM_APP + 10)  /* lp: malloc'd UpdateCheckResult */
#define WM_UPDATE_PROGRESS (WM_APP + 11)  /* wp: 0..100 or -1 marquee, lp: malloc'd text */
#define WM_UPDATE_DONE     (WM_APP + 12)  /* lp: malloc'd UpdateDoneResult */
static char g_version[64];           /* release tag, e.g. "v0.1.1"; "" for unlabelled dev builds */
static int g_update_supported;       /* standalone release bundle, not source/RecompLauncher */
static int g_update_owner_kind;      /* 0: standalone self-update, 1: RecompLauncher, 2: other/source */
static volatile LONG g_upd_checking;
static int g_upd_available;
static char g_upd_tag[64];
static wchar_t g_upd_tag_w[64];
static wchar_t g_upd_status[512];
static int g_upd_status_style;   /* 0: dim info, 1: update available accent, 2: error */
static int g_y_update_info;
static HWND g_main_hwnd, g_upd_wnd;
static int g_upd_pct, g_upd_marquee_pos, g_upd_applying, g_update_restarted;
static wchar_t g_upd_progress_text[512];
static HANDLE g_upd_cancel_event;
static wchar_t g_upd_stage_dir[MAXP];
static wchar_t g_upd_relaunch[MAXP + 4 * MAXP];
static int g_force_update_check;     /* --check-update: show the window and check once */
static int g_auto_update_started;
static const wchar_t* g_arg_game_opt; /* --game from the command line, kept for relaunch */

/* The bootstrap (it used to be BUILD.bat). From the release zip: source\tokyojungle's build
 * script with the zip's tools\ (-Bundled). Otherwise: Git, this launcher's version of the
 * project in .build\tokyojungle, then its build script. Written to .build\setup.ps1 and run. */
static const char k_setup_ps1[] =
    "param([string]$Root, [string]$Game = '', [string]$Commit = '', [switch]$Rebuild, [string]$Rap = '', [string]$DataDir = '', [string]$Dlc = '', [switch]$AllowRpcs3Download, [switch]$KeepLauncher)\r\n"
    "$ErrorActionPreference = 'Continue'\r\n"
    "$utf8NoBom = New-Object System.Text.UTF8Encoding($false)\r\n"
    "[Console]::OutputEncoding = $utf8NoBom\r\n"
    "$OutputEncoding = $utf8NoBom\r\n"
    "$dataRoot = if ($DataDir) { $DataDir } elseif ($env:RECOMPLAUNCHER_DATA) { $env:RECOMPLAUNCHER_DATA } else { $Root }\r\n"
    "$src = Join-Path $dataRoot '.build\\tokyojungle'\r\n"
    "$logName = if ($Dlc) { 'dlc.log' } else { 'build.log' }\r\n"
    "$log = if ($DataDir -or $env:RECOMPLAUNCHER_DATA) { Join-Path (Join-Path $dataRoot 'logs') $logName } else { Join-Path $dataRoot $logName }\r\n"
    "New-Item -ItemType Directory -Force -Path (Split-Path -Parent $log) | Out-Null\r\n"
    "# The release zip brings the project and the tools (source\\, tools\\): no Git, no downloads.\r\n"
    "$bundled = Join-Path $Root 'source\\tokyojungle\\scripts\\tj_build_all.ps1'\r\n"
    "if (Test-Path -LiteralPath $bundled) {\r\n"
    "    $a = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $bundled, '-Root', $Root, '-Progress', '-Bundled')\r\n"
    "    if ($DataDir) { $a += @('-DataDir', $DataDir) }\r\n"
    "    if ($AllowRpcs3Download) { $a += '-AllowRpcs3Download' }\r\n"
    "    if ($Dlc) { $a += @('-Dlc', $Dlc) }\r\n"
    "    if ($Game) { $a += @('-Game', $Game) }\r\n"
    "    if ($Rap) { $a += @('-Rap', $Rap) }\r\n"
    "    if ($Rebuild) { $a += '-Rebuild' }\r\n"
    "    if ($KeepLauncher) { $a += '-KeepLauncher' }\r\n"
    "    & powershell.exe @a\r\n"
    "    exit $LASTEXITCODE\r\n"
    "}\r\n"
    "# DLC from a source checkout uses this checkout's script directly: no git fetch/checkout needed.\r\n"
    "$localBuild = Join-Path $Root 'scripts\\tj_build_all.ps1'\r\n"
    "if ($Dlc -and (Test-Path -LiteralPath $localBuild)) {\r\n"
    "    $a = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $localBuild, '-Root', $Root, '-Progress', '-Dlc', $Dlc)\r\n"
    "    if ($DataDir) { $a += @('-DataDir', $DataDir) }\r\n"
    "    if ($AllowRpcs3Download) { $a += '-AllowRpcs3Download' }\r\n"
    "    & powershell.exe @a\r\n"
    "    exit $LASTEXITCODE\r\n"
    "}\r\n"
    "$repo = if ($env:TJ_REPO) { $env:TJ_REPO } else { 'https://github.com/hiyochi/TokyoJungleAsia.git' }\r\n"
    "function Stop-Setup($t) {\r\n"
    "    Write-Host \"progress 0 ERROR: $t\"\r\n"
    "    Add-Content -LiteralPath $log -Value \"ERROR: $t\"\r\n"
    "    exit 1\r\n"
    "}\r\n"
    "if ($env:RECOMPLAUNCHER -eq '1') { Stop-Setup 'Bundled build files are missing from the installation folder: reinstall this release from RecompLauncher' }\r\n"
    "function Find-Git {\r\n"
    "    $g = Get-Command git.exe -ErrorAction SilentlyContinue | Select-Object -First 1\r\n"
    "    if ($g) { return $g.Source }\r\n"
    "    $p = Join-Path $env:ProgramFiles 'Git\\cmd\\git.exe'\r\n"
    "    if (Test-Path $p) { return $p }\r\n"
    "}\r\n"
    "function Log-Run([scriptblock]$cmd) {\r\n"
    "    $fs = [IO.File]::Open($log, [IO.FileMode]::Append, [IO.FileAccess]::Write, [IO.FileShare]::ReadWrite)\r\n"
    "    try {\r\n"
    "        $sw = New-Object IO.StreamWriter($fs, [Text.Encoding]::UTF8); $sw.AutoFlush = $true\r\n"
    "        try { & $cmd *>&1 | ForEach-Object { $sw.WriteLine(\"$_\") } } finally { $sw.Dispose() }\r\n"
    "    } finally { $fs.Dispose() }\r\n"
    "}\r\n"
    "$git = Find-Git\r\n"
    "if (-not $git -and $env:RECOMPLAUNCHER -eq '1') { Stop-Setup 'Git is missing: install it from git-scm.com, then set up again' }\r\n"
    "if (-not $git) {\r\n"
    "    Write-Host 'progress 0 Installing Git'\r\n"
    "    Log-Run { winget install -e --id Git.Git --silent --accept-package-agreements --accept-source-agreements --disable-interactivity }\r\n"
    "    $git = Find-Git\r\n"
    "    if (-not $git) { Stop-Setup 'Git could not be installed: install it from git-scm.com, then build again' }\r\n"
    "}\r\n"
    "$env:PATH = (Split-Path $git) + ';' + $env:PATH\r\n"
    "if (-not (Test-Path (Join-Path $src '.git'))) {\r\n"
    "    Write-Host 'progress 0 Downloading the project'\r\n"
    "    if (Test-Path $src) { Remove-Item -Recurse -Force $src }\r\n"
    "    Log-Run { git clone -q $repo $src }\r\n"
    "    if ($LASTEXITCODE) { Stop-Setup \"could not download $repo\" }\r\n"
    "} else {\r\n"
    "    Write-Host 'progress 0 Updating the project'\r\n"
    "    Log-Run { git -C $src fetch -q origin }   # offline: the copy already here still builds\r\n"
    "}\r\n"
    "$want = if ($Commit) { $Commit } else { 'origin/HEAD' }\r\n"
    "Log-Run { git -C $src checkout -q -f $want }\r\n"
    "if ($LASTEXITCODE) { Stop-Setup \"could not get version $want of the project\" }\r\n"
    "$a = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', (Join-Path $src 'scripts\\tj_build_all.ps1'),\r\n"
    "       '-Root', $Root, '-Progress')\r\n"
    "if ($DataDir) { $a += @('-DataDir', $DataDir) }\r\n"
    "if ($AllowRpcs3Download) { $a += '-AllowRpcs3Download' }\r\n"
    "if ($Dlc) { $a += @('-Dlc', $Dlc) }\r\n"
    "if ($Game) { $a += @('-Game', $Game) }\r\n"
    "if ($Rap) { $a += @('-Rap', $Rap) }\r\n"
    "if ($Rebuild) { $a += '-Rebuild' }\r\n"
    "& powershell.exe @a\r\n"
    "exit $LASTEXITCODE\r\n";

static const wchar_t* data_dir(void) {
    return g_data[0] ? g_data : g_base;
}

static const wchar_t* paths_ini(void) {
    return g_paths_ini[0] ? g_paths_ini : g_ini;
}

static int is_recomp_env(void) {
    wchar_t v[16];
    return GetEnvironmentVariableW(L"RECOMPLAUNCHER", v, 16) && !wcscmp(v, L"1");
}

static int make_dirs_w(const wchar_t* dir);

static void init_data_paths(void) {
    wchar_t env[MAXP], cand[MAXP];
    g_data_mode = 0;
    DWORD n = GetEnvironmentVariableW(L"RECOMPLAUNCHER_DATA", env, MAXP);
    if (n > 0 && n < MAXP && env[0]) {
        wcsncpy(g_data, env, MAXP - 1);
        g_data[MAXP - 1] = 0;
        g_data_mode = 1;
        make_dirs_w(g_data);
    } else {
        swprintf(cand, MAXP, L"%ls\\recompdata", g_base);
        DWORD attr = GetFileAttributesW(cand);
        if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY)) {
            wcscpy(g_data, cand);
            g_data_mode = 1;
        } else {
            wcscpy(g_data, g_base);
        }
    }
    swprintf(g_ini, MAXP, L"%ls\\launcher.ini", g_data);
    if (g_data_mode) swprintf(g_paths_ini, MAXP, L"%ls\\local-paths.ini", g_data);
    else wcscpy(g_paths_ini, g_ini);
}

static void read_saved_game_path(const wchar_t* def, wchar_t* out, DWORD cap) {
    out[0] = 0;
    GetPrivateProfileStringW(L"paths", L"game", L"", out, cap, paths_ini());
    if (!out[0] && g_data_mode)
        GetPrivateProfileStringW(L"paths", L"game", L"", out, cap, g_ini);
    if (!out[0] && def) {
        wcsncpy(out, def, cap - 1);
        out[cap - 1] = 0;
    }
}

static int exists(const wchar_t* p) {
    return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES;
}

static void join(wchar_t* out, const wchar_t* a, const wchar_t* b) {
    swprintf(out, MAXP, L"%ls\\%ls", a, b);
}

static int is_absolute(const wchar_t* p) {
    return (p[0] && p[1] == L':') || (p[0] == L'\\' && p[1] == L'\\');
}

static void strip_trailing_slashes(wchar_t* p) {
    size_t n = wcslen(p);
    while (n > 3 && (p[n - 1] == L'\\' || p[n - 1] == L'/')) p[--n] = 0;
}

static int fail(const wchar_t* msg, const wchar_t* path) {
    wchar_t text[2 * MAXP];
    swprintf(text, 2 * MAXP, L"%ls\n\n%ls", msg, path ? path : L"");
    MessageBoxW(NULL, text, L"Tokyo Jungle", MB_OK | MB_ICONERROR);
    return 1;
}

static void open_folder(const wchar_t* dir) {
    CreateDirectoryW(dir, NULL);
    ShellExecuteW(NULL, L"open", dir, NULL, NULL, SW_SHOWNORMAL);
}

/* Target output resolutions offered by the Output resolution selector ([video] output_res).
 * Any other "WxH" written into launcher.ini is also accepted and shown verbatim. */
static const wchar_t* const g_out_res_presets[] = {
    L"internal", L"monitor", L"1280x720", L"1600x900", L"1920x1080",
    L"2560x1080", L"2560x1440", L"3440x1440", L"3840x2160"
};
#define OUT_RES_PRESET_COUNT (sizeof g_out_res_presets / sizeof g_out_res_presets[0])

static int parse_out_res_wh(const wchar_t* s, unsigned* w, unsigned* h) {
    if (!s || !*s) return 0;
    wchar_t* end = NULL;
    long lw = wcstol(s, &end, 10);
    if (!end || end == s || (*end != L'x' && *end != L'X')) return 0;
    const wchar_t* hs = end + 1;
    long lh = wcstol(hs, &end, 10);
    if (!end || end == hs || *end) return 0;
    if (lw < 64 || lh < 64 || lw > 16384 || lh > 16384) return 0;
    if (w) *w = (unsigned)lw;
    if (h) *h = (unsigned)lh;
    return 1;
}

static void load_settings(void) {
    /* scale=1..3; older launcher.ini files have resolution_2k=0/1 instead. */
    const int old_2k = GetPrivateProfileIntW(L"video", L"resolution_2k", 0, g_ini) != 0;
    g_settings.scale = GetPrivateProfileIntW(L"video", L"scale", old_2k ? 2 : 1, g_ini);
    if (g_settings.scale < 1 || g_settings.scale > 3) g_settings.scale = 1;
    g_settings.fullscreen = GetPrivateProfileIntW(L"video", L"fullscreen", 0, g_ini) != 0;
    g_settings.skip = GetPrivateProfileIntW(L"launcher", L"dont_ask", 0, g_ini) != 0;
    g_settings.language = GetPrivateProfileIntW(L"game", L"language", -1, g_ini);
    g_settings.show_fps = GetPrivateProfileIntW(L"game", L"show_fps", 0, g_ini) != 0;
    g_settings.skip_intro = GetPrivateProfileIntW(L"game", L"skip_intro", 0, g_ini) != 0;
    g_settings.horplus = GetPrivateProfileIntW(L"video", L"horplus", 0, g_ini) != 0;
    g_settings.fsr = GetPrivateProfileIntW(L"video", L"fsr", 0, g_ini) != 0;
    GetPrivateProfileStringW(L"video", L"output_res", L"internal", g_settings.out_res, 24, g_ini);
    unsigned ow = 0, oh = 0;
    if (_wcsicmp(g_settings.out_res, L"internal") && _wcsicmp(g_settings.out_res, L"monitor") &&
        !parse_out_res_wh(g_settings.out_res, &ow, &oh))
        wcscpy(g_settings.out_res, L"internal");
    /* Older ini with fsr=1 and no output_res entry used monitor-native FSR output. */
    if (g_settings.fsr && !_wcsicmp(g_settings.out_res, L"internal")) {
        wchar_t cur[4];
        GetPrivateProfileStringW(L"video", L"output_res", L"", cur, 4, g_ini);
        if (!cur[0]) wcscpy(g_settings.out_res, L"monitor");
    }
    /* Reflect what will actually run: monitor-native target + FSR 1 filter ([game] smoothing=3).
     * If F1 Smoothing changed the filter to SMAA/FXAA/Off, don't keep the FSR box checked. */
    g_settings.fsr = !_wcsicmp(g_settings.out_res, L"monitor") &&
                     GetPrivateProfileIntW(L"game", L"smoothing", 2, g_ini) == 3;
    g_settings.smooth_dirty = 0;
    /* Opt-in HQ enhancement settings. */
    g_settings.aniso = GetPrivateProfileIntW(L"video", L"aniso", 0, g_ini);
    if (g_settings.aniso != 2 && g_settings.aniso != 4 && g_settings.aniso != 8 && g_settings.aniso != 16)
        g_settings.aniso = 0;
    GetPrivateProfileStringW(L"video", L"lod_bias", L"", g_settings.lod_bias, 16, g_ini);
    g_settings.shadow_scale = GetPrivateProfileIntW(L"video", L"shadow_scale", 1, g_ini);
    if (g_settings.shadow_scale != 2 && g_settings.shadow_scale != 4) g_settings.shadow_scale = 1;
    g_settings.offrt_scale = GetPrivateProfileIntW(L"video", L"offrt_scale", 1, g_ini);
    if (g_settings.offrt_scale < 1 || g_settings.offrt_scale > 3) g_settings.offrt_scale = 1;
    g_settings.smaa_ultra = GetPrivateProfileIntW(L"game", L"smaa_ultra", 0, g_ini) != 0;
    g_settings.post_sharp = GetPrivateProfileIntW(L"game", L"post_sharp", 0, g_ini);
    if (g_settings.post_sharp < 0) g_settings.post_sharp = 0;
    if (g_settings.post_sharp > 100) g_settings.post_sharp = 100;
    g_settings.post_sharp = ((g_settings.post_sharp + 12) / 25) * 25;
    g_settings.color_grade = GetPrivateProfileIntW(L"game", L"color_grade", 0, g_ini);
    if (g_settings.color_grade < 0 || g_settings.color_grade > 3) g_settings.color_grade = 0;
    g_settings.backbuffer_10bit = GetPrivateProfileIntW(L"video", L"backbuffer_10bit", 0, g_ini) != 0;
    g_settings.tex_replace = GetPrivateProfileIntW(L"video", L"tex_replace", 0, g_ini) != 0;
    g_settings.tex_dump = GetPrivateProfileIntW(L"video", L"tex_dump", 0, g_ini) != 0;
}

static void save_settings(void) {
    const wchar_t* scales[] = { L"1", L"2", L"3" };
    wchar_t num[16];
    WritePrivateProfileStringW(L"video", L"scale", scales[g_settings.scale - 1], g_ini);
    WritePrivateProfileStringW(L"video", L"resolution_2k", NULL, g_ini);  /* replaced by scale */
    WritePrivateProfileStringW(L"video", L"fullscreen", g_settings.fullscreen ? L"1" : L"0", g_ini);
    WritePrivateProfileStringW(L"launcher", L"dont_ask", g_settings.skip ? L"1" : L"0", g_ini);
    WritePrivateProfileStringW(L"game", L"show_fps", g_settings.show_fps ? L"1" : L"0", g_ini);
    WritePrivateProfileStringW(L"game", L"skip_intro", g_settings.skip_intro ? L"1" : L"0", g_ini);
    WritePrivateProfileStringW(L"video", L"fsr", g_settings.fsr ? L"1" : L"0", g_ini);
    WritePrivateProfileStringW(L"video", L"horplus", g_settings.horplus ? L"1" : L"0", g_ini);
    WritePrivateProfileStringW(L"video", L"output_res", g_settings.out_res, g_ini);
    swprintf(num, 16, L"%d", g_settings.aniso);
    WritePrivateProfileStringW(L"video", L"aniso", num, g_ini);
    WritePrivateProfileStringW(L"video", L"lod_bias", g_settings.lod_bias[0] ? g_settings.lod_bias : NULL, g_ini);
    swprintf(num, 16, L"%d", g_settings.shadow_scale);
    WritePrivateProfileStringW(L"video", L"shadow_scale", num, g_ini);
    swprintf(num, 16, L"%d", g_settings.offrt_scale);
    WritePrivateProfileStringW(L"video", L"offrt_scale", num, g_ini);
    WritePrivateProfileStringW(L"game", L"smaa_ultra", g_settings.smaa_ultra ? L"1" : L"0", g_ini);
    swprintf(num, 16, L"%d", g_settings.post_sharp);
    WritePrivateProfileStringW(L"game", L"post_sharp", num, g_ini);
    swprintf(num, 16, L"%d", g_settings.color_grade);
    if (g_settings.smooth_dirty) {
        swprintf(num, 16, L"%d", g_settings.smooth_val);
        WritePrivateProfileStringW(L"game", L"smoothing", num, g_ini);
        g_settings.smooth_dirty = 0;
    }
    WritePrivateProfileStringW(L"game", L"color_grade", num, g_ini);
    WritePrivateProfileStringW(L"video", L"backbuffer_10bit", g_settings.backbuffer_10bit ? L"1" : L"0", g_ini);
    WritePrivateProfileStringW(L"video", L"tex_replace", g_settings.tex_replace ? L"1" : L"0", g_ini);
    WritePrivateProfileStringW(L"video", L"tex_dump", g_settings.tex_dump ? L"1" : L"0", g_ini);
    if (g_settings.language >= 0) {
        wchar_t v[8];
        swprintf(v, 8, L"%d", g_settings.language);
        WritePrivateProfileStringW(L"game", L"language", v, g_ini);
    }
}

/* ---- launcher release self-update: pure helpers and Win32 primitives ------- */

static int path_join_cap(wchar_t* out, size_t cap, const wchar_t* a, const wchar_t* b) {
    const size_t la = wcslen(a), lb = wcslen(b);
    const int sep = la > 0 && a[la - 1] != L'\\' && a[la - 1] != L'/';
    if (la + (size_t)sep + lb + 1 > cap) return 0;
    memcpy(out, a, la * sizeof(wchar_t));
    size_t p = la;
    if (sep) out[p++] = L'\\';
    memcpy(out + p, b, (lb + 1) * sizeof(wchar_t));
    return 1;
}

static int path_is_file(const wchar_t* p) {
    DWORD a = GetFileAttributesW(p);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static int path_is_dir(const wchar_t* p) {
    DWORD a = GetFileAttributesW(p);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

static int make_dirs_w(const wchar_t* dir) {
    if (!dir || !dir[0]) return 0;
    if (path_is_dir(dir)) return 1;
    wchar_t tmp[MAXP];
    if (wcslen(dir) >= MAXP) return 0;
    wcscpy(tmp, dir);
    strip_trailing_slashes(tmp);
    wchar_t* slash = wcsrchr(tmp, L'\\');
    if (slash && slash > tmp + 2) {
        *slash = 0;
        if (!make_dirs_w(tmp)) return 0;
    }
    return CreateDirectoryW(dir, NULL) || GetLastError() == ERROR_ALREADY_EXISTS;
}

/* Best-effort tree removal; never follows junctions/symlinks. */
static void remove_tree_w(const wchar_t* path) {
    DWORD a = GetFileAttributesW(path);
    if (a == INVALID_FILE_ATTRIBUTES) return;
    if (a & FILE_ATTRIBUTE_REPARSE_POINT) {
        if (a & FILE_ATTRIBUTE_DIRECTORY) RemoveDirectoryW(path);
        else DeleteFileW(path);
        return;
    }
    if (!(a & FILE_ATTRIBUTE_DIRECTORY)) { DeleteFileW(path); return; }
    wchar_t pattern[MAXP], child[MAXP];
    WIN32_FIND_DATAW fd;
    if (!path_join_cap(pattern, MAXP, path, L"*")) return;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
            if (!path_join_cap(child, MAXP, path, fd.cFileName)) continue;
            remove_tree_w(child);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryW(path);
}

static int env_nonempty(const wchar_t* name) {
    wchar_t v[64];
    DWORD n = GetEnvironmentVariableW(name, v, 64);
    return n > 0 && n < 64;
}

static int update_is_recomp_launcher_managed(const wchar_t* root);
static int update_can_self_update(const wchar_t* root);
static int update_owner_kind(const wchar_t* root);

static int ascii_is_digit(char c) { return c >= '0' && c <= '9'; }
static int ascii_is_alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
static int ascii_is_hex(char c) {
    return ascii_is_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}
static int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return 0;
}

/* Release tags go into URLs and version.txt: allow only safe ASCII identifier characters. */
static int update_valid_tag(const char* s) {
    if (!s) return 0;
    const size_t n = strlen(s);
    if (!n || n >= 64 || s[0] == '.' || s[0] == '-' || s[0] == '_') return 0;
    int has_digit = 0;
    for (size_t i = 0; i < n; i++) {
        char c = s[i];
        if (ascii_is_digit(c)) has_digit = 1;
        else if (!ascii_is_alpha(c) && c != '.' && c != '_' && c != '-' && c != '+') return 0;
    }
    return has_digit && !strstr(s, "..");
}

static const char* skip_v(const char* s) {
    return (s[0] == 'v' || s[0] == 'V') ? s + 1 : s;
}

/* Compare numeric dot-separated core segments (missing segments count as 0). */
static int compare_core_nums(const char* a, const char* ae, const char* b, const char* be) {
    const char *pa = a, *pb = b;
    while (pa < ae || pb < be) {
        const char *qa = pa, *qb = pb;
        while (qa < ae && *qa != '.') qa++;
        while (qb < be && *qb != '.') qb++;
        for (const char* q = pa; q < qa; q++) if (!ascii_is_digit(*q)) return 0;
        for (const char* q = pb; q < qb; q++) if (!ascii_is_digit(*q)) return 0;
        const char *za = pa, *zb = pb;
        while (za < qa && *za == '0') za++;
        while (zb < qb && *zb == '0') zb++;
        const size_t la = (size_t)(qa - za), lb = (size_t)(qb - zb);
        if (la != lb) return la < lb ? -1 : 1;
        const int c = la ? memcmp(za, zb, la) : 0;
        if (c) return c < 0 ? -1 : 1;
        pa = qa < ae ? qa + 1 : ae;
        pb = qb < be ? qb + 1 : be;
    }
    return 0;
}

/* Semver-ish release tag comparison: returns >0 when a is newer than b, 0 equal, <0 older.
 * Leading v is optional; +build metadata is ignored; a prerelease sorts before its release. */
static int update_compare_versions(const char* a, const char* b) {
    if (!a || !b) return 0;
    a = skip_v(a);
    b = skip_v(b);
    const char *ae = a, *be = b;
    while (*ae && *ae != '-' && *ae != '+') ae++;
    while (*be && *be != '-' && *be != '+') be++;
    const int core = compare_core_nums(a, ae, b, be);
    if (core) return core;
    const char *ap = NULL, *ape = NULL, *bp = NULL, *bpe = NULL;
    if (*ae == '-') { ap = ae + 1; ape = ap; while (*ape && *ape != '+') ape++; }
    if (*be == '-') { bp = be + 1; bpe = bp; while (*bpe && *bpe != '+') bpe++; }
    if (ap && bp && ap == ape) ap = NULL;   /* empty '-' suffix: treat as release */
    if (bp && bp == bpe) bp = NULL;
    if (!ap && !bp) return 0;
    if (!ap) return 1;
    if (!bp) return -1;
    for (;;) {
        const char *qa = ap, *qb = bp;
        while (qa < ape && *qa != '.') qa++;
        while (qb < bpe && *qb != '.') qb++;
        int na = qa > ap, nb = qb > bp;
        for (const char* q = ap; q < qa && na; q++) if (!ascii_is_digit(*q)) na = 0;
        for (const char* q = bp; q < qb && nb; q++) if (!ascii_is_digit(*q)) nb = 0;
        int c = 0;
        if (na && nb) {
            const char *za = ap, *zb = bp;
            while (za < qa && *za == '0') za++;
            while (zb < qb && *zb == '0') zb++;
            if (qa - za != qb - zb) c = (qa - za < qb - zb) ? -1 : 1;
            else c = qa > za ? memcmp(za, zb, (size_t)(qa - za)) : 0;
        } else if (na != nb) {
            c = na ? -1 : 1;   /* numeric identifiers sort before alphanumeric ones */
        } else {
            const size_t la = (size_t)(qa - ap), lb = (size_t)(qb - bp), m = la < lb ? la : lb;
            c = m ? memcmp(ap, bp, m) : 0;
            if (!c && la != lb) c = la < lb ? -1 : 1;
        }
        if (c) return c < 0 ? -1 : 1;
        const int more_a = qa < ape, more_b = qb < bpe;
        if (!more_a || !more_b) return more_a ? 1 : more_b ? -1 : 0;
        ap = qa + 1; bp = qb + 1;
    }
}

/* Find "<64 hex>  <filename>" (or " *<filename>") in SHA256SUMS.txt. Returns 1 on match. */
static int update_parse_sha256_sums(const char* data, size_t len, const char* filename, char out[65]) {
    if (!data || !filename || !filename[0]) return 0;
    size_t pos = 0;
    while (pos < len) {
        size_t end = pos;
        while (end < len && data[end] != '\n') end++;
        size_t le = end;
        while (le > pos && (data[le - 1] == '\r' || data[le - 1] == ' ' || data[le - 1] == '\t')) le--;
        size_t p = pos;
        while (p < le && (data[p] == ' ' || data[p] == '\t')) p++;
        if (le - p >= 65) {
            size_t h = p;
            while (h < le && h - p < 64 && ascii_is_hex(data[h])) h++;
            if (h - p == 64 && h < le && (data[h] == ' ' || data[h] == '\t')) {
                while (h < le && (data[h] == ' ' || data[h] == '\t')) h++;
                if (h < le && data[h] == '*') h++;
                if (le - h == strlen(filename) && !memcmp(data + h, filename, le - h)) {
                    for (int i = 0; i < 64; i++) {
                        char c = data[p + i];
                        out[i] = (c >= 'A' && c <= 'F') ? (char)(c - 'A' + 'a') : c;
                    }
                    out[64] = 0;
                    return 1;
                }
            }
        }
        pos = end < len ? end + 1 : len;
    }
    return 0;
}

typedef struct {
    char tag[64];
    char zip_url[1024];
    char sums_url[1024];
    char page_url[1024];
    int draft, prerelease;
} UpdateRelease;

/* Small bounds-checked JSON scanner: enough to read GitHub's release object without a
 * third-party dependency. Unknown values are skipped recursively (depth-capped). */
typedef struct { const char* p; const char* end; } JsonCur;

static void js_ws(JsonCur* c) {
    while (c->p < c->end && (*c->p == ' ' || *c->p == '\t' || *c->p == '\r' || *c->p == '\n')) c->p++;
}

static int js_hex4(JsonCur* c, unsigned* out) {
    if (c->end - c->p < 4) return 0;
    unsigned v = 0;
    for (int i = 0; i < 4; i++) {
        char ch = c->p[i];
        if (!ascii_is_hex(ch)) return 0;
        v = (v << 4) | (unsigned)hex_value(ch);
    }
    c->p += 4;
    *out = v;
    return 1;
}

static void js_putc(char* out, size_t cap, size_t* n, char ch) {
    if (out && cap > 1 && *n < cap - 1) out[*n] = ch;
    (*n)++;
}

static int js_string(JsonCur* c, char* out, size_t cap) {
    js_ws(c);
    if (c->p >= c->end || *c->p != '"') return 0;
    c->p++;
    size_t n = 0;
    while (c->p < c->end) {
        unsigned char ch = (unsigned char)*c->p++;
        if (ch == '"') {
            if (out && cap) out[n < cap ? n : cap - 1] = 0;
            return 1;
        }
        if (ch < 0x20) return 0;
        if (ch != '\\') { js_putc(out, cap, &n, (char)ch); continue; }
        if (c->p >= c->end) return 0;
        char e = *c->p++;
        switch (e) {
        case '"': case '\\': case '/': js_putc(out, cap, &n, e); break;
        case 'b': js_putc(out, cap, &n, '\b'); break;
        case 'f': js_putc(out, cap, &n, '\f'); break;
        case 'n': js_putc(out, cap, &n, '\n'); break;
        case 'r': js_putc(out, cap, &n, '\r'); break;
        case 't': js_putc(out, cap, &n, '\t'); break;
        case 'u': {
            unsigned u;
            if (!js_hex4(c, &u)) return 0;
            if (u >= 0xD800 && u <= 0xDBFF && c->end - c->p >= 6 &&
                c->p[0] == '\\' && c->p[1] == 'u') {
                c->p += 2;
                unsigned lo;
                if (!js_hex4(c, &lo) || lo < 0xDC00 || lo > 0xDFFF) return 0;
                u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
            }
            if (u < 0x80) js_putc(out, cap, &n, (char)u);
            else if (u < 0x800) {
                js_putc(out, cap, &n, (char)(0xC0 | (u >> 6)));
                js_putc(out, cap, &n, (char)(0x80 | (u & 0x3F)));
            } else if (u < 0x10000) {
                js_putc(out, cap, &n, (char)(0xE0 | (u >> 12)));
                js_putc(out, cap, &n, (char)(0x80 | ((u >> 6) & 0x3F)));
                js_putc(out, cap, &n, (char)(0x80 | (u & 0x3F)));
            } else {
                js_putc(out, cap, &n, (char)(0xF0 | (u >> 18)));
                js_putc(out, cap, &n, (char)(0x80 | ((u >> 12) & 0x3F)));
                js_putc(out, cap, &n, (char)(0x80 | ((u >> 6) & 0x3F)));
                js_putc(out, cap, &n, (char)(0x80 | (u & 0x3F)));
            }
            break;
        }
        default: return 0;
        }
    }
    return 0;
}

static int js_skip_value(JsonCur* c, int depth) {
    if (depth > 64) return 0;
    js_ws(c);
    if (c->p >= c->end) return 0;
    char ch = *c->p;
    if (ch == '"') return js_string(c, NULL, 0);
    if (ch == '{') {
        c->p++;
        js_ws(c);
        if (c->p < c->end && *c->p == '}') { c->p++; return 1; }
        for (;;) {
            if (!js_string(c, NULL, 0)) return 0;
            js_ws(c);
            if (c->p >= c->end || *c->p != ':') return 0;
            c->p++;
            if (!js_skip_value(c, depth + 1)) return 0;
            js_ws(c);
            if (c->p < c->end && *c->p == ',') { c->p++; continue; }
            if (c->p < c->end && *c->p == '}') { c->p++; return 1; }
            return 0;
        }
    }
    if (ch == '[') {
        c->p++;
        js_ws(c);
        if (c->p < c->end && *c->p == ']') { c->p++; return 1; }
        for (;;) {
            if (!js_skip_value(c, depth + 1)) return 0;
            js_ws(c);
            if (c->p < c->end && *c->p == ',') { c->p++; continue; }
            if (c->p < c->end && *c->p == ']') { c->p++; return 1; }
            return 0;
        }
    }
    if (c->end - c->p >= 4 && !memcmp(c->p, "true", 4)) { c->p += 4; return 1; }
    if (c->end - c->p >= 5 && !memcmp(c->p, "false", 5)) { c->p += 5; return 1; }
    if (c->end - c->p >= 4 && !memcmp(c->p, "null", 4)) { c->p += 4; return 1; }
    const char* start = c->p;
    while (c->p < c->end && *c->p && strchr("-+0123456789.eE", *c->p)) c->p++;
    return c->p > start;
}

/* Position *out at the value of a top-level member of object [data, data+len). */
static int js_top_find(const char* data, size_t len, const char* key, JsonCur* out) {
    JsonCur c = { data, data + len };
    js_ws(&c);
    if (c.p >= c.end || *c.p != '{') return 0;
    c.p++;
    for (;;) {
        js_ws(&c);
        if (c.p >= c.end || *c.p == '}') return 0;
        char k[128];
        if (!js_string(&c, k, sizeof k)) return 0;
        js_ws(&c);
        if (c.p >= c.end || *c.p != ':') return 0;
        c.p++;
        js_ws(&c);
        if (!strcmp(k, key)) { *out = c; return 1; }
        if (!js_skip_value(&c, 0)) return 0;
        js_ws(&c);
        if (c.p < c.end && *c.p == ',') { c.p++; continue; }
        return 0;
    }
}

static int js_member_string(const char* data, size_t len, const char* key, char* out, size_t cap) {
    JsonCur v;
    if (!js_top_find(data, len, key, &v)) return 0;
    return js_string(&v, out, cap);
}

static int js_member_bool(const char* data, size_t len, const char* key, int* out) {
    JsonCur v;
    if (!js_top_find(data, len, key, &v)) return 0;
    js_ws(&v);
    if (v.end - v.p >= 4 && !memcmp(v.p, "true", 4)) { *out = 1; return 1; }
    if (v.end - v.p >= 5 && !memcmp(v.p, "false", 5)) { *out = 0; return 1; }
    return 0;
}

static int json_https_or_local_url(const char* url, size_t cap) {
    (void)cap;
    if (!url || strncmp(url, "https://", 8) != 0) {
        /* Cleartext URLs are accepted by the parser only for loopback integration tests;
         * runtime URL policy still enforces TJ_UPDATE_ALLOW_LOCAL_HTTP. */
        if (!url || (strncmp(url, "http://127.0.0.1", 16) && strncmp(url, "http://localhost", 16)))
            return 0;
    }
    for (const char* p = url; *p; p++)
        if ((unsigned char)*p < 0x20 || *p == '\\' || *p == '"') return 0;
    return 1;
}

/* Parse GitHub's /releases/latest response and locate the release zip + SHA256SUMS assets. */
static int update_parse_release_json(const char* data, size_t len, UpdateRelease* out) {
    if (!data || !out || !len || len > 4u * 1024u * 1024u) return 0;
    memset(out, 0, sizeof *out);
    if (!js_member_string(data, len, "tag_name", out->tag, sizeof out->tag) ||
        !update_valid_tag(out->tag)) return 0;
    /* draft / prerelease are optional in synthetic test payloads; default to 0. */
    if (!js_member_bool(data, len, "draft", &out->draft)) out->draft = 0;
    if (!js_member_bool(data, len, "prerelease", &out->prerelease)) out->prerelease = 0;
    (void)js_member_string(data, len, "html_url", out->page_url, sizeof out->page_url);

    char want_zip[160], name[160], url[1024];
    snprintf(want_zip, sizeof want_zip, "TokyoJungle-Recomp-%s-Windows-x64.zip", out->tag);
    JsonCur arr;
    if (!js_top_find(data, len, "assets", &arr)) return 0;
    js_ws(&arr);
    if (arr.p >= arr.end || *arr.p != '[') return 0;
    arr.p++;
    for (;;) {
        js_ws(&arr);
        if (arr.p < arr.end && *arr.p == ']') break;
        if (arr.p >= arr.end || *arr.p != '{') return 0;
        const char* obj_start = arr.p;
        if (!js_skip_value(&arr, 1)) return 0;
        const size_t obj_len = (size_t)(arr.p - obj_start);
        name[0] = url[0] = 0;
        if (js_member_string(obj_start, obj_len, "name", name, sizeof name) &&
            js_member_string(obj_start, obj_len, "browser_download_url", url, sizeof url) &&
            json_https_or_local_url(url, sizeof url)) {
            if (!strcmp(name, want_zip) && !out->zip_url[0]) {
                strncpy(out->zip_url, url, sizeof out->zip_url - 1);
                out->zip_url[sizeof out->zip_url - 1] = 0;
            } else if (!strcmp(name, "SHA256SUMS.txt") && !out->sums_url[0]) {
                strncpy(out->sums_url, url, sizeof out->sums_url - 1);
                out->sums_url[sizeof out->sums_url - 1] = 0;
            }
        }
        js_ws(&arr);
        if (arr.p < arr.end && *arr.p == ',') { arr.p++; continue; }
        if (arr.p < arr.end && *arr.p == ']') break;
        return 0;
    }
    return out->zip_url[0] != 0 && out->sums_url[0] != 0;
}

/* ---- Is this folder owned by RecompLauncher? ------------------------------ */

static int normalize_folder_cmp(const wchar_t* in, wchar_t* out, size_t cap) {
    const wchar_t* p = in;
    wchar_t unc[MAXP];
    if (wcsncmp(p, L"\\\\?\\UNC\\", 8) == 0) {
        int n = swprintf(unc, MAXP, L"\\\\%ls", p + 8);
        if (n < 0 || n >= MAXP) return 0;
        p = unc;
    } else if (wcsncmp(p, L"\\\\?\\", 4) == 0) {
        p += 4;
    }
    wchar_t full[MAXP];
    DWORD n = GetFullPathNameW(p, MAXP, full, NULL);
    if (!n || n >= MAXP) return 0;
    for (wchar_t* q = full; *q; q++) if (*q == L'/') *q = L'\\';
    size_t len = wcslen(full);
    while (len > 3 && (full[len - 1] == L'\\' || full[len - 1] == L'/')) full[--len] = 0;
    if (len >= cap) return 0;
    memcpy(out, full, (len + 1) * sizeof(wchar_t));
    return 1;
}

static int same_folder_path(const wchar_t* a, const wchar_t* b) {
    wchar_t na[MAXP], nb[MAXP];
    if (!normalize_folder_cmp(a, na, MAXP) || !normalize_folder_cmp(b, nb, MAXP)) return 0;
    return _wcsicmp(na, nb) == 0;
}

static int installed_entry_matches(const char* obj, size_t olen, const wchar_t* root) {
    char p8[2048];
    if (!js_member_string(obj, olen, "path", p8, sizeof p8) || !p8[0]) return 0;
    wchar_t wpath[2048];
    if (MultiByteToWideChar(CP_UTF8, 0, p8, -1, wpath, 2048) <= 0) return 0;
    return same_folder_path(wpath, root);
}

/* library.json has "installed": { "<id>": { "path": "...", ... } }. Only top-level
 * "path" members of each record count (nested paths in settings/inputs never match). */
static int library_lists_install_dir(const char* data, size_t len, const wchar_t* root) {
    JsonCur cur;
    if (!data || !js_top_find(data, len, "installed", &cur)) return 0;
    js_ws(&cur);
    if (cur.p >= cur.end) return 0;
    const int is_obj = (*cur.p == '{');
    if (!is_obj && *cur.p != '[') return 0;
    const char close_ch = is_obj ? '}' : ']';
    cur.p++;
    js_ws(&cur);
    if (cur.p < cur.end && *cur.p == close_ch) return 0;
    for (;;) {
        if (is_obj) {
            if (!js_string(&cur, NULL, 0)) return 0;   /* map key (install id) */
            js_ws(&cur);
            if (cur.p >= cur.end || *cur.p != ':') return 0;
            cur.p++;
        }
        js_ws(&cur);
        if (cur.p >= cur.end || *cur.p != '{') return 0;
        const char* start = cur.p;
        if (!js_skip_value(&cur, 1)) return 0;
        if (installed_entry_matches(start, (size_t)(cur.p - start), root)) return 1;
        js_ws(&cur);
        if (cur.p < cur.end && *cur.p == ',') { cur.p++; continue; }
        if (cur.p < cur.end && *cur.p == close_ch) return 0;
        return 0;
    }
}

static int library_file_lists_install(const wchar_t* lib_file, const wchar_t* root) {
    HANDLE f = CreateFileW(lib_file, GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    LARGE_INTEGER sz;
    char* buf = NULL;
    int found = 0;
    if (GetFileSizeEx(f, &sz) && sz.QuadPart > 2 && sz.QuadPart <= 32LL * 1024 * 1024) {
        size_t want = (size_t)sz.QuadPart, got_total = 0;
        buf = (char*)malloc(want + 1);
        if (buf) {
            while (got_total < want) {
                DWORD chunk = (DWORD)((want - got_total) > 1024 * 1024 ? 1024 * 1024 : (want - got_total));
                DWORD got = 0;
                if (!ReadFile(f, buf + got_total, chunk, &got, NULL) || !got) break;
                got_total += got;
            }
            CloseHandle(f);
            f = INVALID_HANDLE_VALUE;
            if (got_total == want) {
                buf[want] = 0;
                found = library_lists_install_dir(buf, want, root);
            }
        }
    }
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    free(buf);
    return found;
}

/* Portable RecompLauncher keeps <exe dir>\data\library.json when `portable` / `portable.txt`
 * sits beside RecompLauncher.exe. Check portable copies currently running (covers installs
 * on unrelated drives when RecompLauncher is running in the tray). */
static int running_portable_rl_lists_install(const wchar_t* root) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W pe;
    memset(&pe, 0, sizeof pe);
    pe.dwSize = sizeof pe;
    int found = 0;
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, L"RecompLauncher.exe")) continue;
            HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
            if (!hp) continue;
            wchar_t img[MAXP], pflag[MAXP], lib[MAXP];
            DWORD len = MAXP;
            int ok = QueryFullProcessImageNameW(hp, 0, img, &len) && len < MAXP;
            CloseHandle(hp);
            if (!ok) continue;
            img[len] = 0;
            wchar_t* slash = wcsrchr(img, L'\\');
            if (!slash) continue;
            *slash = 0;
            if (path_join_cap(pflag, MAXP, img, L"portable") && path_is_file(pflag)) ok = 1;
            else if (path_join_cap(pflag, MAXP, img, L"portable.txt") && path_is_file(pflag)) ok = 1;
            else ok = 0;
            if (!ok) continue;
            if (path_join_cap(lib, MAXP, img, L"data\\library.json") &&
                library_file_lists_install(lib, root)) {
                found = 1;
                break;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return found;
}

/* A copy downloaded (or adopted) into RecompLauncher belongs to RecompLauncher's updater,
 * even when the player double-clicks TokyoJungle.exe in Explorer without RecompLauncher's
 * environment variables. recomplauncher.json alone is NOT a marker: standalone release
 * zips contain it too. */
static int path_is_under_folder(const wchar_t* child, const wchar_t* parent) {
    wchar_t nc[MAXP], np[MAXP];
    if (!normalize_folder_cmp(child, nc, MAXP) || !normalize_folder_cmp(parent, np, MAXP)) return 0;
    const size_t lp = wcslen(np);
    return _wcsnicmp(nc, np, lp) == 0 && nc[lp] == L'\\' && nc[lp + 1] != 0;
}

static int update_is_recomp_launcher_managed(const wchar_t* root) {
    if (env_nonempty(L"RECOMPLAUNCHER") || env_nonempty(L"RECOMPLAUNCHER_VERSION") ||
        env_nonempty(L"RECOMPLAUNCHER_MODE") || env_nonempty(L"RECOMPLAUNCHER_DATA"))
        return 1;

    wchar_t p[MAXP];
    /* RecompLauncher's unfinished/in-progress update folder (swap.rs FOLDER). */
    if (path_join_cap(p, MAXP, root, L".recomplauncher-game-update") && exists(p)) return 1;

    /* Standard per-user library index: %APPDATA%\com.recomplauncher.app\library.json. */
    wchar_t appdata[MAXP], libfile[MAXP];
    DWORD n = GetEnvironmentVariableW(L"APPDATA", appdata, MAXP);
    int have_appdata = n > 0 && n < MAXP;
    if (!have_appdata) {
        if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, appdata))) have_appdata = 1;
    }
    if (have_appdata && path_join_cap(libfile, MAXP, appdata, L"com.recomplauncher.app\\library.json") &&
        library_file_lists_install(libfile, root))
        return 1;

    /* Fallback if library.json is damaged and the game sits in RecompLauncher's default
     * library root (<SystemDrive>:\Recomp Library) on a PC with a RecompLauncher data folder. */
    if (have_appdata) {
        wchar_t rl_data[MAXP], sysdrive[32] = L"C:", def_lib[MAXP];
        GetEnvironmentVariableW(L"SystemDrive", sysdrive, 32);
        sysdrive[31] = 0;
        if (path_join_cap(rl_data, MAXP, appdata, L"com.recomplauncher.app") && path_is_dir(rl_data) &&
            path_join_cap(def_lib, MAXP, sysdrive, L"Recomp Library") &&
            path_is_under_folder(root, def_lib))
            return 1;
    }

    if (running_portable_rl_lists_install(root)) return 1;

    /* Portable copies near the game: an ancestor folder with portable(.txt) and data\library.json. */
    wchar_t cur[MAXP];
    wcsncpy(cur, root, MAXP - 1);
    cur[MAXP - 1] = 0;
    strip_trailing_slashes(cur);
    for (int depth = 0; depth < 6 && cur[0]; depth++) {
        int marker = 0;
        if (path_join_cap(p, MAXP, cur, L"portable") && path_is_file(p)) marker = 1;
        else if (path_join_cap(p, MAXP, cur, L"portable.txt") && path_is_file(p)) marker = 1;
        if (marker && path_join_cap(libfile, MAXP, cur, L"data\\library.json") &&
            library_file_lists_install(libfile, root))
            return 1;
        wchar_t* slash = wcsrchr(cur, L'\\');
        if (!slash || slash <= cur + 2) break;
        *slash = 0;
    }
    return 0;
}

/* Returns 0 = standalone self-update allowed, 1 = managed by RecompLauncher, 2 = Git source
 * checkout or a folder without the complete release bundle layout. */
static int update_owner_kind(const wchar_t* root) {
    if (update_is_recomp_launcher_managed(root)) return 1;
    wchar_t p[MAXP];
    if (!path_join_cap(p, MAXP, root, L".git") || exists(p)) return 2;
    if (!path_join_cap(p, MAXP, root, L"source\\tokyojungle\\scripts\\tj_build_all.ps1") || !path_is_file(p)) return 2;
    if (!path_join_cap(p, MAXP, root, L"source\\ps3recomp") || !path_is_dir(p)) return 2;
    if (!path_join_cap(p, MAXP, root, L"tools\\zig\\zig.exe") || !path_is_file(p)) return 2;
    return 0;
}

static int update_can_self_update(const wchar_t* root) {
    return update_owner_kind(root) == 0;
}

static void update_log_line(const wchar_t* fmt, ...) {
    wchar_t dir[MAXP], path[MAXP], body[1800], line[2048];
    if (!path_join_cap(dir, MAXP, g_base, L"logs")) return;
    make_dirs_w(dir);
    if (!path_join_cap(path, MAXP, dir, L"launcher-update.log")) return;
    va_list ap;
    va_start(ap, fmt);
    vswprintf(body, 1800, fmt, ap);
    va_end(ap);
    SYSTEMTIME st;
    GetLocalTime(&st);
    swprintf(line, 2048, L"[%04u-%02u-%02u %02u:%02u:%02u] %ls\r\n",
             st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, body);
    HANDLE f = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    int ulen = WideCharToMultiByte(CP_UTF8, 0, line, -1, NULL, 0, NULL, NULL);
    if (ulen > 1) {
        char* u = (char*)malloc((size_t)ulen);
        if (u) {
            int got = WideCharToMultiByte(CP_UTF8, 0, line, -1, u, ulen, NULL, NULL);
            DWORD w = 0;
            if (got > 1) WriteFile(f, u, (DWORD)(got - 1), &w, NULL);
            free(u);
        }
    }
    CloseHandle(f);
}

static void set_err_win(wchar_t* err, size_t cap, const wchar_t* what, DWORD code) {
    if (err && cap) swprintf(err, cap, L"%ls (error %lu)", what, (unsigned long)code);
}

static void set_err_text(wchar_t* err, size_t cap, const wchar_t* text) {
    if (err && cap) {
        wcsncpy(err, text ? text : L"", cap - 1);
        err[cap - 1] = 0;
    }
}

static int local_http_allowed(void) {
    wchar_t v[16] = L"";
    GetEnvironmentVariableW(L"TJ_UPDATE_ALLOW_LOCAL_HTTP", v, 16);
    return !_wcsicmp(v, L"1") || !_wcsicmp(v, L"true");
}

static int is_loopback_host(const wchar_t* host) {
    return !_wcsicmp(host, L"127.0.0.1") || !_wcsicmp(host, L"localhost") ||
           !_wcsicmp(host, L"::1") || !_wcsicmp(host, L"[::1]");
}

static int narrow_loopback_http(const char* url) {
    return !strncmp(url, "http://127.0.0.1:", 17) || !strncmp(url, "http://127.0.0.1/", 17) ||
           !strncmp(url, "http://localhost:", 17) || !strncmp(url, "http://localhost/", 17) ||
           !strncmp(url, "http://[::1]:", 13) || !strncmp(url, "http://[::1]/", 13);
}

static int release_asset_url_allowed(const char* url) {
    if (!strncmp(url, "https://github.com/", 19)) return 1;
    return local_http_allowed() && narrow_loopback_http(url);
}

/* Crack a URL and enforce HTTPS everywhere except loopback HTTP for explicit local tests. */
static int crack_update_url(const wchar_t* url, URL_COMPONENTSW* uc,
                           wchar_t* host, DWORD host_cap,
                           wchar_t* path, DWORD path_cap,
                           wchar_t* extra, DWORD extra_cap,
                           DWORD* flags, wchar_t* err, size_t err_cap) {
    memset(uc, 0, sizeof *uc);
    host[0] = path[0] = extra[0] = 0;
    uc->dwStructSize = sizeof *uc;
    uc->lpszHostName = host; uc->dwHostNameLength = host_cap;
    uc->lpszUrlPath = path; uc->dwUrlPathLength = path_cap;
    uc->lpszExtraInfo = extra; uc->dwExtraInfoLength = extra_cap;
    if (!WinHttpCrackUrl(url, 0, 0, uc)) {
        set_err_win(err, err_cap, L"Invalid URL", GetLastError());
        return 0;
    }
    if (uc->nScheme == INTERNET_SCHEME_HTTPS) {
        *flags = WINHTTP_FLAG_SECURE;
        return 1;
    }
    if (uc->nScheme == INTERNET_SCHEME_HTTP && is_loopback_host(host) && local_http_allowed()) {
        *flags = 0;
        return 1;
    }
    set_err_text(err, err_cap, L"Refusing non-HTTPS download URL");
    return 0;
}

typedef void (*HttpProgressFn)(uint64_t done, uint64_t total, void* ctx);

typedef struct {
    int allow_api_token;     /* 1: attach GH_TOKEN / GITHUB_TOKEN bearer ONLY on api.github.com HTTPS */
    int stop_on_redirect;    /* 1: return rc=2 on 3xx with resolved Location in loc_out (no redirect follow) */
    wchar_t* loc_out;        /* optional buffer receiving resolved absolute URL when rc == 2 */
    size_t loc_cap;          /* loc_out capacity in wchar_t */
} HttpGetOpts;

/* Bearer tokens are sent ONLY to HTTPS api.github.com (never github.com HTML/CDN, never loopback). */
static int update_attach_token_for(const wchar_t* host, DWORD flags, int opt_auth) {
    return opt_auth && (flags & WINHTTP_FLAG_SECURE) != 0 && !_wcsicmp(host, L"api.github.com");
}

/* GET a URL into a malloc'd memory buffer (file_out == NULL) or a file on disk.
 * Returns 1 on success, 0 on error, -1 on cancel, or 2 when opts->stop_on_redirect sees a 3xx. */
static int http_get(const wchar_t* url, const wchar_t* file_out, size_t max_mem,
                    unsigned char** mem_out, size_t* mem_len, HANDLE cancel_event,
                    HttpProgressFn on_progress, void* progress_ctx, const HttpGetOpts* opts,
                    wchar_t* err, size_t err_cap) {
    int rc = 0;
    HINTERNET hSession = NULL, hConnect = NULL, hReq = NULL;
    HANDLE out_file = INVALID_HANDLE_VALUE;
    unsigned char* mem = NULL;
    size_t mem_cap = 0, mem_used = 0;
    wchar_t cur_url[4096];
    wcsncpy(cur_url, url, 4095);
    cur_url[4095] = 0;

    hSession = WinHttpOpen(L"TokyoJungle-Recomp-Launcher/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                          WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        set_err_win(err, err_cap, L"WinHttpOpen failed", GetLastError());
        return 0;
    }
    /* Resolve/connect/send 15s, receive 30s of inactivity (a 220 MB download may run long). */
    WinHttpSetTimeouts(hSession, 15000, 15000, 15000, 30000);
    DWORD disable_redirects = WINHTTP_DISABLE_REDIRECTS;
    WinHttpSetOption(hSession, WINHTTP_OPTION_DISABLE_FEATURE, &disable_redirects, sizeof disable_redirects);

    for (int redirect = 0; redirect < 6; redirect++) {
        URL_COMPONENTSW uc;
        wchar_t host[256], path[2048], extra[2048], req_path[4096];
        DWORD rflags = 0;
        if (!crack_update_url(cur_url, &uc, host, 256, path, 2048, extra, 2048,
                              &rflags, err, err_cap)) goto done;
        int n = swprintf(req_path, 4096, L"%ls%ls", path, extra);
        if (n < 0 || n >= 4096) {
            set_err_text(err, err_cap, L"URL path too long");
            goto done;
        }
        hConnect = WinHttpConnect(hSession, host, uc.nPort, 0);
        if (!hConnect) {
            set_err_win(err, err_cap, L"WinHttpConnect failed", GetLastError());
            goto done;
        }
        hReq = WinHttpOpenRequest(hConnect, L"GET", req_path, NULL, WINHTTP_NO_REFERER,
                                  WINHTTP_DEFAULT_ACCEPT_TYPES, rflags);
        if (!hReq) {
            set_err_win(err, err_cap, L"WinHttpOpenRequest failed", GetLastError());
            goto done;
        }
        /* WINHTTP_DISABLE_REDIRECTS only takes effect on a request handle; WinHTTP ignores it
         * on the session handle. Manual loop below (or stop_on_redirect) handles all 3xx. */
        {
            DWORD dis_redir = WINHTTP_DISABLE_REDIRECTS;
            if (!WinHttpSetOption(hReq, WINHTTP_OPTION_DISABLE_FEATURE, &dis_redir, sizeof dis_redir)) {
                set_err_win(err, err_cap, L"Could not disable automatic HTTP redirect", GetLastError());
                goto done;
            }
        }
        wchar_t hdrs[4096], tok[2048];
        wcscpy(hdrs, L"Accept: */*\r\nX-GitHub-Api-Version: 2022-11-28");
        tok[0] = 0;
        if (opts && update_attach_token_for(host, rflags, opts->allow_api_token)) {
            DWORD tn = GetEnvironmentVariableW(L"GH_TOKEN", tok, 2048);
            if (!tn || tn >= 2048) tn = GetEnvironmentVariableW(L"GITHUB_TOKEN", tok, 2048);
            if (tn > 0 && tn < 2048) {
                while (tn > 0 && (tok[tn - 1] == L' ' || tok[tn - 1] == L'\r' ||
                                  tok[tn - 1] == L'\n' || tok[tn - 1] == L'\t')) tok[--tn] = 0;
                int bad = 0;
                for (DWORD i = 0; i < tn; i++) if (tok[i] <= L' ' || tok[i] >= 0x7F) bad = 1;
                if (tn >= 8 && tn <= 1024 && !bad) {
                    wchar_t hdr2[4096];
                    int m = swprintf(hdr2, 4096, L"%ls\r\nAuthorization: Bearer %ls", hdrs, tok);
                    if (m > 0 && m < 4096) {
                        wcsncpy(hdrs, hdr2, 4095);
                        hdrs[4095] = 0;
                    }
                    SecureZeroMemory(hdr2, sizeof hdr2);
                }
            }
        }
        SecureZeroMemory(tok, sizeof tok);
        WinHttpAddRequestHeaders(hReq, hdrs, (DWORD)-1L, WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
        SecureZeroMemory(hdrs, sizeof hdrs);
        if (!WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) {
            DWORD gle = GetLastError();
            set_err_win(err, err_cap, L"Connecting to update server failed", gle);
            goto done;
        }
        if (!WinHttpReceiveResponse(hReq, NULL)) {
            DWORD gle = GetLastError();
            set_err_win(err, err_cap, L"Waiting for update server response failed", gle);
            goto done;
        }
        DWORD status = 0, status_sz = sizeof status;
        WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_sz, WINHTTP_NO_HEADER_INDEX);
        if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
            DWORD lsz = 0;
            WinHttpQueryHeaders(hReq, WINHTTP_QUERY_LOCATION, WINHTTP_HEADER_NAME_BY_INDEX,
                                NULL, &lsz, WINHTTP_NO_HEADER_INDEX);
            if (!lsz || lsz > 65536 || redirect == 5) {
                set_err_text(err, err_cap, L"Invalid or excessive HTTP redirect from update server");
                goto done;
            }
            wchar_t* loc = (wchar_t*)calloc(lsz / sizeof(wchar_t) + 8, sizeof(wchar_t));
            if (!loc) { set_err_text(err, err_cap, L"Out of memory"); goto done; }
            DWORD cap_bytes = lsz;
            BOOL got_loc = WinHttpQueryHeaders(hReq, WINHTTP_QUERY_LOCATION,
                                               WINHTTP_HEADER_NAME_BY_INDEX, loc, &cap_bytes,
                                               WINHTTP_NO_HEADER_INDEX);
            wchar_t next[4096];
            int ok_next = 0;
            if (got_loc && loc[0]) {
                if (!_wcsnicmp(loc, L"https://", 8) || !_wcsnicmp(loc, L"http://", 7)) {
                    wcsncpy(next, loc, 4095); next[4095] = 0; ok_next = wcslen(loc) < 4096;
                } else if (loc[0] == L'/') {
                    const wchar_t* scheme = rflags ? L"https" : L"http";
                    const wchar_t* pre = wcschr(host, L':') && host[0] != L'[' ? L"[" : L"";
                    const wchar_t* post = wcschr(host, L':') && host[0] != L'[' ? L"]" : L"";
                    int m = swprintf(next, 4096, L"%ls://%ls%ls%ls:%u%ls", scheme, pre, host, post,
                                     (unsigned)uc.nPort, loc);
                    ok_next = m >= 0 && m < 4096;
                }
            }
            free(loc);
            if (!ok_next) {
                set_err_text(err, err_cap, L"Could not resolve update server redirect");
                goto done;
            }
            if (opts && opts->stop_on_redirect) {
                if (opts->loc_out && opts->loc_cap) {
                    wcsncpy(opts->loc_out, next, opts->loc_cap - 1);
                    opts->loc_out[opts->loc_cap - 1] = 0;
                }
                rc = 2;
                goto done;
            }
            wcsncpy(cur_url, next, 4095);
            cur_url[4095] = 0;
            WinHttpCloseHandle(hReq); hReq = NULL;
            WinHttpCloseHandle(hConnect); hConnect = NULL;
            continue;
        }
        if (status != 200) {
            if (err && err_cap) {
                wchar_t rl[32] = L"", msg_w[200] = L"";
                DWORD rlsz = sizeof rl;
                if (WinHttpQueryHeaders(hReq, WINHTTP_QUERY_CUSTOM, L"X-RateLimit-Remaining",
                                        rl, &rlsz, WINHTTP_NO_HEADER_INDEX)) {
                    rl[31] = 0;
                    for (int i = 0; rl[i]; i++) if (rl[i] < L'0' || rl[i] > L'9') rl[i] = L'0';
                } else rl[0] = 0;
                char ebuf[8193];
                size_t eused = 0;
                while (eused < 8192) {
                    DWORD got = 0;
                    DWORD chunk = (8192 - eused) < 2048 ? (DWORD)(8192 - eused) : 2048;
                    if (!WinHttpReadData(hReq, ebuf + eused, chunk, &got) || !got) break;
                    eused += got;
                }
                ebuf[eused] = 0;
                if (eused > 0) {
                    char m[320];
                    m[0] = 0;
                    if (js_member_string(ebuf, eused, "message", m, sizeof m) && m[0]) {
                        if (MultiByteToWideChar(CP_UTF8, 0, m, -1, msg_w, 200) <= 0) msg_w[0] = 0;
                        for (int i = 0; msg_w[i]; i++)
                            if (msg_w[i] == L'\r' || msg_w[i] == L'\n' || msg_w[i] == L'\t') msg_w[i] = L' ';
                    }
                }
                if (rl[0] && msg_w[0])
                    swprintf(err, err_cap, L"Update server returned HTTP %lu (x-ratelimit-remaining=%.16ls): %.130ls",
                             (unsigned long)status, rl, msg_w);
                else if (rl[0])
                    swprintf(err, err_cap, L"Update server returned HTTP %lu (x-ratelimit-remaining=%.16ls)",
                             (unsigned long)status, rl);
                else if (msg_w[0])
                    swprintf(err, err_cap, L"Update server returned HTTP %lu: %.150ls", (unsigned long)status, msg_w);
                else
                    swprintf(err, err_cap, L"Update server returned HTTP %lu", (unsigned long)status);
            }
            goto done;
        }

        ULONGLONG total = 0;
        wchar_t cl[64];
        DWORD clsz = sizeof cl;
        if (WinHttpQueryHeaders(hReq, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX,
                                cl, &clsz, WINHTTP_NO_HEADER_INDEX)) {
            cl[63] = 0;
            total = _wcstoui64(cl, NULL, 10);
        }
        if (file_out) {
            out_file = CreateFileW(file_out, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                                   FILE_ATTRIBUTE_NORMAL, NULL);
            if (out_file == INVALID_HANDLE_VALUE) {
                set_err_win(err, err_cap, L"Could not write download to disk", GetLastError());
                goto done;
            }
        } else {
            mem_cap = total > 0 && total <= max_mem ? (size_t)total + 1 : 65536;
            if (mem_cap > max_mem + 1) mem_cap = max_mem + 1;
            mem = (unsigned char*)malloc(mem_cap);
            if (!mem) { set_err_text(err, err_cap, L"Out of memory"); goto done; }
        }

        unsigned char buf[65536];
        uint64_t done_bytes = 0;
        for (;;) {
            if (cancel_event && WaitForSingleObject(cancel_event, 0) == WAIT_OBJECT_0) {
                rc = -1;
                goto done;
            }
            DWORD got = 0;
            if (!WinHttpReadData(hReq, buf, sizeof buf, &got)) {
                DWORD gle = GetLastError();
                if (cancel_event && WaitForSingleObject(cancel_event, 0) == WAIT_OBJECT_0) rc = -1;
                else { set_err_win(err, err_cap, L"Download interrupted", gle); rc = 0; }
                goto done;
            }
            if (!got) break;
            if (file_out) {
                DWORD wrote = 0;
                if (!WriteFile(out_file, buf, got, &wrote, NULL) || wrote != got) {
                    set_err_win(err, err_cap, L"Writing downloaded file failed", GetLastError());
                    goto done;
                }
            } else {
                if (mem_used + got > max_mem) {
                    set_err_text(err, err_cap, L"Update response exceeded size limit");
                    goto done;
                }
                if (mem_used + got + 1 > mem_cap) {
                    size_t nc = mem_cap * 2;
                    if (nc < mem_used + got + 1) nc = mem_used + got + 1;
                    if (nc > max_mem + 1) nc = max_mem + 1;
                    unsigned char* nm = (unsigned char*)realloc(mem, nc);
                    if (!nm) { set_err_text(err, err_cap, L"Out of memory"); goto done; }
                    mem = nm; mem_cap = nc;
                }
                memcpy(mem + mem_used, buf, got);
                mem_used += got;
                mem[mem_used] = 0;
            }
            done_bytes += got;
            if (on_progress) on_progress(done_bytes, total, progress_ctx);
        }
        if (out_file != INVALID_HANDLE_VALUE) { CloseHandle(out_file); out_file = INVALID_HANDLE_VALUE; }
        if (!file_out) {
            if (mem_used + 1 > mem_cap) {
                unsigned char* nm = (unsigned char*)realloc(mem, mem_used + 1);
                if (nm) { mem = nm; mem_cap = mem_used + 1; }
            }
            mem[mem_used] = 0;
            if (mem_out) *mem_out = mem; else free(mem);
            if (mem_len) *mem_len = mem_used;
            mem = NULL;
        }
        rc = 1;
        break;
    }

done:
    if (hReq) WinHttpCloseHandle(hReq);
    if (hConnect) WinHttpCloseHandle(hConnect);
    if (hSession) WinHttpCloseHandle(hSession);
    if (out_file != INVALID_HANDLE_VALUE) CloseHandle(out_file);
    free(mem);
    return rc;
}

static int is_cancelled(HANDLE ev) {
    return ev && WaitForSingleObject(ev, 0) == WAIT_OBJECT_0;
}

/* Return codes shared by check / stage helpers: 1 ok, 0 failure, -1 cancelled. */
enum {
    UPD_PHASE_CHECKSUM = 0, UPD_PHASE_DOWNLOAD, UPD_PHASE_VERIFY,
    UPD_PHASE_EXTRACT, UPD_PHASE_APPLY
};
typedef void (*UpdateProgressFn)(int percent, int phase, uint64_t done, uint64_t total, void* ctx);

/* CNG SHA-256 of a file; returns 1 ok, 0 error, -1 cancelled. */
static int update_sha256_file(const wchar_t* path, char out_hex[65], HANDLE cancel_event,
                              UpdateProgressFn cb, void* cb_ctx, int base_pct, int span_pct) {
    BCRYPT_ALG_HANDLE alg = NULL;
    BCRYPT_HASH_HANDLE hHash = NULL;
    unsigned char* hash_obj = NULL;
    unsigned char* buf = NULL;
    HANDLE f = INVALID_HANDLE_VALUE;
    int rc = 0;
    ULONG obj_len = 0, hash_len = 0, cb_size = 0;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0) != 0) goto done;
    if (BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, (PUCHAR)&obj_len, sizeof obj_len, &cb_size, 0) != 0 ||
        BCryptGetProperty(alg, BCRYPT_HASH_LENGTH, (PUCHAR)&hash_len, sizeof hash_len, &cb_size, 0) != 0 ||
        !obj_len || hash_len < 32) goto done;
    hash_obj = (unsigned char*)malloc(obj_len);
    buf = (unsigned char*)malloc(1024 * 1024);
    if (!hash_obj || !buf) goto done;
    if (BCryptCreateHash(alg, &hHash, hash_obj, obj_len, NULL, 0, 0) != 0) goto done;
    f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                    NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) goto done;
    LARGE_INTEGER fsz;
    uint64_t total = GetFileSizeEx(f, &fsz) && fsz.QuadPart > 0 ? (uint64_t)fsz.QuadPart : 0;
    uint64_t done_bytes = 0;
    if (cb) cb(base_pct, UPD_PHASE_VERIFY, 0, total, cb_ctx);
    for (;;) {
        if (is_cancelled(cancel_event)) { rc = -1; goto done; }
        DWORD got = 0;
        if (!ReadFile(f, buf, 1024 * 1024, &got, NULL)) goto done;
        if (!got) break;
        if (BCryptHashData(hHash, buf, got, 0) != 0) goto done;
        done_bytes += got;
        int pct = base_pct;
        if (total > 0) {
            uint64_t adv = (uint64_t)span_pct * done_bytes / total;
            if (adv > (uint64_t)span_pct) adv = (uint64_t)span_pct;
            pct = base_pct + (int)adv;
        }
        if (cb) cb(pct, UPD_PHASE_VERIFY, done_bytes, total, cb_ctx);
    }
    unsigned char digest[32];
    if (BCryptFinishHash(hHash, digest, sizeof digest, 0) != 0) goto done;
    static const char hex[] = "0123456789abcdef";
    for (int i = 0; i < 32; i++) {
        out_hex[i * 2] = hex[digest[i] >> 4];
        out_hex[i * 2 + 1] = hex[digest[i] & 15];
    }
    out_hex[64] = 0;
    rc = 1;

done:
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    if (hHash) BCryptDestroyHash(hHash);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    free(hash_obj);
    free(buf);
    return rc;
}

static void ascii_to_wide(const char* s, wchar_t* out, size_t cap) {
    size_t i = 0;
    if (!cap) return;
    for (; s && s[i] && i + 1 < cap; i++) out[i] = (wchar_t)(unsigned char)s[i];
    out[i] = 0;
}

static void url_to_wide(const char* s, wchar_t* out, size_t cap) {
    if (!cap) return;
    if (MultiByteToWideChar(CP_UTF8, 0, s, -1, out, (int)cap) <= 0) ascii_to_wide(s, out, cap);
}

/* Extract tag from "<base>/releases/tag/<tag>[?...]" (already prefix-validated by caller). */
static int update_extract_tag_from_location(const char* loc_url, char* tag_out, size_t tag_cap) {
    if (!loc_url || !tag_out || tag_cap < 2) return 0;
    const char* marker = "/releases/tag/";
    const char* p = strstr(loc_url, marker);
    if (!p) return 0;
    p += strlen(marker);
    const char* e = p;
    while (*e && *e != '?' && *e != '#' && *e != '/') e++;
    size_t n = (size_t)(e - p);
    if (!n || n >= tag_cap || n >= 64) return 0;
    memcpy(tag_out, p, n);
    tag_out[n] = 0;
    return update_valid_tag(tag_out);
}

/* Resolve latest tag via github.com's HTML /releases/latest 302 Location (no REST API rate
 * limit and no token). Builds download URLs from the validated tag under dl_base. */
static int update_check_via_tag_page(const wchar_t* page_url, const char* expect_tag_prefix,
                                     const char* dl_base, HANDLE cancel_event,
                                     UpdateRelease* out, wchar_t* err, size_t err_cap) {
    wchar_t loc_w[4096];
    loc_w[0] = 0;
    HttpGetOpts opts;
    memset(&opts, 0, sizeof opts);
    opts.stop_on_redirect = 1;
    opts.loc_out = loc_w;
    opts.loc_cap = 4096;
    int rc = http_get(page_url, NULL, 0, NULL, NULL, cancel_event, NULL, NULL, &opts, err, err_cap);
    if (rc == -1 || is_cancelled(cancel_event)) {
        set_err_text(err, err_cap, L"Update check cancelled");
        return -1;
    }
    if (rc != 2) {
        if (err && err_cap && !err[0]) set_err_text(err, err_cap, L"Latest release page returned no redirect");
        return 0;
    }
    char loc_n[4096], tag[64];
    if (WideCharToMultiByte(CP_UTF8, 0, loc_w, -1, loc_n, (int)sizeof loc_n, NULL, NULL) <= 0 ||
        strncmp(loc_n, expect_tag_prefix, strlen(expect_tag_prefix)) != 0 ||
        !update_extract_tag_from_location(loc_n, tag, sizeof tag)) {
        set_err_text(err, err_cap, L"Latest release redirect is not an expected release tag URL");
        return 0;
    }
    UpdateRelease tmp;
    memset(&tmp, 0, sizeof tmp);
    strcpy(tmp.tag, tag);
    int nz = snprintf(tmp.zip_url, sizeof tmp.zip_url,
                      "%s/download/%s/TokyoJungle-Recomp-%s-Windows-x64.zip", dl_base, tag, tag);
    int ns = snprintf(tmp.sums_url, sizeof tmp.sums_url,
                      "%s/download/%s/SHA256SUMS.txt", dl_base, tag);
    int np = snprintf(tmp.page_url, sizeof tmp.page_url, "%s/tag/%s", dl_base, tag);
    if (nz < 0 || nz >= (int)sizeof tmp.zip_url || ns < 0 || ns >= (int)sizeof tmp.sums_url ||
        np < 0 || np >= (int)sizeof tmp.page_url) {
        set_err_text(err, err_cap, L"Release download URL too long");
        return 0;
    }
    tmp.draft = tmp.prerelease = 0;   /* GitHub /releases/latest is non-draft, non-prerelease */
    if (!release_asset_url_allowed(tmp.zip_url) || !release_asset_url_allowed(tmp.sums_url)) {
        set_err_text(err, err_cap, L"Release asset URL is not on official github.com host");
        return 0;
    }
    *out = tmp;
    return 1;
}

static int update_check_latest(const wchar_t* api_url, HANDLE cancel_event,
                               UpdateRelease* out, wchar_t* err, size_t err_cap) {
    wchar_t env_url[2048], url_buf[2048];
    const wchar_t* use_url = api_url;
    if (!use_url || !use_url[0]) {
        use_url = UPDATE_API_URL;
        if (local_http_allowed() &&
            GetEnvironmentVariableW(L"TJ_UPDATE_API_URL", env_url, 2048) && env_url[0]) {
            use_url = env_url;
        }
    }
    wcsncpy(url_buf, use_url, 2047); url_buf[2047] = 0;
    char narrow[2048];
    int n = WideCharToMultiByte(CP_UTF8, 0, url_buf, -1, narrow, sizeof narrow, NULL, NULL);
    static const char api_prefix[] = "https://api.github.com/repos/" "hiyochi/TokyoJungleAsia" "/releases";
    int ok_url = n > 0 && (!wcscmp(url_buf, UPDATE_API_URL) ||
                           !strncmp(narrow, api_prefix, sizeof api_prefix - 1) ||
                           (local_http_allowed() && narrow_loopback_http(narrow)));
    if (!ok_url) {
        set_err_text(err, err_cap, L"Refusing untrusted update feed URL");
        return 0;
    }

    /* Official default feed: try token-free HTML 302 tag resolution first (immune to the
     * 60 req/h unauthenticated API rate limit), then fall back to the REST JSON API with
     * optional GH_TOKEN / GITHUB_TOKEN auth. Explicit/local URLs use the JSON path directly
     * so local test servers control asset URLs. */
    if (!wcscmp(url_buf, UPDATE_API_URL)) {
        wchar_t web_err[512];
        web_err[0] = 0;
        int wrc = update_check_via_tag_page(
            UPDATE_WEB_LATEST_URL,
            "https://github.com/hiyochi/TokyoJungleAsia/releases/tag/",
            "https://github.com/hiyochi/TokyoJungleAsia/releases",
            cancel_event, out, web_err, sizeof web_err / sizeof web_err[0]);
        if (wrc == 1) return 1;
        if (wrc == -1 || is_cancelled(cancel_event)) {
            set_err_text(err, err_cap, L"Update check cancelled");
            return -1;
        }
    }

    unsigned char* data = NULL;
    size_t len = 0;
    HttpGetOpts api_opts;
    memset(&api_opts, 0, sizeof api_opts);
    api_opts.allow_api_token = 1;
    int rc = http_get(url_buf, NULL, 4u * 1024u * 1024u, &data, &len, cancel_event,
                      NULL, NULL, &api_opts, err, err_cap);
    if (rc != 1) {
        if (rc == -1) set_err_text(err, err_cap, L"Update check cancelled");
        return rc;
    }
    UpdateRelease tmp;
    int ok = update_parse_release_json((const char*)data, len, &tmp);
    free(data);
    if (!ok) {
        set_err_text(err, err_cap, L"Could not parse release metadata (missing tag or assets)");
        return 0;
    }
    if (tmp.draft || tmp.prerelease) {
        set_err_text(err, err_cap, L"Latest release is marked draft or prerelease");
        return 0;
    }
    if (!release_asset_url_allowed(tmp.zip_url) || !release_asset_url_allowed(tmp.sums_url)) {
        set_err_text(err, err_cap, L"Release asset URL is not on official github.com host");
        return 0;
    }
    *out = tmp;   /* commit to caller's struct only after every check succeeded */
    return 1;
}

static int run_tar_extract(const wchar_t* zip_path, const wchar_t* extract_dir,
                           HANDLE cancel_event, wchar_t* err, size_t err_cap) {
    wchar_t sysdir[MAXP], tar_exe[MAXP];
    DWORD n = GetEnvironmentVariableW(L"SystemRoot", sysdir, MAXP);
    if (!n || n >= MAXP) wcscpy(sysdir, L"C:\\Windows");
    if (!path_join_cap(tar_exe, MAXP, sysdir, L"System32\\tar.exe") || !path_is_file(tar_exe)) {
        set_err_text(err, err_cap, L"Windows System32 tar.exe was not found");
        return 0;
    }
    if (!make_dirs_w(extract_dir)) {
        set_err_win(err, err_cap, L"Could not create extraction folder", GetLastError());
        return 0;
    }
    wchar_t cmd[3 * MAXP + 32];
    int cn = swprintf(cmd, 3 * MAXP + 32, L"\"%ls\" -xf \"%ls\" -C \"%ls\"",
                      tar_exe, zip_path, extract_dir);
    if (cn < 0 || cn >= (int)(3 * MAXP + 32)) {
        set_err_text(err, err_cap, L"Extraction path too long");
        return 0;
    }
    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, FALSE };
    STARTUPINFOW si = { sizeof si };
    PROCESS_INFORMATION pi;
    memset(&pi, 0, sizeof pi);
    HANDLE job = CreateJobObjectW(&sa, NULL);
    if (job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION lim;
        memset(&lim, 0, sizeof lim);
        lim.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(job, JobObjectExtendedLimitInformation, &lim, sizeof lim);
    }
    BOOL started = CreateProcessW(tar_exe, cmd, NULL, NULL, FALSE,
                                  CREATE_NO_WINDOW | CREATE_SUSPENDED, NULL, extract_dir, &si, &pi);
    if (!started) {
        DWORD gle = GetLastError();
        if (job) CloseHandle(job);
        set_err_win(err, err_cap, L"Could not start tar.exe to extract update", gle);
        return 0;
    }
    if (job) AssignProcessToJobObject(job, pi.hProcess);
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);

    int rc = 0;
    ULONGLONG t0 = GetTickCount64();
    for (;;) {
        DWORD wr = WaitForSingleObject(pi.hProcess, 150);
        if (wr == WAIT_OBJECT_0) {
            DWORD code = 1;
            GetExitCodeProcess(pi.hProcess, &code);
            if (code == 0) rc = 1;
            else {
                if (err && err_cap) swprintf(err, err_cap, L"tar.exe failed to extract release (exit code %lu)",
                                             (unsigned long)code);
                rc = 0;
            }
            break;
        }
        if (is_cancelled(cancel_event)) {
            if (job) CloseHandle(job);
            job = NULL;   /* kill-on-close already ended tar and its children */
            TerminateProcess(pi.hProcess, 1);
            WaitForSingleObject(pi.hProcess, 3000);
            rc = -1;
            break;
        }
        if (GetTickCount64() - t0 > 20ULL * 60ULL * 1000ULL) {
            TerminateProcess(pi.hProcess, 1);
            WaitForSingleObject(pi.hProcess, 3000);
            set_err_text(err, err_cap, L"Extracting release timed out");
            rc = 0;
            break;
        }
    }
    if (job) CloseHandle(job);
    CloseHandle(pi.hProcess);
    return rc;
}

static int verify_extracted_tree(const wchar_t* extract, wchar_t* err, size_t err_cap) {
    static const wchar_t* const files[] = {
        L"TokyoJungle.exe", L"recomplauncher.json", L"LICENSE", L"THIRD-PARTY.txt",
        L"source\\tokyojungle\\scripts\\tj_build_all.ps1", L"tools\\zig\\zig.exe"
    };
    for (size_t i = 0; i < sizeof files / sizeof files[0]; i++) {
        wchar_t p[MAXP];
        if (!path_join_cap(p, MAXP, extract, files[i]) || !path_is_file(p)) {
            if (err && err_cap) swprintf(err, err_cap, L"Release package is missing expected file: %ls", files[i]);
            return 0;
        }
    }
    wchar_t pdir[MAXP];
    if (!path_join_cap(pdir, MAXP, extract, L"source\\ps3recomp") || !path_is_dir(pdir)) {
        set_err_text(err, err_cap, L"Release package is missing source\\ps3recomp");
        return 0;
    }
    /* Basic executable sanity check (PE MZ header and non-trivial size). */
    wchar_t exe[MAXP];
    path_join_cap(exe, MAXP, extract, L"TokyoJungle.exe");
    HANDLE f = CreateFileW(exe, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) { set_err_text(err, err_cap, L"Cannot read launcher in package"); return 0; }
    LARGE_INTEGER sz; sz.QuadPart = 0;
    char mz[2] = { 0, 0 };
    DWORD got = 0;
    BOOL ok = GetFileSizeEx(f, &sz) && sz.QuadPart >= 65536 &&
              ReadFile(f, mz, 2, &got, NULL) && got == 2 && mz[0] == 'M' && mz[1] == 'Z';
    CloseHandle(f);
    if (!ok) set_err_text(err, err_cap, L"Launcher executable in package failed validation");
    return ok;
}

typedef struct {
    UpdateProgressFn cb; void* ctx; int phase; int base_pct, span_pct;
} PipeHttpCtx;

static void pipe_http_progress(uint64_t done, uint64_t total, void* ctx) {
    PipeHttpCtx* p = (PipeHttpCtx*)ctx;
    if (!p->cb) return;
    int pct = p->base_pct;
    if (total > 0) {
        uint64_t adv = (uint64_t)p->span_pct * done / total;
        if (adv > (uint64_t)p->span_pct) adv = (uint64_t)p->span_pct;
        pct = p->base_pct + (int)adv;
    }
    p->cb(pct, p->phase, done, total, p->ctx);
}

static int write_small_ascii(const wchar_t* path, const char* text) {
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    DWORD n = (DWORD)strlen(text), wrote = 0;
    BOOL ok = WriteFile(f, text, n, &wrote, NULL) && wrote == n;
    CloseHandle(f);
    return ok;
}

/* Download checksums + release zip, verify SHA-256, extract to stage_dir\extract and
 * preflight its layout. Does not modify anything in the live install folder.
 * Returns 1 ok (extract_out set), 0 error, -1 cancelled. */
static int update_stage_release(const wchar_t* stage_dir, const UpdateRelease* rel,
                                HANDLE cancel_event, UpdateProgressFn cb, void* cb_ctx,
                                wchar_t* extract_out, size_t extract_cap,
                                wchar_t* err, size_t err_cap) {
    if (!rel || !update_valid_tag(rel->tag) ||
        !release_asset_url_allowed(rel->zip_url) || !release_asset_url_allowed(rel->sums_url)) {
        set_err_text(err, err_cap, L"Invalid release tag or asset URL");
        return 0;
    }
    wchar_t extract[MAXP], zip_path[MAXP], sums_url_w[1024], zip_url_w[1024];
    url_to_wide(rel->sums_url, sums_url_w, 1024);
    url_to_wide(rel->zip_url, zip_url_w, 1024);
    if (!path_join_cap(extract, MAXP, stage_dir, L"extract") ||
        !path_join_cap(zip_path, MAXP, stage_dir, L"package.zip") || !make_dirs_w(extract)) {
        set_err_win(err, err_cap, L"Could not create update staging folder", GetLastError());
        return 0;
    }
    if (cb) cb(0, UPD_PHASE_CHECKSUM, 0, 0, cb_ctx);
    unsigned char* sums = NULL;
    size_t sums_len = 0;
    PipeHttpCtx sums_ctx = { cb, cb_ctx, UPD_PHASE_CHECKSUM, 0, 5 };
    int rc = http_get(sums_url_w, NULL, 1024 * 1024, &sums, &sums_len, cancel_event,
                      pipe_http_progress, &sums_ctx, NULL, err, err_cap);
    if (rc != 1) { free(sums); return rc; }

    char want_name_a[160], want_hex[65] = { 0 };
    wchar_t want_name_w[160];
    int nn = snprintf(want_name_a, sizeof want_name_a, "TokyoJungle-Recomp-%s-Windows-x64.zip", rel->tag);
    ascii_to_wide(want_name_a, want_name_w, 160);
    if (nn < 0 || nn >= (int)sizeof want_name_a ||
        !update_parse_sha256_sums((const char*)sums, sums_len, want_name_a, want_hex)) {
        free(sums);
        set_err_text(err, err_cap, L"SHA256SUMS.txt has no valid checksum for the release zip");
        return 0;
    }
    free(sums);
    if (is_cancelled(cancel_event)) return -1;

    PipeHttpCtx zip_ctx = { cb, cb_ctx, UPD_PHASE_DOWNLOAD, 5, 65 };
    rc = http_get(zip_url_w, zip_path, 0, NULL, NULL, cancel_event,
                  pipe_http_progress, &zip_ctx, NULL, err, err_cap);
    if (rc != 1) {
        if (rc == -1) DeleteFileW(zip_path);
        return rc;
    }
    if (is_cancelled(cancel_event)) { DeleteFileW(zip_path); return -1; }

    char got_hex[65] = { 0 };
    rc = update_sha256_file(zip_path, got_hex, cancel_event, cb, cb_ctx, 70, 15);
    if (rc != 1) { DeleteFileW(zip_path); return rc; }
    if (strcmp(want_hex, got_hex)) {
        DeleteFileW(zip_path);
        if (err && err_cap)
            swprintf(err, err_cap, L"SHA-256 mismatch for %ls: expected %hs, got %hs",
                     want_name_w, want_hex, got_hex);
        return 0;
    }

    if (cb) cb(85, UPD_PHASE_EXTRACT, 0, 0, cb_ctx);
    rc = run_tar_extract(zip_path, extract, cancel_event, err, err_cap);
    if (rc != 1) return rc;
    if (cb) cb(95, UPD_PHASE_EXTRACT, 0, 0, cb_ctx);
    if (!verify_extracted_tree(extract, err, err_cap)) return 0;
    if (extract_out) {
        if (wcslen(extract) >= extract_cap) {
            set_err_text(err, err_cap, L"Extraction path too long");
            return 0;
        }
        wcscpy(extract_out, extract);
    }
    return 1;
}

/* Replace only the release-managed directories/files, keeping engine\, launcher.ini,
 * gamedata\, saves, logs, .build\ (outside staging) and player files. On any failure roll
 * back everything already moved. Running TokyoJungle.exe can be renamed on Windows. */
static int update_apply_staged(const wchar_t* root, const wchar_t* extract, const wchar_t* backup,
                               const char* tag, wchar_t* err, size_t err_cap) {
    static const struct { const wchar_t* name; int is_dir; } items[] = {
        { L"source", 1 }, { L"tools", 1 }, { L"TokyoJungle.exe", 0 },
        { L"recomplauncher.json", 0 }, { L"THIRD-PARTY.txt", 0 },
        { L"LICENSE", 0 }, { L"version.txt", 0 }
    };
    enum { N_ITEMS = sizeof items / sizeof items[0] };
    if (!update_valid_tag(tag)) { set_err_text(err, err_cap, L"Invalid version tag"); return 0; }
    wchar_t ver_path[MAXP];
    char vtext[80];
    snprintf(vtext, sizeof vtext, "%s\r\n", tag);
    if (!path_join_cap(ver_path, MAXP, extract, L"version.txt") ||
        !write_small_ascii(ver_path, vtext) || !make_dirs_w(backup)) {
        set_err_win(err, err_cap, L"Could not prepare staged update files", GetLastError());
        return 0;
    }
    /* Preflight before moving a single live file. */
    for (int i = 0; i < N_ITEMS; i++) {
        wchar_t src[MAXP];
        if (!path_join_cap(src, MAXP, extract, items[i].name) ||
            (items[i].is_dir ? !path_is_dir(src) : !path_is_file(src))) {
            if (err && err_cap)
                swprintf(err, err_cap, L"Staged update is incomplete: missing %ls", items[i].name);
            return 0;
        }
    }

    wchar_t marker[MAXP];
    if (!path_join_cap(marker, MAXP, backup, L"INCOMPLETE_APPLY") || !write_small_ascii(marker, "1\r\n")) {
        set_err_win(err, err_cap, L"Could not write update transaction marker", GetLastError());
        return 0;
    }

    int had_old[N_ITEMS] = { 0 }, placed[N_ITEMS] = { 0 };
    int i = 0, fail_code = 0;
    const wchar_t* fail_name = L"";
    for (i = 0; i < N_ITEMS; i++) {
        wchar_t dst[MAXP], src[MAXP], bak[MAXP];
        path_join_cap(dst, MAXP, root, items[i].name);
        path_join_cap(src, MAXP, extract, items[i].name);
        path_join_cap(bak, MAXP, backup, items[i].name);
        if (exists(dst)) {
            if (!MoveFileExW(dst, bak, 0)) {
                fail_code = (int)GetLastError(); fail_name = items[i].name;
                goto rollback;
            }
            had_old[i] = 1;
        }
        if (!MoveFileExW(src, dst, 0)) {
            fail_code = (int)GetLastError(); fail_name = items[i].name;
            goto rollback;
        }
        placed[i] = 1;
    }
    DeleteFileW(marker);   /* committed: old backup can be cleaned on next start */
    return 1;

rollback: {
        int rollback_ok = 1;
        for (int k = i; k >= 0; k--) {
            wchar_t dst[MAXP], src[MAXP], bak[MAXP];
            path_join_cap(dst, MAXP, root, items[k].name);
            path_join_cap(src, MAXP, extract, items[k].name);
            path_join_cap(bak, MAXP, backup, items[k].name);
            if (placed[k] && !MoveFileExW(dst, src, 0)) rollback_ok = 0;
            if (had_old[k]) {
                if (exists(dst)) rollback_ok = 0;
                else if (!MoveFileExW(bak, dst, 0)) rollback_ok = 0;
            }
        }
        if (rollback_ok) DeleteFileW(marker);   /* keep marker only if backup still matters */
        update_log_line(L"Self-update failed while replacing %ls (error %d), rollback %ls",
                        fail_name, fail_code, rollback_ok ? L"succeeded" : L"INCOMPLETE");
        if (err && err_cap) {
            if (rollback_ok)
                swprintf(err, err_cap, L"Could not replace %ls (error %d). Previous files were restored.",
                         fail_name, fail_code);
            else
                swprintf(err, err_cap, L"Could not replace %ls (error %d), and rollback was incomplete. "
                         L"Your original files are kept in backup folder:\n%ls", fail_name, fail_code, backup);
        }
        return 0;
    }
}

static void init_version_info(void) {
    g_version[0] = 0;
    if (g_build_version[0] && update_valid_tag(g_build_version)) {
        strncpy(g_version, g_build_version, sizeof g_version - 1);
        g_version[sizeof g_version - 1] = 0;
    } else {
        wchar_t vp[MAXP];
        char buf[128];
        DWORD got = 0;
        if (path_join_cap(vp, MAXP, g_base, L"version.txt")) {
            HANDLE f = CreateFileW(vp, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
            if (f != INVALID_HANDLE_VALUE) {
                if (ReadFile(f, buf, sizeof buf - 1, &got, NULL)) buf[got] = 0; else buf[0] = 0;
                CloseHandle(f);
            } else buf[0] = 0;
        } else buf[0] = 0;
        size_t start = 0, len = strlen(buf);
        while (start < len && (buf[start] == ' ' || buf[start] == '\t')) start++;
        while (len > start && (buf[len - 1] == '\r' || buf[len - 1] == '\n' ||
                              buf[len - 1] == ' ' || buf[len - 1] == '\t')) len--;
        if (len > start && len - start < sizeof g_version) {
            memmove(buf, buf + start, len - start);
            buf[len - start] = 0;
            if (update_valid_tag(buf)) strcpy(g_version, buf);
        }
    }
    g_update_owner_kind = update_owner_kind(g_base);
    g_update_supported = g_update_owner_kind == 0;
}

static void update_mutex_name(const wchar_t* root, wchar_t* out, size_t cap) {
    uint64_t h = 14695981039346656037ULL;
    for (const wchar_t* p = root; *p; p++) {
        wchar_t c = *p;
        if (c >= L'A' && c <= L'Z') c = (wchar_t)(c - L'A' + L'a');
        h ^= (uint64_t)c;
        h *= 1099511628211ULL;
    }
    swprintf(out, cap, L"Local\\TokyoJungleUpdate_%016llX", (unsigned long long)h);
}

/* Background cleanup of staging/backup folders left by a previous self-update. If another
 * launcher instance is currently applying an update, leave its folders alone. */
static DWORD WINAPI cleanup_stale_updates(LPVOID unused) {
    (void)unused;
    wchar_t mname[128];
    update_mutex_name(g_base, mname, 128);
    HANDLE mutex = CreateMutexW(NULL, FALSE, mname);
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) { CloseHandle(mutex); return 0; }
    wchar_t bdir[MAXP], pattern[MAXP];
    if (path_join_cap(bdir, MAXP, g_base, L".build") &&
        path_join_cap(pattern, MAXP, bdir, L"tj-update-*")) {
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW(pattern, &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
                wchar_t full[MAXP];
                if (!path_join_cap(full, MAXP, bdir, fd.cFileName)) continue;
                if (g_upd_stage_dir[0] && !_wcsicmp(full, g_upd_stage_dir)) continue;
                wchar_t marker[MAXP];
                if (path_join_cap(marker, MAXP, full, L"backup\\INCOMPLETE_APPLY") && path_is_file(marker)) {
                    /* Interrupted mid-apply or rollback incomplete: never delete the old files. */
                    update_log_line(L"Preserving interrupted self-update backup folder for recovery: %ls", full);
                    continue;
                }
                remove_tree_w(full);
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
    }
    if (mutex) CloseHandle(mutex);
    return 0;
}

static int lang_index(void) {
    for (int i = 0; i < g_lang_count; i++)
        if (g_langs[i]->ps3 == g_settings.language) return i;
    return -1;
}

/* Lists the language folders of the game and makes sure a listed one is chosen: the saved
 * one, else Windows' display language, else English, else the first. */
static void find_languages(const wchar_t* game) {
    wchar_t dir[MAXP];
    g_lang_count = 0;
    for (size_t i = 0; i < MAX_LANGS; i++) {
        swprintf(dir, MAXP, L"%ls\\USRDIR\\data\\lang\\%ls", game, g_all_langs[i].code);
        if (exists(dir)) g_langs[g_lang_count++] = &g_all_langs[i];
    }
    if (!g_lang_count || lang_index() >= 0) return;
    const WORD ui = PRIMARYLANGID(GetUserDefaultUILanguage());
    const Language* pick = g_langs[0];
    for (int i = g_lang_count - 1; i >= 0; i--)
        if (g_langs[i]->win == LANG_ENGLISH) pick = g_langs[i];
    for (int i = 0; i < g_lang_count; i++)
        if (g_langs[i]->win == ui) { pick = g_langs[i]; break; }
    g_settings.language = pick->ps3;
}

static void step_language(int dir) {
    if (g_lang_count < 2) return;
    int i = lang_index();
    i = ((i < 0 ? 0 : i) + dir + g_lang_count) % g_lang_count;
    g_settings.language = g_langs[i]->ps3;
}

/* ---- settings window ---------------------------------------------------- */

#define C_BG          RGB(0x14, 0x16, 0x19)
#define C_PANEL       RGB(0x25, 0x28, 0x2e)
#define C_PANEL_HOT   RGB(0x31, 0x35, 0x3d)
#define C_TEXT        RGB(0xec, 0xee, 0xf0)
#define C_DIM         RGB(0x96, 0x9d, 0xa7)
#define C_ACCENT      RGB(0x86, 0xb8, 0x3c)
#define C_ACCENT_HOT  RGB(0x9b, 0xcc, 0x50)
#define C_ON_ACCENT   RGB(0x0f, 0x14, 0x0a)
#define C_ERR         RGB(0xe8, 0x7a, 0x6e)

static int g_dpi = 96;
#define S(x) MulDiv((x), g_dpi, 96)

/* Layout in 96-DPI pixels. */
enum { WIN_W = 560, MARGIN = 28, BANNER_H = 200, GAP = 10, TOGGLE_H = 38, BUTTON_H = 40,
       LABEL_H = 22, RES_HINT_H = 40, DISPLAY_HINT_H = 20, FSR_HINT_H = 20, LANG_HINT_H = 20, SKIP_H = 28,
       OUT_RES_HINT_H = 20,
       SETUP_HINT_H = 20, PROGRESS_H = 12, BUILD_HINT_H = 40 };

static HFONT g_f_title, g_f_sub, g_f_label, g_f_button, g_f_play, g_f_hint, g_f_arrow;
static HBRUSH g_bg;
static HBITMAP g_banner;
static HWND g_hot;   /* button under the mouse */
static int g_y_res, g_y_out_res, g_y_display, g_y_lang, g_y_fsr_hint;
static int g_y_folder, g_y_rap, g_y_build;   /* setup screen */

/* ---- launcher UI strings (English / Simplified Chinese) -----------------------
 * Only display strings shown inside this launcher's own windows/dialogs go through
 * ui_str(). Machine protocols ("progress ...", "ERROR:", "wrong-input"), launcher.ini
 * keys and values, and file paths stay ASCII so RecompLauncher and scripts keep working. */
static int g_ui_zh;   /* 1: Simplified Chinese UI, 0: English UI */

typedef enum {
    S_BTN_WINDOW, S_BTN_FULLSCREEN, S_BTN_LANGUAGE, S_BTN_FPS, S_BTN_SKIP_INTRO,
    S_BTN_SKIP, S_BTN_SAVES, S_BTN_LOGS, S_BTN_QUIT, S_BTN_PLAY, S_BTN_GAME,
    S_BTN_LICENSE, S_BTN_BUILD, S_BTN_BUILDLOG,
    S_STATE_ON, S_STATE_OFF, S_STATE_SELECTED, S_FMT_LANG,
    S_SUBTITLE, S_LBL_RES, S_HINT_RES_4K, S_HINT_RES_NORM,
    S_LBL_DISPLAY, S_HINT_DISPLAY, S_LBL_LANG, S_HINT_LANG,
    S_LBL_GAME, S_REL_EU, S_REL_AS_PSN, S_REL_AS_DISC, S_REL_US, S_FMT_REL_ISO,
    S_HINT_PICK, S_HINT_BAD_ISO, S_HINT_BAD_FOLDER,
    S_RAP_FOUND_RPCS3, S_RAP_FOUND, S_RAP_NOT_NEEDED, S_RAP_NOT_FOUND, S_RAP_OWN,
    S_LBL_LICENSE, S_LBL_BUILD, S_STARTING, S_UPDATE_HINT, S_FIRST_BUILD_HINT,
    S_LICENSE_NOT_REQ, S_FMT_ADD_RAP, S_ADD_RAP, S_CHOOSE_GAME, S_BUILDING,
    S_FMT_GAME_CHOSEN, S_NOT_CHOSEN, S_LICENSE_NONE, S_FMT_LICENSE, S_NOT_FOUND,
    S_DLG_FOLDER_TITLE, S_FILTER_ISO, S_DLG_ISO_TITLE, S_FILTER_RAP, S_DLG_RAP_TITLE,
    S_ERR_SETUP_PS1, S_FMT_ERR_PS_LAUNCH, S_STOP_BUILD_Q,
    S_FMT_BUILD_ERR_PREFIX, S_FMT_BUILD_ERR_CODE, S_MENU_PICK_ISO, S_MENU_PICK_FOLDER,
    S_ERR_COPY_RAP, S_MISSING_FOLDER, S_NOT_BUILT, S_ERR_START_GAME, S_CRASH_MSG,
    S_LOG_TITLE, S_LOG_BACK, S_LOG_LATEST, S_LOG_FOLDER, S_FMT_LOG_INFO, S_LOG_EMPTY,
    S_BTN_UPDATE, S_BTN_UPDATE_NOW, S_BTN_UPDATE_CHECKING, S_BTN_CANCEL,
    S_FMT_CURRENT_VER, S_UPD_CHECKING, S_FMT_UPDATE_AVAILABLE, S_FMT_UP_TO_DATE,
    S_UPD_DISABLED, S_UPD_TITLE, S_FMT_UPD_CONFIRM, S_FMT_UP_TO_DATE_MSG,
    S_UPD_CANCEL, S_UPD_DOWNLOADING, S_UPD_DOWNLOADING_UNKNOWN, S_UPD_VERIFYING,
    S_UPD_EXTRACTING, S_UPD_APPLYING, S_UPD_CANCELLED, S_UPD_CHECK_FAILED,
    S_FMT_UPD_CHECK_ERR, S_FMT_UPD_FAILED, S_UPD_FAIL_OPEN_LOG, S_UPD_START_NEW_FAIL,
    S_UPD_MANAGED_BY_RL,
    S_BTN_FSR, S_HINT_FSR,
    S_LBL_OUT_RES, S_HINT_OUT_RES, S_OUT_RES_INTERNAL, S_OUT_RES_MONITOR, S_BTN_HORPLUS,
    S_BTN_HQ, S_HQ_TITLE, S_HQ_HINT,
    S_HQ_LBL_ANISO, S_HQ_LBL_LOD, S_HQ_LBL_SHADOW, S_HQ_LBL_OFFRT,
    S_HQ_LBL_SHARP, S_HQ_LBL_GRADE,
    S_HQ_SMAA_ULTRA, S_HQ_BB10, S_HQ_TEX_REP, S_HQ_TEX_DUMP,
    S_HQ_RESET, S_HQ_OK, S_HQ_DEFAULT, S_HQ_AUTO,
    S_HQ_GRADE_OFF, S_HQ_GRADE_VIVID, S_HQ_GRADE_CRISP, S_HQ_GRADE_CUSTOM,
    S_BTN_DLC, S_DLG_PKG_TITLE, S_FILTER_PKG, S_STOP_DLC_Q, S_DLC_TITLE,
    S_FMT_DLC_FAIL_LOG, S_DLC_FAILED_FALLBACK, S_FMT_DLC_ERR_CODE, S_DLC_ONCE,
    S_COUNT
} StrId;

static const wchar_t* const g_str_en[S_COUNT] = {
    L"Window", L"Full screen", L"Language", L"Show the FPS counter", L"Skip the intro",
    L"Start the game directly next time (hold Shift to see this window)",
    L"Saves", L"Logs", L"Quit", L"Play", L"Game ISO or folder", L"License",
    L"Build the game", L"Build log",
    L", on", L", off", L", selected", L"Language: %ls",
    L"Recompiled for PC", L"INTERNAL RENDER RESOLUTION",
    L"1280 \x00D7 720 is the PS3's own and lighter. The others are sharper; 3840 \x00D7 2160 plays full screen.",
    L"1280 \x00D7 720 is the PS3's own and lighter. 2560 \x00D7 1440 is sharper; on a 1080p screen it works as supersampling.",
    L"DISPLAY", L"Full screen fills the monitor without changing its resolution.",
    L"LANGUAGE", L"The languages your copy of the game has.",
    L"GAME ISO OR FOLDER",
    L"European release (NPEA00275).", L"Asian PSN release (NPHA80203).",
    L"Asian disc release (BCAS20233).", L"North American release (NPUA80523).",
    L"%ls ISO: extracted automatically on build.",
    L"Pick a .iso or an extracted folder (or put a .iso next to this launcher).",
    L"Not a supported Tokyo Jungle v1.00 disc ISO (APP_VER 01.00 needed).",
    L"Not Tokyo Jungle: choose the folder with PARAM.SFO and USRDIR inside.",
    L"Found in RPCS3: it unlocks your copy for the build.", L"Found: it unlocks your copy for the build.",
    L"Not needed for the Asian release: its EBOOT decrypts without a license.",
    L"Not found. RPCS3 keeps it in dev_hdd0\\home\\00000001\\exdata.", L"Your copy's .rap file.",
    L"LICENSE", L"BUILD", L"Starting",
    L"This version of Tokyo Jungle Recomp needs the game built again. Your saves and settings stay.",
    L"The first build takes 5\x2013" L"30 minutes. You can use the PC meanwhile; keep this window open.",
    L"License not required", L"Add %ls\x2026", L"Add your license file (.rap)\x2026",
    L"Choose a game ISO or folder\x2026", L"Building\x2026",
    L"Game (ISO or folder): %ls", L"not chosen", L"License: not required for this release",
    L"License: %ls", L"not found",
    L"The extracted Tokyo Jungle folder (PARAM.SFO, USRDIR)", L"PS3 disc image (*.iso)",
    L"Your Tokyo Jungle disc image (.iso, v1.00)", L"PS3 license (*.rap)",
    L"Your Tokyo Jungle license (.rap)",
    L"Could not write .build\\setup.ps1 next to TokyoJungle.exe: put the game somewhere you can write to.",
    L"Could not start the build (PowerShell, error %lu).",
    L"Stop the build?\n\nRun it again later: the steps already done are skipped.",
    L"The build stopped: %ls  (Build log: the details.)",
    L"The build stopped (exit code %lu): see the build log.",
    L"Choose a game ISO (.iso)\x2026", L"Choose an extracted game folder\x2026",
    L"Could not copy the license next to the game:",
    L"The extracted game folder (with USRDIR inside) is missing:",
    L"The game was not built: engine\\tokyojungle.exe is missing in",
    L"Could not start the game:",
    L"Tokyo Jungle closed unexpectedly (error 0x%08lX).\n\n"
    L"To report it, attach stderr.log, stdout.log and any crash-*.dmp from:\n%ls\n\n"
    L"Open the logs folder?",
    L"Live log", L"Back", L"Go to latest", L"Open folder",
    L"%ls  (%llu KB)  ·  auto-refresh 1s, Esc to go back",
    L"No log file yet (it appears once the build or game starts writing).",
    L"Updates", L"Update now", L"Checking...", L"Cancel",
    L"Launcher version: %ls", L"Checking for updates...", L"New version %ls is available (current: %ls)",
    L"Up to date (%ls)",
    L"Not a standalone release bundle (e.g. a source checkout): update it with Git or download a release zip.",
    L"Launcher update",
    (L"Download and install version %ls (current: %ls)?\n\nThe full release package will be downloaded "
     L"and checked against SHA256SUMS.txt. Your saves, settings, extracted game data and built game stay "
     L"in place; if the new version needs it, the game is rebuilt on the next start."),
    L"You already have the latest release (%ls).",
    L"Cancelling...", L"Downloading update: %llu / %llu MB", L"Downloading update: %llu MB",
    L"Verifying SHA-256 checksum...", L"Extracting release package...", L"Installing update...",
    L"Update cancelled.", L"Update check failed",
    L"Could not check for updates:\n\n%ls", L"Update failed:\n\n%ls",
    L"Update failed:\n\n%ls\n\nOpen the folder with launcher-update.log?",
    L"Update installed, but TokyoJungle.exe could not be restarted automatically. Start it manually from:",
    L"Updates are managed by RecompLauncher (Updates tab / game page).",
    L"FSR 1 to screen native resolution",
    L"Sets target to monitor native + FSR 1. Uncheck keeps current filter.",
    L"OUTPUT RESOLUTION (RESAMPLE TARGET)",
    L"Hor+ expands the horizontal view only on outputs wider than 16:9.",
    L"Same as internal render (off)",
    L"Monitor native resolution (1:1)",
    L"Hor+ FOV (experimental)",
    L"Quality\x2026", L"Quality enhancements",
    L"Optional enhancements. Click OK to save into launcher.ini (all default to off / neutral).",
    L"ANISOTROPIC FILTERING", L"MIPMAP LOD BIAS", L"SHADOW MAP SCALE", L"OFFSCREEN RT SCALE (EXP.)",
    L"EXTRA SHARPNESS (RCAS)", L"COLOR GRADE",
    L"SMAA Ultra preset", L"10-bit swap chain", L"Custom DDS textures", L"Dump textures (DDS)",
    L"Reset defaults", L"OK", L"Game default", L"Auto",
    L"Off", L"Vivid", L"Crisp", L"Custom",
    L"DLC",
    L"Your Tokyo Jungle DLC (.pkg), each with its license (.rap) next to it",
    L"PS3 package (*.pkg)", L"Stop adding the DLC?", L"DLC import",
    L"%ls\n\nDetails: dlc.log (Logs -> dlc.log tab).",
    L"The DLC could not be added.", L"Adding the DLC failed (exit code %lu).",
    L"\n\nYou only need to do this once."
};

static const wchar_t* const g_str_zh[S_COUNT] = {
    L"窗口", L"全屏", L"语言", L"显示帧率计数器 (FPS)", L"跳过片头动画",
    L"下次直接启动游戏（按住 Shift 显示此窗口）",
    L"存档", L"日志", L"退出", L"开始游戏", L"游戏 ISO 或目录", L"授权文件",
    L"构建游戏", L"构建日志",
    L"，开", L"，关", L"，已选中", L"语言：%ls",
    L"静态重编译 PC 版", L"内部渲染分辨率",
    L"1280 × 720 为 PS3 原生分辨率，最轻量；其余更清晰，3840 × 2160 以全屏运行。",
    L"1280 × 720 为 PS3 原生分辨率；2560 × 1440 在 1080p 屏幕上相当于超采样，更清晰。",
    L"显示模式", L"全屏铺满显示器，不改变显示器自身的分辨率。",
    L"语言", L"仅列出你这份游戏拷贝自带的语言。",
    L"游戏镜像或目录",
    L"欧洲版（NPEA00275）。", L"亚洲 PSN 版（NPHA80203）。",
    L"亚洲光盘版（BCAS20233）。", L"北美版（NPUA80523）。",
    L"%ls构建时会自动解包该 ISO。",
    L"请选择 .iso 镜像或解包目录（也可把 .iso 放在启动器旁自动识别）。",
    L"不支持的东京丛林镜像（需要 v1.00，APP_VER 01.00）。",
    L"不是东京丛林目录：请选择含 PARAM.SFO 和 USRDIR 的目录。",
    L"已在 RPCS3 中找到授权，可用于解锁构建。", L"已找到授权文件，可用于解锁构建。",
    L"亚版无需 .rap：EBOOT 无需授权即可解密。",
    L"未找到。RPCS3 通常将其保存在 dev_hdd0\\home\\00000001\\exdata。", L"你的游戏 .rap 授权文件。",
    L"授权文件", L"构建", L"正在准备",
    L"此版本需要重新构建一次游戏，你的存档和设置会保留。",
    L"首次构建约需 5–30 分钟，期间可以正常使用电脑，请保持此窗口开启。",
    L"无需授权文件", L"添加 %ls\x2026", L"添加授权文件 (.rap)\x2026",
    L"选择游戏 ISO 或解包目录\x2026", L"正在构建\x2026",
    L"游戏（ISO 或目录）：%ls", L"未选择", L"授权：本版本无需授权文件",
    L"授权：%ls", L"未找到",
    L"选择东京丛林解包目录（含 PARAM.SFO、USRDIR）", L"PS3 光盘镜像 (*.iso)",
    L"选择东京丛林光盘镜像（.iso，v1.00）", L"PS3 授权文件 (*.rap)",
    L"选择东京丛林授权文件（.rap）",
    L"无法写入 TokyoJungle.exe 旁的 .build\\setup.ps1：请把游戏放到有写入权限的位置。",
    L"无法启动构建（PowerShell，错误码 %lu）。",
    L"确定要停止构建吗？\n\n之后可以重新运行，已完成的步骤会自动跳过。",
    L"构建中断：%ls（详情见“构建日志”按钮）",
    L"构建中断（退出码 %lu），请点击“构建日志”查看详情。",
    L"选择游戏 ISO 镜像 (.iso)\x2026", L"选择已解包的游戏目录\x2026",
    L"无法将授权文件复制到游戏旁：",
    L"找不到已解包的游戏目录（内部应含 USRDIR）：",
    L"游戏尚未完成构建，缺少 engine\\tokyojungle.exe：",
    L"无法启动游戏：",
    L"东京丛林异常退出（错误 0x%08lX）。\n\n"
    L"反馈问题时请附上该目录下的 stderr.log、stdout.log 和 crash-*.dmp 文件：\n%ls\n\n"
    L"是否打开日志文件夹？",
    L"实时日志", L"返回", L"跳到最新", L"打开目录",
    L"%ls（%llu KB）· 每秒自动刷新，Esc 返回",
    L"还没有日志文件（构建或游戏开始写入后会出现）。",
    L"检查更新", L"立即升级", L"正在检查…", L"取消",
    L"启动器版本：%ls", L"正在检查更新…", L"发现新版本 %ls（当前版本 %ls）",
    L"当前已是最新版本（%ls）",
    L"当前不是独立 Release 发行包（如源码目录）：请通过 Git 或下载 Release 包更新。",
    L"启动器更新",
    (L"下载并安装版本 %ls（当前版本 %ls）吗？\n\n将下载完整发行包并按 SHA256SUMS.txt 校验。你的存档、设置、"
     L"已解包的游戏数据和已构建的游戏都会保留；如新版本要求，下次启动时会重新构建游戏。"),
    L"当前已是最新正式版（%ls）。",
    L"正在取消…", L"正在下载更新：%llu / %llu MB", L"正在下载更新：%llu MB",
    L"正在校验 SHA-256…", L"正在解压发行包…", L"正在安装更新…",
    L"已取消更新。", L"检查更新失败",
    L"无法检查更新：\n\n%ls", L"更新失败：\n\n%ls",
    L"更新失败：\n\n%ls\n\n是否打开 launcher-update.log 所在的日志文件夹？",
    L"更新已安装，但未能自动重启 TokyoJungle.exe，请手动双击启动它：",
    L"由 RecompLauncher 管理更新，请在 RecompLauncher 中升级。",
    L"FSR 1 输出到屏幕原生分辨率",
    L"目标设为屏幕原生并开启 FSR 1；取消勾选不改当前滤镜。",
    L"目标输出分辨率（重采样）",
    L"Hor+ 仅在输出画幅宽于 16:9 时扩展水平视野。",
    L"跟随内部渲染（不重采样）",
    L"显示器原生分辨率（1:1）",
    L"Hor+ 视野扩展（实验性）",
    L"画质增强\x2026", L"画质增强设置",
    L"可选画质增强参数；点击“确定”立即保存到 launcher.ini（默认均为关闭 / 中性）。",
    L"各向异性过滤", L"Mipmap LOD Bias", L"阴影贴图分辨率", L"离屏 RT 倍率（实验性）",
    L"额外锐化 (RCAS)", L"色彩调校",
    L"SMAA Ultra 预设", L"10-bit 交换链（减色带）", L"自定义 DDS 材质替换", L"导出纹理（DDS）",
    L"恢复默认", L"确定", L"游戏默认", L"自动",
    L"关闭", L"鲜艳", L"通透", L"自定义",
    L"DLC",
    L"选择东京丛林 DLC 包（.pkg），每个旁边需有对应的 .rap 授权文件",
    L"PS3 内容包 (*.pkg)", L"确定要停止添加 DLC 吗？", L"DLC 导入",
    L"%ls\n\n详情见 dlc.log（“日志”窗口中的 dlc.log 标签）。",
    L"未能添加 DLC。", L"添加 DLC 失败（退出码 %lu）。",
    L"\n\n只需导入一次即可，无需重复添加。"
};
_Static_assert(sizeof(g_str_en) / sizeof(g_str_en[0]) == S_COUNT, "en string table size");
_Static_assert(sizeof(g_str_zh) / sizeof(g_str_zh[0]) == S_COUNT, "zh string table size");

static const wchar_t* ui_str_lang(int id, int zh) {
    if (id < 0 || id >= S_COUNT) return L"";
    return (zh ? g_str_zh : g_str_en)[id];
}
static const wchar_t* ui_str(int id) { return ui_str_lang(id, g_ui_zh); }

static void step_out_res(int dir) {
    int cur = -1;
    for (size_t i = 0; i < OUT_RES_PRESET_COUNT; i++)
        if (!_wcsicmp(g_settings.out_res, g_out_res_presets[i])) { cur = (int)i; break; }
    const int n = (int)OUT_RES_PRESET_COUNT;
    const int next = cur < 0 ? (dir > 0 ? 0 : n - 1) : ((cur + (dir < 0 ? -1 : 1)) % n + n) % n;
    wcscpy(g_settings.out_res, g_out_res_presets[next]);
    g_settings.fsr = 0;   /* manual target choice takes over from the one-click FSR shortcut */
    g_settings.smooth_dirty = 0;
}

static const wchar_t* out_res_display_name(void) {
    static wchar_t buf[48];
    const wchar_t* s = g_settings.out_res;
    if (!_wcsicmp(s, L"internal")) return ui_str(S_OUT_RES_INTERNAL);
    if (!_wcsicmp(s, L"monitor")) return ui_str(S_OUT_RES_MONITOR);
    unsigned w = 0, h = 0;
    if (parse_out_res_wh(s, &w, &h)) {
        const wchar_t* tag = (w * 9u == h * 32u) ? L"32:9" :
                             ((w == 3440 && h == 1440) || (w == 2560 && h == 1080) ||
                              w * 9u == h * 21u) ? L"21:9" : h == 720 ? L"720p" : h == 900 ? L"900p" :
                             h == 1080 ? L"1080p" : h == 1440 ? L"1440p / 2K" :
                             h == 2160 ? L"4K" : L"";
        if (*tag) swprintf(buf, 48, L"%u \x00D7 %u (%ls)", w, h, tag);
        else swprintf(buf, 48, L"%u \x00D7 %u", w, h);
        return buf;
    }
    return s;
}

static int is_hq_selector(int id) { return id >= ID_HQ_ANISO && id <= ID_HQ_GRADE; }
static int is_hq_checkbox(int id) { return id >= ID_HQ_SMAA_ULTRA && id <= ID_HQ_TEX_DUMP; }

static void step_hq_selector(int id, int dir) {
    static const int aniso_vals[] = { 0, 2, 4, 8, 16 };
    static const wchar_t* const lod_vals[] = { L"", L"auto", L"-0.5", L"-1.0" };
    static const int sh_vals[] = { 1, 2, 4 };
    const int d = dir < 0 ? -1 : 1;
    switch (id) {
    case ID_HQ_ANISO: {
        int cur = 0, n = (int)(sizeof aniso_vals / sizeof aniso_vals[0]);
        for (int i = 0; i < n; i++) if (g_settings.aniso == aniso_vals[i]) { cur = i; break; }
        g_settings.aniso = aniso_vals[((cur + d) % n + n) % n];
        break;
    }
    case ID_HQ_LOD: {
        int cur = 0, n = (int)(sizeof lod_vals / sizeof lod_vals[0]);
        for (int i = 0; i < n; i++) if (!_wcsicmp(g_settings.lod_bias, lod_vals[i])) { cur = i; break; }
        wcscpy(g_settings.lod_bias, lod_vals[((cur + d) % n + n) % n]);
        break;
    }
    case ID_HQ_SHADOW: {
        int cur = 0, n = (int)(sizeof sh_vals / sizeof sh_vals[0]);
        for (int i = 0; i < n; i++) if (g_settings.shadow_scale == sh_vals[i]) { cur = i; break; }
        g_settings.shadow_scale = sh_vals[((cur + d) % n + n) % n];
        break;
    }
    case ID_HQ_OFFRT:
        g_settings.offrt_scale = ((g_settings.offrt_scale - 1 + d) % 3 + 3) % 3 + 1;
        break;
    case ID_HQ_SHARP: {
        int idx = ((g_settings.post_sharp / 25) + d) % 5;
        if (idx < 0) idx += 5;
        g_settings.post_sharp = idx * 25;
        break;
    }
    case ID_HQ_GRADE:
        g_settings.color_grade = ((g_settings.color_grade + d) % 4 + 4) % 4;
        break;
    }
}

static const wchar_t* hq_selector_text(int id) {
    static wchar_t buf[48];
    switch (id) {
    case ID_HQ_ANISO:
        if (g_settings.aniso <= 1) return ui_str(S_HQ_DEFAULT);
        swprintf(buf, 48, L"%dx", g_settings.aniso);
        return buf;
    case ID_HQ_LOD:
        if (!g_settings.lod_bias[0]) return ui_str(S_HQ_DEFAULT);
        if (!_wcsicmp(g_settings.lod_bias, L"auto")) return ui_str(S_HQ_AUTO);
        return g_settings.lod_bias;
    case ID_HQ_SHADOW:
        swprintf(buf, 48, L"%dx (%d)", g_settings.shadow_scale, 1024 * g_settings.shadow_scale);
        return buf;
    case ID_HQ_OFFRT:
        swprintf(buf, 48, L"%dx", g_settings.offrt_scale);
        return buf;
    case ID_HQ_SHARP:
        swprintf(buf, 48, L"%d%%", g_settings.post_sharp);
        return buf;
    case ID_HQ_GRADE: {
        static const StrId gids[4] = { S_HQ_GRADE_OFF, S_HQ_GRADE_VIVID, S_HQ_GRADE_CRISP, S_HQ_GRADE_CUSTOM };
        int g = g_settings.color_grade;
        return ui_str(gids[(g >= 0 && g < 4) ? g : 0]);
    }
    }
    return L"";
}

static const wchar_t* btn_name(int id) {
    switch (id) {
    case ID_RES_720:    return L"1280 \x00D7 720";
    case ID_RES_2K:     return L"2560 \x00D7 1440";
    case ID_RES_4K:     return L"3840 \x00D7 2160";
    case ID_WINDOWED:   return ui_str(S_BTN_WINDOW);
    case ID_FULLSCREEN: return ui_str(S_BTN_FULLSCREEN);
    case ID_LANG:       return ui_str(S_BTN_LANGUAGE);
    case ID_FPS:        return ui_str(S_BTN_FPS);
    case ID_INTRO:      return ui_str(S_BTN_SKIP_INTRO);
    case ID_SKIP:       return ui_str(S_BTN_SKIP);
    case ID_HORPLUS:    return ui_str(S_BTN_HORPLUS);
    case ID_FSR:        return ui_str(S_BTN_FSR);
    case ID_HQ:         return ui_str(S_BTN_HQ);
    case ID_HQ_SMAA_ULTRA: return ui_str(S_HQ_SMAA_ULTRA);
    case ID_HQ_BB10:    return ui_str(S_HQ_BB10);
    case ID_HQ_TEX_REP: return ui_str(S_HQ_TEX_REP);
    case ID_HQ_TEX_DUMP:return ui_str(S_HQ_TEX_DUMP);
    case ID_HQ_RESET:   return ui_str(S_HQ_RESET);
    case ID_HQ_OK:      return ui_str(S_HQ_OK);
    case ID_OUT_RES:    return out_res_display_name();
    case ID_SAVES:      return ui_str(S_BTN_SAVES);
    case ID_LOGS:       return ui_str(S_BTN_LOGS);
    case ID_DLC:        return ui_str(S_BTN_DLC);
    case ID_QUIT:       return ui_str(S_BTN_QUIT);
    case ID_PLAY:       return ui_str(S_BTN_PLAY);
    case ID_FOLDER:     return ui_str(S_BTN_GAME);
    case ID_RAP:        return ui_str(S_BTN_LICENSE);
    case ID_BUILD:      return ui_str(S_BTN_BUILD);
    case ID_BUILDLOG:   return ui_str(S_BTN_BUILDLOG);
    case ID_LOG_BACK:       return ui_str(S_LOG_BACK);
    case ID_LOG_TAB_BUILD:  return L"build.log";
    case ID_LOG_TAB_STDOUT: return L"stdout.log";
    case ID_LOG_TAB_STDERR: return L"stderr.log";
    case ID_LOG_TAB_DLC:    return L"dlc.log";
    case ID_LOG_LATEST:     return ui_str(S_LOG_LATEST);
    case ID_LOG_FOLDER:     return ui_str(S_LOG_FOLDER);
    case ID_UPDATE:         return g_upd_checking ? ui_str(S_BTN_UPDATE_CHECKING)
                                              : g_upd_available ? ui_str(S_BTN_UPDATE_NOW)
                                                                : ui_str(S_BTN_UPDATE);
    case IDCANCEL:          return ui_str(S_BTN_CANCEL);
    }
    return L"";
}

/* Priority: TJ_UI_LANG env (zh / en) > launcher.ini [launcher] ui_lang (zh / en / auto)
 * > Windows UI language (auto = Chinese on Simplified Chinese Windows, else English). */
static void init_ui_language(void) {
    wchar_t val[32], envv[32];
    GetPrivateProfileStringW(L"launcher", L"ui_lang", L"auto", val, 32, g_ini);
    if (GetEnvironmentVariableW(L"TJ_UI_LANG", envv, 32) && envv[0]) {
        wcsncpy(val, envv, 31);
        val[31] = 0;
    }
    if (!_wcsicmp(val, L"zh") || !_wcsicmp(val, L"zh-cn")) { g_ui_zh = 1; return; }
    if (!_wcsicmp(val, L"en")) { g_ui_zh = 0; return; }
    const LANGID lid = GetUserDefaultUILanguage();
    /* SUB_LANG_CHINESE_SIMPLIFIED (0x02) / SUB_LANG_CHINESE_SINGAPORE (0x04): not in all mingw headers. */
    g_ui_zh = PRIMARYLANGID(lid) == LANG_CHINESE &&
              (SUBLANGID(lid) == 0x02 || SUBLANGID(lid) == 0x04);
}

static HFONT font(int px, int weight, const wchar_t* face) {
    return CreateFontW(-S(px), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
}

/* 3840x2160 needs full screen on a monitor with at least that many real pixels: the game's
 * renderer has no downscale for smaller ones (patches/ps3recomp/tj-render-4k.patch). */
static int g_4k_ok;
static int monitor_fits_4k(void) {
    DEVMODEW dm;
    memset(&dm, 0, sizeof dm);
    dm.dmSize = sizeof dm;
    return EnumDisplaySettingsW(NULL, ENUM_CURRENT_SETTINGS, &dm) &&
           dm.dmPelsWidth >= 3840 && dm.dmPelsHeight >= 2160;
}

static int is_on(int id) {
    switch (id) {
    case ID_RES_720:    return g_settings.scale == 1;
    case ID_RES_2K:     return g_settings.scale == 2;
    case ID_RES_4K:     return g_settings.scale == 3;
    case ID_WINDOWED:   return !g_settings.fullscreen;
    case ID_FULLSCREEN: return g_settings.fullscreen;
    case ID_SKIP:       return g_settings.skip;
    case ID_FPS:        return g_settings.show_fps;
    case ID_INTRO:      return g_settings.skip_intro;
    case ID_HORPLUS:    return g_settings.horplus;
    case ID_FSR:        return g_settings.fsr;
    case ID_HQ_SMAA_ULTRA: return g_settings.smaa_ultra;
    case ID_HQ_BB10:    return g_settings.backbuffer_10bit;
    case ID_HQ_TEX_REP: return g_settings.tex_replace;
    case ID_HQ_TEX_DUMP:return g_settings.tex_dump;
    }
    return 0;
}

/* Screen readers read a button's window text: say which choice is on. */
static void refresh_choices(HWND hwnd) {
    for (int id = ID_RES_720; id <= ID_OUT_RES; id++) {
        wchar_t text[200];
        HWND b = GetDlgItem(hwnd, id);
        if (!b) continue;  /* no language button when the copy has one language */
        if (id == ID_OUT_RES) {
            swprintf(text, 200, L"%ls: %ls", ui_str(S_LBL_OUT_RES), out_res_display_name());
        } else if (id == ID_LANG) {
            const int i = lang_index();
            swprintf(text, 200, ui_str(S_FMT_LANG), i >= 0 ? g_langs[i]->name : L"");
        } else {
            const wchar_t* state = id >= ID_FPS ? (is_on(id) ? ui_str(S_STATE_ON) : ui_str(S_STATE_OFF))
                                                 : (is_on(id) ? ui_str(S_STATE_SELECTED) : L"");
            swprintf(text, 200, L"%ls%ls", btn_name(id), state);
        }
        SetWindowTextW(b, text);
        InvalidateRect(b, NULL, FALSE);
    }
}

/* PIC1.PNG scaled to cover w x h, with the bottom faded into the background so the
 * title reads on it. NULL when the game has no PIC1.PNG or it can't be decoded. */
static HBITMAP load_banner(const wchar_t* png, int w, int h) {
    HBITMAP result = NULL;
    IWICImagingFactory* f = NULL;
    IWICBitmapDecoder* dec = NULL;
    IWICBitmapFrameDecode* frame = NULL;
    IWICBitmapScaler* scaler = NULL;
    IWICFormatConverter* conv = NULL;
    UINT iw = 0, ih = 0;
    if (!exists(png) ||
        FAILED(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER,
                                &IID_IWICImagingFactory, (void**)&f)))
        return NULL;
    if (SUCCEEDED(IWICImagingFactory_CreateDecoderFromFilename(f, png, NULL, GENERIC_READ,
                      WICDecodeMetadataCacheOnDemand, &dec)) &&
        SUCCEEDED(IWICBitmapDecoder_GetFrame(dec, 0, &frame)) &&
        SUCCEEDED(IWICBitmapFrameDecode_GetSize(frame, &iw, &ih)) && iw && ih) {
        UINT sw = (UINT)w, sh = (UINT)((double)ih * w / iw);
        if (sh < (UINT)h) { sh = (UINT)h; sw = (UINT)((double)iw * h / ih); }
        BITMAPINFO bi = { { sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB } };
        BYTE* bits = NULL;
        HBITMAP dib = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, (void**)&bits, NULL, 0);
        /* Keep the lower part of the picture: the wolves on the roof. */
        WICRect r = { (INT)(sw - w) / 2, (INT)(sh - h) * 3 / 4, w, h };
        if (dib &&
            SUCCEEDED(IWICImagingFactory_CreateBitmapScaler(f, &scaler)) &&
            SUCCEEDED(IWICBitmapScaler_Initialize(scaler, (IWICBitmapSource*)frame, sw, sh,
                                                  WICBitmapInterpolationModeFant)) &&
            SUCCEEDED(IWICImagingFactory_CreateFormatConverter(f, &conv)) &&
            SUCCEEDED(IWICFormatConverter_Initialize(conv, (IWICBitmapSource*)scaler,
                          &GUID_WICPixelFormat32bppBGR, WICBitmapDitherTypeNone, NULL, 0,
                          WICBitmapPaletteTypeCustom)) &&
            SUCCEEDED(IWICFormatConverter_CopyPixels(conv, &r, (UINT)w * 4, (UINT)(w * h * 4), bits))) {
            const int fade_from = h / 2;
            for (int y = fade_from; y < h; y++) {
                const int t = 256 * (y - fade_from) / (h - fade_from);  /* 0..256 */
                const int k = t * t / 256;                             /* ease in */
                BYTE* p = bits + (size_t)y * w * 4;
                for (int x = 0; x < w; x++, p += 4) {
                    p[0] = (BYTE)((p[0] * (256 - k) + GetBValue(C_BG) * k) >> 8);
                    p[1] = (BYTE)((p[1] * (256 - k) + GetGValue(C_BG) * k) >> 8);
                    p[2] = (BYTE)((p[2] * (256 - k) + GetRValue(C_BG) * k) >> 8);
                }
            }
            result = dib;
            dib = NULL;
        }
        if (dib) DeleteObject(dib);
    }
    if (conv) IWICFormatConverter_Release(conv);
    if (scaler) IWICBitmapScaler_Release(scaler);
    if (frame) IWICBitmapFrameDecode_Release(frame);
    if (dec) IWICBitmapDecoder_Release(dec);
    IWICImagingFactory_Release(f);
    return result;
}

static void text_at(HDC dc, HFONT f, COLORREF c, int x, int y, int w, int h, const wchar_t* s, UINT fmt) {
    RECT r = { x, y, x + w, y + h };
    SelectObject(dc, f);
    SetTextColor(dc, c);
    DrawTextW(dc, s, -1, &r, fmt | DT_NOPREFIX);
}

static void paint_setup(HDC mem, int m, int w);

static void paint(HWND hwnd, HDC dc) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP mb = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
    HGDIOBJ old = SelectObject(mem, mb);
    FillRect(mem, &rc, g_bg);
    if (g_log_view) {
        SetBkMode(mem, TRANSPARENT);
        text_at(mem, g_f_play, C_TEXT, S(MARGIN), S(12), S(210), S(30), L"TOKYO JUNGLE", DT_LEFT | DT_SINGLELINE);
        text_at(mem, g_f_sub, C_DIM, S(MARGIN) + S(200), S(16), rc.right - S(2 * MARGIN) - S(200), S(24),
                ui_str(S_LOG_TITLE), DT_LEFT | DT_SINGLELINE);
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(mb);
        DeleteDC(mem);
        return;
    }
    if (g_banner) {
        HDC bd = CreateCompatibleDC(dc);
        HGDIOBJ ob = SelectObject(bd, g_banner);
        BitBlt(mem, 0, 0, rc.right, S(BANNER_H), bd, 0, 0, SRCCOPY);
        SelectObject(bd, ob);
        DeleteDC(bd);
    }
    SetBkMode(mem, TRANSPARENT);
    const int m = S(MARGIN), w = rc.right - 2 * m;
    const int ty = S(BANNER_H) - S(88);
    text_at(mem, g_f_title, RGB(0, 0, 0), m + S(2), ty + S(2), w, S(56), L"TOKYO JUNGLE", DT_LEFT | DT_SINGLELINE);
    text_at(mem, g_f_title, C_TEXT, m, ty, w, S(56), L"TOKYO JUNGLE", DT_LEFT | DT_SINGLELINE);
    text_at(mem, g_f_sub, C_DIM, m, ty + S(52), w, S(24), ui_str(S_SUBTITLE), DT_LEFT | DT_SINGLELINE);

    if (g_setup) {
        paint_setup(mem, m, w);
    } else {
    text_at(mem, g_f_label, C_DIM, m, g_y_res, w, S(18), ui_str(S_LBL_RES), DT_LEFT | DT_SINGLELINE);
    text_at(mem, g_f_hint, C_DIM, m, g_y_res + S(LABEL_H + TOGGLE_H + 8), w, S(RES_HINT_H),
            ui_str(g_4k_ok ? S_HINT_RES_4K : S_HINT_RES_NORM), DT_LEFT | DT_WORDBREAK);
    text_at(mem, g_f_label, C_DIM, m, g_y_out_res, w, S(18), ui_str(S_LBL_OUT_RES), DT_LEFT | DT_SINGLELINE);
    text_at(mem, g_f_hint, C_DIM, m, g_y_out_res + S(LABEL_H + TOGGLE_H + 8), w, S(OUT_RES_HINT_H),
            ui_str(S_HINT_OUT_RES), DT_LEFT | DT_SINGLELINE);
    text_at(mem, g_f_label, C_DIM, m, g_y_display, w, S(18), ui_str(S_LBL_DISPLAY), DT_LEFT | DT_SINGLELINE);
    text_at(mem, g_f_hint, C_DIM, m, g_y_display + S(LABEL_H + TOGGLE_H + 8), w, S(DISPLAY_HINT_H),
            ui_str(S_HINT_DISPLAY), DT_LEFT | DT_SINGLELINE);
    if (g_lang_count > 1) {
        text_at(mem, g_f_label, C_DIM, m, g_y_lang, w, S(18), ui_str(S_LBL_LANG), DT_LEFT | DT_SINGLELINE);
        text_at(mem, g_f_hint, C_DIM, m, g_y_lang + S(LABEL_H + TOGGLE_H + 8), w, S(LANG_HINT_H),
                ui_str(S_HINT_LANG), DT_LEFT | DT_SINGLELINE);
    }
    text_at(mem, g_f_hint, C_DIM, m, g_y_fsr_hint, w, S(FSR_HINT_H),
            ui_str(S_HINT_FSR), DT_LEFT | DT_SINGLELINE);
    }
    if (g_upd_status[0])
        text_at(mem, g_f_hint, g_upd_status_style == 1 ? C_ACCENT : g_upd_status_style == 2 ? C_ERR : C_DIM,
                m, g_y_update_info, w, S(22), g_upd_status, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);

    BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(mb);
    DeleteDC(mem);
}

static void fill_round(HDC dc, const RECT* r, COLORREF fill, COLORREF line, int radius) {
    HBRUSH b = CreateSolidBrush(fill);
    HPEN p = CreatePen(PS_SOLID, 1, line);
    HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, p);
    RoundRect(dc, r->left, r->top, r->right, r->bottom, radius, radius);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(b);
    DeleteObject(p);
}

/* Asian releases carry a disc SELF EBOOT.BIN and no tj.edat: no .rap needed. */
static int needs_license(const wchar_t* release) {
    return release && wcscmp(release, L"NPHA80203") && wcscmp(release, L"BCAS20233");
}
static int needs_edat(const wchar_t* release) {
    return release && wcscmp(release, L"NPHA80203") && wcscmp(release, L"BCAS20233");
}
static const wchar_t* release_rap(const wchar_t* release) {
    if (!needs_license(release)) return NULL;
    return !wcscmp(release, L"NPEA00275") ? L"EP9000-NPEA00275_00-00000020120613AR.rap"
                                          : L"UP9000-NPUA80523_00-TOKYOJUNGLE00001.rap";
}
static int is_iso_file(const wchar_t* path);

static int can_build(void) {
    return g_release && (g_rap[0] || !needs_license(g_release));
}

/* The setup screen's labels, hints and progress bar (the buttons draw themselves). */
static void paint_setup(HDC mem, int m, int w) {
    const UINT one = DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS;
    const int hint_y = S(LABEL_H + TOGGLE_H + 8);
    text_at(mem, g_f_label, C_DIM, m, g_y_folder, w, S(18), ui_str(S_LBL_GAME), one);
    const int bad_folder = g_game[0] && !g_release;
    wchar_t folder_hint[200];
    const wchar_t* rel_hint = !wcscmp(g_release ? g_release : L"", L"NPEA00275") ? ui_str(S_REL_EU)
                              : !wcscmp(g_release ? g_release : L"", L"NPHA80203") ? ui_str(S_REL_AS_PSN)
                              : !wcscmp(g_release ? g_release : L"", L"BCAS20233") ? ui_str(S_REL_AS_DISC)
                              : ui_str(S_REL_US);
    if (g_release && is_iso_file(g_game))
        swprintf(folder_hint, 200, ui_str(S_FMT_REL_ISO), rel_hint);
    else if (g_release) wcscpy(folder_hint, rel_hint);
    else if (!g_game[0])
        wcscpy(folder_hint, ui_str(S_HINT_PICK));
    else if (is_iso_file(g_game))
        wcscpy(folder_hint, ui_str(S_HINT_BAD_ISO));
    else
        wcscpy(folder_hint, ui_str(S_HINT_BAD_FOLDER));
    text_at(mem, g_f_hint, bad_folder ? C_ERR : C_DIM, m, g_y_folder + hint_y, w, S(SETUP_HINT_H),
            folder_hint, one);

    wchar_t rap_hint[160];
    if (g_rap[0])
        swprintf(rap_hint, 160, wcsstr(g_rap, L"\\dev_hdd0\\home\\")
                 ? ui_str(S_RAP_FOUND_RPCS3) : ui_str(S_RAP_FOUND));
    else if (g_release && !needs_license(g_release))
        swprintf(rap_hint, 160, L"%ls", ui_str(S_RAP_NOT_NEEDED));
    else if (g_release)   /* the button names the file */
        swprintf(rap_hint, 160, L"%ls", ui_str(S_RAP_NOT_FOUND));
    else swprintf(rap_hint, 160, L"%ls", ui_str(S_RAP_OWN));
    text_at(mem, g_f_label, C_DIM, m, g_y_rap, w, S(18), ui_str(S_LBL_LICENSE), one);
    text_at(mem, g_f_hint, C_DIM, m, g_y_rap + hint_y, w, S(SETUP_HINT_H), rap_hint, one);

    text_at(mem, g_f_label, C_DIM, m, g_y_build, w, S(18), ui_str(S_LBL_BUILD), one);
    RECT bar = { m, g_y_build + S(LABEL_H), m + w, g_y_build + S(LABEL_H + PROGRESS_H) };
    fill_round(mem, &bar, C_PANEL, C_PANEL, S(PROGRESS_H));
    const double f = g_build_ok ? 1.0 : g_build_frac;
    if (f > 0.0) {
        RECT done = bar;
        done.right = bar.left + (LONG)((bar.right - bar.left) * (f > 1.0 ? 1.0 : f));
        if (done.right - done.left < S(PROGRESS_H)) done.right = done.left + S(PROGRESS_H);
        fill_round(mem, &done, g_build_failed ? C_ERR : C_ACCENT, g_build_failed ? C_ERR : C_ACCENT,
                   S(PROGRESS_H));
    }
    wchar_t status[700];
    COLORREF color = C_DIM;
    if (g_build_failed) {
        swprintf(status, 700, L"%ls", g_build_error);
        color = C_ERR;
    } else if (g_building) {
        const ULONGLONG s = (GetTickCount64() - g_build_start) / 1000;
        swprintf(status, 700, L"%ls  \x00B7  %llu:%02llu", g_build_step[0] ? g_build_step : ui_str(S_STARTING),
                 s / 60, s % 60);
        color = C_TEXT;
    } else if (g_update) {
        swprintf(status, 700, L"%ls", ui_str(S_UPDATE_HINT));
    } else {
        swprintf(status, 700, L"%ls", ui_str(S_FIRST_BUILD_HINT));
    }
    text_at(mem, g_f_hint, color, m, g_y_build + S(LABEL_H + PROGRESS_H + 8), w, S(BUILD_HINT_H),
            status, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS);
}

static void draw_button(const DRAWITEMSTRUCT* d) {
    const int id = (int)d->CtlID;
    const int hot = d->hwndItem == g_hot, down = (d->itemState & ODS_SELECTED) != 0;
    const RECT full = d->rcItem;
    HDC mem = CreateCompatibleDC(d->hDC);
    HBITMAP mb = CreateCompatibleBitmap(d->hDC, full.right, full.bottom);
    HGDIOBJ old = SelectObject(mem, mb);
    RECT r = full;
    FillRect(mem, &r, g_bg);
    SetBkMode(mem, TRANSPARENT);
    const wchar_t* name = btn_name(id);

    if ((id >= ID_FPS && id <= ID_SKIP) || id == ID_HORPLUS || is_hq_checkbox(id)) {
        /* A check box: square, then the text. */
        const int box = S(18), by = (r.bottom - box) / 2;
        RECT b = { 0, by, box, by + box };
        if (is_on(id)) {
            fill_round(mem, &b, hot ? C_ACCENT_HOT : C_ACCENT, hot ? C_ACCENT_HOT : C_ACCENT, S(5));
            HPEN p = CreatePen(PS_SOLID, S(2), C_ON_ACCENT);
            HGDIOBJ op = SelectObject(mem, p);
            MoveToEx(mem, b.left + S(4), by + S(9), NULL);
            LineTo(mem, b.left + S(8), by + S(13));
            LineTo(mem, b.left + S(14), by + S(5));
            SelectObject(mem, op);
            DeleteObject(p);
        } else {
            fill_round(mem, &b, hot ? C_PANEL_HOT : C_PANEL, C_DIM, S(5));
        }
        RECT t = { box + S(10), 0, r.right, r.bottom };
        SelectObject(mem, g_f_hint);
        SetTextColor(mem, C_TEXT);
        DrawTextW(mem, name, -1, &t, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    } else if (id == ID_LANG || id == ID_OUT_RES || is_hq_selector(id)) {
        /* A selector: value in the middle, arrows at the ends (each half steps). */
        const int i = id == ID_LANG ? lang_index() : -1;
        const wchar_t* val = id == ID_LANG ? (i >= 0 ? g_langs[i]->name : L"")
                           : id == ID_OUT_RES ? out_res_display_name()
                           : hq_selector_text(id);
        fill_round(mem, &r, hot || down ? C_PANEL_HOT : C_PANEL, hot || down ? C_PANEL_HOT : C_PANEL, S(10));
        SelectObject(mem, g_f_button);
        SetTextColor(mem, C_TEXT);
        DrawTextW(mem, val, -1, &r,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        RECT a = r;
        a.left += S(16);
        a.right -= S(16);
        SetTextColor(mem, C_ACCENT);
        SelectObject(mem, g_f_arrow);
        DrawTextW(mem, L"\x2039", -1, &a, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        DrawTextW(mem, L"\x203A", -1, &a, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    } else if (id == ID_FOLDER || id == ID_RAP) {
        /* A path picker: the path (or what to pick), left-aligned. */
        const int off = (d->itemState & ODS_DISABLED) != 0;
        fill_round(mem, &r, !off && (hot || down) ? C_PANEL_HOT : C_PANEL,
                   !off && (hot || down) ? C_PANEL_HOT : C_PANEL, S(10));
        const wchar_t* rap_name = wcsrchr(g_rap, L'\\');
        wchar_t add_rap[96];
        if (!needs_license(g_release)) wcscpy(add_rap, ui_str(S_LICENSE_NOT_REQ));
        else if (release_rap(g_release)) swprintf(add_rap, 96, ui_str(S_FMT_ADD_RAP), release_rap(g_release));
        else wcscpy(add_rap, ui_str(S_ADD_RAP));
        const wchar_t* text = id == ID_FOLDER
            ? (g_game[0] ? g_game : ui_str(S_CHOOSE_GAME))
            : (g_rap[0] ? (rap_name ? rap_name + 1 : g_rap) : add_rap);
        RECT t = { r.left + S(14), r.top, r.right - S(14), r.bottom };
        SelectObject(mem, g_f_button);
        SetTextColor(mem, off ? C_DIM : C_TEXT);
        DrawTextW(mem, text, -1, &t, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_PATH_ELLIPSIS);
    } else {
        const int off = (d->itemState & ODS_DISABLED) != 0;
        const int log_tab_on = g_log_view && id >= ID_LOG_TAB_BUILD && id <= ID_LOG_TAB_DLC &&
                               g_log_source == id - ID_LOG_TAB_BUILD;
        const int accent = !off && (id == ID_PLAY || id == ID_BUILD || log_tab_on || is_on(id) ||
                                    (id == ID_UPDATE && g_upd_available));
        COLORREF fill = accent ? (hot || down ? C_ACCENT_HOT : C_ACCENT)
                               : (!off && (hot || down) ? C_PANEL_HOT : C_PANEL);
        fill_round(mem, &r, fill, fill, S(10));
        SelectObject(mem, id == ID_PLAY || id == ID_BUILD ? g_f_play : g_f_button);
        SetTextColor(mem, off ? C_DIM : accent ? C_ON_ACCENT : C_TEXT);
        DrawTextW(mem, id == ID_BUILD && g_building ? ui_str(S_BUILDING) : name, -1, &r,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    if ((d->itemState & ODS_FOCUS) && !(d->itemState & ODS_NOFOCUSRECT)) {
        HPEN p = CreatePen(PS_SOLID, S(2), C_TEXT);
        HGDIOBJ ob = SelectObject(mem, GetStockObject(NULL_BRUSH)), op = SelectObject(mem, p);
        RoundRect(mem, full.left + 1, full.top + 1, full.right - 1, full.bottom - 1, S(10), S(10));
        SelectObject(mem, ob);
        SelectObject(mem, op);
        DeleteObject(p);
    }
    BitBlt(d->hDC, 0, 0, full.right, full.bottom, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(mb);
    DeleteDC(mem);
}

/* Hover highlight and the hand cursor on every button. */
static LRESULT CALLBACK button_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR sub, DWORD_PTR ref) {
    (void)sub; (void)ref;
    switch (msg) {
    case WM_MOUSEMOVE:
        if (g_hot != h) {
            HWND before = g_hot;
            g_hot = h;
            if (before) InvalidateRect(before, NULL, FALSE);
            InvalidateRect(h, NULL, FALSE);
            TRACKMOUSEEVENT t = { sizeof t, TME_LEAVE, h, 0 };
            TrackMouseEvent(&t);
        }
        break;
    case WM_MOUSELEAVE:
        if (g_hot == h) {
            g_hot = NULL;
            InvalidateRect(h, NULL, FALSE);
        }
        break;
    case WM_SETCURSOR:
        SetCursor(LoadCursorW(NULL, IDC_HAND));
        return TRUE;
    case WM_GETDLGCODE: {  /* selector buttons take Left/Right */
        const int cid = GetDlgCtrlID(h);
        if (cid == ID_LANG || cid == ID_OUT_RES || is_hq_selector(cid))
            return DefSubclassProc(h, msg, wp, lp) | DLGC_WANTARROWS;
        break;
    }
    case WM_KEYDOWN: {
        const int cid = GetDlgCtrlID(h);
        if ((cid == ID_LANG || cid == ID_OUT_RES || is_hq_selector(cid)) && (wp == VK_LEFT || wp == VK_RIGHT)) {
            if (cid == ID_LANG) step_language(wp == VK_LEFT ? -1 : 1);
            else if (cid == ID_OUT_RES) step_out_res(wp == VK_LEFT ? -1 : 1);
            else step_hq_selector(cid, wp == VK_LEFT ? -1 : 1);
            if (is_hq_selector(cid)) InvalidateRect(h, NULL, FALSE);
            else refresh_choices(GetParent(h));
            return 0;
        }
        break;
    }
    }
    return DefSubclassProc(h, msg, wp, lp);
}

static void add(HWND parent, int id, int x, int y, int w, int h) {
    HWND c = CreateWindowExW(0, L"BUTTON", btn_name(id),
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                             S(x), S(y), S(w), S(h), parent, (HMENU)(INT_PTR)id,
                             GetModuleHandleW(NULL), NULL);
    SetWindowSubclass(c, button_proc, 0, 0);
}

/* ---- setup screen: game folder, license, build ---------------------------- */

/* Title ID string from a PARAM.SFO path, or NULL when it isn't a supported release. */
static const wchar_t* release_id_in_sfo(const char* sfo, size_t n) {
    for (size_t i = 0; i + 9 <= n; i++) {
        if (!memcmp(sfo + i, "NPUA80523", 9)) return L"NPUA80523";
        if (!memcmp(sfo + i, "NPEA00275", 9)) return L"NPEA00275";
        if (!memcmp(sfo + i, "NPHA80203", 9)) return L"NPHA80203";
        if (!memcmp(sfo + i, "BCAS20233", 9)) return L"BCAS20233";
    }
    return NULL;
}

static const wchar_t* sfo_release_id(const wchar_t* sfo_path) {
    char sfo[4096];
    DWORD n = 0;
    HANDLE f = CreateFileW(sfo_path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return NULL;
    ReadFile(f, sfo, sizeof sfo, &n, NULL);
    CloseHandle(f);
    return release_id_in_sfo(sfo, n);
}

static int path_is_iso_name(const wchar_t* path) {
    if (!path || !path[0]) return 0;
    const size_t n = wcslen(path);
    if (n < 4) return 0;
    const wchar_t* ext = path + n - 4;
    return ext[0] == L'.' && (ext[1] == L'i' || ext[1] == L'I') &&
           (ext[2] == L's' || ext[2] == L'S') && (ext[3] == L'o' || ext[3] == L'O');
}

static int is_iso_file(const wchar_t* path) {
    if (!path_is_iso_name(path)) return 0;
    DWORD attr = GetFileAttributesW(path);
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

/* Minimal ISO9660 reader (2048-byte sectors): enough to read PS3_GAME/PARAM.SFO straight
 * out of a disc image so an .iso shows its release and license need like a folder. */
#define ISO_SECTOR 2048u

static int iso_read_at(HANDLE f, uint64_t offset, void* buf, uint32_t size) {
    LARGE_INTEGER li;
    DWORD got = 0;
    li.QuadPart = (LONGLONG)offset;
    if (!SetFilePointerEx(f, li, NULL, FILE_BEGIN)) return 0;
    return ReadFile(f, buf, size, &got, NULL) && got == size;
}

static int iso_find_in_dir(HANDLE f, uint32_t dir_ext, uint32_t dir_size,
                           const char* name, int want_dir, uint32_t* out_ext, uint32_t* out_size) {
    if (!dir_size || dir_size > 64u * 1024u * 1024u) return 0;
    unsigned char* data = (unsigned char*)malloc(dir_size);
    if (!data) return 0;
    int found = 0;
    if (iso_read_at(f, (uint64_t)dir_ext * ISO_SECTOR, data, dir_size)) {
        uint32_t pos = 0;
        while (pos < dir_size) {
            uint32_t rec = data[pos];
            if (!rec) { pos = ((pos / ISO_SECTOR) + 1) * ISO_SECTOR; continue; }
            if (rec < 34 || pos + rec > dir_size) break;
            uint32_t nlen = data[pos + 32];
            if (nlen && !(nlen == 1 && (data[pos + 33] == 0 || data[pos + 33] == 1)) &&
                33u + nlen <= rec) {
                char nm[128];
                uint32_t k = 0;
                for (uint32_t j = 0; j < nlen && k + 1 < sizeof nm; j++) {
                    unsigned char c = data[pos + 33 + j];
                    if (c == ';') break;          /* strip the ";1" version */
                    if (c >= 'a' && c <= 'z') c = (unsigned char)(c - 'a' + 'A');
                    nm[k++] = (char)c;
                }
                while (k > 0 && nm[k - 1] == '.') k--;
                nm[k] = 0;
                int is_dir = (data[pos + 25] & 2) != 0;
                if (is_dir == want_dir && strcmp(nm, name) == 0) {
                    memcpy(out_ext, data + pos + 2, 4);
                    memcpy(out_size, data + pos + 10, 4);
                    found = 1;
                    break;
                }
            }
            pos += rec;
        }
    }
    free(data);
    return found;
}

static const wchar_t* iso_release_id(const wchar_t* iso_path) {
    HANDLE f = CreateFileW(iso_path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return NULL;
    unsigned char pvd[ISO_SECTOR];
    uint32_t root_ext = 0, root_size = 0, ext = 0, size = 0;
    const wchar_t* id = NULL;
    if (iso_read_at(f, 16u * ISO_SECTOR, pvd, sizeof pvd) &&
        pvd[0] == 1 && !memcmp(pvd + 1, "CD001", 5) && pvd[156] >= 34) {
        memcpy(&root_ext, pvd + 158, 4);
        memcpy(&root_size, pvd + 166, 4);
        uint32_t game_ext = 0, game_size = 0;
        if ((iso_find_in_dir(f, root_ext, root_size, "PS3_GAME", 1, &game_ext, &game_size) &&
             iso_find_in_dir(f, game_ext, game_size, "PARAM.SFO", 0, &ext, &size)) ||
            iso_find_in_dir(f, root_ext, root_size, "PARAM.SFO", 0, &ext, &size)) {
            if (size > 0 && size <= 65536) {
                char* sfo = (char*)malloc(size);
                if (sfo) {
                    if (iso_read_at(f, (uint64_t)ext * ISO_SECTOR, sfo, size))
                        id = release_id_in_sfo(sfo, size);
                    free(sfo);
                }
            }
        }
    }
    CloseHandle(f);
    return id;
}

/* Accept an ISO extraction's outer folder (holding PS3_GAME) in place too:
 * rewrites dir in place to dir\PS3_GAME when the inner folder holds the game. */
static void normalize_game_dir(wchar_t* dir) {
    wchar_t p[MAXP], inner[MAXP];
    if (!dir[0] || is_iso_file(dir)) return;
    join(p, dir, L"USRDIR");
    if (exists(p)) return;
    join(inner, dir, L"PS3_GAME");
    join(p, inner, L"USRDIR");
    if (exists(p)) wcscpy(dir, inner);
}

static const wchar_t* game_release(const wchar_t* dir) {
    wchar_t p[MAXP], norm[MAXP];
    if (!dir[0]) return NULL;
    if (is_iso_file(dir)) return iso_release_id(dir);
    wcsncpy(norm, dir, MAXP - 1);
    norm[MAXP - 1] = 0;
    normalize_game_dir(norm);
    swprintf(p, MAXP, L"%ls\\USRDIR\\EBOOT.BIN", norm);
    if (!exists(p)) return NULL;
    swprintf(p, MAXP, L"%ls\\PARAM.SFO", norm);
    return sfo_release_id(p);
}

/* Find an extracted game in immediate subfolders of base into out (normalized). */
static int find_game_dir_in(const wchar_t* base, wchar_t* out) {
    wchar_t pattern[MAXP], cand[MAXP];
    WIN32_FIND_DATAW fd;
    swprintf(pattern, MAXP, L"%ls\\*", base);
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int found = 0;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
        int skip_me = 0;
        static const wchar_t* const skip_names[] = {
            L".build", L".git", L"engine", L"tools", L"source", L"logs", L"savedata", L"shader-cache"
        };
        for (size_t i = 0; i < sizeof skip_names / sizeof skip_names[0]; i++)
            if (!_wcsicmp(fd.cFileName, skip_names[i])) { skip_me = 1; break; }
        if (skip_me) continue;
        swprintf(cand, MAXP, L"%ls\\%ls", base, fd.cFileName);
        normalize_game_dir(cand);
        if (game_release(cand)) { wcscpy(out, cand); found = 1; break; }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return found;
}

/* First non-empty .iso directly inside dir into out. */
static int find_iso_in(const wchar_t* dir, wchar_t* out) {
    wchar_t pattern[MAXP];
    WIN32_FIND_DATAW fd;
    swprintf(pattern, MAXP, L"%ls\\*.iso", dir);
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int found = 0;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (!fd.nFileSizeHigh && !fd.nFileSizeLow) continue;
        swprintf(out, MAXP, L"%ls\\%ls", dir, fd.cFileName);
        found = 1;
        break;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return found;
}

/* Guess the game input without asking: extracted folders next to this launcher (or in
 * gamedata\), then a .iso next to this launcher, then a .iso one folder above (release zip
 * unpacked into a subfolder of the folder holding the ISO). */
static int auto_find_game_input(wchar_t* out) {
    wchar_t sub[MAXP], parent[MAXP];
    out[0] = 0;
    if (find_game_dir_in(g_base, out)) return 1;
    if (g_data_mode) {
        join(sub, data_dir(), L"gamedata");
        if (find_game_dir_in(sub, out)) return 1;
    }
    join(sub, g_base, L"gamedata");
    if (find_game_dir_in(sub, out)) return 1;
    if (find_iso_in(g_base, out)) return 1;
    wcsncpy(parent, g_base, MAXP - 1);
    parent[MAXP - 1] = 0;
    wchar_t* slash = wcsrchr(parent, L'\\');
    if (slash && slash > parent) {
        *slash = 0;
        if (find_iso_in(parent, out)) return 1;
    }
    return 0;
}

static int is_hex_char(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

/* Run the bundled scripts\tj_engine_fingerprint.ps1 (in the release's already-updated
 * source\) read-only and return its 64-hex digest. Bounded to 15 s so a stuck PowerShell
 * cannot freeze the launcher window. */
static int compute_bundled_engine_stamp(const wchar_t* engine, char* out_hex, size_t cap) {
    if (cap < 65) return 0;
    wchar_t script[MAXP];
    swprintf(script, MAXP, L"%ls\\source\\tokyojungle\\scripts\\tj_engine_fingerprint.ps1", g_base);
    if (!exists(script)) return 0;
    wchar_t sysdir[MAXP];
    if (!GetSystemDirectoryW(sysdir, MAXP)) wcscpy(sysdir, L"C:\\Windows\\System32");
    wchar_t cmd[4 * MAXP];
    swprintf(cmd, 4 * MAXP,
             L"\"%ls\\WindowsPowerShell\\v1.0\\powershell.exe\" -NoProfile -ExecutionPolicy Bypass "
             L"-File \"%ls\" -EngineDir \"%ls\" -Bundled", sysdir, script, engine);

    SECURITY_ATTRIBUTES sa;
    memset(&sa, 0, sizeof sa);
    sa.nLength = sizeof sa;
    sa.bInheritHandle = TRUE;
    HANDLE rd = NULL, wr = NULL;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return 0;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si;
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = wr;
    si.hStdError = wr;
    PROCESS_INFORMATION pi;
    memset(&pi, 0, sizeof pi);
    if (!CreateProcessW(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        CloseHandle(rd);
        CloseHandle(wr);
        return 0;
    }
    CloseHandle(wr);   /* parent holds only the read end so EOF arrives when child exits */

    char buf[1024];
    size_t used = 0;
    ULONGLONG deadline = GetTickCount64() + 15000;
    DWORD code = STILL_ACTIVE;
    for (;;) {
        DWORD avail = 0;
        while (PeekNamedPipe(rd, NULL, 0, NULL, &avail, NULL) && avail > 0 && used < sizeof buf - 1) {
            DWORD want = avail;
            if (want > sizeof buf - 1 - used) want = (DWORD)(sizeof buf - 1 - used);
            DWORD got = 0;
            if (!ReadFile(rd, buf + used, want, &got, NULL) || !got) break;
            used += got;
        }
        if (GetExitCodeProcess(pi.hProcess, &code) && code != STILL_ACTIVE) {
            DWORD got = 0;
            while (used < sizeof buf - 1 && ReadFile(rd, buf + used, (DWORD)(sizeof buf - 1 - used), &got, NULL) && got > 0) {
                used += got;
                got = 0;
            }
            break;
        }
        if (GetTickCount64() >= deadline) {
            TerminateProcess(pi.hProcess, 1);
            code = STILL_ACTIVE;
            break;
        }
        Sleep(25);
    }
    CloseHandle(rd);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (code != 0 || used == 0) return 0;
    buf[used] = 0;

    for (size_t i = 0; i < used; ) {
        if (is_hex_char(buf[i]) && (i == 0 || !is_hex_char(buf[i - 1]))) {
            size_t j = i;
            while (j < used && is_hex_char(buf[j])) j++;
            if (j - i == 64) {
                for (size_t k = 0; k < 64; k++) {
                    char c = buf[i + k];
                    out_hex[k] = (c >= 'A' && c <= 'F') ? (char)(c + 32) : c;
                }
                out_hex[64] = 0;
                return 1;
            }
            i = j;
        } else {
            i++;
        }
    }
    return 0;
}

/* Whether engine\ matches this launcher's bundled code: bundled builds record the
 * SHA-256 engine-input fingerprint in engine\version.txt (independent of the git commit,
 * so launcher-only or docs-only updates do not rebuild). Non-bundled source checkouts
 * (no bundled script) keep the legacy g_commit comparison. */
static int engine_current(const wchar_t* engine) {
    wchar_t p[MAXP];
    char v[128] = {0};
    DWORD n = 0;
    join(p, engine, L"version.txt");
    HANDLE f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;   /* built before versions were recorded */
    if (!ReadFile(f, v, sizeof v - 1, &n, NULL)) n = 0;
    CloseHandle(f);
    v[n] = 0;
    while (n > 0 && (v[n - 1] == '\r' || v[n - 1] == '\n' || v[n - 1] == ' ' || v[n - 1] == '\t')) v[--n] = 0;
    char* s = v;
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;

    char stamp[65];
    if (compute_bundled_engine_stamp(engine, stamp, sizeof stamp))
        return strlen(s) == 64 && _stricmp(s, stamp) == 0;

    if (!g_commit[0]) return 1;
    return !strncmp(s, g_commit, sizeof g_commit - 1);
}

/* RPCS3 keeps the licenses of the games it plays in dev_hdd0\home\<user>\exdata: this release's
 * file there, into g_rap. */
static void rap_in_rpcs3(const wchar_t* dir, const wchar_t* name) {
    wchar_t pattern[MAXP], path[MAXP];
    WIN32_FIND_DATAW fd;
    swprintf(pattern, MAXP, L"%ls\\dev_hdd0\\home\\*", dir);
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
        swprintf(path, MAXP, L"%ls\\dev_hdd0\\home\\%ls\\exdata\\%ls", dir, fd.cFileName, name);
        if (exists(path)) wcscpy(g_rap, path);
    } while (!g_rap[0] && FindNextFileW(h, &fd));
    FindClose(h);
}

/* What a shortcut opens, "" if it cannot be read. */
static void shortcut_target(const wchar_t* lnk, wchar_t* out) {
    IShellLinkW* sl = NULL;
    IPersistFile* pf = NULL;
    out[0] = 0;
    if (FAILED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void**)&sl)))
        return;
    if (SUCCEEDED(IShellLinkW_QueryInterface(sl, &IID_IPersistFile, (void**)&pf))) {
        if (FAILED(IPersistFile_Load(pf, lnk, STGM_READ)) || FAILED(IShellLinkW_GetPath(sl, out, MAXP, NULL, 0)))
            out[0] = 0;
        IPersistFile_Release(pf);
    }
    IShellLinkW_Release(sl);
}

/* Shortcuts named like RPCS3 in dir and up to depth folders below it: the license in the
 * RPCS3 they open. A shortcut renamed to something without "rpcs3" is not followed. */
static void rap_from_shortcuts(const wchar_t* dir, const wchar_t* name, int depth) {
    wchar_t pattern[MAXP], path[MAXP], target[MAXP], low[MAX_PATH];
    WIN32_FIND_DATAW fd;
    swprintf(pattern, MAXP, L"%ls\\*", dir);
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.cFileName[0] == L'.') continue;
        swprintf(path, MAXP, L"%ls\\%ls", dir, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (depth > 0) rap_from_shortcuts(path, name, depth - 1);
            continue;
        }
        wcsncpy(low, fd.cFileName, MAX_PATH - 1);
        low[MAX_PATH - 1] = 0;
        _wcslwr(low);
        const size_t n = wcslen(low);
        if (n < 4 || wcscmp(low + n - 4, L".lnk") || !wcsstr(low, L"rpcs3")) continue;
        shortcut_target(path, target);
        wchar_t* exe = wcsrchr(target, L'\\');
        if (exe && !_wcsicmp(exe + 1, L"rpcs3.exe")) {
            *exe = 0;
            rap_in_rpcs3(target, name);
        }
    } while (!g_rap[0] && FindNextFileW(h, &fd));
    FindClose(h);
}

/* The license where the build looks for it (the game folder, the folder above it, next to
 * this launcher): this release's file by name first, else any .rap. Else in RPCS3, in the
 * same places as the build: where it is usually unpacked, then where shortcuts to it point. */
static void find_rap(void) {
    wchar_t dirs[3][MAXP], pattern[MAXP];
    g_rap[0] = 0;
    if (!g_release || !needs_license(g_release)) return;
    wcscpy(dirs[0], g_game);
    wcscpy(dirs[1], g_game);
    wchar_t* slash = wcsrchr(dirs[1], L'\\');
    if (slash) *slash = 0;
    if (is_iso_file(g_game)) {
        wcscpy(dirs[0], dirs[1]);   /* for a .iso, its license lives next to the image */
        slash = wcsrchr(dirs[1], L'\\');
        if (slash) *slash = 0;
    }
    wcscpy(dirs[2], g_base);
    const wchar_t* names[] = { release_rap(g_release), L"*.rap" };
    for (int n = 0; n < 2 && !g_rap[0]; n++)
        for (int d = 0; d < 3 && !g_rap[0]; d++) {
            WIN32_FIND_DATAW fd;
            swprintf(pattern, MAXP, L"%ls\\%ls", dirs[d], names[n]);
            HANDLE h = FindFirstFileW(pattern, &fd);
            if (h != INVALID_HANDLE_VALUE) {
                swprintf(g_rap, MAXP, L"%ls\\%ls", dirs[d], fd.cFileName);
                FindClose(h);
            }
        }
    if (g_rap[0]) return;
    const wchar_t* name = release_rap(g_release);
    wchar_t dir[MAXP];
    rap_in_rpcs3(L"C:\\Emulator\\PS3", name);
    DWORD n = GetEnvironmentVariableW(L"ProgramFiles", dir, MAX_PATH);
    if (!g_rap[0] && n && n < MAX_PATH) {
        wcscat(dir, L"\\RPCS3");
        rap_in_rpcs3(dir, name);
    }
    n = GetEnvironmentVariableW(L"USERPROFILE", dir, MAX_PATH);
    if (!g_rap[0] && n && n < MAX_PATH) {
        wcscat(dir, L"\\scoop\\apps\\rpcs3\\current");
        rap_in_rpcs3(dir, name);
    }
    static const int places[] = { CSIDL_DESKTOPDIRECTORY, CSIDL_COMMON_DESKTOPDIRECTORY,
                                  CSIDL_PROGRAMS, CSIDL_COMMON_PROGRAMS };
    for (int i = 0; i < 4 && !g_rap[0]; i++)
        if (SUCCEEDED(SHGetFolderPathW(NULL, places[i], NULL, 0, dir))) rap_from_shortcuts(dir, name, 2);
}

static void update_refresh_ui(HWND hwnd);

/* After a change: what was picked, what can be clicked, what screen readers hear. */
static void setup_refresh(HWND hwnd) {
    g_release = game_release(g_game);
    find_rap();
    EnableWindow(GetDlgItem(hwnd, ID_FOLDER), !g_building);
    EnableWindow(GetDlgItem(hwnd, ID_RAP), !g_building && needs_license(g_release));
    EnableWindow(GetDlgItem(hwnd, ID_BUILD), !g_building && can_build());
    wchar_t text[MAXP + 32];
    swprintf(text, MAXP + 32, ui_str(S_FMT_GAME_CHOSEN), g_game[0] ? g_game : ui_str(S_NOT_CHOSEN));
    SetWindowTextW(GetDlgItem(hwnd, ID_FOLDER), text);
    if (g_release && !needs_license(g_release)) wcscpy(text, ui_str(S_LICENSE_NONE));
    else swprintf(text, MAXP + 32, ui_str(S_FMT_LICENSE), g_rap[0] ? g_rap : ui_str(S_NOT_FOUND));
    SetWindowTextW(GetDlgItem(hwnd, ID_RAP), text);
    for (int id = ID_FOLDER; id <= ID_BUILDLOG; id++) InvalidateRect(GetDlgItem(hwnd, id), NULL, FALSE);
    update_refresh_ui(hwnd);
    InvalidateRect(hwnd, NULL, FALSE);
}

/* Windows' own picker: mode 1 = a folder, mode 2 = a .iso image, mode 0 = a .rap file,
 * mode 3 = DLC .pkg packages (several allowed, '|' between them). */
static int pick_path(HWND owner, int mode, wchar_t* out, size_t cap) {
    const int folder = mode == 1;
    IFileOpenDialog* dlg = NULL;
    int ok = 0;
    if (!cap) return 0;
    out[0] = 0;
    if (FAILED(CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER,
                                &IID_IFileOpenDialog, (void**)&dlg)))
        return 0;
    FILEOPENDIALOGOPTIONS opts = 0;
    IFileOpenDialog_GetOptions(dlg, &opts);
    IFileOpenDialog_SetOptions(dlg, opts | FOS_FORCEFILESYSTEM |
                                   (folder ? FOS_PICKFOLDERS : 0) |
                                   (mode == 3 ? FOS_ALLOWMULTISELECT : 0));
    COMDLG_FILTERSPEC type;
    type.pszName = L""; type.pszSpec = L"";
    if (mode == 1) {
        IFileOpenDialog_SetTitle(dlg, ui_str(S_DLG_FOLDER_TITLE));
    } else if (mode == 2) {
        type.pszName = ui_str(S_FILTER_ISO); type.pszSpec = L"*.iso";
        IFileOpenDialog_SetFileTypes(dlg, 1, &type);
        IFileOpenDialog_SetTitle(dlg, ui_str(S_DLG_ISO_TITLE));
    } else if (mode == 3) {
        type.pszName = ui_str(S_FILTER_PKG); type.pszSpec = L"*.pkg";
        IFileOpenDialog_SetFileTypes(dlg, 1, &type);
        IFileOpenDialog_SetTitle(dlg, ui_str(S_DLG_PKG_TITLE));
    } else {
        type.pszName = ui_str(S_FILTER_RAP); type.pszSpec = L"*.rap";
        IFileOpenDialog_SetFileTypes(dlg, 1, &type);
        IFileOpenDialog_SetTitle(dlg, ui_str(S_DLG_RAP_TITLE));
    }
    if (SUCCEEDED(IFileOpenDialog_Show(dlg, owner))) {
        if (mode == 3) {
            IShellItemArray* items = NULL;
            if (SUCCEEDED(IFileOpenDialog_GetResults(dlg, &items)) && items) {
                DWORD count = 0;
                IShellItemArray_GetCount(items, &count);
                for (DWORD i = 0; i < count; i++) {
                    IShellItem* item = NULL;
                    PWSTR path = NULL;
                    if (SUCCEEDED(IShellItemArray_GetItemAt(items, i, &item)) && item &&
                        SUCCEEDED(IShellItem_GetDisplayName(item, SIGDN_FILESYSPATH, &path)) && path) {
                        const size_t used = wcslen(out), need = wcslen(path);
                        if (used + (used ? 1 : 0) + need < cap) {
                            if (used) wcscat(out, L"|");
                            wcscat(out, path);
                            ok = 1;
                        }
                    }
                    if (path) CoTaskMemFree(path);
                    if (item) IShellItem_Release(item);
                }
                IShellItemArray_Release(items);
            }
        } else {
            IShellItem* item = NULL;
            PWSTR path = NULL;
            if (SUCCEEDED(IFileOpenDialog_GetResult(dlg, &item)) && item &&
                SUCCEEDED(IShellItem_GetDisplayName(item, SIGDN_FILESYSPATH, &path)) && path) {
                wcsncpy(out, path, cap - 1);
                out[cap - 1] = 0;
                strip_trailing_slashes(out);
                ok = 1;
            }
            if (path) CoTaskMemFree(path);
            if (item) IShellItem_Release(item);
        }
    }
    IFileOpenDialog_Release(dlg);
    return ok;
}

typedef struct { HANDLE pipe, process; HWND hwnd; } BuildRun;

/* The build's command line (PowerShell running .build\setup.ps1, written here first) on the
 * game folder ("" or NULL: the one next to this launcher). 0 if the script can't be written. */
static int build_command(wchar_t* cmd, size_t n, const wchar_t* game) {
    wchar_t dir[MAXP], script[MAXP];
    join(dir, data_dir(), L".build");
    make_dirs_w(dir);
    join(script, dir, L"setup.ps1");
    HANDLE f = CreateFileW(script, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    DWORD w = 0;
    const BOOL ok = WriteFile(f, k_setup_ps1, sizeof k_setup_ps1 - 1, &w, NULL) && w == sizeof k_setup_ps1 - 1;
    CloseHandle(f);
    if (!ok) return 0;
    const int g = game && game[0] && !g_dlc_running;
    const wchar_t* rap = g_rap[0] ? g_rap : g_arg_rap;
    const int r = rap && rap[0] && !g_dlc_running;
    const int d = g_data_mode && g_data[0];
    const int hd = g_dlc_running && g_dlc[0];
    /* A bundled rebuild uses this same source commit (setup.ps1 passes -KeepLauncher on
     * only for the bundled script), so keep the running TokyoJungle.exe as it is: replacing
     * it would rename the live launcher to TokyoJungle.exe.old until the next start. */
    swprintf(cmd, n,
             L"powershell.exe -NoProfile -ExecutionPolicy Bypass -File \"%ls\" -Root \"%ls\"%ls%ls%ls%hs%hs%ls%ls%ls%ls%ls%ls%ls%ls%ls%ls%ls%ls",
             script, g_base,
             g ? L" -Game \"" : L"", g ? game : L"", g ? L"\"" : L"",
             g_commit[0] ? " -Commit " : "", g_commit,
             g_rebuild && !g_dlc_running ? L" -Rebuild" : L"",
             r ? L" -Rap \"" : L"", r ? rap : L"", r ? L"\"" : L"",
             d ? L" -DataDir \"" : L"", d ? g_data : L"", d ? L"\"" : L"",
             hd ? L" -Dlc \"" : L"", hd ? g_dlc : L"", hd ? L"\"" : L"",
             g_allow_rpcs3_dl ? L" -AllowRpcs3Download" : L"",
             g_commit[0] ? L" -KeepLauncher" : L"");
    return 1;
}

/* Reads the build's output: "progress <0..1> <text>" lines become WM_BUILD_PROGRESS
 * (tj_build_all.ps1 -Progress prints them; errors start with "ERROR:"). Then WM_BUILD_DONE. */
static DWORD WINAPI build_reader(LPVOID arg) {
    BuildRun* run = (BuildRun*)arg;
    char buf[4096], line[1024];
    size_t len = 0;
    DWORD n;
    while (ReadFile(run->pipe, buf, sizeof buf, &n, NULL) && n) {
        for (DWORD i = 0; i < n; i++) {
            if (buf[i] != '\n' && len < sizeof line - 1) { if (buf[i] != '\r') line[len++] = buf[i]; continue; }
            if (buf[i] != '\n') continue;   /* an over-long line: keep its start */
            line[len] = 0;
            len = 0;
            double frac;
            int at = 0;
            if (sscanf(line, "progress %lf %n", &frac, &at) == 1 && at > 0) {
                wchar_t* text = (wchar_t*)malloc(1024 * sizeof(wchar_t));
                if (!text) continue;
                MultiByteToWideChar(CP_UTF8, 0, line + at, -1, text, 1024);
                PostMessageW(run->hwnd, WM_BUILD_PROGRESS,
                             (WPARAM)(frac >= 0.0 && frac <= 1.0 ? frac * 1000.0 : 2000.0), (LPARAM)text);
            }
        }
    }
    WaitForSingleObject(run->process, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(run->process, &code);
    CloseHandle(run->process);
    CloseHandle(run->pipe);
    PostMessageW(run->hwnd, WM_BUILD_DONE, code, 0);
    free(run);
    return 0;
}

/* Starts the build on g_game (or DLC import when g_dlc_running) without a window, in a job
 * that closing g_build_job ends (the build starts PowerShell, Git, compilers, RPCS3...). */
static int build_start(HWND hwnd) {
    wchar_t cmd[12 * MAXP];
    if (!build_command(cmd, sizeof cmd / sizeof cmd[0], g_game)) {
        swprintf(g_build_error, 512, L"%ls", ui_str(S_ERR_SETUP_PS1));
        g_build_failed = 1;
        return 0;
    }
    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
    HANDLE rd = NULL, wr = NULL;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return 0;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    HANDLE in = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                            OPEN_EXISTING, 0, NULL);
    STARTUPINFOW si = { sizeof si };
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = in;
    si.hStdOutput = wr;
    si.hStdError = wr;
    g_build_job = CreateJobObjectW(NULL, NULL);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION lim;
    memset(&lim, 0, sizeof lim);
    lim.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (g_build_job)
        SetInformationJobObject(g_build_job, JobObjectExtendedLimitInformation, &lim, sizeof lim);
    PROCESS_INFORMATION pi;
    const BOOL started = CreateProcessW(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED,
                                        NULL, g_base, &si, &pi);
    CloseHandle(wr);
    if (in != INVALID_HANDLE_VALUE) CloseHandle(in);
    if (!started) {
        CloseHandle(rd);
        swprintf(g_build_error, 512, ui_str(S_FMT_ERR_PS_LAUNCH), GetLastError());
        g_build_failed = 1;
        return 0;
    }
    if (g_build_job) AssignProcessToJobObject(g_build_job, pi.hProcess);
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    BuildRun* run = (BuildRun*)malloc(sizeof *run);
    run->pipe = rd;
    run->process = pi.hProcess;
    run->hwnd = hwnd;
    HANDLE t = CreateThread(NULL, 0, build_reader, run, 0, NULL);
    if (t) CloseHandle(t);
    g_building = 1;
    g_build_failed = 0;
    g_build_frac = 0.0;
    g_build_step[0] = g_build_error[0] = 0;
    g_build_start = GetTickCount64();
    SetTimer(hwnd, 1, 1000, NULL);   /* the elapsed time */
    return 1;
}

/* Quit while building: ask, then end the build and everything it started. */
static int stop_build_ok(HWND hwnd) {
    if (!g_building) return 1;
    if (MessageBoxW(hwnd, ui_str(g_dlc_running ? S_STOP_DLC_Q : S_STOP_BUILD_Q),
                    L"Tokyo Jungle", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
        return 0;
    if (g_dlc_running) g_dlc_cancelled = 1;
    if (g_build_job) { CloseHandle(g_build_job); g_build_job = NULL; }
    g_building = 0;
    return 1;
}

/* ---- built-in live log view -------------------------------------------------- */

static int utf8_expected_len(unsigned char c) {
    if (c < 0x80) return 1;
    if ((c & 0xE0) == 0xC0) return 2;
    if ((c & 0xF0) == 0xE0) return 3;
    if ((c & 0xF8) == 0xF0) return 4;
    return 1;   /* stray byte: let MultiByteToWideChar skip/replace it */
}

/* Convert UTF-8 bytes to a malloc'd wide string normalized to CRLF (for multiline EDIT).
 * An incomplete trailing UTF-8 sequence is carried into carry/carry_n for the next chunk. */
static int utf8_chunk_to_wide_crlf(const unsigned char* chunk, int n,
                                   unsigned char* carry, int* carry_n, int* prev_cr,
                                   wchar_t** out_wide) {
    *out_wide = NULL;
    int cn = (*carry_n >= 0 && *carry_n <= 7) ? *carry_n : 0;
    int total = cn + n;
    unsigned char* buf = (unsigned char*)malloc(total > 0 ? (size_t)total : 1);
    wchar_t* tmp = (wchar_t*)malloc(((size_t)total * 2 + 4) * sizeof(wchar_t));
    wchar_t* out = (wchar_t*)malloc(((size_t)total * 3 + 4) * sizeof(wchar_t));
    if (!buf || !tmp || !out) {
        free(buf); free(tmp); free(out);
        *carry_n = 0;
        return -1;
    }
    if (cn) memcpy(buf, carry, (size_t)cn);
    if (n > 0) memcpy(buf + cn, chunk, (size_t)n);

    int complete = 0;
    while (complete < total) {
        int need = utf8_expected_len(buf[complete]);
        if (total - complete < need) break;   /* incomplete sequence at chunk end */
        complete += need;
    }
    int rem = total - complete;
    if (rem > 7) { complete = total - 7; rem = 7; }
    if (rem > 0) memcpy(carry, buf + complete, (size_t)rem);
    *carry_n = rem;

    int wn = 0;
    if (complete > 0) {
        wn = MultiByteToWideChar(CP_UTF8, 0, (const char*)buf, complete, tmp, complete * 2 + 2);
        if (wn < 0) wn = 0;
    }
    int wout = 0;
    for (int i = 0; i < wn; i++) {
        if (tmp[i] == L'\n') {
            if (!*prev_cr) out[wout++] = L'\r';
            out[wout++] = tmp[i];
            *prev_cr = 0;
        } else {
            out[wout++] = tmp[i];
            *prev_cr = tmp[i] == L'\r' ? 1 : 0;
        }
    }
    out[wout] = 0;
    free(buf);
    free(tmp);
    *out_wide = out;
    return wout;
}

/* Follow to bottom while within the last 2 lines; stop following when scrolled up. */
static int log_should_follow(int first_visible, int total_lines, int visible_lines) {
    if (total_lines <= 0) return 1;
    return first_visible + (visible_lines > 0 ? visible_lines : 1) >= total_lines - 2;
}

static void log_target_path(wchar_t* out) {
    wchar_t ldir[MAXP];
    join(ldir, data_dir(), L"logs");
    if (g_log_source == 0 || g_log_source == 3) {
        join(out, g_data_mode ? ldir : g_base, g_log_source == 0 ? L"build.log" : L"dlc.log");
    } else {
        join(out, ldir, g_log_source == 1 ? L"stdout.log" : L"stderr.log");
    }
}

static int log_line_height(void) {
    HDC dc = GetDC(g_log_edit);
    HFONT old = g_log_font ? (HFONT)SelectObject(dc, g_log_font) : NULL;
    TEXTMETRICW tm;
    GetTextMetricsW(dc, &tm);
    if (old) SelectObject(dc, old);
    ReleaseDC(g_log_edit, dc);
    return tm.tmHeight + tm.tmExternalLeading > 0 ? tm.tmHeight + tm.tmExternalLeading : S(16);
}

static void log_layout(HWND hwnd) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    const int m = S(MARGIN), bh = S(TOGGLE_H), gap = S(8);
    int x = m, y = S(50);
    static const struct { int id, w; } left_btns[] = {
        { ID_LOG_BACK, 80 }, { ID_LOG_TAB_BUILD, 112 }, { ID_LOG_TAB_STDOUT, 112 },
        { ID_LOG_TAB_STDERR, 112 }, { ID_LOG_TAB_DLC, 92 }
    };
    for (size_t i = 0; i < sizeof left_btns / sizeof left_btns[0]; i++) {
        MoveWindow(GetDlgItem(hwnd, left_btns[i].id), x, y, S(left_btns[i].w), bh, TRUE);
        x += S(left_btns[i].w) + gap;
    }
    const int rw = 124;
    const int fx = rc.right - m - S(rw);
    const int lx = fx - gap - S(rw);
    MoveWindow(GetDlgItem(hwnd, ID_LOG_LATEST), lx, y, S(rw), bh, TRUE);
    MoveWindow(GetDlgItem(hwnd, ID_LOG_FOLDER), fx, y, S(rw), bh, TRUE);

    const int info_y = y + bh + S(10);
    MoveWindow(GetDlgItem(hwnd, ID_LOG_INFO), m, info_y, rc.right - 2 * m, S(20), TRUE);
    const int edit_y = info_y + S(28);
    MoveWindow(g_log_edit, m, edit_y, rc.right - 2 * m, rc.bottom - edit_y - m, TRUE);
}

static void log_tick(HWND hwnd) {
    if (!g_log_view || !g_log_edit) return;
    wchar_t path[MAXP], info[512];
    log_target_path(path);
    HWND info_hwnd = GetDlgItem(hwnd, ID_LOG_INFO);
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) {
        SetWindowTextW(info_hwnd, ui_str(S_LOG_EMPTY));
        return;
    }
    LARGE_INTEGER fsize;
    GetFileSizeEx(f, &fsize);
    unsigned long long size = fsize.QuadPart < 0 ? 0 : (unsigned long long)fsize.QuadPart;

    /* A new build rewrites build.log from scratch: smaller size means restart from byte 0. */
    if (size < g_log_off) {
        SendMessageW(g_log_edit, WM_SETREDRAW, FALSE, 0);
        SetWindowTextW(g_log_edit, L"");
        SendMessageW(g_log_edit, WM_SETREDRAW, TRUE, 0);
        g_log_off = 0;
        g_log_carry_n = 0;
        g_log_prev_cr = 0;
    }

    RECT client;
    GetClientRect(g_log_edit, &client);
    const int vis_lines = (client.bottom - client.top) / log_line_height();
    const int old_first = (int)SendMessageW(g_log_edit, EM_GETFIRSTVISIBLELINE, 0, 0);
    const int old_total = (int)SendMessageW(g_log_edit, EM_GETLINECOUNT, 0, 0);
    const int follow = log_should_follow(old_first, old_total, vis_lines);

    int appended = 0;
    unsigned long long budget = 8ULL * 1024 * 1024;   /* at most 8 MB per 1s tick */
    if (size > g_log_off) {
        LARGE_INTEGER pos;
        pos.QuadPart = (LONGLONG)g_log_off;
        SetFilePointerEx(f, pos, NULL, FILE_BEGIN);
        SendMessageW(g_log_edit, WM_SETREDRAW, FALSE, 0);
        unsigned char buf[262144];
        while (g_log_off < size && budget > 0) {
            DWORD want = (DWORD)((size - g_log_off) < sizeof buf ? (size - g_log_off) : sizeof buf);
            if (want > budget) want = (DWORD)budget;
            DWORD got = 0;
            if (!ReadFile(f, buf, want, &got, NULL) || !got) break;
            unsigned long long advance = got;
            const unsigned char* p = buf;
            int pn = (int)got;
            /* Strip UTF-8 BOM only at byte 0 of the file (unless still incomplete carry). */
            if (g_log_off == 0 && pn >= 3 && buf[0] == 0xEF && buf[1] == 0xBB && buf[2] == 0xBF) {
                p += 3;
                pn -= 3;
            }
            wchar_t* wide = NULL;
            int wn = utf8_chunk_to_wide_crlf(p, pn, g_log_carry, &g_log_carry_n, &g_log_prev_cr, &wide);
            if (wn > 0 && wide) {
                int end = GetWindowTextLengthW(g_log_edit);
                SendMessageW(g_log_edit, EM_SETSEL, end, end);
                SendMessageW(g_log_edit, EM_REPLACESEL, FALSE, (LPARAM)wide);
                appended = 1;
            }
            free(wide);
            g_log_off += advance;
            budget -= advance;
        }
        SendMessageW(g_log_edit, WM_SETREDRAW, TRUE, 0);
    }
    CloseHandle(f);

    if (appended) {
        RedrawWindow(g_log_edit, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_UPDATENOW);
        if (follow || g_log_off == 0) {
            int end = GetWindowTextLengthW(g_log_edit);
            SendMessageW(g_log_edit, EM_SETSEL, end, end);
            SendMessageW(g_log_edit, EM_SCROLLCARET, 0, 0);
        } else {
            /* Keep the user's reading position when scrolled up. */
            int cur_first = (int)SendMessageW(g_log_edit, EM_GETFIRSTVISIBLELINE, 0, 0);
            if (cur_first != old_first)
                SendMessageW(g_log_edit, EM_LINESCROLL, 0, old_first - cur_first);
        }
    }
    g_log_follow = follow;
    swprintf(info, 512, ui_str(S_FMT_LOG_INFO), path, size / 1024);
    SetWindowTextW(info_hwnd, info);
}

static void create_log_controls(HWND hwnd) {
#ifndef EM_SETLIMITTEXT
#define EM_SETLIMITTEXT 0x04C5
#endif
    for (int id = ID_LOG_BACK; id <= ID_LOG_FOLDER; id++) add(hwnd, id, 0, 0, 80, 30);
    HWND info = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | SS_LEFT | SS_ENDELLIPSIS,
                                0, 0, 100, 20, hwnd, (HMENU)(INT_PTR)ID_LOG_INFO,
                                GetModuleHandleW(NULL), NULL);
    (void)info;
    /* Create font and background brush BEFORE the EDIT window so even its very first
     * WM_CTLCOLOREDIT during creation gets a valid opaque dark brush. */
    if (!g_log_font)
        g_log_font = CreateFontW(-S(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                 CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
    if (!g_log_edit_brush) g_log_edit_brush = CreateSolidBrush(RGB(0x1B, 0x1E, 0x24));
    /* RICHEDIT50W (Msftedit.dll, system DLL kept loaded for process lifetime) with explicit
     * opaque background color: plain ES_READONLY EDIT can paint transparently over stale
     * sibling pixels in custom-painted windows. */
    static HMODULE s_richedit_dll;
    if (!s_richedit_dll) s_richedit_dll = LoadLibraryW(L"Msftedit.dll");
    g_log_edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"RICHEDIT50W", L"",
                                 WS_CHILD | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_TABSTOP,
                                 0, 0, 100, 100, hwnd, (HMENU)(INT_PTR)ID_LOG_EDIT,
                                 GetModuleHandleW(NULL), NULL);
    SendMessageW(g_log_edit, EM_SETTEXTMODE, TM_PLAINTEXT, 0);
    SendMessageW(g_log_edit, EM_SETLIMITTEXT, 16 * 1024 * 1024, 0);
    SendMessageW(g_log_edit, EM_SETBKGNDCOLOR, 0, (LPARAM)RGB(0x1B, 0x1E, 0x24));
    if (g_log_font) SendMessageW(g_log_edit, WM_SETFONT, (WPARAM)g_log_font, TRUE);
    {
        CHARFORMAT2W cf;
        ZeroMemory(&cf, sizeof cf);
        cf.cbSize = sizeof cf;
        cf.dwMask = CFM_COLOR;
        cf.crTextColor = C_TEXT;
        SendMessageW(g_log_edit, EM_SETCHARFORMAT, SCF_DEFAULT, (LPARAM)&cf);
    }
    for (int id = ID_LOG_BACK; id <= ID_LOG_INFO; id++) ShowWindow(GetDlgItem(hwnd, id), SW_HIDE);
}

static void log_view_load_fresh(HWND hwnd) {
    SendMessageW(g_log_edit, WM_SETREDRAW, FALSE, 0);
    SetWindowTextW(g_log_edit, L"");
    SendMessageW(g_log_edit, WM_SETREDRAW, TRUE, 0);
    g_log_off = 0;
    g_log_carry_n = 0;
    g_log_prev_cr = 0;
    g_log_follow = 1;
    log_tick(hwnd);
}

static void log_view_enter(HWND hwnd, int source) {
    if (g_log_view) return;
    GetWindowRect(hwnd, &g_log_prev_rect);
    g_log_source = source;
    g_log_view = 1;

    for (int id = ID_RES_720; id < ID_LAST; id++)
        if (id < ID_LOG_BACK || id > ID_LOG_INFO)
            ShowWindow(GetDlgItem(hwnd, id), SW_HIDE);
    for (int id = ID_LOG_BACK; id <= ID_LOG_INFO; id++)
        ShowWindow(GetDlgItem(hwnd, id), SW_SHOW);

    /* Bigger client area for log lines, centred on the monitor's work area. */
    RECT wr;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wr, 0);
    RECT r = { 0, 0, S(900), S(620) };
    AdjustWindowRect(&r, (DWORD)GetWindowLongW(hwnd, GWL_STYLE), FALSE);
    int w = r.right - r.left, h = r.bottom - r.top;
    if (w > wr.right - wr.left) w = wr.right - wr.left;
    if (h > wr.bottom - wr.top) h = wr.bottom - wr.top;
    int x = (wr.left + wr.right - w) / 2, y = (wr.top + wr.bottom - h) / 2;
    SetWindowPos(hwnd, NULL, x, y, w, h, SWP_NOZORDER);
    log_layout(hwnd);
    log_view_load_fresh(hwnd);
    SetTimer(hwnd, ID_TIMER_LOG, 1000, NULL);
    SetFocus(g_log_edit);
    InvalidateRect(hwnd, NULL, FALSE);
}

static void log_view_leave(HWND hwnd) {
    if (!g_log_view) return;
    KillTimer(hwnd, ID_TIMER_LOG);
    g_log_view = 0;
    for (int id = ID_LOG_BACK; id <= ID_LOG_INFO; id++)
        ShowWindow(GetDlgItem(hwnd, id), SW_HIDE);
    for (int id = ID_RES_720; id < ID_LAST; id++)
        if (id < ID_LOG_BACK || id > ID_LOG_INFO)
            ShowWindow(GetDlgItem(hwnd, id), SW_SHOW);
    SetWindowPos(hwnd, NULL, g_log_prev_rect.left, g_log_prev_rect.top,
                 g_log_prev_rect.right - g_log_prev_rect.left,
                 g_log_prev_rect.bottom - g_log_prev_rect.top, SWP_NOZORDER);
    if (g_setup) setup_refresh(hwnd);
    else refresh_choices(hwnd);
    InvalidateRect(hwnd, NULL, FALSE);
}

/* ---- launcher release self-update: background threads and progress UI ----- */

static void start_update_apply(HWND hwnd);
static UpdateRelease g_upd_release;

static wchar_t* dup_w(const wchar_t* s) {
    size_t n = wcslen(s) + 1;
    wchar_t* p = (wchar_t*)malloc(n * sizeof(wchar_t));
    if (p) memcpy(p, s, n * sizeof(wchar_t));
    return p;
}

static void current_version_display_w(wchar_t* out, size_t cap) {
    if (g_version[0]) { ascii_to_wide(g_version, out, cap); return; }
    char nb[80];
    if (g_commit[0]) snprintf(nb, sizeof nb, "commit:%.8s", g_commit);
    else snprintf(nb, sizeof nb, "dev");
    ascii_to_wide(nb, out, cap);
}

static void update_idle_status(void) {
    g_upd_status_style = 0;
    wchar_t cur[80];
    current_version_display_w(cur, 80);
    if (g_update_owner_kind == 1) wcsncpy(g_upd_status, ui_str(S_UPD_MANAGED_BY_RL), 511);
    else if (!g_update_supported) wcsncpy(g_upd_status, ui_str(S_UPD_DISABLED), 511);
    else swprintf(g_upd_status, 512, ui_str(S_FMT_CURRENT_VER), cur);
    g_upd_status[511] = 0;
}

static void update_refresh_ui(HWND hwnd) {
    if (!hwnd) return;
    HWND b = GetDlgItem(hwnd, ID_UPDATE);
    if (b) {
        EnableWindow(b, !g_upd_checking && !g_building && !g_upd_wnd);
        SetWindowTextW(b, btn_name(ID_UPDATE));
        InvalidateRect(b, NULL, FALSE);
    }
    InvalidateRect(hwnd, NULL, FALSE);
}

typedef struct { HWND hwnd; int manual; } CheckThreadArg;
typedef struct { int manual, ok; UpdateRelease rel; wchar_t err[1024]; } UpdateCheckResult;
typedef struct { HWND hwnd; } ApplyThreadArg;
typedef struct { int status; wchar_t tag[64]; wchar_t err[1200]; } UpdateDoneResult;

static DWORD WINAPI update_check_thread(LPVOID pv) {
    CheckThreadArg* arg = (CheckThreadArg*)pv;
    HWND hwnd = arg->hwnd;
    int manual = arg->manual;
    free(arg);
    UpdateCheckResult* r = (UpdateCheckResult*)calloc(1, sizeof *r);
    if (!r) { InterlockedExchange(&g_upd_checking, 0); return 1; }
    r->manual = manual;
    r->ok = update_check_latest(NULL, NULL, &r->rel, r->err, sizeof r->err / sizeof r->err[0]);
    InterlockedExchange(&g_upd_checking, 0);
    HWND target = g_main_hwnd ? g_main_hwnd : hwnd;
    if (!IsWindow(target) || !PostMessageW(target, WM_UPDATE_CHECKED, 0, (LPARAM)r)) free(r);
    return 0;
}

static void start_update_check(HWND hwnd, int manual) {
    if (!g_update_supported) {
        if (manual) {
            const int sid = g_update_owner_kind == 1 ? S_UPD_MANAGED_BY_RL : S_UPD_DISABLED;
            MessageBoxW(hwnd, ui_str(sid), ui_str(S_UPD_TITLE), MB_OK | MB_ICONINFORMATION);
        }
        return;
    }
    if (InterlockedCompareExchange(&g_upd_checking, 1, 0) != 0) return;
    if (manual) {
        g_upd_available = 0;
        g_upd_tag[0] = g_upd_tag_w[0] = 0;
    }
    g_upd_status_style = 0;
    wcsncpy(g_upd_status, ui_str(S_UPD_CHECKING), 511);
    g_upd_status[511] = 0;
    update_refresh_ui(hwnd);
    CheckThreadArg* arg = (CheckThreadArg*)malloc(sizeof *arg);
    if (arg) { arg->hwnd = hwnd; arg->manual = manual; }
    HANDLE th = arg ? CreateThread(NULL, 0, update_check_thread, arg, 0, NULL) : NULL;
    if (!th) {
        free(arg);
        InterlockedExchange(&g_upd_checking, 0);
        update_idle_status();
        update_refresh_ui(hwnd);
        if (manual) MessageBoxW(hwnd, ui_str(S_UPD_CHECK_FAILED), ui_str(S_UPD_TITLE), MB_OK | MB_ICONWARNING);
        return;
    }
    CloseHandle(th);
}

static void prompt_and_start_update(HWND hwnd) {
    if (!g_update_supported || !g_upd_available || g_building) return;
    wchar_t cur[80], msg[1024];
    current_version_display_w(cur, 80);
    swprintf(msg, 1024, ui_str(S_FMT_UPD_CONFIRM), g_upd_tag_w, cur);
    if (MessageBoxW(hwnd, msg, ui_str(S_UPD_TITLE),
                    MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON1) == IDYES)
        start_update_apply(hwnd);
}

/* Reports pipeline progress on the modal progress window via WM_UPDATE_PROGRESS. */
static void ui_update_progress(int percent, int phase, uint64_t done, uint64_t total, void* ctx) {
    (void)ctx;
    HWND target = g_main_hwnd;
    if (!target) return;
    wchar_t text[512];
    switch (phase) {
    case UPD_PHASE_DOWNLOAD:
        if (total > 0)
            swprintf(text, 512, ui_str(S_UPD_DOWNLOADING), (unsigned long long)((done + 524288) / 1048576),
                     (unsigned long long)((total + 524288) / 1048576));
        else
            swprintf(text, 512, ui_str(S_UPD_DOWNLOADING_UNKNOWN),
                     (unsigned long long)((done + 524288) / 1048576));
        break;
    case UPD_PHASE_VERIFY:    wcscpy(text, ui_str(S_UPD_VERIFYING)); break;
    case UPD_PHASE_EXTRACT:   wcscpy(text, ui_str(S_UPD_EXTRACTING)); break;
    case UPD_PHASE_APPLY:     wcscpy(text, ui_str(S_UPD_APPLYING)); break;
    default:
        swprintf(text, 512, ui_str(S_UPD_DOWNLOADING_UNKNOWN),
                 (unsigned long long)((done + 524288) / 1048576));
        break;
    }
    wchar_t* copy = dup_w(text);
    if (!copy) return;
    /* Negative percent = animated indeterminate bar (tar extraction). */
    WPARAM wp = phase == UPD_PHASE_EXTRACT ? (WPARAM)-1 : (WPARAM)percent;
    if (!PostMessageW(target, WM_UPDATE_PROGRESS, wp, (LPARAM)copy)) free(copy);
}

static DWORD WINAPI update_apply_thread(LPVOID pv) {
    ApplyThreadArg* arg = (ApplyThreadArg*)pv;
    HWND hwnd = arg->hwnd;
    free(arg);
    UpdateDoneResult* r = (UpdateDoneResult*)calloc(1, sizeof *r);
    if (!r) return 1;
    ascii_to_wide(g_upd_tag, r->tag, 64);

    wchar_t mname[128];
    update_mutex_name(g_base, mname, 128);
    HANDLE mutex = CreateMutexW(NULL, FALSE, mname);
    if (!mutex || WaitForSingleObject(mutex, 0) != WAIT_OBJECT_0) {
        if (mutex) CloseHandle(mutex);
        set_err_text(r->err, 1200, L"Another launcher instance is currently updating this folder.");
        r->status = 0;
    } else {
        wchar_t extract[MAXP], backup[MAXP];
        path_join_cap(backup, MAXP, g_upd_stage_dir, L"backup");
        int rc = update_stage_release(g_upd_stage_dir, &g_upd_release, g_upd_cancel_event,
                                      ui_update_progress, NULL, extract, MAXP,
                                      r->err, sizeof r->err / sizeof r->err[0]);
        if (rc == -1) {
            r->status = -1;
        } else if (rc == 0) {
            r->status = 0;
        } else {
            /* File renames are fast and cannot be safely interrupted halfway. */
            PostMessageW(hwnd, WM_UPDATE_PROGRESS, (WPARAM)-2, 0);
            g_upd_applying = 1;
            update_log_line(L"Applying staged release %ls into %ls", r->tag, g_base);
            r->status = update_apply_staged(g_base, extract, backup, g_upd_tag,
                                            r->err, sizeof r->err / sizeof r->err[0]) ? 1 : 0;
            if (r->status == 1) update_log_line(L"Self-update to %ls installed; restarting launcher", r->tag);
        }
        ReleaseMutex(mutex);
        CloseHandle(mutex);
    }
    if (!IsWindow(hwnd) || !PostMessageW(hwnd, WM_UPDATE_DONE, 0, (LPARAM)r)) free(r);
    return 0;
}

static void upd_request_cancel(HWND hwnd) {
    if (g_upd_applying) return;
    if (g_upd_cancel_event) SetEvent(g_upd_cancel_event);
    HWND c = GetDlgItem(hwnd, IDCANCEL);
    if (c) { EnableWindow(c, FALSE); InvalidateRect(c, NULL, FALSE); }
    wcsncpy(g_upd_progress_text, ui_str(S_UPD_CANCEL), 511);
    g_upd_progress_text[511] = 0;
    InvalidateRect(hwnd, NULL, FALSE);
}

static LRESULT CALLBACK upd_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE:
        g_upd_wnd = hwnd;
        add(hwnd, IDCANCEL, 180, 130, 120, 36);
        SetTimer(hwnd, ID_TIMER_UPD, 40, NULL);
        SetFocus(GetDlgItem(hwnd, IDCANCEL));
        return 0;
    case WM_TIMER:
        if (wp == ID_TIMER_UPD && g_upd_pct < 0) {
            g_upd_marquee_pos += 6;
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP mb = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
        HGDIOBJ old = SelectObject(mem, mb);
        FillRect(mem, &rc, g_bg);
        SetBkMode(mem, TRANSPARENT);
        text_at(mem, g_f_hint, C_TEXT, S(24), S(16), rc.right - 2 * S(24), S(46),
                g_upd_progress_text, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS);
        RECT bar = { S(24), S(76), rc.right - S(24), S(94) };
        fill_round(mem, &bar, C_PANEL, C_PANEL, S(8));
        int bw = (int)(bar.right - bar.left);
        if (g_upd_pct < 0) {
            int pill = bw / 4, span = bw + pill;
            int pos = g_upd_marquee_pos % (span > 0 ? span : 1) - pill;
            RECT f = { bar.left + pos, bar.top, bar.left + pos + pill, bar.bottom };
            RECT clip;
            if (IntersectRect(&clip, &f, &bar)) fill_round(mem, &clip, C_ACCENT, C_ACCENT, S(8));
        } else {
            int p = g_upd_pct < 0 ? 0 : g_upd_pct > 100 ? 100 : g_upd_pct;
            RECT f = bar;
            f.right = bar.left + bw * p / 100;
            if (f.right - f.left >= S(8)) fill_round(mem, &f, C_ACCENT, C_ACCENT, S(8));
        }
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(mb);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DRAWITEM:
        draw_button((const DRAWITEMSTRUCT*)lp);
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(wp) == IDCANCEL) upd_request_cancel(hwnd);
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) upd_request_cancel(hwnd);
        return 0;
    case WM_CLOSE:
        upd_request_cancel(hwnd);   /* never destroy while worker still posts progress */
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, ID_TIMER_UPD);
        if (g_upd_wnd == hwnd) g_upd_wnd = NULL;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void start_update_apply(HWND owner) {
    if (!g_update_supported || !g_upd_available || g_building || g_upd_wnd) return;
    save_settings();
    wchar_t bdir[MAXP], relname[128];
    if (!path_join_cap(bdir, MAXP, g_base, L".build") || !make_dirs_w(bdir)) {
        wchar_t detail[128], body[512];
        set_err_win(detail, 128, L".build folder is not writable", GetLastError());
        swprintf(body, 512, ui_str(S_FMT_UPD_FAILED), detail);
        MessageBoxW(owner, body, ui_str(S_UPD_TITLE), MB_OK | MB_ICONERROR);
        return;
    }
    swprintf(relname, 128, L"tj-update-%lu-%llu", (unsigned long)GetCurrentProcessId(),
             (unsigned long long)GetTickCount64());
    if (!path_join_cap(g_upd_stage_dir, MAXP, bdir, relname)) return;

    /* Relaunch into the new release's setup screen (engine rebuild is offered when needed). */
    wchar_t self[MAXP], gpath[MAXP];
    path_join_cap(self, MAXP, g_base, L"TokyoJungle.exe");
    gpath[0] = 0;
    const wchar_t* chosen = (g_setup && g_game[0]) ? g_game : g_arg_game_opt;
    if (chosen && chosen[0]) {
        wcsncpy(gpath, chosen, MAXP - 1);
        gpath[MAXP - 1] = 0;
        strip_trailing_slashes(gpath);
    }
    swprintf(g_upd_relaunch, sizeof g_upd_relaunch / sizeof g_upd_relaunch[0], L"\"%ls\"%ls%ls%ls",
             self, gpath[0] ? L" --game \"" : L"", gpath, gpath[0] ? L"\"" : L"");

    if (g_upd_cancel_event) { CloseHandle(g_upd_cancel_event); g_upd_cancel_event = NULL; }
    g_upd_cancel_event = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!g_upd_cancel_event) return;
    g_upd_applying = 0;
    g_upd_pct = 0;
    g_upd_marquee_pos = 0;
    swprintf(g_upd_progress_text, 512, ui_str(S_UPD_DOWNLOADING_UNKNOWN), 0ULL);

    static int s_class_registered;
    if (!s_class_registered) {
        WNDCLASSEXW wc = { sizeof wc };
        wc.lpfnWndProc = upd_wnd_proc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        wc.hbrBackground = g_bg;
        wc.hIcon = (HICON)LoadImageW(wc.hInstance, MAKEINTRESOURCEW(1), IMAGE_ICON, 32, 32, 0);
        wc.lpszClassName = L"TokyoJungleUpdateWnd";
        RegisterClassExW(&wc);
        s_class_registered = 1;
    }
    RECT cr = { 0, 0, S(480), S(182) };
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    AdjustWindowRect(&cr, style, FALSE);
    int w = cr.right - cr.left, h = cr.bottom - cr.top;
    RECT orc;
    GetWindowRect(owner, &orc);
    HWND mw = CreateWindowExW(WS_EX_DLGMODALFRAME, L"TokyoJungleUpdateWnd", ui_str(S_UPD_TITLE), style,
                              (orc.left + orc.right - w) / 2, (orc.top + orc.bottom - h) / 2, w, h,
                              owner, NULL, GetModuleHandleW(NULL), NULL);
    if (!mw) {
        CloseHandle(g_upd_cancel_event); g_upd_cancel_event = NULL;
        return;
    }
    ShowWindow(mw, SW_SHOW);
    UpdateWindow(mw);
    EnableWindow(owner, FALSE);
    update_refresh_ui(owner);

    ApplyThreadArg* arg = (ApplyThreadArg*)malloc(sizeof *arg);
    if (arg) arg->hwnd = owner;
    HANDLE th = arg ? CreateThread(NULL, 0, update_apply_thread, arg, 0, NULL) : NULL;
    if (!th) {
        free(arg);
        DestroyWindow(mw);
        EnableWindow(owner, TRUE);
        CloseHandle(g_upd_cancel_event); g_upd_cancel_event = NULL;
        update_refresh_ui(owner);
        return;
    }
    CloseHandle(th);
}

static void status_line_from_error(const wchar_t* err) {
    size_t n = 0;
    while (err[n] && err[n] != L'\r' && err[n] != L'\n' && n < 511) {
        g_upd_status[n] = err[n];
        n++;
    }
    g_upd_status[n] = 0;
}

static void handle_update_check_result(HWND hwnd, UpdateCheckResult* r) {
    wchar_t msg[1200];
    int manual = r->manual;
    if (!r->ok) {
        if (manual) {
            g_upd_status_style = 2;
            wcsncpy(g_upd_status, ui_str(S_UPD_CHECK_FAILED), 511);
            g_upd_status[511] = 0;
        } else {
            update_idle_status();
            update_log_line(L"Background update check failed (offline? keep current version): %ls", r->err);
        }
        wcsncpy(msg, r->err, 1199); msg[1199] = 0;
        free(r);
        update_refresh_ui(hwnd);
        if (manual && msg[0]) MessageBoxW(hwnd, msg, ui_str(S_UPD_TITLE), MB_OK | MB_ICONWARNING);
        return;
    }
    int newer = g_version[0] ? update_compare_versions(r->rel.tag, g_version) > 0 : manual;
    if (newer) {
        g_upd_available = 1;
        g_upd_status_style = 1;
        strncpy(g_upd_tag, r->rel.tag, sizeof g_upd_tag - 1);
        g_upd_tag[sizeof g_upd_tag - 1] = 0;
        ascii_to_wide(g_upd_tag, g_upd_tag_w, 64);
        g_upd_release = r->rel;
        wchar_t cur[80];
        current_version_display_w(cur, 80);
        swprintf(g_upd_status, 512, ui_str(S_FMT_UPDATE_AVAILABLE), g_upd_tag_w, cur);
    } else {
        g_upd_available = 0;
        g_upd_status_style = 0;
        g_upd_tag[0] = g_upd_tag_w[0] = 0;
        wchar_t tagw[64];
        ascii_to_wide(r->rel.tag, tagw, 64);
        swprintf(g_upd_status, 512, ui_str(S_FMT_UP_TO_DATE), tagw);
        swprintf(msg, 1200, ui_str(S_FMT_UP_TO_DATE_MSG), tagw);
    }
    free(r);
    update_refresh_ui(hwnd);
    if (newer && manual) prompt_and_start_update(hwnd);
    else if (!newer && manual) MessageBoxW(hwnd, msg, ui_str(S_UPD_TITLE), MB_OK | MB_ICONINFORMATION);
}

static void handle_update_progress(HWND hwnd, WPARAM wp, LPARAM lp) {
    if ((int)wp == -2) {
        g_upd_applying = 1;
        HWND c = GetDlgItem(g_upd_wnd, IDCANCEL);
        if (c) { EnableWindow(c, FALSE); InvalidateRect(c, NULL, FALSE); }
        return;
    }
    g_upd_pct = (int)wp;
    if (lp) {
        wcsncpy(g_upd_progress_text, (const wchar_t*)lp, 511);
        g_upd_progress_text[511] = 0;
        free((void*)lp);
        if (g_upd_wnd) {
            InvalidateRect(g_upd_wnd, NULL, FALSE);
            HWND c = GetDlgItem(g_upd_wnd, IDCANCEL);
            if (c && !g_upd_applying) EnableWindow(c, TRUE);
        }
    }
}

static void handle_update_done(HWND hwnd, UpdateDoneResult* r) {
    if (g_upd_wnd) { HWND m = g_upd_wnd; g_upd_wnd = NULL; DestroyWindow(m); }
    EnableWindow(hwnd, TRUE);
    if (g_upd_cancel_event) { CloseHandle(g_upd_cancel_event); g_upd_cancel_event = NULL; }
    g_upd_applying = 0;

    if (r->status == 1) {
        free(r);
        save_settings();
        wchar_t cmd[MAXP * 4];
        wcsncpy(cmd, g_upd_relaunch, MAXP * 4 - 1);
        cmd[MAXP * 4 - 1] = 0;
        STARTUPINFOW si = { sizeof si };
        PROCESS_INFORMATION pi;
        if (CreateProcessW(NULL, cmd, NULL, NULL, FALSE, 0, NULL, g_base, &si, &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            g_update_restarted = 1;
            g_play = 0;
            g_build_ok = 0;
            DestroyWindow(hwnd);
            return;
        }
        g_upd_status_style = 2;
        swprintf(g_upd_status, 512, ui_str(S_UPD_START_NEW_FAIL));
        update_refresh_ui(hwnd);
        wchar_t text[3 * MAXP];
        swprintf(text, 3 * MAXP, L"%ls\n\n%ls", ui_str(S_UPD_START_NEW_FAIL), g_base);
        MessageBoxW(hwnd, text, ui_str(S_UPD_TITLE), MB_OK | MB_ICONWARNING);
        return;
    }

    int cancelled = r->status == -1;
    g_upd_status_style = cancelled ? 0 : 2;
    if (cancelled) {
        wcsncpy(g_upd_status, ui_str(S_UPD_CANCELLED), 511);
        g_upd_status[511] = 0;
    } else {
        status_line_from_error(r->err);
        update_log_line(L"Self-update failed: %ls", r->err);
    }
    update_refresh_ui(hwnd);
    if (!cancelled) {
        wchar_t msg[1600];
        swprintf(msg, 1600, ui_str(S_UPD_FAIL_OPEN_LOG), r->err);
        if (MessageBoxW(hwnd, msg, ui_str(S_UPD_TITLE), MB_YESNO | MB_ICONERROR) == IDYES) {
            wchar_t ldir[MAXP];
            if (path_join_cap(ldir, MAXP, g_base, L"logs")) open_folder(ldir);
        }
    }
    free(r);
}

static int g_hq_y_row[3];
static int g_hq_done;

static void hq_refresh_all(HWND hwnd) {
    for (int id = ID_HQ_ANISO; id <= ID_HQ_TEX_DUMP; id++) {
        HWND b = GetDlgItem(hwnd, id);
        if (b) InvalidateRect(b, NULL, FALSE);
    }
}

static LRESULT CALLBACK hq_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        const int W = 540, M = 24, G = 12, half = (W - 2 * M - G) / 2;
        int y = 20;
        y += 28; /* hint */
        g_hq_y_row[0] = S(y); y += LABEL_H;
        add(hwnd, ID_HQ_ANISO, M, y, half, TOGGLE_H);
        add(hwnd, ID_HQ_SHADOW, M + half + G, y, half, TOGGLE_H);
        y += TOGGLE_H + 14;
        g_hq_y_row[1] = S(y); y += LABEL_H;
        add(hwnd, ID_HQ_LOD, M, y, half, TOGGLE_H);
        add(hwnd, ID_HQ_OFFRT, M + half + G, y, half, TOGGLE_H);
        y += TOGGLE_H + 14;
        g_hq_y_row[2] = S(y); y += LABEL_H;
        add(hwnd, ID_HQ_SHARP, M, y, half, TOGGLE_H);
        add(hwnd, ID_HQ_GRADE, M + half + G, y, half, TOGGLE_H);
        y += TOGGLE_H + 16;
        add(hwnd, ID_HQ_SMAA_ULTRA, M, y, half, SKIP_H);
        add(hwnd, ID_HQ_BB10, M + half + G, y, half, SKIP_H);
        y += SKIP_H + 6;
        add(hwnd, ID_HQ_TEX_REP, M, y, half, SKIP_H);
        add(hwnd, ID_HQ_TEX_DUMP, M + half + G, y, half, SKIP_H);
        y += SKIP_H + 18;
        add(hwnd, ID_HQ_RESET, M, y, 130, BUTTON_H);
        add(hwnd, ID_HQ_OK, W - M - 120, y, 120, BUTTON_H);
        SetFocus(GetDlgItem(hwnd, ID_HQ_OK));
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        FillRect(dc, &rc, g_bg);
        SetBkMode(dc, TRANSPARENT);
        const int m = S(24), g = S(12), half = (rc.right - 2 * m - g) / 2;
        text_at(dc, g_f_hint, C_DIM, m, S(16), rc.right - 2 * m, S(24),
                ui_str(S_HQ_HINT), DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
        text_at(dc, g_f_label, C_DIM, m, g_hq_y_row[0], half, S(18), ui_str(S_HQ_LBL_ANISO), DT_LEFT | DT_SINGLELINE);
        text_at(dc, g_f_label, C_DIM, m + half + g, g_hq_y_row[0], half, S(18), ui_str(S_HQ_LBL_SHADOW), DT_LEFT | DT_SINGLELINE);
        text_at(dc, g_f_label, C_DIM, m, g_hq_y_row[1], half, S(18), ui_str(S_HQ_LBL_LOD), DT_LEFT | DT_SINGLELINE);
        text_at(dc, g_f_label, C_DIM, m + half + g, g_hq_y_row[1], half, S(18), ui_str(S_HQ_LBL_OFFRT), DT_LEFT | DT_SINGLELINE);
        text_at(dc, g_f_label, C_DIM, m, g_hq_y_row[2], half, S(18), ui_str(S_HQ_LBL_SHARP), DT_LEFT | DT_SINGLELINE);
        text_at(dc, g_f_label, C_DIM, m + half + g, g_hq_y_row[2], half, S(18), ui_str(S_HQ_LBL_GRADE), DT_LEFT | DT_SINGLELINE);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DRAWITEM:
        draw_button((const DRAWITEMSTRUCT*)lp);
        return TRUE;
    case WM_COMMAND: {
        const int id = LOWORD(wp);
        if (is_hq_selector(id)) {
            RECT r; POINT p; HWND b = (HWND)lp;
            GetClientRect(b, &r);
            GetCursorPos(&p);
            ScreenToClient(b, &p);
            step_hq_selector(id, PtInRect(&r, p) && p.x < r.right / 2 ? -1 : 1);
            InvalidateRect(b, NULL, FALSE);
            return 0;
        }
        switch (id) {
        case ID_HQ_SMAA_ULTRA: g_settings.smaa_ultra = !g_settings.smaa_ultra; break;
        case ID_HQ_BB10:       g_settings.backbuffer_10bit = !g_settings.backbuffer_10bit; break;
        case ID_HQ_TEX_REP:    g_settings.tex_replace = !g_settings.tex_replace; break;
        case ID_HQ_TEX_DUMP:   g_settings.tex_dump = !g_settings.tex_dump; break;
        case ID_HQ_RESET:
            g_settings.aniso = 0;
            g_settings.lod_bias[0] = 0;
            g_settings.shadow_scale = 1;
            g_settings.offrt_scale = 1;
            g_settings.smaa_ultra = 0;
            g_settings.post_sharp = 0;
            g_settings.color_grade = 0;
            g_settings.backbuffer_10bit = 0;
            g_settings.tex_replace = 0;
            g_settings.tex_dump = 0;
            hq_refresh_all(hwnd);
            return 0;
        case ID_HQ_OK:
        case IDOK:
            save_settings();
            g_hq_done = 2;
            DestroyWindow(hwnd);
            return 0;
        case IDCANCEL:
            g_hq_done = 1;
            DestroyWindow(hwnd);
            return 0;
        }
        hq_refresh_all(hwnd);
        return 0;
    }
    case WM_CLOSE:
        g_hq_done = 1;
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void show_hq_dialog(HWND owner) {
    static int reg;
    if (!reg) {
        WNDCLASSW wc = { 0 };
        wc.lpfnWndProc = hq_wnd_proc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        wc.hbrBackground = g_bg;
        wc.lpszClassName = L"TokyoJungleHqWnd";
        RegisterClassW(&wc);
        reg = 1;
    }
    const int client_h = 20 + 28 + 3 * (LABEL_H + TOGGLE_H + 14) + 2 + 2 * SKIP_H + 6 + 18 + BUTTON_H + 22;
    RECT cr = { 0, 0, S(540), S(client_h) };
    DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    AdjustWindowRect(&cr, style, FALSE);
    const int w = cr.right - cr.left, h = cr.bottom - cr.top;
    RECT orc;
    GetWindowRect(owner, &orc);
    g_hq_done = 0;
    const Settings hq_backup = g_settings;
    HWND mw = CreateWindowExW(WS_EX_DLGMODALFRAME, L"TokyoJungleHqWnd", ui_str(S_HQ_TITLE), style,
                              (orc.left + orc.right - w) / 2, (orc.top + orc.bottom - h) / 2, w, h,
                              owner, NULL, GetModuleHandleW(NULL), NULL);
    if (!mw) return;
    EnableWindow(owner, FALSE);
    ShowWindow(mw, SW_SHOW);
    UpdateWindow(mw);
    MSG msg;
    while (!g_hq_done && GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
            SendMessageW(mw, WM_COMMAND, IDCANCEL, 0);
            continue;
        }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN) {
            SendMessageW(mw, WM_COMMAND, ID_HQ_OK, 0);
            continue;
        }
        if (!IsDialogMessageW(mw, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    if (g_hq_done != 2) g_settings = hq_backup;
    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
}

static int layout_setup(HWND hwnd) {
    const int full = WIN_W - 2 * MARGIN;
    int y = BANNER_H + 22;
    g_y_folder = S(y);
    y += LABEL_H;
    add(hwnd, ID_FOLDER, MARGIN, y, full, TOGGLE_H);
    y += TOGGLE_H + 8 + SETUP_HINT_H + 14;
    g_y_rap = S(y);
    y += LABEL_H;
    add(hwnd, ID_RAP, MARGIN, y, full, TOGGLE_H);
    y += TOGGLE_H + 8 + SETUP_HINT_H + 14;
    g_y_build = S(y);
    y += LABEL_H + PROGRESS_H + 8 + BUILD_HINT_H + 8;
    g_y_update_info = S(y);
    y += 22 + 10;
    add(hwnd, ID_BUILDLOG, MARGIN, y, 120, BUTTON_H);
    if (g_update_owner_kind != 1) add(hwnd, ID_UPDATE, 156, y, 88, BUTTON_H);
    add(hwnd, ID_QUIT, WIN_W - MARGIN - 180 - GAP - 92, y, 92, BUTTON_H);
    add(hwnd, ID_BUILD, WIN_W - MARGIN - 180, y, 180, BUTTON_H);
    return y + BUTTON_H + MARGIN;
}

/* Creates the buttons from the top down; returns the window's client height. */
static int layout(HWND hwnd) {
    if (g_setup) return layout_setup(hwnd);
    const int half = (WIN_W - 2 * MARGIN - GAP) / 2;
    int y = BANNER_H + 22;
    g_y_res = S(y);
    y += LABEL_H;
    if (g_4k_ok) {
        const int third = (WIN_W - 2 * MARGIN - 2 * GAP) / 3;
        add(hwnd, ID_RES_720, MARGIN, y, third, TOGGLE_H);
        add(hwnd, ID_RES_2K, MARGIN + third + GAP, y, third, TOGGLE_H);
        add(hwnd, ID_RES_4K, MARGIN + 2 * (third + GAP), y, third, TOGGLE_H);
    } else {
        add(hwnd, ID_RES_720, MARGIN, y, half, TOGGLE_H);
        add(hwnd, ID_RES_2K, MARGIN + half + GAP, y, half, TOGGLE_H);
    }
    y += TOGGLE_H + 8 + RES_HINT_H + 14;
    g_y_out_res = S(y);
    y += LABEL_H;
    const int horplus_w = 184;
    add(hwnd, ID_OUT_RES, MARGIN, y, WIN_W - 2 * MARGIN - GAP - horplus_w, TOGGLE_H);
    add(hwnd, ID_HORPLUS, WIN_W - MARGIN - horplus_w, y, horplus_w, TOGGLE_H);
    y += TOGGLE_H + 8 + OUT_RES_HINT_H + 14;
    g_y_display = S(y);
    y += LABEL_H;
    add(hwnd, ID_WINDOWED, MARGIN, y, half, TOGGLE_H);
    add(hwnd, ID_FULLSCREEN, MARGIN + half + GAP, y, half, TOGGLE_H);
    y += TOGGLE_H + 8 + DISPLAY_HINT_H + 14;
    if (g_lang_count > 1) {
        g_y_lang = S(y);
        y += LABEL_H;
        add(hwnd, ID_LANG, MARGIN, y, WIN_W - 2 * MARGIN, TOGGLE_H);
        y += TOGGLE_H + 8 + LANG_HINT_H + 14;
    }
    y += 2;
    add(hwnd, ID_FPS, MARGIN, y, half, SKIP_H);
    add(hwnd, ID_INTRO, MARGIN + half + GAP, y, half, SKIP_H);
    y += SKIP_H + 6;
    add(hwnd, ID_SKIP, MARGIN, y, WIN_W - 2 * MARGIN, SKIP_H);
    y += SKIP_H + 6;
    {
        const int hq_w = 136;
        add(hwnd, ID_FSR, MARGIN, y, WIN_W - 2 * MARGIN - GAP - hq_w, SKIP_H);
        add(hwnd, ID_HQ, WIN_W - MARGIN - hq_w, y, hq_w, SKIP_H);
    }
    y += SKIP_H + 4;
    g_y_fsr_hint = S(y);
    y += FSR_HINT_H + 6;
    g_y_update_info = S(y);
    y += 22 + 12;
    if (g_update_owner_kind == 1) {
        /* RecompLauncher owns updates: Saves / Logs / DLC on the left, Quit / Play on the right. */
        int bx = MARGIN;
        add(hwnd, ID_SAVES, bx, y, 82, BUTTON_H); bx += 82 + GAP;
        add(hwnd, ID_LOGS, bx, y, 82, BUTTON_H); bx += 82 + GAP;
        add(hwnd, ID_DLC, bx, y, 68, BUTTON_H);
        add(hwnd, ID_QUIT, WIN_W - MARGIN - 140 - GAP - 92, y, 92, BUTTON_H);
    } else {
        int bx = MARGIN;
        add(hwnd, ID_SAVES, bx, y, 54, BUTTON_H); bx += 54 + 8;
        add(hwnd, ID_LOGS, bx, y, 54, BUTTON_H); bx += 54 + 8;
        add(hwnd, ID_DLC, bx, y, 46, BUTTON_H); bx += 46 + 8;
        add(hwnd, ID_UPDATE, bx, y, 88, BUTTON_H);
        add(hwnd, ID_QUIT, WIN_W - MARGIN - 140 - GAP - 80, y, 80, BUTTON_H);
    }
    add(hwnd, ID_PLAY, WIN_W - MARGIN - 140, y, 140, BUTTON_H);
    return y + BUTTON_H + MARGIN;
}

/* DLC button on the settings screen: disables other controls while packages are imported. */
static void dlc_refresh(HWND hwnd) {
    for (int id = ID_RES_720; id < ID_LAST; id++) {
        if (id == ID_QUIT || id == IDCANCEL || (id >= ID_LOG_BACK && id <= ID_LOG_INFO)) continue;
        HWND c = GetDlgItem(hwnd, id);
        if (c) EnableWindow(c, !g_dlc_running);
    }
    update_refresh_ui(hwnd);
    InvalidateRect(hwnd, NULL, FALSE);
}

static void dlc_done(HWND hwnd, int ok, int cancelled) {
    wchar_t text[1600];
    g_dlc[0] = 0;
    g_dlc_running = 0;
    g_dlc_cancelled = 0;
    dlc_refresh(hwnd);
    SetWindowTextW(hwnd, L"Tokyo Jungle");
    if (cancelled) { SetFocus(GetDlgItem(hwnd, ID_PLAY)); return; }
    if (ok) {
        swprintf(text, 1600, L"%ls%ls", g_dlc_result[0] ? g_dlc_result : ui_str(S_BTN_DLC),
                 ui_str(S_DLC_ONCE));
        MessageBoxW(hwnd, text, ui_str(S_DLC_TITLE), MB_OK | MB_ICONINFORMATION);
    } else {
        swprintf(text, 1600, ui_str(S_FMT_DLC_FAIL_LOG),
                 g_dlc_error[0] ? g_dlc_error : ui_str(S_DLC_FAILED_FALLBACK));
        MessageBoxW(hwnd, text, ui_str(S_DLC_TITLE), MB_OK | MB_ICONWARNING);
    }
    SetFocus(GetDlgItem(hwnd, ID_PLAY));
}

static void dlc_start(HWND hwnd) {
    if (g_dlc_running || g_building || g_upd_checking || g_upd_wnd) return;
    if (!pick_path(hwnd, 3, g_dlc, sizeof g_dlc / sizeof g_dlc[0])) return;
    g_dlc_result[0] = g_dlc_error[0] = g_build_error[0] = 0;
    g_dlc_cancelled = 0;
    g_dlc_running = 1;
    if (build_start(hwnd)) {
        dlc_refresh(hwnd);
        SetWindowTextW(hwnd, ui_str(S_DLC_TITLE));
        return;
    }
    g_dlc_running = 0;
    dlc_refresh(hwnd);
    MessageBoxW(hwnd, g_build_error, ui_str(S_DLC_TITLE), MB_OK | MB_ICONWARNING);
}

static LRESULT CALLBACK settings_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        g_main_hwnd = hwnd;
        if (!g_upd_status[0]) update_idle_status();
        /* Size the window to the layout, centred on the screen. */
        const int client_h = layout(hwnd);
        create_log_controls(hwnd);
        RECT r = { 0, 0, S(WIN_W), S(client_h) };
        AdjustWindowRect(&r, (DWORD)GetWindowLongW(hwnd, GWL_STYLE), FALSE);
        const int w = r.right - r.left, h = r.bottom - r.top;
        SetWindowPos(hwnd, NULL, (GetSystemMetrics(SM_CXSCREEN) - w) / 2,
                     (GetSystemMetrics(SM_CYSCREEN) - h) / 2, w, h, SWP_NOZORDER);
        if (g_setup) {
            setup_refresh(hwnd);
            SetFocus(GetDlgItem(hwnd, can_build() ? ID_BUILD : ID_FOLDER));
        } else {
            refresh_choices(hwnd);
            dlc_refresh(hwnd);
            SetFocus(GetDlgItem(hwnd, ID_PLAY));
        }
        update_refresh_ui(hwnd);
        if (g_force_update_check) {
            g_force_update_check = 0;
            start_update_check(hwnd, 1);
        } else if (!g_auto_update_started && g_update_supported && g_version[0] &&
                   GetPrivateProfileIntW(L"launcher", L"check_updates", 1, g_ini)) {
            g_auto_update_started = 1;
            start_update_check(hwnd, 0);
        }
        return 0;
    }
    case WM_UPDATE_CHECKED:
        if (lp) handle_update_check_result(hwnd, (UpdateCheckResult*)lp);
        return 0;
    case WM_UPDATE_PROGRESS:
        handle_update_progress(hwnd, wp, lp);
        return 0;
    case WM_UPDATE_DONE:
        if (lp) handle_update_done(hwnd, (UpdateDoneResult*)lp);
        return 0;
    case WM_BUILD_PROGRESS: {
        wchar_t* text = (wchar_t*)lp;
        if (wp <= 1000) g_build_frac = wp / 1000.0;
        if (text && g_dlc_running) {
            const int failed = !wcsncmp(text, L"ERROR:", 6);
            const wchar_t* e = failed ? text + 6 : text;
            while (*e == L' ') e++;
            if (failed) {
                wcsncpy(g_dlc_error, e, 1023); g_dlc_error[1023] = 0;
            } else {
                wcsncpy(g_dlc_result, e, 1023); g_dlc_result[1023] = 0;
                SetWindowTextW(hwnd, e);
            }
            free(text);
            return 0;
        }
        if (text) {
            if (!wcsncmp(text, L"ERROR:", 6)) {
                const wchar_t* e = text + 6;
                while (*e == L' ') e++;
                swprintf(g_build_error, 512, ui_str(S_FMT_BUILD_ERR_PREFIX), e);
            } else {
                swprintf(g_build_step, 256, L"%ls", text);
            }
            free(text);
        }
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    case WM_BUILD_DONE:
        KillTimer(hwnd, 1);
        g_building = 0;
        if (g_build_job) { CloseHandle(g_build_job); g_build_job = NULL; }
        if (g_dlc_running) {
            const int was_cancelled = g_dlc_cancelled;
            dlc_done(hwnd, wp == 0, was_cancelled);
            return 0;
        }
        if (wp == 0) {             /* built: the settings screen comes next */
            g_build_ok = 1;
            DestroyWindow(hwnd);
            return 0;
        }
        g_build_failed = 1;
        if (!g_build_error[0])
            swprintf(g_build_error, 512, ui_str(S_FMT_BUILD_ERR_CODE),
                     (unsigned long)wp);
        setup_refresh(hwnd);
        return 0;
    case WM_TIMER:
        if (wp == ID_TIMER_LOG) log_tick(hwnd);
        else InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_SIZE:
        if (g_log_view) log_layout(hwnd);
        return 0;
    case WM_CTLCOLOREDIT:
        SetTextColor((HDC)wp, C_TEXT);
        SetBkColor((HDC)wp, RGB(0x1B, 0x1E, 0x24));
        return (LRESULT)g_log_edit_brush;
    case WM_CTLCOLORSTATIC:
        SetTextColor((HDC)wp, C_DIM);
        SetBkColor((HDC)wp, C_BG);
        SetBkMode((HDC)wp, OPAQUE);
        return (LRESULT)g_bg;   /* opaque background: never let stale pixels show through */
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        paint(hwnd, dc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DRAWITEM:
        draw_button((const DRAWITEMSTRUCT*)lp);
        return TRUE;
    case WM_COMMAND: {
        if (g_upd_wnd) return 0;   /* modal update progress window owns input */
        const int id = LOWORD(wp);
        if (g_log_view) {
            switch (id) {
            case ID_LOG_BACK:
            case ID_QUIT:
            case IDCANCEL:          /* Esc returns to the settings/setup screen, not quit */
                log_view_leave(hwnd);
                return 0;
            case ID_LOG_TAB_BUILD:
            case ID_LOG_TAB_STDOUT:
            case ID_LOG_TAB_STDERR:
            case ID_LOG_TAB_DLC:
                if (g_log_source != id - ID_LOG_TAB_BUILD) {
                    g_log_source = id - ID_LOG_TAB_BUILD;
                    log_view_load_fresh(hwnd);
                    for (int t = ID_LOG_TAB_BUILD; t <= ID_LOG_TAB_DLC; t++)
                        InvalidateRect(GetDlgItem(hwnd, t), NULL, FALSE);
                }
                return 0;
            case ID_LOG_LATEST: {
                g_log_follow = 1;
                int end = GetWindowTextLengthW(g_log_edit);
                SendMessageW(g_log_edit, EM_SETSEL, end, end);
                SendMessageW(g_log_edit, EM_SCROLLCARET, 0, 0);
                return 0;
            }
            case ID_LOG_FOLDER: {
                wchar_t dir[MAXP];
                if ((g_log_source == 0 || g_log_source == 3) && !g_data_mode) wcscpy(dir, g_base);
                else join(dir, data_dir(), L"logs");
                open_folder(dir);
                return 0;
            }
            default: return 0;      /* ignore Edit notifications and hidden buttons (incl. Enter) */
            }
        }
        if (g_dlc_running && id != ID_QUIT && id != IDCANCEL) return 0;
        switch (id) {
        case ID_RES_720:    g_settings.scale = 1; break;
        case ID_RES_2K:     g_settings.scale = 2; break;
        case ID_RES_4K:     g_settings.scale = 3; g_settings.fullscreen = 1; break;
        case ID_WINDOWED:   /* 3x internal needs full screen only when output size matches internal */
            g_settings.fullscreen = 0;
            if (g_settings.scale == 3 && !_wcsicmp(g_settings.out_res, L"internal")) g_settings.scale = 2;
            break;
        case ID_FULLSCREEN: g_settings.fullscreen = 1; break;
        case ID_LANG: {
            /* A click on the left half steps back; Space and the right half step forward. */
            RECT r;
            POINT p;
            HWND b = (HWND)lp;
            GetClientRect(b, &r);
            GetCursorPos(&p);
            ScreenToClient(b, &p);
            step_language(PtInRect(&r, p) && p.x < r.right / 2 ? -1 : 1);
            break;
        }
        case ID_SKIP:       g_settings.skip = !g_settings.skip; break;
        case ID_OUT_RES: {
            RECT r;
            POINT p;
            HWND b = (HWND)lp;
            GetClientRect(b, &r);
            GetCursorPos(&p);
            ScreenToClient(b, &p);
            step_out_res(PtInRect(&r, p) && p.x < r.right / 2 ? -1 : 1);
            break;
        }
        case ID_HORPLUS:    g_settings.horplus = !g_settings.horplus; break;
        case ID_FSR:
            /* Memory-only preset: nothing touches launcher.ini until save_settings() runs
             * (Play / OK), so Esc / Quit never leaves half-applied edits on disk. */
            g_settings.fsr = !g_settings.fsr;
            if (g_settings.fsr) {
                wcscpy(g_settings.out_res, L"monitor");
                g_settings.fullscreen = 1;
                g_settings.smooth_val = 3;      /* FSR 1 filter, written on save */
                g_settings.smooth_dirty = 1;
            } else {
                /* Only undo the preset target; keep the user's current filter and window mode. */
                wcscpy(g_settings.out_res, L"internal");
                g_settings.smooth_dirty = 0;
            }
            break;
        case ID_HQ:
            show_hq_dialog(hwnd);
            return 0;
        case ID_FPS:        g_settings.show_fps = !g_settings.show_fps; break;
        case ID_INTRO:      g_settings.skip_intro = !g_settings.skip_intro; break;
        case ID_SAVES:      open_folder(g_saves); break;
        case ID_LOGS:       log_view_enter(hwnd, 1); break;
        case ID_DLC:        dlc_start(hwnd); return 0;
        case ID_FOLDER: {
            if (g_building) return 0;
            HWND btn = GetDlgItem(hwnd, ID_FOLDER);
            RECT rc;
            GetWindowRect(btn, &rc);
            HMENU menu = CreatePopupMenu();
            AppendMenuW(menu, MF_STRING, 1, ui_str(S_MENU_PICK_ISO));
            AppendMenuW(menu, MF_STRING, 2, ui_str(S_MENU_PICK_FOLDER));
            const int choice = menu
                ? TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTBUTTON,
                                 rc.left, rc.bottom, 0, hwnd, NULL)
                : 0;
            if (menu) DestroyMenu(menu);
            wchar_t path[MAXP];
            if ((choice == 1 && pick_path(hwnd, 2, path, MAXP)) ||
                (choice == 2 && pick_path(hwnd, 1, path, MAXP))) {
                wcsncpy(g_game, path, MAXP - 1);
                g_game[MAXP - 1] = 0;
                strip_trailing_slashes(g_game);
                normalize_game_dir(g_game);
                join(g_art, g_game, L"PIC1.PNG");     /* the banner follows the folder */
                if (g_banner) DeleteObject(g_banner);
                g_banner = is_iso_file(g_game) ? NULL : load_banner(g_art, S(WIN_W), S(BANNER_H));
                g_build_failed = 0;
                setup_refresh(hwnd);
            }
            return 0;
        }
        case ID_RAP: {
            wchar_t path[MAXP], dst[MAXP], dir[MAXP];
            if (!g_building && g_release && pick_path(hwnd, 0, path, MAXP)) {
                const wchar_t* name = wcsrchr(path, L'\\');
                wcsncpy(dir, g_game, MAXP - 1);
                dir[MAXP - 1] = 0;
                if (is_iso_file(dir)) {   /* next to the image, not "game.iso\x.rap" */
                    wchar_t* slash = wcsrchr(dir, L'\\');
                    if (slash) *slash = 0;
                }
                swprintf(dst, MAXP, L"%ls\\%ls", dir, name ? name + 1 : path);
                if (_wcsicmp(path, dst) && !CopyFileW(path, dst, FALSE))
                    fail(ui_str(S_ERR_COPY_RAP), dst);
                setup_refresh(hwnd);
            }
            return 0;
        }
        case ID_BUILD:
            if (!g_building && can_build()) build_start(hwnd);
            setup_refresh(hwnd);
            return 0;
        case ID_BUILDLOG:   log_view_enter(hwnd, 0); return 0;
        case ID_UPDATE:
            if (g_building || g_upd_checking) return 0;
            if (g_upd_available) prompt_and_start_update(hwnd);
            else start_update_check(hwnd, 1);
            return 0;
        case IDOK:                 /* Enter: Build on the setup screen, else Play */
            if (g_building) return 0;
            if (g_setup) {
                SendMessageW(hwnd, WM_COMMAND, ID_BUILD, 0);
                return 0;
            }
            g_play = 1;
            DestroyWindow(hwnd);
            return 0;
        case ID_PLAY:
            if (g_building) return 0;
            g_play = 1;
            DestroyWindow(hwnd);
            return 0;
        case ID_QUIT:
        case IDCANCEL:
            if (stop_build_ok(hwnd)) DestroyWindow(hwnd);
            return 0;
        }
        if (id >= ID_RES_720 && id <= ID_OUT_RES) refresh_choices(hwnd);
        return 0;
    }
    case WM_CLOSE:
        if (g_upd_wnd) return 0;
        if (stop_build_ok(hwnd)) DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, ID_TIMER_LOG);
        if (g_main_hwnd == hwnd) g_main_hwnd = NULL;
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

/* Returns 1 to start the game, 0 if the player chose Quit. */
static int show_settings(HINSTANCE inst) {
    HDC screen = GetDC(NULL);
    g_dpi = GetDeviceCaps(screen, LOGPIXELSY);
    ReleaseDC(NULL, screen);
    g_f_title = font(44, FW_BLACK, L"Segoe UI Black");
    if (g_ui_zh) {
        const wchar_t* yh = L"Microsoft YaHei UI";
        g_f_sub = font(15, FW_NORMAL, yh);
        g_f_label = font(13, FW_NORMAL, yh);
        g_f_button = font(14, FW_NORMAL, yh);
        g_f_play = font(16, FW_BOLD, yh);
        g_f_hint = font(13, FW_NORMAL, yh);
    } else {
        g_f_sub = font(16, FW_NORMAL, L"Segoe UI");
        g_f_label = font(12, FW_SEMIBOLD, L"Segoe UI Semibold");
        g_f_button = font(15, FW_SEMIBOLD, L"Segoe UI Semibold");
        g_f_play = font(17, FW_BOLD, L"Segoe UI");
        g_f_hint = font(13, FW_NORMAL, L"Segoe UI");
    }
    g_f_arrow = font(26, FW_BOLD, L"Segoe UI");
    g_bg = CreateSolidBrush(C_BG);
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    g_banner = load_banner(g_art, S(WIN_W), S(BANNER_H));

    WNDCLASSEXW wc = { sizeof wc };
    wc.lpfnWndProc = settings_proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = g_bg;
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));   /* launcher.rc */
    wc.hIconSm = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                   GetSystemMetrics(SM_CYSMICON), 0);
    if (!wc.hIcon) wc.hIcon = LoadIconW(NULL, IDI_APPLICATION);
    wc.lpszClassName = L"TokyoJungleLauncher";
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowW(wc.lpszClassName, L"Tokyo Jungle",
                              WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN,
                              CW_USEDEFAULT, CW_USEDEFAULT, S(WIN_W), S(400), NULL, NULL, inst, NULL);
    /* Dark title bar (attribute 20 on Windows 10 20H1+ and 11, 19 before). */
    BOOL dark = TRUE;
    if (FAILED(DwmSetWindowAttribute(hwnd, 20, &dark, sizeof dark)))
        DwmSetWindowAttribute(hwnd, 19, &dark, sizeof dark);
    ShowWindow(hwnd, SW_SHOW);
    SetForegroundWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        /* Tab, Space, Enter = Play, Esc = Quit (leave modal update dialog's keys alone). */
        if (g_upd_wnd || !IsDialogMessageW(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    HFONT fonts[] = { g_f_title, g_f_sub, g_f_label, g_f_button, g_f_play, g_f_hint, g_f_arrow };
    for (size_t i = 0; i < sizeof fonts / sizeof fonts[0]; i++) DeleteObject(fonts[i]);
    if (g_banner) { DeleteObject(g_banner); g_banner = NULL; }
    if (g_log_font) { DeleteObject(g_log_font); g_log_font = NULL; }
    if (g_log_edit_brush) { DeleteObject(g_log_edit_brush); g_log_edit_brush = NULL; }
    g_log_edit = NULL;
    g_log_view = 0;
    g_hot = NULL;
    return g_setup ? g_build_ok : g_play;
}

/* ---- RecompLauncher setup step (--prepare) --------------------------------- */

/* Runs the build on the game folder, without a window. Its output (with
 * tj_build_all.ps1's "progress" lines) goes to our stdout, which RecompLauncher
 * reads. Returns the build's exit code. */
/* Whether two small files (PARAM.SFO) have the same bytes. */
static int same_file(const wchar_t* a, const wchar_t* b) {
    static char da[65536], db[65536];
    DWORD na = 0, nb = 0;
    HANDLE fa = CreateFileW(a, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (fa == INVALID_HANDLE_VALUE) return 0;
    HANDLE fb = CreateFileW(b, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (fb == INVALID_HANDLE_VALUE) { CloseHandle(fa); return 0; }
    const BOOL ok = ReadFile(fa, da, sizeof da, &na, NULL) && ReadFile(fb, db, sizeof db, &nb, NULL);
    CloseHandle(fa);
    CloseHandle(fb);
    return ok && na == nb && na < sizeof da && !memcmp(da, db, na);
}

/* Whether --prepare has nothing to do: engine\ is complete (with the decrypted tj.edat a
 * RecompLauncher build leaves there), built from this launcher's commit and (with a game
 * folder) from that folder's release. Only for a launcher that knows its commit (the
 * release's). */
static int already_built(const wchar_t* game);

/* After a build from an .iso, launcher.ini's game= points at the extracted folder.
 * Checks the .iso extension only (not file existence): a player who deleted the
 * disc image after building can still start (and RecompLauncher keeps_copy can
 * rebuild) from the extracted copy kept next to the launcher. */
static int extracted_for_iso_built(const wchar_t* iso, wchar_t* out_dir) {
    wchar_t iniGame[MAXP], cand[MAXP];
    if (!path_is_iso_name(iso)) return 0;
    read_saved_game_path(L"", iniGame, MAXP);
    if (!iniGame[0]) return 0;
    strip_trailing_slashes(iniGame);
    if (is_absolute(iniGame)) wcscpy(cand, iniGame);
    else join(cand, data_dir(), iniGame);
    normalize_game_dir(cand);
    if (!already_built(cand)) return 0;
    if (out_dir) wcscpy(out_dir, cand);
    return 1;
}

static int already_built(const wchar_t* game) {
    if (!g_commit[0] || g_rebuild) return 0;
    wchar_t engine[MAXP], p[MAXP], q[MAXP];
    join(engine, data_dir(), L"engine");
    const wchar_t* need[] = { L"tokyojungle.exe", L"input\\EBOOT.ELF", L"input\\PARAM.SFO" };
    for (size_t i = 0; i < sizeof need / sizeof need[0]; i++) {
        join(p, engine, need[i]);
        if (!exists(p)) return 0;
    }
    join(p, engine, L"input\\PARAM.SFO");
    if (needs_edat(sfo_release_id(p))) {
        join(p, engine, L"tj.edat");
        if (!exists(p)) return 0;
    }
    if (!engine_current(engine)) return 0;
    if (!game || !game[0]) return 1;
    if (extracted_for_iso_built(game, NULL)) return 1;
    join(p, game, L"PARAM.SFO");
    join(q, engine, L"input\\PARAM.SFO");
    return same_file(p, q);                  /* else another release, or another copy of the game */
}

static int prepare(const wchar_t* game) {
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    HANDLE err = GetStdHandle(STD_ERROR_HANDLE);
    wchar_t g[MAXP] = L"";
    if (game) {
        wcsncpy(g, game, MAXP - 1);
        g[MAXP - 1] = 0;
        strip_trailing_slashes(g);  /* "C:\x\" would end the quoted argument early */
        normalize_game_dir(g);
    }
    if (already_built(g)) {
        static const char msg[] = "progress 1 Already built\n";
        DWORD n;
        if (out && out != INVALID_HANDLE_VALUE) WriteFile(out, msg, sizeof msg - 1, &n, NULL);
        return 0;
    }
    wchar_t cmd[4 * MAXP];
    if (!build_command(cmd, 4 * MAXP, g)) {
        static const char msg[] = "progress 0 ERROR: could not write .build\\setup.ps1 next to TokyoJungle.exe\n";
        DWORD n;
        if (out && out != INVALID_HANDLE_VALUE) WriteFile(out, msg, sizeof msg - 1, &n, NULL);
        return 2;
    }

    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
    HANDLE in = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                            OPEN_EXISTING, 0, NULL);
    if (out && out != INVALID_HANDLE_VALUE) SetHandleInformation(out, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
    if (err && err != INVALID_HANDLE_VALUE) SetHandleInformation(err, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
    STARTUPINFOW si = { sizeof si };
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = in;
    si.hStdOutput = out;
    si.hStdError = (err && err != INVALID_HANDLE_VALUE) ? err : out;

    PROCESS_INFORMATION pi;
    if (!CreateProcessW(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, g_base, &si, &pi))
        return 4;   /* keep out of 3/5/9: RecompLauncher treats those as crash codes */
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (in != INVALID_HANDLE_VALUE) CloseHandle(in);
    return (int)code;
}

/* VBlank source policy when render scale > 1 ([video] vblank_source in launcher.ini):
 * "qpc" keeps the free-running rational 60 Hz QPC cadence; "display" locks emulated
 * vblanks to IDXGIOutput::WaitForVBlank and enables TJ_PRESENT_PHASE=1. "auto"
 * (default) uses QPC on 60 Hz (and non-multiple-of-60, e.g. 144 Hz) outputs, where
 * borderless DWM composition made WaitForVBlank-driven ticks jitter and trip the
 * 50 ms fallback watchdog, and display-locked vblanks only on 60-multiple 120 Hz+
 * outputs (divisor >= 2) where TJ_PRESENT_PHASE=1 aligns Present to the divisor. */
static int vblank_use_display_source(const wchar_t* setting, unsigned display_hz) {
    if (setting && _wcsicmp(setting, L"display") == 0) return 1;
    if (setting && _wcsicmp(setting, L"qpc") == 0) return 0;
    return display_hz >= 120 && display_hz % 60 == 0;
}

static unsigned primary_display_refresh_hz(void) {
    DEVMODEW dm;
    memset(&dm, 0, sizeof(dm));
    dm.dmSize = sizeof(dm);
    if (!EnumDisplaySettingsW(NULL, ENUM_CURRENT_SETTINGS, &dm)) return 0;
    return dm.dmDisplayFrequency;
}

static void apply_render_scale_vblank_env(unsigned display_hz) {
    if (g_settings.scale > 1) {
        wchar_t vbs[32];
        SetEnvironmentVariableW(L"TJ_RENDER_SCALE", g_settings.scale == 3 ? L"3" : L"2");
        GetPrivateProfileStringW(L"video", L"vblank_source", L"auto", vbs, 32, g_ini);
        if (vblank_use_display_source(vbs, display_hz)) {
            SetEnvironmentVariableW(L"TJ_VBLANK_SOURCE", L"display");
            SetEnvironmentVariableW(L"TJ_PRESENT_PHASE", L"1");
        } else {
            SetEnvironmentVariableW(L"TJ_VBLANK_SOURCE", NULL);
            SetEnvironmentVariableW(L"TJ_PRESENT_PHASE", NULL);
        }
    }
}

/* ---- game start ------------------------------------------------------------ */

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmdline, int show) {
    (void)prev; (void)show; (void)cmdline;
    SetProcessDPIAware();  /* sharp text; the window scales itself by the DPI */

    wchar_t self[MAXP];
    GetModuleFileNameW(NULL, self, MAXP);
    wcscpy(g_base, self);
    wchar_t* slash = wcsrchr(g_base, L'\\');
    if (slash) *slash = 0;
    const wchar_t* selfname = slash ? slash + 1 : self;
    init_data_paths();
    init_ui_language();
    load_settings();
    g_4k_ok = monitor_fits_4k();
    /* Moved to a smaller monitor: only clamp 3x when no decoupled output target
     * downsamples it (with output_res set, internal 4K -> smaller output works). */
    if (g_settings.scale == 3 && !g_4k_ok && !_wcsicmp(g_settings.out_res, L"internal"))
        g_settings.scale = 2;

    /* Arguments one by one, so a --game path can't be read as an option. */
    int arg_play = 0, arg_2k = 0, arg_4k = 0, arg_full = 0, arg_prepare = 0;
    const wchar_t* arg_game = NULL;
    for (int i = 1; i < __argc; i++) {
        const wchar_t* a = __wargv[i];
        if (!_wcsicmp(a, L"--game") && i + 1 < __argc) arg_game = __wargv[++i];
        else if (!_wcsnicmp(a, L"--game=", 7)) arg_game = a + 7;
        else if (!_wcsnicmp(a, L"--rap=", 6)) g_arg_rap = a + 6;
        else if (!_wcsicmp(a, L"--prepare")) arg_prepare = 1;
        else if (!_wcsicmp(a, L"--allow-rpcs3-download")) g_allow_rpcs3_dl = 1;
        else if (!_wcsicmp(a, L"--check-update")) g_force_update_check = 1;
        else if (!_wcsicmp(a, L"--rebuild")) g_rebuild = 1;
        else if (wcsstr(a, L"-play")) arg_play = 1;
        else if (wcsstr(a, L"-2k") || wcsstr(a, L"-2K")) arg_2k = 1;
        else if (wcsstr(a, L"-4k") || wcsstr(a, L"-4K")) arg_4k = g_4k_ok;
        else if (wcsstr(a, L"-fullscreen")) arg_full = 1;
    }
    g_arg_game_opt = arg_game;
    if (wcsstr(selfname, L"2K") || wcsstr(selfname, L"2k")) arg_2k = 1;
    if (arg_prepare) return prepare(arg_game);   /* RecompLauncher owns --prepare: zero update work */

    init_version_info();
    update_idle_status();
    /* Remove staging/backup folders left behind by an earlier self-update (standalone only). */
    if (g_update_owner_kind == 0) {
        HANDLE ct = CreateThread(NULL, 0, cleanup_stale_updates, NULL, 0, NULL);
        if (ct) CloseHandle(ct);
    }
    /* RecompLauncher's big-picture (TV, controller) mode: no window to click through, full screen. */
    wchar_t rl_mode[32];
    if (GetEnvironmentVariableW(L"RECOMPLAUNCHER_MODE", rl_mode, 32) && !_wcsicmp(rl_mode, L"bigpicture"))
        arg_full = 1;
    const int shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;

    /* A rebuild while this launcher ran left its old copy here. */
    wchar_t engine[MAXP], exe[MAXP], tmp[MAXP], game[MAXP];
    join(tmp, g_base, L"TokyoJungle.exe.old");
    DeleteFileW(tmp);

    /* The recompiled game and its game folder. When the game isn't built yet, comes from
     * another version of the code (a new release) or its folder moved, the setup screen asks
     * for the folder and runs the build. */
    for (int attempt = 0; ; attempt++) {
        const wchar_t* engine_dirs[] = { L"engine", L"build\\tokyojungle" };
        const wchar_t* exe_names[]   = { L"tokyojungle.exe", L"build-clang\\tokyojungle.exe" };
        int built = 0;
        for (int i = 0; i < 2 && !built; i++) {
            join(engine, data_dir(), engine_dirs[i]);
            for (int j = 0; j < 2 && !built; j++) {
                join(exe, engine, exe_names[j]);
                if (exists(exe)) built = 1;
            }
        }
        join(tmp, engine, L"input\\EBOOT.ELF");
        if (!exists(tmp)) built = 0;
        join(tmp, engine, L"input\\PARAM.SFO");
        if (!exists(tmp)) built = 0;
        if (built && !attempt && (g_rebuild || !engine_current(engine))) {
            built = 0;
            g_update = !g_rebuild;
        }

        /* Game folder: --game, else [paths] game= in local-paths.ini / launcher.ini
         * (relative to data_dir() or full path), NPUA80523 by default. */
        wchar_t game_dir[MAXP];
        if (arg_game) {
            wcsncpy(game_dir, arg_game, MAXP - 1);
            game_dir[MAXP - 1] = 0;
        } else {
            read_saved_game_path(L"NPUA80523", game_dir, MAXP);
        }
        strip_trailing_slashes(game_dir);
        if (is_absolute(game_dir)) wcscpy(game, game_dir);
        else join(game, data_dir(), game_dir);
        if (extracted_for_iso_built(game, tmp)) wcscpy(game, tmp);
        normalize_game_dir(game);
        join(tmp, game, L"USRDIR");
        int game_ok = exists(tmp);
        if (built && game_ok) break;
        if (attempt)   /* the build finished, yet something is still missing */
            return fail(ui_str(built ? S_MISSING_FOLDER : S_NOT_BUILT),
                        built ? game : data_dir());
        /* Under RecompLauncher with -play, never open our own launcher window: exit with 1
         * so RecompLauncher prompts the player to run Set Up or open Logs. */
        if (is_recomp_env() && arg_play) return 1;
        /* Pre-fill the setup screen from a nearby folder or .iso when nothing valid is chosen. */
        if (!game_ok && !arg_game && auto_find_game_input(game)) {
            normalize_game_dir(game);
            join(tmp, game, L"USRDIR");
            game_ok = exists(tmp);
        }
        const int game_is_iso = is_iso_file(game) && game_release(game) != NULL;
        g_setup = 1;
        wcscpy(g_game, (game_ok || game_is_iso) ? game : L"");
        join(g_art, g_game, L"PIC1.PNG");
        if (!show_settings(inst)) return 0;   /* quit, or the build failed and the player left */
        g_setup = 0;
    }

    wchar_t cache[MAXP], controls[MAXP], out_log[MAXP], err_log[MAXP], tex_dir[MAXP];
    if (g_data_mode) {
        join(g_saves, g_data, L"savedata");
        join(cache, g_data, L"cache\\shader-cache");
        join(controls, g_data, L"controls.ini");
        join(g_logs, g_data, L"logs");
        join(tex_dir, g_data, L"textures");
    } else {
        join(g_saves, engine, L"savedata");
        join(cache, engine, L"shader-cache");
        join(controls, engine, L"controls.ini");
        join(g_logs, g_base, L"logs");
        join(tex_dir, engine, L"textures");
    }
    join(g_art, game, L"PIC1.PNG");
    find_languages(game);

    /* Shift overrides -play (RecompLauncher's start.args): the settings window is where the DLC
     * button lives. Without Shift, -play keeps its Full Support straight-to-game behaviour. */
    if (g_force_update_check ||
        (!arg_2k && !arg_4k && !arg_full && (!arg_play || shift) && (!g_settings.skip || shift))) {
        if (!show_settings(inst)) return 0;   /* includes exit after self-update restart */
        save_settings();
    }
    if (arg_2k) g_settings.scale = 2;
    if (arg_4k) g_settings.scale = 3;
    if (arg_full || (g_settings.scale == 3 && !_wcsicmp(g_settings.out_res, L"internal")))
        g_settings.fullscreen = 1;

    make_dirs_w(g_saves);
    make_dirs_w(cache);
    make_dirs_w(g_logs);
    join(out_log, g_logs, L"stdout.log");
    join(err_log, g_logs, L"stderr.log");

    /* PS3 trophies live under savedata\trophies so they are covered by
     * recomplauncher.json's saves entry (cloud saves / backups). */
    wchar_t trophy_dir[MAXP];
    join(trophy_dir, g_saves, L"trophies");
    make_dirs_w(trophy_dir);

    /* Same environment as launch_tokyojungle.ps1 -Run -Recommended. */
    SetEnvironmentVariableW(L"PS3_VFS_ROOT", game);
    SetEnvironmentVariableW(L"PS3_HDD_GAME_ROOT", game);
    SetEnvironmentVariableW(L"PS3_VFS_READONLY", L"1");
    SetEnvironmentVariableW(L"PS3_TITLE", L"Tokyo Jungle");
    SetEnvironmentVariableW(L"PS3_SAVEDATA_ROOT", g_saves);
    SetEnvironmentVariableW(L"TJ_TROPHY_DIR", trophy_dir);
    SetEnvironmentVariableW(L"TJ_SHADER_CACHE_DIR", cache);
    SetEnvironmentVariableW(L"TJ_CONTROLS_FILE", controls);
    SetEnvironmentVariableW(L"TJ_TEX_DIR", tex_dir);
    SetEnvironmentVariableW(L"TJ_STDOUT_FILE", out_log);
    SetEnvironmentVariableW(L"TJ_STDERR_FILE", err_log);
    /* A RecompLauncher build leaves the decrypted tj.edat in engine\ instead of the
     * player's game folder (tj-edat-file.patch reads it from there). */
    wchar_t edat[MAXP];
    join(edat, engine, L"tj.edat");
    SetEnvironmentVariableW(L"TJ_EDAT_FILE", exists(edat) ? edat : NULL);
    /* Decrypted DLC added with the launcher's DLC button (<DataRoot>\engine\dlc); tj-edat-file.patch
     * looks here first and falls back to the game folder for DLC files not imported here. */
    {
        wchar_t dlc_dir[MAXP];
        join(dlc_dir, engine, L"dlc");
        SetEnvironmentVariableW(L"TJ_DLC_DIR", dlc_dir);
    }
    {
        wchar_t eb[8];
        GetPrivateProfileStringW(L"game", L"enter_button", L"0", eb, 8, g_ini);
        if (eb[0] == L'0' || eb[0] == L'1') {
            wchar_t enter_v[8] = { eb[0], L'\0' };
            SetEnvironmentVariableW(L"TJ_ENTER_BUTTON_ASSIGN", enter_v);
        }
    }

    static const wchar_t* recommended[][2] = {
        { L"TJ_AUDIO_BUFFER_MS", L"60" },       { L"TJ_AUDIO_MMCSS", L"1" },
        { L"TJ_BLIT_CLIP_ABSOLUTE", L"1" },     { L"TJ_BLIT_SNAPSHOT_POOL", L"1" },
        { L"TJ_DISABLE_MLAA", L"1" },           { L"TJ_EDGE_NOWAIT", L"1" },
        { L"TJ_FIFO_KICK_WAIT", L"1" },         { L"TJ_FLIP30_LIMIT", L"9" },
        { L"TJ_FLIP_PROMOTE", L"1" },           { L"TJ_FPS_TRACE", L"1" },
        { L"TJ_GCM_INTERRUPT_WORKER", L"1" },   { L"TJ_GPU_COMPLETION_REUSE", L"1" },
        { L"TJ_HIGH_QOS", L"1" },               { L"TJ_LABEL_EARLY_MEMO", L"1" },
        { L"TJ_LOOKUP_FASTPATH", L"1" },        { L"TJ_PREFIX_OVERLAP", L"1" },
        { L"TJ_PREFIX_OWNERSHIP", L"1" },       { L"TJ_PREFIX_QUEUED_PAIR", L"1" },
        { L"TJ_PREFIX_QUEUE_AHEAD", L"1" },     { L"TJ_PREFIX_REPLAY_PREPARE", L"1" },
        { L"TJ_SHADER_PREFETCH", L"1" },        { L"TJ_SNAPSHOT_LATE_PROOF", L"1" },
        { L"TJ_SPU_CTX_REUSE", L"1" },          { L"TJ_TEXTURE_LABEL_BATCH", L"1" },
        { L"TJ_TEXTURE_LABEL_CAP", L"32" },     { L"TJ_TEXTURE_LABEL_EARLY", L"3" },
        { L"TJ_TEXTURE_SNAPSHOT_HINT_RETARGET", L"1" },
        { L"TJ_TEXTURE_SNAPSHOT_RETAIN", L"1" },{ L"TJ_TEXTURE_WRITE_WATCH", L"1" },
        { L"TJ_VERTEX_PARALLEL", L"8" },        { L"TJ_VERTEX_PLAN", L"1" },
        { L"TJ_VP_UCODE_HASH_REUSE", L"1" },
    };
    for (size_t i = 0; i < sizeof recommended / sizeof recommended[0]; i++)
        SetEnvironmentVariableW(recommended[i][0], recommended[i][1]);

    apply_render_scale_vblank_env(primary_display_refresh_hz());
    if (g_settings.fullscreen)
        SetEnvironmentVariableW(L"TJ_WINDOW_MODE", L"borderless");
    /* Post-render resampling channel target output size (tj-fsr1 / tj-output-resample patches).
     * Works in both borderless and windowed modes; "internal" keeps legacy out == internal. */
    const wchar_t* ores = g_settings.out_res;
    if (g_settings.fsr && !_wcsicmp(ores, L"internal")) ores = L"monitor";
    SetEnvironmentVariableW(L"TJ_OUTPUT_RES", ores);
    SetEnvironmentVariableW(L"TJ_OUTPUT_MONITOR", !_wcsicmp(ores, L"monitor") ? L"1" : L"0");
    unsigned out_w = 0, out_h = 0;
    if (parse_out_res_wh(ores, &out_w, &out_h)) {
        wchar_t ws[16], hs[16];
        swprintf(ws, 16, L"%u", out_w);
        swprintf(hs, 16, L"%u", out_h);
        SetEnvironmentVariableW(L"TJ_OUTPUT_WIDTH", ws);
        SetEnvironmentVariableW(L"TJ_OUTPUT_HEIGHT", hs);
    } else {
        SetEnvironmentVariableW(L"TJ_OUTPUT_WIDTH", NULL);
        SetEnvironmentVariableW(L"TJ_OUTPUT_HEIGHT", NULL);
    }
    /* The FPS counter's start value; the game's Options page (F1) saves changes to this file. */
    SetEnvironmentVariableW(L"TJ_SHOW_FPS", g_settings.show_fps ? L"1" : L"0");
    SetEnvironmentVariableW(L"TJ_OPTIONS_FILE", g_ini);
    if (g_settings.language >= 0) {  /* read by the game's cellSysutilGetSystemParamInt */
        wchar_t v[8];
        swprintf(v, 8, L"%d", g_settings.language);
        SetEnvironmentVariableW(L"TJ_SYSTEM_LANGUAGE", v);
    }

    /* Start the game with the engine folder as working directory and wait.
     * The game exe is console-subsystem: CREATE_NO_WINDOW keeps Windows from
     * allocating a black console next to the game window. stdout/stderr still
     * go to logs\stdout.log / logs\stderr.log via TJ_STDOUT_FILE/TJ_STDERR_FILE,
     * and running tokyojungle.exe directly from a terminal is unchanged. */
    wchar_t cmd[MAXP + 4];
    swprintf(cmd, MAXP + 4, L"\"%ls\"", exe);
    STARTUPINFOW si = { sizeof si };
    PROCESS_INFORMATION pi;
    if (!CreateProcessW(exe, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, engine, &si, &pi))
        return fail(ui_str(S_ERR_START_GAME), exe);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    /* A crash ends the game with an NTSTATUS error code (0xC0000005 access
     * violation, 0xC0000409 fail-fast, 0xC00000FD stack overflow...). Under
     * RecompLauncher, return immediately so the launcher collects logs, backs
     * up saves and shows its own crash report without blocking Big Picture. */
    if (!is_recomp_env() && (code >= 0xC0000000u || code == 0x80000003u)) {
        wchar_t text[MAXP + 768];
        swprintf(text, MAXP + 768, ui_str(S_CRASH_MSG), (unsigned long)code, g_logs);
        if (MessageBoxW(NULL, text, L"Tokyo Jungle", MB_YESNO | MB_ICONERROR) == IDYES)
            open_folder(g_logs);
    }
    return (int)code;
}
