"""Tests for the F3 Cheat menu (tj-cheat-menu.patch + src/tj_cheats.cpp).

1. Verifies the patch is registered in scripts/tj_build_all.ps1 and the whole
   patch chain applies cleanly in order on the pinned ps3recomp commit.
2. Compiles the patched libs/input/cellPad.c into a C harness and exercises
   F3 open/switch/close, page separation from F1 Options, row navigation,
   toggle/action callbacks, F3 keybinding exclusion, Chinese translations and
   real 1024x640 GDI rendering (saved under .build/cheat_shots/).
3. Compiles src/tj_cheats.cpp against a simulated big-endian guest RAM with
   stubbed vm_* functions and checks toggle semantics, official debug flag
   addresses, current/max HP and stomach ranges, toxicity zeroing, the refill
   action, invalid-address/pointer safety and worker thread shutdown.
"""
import io
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tarfile
import tempfile
import unittest
import zlib

ROOT = Path(__file__).resolve().parents[1]
PATCH_NAME = "tj-cheat-menu.patch"


def find_zig():
    env = os.environ.get("ZIG")
    if env and Path(env).is_file():
        return env
    on_path = shutil.which("zig")
    if on_path and "\\WinGet\\Links\\" not in on_path and "/WinGet/Links/" not in on_path:
        return on_path
    for cand in sorted(ROOT.glob(".build/zig_dl/*/zig.exe"), reverse=True):
        if cand.is_file():
            return str(cand)
    return None


def patch_names():
    ps1 = (ROOT / "scripts/tj_build_all.ps1").read_text(encoding="utf-8")
    m = re.search(r"\$Patches = @\((.*?)\)", ps1, re.S)
    assert m, "could not find $Patches in scripts/tj_build_all.ps1"
    return re.findall(r"'([^']+)'", m.group(1))


def materialize_patched_ps3recomp(dest: Path):
    """git archive of the pinned commit + all $Patches applied in order."""
    ps1 = (ROOT / "scripts/tj_build_all.ps1").read_text(encoding="utf-8")
    pinned = re.search(r"\$PinnedRecomp = '([0-9a-f]{40})'", ps1).group(1)
    names = patch_names()
    repo = None
    candidates = [ROOT / ".build/ps3recomp_clean", ROOT / ".build/ps3recomp", ROOT.parent / "ps3recomp"]
    if os.environ.get("PS3RECOMP_SRC"):
        candidates.insert(0, Path(os.environ["PS3RECOMP_SRC"]))
    for cand in candidates:
        if (cand / ".git").is_dir() and subprocess.run(
                ["git", "-C", str(cand), "cat-file", "-e", pinned + "^{commit}"],
                capture_output=True).returncode == 0:
            repo = cand
            break
    if repo is None:
        return None
    arc = subprocess.run(["git", "-C", str(repo), "archive", "--format=tar", pinned],
                         capture_output=True, check=True)
    dest.mkdir(parents=True, exist_ok=True)
    with tarfile.open(fileobj=io.BytesIO(arc.stdout), mode="r:") as tf:
        tf.extractall(dest, filter="data")
    for name in names:
        r = subprocess.run(["git", "apply", "--whitespace=nowarn",
                            str(ROOT / "patches/ps3recomp" / name)],
                           cwd=dest, capture_output=True, text=True)
        if r.returncode != 0:
            raise AssertionError(f"git apply {name} failed: {r.stderr}")
    return dest


def write_png(path, w, h, bgra):
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        row = bgra[y * w * 4:(y + 1) * w * 4]
        for x in range(w):
            b, g, r = row[x * 4], row[x * 4 + 1], row[x * 4 + 2]
            a = 235
            raw += bytes(((r * a) // 255 + 14, (g * a) // 255 + 16, (b * a) // 255 + 20))

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xffffffff)

    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 6)) + chunk(b"IEND", b"")
    Path(path).write_bytes(png)


OVERLAY_HARNESS_C = r'''
#include <windows.h>
#include <xinput.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static DWORD WINAPI fake_xget(DWORD i, XINPUT_STATE* st) { (void)i; memset(st, 0, sizeof(*st)); return 1; }
static DWORD WINAPI fake_xset(DWORD i, XINPUT_VIBRATION* v) { (void)i; (void)v; return 0; }
#define XInputGetState fake_xget
#define XInputSetState fake_xset
#include "cellPad.c"

int pad_sony_get(int i, XINPUT_GAMEPAD* gp) { (void)i; (void)gp; return 0; }
void pad_sony_rumble(int i, unsigned char strong, unsigned char weak) { (void)i; (void)strong; (void)weak; }
u8   vm_read8(u64 a) { (void)a; return 0; }
void vm_write8(u64 a, u8 v) { (void)a; (void)v; }
void vm_write16(u64 a, u16 v) { (void)a; (void)v; }
void vm_write32(u64 a, u32 v) { (void)a; (void)v; }

static int s_opt_vals[2] = {0, 0};
static int s_cht_vals[7] = {0, 0, 0, 0, 0, 0, 0};
static int s_refill_calls = 0;
static int og0(void) { return s_opt_vals[0]; } static int os0(int v) { s_opt_vals[0] = v; return 1; }
static int og1(void) { return s_opt_vals[1]; } static int os1(int v) { s_opt_vals[1] = v; return 1; }
#define CHT_FNS(i) static int cg##i(void) { return s_cht_vals[i]; } static int cs##i(int v) { if (i == 6) { if (v != 0) return -1; s_refill_calls++; return 1; } s_cht_vals[i] = v; return 1; }
CHT_FNS(0) CHT_FNS(1) CHT_FNS(2) CHT_FNS(3) CHT_FNS(4) CHT_FNS(5) CHT_FNS(6)

static int register_all(void) {
    static const char* const off_on[] = {"Off", "On"};
    static const char* const refill[] = {"Refill"};
    static const char* const speeds[] = {"1x", "1.1x", "1.2x", "1.3x", "1.4x", "1.5x", "1.6x", "1.7x", "1.8x", "1.9x", "2x"};
    cellPad_overlay_register_option("FPS counter", "Frames per second in the top-left corner.", off_on, 2, og0, os0);
    cellPad_overlay_register_option("Vibration", "Controller rumble.", off_on, 2, og1, os1);
    CHECK(cellPad_overlay_register_cheat("Infinite Health", "Restores health to maximum whenever it drops.", off_on, 2, cg0, cs0) == 0);
    CHECK(cellPad_overlay_register_cheat("Never Hungry", "Keeps the hunger gauge full; prey and food are still consumed normally.", off_on, 2, cg1, cs1) == 1);
    CHECK(cellPad_overlay_register_cheat("Infinite Stamina", "Stamina never runs out.", off_on, 2, cg2, cs2) == 2);
    CHECK(cellPad_overlay_register_cheat("Move Speed", "Player running speed multiplier (1x to 2x).", speeds, 11, cg3, cs3) == 3);
    CHECK(cellPad_overlay_register_cheat("Strong Attack", "Attacks deal massive damage (game Strong Mode).", off_on, 2, cg4, cs4) == 4);
    CHECK(cellPad_overlay_register_cheat("Zero Toxicity", "Keeps the toxicity meter at 0.", off_on, 2, cg5, cs5) == 5);
    CHECK(cellPad_overlay_register_cheat("Refill Health & Food", "Instantly refills health and hunger to full once.", refill, 1, cg6, cs6) == 6);
    return 0;
}

static int dump_bgra(const char* dir, const char* name) {
    unsigned char buf[1024 * 640 * 4];
    memset(buf, 0, sizeof(buf));
    pad_ovl_changed();
    if (!cellPad_overlay_render(buf, 1024 * 4, 1024, 640)) return 0;
    char path[1024];
    snprintf(path, sizeof(path), "%s/%s.bgra", dir, name);
    FILE* f = fopen(path, "wb");
    if (!f) return 0;
    size_t n = fwrite(buf, 1, sizeof(buf), f);
    fclose(f);
    return n == sizeof(buf);
}

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    const char* mode = argv[1];
    const char* outdir = argv[2];

    /* Before registering cheats, F3 must do nothing (no empty page). */
    CHECK(s_cht_opt_count == 0);
    cellPad_overlay_page_key(2);
    CHECK(!s_ovl_open);
    CHECK(pad_ovl_step_page(0, -1) == PAD_OVL_PAGE_CONTROLS); /* only Controls exists */

    CHECK(register_all() == 0);
    CHECK(s_ovl_opt_count == 2);   /* options list not crowded by cheats */
    CHECK(s_cht_opt_count == 7);   /* separate cheats list */
    CHECK(cellPad_overlay_register_cheat(NULL, "h", NULL, 0, NULL, NULL) == -1);
    CHECK(s_cht_opt_count == 7);

    if (!strcmp(mode, "expect_zh") || !strcmp(mode, "expect_en")) {
        CHECK(pad_ovl_lang_zh() == (!strcmp(mode, "expect_zh") ? 1 : 0));
    }
    const int zh = !strcmp(mode, "zh");
    if (zh || !strcmp(mode, "en")) {
        /* Every registered label, help and value has a Chinese translation. */
        if (zh) {
            for (int i = 0; i < (int)s_cht_opt_count; i++) {
                const PadOvlOption* o = &s_cht_opts[i];
                CHECK(strcmp(pad_ovl_tr(o->label), o->label) != 0);
                CHECK(o->help && strcmp(pad_ovl_tr(o->help), o->help) != 0);
                for (int j = 0; j < o->count; j++) {
                    const char* v = o->values[j];
                    if (!strcmp(v, "Off") || !strcmp(v, "On") || !strcmp(v, "Refill"))
                        CHECK(strcmp(pad_ovl_tr(v), v) != 0);
                    else
                        CHECK(!strcmp(pad_ovl_tr(v), v));  /* "1x".."2x" pass through */
                }
            }
        } else {
            CHECK(!strcmp(pad_ovl_tr("Infinite Health"), "Infinite Health"));
        }

        /* F3 opens Cheats directly (independent of F1 Options). */
        cellPad_overlay_page_key(2);
        CHECK(s_ovl_open && s_ovl_page == PAD_OVL_PAGE_CHEATS);
        CHECK(cellPad_overlay_is_open() && !cellPad_overlay_capturing());
        CHECK(dump_bgra(outdir, zh ? "cheats_zh" : "cheats_en"));

        /* Toggling row 0 via Right calls backend callbacks. */
        s_cht_row = 0;
        cellPad_overlay_key(VK_RIGHT, 0);
        CHECK(s_cht_vals[0] == 1 && s_ovl_opts[0].get() == 0);  /* Options untouched */
        CHECK(strstr(s_cht_status, zh ? "无限生命" : "Infinite Health") != NULL);
        cellPad_overlay_key(VK_RIGHT, 0);  /* wraps Off->On->Off */
        CHECK(s_cht_vals[0] == 0);
        cellPad_overlay_key(VK_LEFT, 0);   /* Left from 0 wraps to On */
        CHECK(s_cht_vals[0] == 1);

        /* Move Speed row (index 3): 1x -> 1.1x ... -> 2x -> wraps to 1x. */
        s_cht_row = 3;
        cellPad_overlay_key(VK_RIGHT, 0);
        CHECK(s_cht_vals[3] == 1);
        CHECK(!strcmp(s_cht_opts[3].values[s_cht_opts[3].get()], "1.1x"));
        for (int k = 0; k < 9; k++) cellPad_overlay_key(VK_RIGHT, 0);
        CHECK(s_cht_vals[3] == 10);   /* 2x */
        CHECK(!strcmp(s_cht_opts[3].values[s_cht_opts[3].get()], "2x"));
        cellPad_overlay_key(VK_RIGHT, 0);
        CHECK(s_cht_vals[3] == 0);    /* back to 1x */

        /* Navigation wraps across all 7 cheat rows. */
        s_cht_row = 6;
        cellPad_overlay_key(VK_DOWN, 0);
        CHECK(s_cht_row == 0);
        cellPad_overlay_key(VK_UP, 0);
        CHECK(s_cht_row == 6);
        cellPad_overlay_key(VK_ESCAPE, 0);
        CHECK(!s_ovl_open);

        /* Action row (index 6) requires a second press and navigating away cancels. */
        cellPad_overlay_page_key(2);
        s_cht_row = 6;
        cellPad_overlay_key(VK_RETURN, 0);
        CHECK(s_refill_calls == 0 && s_cht_armed == 6);
        cellPad_overlay_key(VK_DOWN, 0);
        CHECK(s_cht_armed == -1 && s_refill_calls == 0);
        s_cht_row = 6;
        cellPad_overlay_key(VK_RETURN, 0);
        cellPad_overlay_key(VK_RETURN, 0);
        CHECK(s_refill_calls == 1 && s_cht_armed == -1);

        /* Page switching with F1 / F3 / F2 while open, and F3 in key capture. */
        cellPad_overlay_page_key(1);
        CHECK(s_ovl_open && s_ovl_page == PAD_OVL_PAGE_OPTIONS);
        cellPad_overlay_page_key(2);
        CHECK(s_ovl_open && s_ovl_page == PAD_OVL_PAGE_CHEATS);
        cellPad_overlay_page_key(0);
        CHECK(s_ovl_open && s_ovl_page == PAD_OVL_PAGE_CONTROLS);
        s_ovl_row = 0; s_ovl_col = 0; s_ovl_capture = 1;
        const int prev_key = s_pad_keys[0][0];
        cellPad_overlay_key(VK_F3, 0);
        CHECK(s_pad_keys[0][0] == prev_key && s_ovl_capture == 1);  /* F3 not bindable */
        cellPad_overlay_page_key(2);
        CHECK(s_ovl_open && s_ovl_page == PAD_OVL_PAGE_CHEATS && s_ovl_capture == 0);
        cellPad_overlay_page_key(2);
        CHECK(!s_ovl_open);   /* same F3 key toggles closed */
        if (zh) { s_ps_pad = 1; s_cht_vals[1] = 1; cellPad_overlay_page_key(2); CHECK(dump_bgra(outdir, "cheats_zh_ps")); }

        /* Controller page cycling order: Controls -> Options -> Cheats -> Controls. */
        CHECK(pad_ovl_step_page(PAD_OVL_PAGE_CONTROLS, 1) == PAD_OVL_PAGE_OPTIONS);
        CHECK(pad_ovl_step_page(PAD_OVL_PAGE_OPTIONS, 1) == PAD_OVL_PAGE_CHEATS);
        CHECK(pad_ovl_step_page(PAD_OVL_PAGE_CHEATS, 1) == PAD_OVL_PAGE_CONTROLS);
        CHECK(pad_ovl_step_page(PAD_OVL_PAGE_CONTROLS, -1) == PAD_OVL_PAGE_CHEATS);
    }
    return 0;
}
'''

# Define CHECK before use in register_all (prepended after #include block).
OVERLAY_HARNESS_C = OVERLAY_HARNESS_C.replace(
    'static int s_opt_vals[2] = {0, 0};',
    '#define CHECK(c) do { if (!(c)) { fprintf(stderr, "CHECK failed line %d: %s\\n", __LINE__, #c); return 1; } } while (0)\n'
    'static int s_opt_vals[2] = {0, 0};')


BACKEND_TEST_CPP = r'''
#include "tj_cheats.h"

#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>
#include <windows.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #c); tj_cheats_shutdown(); return 1; } } while (0)

static std::vector<uint8_t> s_ram(16 * 1024 * 1024, 0);
static size_t s_writes = 0;

static bool in_ram(uint64_t a, size_t n) { return a + n <= s_ram.size(); }

extern "C" uint8_t vm_read8(uint64_t a) {
    return in_ram(a, 1) ? s_ram[(size_t)a] : 0;
}
extern "C" uint32_t vm_read32(uint64_t a) {
    if (!in_ram(a, 4)) return 0;
    const uint8_t* p = &s_ram[(size_t)a];
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}
extern "C" void vm_write8(uint64_t a, uint8_t v) {
    if (!in_ram(a, 1)) return;
    s_ram[(size_t)a] = v;
    s_writes++;
}
extern "C" void vm_write32(uint64_t a, uint32_t v) {
    if (!in_ram(a, 4)) return;
    uint8_t* p = &s_ram[(size_t)a];
    p[0] = uint8_t(v >> 24); p[1] = uint8_t(v >> 16); p[2] = uint8_t(v >> 8); p[3] = uint8_t(v);
    s_writes++;
}
/* Stand-in for the Recomp Achievements bridge (counted calls from tj_cheats_apply_once). */
static int s_casual_calls = 0;
void tj_achievements_cheat_casual(void) { ++s_casual_calls; }

struct CheatReg {
    const char* label;
    const char* help;
    const char* const* values;
    int count;
    int (*get)(void);
    int (*set)(int);
};
static CheatReg s_reg[TJ_CHEAT_COUNT + 8];
static int s_reg_count = 0;

extern "C" int cellPad_overlay_register_cheat(const char* label, const char* help,
                                             const char* const* values, int count,
                                             int (*get)(void), int (*set)(int)) {
    if (s_reg_count >= TJ_CHEAT_COUNT + 8) return -1;
    s_reg[s_reg_count] = {label, help, values, count, get, set};
    return s_reg_count++;
}

static void put32(uint32_t ea, uint32_t v) {
    uint8_t* p = &s_ram[ea];
    p[0] = uint8_t(v >> 24); p[1] = uint8_t(v >> 16); p[2] = uint8_t(v >> 8); p[3] = uint8_t(v);
}
static void putf(uint32_t ea, float f) {
    uint32_t u; memcpy(&u, &f, 4); put32(ea, u);
}
static float getf(uint32_t ea) { uint32_t u = vm_read32(ea); float f; memcpy(&f, &u, 4); return f; }

static void init_scene(uint32_t arr, uint32_t p0, uint32_t p1) {
    const uint32_t TOC = 0x359220u;
    put32(TOC - 0x59e8u, 0xC03F75u);  /* StrongMode */
    put32(TOC - 0x59e0u, 0xC03F76u);  /* NeverStaminaOut */
    put32(TOC - 0x59d8u, 0xC03F77u);  /* NeverSubFood */
    put32(TOC - 0x5bb0u, arr);
    if (arr && arr + 8 < s_ram.size()) {
        put32(arr + 0, p0);
        put32(arr + 4, p1);
    }
    for (uint32_t p : {p0, p1}) {
        if (!p || p + 0x1a0 >= s_ram.size()) continue;
        memset(&s_ram[p], 0, 0x200);
        putf(p + 0x108, 40.0f);   /* HP cur */
        putf(p + 0x110, 200.0f);  /* HP max */
        putf(p + 0x188, 30.0f);   /* stomach cur */
        putf(p + 0x18c, 150.0f);  /* stomach max */
        putf(p + 0x19c, 75.0f);   /* toxicity */
    }
}

int main() {
    /* Direct registration + real worker lifecycle. */
    tj_cheats_init();
    CHECK(s_reg_count == TJ_CHEAT_COUNT);
    const CheatReg* speed_reg = nullptr;
    for (int i = 0; i < TJ_CHEAT_COUNT; i++) {
        CHECK(s_reg[i].label && s_reg[i].help && s_reg[i].values && s_reg[i].get && s_reg[i].set);
        if (!strcmp(s_reg[i].label, "Move Speed")) speed_reg = &s_reg[i];
    }
    CHECK(speed_reg && speed_reg->count == 11);
    /* Exercise the worker thread asynchronously (150 ms > several 15 ms ticks). */
    init_scene(0x3D08A0u, 0x00800000u, 0x00802000u);
    CHECK(s_reg[0].set(1) == 1);
    Sleep(150);
    CHECK(getf(0x00800000u + 0x108) == 200.0f);
    CHECK(s_reg[0].set(0) == 1);
    tj_cheats_shutdown();

    /* Deterministic synchronous checks below. */
    for (int i = 0; i < TJ_CHEAT_COUNT; i++) CHECK(tj_cheat_value(i) == 0);
    CHECK(tj_cheat_value(999) == 0 && tj_cheat_set_value(-1, 1) == -1);
    CHECK(tj_cheat_set_value(TJ_CHEAT_INF_HP, 2) == -1);  /* invalid toggle value */

    init_scene(0x3D08A0u, 0x00800000u, 0x00802000u);
    const uint32_t P0 = 0x00800000u, P1 = 0x00802000u;

    /* All Off: apply_once must not touch gameplay values. */
    s_writes = 0;
    tj_cheats_apply_once();
    CHECK(getf(P0 + 0x108) == 40.0f && getf(P0 + 0x188) == 30.0f && getf(P0 + 0x19c) == 75.0f);
    CHECK(vm_read8(0xC03F75u) == 0 && vm_read8(0xC03F76u) == 0 && vm_read8(0xC03F77u) == 0);

    /* Infinite Health restores current HP but never lowers buffed HP. */
    CHECK(tj_cheat_set_value(TJ_CHEAT_INF_HP, 1) == 1);
    tj_cheats_apply_once();
    CHECK(getf(P0 + 0x108) == 200.0f && getf(P1 + 0x108) == 200.0f);
    putf(P0 + 0x108, 320.0f);
    tj_cheats_apply_once();
    CHECK(getf(P0 + 0x108) == 320.0f);
    /* Implausible max HP (garbage struct / title screen) is ignored. */
    putf(P0 + 0x110, 1.0e20f);
    putf(P0 + 0x108, 12.0f);
    tj_cheats_apply_once();
    CHECK(getf(P0 + 0x108) == 12.0f);
    CHECK(tj_cheat_set_value(TJ_CHEAT_INF_HP, 0) == 1);

    /* Regression: Never Hungry must NEVER set NeverSubFood (nonzero skips
     * `bl 0x4C980` prey subtraction in func_0005BEB8, making carcasses infinite).
     * It only tops up stomach fullness and actively clears NeverSubFood to 0. */
    s_ram[0xC03F77] = 1;   /* stale value from an earlier toggle version */
    CHECK(tj_cheat_set_value(TJ_CHEAT_NO_HUNGER, 1) == 1);
    CHECK(vm_read8(0xC03F77u) == 0);   /* cleared immediately on enable */
    tj_cheats_apply_once();
    CHECK(vm_read8(0xC03F77u) == 0);
    CHECK(getf(P0 + 0x188) == 150.0f && getf(P1 + 0x188) == 150.0f);
    /* External writer sets NeverSubFood again: worker clears it back to 0. */
    s_ram[0xC03F77] = 1;
    putf(P0 + 0x188, 40.0f);
    tj_cheats_apply_once();
    CHECK(vm_read8(0xC03F77u) == 0 && getf(P0 + 0x188) == 150.0f);
    /* Disable stops stomach maintenance and still leaves NeverSubFood at 0. */
    CHECK(tj_cheat_set_value(TJ_CHEAT_NO_HUNGER, 0) == 1);
    putf(P0 + 0x188, 40.0f);
    tj_cheats_apply_once();
    CHECK(vm_read8(0xC03F77u) == 0 && getf(P0 + 0x188) == 40.0f);

    /* Infinite Stamina + Strong Attack flags and scene-reset resilience. */
    CHECK(tj_cheat_set_value(TJ_CHEAT_INF_STAMINA, 1) == 1);
    CHECK(tj_cheat_set_value(TJ_CHEAT_STRONG_ATK, 1) == 1);
    tj_cheats_apply_once();
    CHECK(vm_read8(0xC03F76u) == 1 && vm_read8(0xC03F75u) == 1);
    /* Game's debug init (func_C9F54 equivalent) zeroes flags on scene load. */
    s_ram[0xC03F76] = 0; s_ram[0xC03F75] = 0;
    tj_cheats_apply_once();
    CHECK(vm_read8(0xC03F76u) == 1 && vm_read8(0xC03F75u) == 1);
    CHECK(tj_cheat_set_value(TJ_CHEAT_INF_STAMINA, 0) == 1);
    CHECK(tj_cheat_set_value(TJ_CHEAT_STRONG_ATK, 0) == 1);
    CHECK(vm_read8(0xC03F76u) == 0 && vm_read8(0xC03F75u) == 0);

    /* Zero Toxicity zeroes the 0..100 toxicity field. */
    putf(P0 + 0x19c, 88.5f);
    CHECK(tj_cheat_set_value(TJ_CHEAT_NO_TOXIN, 1) == 1);
    tj_cheats_apply_once();
    CHECK(getf(P0 + 0x19c) == 0.0f);
    CHECK(tj_cheat_set_value(TJ_CHEAT_NO_TOXIN, 0) == 1);

    /* Move Speed multiplier: 1x..2x applied only to player structs, never NPCs. */
    init_scene(0x3D08A0u, P0, P1);
    CHECK(tj_move_speed_mult(P0) == 1.0f && tj_move_speed_mult(0x00A00000u) == 1.0f);
    CHECK(speed_reg->set(5) == 1);   /* index 5 -> 1.5x */
    CHECK(speed_reg->get() == 5 && tj_cheat_value(TJ_CHEAT_MOVE_SPEED) == 5);
    CHECK(std::fabs(tj_move_speed_mult(P0) - 1.5f) < 1e-5f);
    CHECK(std::fabs(tj_move_speed_mult(P1) - 1.5f) < 1e-5f);
    CHECK(tj_move_speed_mult(0x00A00000u) == 1.0f);  /* NPC unchanged */
    CHECK(speed_reg->set(10) == 1);  /* 2x */
    CHECK(std::fabs(tj_move_speed_mult(P0) - 2.0f) < 1e-5f);
    CHECK(speed_reg->set(11) == -1 && speed_reg->get() == 10);
    CHECK(speed_reg->set(-1) == -1 && speed_reg->get() == 10);
    /* Title screen (null player pointers) never scales. */
    init_scene(0x3D08A0u, 0, 0);
    CHECK(tj_move_speed_mult(P0) == 1.0f);
    /* Invalid player-array base returns 1.0x too. */
    put32(0x359220u - 0x5bb0u, 0xDEAD0000u);
    CHECK(tj_move_speed_mult(P0) == 1.0f);
    CHECK(tj_cheat_set_value(TJ_CHEAT_MOVE_SPEED, 0) == 1);

    /* Refill action works once with all toggles Off, and reports unavailable on menus. */
    init_scene(0x3D08A0u, P0, P1);
    CHECK(tj_cheat_set_value(TJ_CHEAT_REFILL_NOW, 1) == -1);
    CHECK(tj_cheat_set_value(TJ_CHEAT_REFILL_NOW, 0) == 1);
    CHECK(getf(P0 + 0x108) == 200.0f && getf(P0 + 0x188) == 150.0f);

    /* Title screen / bad pointers: no writes to player structs or flags. */
    init_scene(0x3D08A0u, 0, 0);   /* null player pointers */
    for (int i = 0; i < 5; i++) CHECK(tj_cheat_set_value(i, 1) == 1);
    /* Also corrupt one flag slot pointer to an out-of-range address. */
    put32(0x359220u - 0x59e0u, 0xDEAD0000u);
    s_writes = 0;
    tj_cheats_apply_once();
    CHECK(s_writes == 0);
    /* Unexpected non-boolean byte content (7) is never clobbered. */
    put32(0x359220u - 0x59e0u, 0xC03F76u);
    s_ram[0xC03F76] = 7;
    s_writes = 0;
    tj_cheats_apply_once();
    CHECK(s_ram[0xC03F76] == 7);
    CHECK(tj_cheat_set_value(TJ_CHEAT_INF_STAMINA, 0) == 1);  /* disabled: writes 0 via write_flag? */
    /* cheat_set(0) calls write_flag(...,0) which respects cur>1 guard; reset byte manually for shutdown test. */
    s_ram[0xC03F76] = 1;
    tj_cheats_shutdown();
    CHECK(vm_read8(0xC03F76u) == 0 && vm_read8(0xC03F77u) == 0 && vm_read8(0xC03F75u) == 0);
    CHECK(s_writes >= 1);

    /* Cheat -> Casual notification: queued on real changes, consumed on apply tick only. */
    tj_cheats_shutdown();
    init_scene(0x3D08A0u, P0, P1);
    tj_cheats_apply_once();
    s_casual_calls = 0;
    tj_cheats_apply_once();
    CHECK(s_casual_calls == 0);                            /* idle defaults: silent */
    CHECK(tj_cheat_set_value(TJ_CHEAT_NO_TOXIN, 0) == 1);  /* Off -> Off: no change */
    tj_cheats_apply_once();
    CHECK(s_casual_calls == 0);
    CHECK(tj_cheat_set_value(TJ_CHEAT_NO_TOXIN, 1) == 1);  /* Off -> On: dirty */
    CHECK(s_casual_calls == 0);                            /* not sent inline */
    tj_cheats_apply_once();
    CHECK(s_casual_calls == 1);
    tj_cheats_apply_once();
    CHECK(s_casual_calls == 1);                            /* dirty flag consumed */
    /* Failed refill on menu (null player pointers) does not mark Casual. */
    CHECK(tj_cheat_set_value(TJ_CHEAT_NO_TOXIN, 0) == 1);
    tj_cheats_apply_once();
    init_scene(0x3D08A0u, 0, 0);
    tj_cheats_apply_once();
    s_casual_calls = 0;
    CHECK(tj_cheat_set_value(TJ_CHEAT_REFILL_NOW, 0) == -1);
    tj_cheats_apply_once();
    CHECK(s_casual_calls == 0);
    /* Successful one-shot refill marks Casual even with every toggle left Off. */
    init_scene(0x3D08A0u, P0, P1);
    putf(P0 + 0x108, 50.0f);
    tj_cheats_apply_once();
    s_casual_calls = 0;
    CHECK(tj_cheat_set_value(TJ_CHEAT_REFILL_NOW, 0) == 1);
    tj_cheats_apply_once();
    CHECK(s_casual_calls == 1);
    /* Invalid set values never mark Casual. */
    CHECK(tj_cheat_set_value(TJ_CHEAT_INF_HP, 7) == -1);
    tj_cheats_apply_once();
    CHECK(s_casual_calls == 1);
    tj_cheats_shutdown();

    printf("backend tests passed\n");
    return 0;
}
'''


class CheatMenuTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls._td_obj = tempfile.TemporaryDirectory(prefix="tj_cheat_test_")
        cls.td = Path(cls._td_obj.name)
        cls.recomp = materialize_patched_ps3recomp(cls.td / "ps3recomp")

    @classmethod
    def tearDownClass(cls):
        cls._td_obj.cleanup()

    def test_patch_registered_and_clean_apply(self):
        names = patch_names()
        self.assertIn(PATCH_NAME, names)
        self.assertEqual(names[-1], PATCH_NAME)
        self.assertLess(names.index("tj-overlay-zh.patch"), names.index(PATCH_NAME))
        self.assertLess(names.index("tj-flipgov-region.patch"), names.index(PATCH_NAME))

        ps1 = (ROOT / "scripts/tj_build_all.ps1").read_text(encoding="utf-8")
        pinned = re.search(r"\$PinnedRecomp = '([0-9a-f]{40})'", ps1).group(1)
        self.assertRegex(pinned, r"^[0-9a-f]{40}$")

        # Independent clean apply check.
        with tempfile.TemporaryDirectory(prefix="tj_cheat_apply_") as td:
            dst = Path(td) / "ps3recomp"
            if materialize_patched_ps3recomp(dst) is None:
                self.skipTest("no local ps3recomp git checkout with pinned commit")
            pad_c = (dst / "libs/input/cellPad.c").read_text(encoding="utf-8")
            backend = (dst / "libs/video/rsx_d3d12_backend.c").read_text(encoding="utf-8")
            self.assertIn("cellPad_overlay_register_cheat", pad_c)
            self.assertIn("pad_ovl_draw_cheats", pad_c)
            self.assertIn("PAD_OVL_PAGE_CHEATS", pad_c)
            self.assertIn("wp == VK_F3", backend)
            self.assertIn("if (s_ovl_page == PAD_OVL_PAGE_CHEATS) { pad_ovl_cheats_key(vk, lp); return; }", pad_c)

        if self.recomp is None:
            self.skipTest("no local ps3recomp git checkout with pinned commit")

        # CMake and main.cpp wiring.
        cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("src/tj_cheats.cpp", cmake)
        main_cpp = (ROOT / "src/main.cpp").read_text(encoding="utf-8")
        self.assertIn("tj_cheats_init();", main_cpp)
        self.assertIn("tj_cheats_shutdown();", main_cpp)

    def test_overlay_interaction_and_render(self):
        if self.recomp is None:
            self.skipTest("patched ps3recomp tree unavailable")
        zig = find_zig()
        if not zig:
            self.skipTest("zig unavailable")
        cfile = self.td / "overlay_harness.c"
        cfile.write_text(OVERLAY_HARNESS_C, encoding="utf-8")
        exe = self.td / "overlay_harness.exe"
        env = dict(os.environ)
        env.setdefault("ZIG_GLOBAL_CACHE_DIR", str(ROOT / ".build/zig-cache-fsr"))
        env.setdefault("ZIG_LOCAL_CACHE_DIR", str(ROOT / ".build/zig-local-cache-fsr"))
        cmd = [zig, "cc", "-target", "x86_64-windows-gnu", "-O1", "-fms-extensions",
               "-I" + str(self.recomp / "libs/input"), "-I" + str(self.recomp / "include"),
               str(cfile), "-o", str(exe), "-lgdi32", "-luser32"]
        c = subprocess.run(cmd, capture_output=True, text=True, env=env)
        self.assertEqual(c.returncode, 0, c.stdout + c.stderr)

        outdir = self.td / "out"
        outdir.mkdir(exist_ok=True)
        shots = ROOT / ".build" / "cheat_shots"
        shots.mkdir(parents=True, exist_ok=True)
        base_env = {k: v for k, v in os.environ.items()
                    if k not in ("TJ_OVERLAY_LANG", "TJ_UI_LANG", "TJ_OPTIONS_FILE", "TJ_CONTROLS_FILE")}
        # Isolate ini writes into temp dir.
        base_env["TJ_CONTROLS_FILE"] = str(outdir / "controls.ini")
        base_env["TJ_OPTIONS_FILE"] = str(outdir / "options.ini")

        for mode, lang in [("zh", "zh"), ("en", "en"), ("expect_zh", "zh"), ("expect_en", "en")]:
            e = dict(base_env, TJ_OVERLAY_LANG=lang)
            p = subprocess.run([str(exe), mode, str(outdir)], env=e, capture_output=True, text=True)
            self.assertEqual(p.returncode, 0, f"{mode}: {p.stdout}\n{p.stderr}")

        for name in ["cheats_zh", "cheats_zh_ps", "cheats_en"]:
            raw = (outdir / f"{name}.bgra").read_bytes()
            self.assertEqual(len(raw), 1024 * 640 * 4)
            self.assertGreater(max(raw[i] for i in range(0, len(raw), 64)), 150, name)
            write_png(shots / f"{name}.png", 1024, 640, raw)

    def test_post_lift_move_speed_hook(self):
        import importlib.util
        import sys
        scripts_dir = str(ROOT / "scripts")
        sys.path.insert(0, scripts_dir)
        try:
            spec = importlib.util.spec_from_file_location("post_lift_cheat_test", ROOT / "scripts/post_lift.py")
            mod = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(mod)
        finally:
            if sys.path and sys.path[0] == scripts_dir:
                sys.path.remove(scripts_dir)

        with tempfile.TemporaryDirectory() as td:
            f = Path(td) / "unit.cpp"
            f.write_text("void func_0006A4EC(ppu_context* ctx) {\n"
                         "loc_0006A660:\n"
                         "        ctx->fpr[30] = ctx->fpr[30];\n}\n", encoding="utf-8")
            self.assertEqual(mod.patch_move_speed_file(str(f)), 1)
            first = f.read_bytes()
            self.assertIn(b"/* tj-move-speed-mult */", first)
            self.assertIn(b"tj_move_speed_mult((uint32_t)ctx->gpr[30])", first)
            # Hook sits right after label and before speed store/use.
            self.assertLess(first.index(b"loc_0006A660:"), first.index(b"/* tj-move-speed-mult */"))
            self.assertLess(first.index(b"/* tj-move-speed-mult */"), first.index(b"ctx->fpr[30] = ctx->fpr[30];"))
            # Second run is idempotent (no byte or timestamp churn).
            self.assertEqual(mod.patch_move_speed_file(str(f)), 1)
            self.assertEqual(f.read_bytes(), first)
            # Ambiguous label in same function raises RuntimeError.
            f.write_text("void func_0006A4EC(ppu_context* ctx) {\nloc_0006A660:\nloc_0006A660:\n}\n", encoding="utf-8")
            with self.assertRaises(RuntimeError):
                mod.patch_move_speed_file(str(f))

        # Also verify the real lifted function block in local generated tree (if present).
        real = ROOT / "generated/ppu_recomp_000.cpp"
        if real.is_file():
            txt = real.read_text(encoding="utf-8", errors="ignore")
            start = txt.find("void func_0006A4EC(ppu_context* ctx) {")
            self.assertGreaterEqual(start, 0)
            end = txt.find("\n}\n", start) + 4
            with tempfile.TemporaryDirectory() as td:
                rf = Path(td) / "real.cpp"
                rf.write_text(txt[start:end], encoding="utf-8")
                self.assertEqual(mod.patch_move_speed_file(str(rf)), 1)
                out = rf.read_text(encoding="utf-8")
                self.assertEqual(out.count("/* tj-move-speed-mult */"), 1)
                self.assertLess(out.index("loc_0006A660:"), out.index("tj_move_speed_mult"))
                self.assertLess(out.index("tj_move_speed_mult"), out.index("vm_write32(ctx->gpr[1] + 0xB0"))

        ps_src = (ROOT / "scripts/post_lift.py").read_text(encoding="utf-8")
        self.assertIn("if patch_move_speed_file(path):", ps_src)
        self.assertIn('"--move-speed-only"', ps_src)

    def test_backend_logic(self):
        zig = find_zig()
        if not zig:
            self.skipTest("zig unavailable")
        cpp = self.td / "backend_test.cpp"
        cpp.write_text(BACKEND_TEST_CPP, encoding="utf-8")
        exe = self.td / "backend_test.exe"
        env = dict(os.environ)
        env.setdefault("ZIG_GLOBAL_CACHE_DIR", str(ROOT / ".build/zig-cache-fsr"))
        env.setdefault("ZIG_LOCAL_CACHE_DIR", str(ROOT / ".build/zig-local-cache-fsr"))
        cmd = [zig, "c++", "-target", "x86_64-windows-gnu", "-O1", "-std=c++17",
               "-I" + str(ROOT / "src"), str(ROOT / "src/tj_cheats.cpp"), str(cpp),
               "-o", str(exe)]
        c = subprocess.run(cmd, capture_output=True, text=True, env=env)
        self.assertEqual(c.returncode, 0, c.stdout + c.stderr)
        p = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        self.assertIn("backend tests passed", p.stdout)


if __name__ == "__main__":
    unittest.main()
