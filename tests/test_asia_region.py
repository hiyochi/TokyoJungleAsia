#!/usr/bin/env python3
"""Region table checks for the Asian release (NPHA80203 / BCAS20233) and US/EU defaults.

Pure standard library. Always checks scripts/tj_region.py self-checks and that
src/tj_region.h holds the same AS shift/exact tables. When input/EBOOT.ELF is the
verified Asian ELF, also checks all 18 SPU offsets and every vector-compare entry's
opcode and register operands against the actual machine words.
"""
import hashlib
import json
import os
import shutil
import tempfile
from pathlib import Path
import re
import struct
import subprocess
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))

AS_ELF_SHA256 = "3bd39981ea90e504e29276855c3abc8a0dbf697ba4d7d3cd49547c70b44236c3"

US_SPU_IMAGES = {
    "animationjob16": (0x29E900, 40896), "geometryjob17": (0x2A8900, 48032),
    "socjob13": (0x2B4500, 6352), "survivaljob18": (0x2B5E00, 4544),
    "task7000": (0x2B7000, 10708), "task9A00": (0x2B9A00, 33876),
    "socjob": (0x2C3600, 64912), "socjob5": (0x2D3400, 13840),
    "socjob7": (0x2D6A80, 17424), "socjob9": (0x2DAF00, 72464),
    "socjob3": (0x2ECA80, 34704), "socjob6": (0x2F5280, 19488),
    "socjob8": (0x2F9F00, 24720), "socjob11": (0x300000, 25232),
    "socjob4": (0x306300, 9488), "socjob12": (0x308880, 46928),
    "socjob10": (0x314000, 20624), "socjob2": (0x319100, 53408),
}


def load_region(region):
    os.environ["TJ_REGION"] = region
    for mod in list(sys.modules):
        if mod == "tj_region":
            del sys.modules[mod]
    import tj_region
    return tj_region


class AsiaRegionTableTest(unittest.TestCase):
    def tearDown(self):
        os.environ["TJ_REGION"] = "US"
        if "tj_region" in sys.modules:
            del sys.modules["tj_region"]

    def test_self_checks_all_regions(self):
        for region in ("US", "EU", "AS"):
            env = dict(os.environ, TJ_REGION=region, PYTHONUTF8="1")
            r = subprocess.run([sys.executable, "-I", str(ROOT / "scripts" / "tj_region.py")],
                               env=env, capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    def test_python_and_c_header_tables_match(self):
        m = load_region("AS")
        header = (ROOT / "src" / "tj_region.h").read_text(encoding="utf-8")
        body = header.split("static inline uint32_t tj_addr", 1)[1].split("static inline uint32_t tj_toc_off", 1)[0]
        as_part = body.split("#if defined(TJ_REGION_AS)", 1)[1].split("#elif defined(TJ_REGION_EU)", 1)[0]
        c_shifts = [(int(a, 16), int(b, 16), int(d))
                    for a, b, d in re.findall(r"\{ 0x([0-9A-F]+)u, 0x([0-9A-F]+)u, (-?\d+) \}", as_part)]
        c_exact = {int(a, 16): int(b, 16)
                   for a, b in re.findall(r"\{ 0x([0-9A-F]+)u, 0x([0-9A-F]+)u \}", as_part)}
        self.assertEqual(tuple(c_shifts), m.AS_SHIFTS)
        self.assertEqual(c_exact, m.AS_EXACT)
        self.assertIn("#define TJ_SAVE_DIR_PREFIX \"BCAS20233-AUTO-\"", header)
        self.assertIn("#define TJ_DEFAULT_LANGUAGE 10", header)

        # Non-AS regions stay identity for TOC offsets and keep their own title IDs.
        us = load_region("US")
        self.assertEqual(us.REGION, "US")

    def test_cmake_and_patch_registration(self):
        cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("^(US|EU|AS)$", cmake)
        self.assertIn("TJ_REGION_AS", cmake)
        patch = ROOT / "patches" / "ps3recomp" / "tj-asia.patch"
        self.assertTrue(patch.is_file())
        self.assertIn("font_pick_glyph", patch.read_text(encoding="utf-8"))
        build_ps1 = (ROOT / "scripts" / "tj_build_all.ps1").read_text(encoding="utf-8")
        self.assertIn("'tj-asia.patch'", build_ps1)
        self.assertIn("'tj-flipgov-region.patch'", build_ps1)
        self.assertIn(AS_ELF_SHA256.upper(), build_ps1)
        flip_patch = ROOT / "patches" / "ps3recomp" / "tj-flipgov-region.patch"
        self.assertTrue(flip_patch.is_file())
        flip_text = flip_patch.read_text(encoding="utf-8")
        for addr in ("0x003B439Cu", "0x003B43A0u", "0x00C0410Cu", "0x00C0411Cu"):
            self.assertIn(f"TJ_ADDR({addr})", flip_text)

    def test_asia_elf_spu_offsets_and_vector_compares(self):
        elf = ROOT / "input" / "EBOOT.ELF"
        if not elf.is_file() or hashlib.sha256(elf.read_bytes()).hexdigest() != AS_ELF_SHA256:
            self.skipTest("input/EBOOT.ELF is not the verified Asian v1.00 ELF")

        m = load_region("AS")
        data = elf.read_bytes()
        phoff = struct.unpack_from(">Q", data, 32)[0]
        segs = []
        for i in range(struct.unpack_from(">H", data, 54)[0]):
            ph = struct.unpack_from(">IIQQQQQQ", data, phoff + i * 56)
            if ph[0] == 1 and ph[5]:
                segs.append((ph[3], ph[2], ph[5]))

        def read_bytes(va, n):
            for v, o, s in segs:
                if v <= va and va + n <= v + s:
                    return data[o + va - v:o + va - v + n]
            return None

        for off, size in US_SPU_IMAGES.values():
            self.assertIsNotNone(read_bytes(m.addr(0x10000 + off) - 0x10000, size))

        opcodes = {"==": 198, ">=": 454, ">": 710}
        manifest = json.loads((ROOT / "scripts" / "vector_compare_record.json").read_text(encoding="utf-8"))["entries"]
        self.assertEqual(len(manifest), 578)
        for entry in manifest:
            f_as = int(m.tr(entry["signature"][0]), 16)
            pc_as = int(m.tr(entry["pc"]), 16)
            word = struct.unpack(">I", read_bytes(pc_as, 4))[0]
            op, vd, va, vb = entry["signature"][2:]
            self.assertGreaterEqual(pc_as, f_as)
            self.assertEqual((word >> 26, word & 1023), (4, opcodes[op]))
            self.assertEqual(((word >> 21) & 31, (word >> 16) & 31, (word >> 11) & 31), (vd, va, vb))

        # TOC offsets for C runtime checks
        self.assertEqual(m.addr(0x001E93E8), 0x001E8E34)
        self.assertEqual(m.addr(0x0025FD20), 0x0025F784)
        self.assertEqual(m.addr(0x003591F8), 0x003591E0)

        # Flip governor globals verified against the Asian TOC pointers.
        self.assertEqual(m.addr(0x003B439C), 0x003B42EC)
        self.assertEqual(m.addr(0x003B43A0), 0x003B42F0)
        self.assertEqual(m.addr(0x00C0410C), 0x00C0408C)
        self.assertEqual(m.addr(0x00C0411C), 0x00C0409C)
        self.assertEqual(struct.unpack(">I", read_bytes(0x00359220 + 0x1314, 4))[0], m.addr(0x003B439C))
        self.assertEqual(struct.unpack(">I", read_bytes(0x00359220 + 0x1318, 4))[0], m.addr(0x003B43A0))
        self.assertEqual(struct.unpack(">I", read_bytes(0x00359220 + 0x1514, 4))[0], m.addr(0x00C0410C))
        self.assertEqual(read_bytes(m.addr(0x003B439C), 1)[0], 1)
        self.assertEqual(struct.unpack(">I", read_bytes(m.addr(0x003B43A0), 4))[0], 2)

    def test_asia_dialog_semantics_compile(self):
        recomp = Path(os.environ.get("PS3RECOMP_DIR") or (ROOT.parent / "ps3recomp"))
        src_c = recomp / "libs" / "system" / "cellMsgDialog.c"
        compiler = shutil.which("clang-cl") or r"C://Program Files//LLVM//bin//clang-cl.exe"
        if not src_c.is_file() or not Path(compiler).is_file():
            self.skipTest("patched ps3recomp cellMsgDialog.c or clang-cl not available")

        harness = r"""
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "cellMsgDialog.h"
#include "cellSysutil.h"
#include "ps3emu/guest_call.h"

static uint8_t arena[0x10000];
uint8_t* vm_base = arena;
int g_resv_store_active = 0;
void ppu_resv_break_store(uint64_t a, uint32_t b) { (void)a; (void)b; }
static int cb_calls;
static s32 cb_last = 99;
static void fake_guest(uint32_t opd, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3,
                       uint64_t a4, uint64_t a5, uint64_t a6, uint64_t a7) {
    (void)opd; (void)a2; (void)a3; (void)a4; (void)a5; (void)a6; (void)a7;
    cb_calls++; cb_last = (s32)a0;
}
ps3_guest_caller_fn g_ps3_guest_caller = fake_guest;
void cellMsgDialogDispatchPending(void);

int main(void) {
    /* 0xA1 = OK | disable_cancel | se_normal: valid OK dialog, answered on next poll. */
    if (cellMsgDialogOpen2(0xA1, (const char*)0x100, (void*)0x1000, 0, 0) != CELL_OK) return 1;
    if (cb_calls != 0) return 2;                 /* not closed inside Open2 */
    cellMsgDialogDispatchPending();
    if (cb_calls != 1 || cb_last != CELL_MSGDIALOG_BUTTON_OK) return 3;

    /* 0x81 = no buttons: stays open until Close; Close overrides with BUTTON_NONE. */
    cb_calls = 0;
    if (cellMsgDialogOpen2(0x81, (const char*)0x100, (void*)0x1000, 0, 0) != CELL_OK) return 4;
    cellMsgDialogDispatchPending();
    if (cb_calls != 0) return 5;                 /* must still be open */
    if (cellMsgDialogClose(0.0f) != CELL_OK) return 6;
    cellMsgDialogDispatchPending();
    if (cb_calls != 1 || cb_last != CELL_MSGDIALOG_BUTTON_NONE) return 7;
    if (cellMsgDialogClose(0.0f) != CELL_MSGDIALOG_ERROR_DIALOG_NOT_OPENED) return 8;

    /* Invalid type bits rejected. */
    if (cellMsgDialogOpen2(0x00010000, (const char*)0x100, 0, 0, 0) != CELL_MSGDIALOG_ERROR_PARAM) return 9;
    printf("PASS asia dialog checks\n");
    return 0;
}
"""
        with tempfile.TemporaryDirectory(prefix="tj-asia-dialog-") as d:
            d = Path(d)
            hp = d / "test.c"
            hp.write_text(harness, encoding="utf-8")
            env = dict(os.environ)
            # cl/harness build via clang-cl directly on sources (one link step)
            cmd = [compiler, "/nologo", "/O2", "/std:c17", "/DTJ_REGION_AS", "/D_CRT_SECURE_NO_WARNINGS",
                   f"/I{recomp / 'include'}", f"/I{recomp / 'libs' / 'system'}", f"/I{recomp / 'runtime' / 'ppu'}",
                   str(src_c), str(hp), f"/Fe{d / 't.exe'}", "/link", "/SUBSYSTEM:CONSOLE"]
            r = subprocess.run(cmd, env=env, capture_output=True, text=True)
            if r.returncode:
                self.fail("compile failed://n" + r.stdout + r.stderr)
            r = subprocess.run([str(d / "t.exe")], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, f"returncode={r.returncode} out={r.stdout} err={r.stderr}")
            self.assertIn("PASS asia dialog checks", r.stdout)


if __name__ == "__main__":
    unittest.main()
