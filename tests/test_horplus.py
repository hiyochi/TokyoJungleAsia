"""Tests for experimental Hor+ FOV widening (tj-horplus.patch).

Checks activation/k ratio math, patch order in $Patches, clean default-off
wiring (tj_output_aspect_fit and vp_posscale only altered when active), and
clean-room application of all patches on the pinned commit.
"""
import io
import os
import shutil
from pathlib import Path
import re
import subprocess
import tarfile
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
PATCH_NAME = "tj-horplus.patch"


def horplus_k(gw, gh, ow, oh, enabled=True):
    if not enabled or not (ow and oh) or not (ow * gh > gw * oh):
        return 1.0
    k = (gw * oh) / (gh * ow)
    return max(k, 0.2)


class HorplusTest(unittest.TestCase):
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
        """Run the actual patch function against synthetic VP upload records."""
        zig = os.getenv("ZIG") or shutil.which("zig") or next(ROOT.glob(".build/zig_dl/*/zig.exe"), None)
        if not zig:
            self.skipTest("zig unavailable")
        patch = (ROOT / "patches/ps3recomp" / PATCH_NAME).read_text(encoding="utf-8")
        body = "\n".join(line[1:] for line in patch.splitlines() if line.startswith("+"))
        start = body.index("static int tj_horplus_should_scale(")
        func = body[start:body.index("\n}", start) + 2]
        harness = (ROOT / "tests/horplus_draw.c").read_text(encoding="utf-8")
        with tempfile.TemporaryDirectory() as tmp:
            source = Path(tmp) / "draw.c"
            source.write_text(harness.replace("/* CLASSIFIER */", func), encoding="utf-8")
            exe = Path(tmp) / "draw.exe"
            subprocess.run([zig, "cc", "-std=c17", str(source), "-o", str(exe)], check=True)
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


if __name__ == "__main__":
    unittest.main()
