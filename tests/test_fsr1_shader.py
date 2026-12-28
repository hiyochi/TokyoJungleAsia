"""Compile the game's exact FSR 1 HLSL with D3DCompiler_47 and check CPU constants.

Pure Python (ctypes -> d3dcompiler_47.dll) for the shader part; the CPU constant
check compiles a small C program when clang-cl/clang is available and skips
otherwise (same convention as tests/test_launcher_iso.py).
"""
import ast
import ctypes
import io
import math
import os
import tarfile
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from ctypes import wintypes

ROOT = Path(__file__).resolve().parents[1]
FSR_DIR = ROOT / "third_party" / "fsr1"


def wrap_hlsl():
    text = (FSR_DIR / "tj_fsr1_wrap.h").read_text(encoding="utf-8")
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    text = re.sub(r"//[^\n]*", "", text)
    out = {}
    for name in ("tj_fsr1_pre_hlsl", "tj_fsr1_mid_hlsl", "tj_fsr1_post_hlsl"):
        m = re.search(name + r"\[\]\s*=\s*((?:\"(?:\\.|[^\"\\])*\"\s*)+);", text)
        if not m:
            raise AssertionError(f"missing C string array {name}")
        parts = re.findall(r"\"(?:\\.|[^\"\\])*\"", m.group(1))
        out[name] = "".join(ast.literal_eval(p) for p in parts)
    return (
        out["tj_fsr1_pre_hlsl"]
        + (FSR_DIR / "ffx_a.h").read_text(encoding="utf-8")
        + out["tj_fsr1_mid_hlsl"]
        + (FSR_DIR / "ffx_fsr1.h").read_text(encoding="utf-8")
        + out["tj_fsr1_post_hlsl"]
    ).encode("utf-8")


def d3dcompile(source, entry, target):
    dll = ctypes.WinDLL("d3dcompiler_47.dll")
    fn = dll.D3DCompile
    fn.argtypes = [
        ctypes.c_char_p, ctypes.c_size_t, ctypes.c_char_p,
        ctypes.c_void_p, ctypes.c_void_p, ctypes.c_char_p, ctypes.c_char_p,
        wintypes.UINT, wintypes.UINT,
        ctypes.POINTER(ctypes.c_void_p), ctypes.POINTER(ctypes.c_void_p),
    ]
    fn.restype = ctypes.HRESULT

    def blob_data(b):
        if not b:
            return b""
        vtbl = ctypes.cast(b, ctypes.POINTER(ctypes.POINTER(ctypes.c_void_p))).contents
        get_ptr = ctypes.WINFUNCTYPE(ctypes.c_void_p, ctypes.c_void_p)(vtbl[3])
        get_size = ctypes.WINFUNCTYPE(ctypes.c_size_t, ctypes.c_void_p)(vtbl[4])
        release = ctypes.WINFUNCTYPE(ctypes.c_ulong, ctypes.c_void_p)(vtbl[2])
        data = ctypes.string_at(get_ptr(b), get_size(b))
        release(b)
        return data

    out, err = ctypes.c_void_p(), ctypes.c_void_p()
    hr = fn(source, len(source), b"tj_fsr1", None, None,
            entry.encode(), target.encode(), 0, 0, ctypes.byref(out), ctypes.byref(err))
    msg = blob_data(err.value).decode("utf-8", "replace")
    code = blob_data(out.value) if hr == 0 else b""
    return hr, code, msg


class Fsr1ShaderTest(unittest.TestCase):
    def test_mit_license_present(self):
        self.assertTrue((FSR_DIR / "LICENSE.txt").is_file())
        text = (FSR_DIR / "LICENSE.txt").read_text(encoding="utf-8")
        self.assertIn("Advanced Micro Devices", text)
        self.assertIn("Permission is hereby granted", text)

    def test_hlsl_compiles(self):
        if sys.platform != "win32":
            self.skipTest("D3DCompiler_47 is Windows-only")
        src = wrap_hlsl()
        for entry, target in [("fsr_vs", "vs_5_0"), ("easu_ps", "ps_5_0"),
                              ("rcas_ps", "ps_5_0"), ("blit_ps", "ps_5_0")]:
            hr, code, msg = d3dcompile(src, entry, target)
            self.assertEqual(hr, 0, f"{entry} failed (0x{hr & 0xffffffff:08x}): {msg}")
            self.assertGreater(len(code), 64, entry)
            self.assertEqual(msg.strip(), "", f"{entry} compiler warnings: {msg}")

    def test_cpu_constants(self):
        compiler = shutil.which("clang-cl") or shutil.which("clang") or next(
            (p for p in [r"C:\Program Files\LLVM\bin\clang-cl.exe"] if Path(p).is_file()), None)
        if not compiler:
            self.skipTest("clang-cl/clang not found for CPU constant check")
        c = r'''
#include <stdint.h>
#include <stdlib.h>
#include <math.h>
#include <stdio.h>
#define A_CPU 1
#include "ffx_a.h"
#include "ffx_fsr1.h"
int main(void) {
    uint32_t c0[4], c1[4], c2[4], c3[4], r[4];
    FsrEasuCon(c0, c1, c2, c3, 1280.0f, 720.0f, 1280.0f, 720.0f, 1920.0f, 1080.0f);
    FsrRcasCon(r, 1.0f);
    union { uint32_t u; float f; } a, b;
    a.u = c0[0]; b.u = r[0];
    printf("%.6f %.6f\n", a.f, b.f);
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as td:
            src = Path(td) / "cpu.c"
            exe = Path(td) / ("cpu.exe" if sys.platform == "win32" else "cpu")
            src.write_text(c)
            if Path(compiler).name.lower().startswith("clang-cl"):
                cmd = [compiler, "/nologo", f"/I{FSR_DIR}", str(src), f"/Fe:{exe}"]
            else:
                cmd = [compiler, f"-I{FSR_DIR}", str(src), "-o", str(exe)]
            p = subprocess.run(cmd, capture_output=True, text=True)
            self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stderr)
            got_scale, got_rcas = map(float, run.stdout.split())
            self.assertAlmostEqual(got_scale, 1280.0 / 1920.0, places=5)
            self.assertAlmostEqual(got_rcas, math.exp2(-1.0), places=5)


class Fsr1PatchWiringTest(unittest.TestCase):
    def test_registered_and_clean_apply(self):
        ps1 = (ROOT / "scripts" / "tj_build_all.ps1").read_text(encoding="utf-8")
        self.assertIn("'tj-fsr1.patch'", ps1)
        self.assertLess(ps1.index("'tj-ce-imports.patch'"), ps1.index("'tj-fsr1.patch'"))
        cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("TJ_FSR1", cmake)
        self.assertIn("third_party/fsr1", cmake)
        patch = (ROOT / "patches" / "ps3recomp" / "tj-fsr1.patch").read_text(encoding="utf-8")
        self.assertIn("FsrEasuCon", patch)
        self.assertIn("TJ_OUTPUT_MONITOR", patch)

        # Full clean-room check when a ps3recomp clone with the pinned commit is around.
        import subprocess
        pinned = re.search(r"\$PinnedRecomp = '([0-9a-f]{40})'", ps1).group(1)
        names = re.findall(r"'([^']+)'", re.search(r"(?s)\$Patches = @\((.*?)\)", ps1).group(1))
        cands = [os.environ.get("PS3RECOMP_DIR"), ROOT / ".build/ps3recomp_clean",
                 ROOT / ".build/ps3recomp", ROOT.parent / "ps3recomp"]
        repo = None
        for c in cands:
            if not c:
                continue
            p = Path(c)
            if (p / ".git").is_dir() and subprocess.run(
                    ["git", "-C", str(p), "cat-file", "-e", pinned + "^{commit}"],
                    capture_output=True).returncode == 0:
                repo = p
                break
        if not repo:
            self.skipTest("no local ps3recomp git checkout with the pinned commit")
        self.assertIn("tj-fsr1.patch", names)
        arc = subprocess.run(["git", "-C", str(repo), "archive", "--format=tar", pinned],
                             capture_output=True, check=True)
        with tempfile.TemporaryDirectory() as td:
            with tarfile.open(fileobj=io.BytesIO(arc.stdout), mode="r:") as tf:
                tf.extractall(td, filter="data")
            for name in names:
                r = subprocess.run(
                    ["git", "apply", "--whitespace=nowarn", str(ROOT / "patches" / "ps3recomp" / name)],
                    cwd=td, capture_output=True, text=True)
                self.assertEqual(r.returncode, 0, f"{name}: {r.stderr}")
            out = (Path(td) / "libs/video/rsx_d3d12_backend.c").read_text(encoding="utf-8")
            self.assertIn("static int d3d12_fsr_draw(", out)


if __name__ == "__main__":
    unittest.main()
