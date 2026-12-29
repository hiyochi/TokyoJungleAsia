"""Tests for scripts/tj_engine_fingerprint.ps1.

Ensures launcher-only/docs changes never invalidate a built engine, source-only changes
invalidate Build but not Lift (so Ninja incrementally compiles without re-lifting), and
lift inputs / patches / game ELF changes do change the respective hashes.

Pure stdlib + Windows PowerShell (pwsh on non-Windows); skipped where neither exists.
"""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "scripts" / "tj_engine_fingerprint.ps1"
HEX64 = re.compile(r"^[0-9a-f]{64}$")


def _powershell():
    return shutil.which("powershell") or shutil.which("pwsh") or shutil.which("powershell.exe")


class EngineFingerprintTest(unittest.TestCase):
    def _run_fp(self, shell, repo, engine_dir, kind="Build", bundled=True, region=None, elf_path=None):
        cmd = [
            shell, "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(SCRIPT),
            "-Repo", str(repo), "-EngineDir", str(engine_dir), "-Kind", kind,
        ]
        if bundled:
            cmd.append("-Bundled")
        if region:
            cmd += ["-Region", region]
        if elf_path:
            cmd += ["-ElfPath", str(elf_path)]
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=60)
        self.assertEqual(r.returncode, 0, f"{r.stdout}\n{r.stderr}")
        out = r.stdout.strip()
        self.assertRegex(out, HEX64, f"expected single 64-hex line, got: {out!r}")
        return out

    def test_fingerprint_isolation_rules(self):
        shell = _powershell()
        if not shell:
            self.skipTest("PowerShell not found")

        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            repo = base / "repo"
            eng = base / "data" / "engine"
            (repo / "scripts").mkdir(parents=True)
            (repo / "patches" / "ps3recomp").mkdir(parents=True)
            (repo / "src" / "gen").mkdir(parents=True)
            (repo / "third_party" / "smaa").mkdir(parents=True)
            (repo / "tools" / "launcher").mkdir(parents=True)
            (repo / "tools" / "hle_trace").mkdir(parents=True)
            (repo / "analysis").mkdir(parents=True)
            (repo / "docs").mkdir(parents=True)
            (repo / ".github").mkdir(parents=True)
            (eng / "input").mkdir(parents=True)

            (repo / "scripts" / "tj_build_all.ps1").write_text(
                "$PinnedRecomp = 'd7fff845aca42b5083791801a01d150f5f0ec18c'\n", encoding="utf-8")
            (repo / "scripts" / "analyze.py").write_text("print('lift v1')\n", encoding="utf-8")
            (repo / "scripts" / "post_lift.py").write_text("print('post')\n", encoding="utf-8")
            (repo / "tools" / "hle_trace" / "helper.py").write_text("X = 1\n", encoding="utf-8")
            (repo / "tools" / "launcher" / "launcher.c").write_text("int a = 1;\n", encoding="utf-8")
            (repo / "patches" / "ps3recomp" / "p1.patch").write_text("+patch one\n", encoding="utf-8")
            (repo / "src" / "foo.cpp").write_text("int foo() { return 1; }\n", encoding="utf-8")
            (repo / "src" / "gen" / "gen.cpp").write_text("// build generated\n", encoding="utf-8")
            (repo / "third_party" / "smaa" / "SMAA.h").write_text("// smaa\n", encoding="utf-8")
            (repo / "analysis" / "tables.json").write_text("{}\n", encoding="utf-8")
            (repo / "CMakeLists.txt").write_text("# cmake v1\n", encoding="utf-8")
            (repo / "requirements.txt").write_text("capstone\n", encoding="utf-8")
            (repo / "README.md").write_text("readme\n", encoding="utf-8")
            (repo / "recomplauncher.json").write_text("{}\n", encoding="utf-8")
            (repo / ".github" / "release-notes-template.md").write_text("notes\n", encoding="utf-8")
            (eng / "input" / "EBOOT.ELF").write_bytes(b"fake decrypted elf payload")
            (eng / "input" / "PARAM.SFO").write_bytes(b"\x00PSF NPHA80203 Asia title id")

            b0 = self._run_fp(shell, repo, eng, "Build")
            l0 = self._run_fp(shell, repo, eng, "Lift")

            # Deterministic across calls and independent of docs / launcher-only files.
            self.assertEqual(b0, self._run_fp(shell, repo, eng, "Build"))
            (repo / "README.md").write_text("changed readme only\n", encoding="utf-8")
            (repo / "docs" / "TECHNICAL.md").write_text("doc edit\n", encoding="utf-8")
            (repo / "tools" / "launcher" / "launcher.c").write_text("int a = 999;\n", encoding="utf-8")
            (repo / "recomplauncher.json").write_text('{"changed": true}\n', encoding="utf-8")
            (repo / ".github" / "release-notes-template.md").write_text("new notes\n", encoding="utf-8")
            (repo / "analysis" / "scratch.json").write_text('{"ignored": true}\n', encoding="utf-8")
            self.assertEqual(b0, self._run_fp(shell, repo, eng, "Build"),
                             "launcher/docs/manifest changes must not invalidate engine")
            self.assertEqual(l0, self._run_fp(shell, repo, eng, "Lift"))

            # src/gen is produced during build by fix_import_slots.py from hashed inputs:
            # rewriting it must not cause self-inflicted hash drift on the next run.
            (repo / "src" / "gen" / "gen.cpp").write_text("// regenerated identical inputs\n", encoding="utf-8")
            self.assertEqual(b0, self._run_fp(shell, repo, eng, "Build"))

            # Hand-written engine C++ change: Build changes, Lift stays same (no re-lift).
            (repo / "src" / "foo.cpp").write_text("int foo() { return 42; }\n", encoding="utf-8")
            b1 = self._run_fp(shell, repo, eng, "Build")
            self.assertNotEqual(b0, b1)
            self.assertEqual(l0, self._run_fp(shell, repo, eng, "Lift"),
                             "src-only change must NOT trigger Python re-lifting")

            # Lift script change: both Build and Lift change.
            (repo / "scripts" / "analyze.py").write_text("print('lift v2')\n", encoding="utf-8")
            b2 = self._run_fp(shell, repo, eng, "Build")
            l2 = self._run_fp(shell, repo, eng, "Lift")
            self.assertNotEqual(b1, b2)
            self.assertNotEqual(l0, l2)

            # Restore lift script; patch change changes Build (and does not match b2).
            (repo / "scripts" / "analyze.py").write_text("print('lift v1')\n", encoding="utf-8")
            (repo / "patches" / "ps3recomp" / "p1.patch").write_text("+patch two\n", encoding="utf-8")
            b3 = self._run_fp(shell, repo, eng, "Build")
            self.assertNotEqual(b1, b3)
            self.assertNotEqual(l0, self._run_fp(shell, repo, eng, "Lift"),
                                "ps3recomp patch changes re-check SPU runtime contracts via Lift")

            # Region / toolchain / game ELF changes change Build hash.
            self.assertNotEqual(b1, self._run_fp(shell, repo, eng, "Build", bundled=False))
            self.assertNotEqual(b1, self._run_fp(shell, repo, eng, "Build", region="US"))
            (eng / "input" / "EBOOT.ELF").write_bytes(b"different game binary")
            self.assertNotEqual(b1, self._run_fp(shell, repo, eng, "Build"))

    def test_runs_with_empty_psmodulepath(self):
        # Guard against module-cmdlet regressions (Get-FileHash etc.) when a PowerShell 7
        # pwsh parent spawns Windows PowerShell 5.1 with a PS7 PSModulePath (GitHub CI).
        shell = _powershell()
        if not shell:
            self.skipTest("PowerShell not found")
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp)
            repo = base / "repo"
            eng = base / "engine"
            (repo / "scripts").mkdir(parents=True)
            (eng / "input").mkdir(parents=True)
            (repo / "scripts" / "tj_build_all.ps1").write_text(
                "$PinnedRecomp = 'd7fff845aca42b5083791801a01d150f5f0ec18c'\n", encoding="utf-8")
            (eng / "input" / "EBOOT.ELF").write_bytes(b"elf bytes")
            (eng / "input" / "PARAM.SFO").write_bytes(b"PARAM NPHA80203")
            good = self._run_fp(shell, repo, eng, "Build")
            cmd = [shell, "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(SCRIPT),
                   "-Repo", str(repo), "-EngineDir", str(eng), "-Kind", "Build", "-Bundled"]
            env = dict(os.environ, PSModulePath="")
            r = subprocess.run(cmd, capture_output=True, text=True, timeout=60, env=env)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertEqual(r.stdout.strip(), good)

    def test_build_script_wiring_and_ps51_junction_safety(self):
        ps1 = (ROOT / "scripts" / "tj_build_all.ps1").read_text(encoding="utf-8-sig")
        self.assertIn("Join-Path $Work 'engine-build'", ps1)
        self.assertIn(".tj-lift", ps1)
        self.assertIn("-ItemType Junction", ps1)
        self.assertIn("[IO.Directory]::Delete($genLink, $false)", ps1)
        self.assertIn("Kind Lift", ps1)
        self.assertIn("Kind Build", ps1)
        self.assertIn("if ($Bundled) { $BuildStamp } else { $Head.Trim() }", ps1)
        self.assertNotIn("Remove-Item -Recurse -Force 'generated'", ps1)
        # Old relative build folder references must be gone.
        self.assertNotIn('Join-Path $Repo "$BuildDir', ps1)

        launcher_c = (ROOT / "tools" / "launcher" / "launcher.c").read_text(encoding="utf-8")
        self.assertIn("compute_bundled_engine_stamp(", launcher_c)
        self.assertIn("tj_engine_fingerprint.ps1", launcher_c)


if __name__ == "__main__":
    unittest.main()
