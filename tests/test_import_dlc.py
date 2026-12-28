"""scripts/tj_import_dlc.ps1 finds the DLC file in a PS3 package, and only that.

The packages here are made up (no game data): the header, an AES-CTR encrypted file table and files.
"""

import re
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

from Crypto.Cipher import AES

SCRIPT = Path(__file__).resolve().parents[1] / "scripts" / "tj_import_dlc.ps1"
KEY = bytes.fromhex("2E7B71D7C9C9A14EA3221F188828B8F8")
RIV = b"\xff" * 15 + b"\xfe"          # the counter carries through all 16 bytes
EDAT = b"NPD\0" + bytes(range(1, 253)) * 5


def package(files, revision=0x8000):
    names, blobs, table = b"", b"", b""
    base = 32 * len(files)
    for name, _ in files:
        names += name.encode().ljust(-(-len(name) // 16) * 16, b"\0")
    at_name, at_data = base, base + len(names)
    for name, data in files:
        table += struct.pack(">IIQQII", at_name, len(name), at_data, len(data), 0x80000002, 0)
        at_name += -(-len(name) // 16) * 16
        blobs += data.ljust(-(-len(data) // 16) * 16, b"\0")
        at_data += -(-len(data) // 16) * 16
    plain = table + names + blobs
    cipher = AES.new(KEY, AES.MODE_CTR, nonce=b"", initial_value=RIV)
    head = struct.pack(">IHHIIIIQQQ", 0x7F504B47, revision, 1, 0, 0, 0, len(files), 0, 0x180, len(plain))
    return head.ljust(0x70, b"\0") + RIV + bytes(0x100) + cipher.encrypt(plain)


def read(path):
    """Read-DlcPackage's answer: "name hex", or "" for a package without a DLC."""
    text = SCRIPT.read_text("ascii")
    code = text[text.index("$DlcFiles = @{"):text.index("# Decrypts one package")]
    code += (f"$r = Read-DlcPackage '{path}'\n"
             "if ($r) { $r.Name + ' ' + [BitConverter]::ToString($r.Bytes).Replace('-', '') }\n")
    script = path.with_suffix(".ps1")
    script.write_text(code, "ascii")
    out = subprocess.run(["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(script)],
                         capture_output=True, text=True, check=True)
    assert not out.stderr
    return out.stdout.strip()


@unittest.skipUnless(shutil.which("powershell.exe"), "Windows only")
class ImportDlc(unittest.TestCase):
    def check(self, data, found):
        with tempfile.TemporaryDirectory() as tmp:
            pkg = Path(tmp) / "a.pkg"
            pkg.write_bytes(data)
            self.assertEqual(read(pkg), f"{found} {EDAT.hex().upper()}" if found else "")

    def test_dlc(self):
        self.check(package([("ICON0.PNG", b"x" * 99), ("USRDIR/data/dlc/dlc000B.edat", EDAT)]), "dlc000B")

    def test_not_a_dlc(self):
        for name in ("USRDIR/data/tj.edat", "USRDIR/data/dlc/dlc000C.edat", "../USRDIR/data/dlc/dlc0008.edat"):
            with self.subTest(name):
                self.check(package([(name, EDAT)]), None)

    def test_debug_or_cut_package(self):
        files = [("USRDIR/data/dlc/dlc0008.edat", EDAT)]
        self.check(package(files, revision=0), None)
        self.check(package(files)[:-600], None)

    def test_all_21_are_listed(self):
        self.assertEqual(len(re.findall(r"'dlc[01]00[0-9A-F]' =", SCRIPT.read_text("ascii"))), 21)

    def test_dlc_cli_data_root_and_consent_gate(self):
        """-Dlc skips base-game inputs, logs to <DataDir>/logs/dlc.log and honours RPCS3 consent."""
        import os

        edat = bytearray(b"TERRIER".ljust(16, b"\0"))
        cid = b"UP9000-NPUA80523_00-DLC1000000000080"
        edat += cid.ljust(48, b"\0") + b"\0" * 300
        pkg_bytes = package([("USRDIR/data/dlc/dlc0000.edat", bytes(edat))])
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp) / "app"
            data = Path(tmp) / "data"
            root.mkdir()
            data.mkdir()
            pkg = Path(tmp) / "dlc.pkg"
            pkg.write_bytes(pkg_bytes)
            env = dict(os.environ, RECOMPLAUNCHER="1")
            env.pop("RECOMPLAUNCHER_DATA", None)
            r = subprocess.run([
                "powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File",
                str(SCRIPT.parent / "tj_build_all.ps1"),
                "-Root", str(root), "-DataDir", str(data), "-Dlc", str(pkg), "-Progress",
            ], env=env, capture_output=True, text=True, timeout=60)
            self.assertEqual(r.returncode, 1, r.stdout + r.stderr)
            self.assertIn("progress 0 ERROR: RPCS3 download was not approved", r.stdout)
            dlc_log = data / "logs" / "dlc.log"
            self.assertTrue(dlc_log.is_file())
            self.assertIn("RPCS3 download was not approved", dlc_log.read_text(encoding="utf-8"))
            self.assertFalse((data / "build.log").exists())
            self.assertFalse((data / "logs" / "build.log").exists())


class UpstreamSyncSourceTest(unittest.TestCase):
    def test_dlc_patch_and_moved_folder_cache_check(self):
        patch = (SCRIPT.parents[1] / "patches" / "ps3recomp" / "tj-edat-file.patch").read_text("ascii")
        self.assertIn("TJ_DLC_DIR", patch)
        self.assertIn("/USRDIR/data/dlc/", patch)
        ps1 = (SCRIPT.parent / "tj_build_all.ps1").read_text(encoding="utf-8")
        self.assertLess(ps1.index("if ($Dlc) { . (Join-Path $PSScriptRoot 'tj_import_dlc.ps1')"),
                        ps1.index("# --- 0. Inputs"))
        self.assertIn("CMAKE_HOME_DIRECTORY:INTERNAL=", ps1)
        self.assertLess(ps1.index("CMAKE_HOME_DIRECTORY:INTERNAL="), ps1.index("Run 'cmake configure'"))

    def test_edat_patch_hunk_counts_and_clean_prefixes(self):
        lines = (SCRIPT.parents[1] / "patches" / "ps3recomp" / "tj-edat-file.patch").read_text("ascii").splitlines()
        added = [l for l in lines if l.startswith("+") and not l.startswith("+++")]
        self.assertTrue(added)
        self.assertFalse(any(l.startswith("++") for l in added), "stray literal '+' in added C++ lines")
        counts = expected = None
        for l in lines:
            m = re.match(r"^@@ -\d+(?:,(\d+))? \+\d+(?:,(\d+))? @@", l)
            if m:
                if counts is not None:
                    self.assertEqual(counts, expected)
                counts, expected = [0, 0], [int(m.group(1) or 1), int(m.group(2) or 1)]
            elif counts is not None and l and l[0] in " +-":
                if l[0] in " -":
                    counts[0] += 1
                if l[0] in " +":
                    counts[1] += 1
        if counts is not None:
            self.assertEqual(counts, expected)


if __name__ == "__main__":
    unittest.main()
