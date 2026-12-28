"""Tests for experimental Hor+ FOV widening (tj-horplus.patch).

Checks the shared scale, SPU culling hook, draw classification and clean
application of the full patch chain on the pinned commit.
"""
import io
import os
import shutil
from pathlib import Path
import re
import runpy
import subprocess
import tarfile
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
PATCH_NAME = "tj-horplus.patch"

# Minimal geometry job with only the two instructions that load clip X.
JOB = """void tj_geometryjob17spu_func_00004660(spu_context* ctx) {
        ctx->gpr[22] = spu_ai(ctx->gpr[3], 224);
        ctx->gpr[8] = spu_ls_read128(ctx, ctx->gpr[22]._u32[0] + 0x0);
}
"""


def patch_job(source):
    lift = runpy.run_path(str(ROOT / "scripts/tj_lift_spu.py"))
    return lift["patch_geometry_culling"](source)


def horplus_k(gw, gh, ow, oh, enabled=True):
    if not enabled or not (ow and oh) or not (ow * gh > gw * oh):
        return 1.0
    k = (gw * oh) / (gh * ow)
    return max(k, 0.2)


class HorplusTest(unittest.TestCase):
    def test_geometry_hook_scope(self):
        other = JOB.replace("00004660", "00004664")
        patched = patch_job(other + JOB + other)
        self.assertTrue(patched.startswith(other) and patched.endswith(other))
        self.assertEqual(patched.count("tj_horplus_k();"), 1)
        signature, base, load, end = JOB.splitlines(keepends=True)
        for invalid in (other, JOB + JOB, JOB.replace("224", "208"), JOB.replace("[8]", "[7]"),
                        signature + load + base + end, signature + base + load * 2 + end):
            with self.subTest(invalid=invalid), self.assertRaises(ValueError):
                patch_job(invalid)

    def test_k_ratio_and_activation(self):
        # 3440x1440 target from 16:9 internal -> k = (1280*1440)/(720*3440) = 2560/3440.
        self.assertAlmostEqual(horplus_k(1280, 720, 3440, 1440), 2560.0 / 3440.0, places=6)
        # Exact 21:9 target (3360x1440 or 2520x1080) -> exact 16/21.
        self.assertAlmostEqual(horplus_k(1280, 720, 3360, 1440), 16.0 / 21.0, places=6)
        self.assertAlmostEqual(horplus_k(1280, 720, 2520, 1080), 16.0 / 21.0, places=6)
        # 16:9 target (same aspect) -> inactive (1.0) even when enabled.
        self.assertEqual(horplus_k(1280, 720, 1920, 1080), 1.0)
        self.assertEqual(horplus_k(1280, 720, 5120, 1440), 0.5)
        self.assertEqual(horplus_k(1280, 720, 1920, 1200), 1.0)
        # Same target -> inactive.
        self.assertEqual(horplus_k(1280, 720, 1280, 720), 1.0)
        # Default off -> always 1.0.
        self.assertEqual(horplus_k(1280, 720, 3440, 1440, enabled=False), 1.0)

    def test_compiled_draw_classification(self):
        """Exercise the renderer and lifted SPU hook with synthetic draw and job data."""
        zig = os.getenv("ZIG") or shutil.which("zig") or next(ROOT.glob(".build/zig_dl/*/zig.exe"), None)
        if not zig:
            self.skipTest("zig unavailable")
        patch = (ROOT / "patches/ps3recomp" / PATCH_NAME).read_text(encoding="utf-8")
        body = "\n".join(line[1:] for line in patch.splitlines() if line.startswith("+"))
        start = body.index("static _Atomic float s_tj_horplus_k")
        end = body.index("\n}", body.index("static int tj_horplus_should_scale("))
        func = body[start:end + 2]
        harness = (ROOT / "tests/horplus_draw.c").read_text(encoding="utf-8")
        with tempfile.TemporaryDirectory() as tmp:
            source = Path(tmp) / "draw.c"
            source.write_text(harness.replace("/* CLASSIFIER */", func).replace("/* JOB */", patch_job(JOB)),
                              encoding="utf-8")
            exe = Path(tmp) / "draw.exe"
            zig_env = dict(os.environ)
            zig_env.setdefault("ZIG_GLOBAL_CACHE_DIR", str(ROOT / ".build" / "test-zig-cache"))
            zig_env.setdefault("ZIG_LOCAL_CACHE_DIR", str(ROOT / ".build" / "test-zig-local-cache"))
            subprocess.run(
                [zig, "cc", "-target", "x86_64-windows-gnu", "-O1", "-std=c17", str(source), "-o", str(exe)],
                env=zig_env, check=True)
            subprocess.run([exe], check=True)

    def test_patch_registered_and_clean_apply(self):
        ps1 = (ROOT / "scripts/tj_build_all.ps1").read_text(encoding="utf-8")
        names = re.findall(r"'([^']+)'", re.search(r"(?s)\$Patches = @\((.*?)\)", ps1).group(1))
        self.assertIn(PATCH_NAME, names)
        self.assertLess(names.index("tj-ultrawide-output.patch"), names.index(PATCH_NAME))
        patch_txt = (ROOT / "patches/ps3recomp" / PATCH_NAME).read_text(encoding="utf-8")
        self.assertIn("tj_horplus_k", patch_txt)
        self.assertIn("tj_horplus_should_scale", patch_txt)
        self.assertIn("TJ_HORPLUS", patch_txt)
        self.assertIn('GetPrivateProfileIntA("video", "horplus", 0, file)', patch_txt)

        pinned = re.search(r"\$PinnedRecomp = '([0-9a-f]{40})'", ps1).group(1)
        repo = None
        candidates = [ROOT / ".build/ps3recomp", ROOT / ".build/ps3recomp_clean", ROOT.parent / "ps3recomp"]
        if os.getenv("PS3RECOMP_SRC"):
            candidates.insert(0, Path(os.environ["PS3RECOMP_SRC"]))
        for cand in candidates:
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
            self.assertIn("static int tj_horplus_should_scale(", out)
            self.assertIn("if (tj_horplus_k() < 0.9999f) return 0;", out)
            self.assertLess(out.index("s_d3d.out_w = ow;"), out.index("tj_horplus_configure();"))
            self.assertLess(out.index("tj_horplus_configure();"), out.index("rsx_set_backend(&s_d3d12_backend);"))
            self.assertIn("atomic_store_explicit(&s_tj_horplus_k, 1.0f, memory_order_relaxed);", out)


if __name__ == "__main__":
    unittest.main()
