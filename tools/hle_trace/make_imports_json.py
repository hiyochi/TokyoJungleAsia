#!/usr/bin/env python3
"""make_imports_json.py - write [{library, nid, stub}] from a decrypted PS3 EBOOT.ELF.

rpcs3_calltrace.py (GDB breakpoints on import stubs), rpcs3_log2calltrace.py and
hle_diff.py --coverage/--imports consume this list. Retail decrypted EBOOTs do
not always carry a PT_0x60000002 proc_prx_param segment, so ppu_loader.parse_imports
finds nothing on them; the 0x2C000001 library import descriptors below are present
in all supported Tokyo Jungle builds (US, EU, AS) and their stub entries are the
exact addresses the title's `bl` instructions call.

Usage:
  python tools/hle_trace/make_imports_json.py --elf input/EBOOT.ELF \
      -o analysis/EBOOT.imports.json

Python 3.9+, standard library only (nid_database from ps3recomp is optional and
only adds function names).
"""
import argparse
import json
import os
import struct
import sys
import warnings

DESC_MAGIC = 0x2C000001
PT_LOAD = 1
PF_X = 1


def _segments(data):
    if data[:4] != b"\x7fELF" or data[4] != 2 or data[5] != 2:
        raise SystemExit("expected a big-endian ELF64 PPU ELF (EI_CLASS=2, EI_DATA=2)")
    phoff, = struct.unpack_from(">Q", data, 0x20)
    phentsize, phnum = struct.unpack_from(">HH", data, 0x36)
    out = []
    for i in range(phnum):
        p_type, p_flags, p_off, p_va, _pa, p_fsz, _msz, _al = struct.unpack_from(
            ">IIQQQQQQ", data, phoff + i * phentsize)
        if p_type == PT_LOAD and p_fsz and p_off + p_fsz <= len(data):
            out.append((p_va, p_off, p_fsz, p_flags))
    return out


def _reader(data, segs):
    def rd(va, n):
        for v, o, sz, _f in segs:
            if v <= va and va + n <= v + sz:
                return data[o + (va - v):o + (va - v) + n]
        return None

    def u32(va):
        b = rd(va, 4)
        return struct.unpack(">I", b)[0] if b else 0

    def u16(va):
        b = rd(va, 2)
        return struct.unpack(">H", b)[0] if b else 0

    def cstr(va, maxlen=128):
        out = bytearray()
        while len(out) < maxlen:
            b = rd(va + len(out), 1)
            if not b or b == b"\0":
                break
            out += b
        return out.decode("ascii", "strict") if out else ""

    return rd, u32, u16, cstr


def parse_import_descriptors(path):
    """Return [{library, nid, stub, name?}] sorted by stub address, deduped by NID."""
    with open(path, "rb") as f:
        data = f.read()
    segs = _segments(data)
    rd, u32, u16, cstr = _reader(data, segs)
    exec_ranges = [(v, v + sz) for v, _o, sz, fl in segs if fl & PF_X]

    def is_code(a):
        return (a & 3) == 0 and any(lo <= a < hi for lo, hi in exec_ranges)

    out = []
    seen_nids = set()
    for v, _o, sz, _fl in segs:
        va = v
        end = v + sz
        while va + 0x2C <= end:
            if u32(va) != DESC_MAGIC:
                va += 4
                continue
            cnt = u16(va + 6)
            lib_va, nt, st = u32(va + 0x10), u32(va + 0x14), u32(va + 0x18)
            if not (1 <= cnt <= 2000):
                va += 4
                continue
            if not (nt and st and rd(nt, 4 * cnt) is not None and rd(st, 4 * cnt) is not None):
                va += 4
                continue
            try:
                lib = cstr(lib_va)
            except UnicodeDecodeError:
                va += 4
                continue
            if not lib or not all(32 <= ord(ch) < 127 for ch in lib):
                va += 4
                continue
            for i in range(cnt):
                nid = u32(nt + 4 * i)
                stub = u32(st + 4 * i)
                if not nid or nid in seen_nids or not is_code(stub):
                    continue
                seen_nids.add(nid)
                out.append({"library": lib, "nid": nid, "stub": stub})
            va += 0x2C

    names = nid_names()
    for e in out:
        if e["nid"] in names:
            _mod, name = names[e["nid"]]
            e["name"] = name
        e["nid"] = "0x%08X" % e["nid"]
        e["stub"] = "0x%08X" % e["stub"]
    out.sort(key=lambda e: int(e["stub"], 16))
    return out


def nid_names():
    roots = []
    if os.environ.get("PS3RECOMP_TOOLS"):
        roots.append(os.environ["PS3RECOMP_TOOLS"])
    if os.environ.get("PS3RECOMP_DIR"):
        roots.append(os.path.join(os.environ["PS3RECOMP_DIR"], "tools"))
    repo = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    roots.append(os.path.join(repo, ".build", "ps3recomp_clean", "tools"))
    for r in roots:
        if os.path.isdir(r) and r not in sys.path:
            sys.path.insert(0, r)
    try:
        with warnings.catch_warnings():
            warnings.simplefilter("ignore", ResourceWarning)
            import nid_database
            db = nid_database.get_default_db()
            return {nid: (mod, name) for nid, mod, name in db.all_entries()}
    except Exception:
        return {}

def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--elf", required=True, help="decrypted EBOOT.ELF (input/EBOOT.ELF)")
    ap.add_argument("-o", "--out", required=True, help="output EBOOT.imports.json path")
    args = ap.parse_args(argv)
    entries = parse_import_descriptors(args.elf)
    if not entries:
        raise SystemExit("no 0x2C000001 import descriptors found in %s" % args.elf)
    out_dir = os.path.dirname(os.path.abspath(args.out))
    os.makedirs(out_dir, exist_ok=True)
    with open(args.out, "w", encoding="utf-8") as f:
        json.dump(entries, f, indent=1)
    libs = {}
    for e in entries:
        libs[e["library"]] = libs.get(e["library"], 0) + 1
    named = sum(1 for e in entries if "name" in e)
    print("wrote %s: %d import stubs (%d NIDs resolved to names), %d libraries" %
          (args.out, len(entries), named, len(libs)))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
