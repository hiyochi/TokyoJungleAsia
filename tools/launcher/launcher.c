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
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define MAXP 1024

enum { ID_RES_720 = 101, ID_RES_2K, ID_RES_4K, ID_WINDOWED, ID_FULLSCREEN, ID_LANG, ID_FPS,
       ID_INTRO, ID_SKIP, ID_SAVES, ID_LOGS, ID_QUIT, ID_PLAY,
       ID_FOLDER, ID_RAP, ID_BUILD, ID_BUILDLOG,   /* the setup screen */
       /* built-in live log view (replaces opening build.log in an external editor) */
       ID_LOG_BACK, ID_LOG_TAB_BUILD, ID_LOG_TAB_STDOUT, ID_LOG_TAB_STDERR,
       ID_LOG_LATEST, ID_LOG_FOLDER, ID_LOG_EDIT, ID_LOG_INFO,
       ID_LAST };
#define ID_TIMER_LOG 2

typedef struct {
    int scale;       /* 1: 1280x720, 2: 2560x1440, 3: 3840x2160 (full screen on a 4K monitor) */
    int fullscreen;  /* 0: window, 1: borderless full screen */
    int skip;        /* 1: start directly next time */
    int show_fps;    /* 1: FPS counter in the game ([game] show_fps; F1 in game saves it too) */
    int skip_intro;  /* 1: no logos before the title ([game] skip_intro; F1 in game saves it too) */
    int language;    /* PS3 system language (CELL_SYSUTIL_LANG_*), -1: not chosen yet */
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
static wchar_t g_ini[MAXP];
static wchar_t g_saves[MAXP];
static wchar_t g_logs[MAXP];
static wchar_t g_art[MAXP];   /* the game's PIC1.PNG */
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
#define WM_BUILD_PROGRESS (WM_APP + 1)  /* wp: fraction x 1000, lp: malloc'd wide text */
#define WM_BUILD_DONE     (WM_APP + 2)  /* wp: the build's exit code */

/* Built-in live log view state (shared by draw_button, settings_proc and log helpers). */
static int g_log_view;               /* 1: log view controls are shown */
static int g_log_source;             /* 0: build.log, 1: logs\stdout.log, 2: logs\stderr.log */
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

/* The bootstrap (it used to be BUILD.bat). From the release zip: source\tokyojungle's build
 * script with the zip's tools\ (-Bundled). Otherwise: Git, this launcher's version of the
 * project in .build\tokyojungle, then its build script. Written to .build\setup.ps1 and run. */
static const char k_setup_ps1[] =
    "param([string]$Root, [string]$Game = '', [string]$Commit = '', [switch]$Rebuild, [string]$Rap = '')\r\n"
    "$ErrorActionPreference = 'Continue'\r\n"
    "$src = Join-Path $Root '.build\\tokyojungle'\r\n"
    "$log = Join-Path $Root 'build.log'\r\n"
    "# The release zip brings the project and the tools (source\\, tools\\): no Git, no downloads.\r\n"
    "$bundled = Join-Path $Root 'source\\tokyojungle\\scripts\\tj_build_all.ps1'\r\n"
    "if (Test-Path -LiteralPath $bundled) {\r\n"
    "    $a = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $bundled, '-Root', $Root, '-Progress', '-Bundled')\r\n"
    "    if ($Game) { $a += @('-Game', $Game) }\r\n"
    "    if ($Rap) { $a += @('-Rap', $Rap) }\r\n"
    "    if ($Rebuild) { $a += '-Rebuild' }\r\n"
    "    & powershell.exe @a\r\n"
    "    exit $LASTEXITCODE\r\n"
    "}\r\n"
    "$repo = if ($env:TJ_REPO) { $env:TJ_REPO } else { 'https://github.com/hiyochi/TokyoJungleAsia.git' }\r\n"
    "function Stop-Setup($t) {\r\n"
    "    Write-Host \"progress 0 ERROR: $t\"\r\n"
    "    Add-Content -LiteralPath $log -Value \"ERROR: $t\"\r\n"
    "    exit 1\r\n"
    "}\r\n"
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
    "if ($Game) { $a += @('-Game', $Game) }\r\n"
    "if ($Rap) { $a += @('-Rap', $Rap) }\r\n"
    "if ($Rebuild) { $a += '-Rebuild' }\r\n"
    "& powershell.exe @a\r\n"
    "exit $LASTEXITCODE\r\n";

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
}

static void save_settings(void) {
    const wchar_t* scales[] = { L"1", L"2", L"3" };
    WritePrivateProfileStringW(L"video", L"scale", scales[g_settings.scale - 1], g_ini);
    WritePrivateProfileStringW(L"video", L"resolution_2k", NULL, g_ini);  /* replaced by scale */
    WritePrivateProfileStringW(L"video", L"fullscreen", g_settings.fullscreen ? L"1" : L"0", g_ini);
    WritePrivateProfileStringW(L"launcher", L"dont_ask", g_settings.skip ? L"1" : L"0", g_ini);
    WritePrivateProfileStringW(L"game", L"show_fps", g_settings.show_fps ? L"1" : L"0", g_ini);
    WritePrivateProfileStringW(L"game", L"skip_intro", g_settings.skip_intro ? L"1" : L"0", g_ini);
    if (g_settings.language >= 0) {
        wchar_t v[8];
        swprintf(v, 8, L"%d", g_settings.language);
        WritePrivateProfileStringW(L"game", L"language", v, g_ini);
    }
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
       LABEL_H = 22, RES_HINT_H = 40, DISPLAY_HINT_H = 20, LANG_HINT_H = 20, SKIP_H = 28,
       SETUP_HINT_H = 20, PROGRESS_H = 12, BUILD_HINT_H = 40 };

static HFONT g_f_title, g_f_sub, g_f_label, g_f_button, g_f_play, g_f_hint, g_f_arrow;
static HBRUSH g_bg;
static HBITMAP g_banner;
static HWND g_hot;   /* button under the mouse */
static int g_y_res, g_y_display, g_y_lang;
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
    S_COUNT
} StrId;

static const wchar_t* const g_str_en[S_COUNT] = {
    L"Window", L"Full screen", L"Language", L"Show the FPS counter", L"Skip the intro",
    L"Start the game directly next time (hold Shift to see this window)",
    L"Saves", L"Logs", L"Quit", L"Play", L"Game ISO or folder", L"License",
    L"Build the game", L"Build log",
    L", on", L", off", L", selected", L"Language: %ls",
    L"Recompiled for PC", L"RESOLUTION",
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
    L"No log file yet (it appears once the build or game starts writing)."
};

static const wchar_t* const g_str_zh[S_COUNT] = {
    L"窗口", L"全屏", L"语言", L"显示帧率计数器 (FPS)", L"跳过片头动画",
    L"下次直接启动游戏（按住 Shift 显示此窗口）",
    L"存档", L"日志", L"退出", L"开始游戏", L"游戏 ISO 或目录", L"授权文件",
    L"构建游戏", L"构建日志",
    L"，开", L"，关", L"，已选中", L"语言：%ls",
    L"静态重编译 PC 版", L"分辨率",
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
    L"还没有日志文件（构建或游戏开始写入后会出现）。"
};
_Static_assert(sizeof(g_str_en) / sizeof(g_str_en[0]) == S_COUNT, "en string table size");
_Static_assert(sizeof(g_str_zh) / sizeof(g_str_zh[0]) == S_COUNT, "zh string table size");

static const wchar_t* ui_str_lang(int id, int zh) {
    if (id < 0 || id >= S_COUNT) return L"";
    return (zh ? g_str_zh : g_str_en)[id];
}
static const wchar_t* ui_str(int id) { return ui_str_lang(id, g_ui_zh); }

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
    case ID_SAVES:      return ui_str(S_BTN_SAVES);
    case ID_LOGS:       return ui_str(S_BTN_LOGS);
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
    case ID_LOG_LATEST:     return ui_str(S_LOG_LATEST);
    case ID_LOG_FOLDER:     return ui_str(S_LOG_FOLDER);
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
    }
    return 0;
}

/* Screen readers read a button's window text: say which choice is on. */
static void refresh_choices(HWND hwnd) {
    for (int id = ID_RES_720; id <= ID_SKIP; id++) {
        wchar_t text[160];
        HWND b = GetDlgItem(hwnd, id);
        if (!b) continue;  /* no language button when the copy has one language */
        if (id == ID_LANG) {
            const int i = lang_index();
            swprintf(text, 160, ui_str(S_FMT_LANG), i >= 0 ? g_langs[i]->name : L"");
        } else {
            const wchar_t* state = id >= ID_FPS ? (is_on(id) ? ui_str(S_STATE_ON) : ui_str(S_STATE_OFF))
                                                 : (is_on(id) ? ui_str(S_STATE_SELECTED) : L"");
            swprintf(text, 160, L"%ls%ls", btn_name(id), state);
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
    text_at(mem, g_f_label, C_DIM, m, g_y_display, w, S(18), ui_str(S_LBL_DISPLAY), DT_LEFT | DT_SINGLELINE);
    text_at(mem, g_f_hint, C_DIM, m, g_y_display + S(LABEL_H + TOGGLE_H + 8), w, S(DISPLAY_HINT_H),
            ui_str(S_HINT_DISPLAY), DT_LEFT | DT_SINGLELINE);
    if (g_lang_count > 1) {
        text_at(mem, g_f_label, C_DIM, m, g_y_lang, w, S(18), ui_str(S_LBL_LANG), DT_LEFT | DT_SINGLELINE);
        text_at(mem, g_f_hint, C_DIM, m, g_y_lang + S(LABEL_H + TOGGLE_H + 8), w, S(LANG_HINT_H),
                ui_str(S_HINT_LANG), DT_LEFT | DT_SINGLELINE);
    }
    }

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

    if (id >= ID_FPS && id <= ID_SKIP) {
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
    } else if (id == ID_LANG) {
        /* A selector: the language in the middle, arrows at the ends (each half steps). */
        const int i = lang_index();
        fill_round(mem, &r, hot || down ? C_PANEL_HOT : C_PANEL, hot || down ? C_PANEL_HOT : C_PANEL, S(10));
        SelectObject(mem, g_f_button);
        SetTextColor(mem, C_TEXT);
        DrawTextW(mem, i >= 0 ? g_langs[i]->name : L"", -1, &r,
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
        const int log_tab_on = g_log_view && id >= ID_LOG_TAB_BUILD && id <= ID_LOG_TAB_STDERR &&
                               g_log_source == id - ID_LOG_TAB_BUILD;
        const int accent = !off && (id == ID_PLAY || id == ID_BUILD || log_tab_on || is_on(id));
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
    case WM_GETDLGCODE:  /* the language selector takes Left/Right */
        if (GetDlgCtrlID(h) == ID_LANG)
            return DefSubclassProc(h, msg, wp, lp) | DLGC_WANTARROWS;
        break;
    case WM_KEYDOWN:
        if (GetDlgCtrlID(h) == ID_LANG && (wp == VK_LEFT || wp == VK_RIGHT)) {
            step_language(wp == VK_LEFT ? -1 : 1);
            refresh_choices(GetParent(h));
            return 0;
        }
        break;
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

static int is_iso_file(const wchar_t* path) {
    wchar_t low[MAXP];
    if (!path || !path[0]) return 0;
    wcsncpy(low, path, MAXP - 1);
    low[MAXP - 1] = 0;
    _wcslwr(low);
    const size_t n = wcslen(low);
    if (n < 4 || wcscmp(low + n - 4, L".iso")) return 0;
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

/* Whether engine\ was built from this launcher's version of the code: engine\version.txt,
 * written by the build, holds the commit. A launcher without TJ_COMMIT takes any engine. */
static int engine_current(const wchar_t* engine) {
    if (!g_commit[0]) return 1;
    wchar_t p[MAXP];
    char v[64];
    DWORD n = 0;
    join(p, engine, L"version.txt");
    HANDLE f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;   /* built before versions were recorded */
    if (!ReadFile(f, v, sizeof v - 1, &n, NULL)) n = 0;
    CloseHandle(f);
    v[n] = 0;
    return !strncmp(v, g_commit, sizeof g_commit - 1);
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
    InvalidateRect(hwnd, NULL, FALSE);
}

/* Windows' own picker: mode 1 = a folder, mode 2 = a .iso image, mode 0 = a .rap file. */
static int pick_path(HWND owner, int mode, wchar_t* out) {
    const int folder = mode == 1;
    IFileOpenDialog* dlg = NULL;
    int ok = 0;
    if (FAILED(CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER,
                                &IID_IFileOpenDialog, (void**)&dlg)))
        return 0;
    FILEOPENDIALOGOPTIONS opts = 0;
    IFileOpenDialog_GetOptions(dlg, &opts);
    IFileOpenDialog_SetOptions(dlg, opts | FOS_FORCEFILESYSTEM | (folder ? FOS_PICKFOLDERS : 0));
    if (mode == 1) {
        IFileOpenDialog_SetTitle(dlg, ui_str(S_DLG_FOLDER_TITLE));
    } else if (mode == 2) {
        COMDLG_FILTERSPEC types[] = { { ui_str(S_FILTER_ISO), L"*.iso" } };
        IFileOpenDialog_SetFileTypes(dlg, 1, types);
        IFileOpenDialog_SetTitle(dlg, ui_str(S_DLG_ISO_TITLE));
    } else {
        COMDLG_FILTERSPEC types[] = { { ui_str(S_FILTER_RAP), L"*.rap" } };
        IFileOpenDialog_SetFileTypes(dlg, 1, types);
        IFileOpenDialog_SetTitle(dlg, ui_str(S_DLG_RAP_TITLE));
    }
    IShellItem* item = NULL;
    PWSTR path = NULL;
    if (SUCCEEDED(IFileOpenDialog_Show(dlg, owner)) &&
        SUCCEEDED(IFileOpenDialog_GetResult(dlg, &item)) &&
        SUCCEEDED(IShellItem_GetDisplayName(item, SIGDN_FILESYSPATH, &path)) && path) {
        wcsncpy(out, path, MAXP - 1);
        out[MAXP - 1] = 0;
        strip_trailing_slashes(out);
        ok = 1;
    }
    if (path) CoTaskMemFree(path);
    if (item) IShellItem_Release(item);
    IFileOpenDialog_Release(dlg);
    return ok;
}

typedef struct { HANDLE pipe, process; HWND hwnd; } BuildRun;

/* The build's command line (PowerShell running .build\setup.ps1, written here first) on the
 * game folder ("" or NULL: the one next to this launcher). 0 if the script can't be written. */
static int build_command(wchar_t* cmd, size_t n, const wchar_t* game) {
    wchar_t dir[MAXP], script[MAXP];
    join(dir, g_base, L".build");
    CreateDirectoryW(dir, NULL);
    join(script, dir, L"setup.ps1");
    HANDLE f = CreateFileW(script, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    DWORD w = 0;
    const BOOL ok = WriteFile(f, k_setup_ps1, sizeof k_setup_ps1 - 1, &w, NULL) && w == sizeof k_setup_ps1 - 1;
    CloseHandle(f);
    if (!ok) return 0;
    const int g = game && game[0];
    const wchar_t* rap = g_rap[0] ? g_rap : g_arg_rap;
    const int r = rap && rap[0];
    swprintf(cmd, n, L"powershell.exe -NoProfile -ExecutionPolicy Bypass -File \"%ls\" -Root \"%ls\"%ls%ls%ls%hs%hs%ls%ls%ls%ls",
             script, g_base, g ? L" -Game \"" : L"", g ? game : L"", g ? L"\"" : L"",
             g_commit[0] ? " -Commit " : "", g_commit, g_rebuild ? L" -Rebuild" : L"",
             r ? L" -Rap \"" : L"", r ? rap : L"", r ? L"\"" : L"");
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
                MultiByteToWideChar(CP_ACP, 0, line + at, -1, text, 1024);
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

/* Starts the build on g_game without a window, in a job that closing g_build_job ends
 * (the build starts PowerShell, Git, compilers, RPCS3...). */
static int build_start(HWND hwnd) {
    wchar_t cmd[4 * MAXP];
    if (!build_command(cmd, 4 * MAXP, g_game)) {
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
    if (MessageBoxW(hwnd, ui_str(S_STOP_BUILD_Q),
                    L"Tokyo Jungle", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
        return 0;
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
    if (g_log_source == 0) {
        join(out, g_base, L"build.log");
    } else {
        wchar_t ldir[MAXP];
        join(ldir, g_base, L"logs");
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
        { ID_LOG_BACK, 80 }, { ID_LOG_TAB_BUILD, 116 }, { ID_LOG_TAB_STDOUT, 118 }, { ID_LOG_TAB_STDERR, 118 }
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
    y += LABEL_H + PROGRESS_H + 8 + BUILD_HINT_H + 18;
    add(hwnd, ID_BUILDLOG, MARGIN, y, 120, BUTTON_H);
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
    y += SKIP_H + 22;
    add(hwnd, ID_SAVES, MARGIN, y, 92, BUTTON_H);
    add(hwnd, ID_LOGS, MARGIN + 92 + GAP, y, 92, BUTTON_H);
    add(hwnd, ID_QUIT, WIN_W - MARGIN - 140 - GAP - 92, y, 92, BUTTON_H);
    add(hwnd, ID_PLAY, WIN_W - MARGIN - 140, y, 140, BUTTON_H);
    return y + BUTTON_H + MARGIN;
}

static LRESULT CALLBACK settings_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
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
            SetFocus(GetDlgItem(hwnd, ID_PLAY));
        }
        return 0;
    }
    case WM_BUILD_PROGRESS: {
        wchar_t* text = (wchar_t*)lp;
        if (wp <= 1000) g_build_frac = wp / 1000.0;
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
                if (g_log_source != id - ID_LOG_TAB_BUILD) {
                    g_log_source = id - ID_LOG_TAB_BUILD;
                    log_view_load_fresh(hwnd);
                    for (int t = ID_LOG_TAB_BUILD; t <= ID_LOG_TAB_STDERR; t++)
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
                if (g_log_source == 0) wcscpy(dir, g_base);
                else join(dir, g_base, L"logs");
                open_folder(dir);
                return 0;
            }
            default: return 0;      /* ignore Edit notifications and hidden buttons (incl. Enter) */
            }
        }
        switch (id) {
        case ID_RES_720:    g_settings.scale = 1; break;
        case ID_RES_2K:     g_settings.scale = 2; break;
        case ID_RES_4K:     g_settings.scale = 3; g_settings.fullscreen = 1; break;
        case ID_WINDOWED:   /* 3840x2160 only plays full screen */
            g_settings.fullscreen = 0;
            if (g_settings.scale == 3) g_settings.scale = 2;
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
        case ID_FPS:        g_settings.show_fps = !g_settings.show_fps; break;
        case ID_INTRO:      g_settings.skip_intro = !g_settings.skip_intro; break;
        case ID_SAVES:      open_folder(g_saves); break;
        case ID_LOGS:       log_view_enter(hwnd, 1); break;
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
            if ((choice == 1 && pick_path(hwnd, 2, path)) ||
                (choice == 2 && pick_path(hwnd, 1, path))) {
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
            if (!g_building && g_release && pick_path(hwnd, 0, path)) {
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
        case IDOK:                 /* Enter: Build on the setup screen, else Play */
            if (g_setup) {
                SendMessageW(hwnd, WM_COMMAND, ID_BUILD, 0);
                return 0;
            }
            g_play = 1;
            DestroyWindow(hwnd);
            return 0;
        case ID_PLAY:
            g_play = 1;
            DestroyWindow(hwnd);
            return 0;
        case ID_QUIT:
        case IDCANCEL:
            if (stop_build_ok(hwnd)) DestroyWindow(hwnd);
            return 0;
        }
        if (id >= ID_RES_720 && id <= ID_SKIP) refresh_choices(hwnd);
        return 0;
    }
    case WM_CLOSE:
        if (stop_build_ok(hwnd)) DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, ID_TIMER_LOG);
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
        if (!IsDialogMessageW(hwnd, &msg)) {  /* Tab, Space, Enter = Play, Esc = Quit */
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

/* After a build from an .iso, launcher.ini's game= points at the extracted folder. */
static int extracted_for_iso_built(const wchar_t* iso, wchar_t* out_dir) {
    wchar_t iniGame[MAXP], cand[MAXP];
    if (!is_iso_file(iso)) return 0;
    GetPrivateProfileStringW(L"paths", L"game", L"", iniGame, MAXP, g_ini);
    if (!iniGame[0]) return 0;
    strip_trailing_slashes(iniGame);
    if (is_absolute(iniGame)) wcscpy(cand, iniGame);
    else join(cand, g_base, iniGame);
    normalize_game_dir(cand);
    if (!already_built(cand)) return 0;
    if (out_dir) wcscpy(out_dir, cand);
    return 1;
}

static int already_built(const wchar_t* game) {
    if (!g_commit[0] || g_rebuild) return 0;
    wchar_t engine[MAXP], p[MAXP], q[MAXP];
    join(engine, g_base, L"engine");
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
    if (is_iso_file(game)) return extracted_for_iso_built(game, NULL);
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
        return 3;
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (in != INVALID_HANDLE_VALUE) CloseHandle(in);
    return (int)code;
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
    join(g_ini, g_base, L"launcher.ini");
    init_ui_language();
    load_settings();
    g_4k_ok = monitor_fits_4k();
    if (g_settings.scale == 3 && !g_4k_ok) g_settings.scale = 2;  /* moved to a smaller monitor */

    /* Arguments one by one, so a --game path can't be read as an option. */
    int arg_play = 0, arg_2k = 0, arg_4k = 0, arg_full = 0, arg_prepare = 0;
    const wchar_t* arg_game = NULL;
    for (int i = 1; i < __argc; i++) {
        const wchar_t* a = __wargv[i];
        if (!_wcsicmp(a, L"--game") && i + 1 < __argc) arg_game = __wargv[++i];
        else if (!_wcsnicmp(a, L"--game=", 7)) arg_game = a + 7;
        else if (!_wcsnicmp(a, L"--rap=", 6)) g_arg_rap = a + 6;
        else if (!_wcsicmp(a, L"--prepare")) arg_prepare = 1;
        else if (!_wcsicmp(a, L"--rebuild")) g_rebuild = 1;
        else if (wcsstr(a, L"-play")) arg_play = 1;
        else if (wcsstr(a, L"-2k") || wcsstr(a, L"-2K")) arg_2k = 1;
        else if (wcsstr(a, L"-4k") || wcsstr(a, L"-4K")) arg_4k = g_4k_ok;
        else if (wcsstr(a, L"-fullscreen")) arg_full = 1;
    }
    if (wcsstr(selfname, L"2K") || wcsstr(selfname, L"2k")) arg_2k = 1;
    if (arg_prepare) return prepare(arg_game);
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
            join(engine, g_base, engine_dirs[i]);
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

        /* Game folder: --game, else [paths] game= in launcher.ini (written by the
         * build; a name next to this launcher or a full path), NPUA80523 by default. */
        wchar_t game_dir[MAXP];
        if (arg_game) {
            wcsncpy(game_dir, arg_game, MAXP - 1);
            game_dir[MAXP - 1] = 0;
        } else {
            GetPrivateProfileStringW(L"paths", L"game", L"NPUA80523", game_dir, MAXP, g_ini);
        }
        strip_trailing_slashes(game_dir);
        if (is_absolute(game_dir)) wcscpy(game, game_dir);
        else join(game, g_base, game_dir);
        if (is_iso_file(game) && extracted_for_iso_built(game, tmp)) wcscpy(game, tmp);
        normalize_game_dir(game);
        join(tmp, game, L"USRDIR");
        int game_ok = exists(tmp);
        if (built && game_ok) break;
        if (attempt)   /* the build finished, yet something is still missing */
            return fail(ui_str(built ? S_MISSING_FOLDER : S_NOT_BUILT),
                        built ? game : g_base);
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

    wchar_t cache[MAXP], controls[MAXP], out_log[MAXP], err_log[MAXP];
    join(g_saves, engine, L"savedata");
    join(cache, engine, L"shader-cache");
    join(controls, engine, L"controls.ini");
    join(g_logs, g_base, L"logs");
    join(g_art, game, L"PIC1.PNG");
    find_languages(game);

    if (!arg_play && !arg_2k && !arg_4k && !arg_full && (!g_settings.skip || shift)) {
        if (!show_settings(inst)) return 0;
        save_settings();
    }
    if (arg_2k) g_settings.scale = 2;
    if (arg_4k) g_settings.scale = 3;
    if (arg_full || g_settings.scale == 3) g_settings.fullscreen = 1;

    CreateDirectoryW(g_saves, NULL);
    CreateDirectoryW(cache, NULL);
    CreateDirectoryW(g_logs, NULL);
    join(out_log, g_logs, L"stdout.log");
    join(err_log, g_logs, L"stderr.log");

    /* Same environment as launch_tokyojungle.ps1 -Run -Recommended. */
    SetEnvironmentVariableW(L"PS3_VFS_ROOT", game);
    SetEnvironmentVariableW(L"PS3_HDD_GAME_ROOT", game);
    SetEnvironmentVariableW(L"PS3_VFS_READONLY", L"1");
    SetEnvironmentVariableW(L"PS3_TITLE", L"Tokyo Jungle");
    SetEnvironmentVariableW(L"PS3_SAVEDATA_ROOT", g_saves);
    SetEnvironmentVariableW(L"TJ_SHADER_CACHE_DIR", cache);
    SetEnvironmentVariableW(L"TJ_CONTROLS_FILE", controls);
    SetEnvironmentVariableW(L"TJ_STDOUT_FILE", out_log);
    SetEnvironmentVariableW(L"TJ_STDERR_FILE", err_log);
    /* A RecompLauncher build leaves the decrypted tj.edat in engine\ instead of the
     * player's game folder (tj-edat-file.patch reads it from there). */
    wchar_t edat[MAXP];
    join(edat, engine, L"tj.edat");
    SetEnvironmentVariableW(L"TJ_EDAT_FILE", exists(edat) ? edat : NULL);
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

    if (g_settings.scale > 1) {
        SetEnvironmentVariableW(L"TJ_RENDER_SCALE", g_settings.scale == 3 ? L"3" : L"2");
        SetEnvironmentVariableW(L"TJ_VBLANK_SOURCE", L"display");
        SetEnvironmentVariableW(L"TJ_PRESENT_PHASE", L"1");
    }
    if (g_settings.fullscreen)
        SetEnvironmentVariableW(L"TJ_WINDOW_MODE", L"borderless");
    /* The FPS counter's start value; the game's Options page (F1) saves changes to this file. */
    SetEnvironmentVariableW(L"TJ_SHOW_FPS", g_settings.show_fps ? L"1" : L"0");
    SetEnvironmentVariableW(L"TJ_OPTIONS_FILE", g_ini);
    if (g_settings.language >= 0) {  /* read by the game's cellSysutilGetSystemParamInt */
        wchar_t v[8];
        swprintf(v, 8, L"%d", g_settings.language);
        SetEnvironmentVariableW(L"TJ_SYSTEM_LANGUAGE", v);
    }

    /* Start the game with the engine folder as working directory and wait. */
    wchar_t cmd[MAXP + 4];
    swprintf(cmd, MAXP + 4, L"\"%ls\"", exe);
    STARTUPINFOW si = { sizeof si };
    PROCESS_INFORMATION pi;
    if (!CreateProcessW(exe, cmd, NULL, NULL, FALSE, 0, NULL, engine, &si, &pi))
        return fail(ui_str(S_ERR_START_GAME), exe);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    /* A crash ends the game with an NTSTATUS error code (0xC0000005 access
     * violation, 0xC0000409 fail-fast, 0xC00000FD stack overflow...). Say so
     * and point at the files a bug report needs. */
    if (code >= 0xC0000000u || code == 0x80000003u) {
        wchar_t text[MAXP + 768];
        swprintf(text, MAXP + 768, ui_str(S_CRASH_MSG), (unsigned long)code, g_logs);
        if (MessageBoxW(NULL, text, L"Tokyo Jungle", MB_YESNO | MB_ICONERROR) == IDYES)
            open_folder(g_logs);
    }
    return (int)code;
}
