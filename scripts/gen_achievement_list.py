#!/usr/bin/env python3
"""Generate the PS3 native Recomp Achievements list JSON from TROPHY.TRP.

Run from a machine that has an extracted game folder (contains no game code, only
trophy titles/descriptions in English plus points, intended for uploading in
RecompLauncher's List Builder / developer hub after the recomp is listed there):

    python scripts/gen_achievement_list.py --trp gamedata/NPHA80203/TROPDIR/NPWR01344_00/TROPHY.TRP \
        --game-id tokyojungleasia --out tools/achievements/ps3-native-list.json

The game's runtime also sends native_list from the player's own TROPHY.TRP (localized
titles and descriptions), so unlocks and toasts already work in RecompLauncher before
this list is hosted. A hosted list adds explicit point values, "win" type for Beaten
and bonus=true on the online-only trophy so Mastered stays achievable offline.
"""
import argparse
import json
import struct
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def parse_sfm_segments(data: bytes) -> dict[str, bytes]:
    assert len(data) >= 0x40 and data[:4] == b"\xdc\xa2\x4d\x00", "not a PS3 TRP file"
    segs: dict[str, bytes] = {}
    for off in range(0x40, min(0x40 + 1024 * 64, len(data) - 63), 64):
        raw = data[off:off + 36]
        name = raw.split(b"\x00", 1)[0].decode("ascii", errors="strict") if raw[0] else ""
        if not name or not all(c.isalnum() or c in "_." for c in name):
            break
        d_off = struct.unpack(">I", data[off + 36:off + 40])[0]
        d_size = struct.unpack(">I", data[off + 44:off + 48])[0]
        if d_off > len(data) or d_size > len(data) - d_off:
            break
        if name.endswith(".SFM") and d_size > 0:
            segs[name] = data[d_off:d_off + d_size]
    return segs


def clean(s: str) -> str:
    return " ".join(s.split())


def build_list(trp_bytes: bytes, game_id: str) -> dict:
    segs = parse_sfm_segments(trp_bytes)
    conf_root = ET.fromstring(conf_text(segs["TROPCONF.SFM"]))
    en_root = ET.fromstring(conf_text(segs["TROP.SFM"]))

    en_map: dict[int, tuple[str, str]] = {}
    for t in en_root.findall("trophy"):
        tid = int(t.attrib["id"], 10)
        en_map[tid] = (clean(t.findtext("name", "")), clean(t.findtext("detail", "")))

    items = []
    for t in conf_root.findall("trophy"):
        tid = int(t.attrib["id"], 10)
        grade = t.attrib.get("ttype", "B")
        if grade == "P":
            continue  # SPEC: platinum is omitted; completing the list earns Mastered
        title, desc = en_map.get(tid, (f"Trophy {tid}", ""))
        points = {"B": 5, "S": 10, "G": 25}.get(grade, 5)
        entry = {
            "id": tid,
            "title": title,
            "description": desc,
            "points": points,
        }
        # Story true ending completion is the Beaten condition.
        if tid == 1:
            entry["type"] = "win"
        # Trophy id 10 (World Debut) requires entering the online rankings, which this
        # offline port cannot reach; bonus keeps Mastered achievable offline.
        if tid == 10:
            entry["bonus"] = True
        items.append(entry)
    return {
        "format": 1,
        "game": game_id,
        "source": "native",
        "console": "ps3",
        "achievements": items,
    }


def conf_text(raw: bytes) -> str:
    s = raw.decode("utf-8")
    return s[s.index("<trophyconf"):]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--trp", type=Path)
    ap.add_argument("--game-id", default="tokyojungleasia")
    ap.add_argument("--out", type=Path, default=ROOT / "tools" / "achievements" / "ps3-native-list.json")
    args = ap.parse_args()

    trp = args.trp
    if trp is None:
        found = sorted((ROOT / "gamedata").glob("*/TROPDIR/*/TROPHY.TRP")) if (ROOT / "gamedata").is_dir() else []
        if not found:
            raise SystemExit("TROPHY.TRP not found (pass --trp path/to/TROPHY.TRP)")
        trp = found[0]

    obj = build_list(trp.read_bytes(), args.game_id)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(obj, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"Wrote {args.out} ({len(obj['achievements'])} trophies)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
