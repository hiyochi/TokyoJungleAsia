#!/usr/bin/env python3
"""Extract PS3_GAME from a PS3 disc ISO (ISO9660) into a game folder.

Standard library only. Produces <dest>/PARAM.SFO, <dest>/USRDIR/... (the contents
of PS3_GAME), the layout the recomp build and launcher expect.

Usage:
  python -I scripts/extract_iso.py <game.iso> <dest-folder>
"""
import argparse
import os
import struct
from pathlib import Path

SECTOR = 2048


class Iso9660:
    def __init__(self, path):
        self.f = open(path, "rb")
        self.f.seek(16 * SECTOR)
        pvd = self.f.read(SECTOR)
        if pvd[0] != 1 or pvd[1:6] != b"CD001":
            raise ValueError(f"{path} is not an ISO9660 image (or uses UDF without ISO9660 bridge)")
        rec = pvd[156:156 + pvd[156]]
        self.root = (struct.unpack_from("<I", rec, 2)[0], struct.unpack_from("<I", rec, 10)[0])

    def close(self):
        self.f.close()

    def entries(self, extent, size):
        self.f.seek(extent * SECTOR)
        data = self.f.read(size)
        pos = 0
        while pos < len(data):
            length = data[pos]
            if length == 0:
                pos = ((pos // SECTOR) + 1) * SECTOR
                continue
            rec = data[pos:pos + length]
            if len(rec) < 34:
                break
            ext = struct.unpack_from("<I", rec, 2)[0]
            sz = struct.unpack_from("<I", rec, 10)[0]
            flags = rec[25]
            nlen = rec[32]
            raw = rec[33:33 + nlen]
            if raw not in (b"\x00", b"\x01"):
                name = raw.decode("ascii", "replace").split(";")[0].rstrip(".")
                yield name, ext, sz, bool(flags & 2)
            pos += length

    def find(self, *parts):
        cur = self.root
        found = None
        for part in parts:
            found = next((e for e in self.entries(*cur) if e[0].upper() == part.upper()), None)
            if found is None:
                return None
            cur = (found[1], found[2])
        return found

    def extract_tree(self, extent, size, out_dir: Path):
        out_dir.mkdir(parents=True, exist_ok=True)
        for name, ext, sz, is_dir in self.entries(extent, size):
            # Skip PS3_UPDATE (firmware updater, large and never needed).
            if is_dir and name.upper() == "PS3_UPDATE":
                continue
            target = out_dir / name
            if is_dir:
                self.extract_tree(ext, sz, target)
            else:
                self.f.seek(ext * SECTOR)
                remaining = sz
                with open(target, "wb") as out:
                    while remaining:
                        chunk = self.f.read(min(4 * 1024 * 1024, remaining))
                        if not chunk:
                            raise IOError(f"unexpected end of ISO reading {target}")
                        out.write(chunk)
                        remaining -= len(chunk)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("iso", type=Path)
    parser.add_argument("dest", type=Path)
    args = parser.parse_args()
    iso = Iso9660(str(args.iso))
    try:
        ps3_game = iso.find("PS3_GAME")
        if not ps3_game:
            raise SystemExit(f"{args.iso} has no PS3_GAME directory: not a PS3 disc image")
        iso.extract_tree(ps3_game[1], ps3_game[2], args.dest)
    finally:
        iso.close()
    sfo = args.dest / "PARAM.SFO"
    eboot = args.dest / "USRDIR" / "EBOOT.BIN"
    if not sfo.is_file() or not eboot.is_file():
        raise SystemExit(f"extraction incomplete in {args.dest}: PARAM.SFO or USRDIR/EBOOT.BIN missing")
    print(f"Extracted PS3_GAME from {args.iso.name} to {args.dest}")


if __name__ == "__main__":
    main()
