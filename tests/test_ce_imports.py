"""Tests for the ps3recomp-ce imports: HLE trace tooling and audio output stage."""
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
TRACE_DIR = ROOT / "tools" / "hle_trace"
sys.path.insert(0, str(TRACE_DIR))

import calltrace  # noqa: E402
import make_imports_json  # noqa: E402


def build_synthetic_elf():
    """Minimal ELF64 big-endian with one exec segment and one data segment holding
    a 0x2C000001 import descriptor (2 NIDs) plus a non-import magic decoy."""
    # Layout: code at VA 0x10000 (file offset 0x100), data at VA 0x34000 (file offset 0x10400)
    code_off, code_va = 0x100, 0x10000
    data_off, data_va = 0x10400, 0x34000
    buf = bytearray(0x10800)
    # ELF header
    buf[0:4] = b"\x7fELF"
    buf[4] = 2  # ELFCLASS64
    buf[5] = 2  # ELFDATA2MSB
    struct.pack_into(">HHIQQQIHHHHHH", buf, 0x10,
                     2, 0x15, 1, code_va, 0x40, 0, 0, 64, 56, 2, 64, 0, 0)
    # Two PT_LOAD phdrs
    struct.pack_into(">IIQQQQQQ", buf, 0x40,
                     1, 5, code_off, code_va, 0, 0x100, 0x100, 0x1000)
    struct.pack_into(">IIQQQQQQ", buf, 0x40 + 56,
                     1, 6, data_off, data_va, 0, 0x400, 0x400, 0x1000)
    # Stub code at code_va + 0x20 and +0x30
    for i, off in enumerate((0x20, 0x30)):
        struct.pack_into(">I", buf, code_off + off, 0x38600000 | i)
    # Import descriptor at data_va + 0x40
    desc = data_va + 0x40
    name_addr = data_va + 0x100
    nt, st = data_va + 0x120, data_va + 0x140
    struct.pack_into(">I", buf, data_off + 0x40, make_imports_json.DESC_MAGIC)
    struct.pack_into(">H", buf, data_off + 0x46, 2)
    struct.pack_into(">III", buf, data_off + 0x50, name_addr, nt, st)
    mod = b"cellGcmSys\x00"
    buf[data_off + 0x100:data_off + 0x100 + len(mod)] = mod
    struct.pack_into(">II", buf, data_off + 0x120, 0x21AC3697, 0xFFFFFFFF)
    struct.pack_into(">II", buf, data_off + 0x140, code_va + 0x20, code_va + 0x30)
    # Decoy descriptor with implausible nfunc -> must be skipped
    struct.pack_into(">I", buf, data_off + 0x200, make_imports_json.DESC_MAGIC)
    struct.pack_into(">H", buf, data_off + 0x206, 0xFFFF)
    return bytes(buf)


class MakeImportsJsonTest(unittest.TestCase):
    def test_parse_descriptors_and_cli(self):
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            elf = d / "EBOOT.ELF"
            elf.write_bytes(build_synthetic_elf())
            out = d / "sub" / "EBOOT.imports.json"
            rc = make_imports_json.main(["--elf", str(elf), "-o", str(out)])
            self.assertEqual(rc, 0)
            entries = json.loads(out.read_text(encoding="utf-8"))
            # Both NIDs map to stubs inside the executable PT_LOAD segment; the decoy is ignored.
            self.assertEqual(len(entries), 2)
            by_nid = {e["nid"]: e for e in entries}
            self.assertEqual(by_nid["0x21AC3697"]["library"], "cellGcmSys")
            self.assertEqual(by_nid["0x21AC3697"]["stub"], "0x00010020")
            self.assertEqual(by_nid["0xFFFFFFFF"]["stub"], "0x00010030")

    def test_real_elf_if_present(self):
        elf = ROOT / "input" / "EBOOT.ELF"
        if not elf.is_file():
            self.skipTest("input/EBOOT.ELF not present")
        entries = make_imports_json.parse_import_descriptors(str(elf))
        self.assertGreater(len(entries), 300)
        by_nid = {e["nid"]: e for e in entries}
        # cellGcmGetLastFlipTime NID 0x63387071 must be a real import of Tokyo Jungle
        self.assertIn("0x63387071", by_nid)
        self.assertEqual(calltrace.compute_nid(by_nid["0x63387071"].get("name", "cellGcmGetLastFlipTime")),
                         0x63387071)
        if "name" in by_nid["0x63387071"]:
            self.assertEqual(by_nid["0x63387071"]["name"], "cellGcmGetLastFlipTime")

    def test_calltrace_roundtrip_without_frame_field(self):
        # Runtime emits call records without a "frame" field: Trace + hle_diff must handle it.
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            pa, pb = d / "a.jsonl", d / "b.jsonl"
            hdr = json.dumps({"type": "header", "schema": calltrace.SCHEMA, "side": "ps3recomp", "win": 64})
            rec = {"type": "call", "tid": 1, "seq": 0, "depth": 0, "kind": "hle",
                   "nid": "0x21AC3697", "name": "cellGcmGetLastFlipTime", "t_us": 12,
                   "lr": "0x00181CD4", "args": ["0x0"] * 8, "ret": "0x2C6A4", "wr": [], "impl": "hle"}
            line = hdr + "\n" + json.dumps(rec) + "\n"
            pa.write_text(line, encoding="utf-8")
            pb.write_text(line.replace('"ps3recomp"', '"rpcs3"'), encoding="utf-8")
            ta, tb = calltrace.Trace(str(pa)), calltrace.Trace(str(pb))
            self.assertEqual(ta.ncalls(), 1)
            self.assertEqual(calltrace.key_of(rec), ("hle", 0x21AC3697))
            r = subprocess.run([sys.executable, str(TRACE_DIR / "hle_diff.py"), str(pa), str(pb)],
                               capture_output=True, text=True, timeout=60)
            self.assertEqual(r.returncode, 0, r.stderr)


class AudioStereoStageTest(unittest.TestCase):
    def test_downmix_and_limiter_c_test(self):
        roots = []
        if os.environ.get("PS3RECOMP_DIR"):
            roots.append(Path(os.environ["PS3RECOMP_DIR"]))
        roots.append(ROOT / ".build" / "ps3recomp_clean")
        hdr = None
        for r in roots:
            cand = r / "libs" / "audio" / "audio_stereo.h"
            if cand.is_file():
                hdr = cand
                break
        if hdr is None:
            self.skipTest("patched ps3recomp audio_stereo.h not available")
        compiler = (shutil.which("clang-cl") or
                    (r"C:\Program Files\LLVM\bin\clang-cl.exe" if Path(r"C:\Program Files\LLVM\bin\clang-cl.exe").is_file() else None)
                    or shutil.which("gcc") or shutil.which("clang"))
        if not compiler:
            self.skipTest("C compiler not available")
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            exe = d / "stereo_test.exe"
            if compiler.endswith("clang-cl.exe") or Path(compiler).name == "clang-cl":
                env = dict(os.environ)
                env["MSYS2_ARG_CONV_EXCL"] = "*"
                # Ensure SDK libs for clang-cl when run from plain shell
                sdk = Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)")) / "Windows Kits" / "10"
                if (sdk / "Lib").is_dir():
                    vers = sorted((p.name for p in (sdk / "Lib").iterdir()
                                   if (p / "um" / "x64" / "shell32.lib").is_file()), reverse=True)
                    if vers:
                        v = vers[0]
                        msvc_root = Path(os.environ.get("ProgramFiles(x86)", r"C://Program Files (x86)")) / "Microsoft Visual Studio"
                        msvc_inc, msvc_lib = [], []
                        for c in msvc_root.glob("*/BuildTools/VC/Tools/MSVC/*/include"):
                            msvc_inc.append(str(c))
                            msvc_lib.append(str(c.parent / "lib" / "x64"))
                        inc = sdk / "Include" / v
                        lib_dirs = [str(sdk / "Lib" / v / "ucrt" / "x64"), str(sdk / "Lib" / v / "um" / "x64")] + msvc_lib
                        inc_dirs = [str(inc / s) for s in ("ucrt", "um", "shared", "winrt")] + msvc_inc
                        env["LIB"] = ";".join(lib_dirs) + (";" + env["INCLUDE_LIB_EXTRA"] if env.get("INCLUDE_LIB_EXTRA") else "")
                        env["INCLUDE"] = ";".join(inc_dirs) + (";" + env["INCLUDE"] if env.get("INCLUDE") else "")
                cmd = [compiler, "/nologo", "/O2", f"/I{hdr.parent}", str(ROOT / "tests" / "test_audio_stereo.c"),
                       f"/Fe{exe}", "/link", "/SUBSYSTEM:CONSOLE"]
            else:
                env = dict(os.environ)
                cmd = [compiler, "-O2", "-I" + str(hdr.parent), str(ROOT / "tests" / "test_audio_stereo.c"),
                       "-o", str(exe), "-lm"]
            c = subprocess.run(cmd, env=env, capture_output=True, text=True)
            self.assertEqual(c.returncode, 0, c.stdout + c.stderr)
            r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)


class PatchWiringTest(unittest.TestCase):
    def test_patch_16_registered_in_build_script_and_readmes(self):
        ps1 = (ROOT / "scripts" / "tj_build_all.ps1").read_text(encoding="utf-8")
        self.assertIn("'tj-ce-imports.patch'", ps1)
        # Must be listed after tj-asia.patch in $Patches so its context matches.
        self.assertLess(ps1.index("'tj-asia.patch'"), ps1.index("'tj-ce-imports.patch'"))
        patch_text = (ROOT / "patches" / "ps3recomp" / "tj-ce-imports.patch").read_text(encoding="utf-8")
        self.assertIn('getenv("PS3_HLE_CALLTRACE")', patch_text)
        self.assertNotIn('getenv("PS3_CALLTRACE")', patch_text)
        self.assertIn("ps3_system_time_us", patch_text)
        self.assertIn("audio_downmix_8ch", patch_text)
        self.assertTrue((ROOT / "docs" / "HLE_TRACE_DIFF.md").is_file())

    def test_sail_userparam_echoed_in_main_bridge(self):
        main_cpp = (ROOT / "src" / "main.cpp").read_text(encoding="utf-8")
        # Sony libSail puts userParam in PLAYER_CALL_COMPLETED param1 (r6 of callback).
        self.assertIn("TJ_SAIL_CALL_BOOT, 0, ctx->gpr[4]", main_cpp)
        self.assertIn("TJ_SAIL_CALL_OPEN_STREAM, 0, ctx->gpr[4]", main_cpp)
        self.assertIn("TJ_SAIL_CALL_CLOSE_STREAM, 0, ctx->gpr[4]", main_cpp)
        self.assertIn("TJ_SAIL_CALL_STOP, 0, ctx->gpr[4]", main_cpp)
        self.assertEqual(main_cpp.count("TJ_SAIL_CALL_START, 0, ctx->gpr[5]"), 2)
        for call in ("TJ_SAIL_CALL_BOOT", "TJ_SAIL_CALL_OPEN_STREAM", "TJ_SAIL_CALL_CLOSE_STREAM",
                     "TJ_SAIL_CALL_START"):
            self.assertNotIn(f"{call}, 0, 0", main_cpp)
        i = main_cpp.index("static void tj_cellSailPlayerStop(ppu_context* ctx)")
        j = main_cpp.index("static void ", i + 10)
        self.assertIn("TJ_SAIL_CALL_STOP, 0, ctx->gpr[4]", main_cpp[i:j])


if __name__ == "__main__":
    unittest.main()
