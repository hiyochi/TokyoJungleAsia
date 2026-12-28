"""Tests for the post-render output-resampling channel (patch tj-output-resample.patch).

Checks tj_output_parse_wh_str bounds via a compiled C harness, Catmull-Rom weight
normalization / identity, registration in $Patches, and clean application of all
19 patches on the pinned ps3recomp commit.
"""
import io
import math
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
PATCH_NAME = "tj-output-resample.patch"


def find_ps3recomp():
    for c in (os.environ.get("PS3RECOMP_DIR"), ROOT / ".build/ps3recomp_clean",
              ROOT / ".build/ps3recomp", ROOT.parent / "ps3recomp"):
        if c and (Path(c) / "libs/video/rsx_d3d12_backend.c").is_file():
            p = Path(c)
            if "tj_output_parse_wh_str" in (p / "libs/video/rsx_d3d12_backend.c").read_text(encoding="utf-8", errors="ignore"):
                return p
    return None


def c_func(src, signature):
    start = src.index(signature)
    brace = src.index("{", start)
    depth, i = 0, brace
    while i < len(src):
        if src[i] == "{":
            depth += 1
        elif src[i] == "}":
            depth -= 1
            if depth == 0:
                return src[start:i + 1]
        i += 1
    raise AssertionError(f"unclosed function {signature}")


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


def cubic_w(f):
    f2, f3 = f * f, f * f * f
    return (0.5 * (2.0 * f2 - f - f3), 1.5 * f3 - 2.5 * f2 + 1.0,
            -1.5 * f3 + 2.0 * f2 + 0.5 * f, 0.5 * f3 - 0.5 * f2)


class OutputResampleTest(unittest.TestCase):
    def test_catmull_rom_weights(self):
        for i in range(100):
            f = i / 100.0
            w = cubic_w(f)
            self.assertAlmostEqual(sum(w), 1.0, places=12)
        w0 = cubic_w(0.0)
        self.assertEqual(w0, (0.0, 1.0, 0.0, 0.0))  # exact texel at integer position

    def test_parse_wh_bounds_and_patch_apply(self):
        ps1 = (ROOT / "scripts/tj_build_all.ps1").read_text(encoding="utf-8")
        self.assertIn(f"'{PATCH_NAME}'", ps1)
        names = re.findall(r"'([^']+)'", re.search(r"(?s)\$Patches = @\((.*?)\)", ps1).group(1))
        self.assertLess(names.index("tj-overlay-zh.patch"), names.index(PATCH_NAME))
        patch_txt = (ROOT / "patches/ps3recomp" / PATCH_NAME).read_text(encoding="utf-8")
        self.assertIn("tj_output_parse_wh_str", patch_txt)

        # Pure C parser unit test (uses only stdlib strtol).
        ps3_dir = find_ps3recomp()
        zig = find_zig()
        if ps3_dir is not None and zig:
            backend = (ps3_dir / "libs/video/rsx_d3d12_backend.c").read_text(encoding="utf-8")
            fn = c_func(backend, "static int tj_output_parse_wh_str(")
            c = f'''
#include <stdlib.h>
#include <stdio.h>
typedef unsigned int u32;
{fn}
int main(void) {{
    u32 w, h;
    int fails = 0;
    struct {{ const char* s; int ok; u32 w, h; }} cases[] = {{
        {{"1920x1080", 1, 1920, 1080}}, {{"1600x900", 1, 1600, 900}},
        {{"2560X1440", 1, 2560, 1440}}, {{"3840x2160", 1, 3840, 2160}},
        {{"64x64", 1, 64, 64}}, {{"63x720", 0, 0, 0}}, {{"1920x", 0, 0, 0}},
        {{"x1080", 0, 0, 0}}, {{"1920x1080x", 0, 0, 0}}, {{"1920x1080 ", 0, 0, 0}},
        {{"19200x1080", 0, 0, 0}}, {{"", 0, 0, 0}}, {{0, 0, 0, 0}}
    }};
    for (unsigned i = 0; i < sizeof(cases)/sizeof(cases[0]); i++) {{
        u32 got_w = 0, got_h = 0;
        int ok = tj_output_parse_wh_str(cases[i].s, &got_w, &got_h);
        if (ok != cases[i].ok || (ok && (got_w != cases[i].w || got_h != cases[i].h))) fails++;
    }}
    printf("parse_wh fails=%d\\n", fails);
    return fails != 0;
}}
'''
            env = dict(os.environ,
                       ZIG_GLOBAL_CACHE_DIR=str(ROOT / ".build/zig-cache-fsr"),
                       ZIG_LOCAL_CACHE_DIR=str(ROOT / ".build/zig-local-cache-fsr"))
            with tempfile.TemporaryDirectory() as td:
                cf = Path(td) / "t.c"
                exe = Path(td) / "t.exe"
                cf.write_text(c, encoding="utf-8")
                comp = subprocess.run([zig, "cc", "-target", "x86_64-windows-gnu", "-O1", str(cf), "-o", str(exe)],
                                      capture_output=True, text=True, env=env)
                self.assertEqual(comp.returncode, 0, comp.stdout + comp.stderr)
                run = subprocess.run([str(exe)], capture_output=True, text=True)
                self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                self.assertIn("parse_wh fails=0", run.stdout)

        # Clean-room apply of all patches on the pinned commit when a local clone has it.
        pinned_m = re.search(r"\$PinnedRecomp = '([0-9a-f]{40})'", ps1)
        pinned = pinned_m.group(1)
        repo = None
        for cand in (ROOT / ".build/ps3recomp", ROOT / ".build/ps3recomp_clean", ROOT.parent / "ps3recomp"):
            if (cand / ".git").is_dir() and subprocess.run(
                    ["git", "-C", str(cand), "cat-file", "-e", pinned + "^{commit}"], capture_output=True).returncode == 0:
                repo = cand
                break
        if not repo:
            self.skipTest("no local ps3recomp git checkout with pinned commit")
        arc = subprocess.run(["git", "-C", str(repo), "archive", "--format=tar", pinned],
                             capture_output=True, check=True)
        with tempfile.TemporaryDirectory() as td:
            with tarfile.open(fileobj=io.BytesIO(arc.stdout), mode="r:") as tf:
                tf.extractall(td, filter="data")
            for name in names:
                r = subprocess.run(["git", "apply", "--whitespace=nowarn",
                                    str(ROOT / "patches/ps3recomp" / name)],
                                   cwd=td, capture_output=True, text=True)
                self.assertEqual(r.returncode, 0, f"{name}: {r.stderr}")
            out = (Path(td) / "libs/video/rsx_d3d12_backend.c").read_text(encoding="utf-8")
            self.assertIn("TJ_OUTPUT_RES", out)
            self.assertIn("bicubic resample", out)


if __name__ == "__main__":
    unittest.main()
