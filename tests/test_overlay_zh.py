"""Tests for bilingual (English / Simplified Chinese) F1 Options and F2 Controls overlay.

Compiles a C harness that #includes patched libs/input/cellPad.c (same approach as
tests/pad_slots/main.c) with zig cc or clang-cl, checks language priority and
translation coverage, and renders real 1024x640 GDI bitmaps via
cellPad_overlay_render into PNGs for verification.
"""
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib

ROOT = Path(__file__).resolve().parents[1]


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


def find_recomp():
    cands = [os.environ.get("PS3RECOMP_DIR"), ROOT / ".build/ps3recomp_clean",
             ROOT / ".build/ps3recomp", ROOT.parent / "ps3recomp"]
    for c in cands:
        if c and (Path(c) / "libs/input/cellPad.c").is_file():
            txt = (Path(c) / "libs/input/cellPad.c").read_text(encoding="utf-8", errors="ignore")
            if "pad_ovl_tr" in txt:
                return Path(c)
    return None


def write_png(path, w, h, bgra):
    # Composite BGRA (alpha=235) over dark background to RGB PNG (stdlib only).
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


HARNESS_C = r'''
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

static int s_vals[8] = {1, 3, 2, 1, 1, 4, 1, 0}; /* option indices (0..4 for pct lists) */
static int fake_get(int idx) { return s_vals[idx]; }
static int fake_set(int idx, int v) { s_vals[idx] = v; return 1; }
static int f0(void) { return fake_get(0); } static int s0(int v) { return fake_set(0, v); }
static int f1(void) { return fake_get(1); } static int s1(int v) { return fake_set(1, v); }
static int f2(void) { return fake_get(2); } static int s2(int v) { return fake_set(2, v); }
static int f3(void) { return fake_get(3); } static int s3(int v) { return fake_set(3, v); }
static int f4(void) { return fake_get(4); } static int s4(int v) { return fake_set(4, v); }
static int f5(void) { return fake_get(5); } static int s5(int v) { return fake_set(5, v); }
static int f6(void) { return fake_get(6); } static int s6(int v) { return fake_set(6, v); }
static int f7(void) { return fake_get(7); } static int s7(int v) { return fake_set(7, v); }

static void register_game_options(void) {
    static const char* const off_on[] = {"Off", "On"};
    static const char* const aa[] = {"Off", "FXAA", "SMAA", "FSR 1"};
    static const char* const pct[] = {"0%", "25%", "50%", "75%", "100%"};
    static const char* const prompts[] = {"PS3", "Auto"};
    static const char* const quit[] = {"Quit"};
    cellPad_overlay_register_option("FPS counter", "Frames per second in the top-left corner.", off_on, 2, f0, s0);
    cellPad_overlay_register_option("Smoothing", "Softens jagged edges. FSR 1 also upscales and sharpens to the screen.", aa, 4, f1, s1);
    cellPad_overlay_register_option("Sharpening", "FSR 1 sharpness (RCAS). Used when Smoothing is FSR 1.", pct, 5, f2, s2);
    cellPad_overlay_register_option("Button prompts",
        "Auto: your keys, or Xbox buttons with an Xbox controller. PS3: the original buttons.", prompts, 2, f3, s3);
    cellPad_overlay_register_option("Vibration", "Controller rumble.", off_on, 2, f4, s4);
    cellPad_overlay_register_option("Volume", "All game sound: music, effects and movies.", pct, 5, f5, s5);
    cellPad_overlay_register_option("Skip intro", "Goes straight to the title screen when the game starts.", off_on, 2, f6, s6);
    cellPad_overlay_register_option("Quit to desktop", "Closes the game. Anything not saved yet is lost.", quit, 1, f7, s7);
}

static int dump_bgra(const char* dir, const char* name) {
    unsigned char buf[1024 * 640 * 4];
    memset(buf, 0, sizeof(buf));
    if (!cellPad_overlay_render(buf, 1024 * 4, 1024, 640)) {
        pad_ovl_changed();
        if (!cellPad_overlay_render(buf, 1024 * 4, 1024, 640)) return 0;
    }
    char path[1024];
    snprintf(path, sizeof(path), "%s/%s.bgra", dir, name);
    FILE* f = fopen(path, "wb");
    if (!f) return 0;
    size_t n = fwrite(buf, 1, sizeof(buf), f);
    fclose(f);
    return n == sizeof(buf);
}

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #c); return 1; } } while (0)

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    const char* mode = argv[1];
    const char* outdir = argv[2];
    register_game_options();
    if (!strcmp(mode, "zh")) {
        CHECK(pad_ovl_lang_zh() == 1);
        CHECK(strcmp(pad_ovl_tr("Smoothing"), "Smoothing") != 0);
        CHECK(strcmp(pad_ovl_tr("Off"), "Off") != 0);
        CHECK(!strcmp(pad_ovl_tr("FSR 1"), "FSR 1"));
        CHECK(!strcmp(pad_ovl_tr("SMAA"), "SMAA"));
        CHECK(!strcmp(pad_ovl_tr("50%"), "50%"));
        for (int i = 0; i < (int)s_ovl_opt_count; i++) {
            const PadOvlOption* o = &s_ovl_opts[i];
            CHECK(strcmp(pad_ovl_tr(o->label), o->label) != 0);
            CHECK(o->help && strcmp(pad_ovl_tr(o->help), o->help) != 0);
        }
        for (int i = 0; i < PAD_ACT_COUNT; i++) {
            if (i == 7) continue; /* R2 stays R2 */
            CHECK(strcmp(pad_ovl_tr(s_ovl_labels[i]), s_ovl_labels[i]) != 0);
        }
        /* Open Options page and change Smoothing so the saved status shows. */
        cellPad_overlay_page_key(1);
        s_ovl_opt_row = 1;
        cellPad_overlay_key(VK_RIGHT, 0);
        CHECK(strstr(s_ovl_opt_status, "\xef\xbc\x88") != NULL || strlen(s_ovl_opt_status) > 0);
        CHECK(dump_bgra(outdir, "options_zh"));
        cellPad_overlay_page_key(0);
        CHECK(dump_bgra(outdir, "controls_zh"));
        s_ps_pad = 1; pad_ovl_changed();
        cellPad_overlay_page_key(1);
        CHECK(dump_bgra(outdir, "options_zh_ps"));
        cellPad_overlay_page_key(0);
        CHECK(dump_bgra(outdir, "controls_zh_ps"));
    } else if (!strcmp(mode, "en")) {
        CHECK(pad_ovl_lang_zh() == 0);
        CHECK(!strcmp(pad_ovl_tr("Smoothing"), "Smoothing"));
        CHECK(!strcmp(pad_ovl_tr("Off"), "Off"));
        cellPad_overlay_page_key(1);
        s_ovl_opt_row = 1;
        cellPad_overlay_key(VK_RIGHT, 0);
        CHECK(dump_bgra(outdir, "options_en"));
        cellPad_overlay_page_key(0);
        CHECK(dump_bgra(outdir, "controls_en"));
    } else if (!strcmp(mode, "expect_zh")) {
        CHECK(pad_ovl_lang_zh() == 1);
        return 0;
    } else if (!strcmp(mode, "expect_en")) {
        CHECK(pad_ovl_lang_zh() == 0);
        return 0;
    }
    return 0;
}
'''


class OverlayZhTest(unittest.TestCase):
    def test_option_strings_have_chinese_translations(self):
        # Every label/help registered by the renderer must be in cellPad.c's table.
        ps3_src = find_recomp()
        if ps3_src is None:
            self.skipTest("patched ps3recomp checkout not found")
        backend = (ps3_src / "libs/video/rsx_d3d12_backend.c").read_text(encoding="utf-8")
        pad_c = (ps3_src / "libs/input/cellPad.c").read_text(encoding="utf-8")
        table_part = pad_c.split("static const char* pad_ovl_tr(", 1)[1].split("static void pad_ovl_hold_all(", 1)[0]
        tr_keys = set(re.findall(r'\{"((?:\\.|[^"\\])*)",\s*"', table_part))
        for call in re.findall(r'cellPad_overlay_register_option\((.*?)\);', backend, re.S):
            strings = re.findall(r'"((?:\\.|[^"\\])*)"', call.split("s_tj_")[0])
            # Labels/help are plain string literals in the first two args (and prompt_values handled via s_tr).
            label = re.findall(r'^\s*"((?:\\.|[^"\\])*)"', call, re.M)
            for s in label:
                self.assertIn(s, tr_keys, f"option label/help missing zh translation: {s}")
        self.assertIn("tj-overlay-zh.patch", (ROOT / "scripts/tj_build_all.ps1").read_text(encoding="utf-8"))

    def test_harness_compile_and_render(self):
        recomp = find_recomp()
        if recomp is None:
            self.skipTest("patched ps3recomp checkout not found")
        zig = find_zig()
        clang_cl = shutil.which("clang-cl") or (r"C:\Program Files\LLVM\bin\clang-cl.exe" if Path(r"C:\Program Files\LLVM\bin\clang-cl.exe").is_file() else None)

        with tempfile.TemporaryDirectory(prefix="tj_ovl_zh_") as td:
            tdp = Path(td)
            cfile = tdp / "harness.c"
            cfile.write_text(HARNESS_C, encoding="utf-8")
            incs = ["-I" + str(recomp / "libs/input"), "-I" + str(recomp / "include")]
            out_exe = tdp / "harness.exe"
            env = dict(os.environ)
            if zig:
                env.setdefault("ZIG_GLOBAL_CACHE_DIR", str(ROOT / ".build/zig-cache-fsr"))
                env.setdefault("ZIG_LOCAL_CACHE_DIR", str(ROOT / ".build/zig-local-cache-fsr"))
                cmd = [zig, "cc", "-target", "x86_64-windows-gnu", "-O1", "-fms-extensions", *incs,
                       str(cfile), "-o", str(out_exe), "-lgdi32", "-luser32"]
                c = subprocess.run(cmd, capture_output=True, text=True, env=env)
                self.assertEqual(c.returncode, 0, c.stdout + c.stderr)
            else:
                self.assertIsNotNone(clang_cl, "neither zig nor clang-cl found")
                if not os.environ.get("INCLUDE"):
                    self.skipTest("clang-cl found but INCLUDE env not set and no zig available")
                cmd = [clang_cl, "/nologo", "/utf-8", f"/I{recomp / 'libs/input'}", f"/I{recomp / 'include'}",
                       str(cfile), f"/Fe:{out_exe}", "/link", "gdi32.lib", "user32.lib"]
                c = subprocess.run(cmd, capture_output=True, text=True, env=env, shell=False)
                self.assertEqual(c.returncode, 0, c.stdout + c.stderr)

            base_env = {k: v for k, v in os.environ.items() if k not in ("TJ_OVERLAY_LANG", "TJ_UI_LANG", "TJ_OPTIONS_FILE")}
            outdir = tdp / "out"
            outdir.mkdir()

            # Language priority checks.
            e = dict(base_env, TJ_OVERLAY_LANG="zh"); self.assertEqual(subprocess.run([str(out_exe), "expect_zh", str(outdir)], env=e, capture_output=True).returncode, 0)
            e = dict(base_env, TJ_OVERLAY_LANG="en"); self.assertEqual(subprocess.run([str(out_exe), "expect_en", str(outdir)], env=e, capture_output=True).returncode, 0)
            # Priority: TJ_OVERLAY_LANG > TJ_UI_LANG > TJ_OPTIONS_FILE ini > OS language.
            ini = tdp / "options.ini"
            ini.write_text("[launcher]\nui_lang=zh\n", encoding="ascii")
            e = dict(base_env, TJ_OVERLAY_LANG="en", TJ_UI_LANG="zh", TJ_OPTIONS_FILE=str(ini))
            self.assertEqual(subprocess.run([str(out_exe), "expect_en", str(outdir)], env=e, capture_output=True).returncode, 0)
            e = dict(base_env, TJ_UI_LANG="zh", TJ_OPTIONS_FILE=str(ini))
            self.assertEqual(subprocess.run([str(out_exe), "expect_zh", str(outdir)], env=e, capture_output=True).returncode, 0)
            e = dict(base_env, TJ_OPTIONS_FILE=str(ini))
            self.assertEqual(subprocess.run([str(out_exe), "expect_zh", str(outdir)], env=e, capture_output=True).returncode, 0)
            ini.write_text("[launcher]\nui_lang=en\n", encoding="ascii")
            e = dict(base_env, TJ_OPTIONS_FILE=str(ini))
            self.assertEqual(subprocess.run([str(out_exe), "expect_en", str(outdir)], env=e, capture_output=True).returncode, 0)

            # Full renders (options + controls, Xbox and PS button hints, Chinese and English).
            for mode, tj_env in [("zh", "zh"), ("en", "en")]:
                e = dict(base_env, TJ_OVERLAY_LANG=tj_env)
                p = subprocess.run([str(out_exe), mode, str(outdir)], env=e, capture_output=True, text=True)
                self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
                expected = (["options_zh", "controls_zh", "options_zh_ps", "controls_zh_ps"] if mode == "zh"
                            else ["options_en", "controls_en"])
                for name in expected:
                    raw = (outdir / f"{name}.bgra").read_bytes()
                    self.assertEqual(len(raw), 1024 * 640 * 4)
                    # Non-blank: contains bright text pixels.
                    self.assertGreater(max(raw[i] for i in range(0, len(raw), 64)), 150, name)
                    out_png = ROOT / ".build/fsr_shots" / f"{name}_render.png"
                    out_png.parent.mkdir(parents=True, exist_ok=True)
                    write_png(out_png, 1024, 640, raw)


if __name__ == "__main__":
    unittest.main()
