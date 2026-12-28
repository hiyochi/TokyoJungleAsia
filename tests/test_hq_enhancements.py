"""Tests for tj-hq-enhancements.patch: HLSL compile (including postfx_ps) and DDS override header."""
import ctypes
import pathlib
import re
import subprocess
import tempfile
import unittest

REPO = pathlib.Path(__file__).resolve().parent.parent
FSR_DIR = REPO / "third_party" / "fsr1"
TEX_HDR = REPO / ".build" / "ps3recomp_clean" / "libs" / "video" / "rsx_tex_override.h"
PATCH = REPO / "patches" / "ps3recomp" / "tj-hq-enhancements.patch"


def _extract_c_string(text: str, name: str) -> str:
    m = re.search(rf"static const char {name}\[\] =\s*((?:\"(?:[^\"\\]|\\.)*\"|\s+|/\*.*?\*/|//[^\n]*\n)+);", text, re.S)
    if not m:
        raise AssertionError(f"Could not extract {name}")
    parts = re.findall(r'"((?:[^"\\]|\\.)*)"', m.group(1))
    return "".join(p.encode("utf-8").decode("unicode_escape") for p in parts)


class TestHqEnhancements(unittest.TestCase):
    def test_postfx_and_fsr1_shaders_compile(self) -> None:
        wrap = (FSR_DIR / "tj_fsr1_wrap.h").read_text(encoding="utf-8")
        ffx_a = (FSR_DIR / "ffx_a.h").read_text(encoding="utf-8")
        ffx_fsr = (FSR_DIR / "ffx_fsr1.h").read_text(encoding="utf-8")
        src = (
            _extract_c_string(wrap, "tj_fsr1_pre_hlsl")
            + ffx_a
            + _extract_c_string(wrap, "tj_fsr1_mid_hlsl")
            + ffx_fsr
            + _extract_c_string(wrap, "tj_fsr1_post_hlsl")
        ).encode("utf-8")
        dc = ctypes.windll.LoadLibrary("d3dcompiler_47.dll")
        for entry, target in [
            ("fsr_vs", "vs_5_0"),
            ("easu_ps", "ps_5_0"),
            ("rcas_ps", "ps_5_0"),
            ("blit_ps", "ps_5_0"),
            ("postfx_ps", "ps_5_0"),
        ]:
            code = ctypes.c_void_p()
            err = ctypes.c_void_p()
            hr = dc.D3DCompile(
                src, len(src), b"tj_fsr1", None, None,
                entry.encode(), target.encode(), 0, 0,
                ctypes.byref(code), ctypes.byref(err),
            )
            msg = ""
            if err:
                vt = ctypes.cast(err, ctypes.POINTER(ctypes.POINTER(ctypes.c_void_p))).contents
                get_ptr = ctypes.WINFUNCTYPE(ctypes.c_char_p, ctypes.c_void_p)(vt[3])
                msg = get_ptr(err).decode("utf-8", "replace")
            self.assertEqual(hr, 0, f"{entry} ({target}) failed hr={hr:#x}: {msg}")

    def test_patch_present_and_registered(self) -> None:
        self.assertTrue(PATCH.is_file())
        build_ps1 = (REPO / "scripts" / "tj_build_all.ps1").read_text(encoding="utf-8")
        self.assertIn("'tj-hq-enhancements.patch'", build_ps1)

    def test_tex_override_dds_roundtrip(self) -> None:
        if not TEX_HDR.is_file():
            self.skipTest("ps3recomp_clean not present")
        import os
        zig = os.environ.get("ZIG")
        clang = pathlib.Path(r"C:\Program Files\LLVM\bin\clang.exe")
        if zig and pathlib.Path(zig).is_file():
            cc = [zig, "cc", "-target", "x86_64-windows-gnu"]
        elif clang.is_file():
            cc = [str(clang)]
        else:
            self.skipTest("no C compiler (ZIG or clang) found")
        with tempfile.TemporaryDirectory() as td:
            td_path = pathlib.Path(td)
            c_file = td_path / "test_dds.c"
            exe = td_path / "test_dds.exe"
            c_file.write_text(f'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "{TEX_HDR.as_posix()}"

int main(void) {{
    const char* dir = "{td_path.as_posix()}";
    _putenv_s("TJ_TEX_DIR", dir);
    _putenv_s("TJ_TEX_DUMP", "1");
    _putenv_s("TJ_TEX_REPLACE", "1");
    char rep_dir[MAX_PATH];
    snprintf(rep_dir, sizeof(rep_dir), "%s\\\\replace", dir);
    CreateDirectoryA(rep_dir, NULL);

    uint32_t w = 32, h = 32;
    uint8_t* rgba = (uint8_t*)malloc(w * h * 4);
    for (uint32_t i = 0; i < w * h * 4; ++i) rgba[i] = (uint8_t)(i & 0xFF);
    uint64_t hash = 0x123456789abcdef0ULL;

    tj_tex_ov_dump_dds(hash, w, h, 0x85, DXGI_FORMAT_R8G8B8A8_UNORM, rgba, w * 4);
    char dumped[MAX_PATH], replaced[MAX_PATH];
    snprintf(dumped, sizeof(dumped), "%s\\\\dump\\\\%016llx_32x32_85.dds", dir, (unsigned long long)hash);
    snprintf(replaced, sizeof(replaced), "%s\\\\replace\\\\%016llx.dds", dir, (unsigned long long)hash);
    assert(CopyFileA(dumped, replaced, FALSE));

    TjDdsImage img;
    assert(tj_tex_ov_load_dds(hash, &img) == 1);
    assert(img.w == 32 && img.h == 32 && img.mips == 1);
    assert(img.dxgi == DXGI_FORMAT_R8G8B8A8_UNORM);
    assert(memcmp(img.buf + img.offset[0], rgba, w * h * 4) == 0);
    tj_tex_ov_free_dds(&img);

    /* Missing hash populates negative cache cleanly. */
    assert(tj_tex_ov_load_dds(0xdeadbeefULL, &img) == 0);
    assert(tj_tex_ov_cache_seen(s_tj_tex_ov.miss_hash, 0xdeadbeefULL) == 1);
    free(rgba);
    printf("DDS_ROUNDTRIP_OK\\n");
    return 0;
}}
''', encoding="utf-8")
            res = subprocess.run([*cc, str(c_file), "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(res.returncode, 0, res.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stderr)
            self.assertIn("DDS_ROUNDTRIP_OK", run.stdout)


if __name__ == "__main__":
    unittest.main()
