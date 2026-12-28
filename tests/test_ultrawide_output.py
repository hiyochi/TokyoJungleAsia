"""Tests for ultrawide / aspect-preserving output resampling (tj-ultrawide-output.patch).

Verifies patch order and clean application on the pinned commit, FSR HLSL offset
plumbing, and the integer inner-viewport geometry for common ultrawide targets.
"""
import io
from pathlib import Path
import re
import subprocess
import tarfile
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
PATCH_NAME = "tj-ultrawide-output.patch"


def inner_rect(in_w, in_h, out_w, out_h):
    """Same integer math as d3d12_present_inner_viewport in fit mode."""
    if not in_w or not in_h or not out_w or not out_h:
        return (0, 0, out_w, out_h)
    if in_w * out_h == in_h * out_w:
        return (0, 0, out_w, out_h)
    if in_w * out_h > in_h * out_w:
        inner_w, inner_h = out_w, (out_w * in_h) // in_w
    else:
        inner_w, inner_h = (out_h * in_w) // in_h, out_h
    vx, vy = (out_w - inner_w) // 2, (out_h - inner_h) // 2
    return (vx, vy, inner_w, inner_h)


class UltrawideOutputTest(unittest.TestCase):
    def test_inner_viewport_geometry(self):
        # 3440x1440 from 1280x720 internal: 2560x1440 inner centered, 440px bars each side.
        self.assertEqual(inner_rect(1280, 720, 3440, 1440), (440, 0, 2560, 1440))
        # 2560x1080 from 1280x720 internal: 1920x1080 inner centered, 320px bars each side.
        self.assertEqual(inner_rect(1280, 720, 2560, 1080), (320, 0, 1920, 1080))
        # 4K target from 720p: exact 16:9 match -> full frame, no bars.
        self.assertEqual(inner_rect(1280, 720, 3840, 2160), (0, 0, 3840, 2160))
        # Narrower 4:3-like target: letterbox top/bottom centered.
        vx, vy, vw, vh = inner_rect(1280, 720, 1920, 1440)
        self.assertEqual((vx, vw), (0, 1920))
        self.assertEqual(vy * 2 + vh, 1440)

    def test_patch_registered_and_clean_apply(self):
        ps1 = (ROOT / "scripts/tj_build_all.ps1").read_text(encoding="utf-8")
        names = re.findall(r"'([^']+)'", re.search(r"(?s)\$Patches = @\((.*?)\)", ps1).group(1))
        self.assertIn(PATCH_NAME, names)
        self.assertLess(names.index("tj-output-resample.patch"), names.index(PATCH_NAME))
        patch_txt = (ROOT / "patches/ps3recomp" / PATCH_NAME).read_text(encoding="utf-8")
        self.assertIn("d3d12_present_inner_viewport", patch_txt)
        self.assertIn("output_aspect", patch_txt)

        wrap = (ROOT / "third_party/fsr1/tj_fsr1_wrap.h").read_text(encoding="utf-8")
        self.assertIn("i.pos.xy - float2(c3.z, c3.w)", wrap)
        self.assertIn("i.pos.xy - float2(c1.x, c1.y)", wrap)

        pinned = re.search(r"\$PinnedRecomp = '([0-9a-f]{40})'", ps1).group(1)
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
            self.assertIn("static void d3d12_present_inner_viewport(", out)
            self.assertIn("static int tj_output_aspect_fit(void)", out)


if __name__ == "__main__":
    unittest.main()
