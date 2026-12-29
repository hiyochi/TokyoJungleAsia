"""Tests for TokyoJungle.exe handling of disc .iso files in tools/launcher/launcher.c.

The C tests build a tiny synthetic ISO9660 image in Python (no game data) and compile a
small harness that #includes launcher.c. Requires zig (env ZIG or on PATH, or .build/zig_dl);
static wiring checks run everywhere without a compiler.
"""
import os
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SECTOR = 2048


def _record(name: bytes, ext: int, size: int, is_dir: bool) -> bytes:
    nlen = len(name)
    length = 33 + nlen + (1 if nlen % 2 == 0 else 0)
    rec = bytearray(length)
    rec[0] = length
    struct.pack_into("<I", rec, 2, ext)
    struct.pack_into(">I", rec, 6, ext)
    struct.pack_into("<I", rec, 10, size)
    struct.pack_into(">I", rec, 14, size)
    rec[25] = 2 if is_dir else 0
    struct.pack_into("<H", rec, 28, 1)
    struct.pack_into(">H", rec, 30, 1)
    rec[32] = nlen
    rec[33:33 + nlen] = name
    return bytes(rec)


def _pack_dir(records: list[bytes]) -> bytes:
    out = bytearray()
    sector_used = 0
    for r in records:
        if sector_used + len(r) > SECTOR:
            pad = SECTOR - sector_used
            out.extend(b"\x00" * pad)
            sector_used = 0
        out.extend(r)
        sector_used += len(r)
    if sector_used % SECTOR:
        out.extend(b"\x00" * (SECTOR - sector_used % SECTOR))
    return bytes(out)


def make_sfo(title_id: str, app_ver: str = "01.00") -> bytes:
    # Minimal SFO-shaped buffer: the launcher scans it for a supported TITLE_ID string.
    return (b"\x00PSF\x01\x00\x00\x00TITLE_ID\x00\x00" + title_id.encode("ascii") +
            b"\x00\x00APP_VER\x00" + app_ver.encode("ascii") + b"\x00" + b"\x00" * 512)[:1024]


def build_test_iso(path: Path, title_id: str, filler_count: int = 20):
    """Write a valid ISO9660 image with /PS3_GAME/PARAM.SFO;1 (and PS3_UPDATE dir to skip)."""
    sfo = make_sfo(title_id)
    root_lba = 18

    def root_records(game_lba: int, sfo_lba: int, update_lba: int) -> list[bytes]:
        recs = [_record(b"\x00", root_lba, SECTOR, True),
                _record(b"\x01", root_lba, SECTOR, True)]
        # Filler records so directory data crosses 2048-byte sector boundaries with 0-padding.
        for i in range(filler_count):
            name = f"FILLER_{i:02d}_LONG_NAME_ENTRY.DAT;1".encode("ascii")
            recs.append(_record(name, sfo_lba, len(sfo), False))
        recs.append(_record(b"PS3_GAME", game_lba, SECTOR, True))
        recs.append(_record(b"PS3_UPDATE", update_lba, SECTOR, True))
        return recs

    root_bytes = _pack_dir(root_records(0, 0, 0))
    root_sectors = (len(root_bytes) // SECTOR) or 1
    game_lba = root_lba + root_sectors
    sfo_lba = game_lba + 1
    update_lba = sfo_lba + 1
    root_recs = [_record(b"\x00", root_lba, SECTOR * root_sectors, True),
                 _record(b"\x01", root_lba, SECTOR * root_sectors, True)] + root_records(game_lba, sfo_lba, update_lba)[2:]
    for i in range(filler_count):
        name = f"FILLER_{i:02d}_LONG_NAME_ENTRY.DAT;1".encode("ascii")
        root_recs.append(_record(name, sfo_lba, len(sfo), False))
    root_recs.append(_record(b"PS3_GAME", game_lba, SECTOR, True))
    root_recs.append(_record(b"PS3_UPDATE", update_lba, SECTOR, True))
    game_recs = [_record(b"\x00", game_lba, SECTOR, True),
                 _record(b"\x01", root_lba, SECTOR * root_sectors, True),
                 _record(b"PARAM.SFO;1", sfo_lba, len(sfo), False)]

    root_bytes = _pack_dir(root_recs)
    root_sectors = len(root_bytes) // SECTOR
    game_bytes = _pack_dir(game_recs)

    total_sectors = update_lba + 1
    img = bytearray(total_sectors * SECTOR)
    # Primary Volume Descriptor
    pvd = 16 * SECTOR
    img[pvd] = 1
    img[pvd + 1:pvd + 6] = b"CD001"
    img[pvd + 6] = 1
    struct.pack_into("<I", img, pvd + 80, total_sectors)
    struct.pack_into(">I", img, pvd + 84, total_sectors)
    rrec = _record(b"\x00", root_lba, len(root_bytes), True)
    img[pvd + 156:pvd + 156 + len(rrec)] = rrec
    img[root_lba * SECTOR:(root_lba + root_sectors) * SECTOR] = root_bytes
    img[game_lba * SECTOR:(game_lba + 1) * SECTOR] = game_bytes
    img[sfo_lba * SECTOR:sfo_lba * SECTOR + len(sfo)] = sfo
    path.write_bytes(bytes(img))


def write_sfo_file(folder: Path, title_id: str = "BCAS20233"):
    folder.mkdir(parents=True, exist_ok=True)
    (folder / "PARAM.SFO").write_bytes(make_sfo(title_id))
    (folder / "USRDIR").mkdir(exist_ok=True)
    (folder / "USRDIR" / "EBOOT.BIN").write_bytes(b"fake elf stub for launcher UI test")


class LauncherSourceWiringTest(unittest.TestCase):
    def test_launcher_accepts_iso_in_picker_and_setup(self):
        c = (ROOT / "tools" / "launcher" / "launcher.c").read_text(encoding="utf-8")
        self.assertIn("static const wchar_t* iso_release_id(", c)
        self.assertIn('AppendMenuW(menu, MF_STRING, 1, ui_str(S_MENU_PICK_ISO))', c)
        self.assertIn('L"选择游戏 ISO 镜像 (.iso)\\x2026"', c)
        # Machine-read protocol strings must stay un-localized for RecompLauncher / setup.ps1.
        self.assertIn('"progress 1 Already built\\n"', c)
        self.assertIn('wcsncmp(text, L"ERROR:", 6)', c)
        self.assertIn('GetPrivateProfileStringW(L"launcher", L"ui_lang", L"auto"', c)
        self.assertIn("auto_find_game_input(game)", c)
        # License picked for a .iso must never be copied under "<file>.iso\...".
        self.assertIn("if (is_iso_file(dir)) {   /* next to the image", c)
        # -Game <path> reaches tj_build_all.ps1, which accepts .iso via -Game and -Bundled.
        self.assertIn("if ($Game) { $a += @('-Game', $Game) }", c)
        # DLC button / Shift override of -play / TJ_DLC_DIR wiring (manifest start.args uses -play).
        self.assertIn("(!arg_play || shift)", c)
        self.assertIn('SetEnvironmentVariableW(L"TJ_DLC_DIR"', c)
        self.assertIn("if ($Dlc) { $a += @('-Dlc', $Dlc) }", c)
        self.assertIn("static void dlc_start(HWND hwnd)", c)
        self.assertIn("ID_LOG_TAB_DLC", c)
        ps1 = (ROOT / "scripts" / "tj_build_all.ps1").read_text(encoding="utf-8")
        self.assertIn("$item.Extension -ieq '.iso'", ps1)
        self.assertIn("if ($Bundled)", ps1)

    def test_vblank_source_policy_and_manifest_wiring(self):
        import json
        c = (ROOT / "tools" / "launcher" / "launcher.c").read_text(encoding="utf-8")
        # scale > 1 uses auto policy from launcher.ini; default auto keeps QPC on 60 Hz.
        self.assertIn('GetPrivateProfileStringW(L"video", L"vblank_source", L"auto"', c)
        self.assertIn("apply_render_scale_vblank_env(primary_display_refresh_hz())", c)
        self.assertIn("display_hz >= 120 && display_hz % 60 == 0", c)
        self.assertNotIn('SetEnvironmentVariableW(L"TJ_VBLANK_SOURCE", L"display");\n    }', c)

        m = json.loads((ROOT / "recomplauncher.json").read_text(encoding="utf-8"))
        st = next((s for s in m["settings"] if s.get("id") == "vblank_source"), None)
        self.assertIsNotNone(st)
        self.assertEqual(st["defaults"], {"video/vblank_source": "auto"})
        vals = {ch["set"]["video/vblank_source"] for ch in st["choices"]}
        self.assertEqual(vals, {"auto", "qpc", "display"})

    def test_engine_fingerprint_launcher_wiring(self):
        c = (ROOT / "tools" / "launcher" / "launcher.c").read_text(encoding="utf-8")
        self.assertIn("static int compute_bundled_engine_stamp(", c)
        self.assertIn("tj_engine_fingerprint.ps1", c)
        self.assertIn("return strlen(s) == 64 && _stricmp(s, stamp) == 0;", c)

    def test_fsr_preset_non_hijacking_wiring(self):
        c = (ROOT / "tools" / "launcher" / "launcher.c").read_text(encoding="utf-8")
        # Clicking the preset never writes [game] smoothing straight to launcher.ini.
        self.assertNotIn('WritePrivateProfileStringW(L"game", L"smoothing", L"3", g_ini)', c)
        self.assertNotIn('WritePrivateProfileStringW(L"game", L"smoothing", L"2", g_ini)', c)
        self.assertIn("g_settings.smooth_val = 3;", c)
        self.assertIn("g_settings.smooth_dirty = 0;", c)
        # fsr preset must not force fullscreen over a later Windowed selection in wWinMain.
        self.assertNotIn("|| g_settings.fsr)", c)
        # Load-time checkbox state is derived from actual output_res + [game] smoothing.
        self.assertIn('GetPrivateProfileIntW(L"game", L"smoothing", 2, g_ini) == 3', c)


def find_zig() -> str | None:
    env_zig = os.environ.get("ZIG")
    if env_zig and Path(env_zig).is_file():
        return env_zig
    on_path = shutil.which("zig")
    if on_path:
        return on_path
    for cand in sorted(ROOT.glob(".build/zig_dl/*/zig.exe"), reverse=True):
        if cand.is_file():
            return str(cand)
    return None


class RecompLauncherManifestTest(unittest.TestCase):
    """recomplauncher.json rules matching RecompLauncher's check_copy (profile.rs).

    In RecompLauncher, an input with both file and folder formats gets kind
    "iso_or_folder": folders are checked with check.file / check.ids, while files are
    checked with check.iso9660 in the ISO's ROOT directory only (never check.file).
    """

    def test_manifest_accepts_iso_and_folder_without_forcing_rap(self):
        import json
        m = json.loads((ROOT / "recomplauncher.json").read_text(encoding="utf-8"))
        self.assertEqual(m.get("repo"), "hiyochi/TokyoJungleAsia")
        inputs = {i["id"]: i for i in m["inputs"]}
        game = inputs["game"]

        formats = game["formats"]
        self.assertTrue(any(f["type"] == "folder" for f in formats))
        file_fmts = [f for f in formats if f["type"] == "file"]
        self.assertEqual(len(file_fmts), 1)
        self.assertIn("iso", [e.lower() for e in file_fmts[0].get("extensions", [])])

        # Asian folders never need .rap: no format-level requires on game.
        for f in formats:
            self.assertNotIn("requires", f)

        chk = game["check"]
        self.assertEqual(chk["file"], "USRDIR/EBOOT.BIN")
        # RecompLauncher's iso9660_root_has only scans root entries, no paths with '/'.
        self.assertEqual(chk["iso9660"], "PS3_DISC.SFB")
        self.assertNotIn("/", chk["iso9660"])
        self.assertNotIn("\\", chk["iso9660"])
        self.assertEqual(set(chk["ids"]), {"NPUA80523", "NPEA00275", "NPHA80203", "BCAS20233"})

        self.assertIn("iso", game["label"].lower())
        self.assertIn(".rap", game.get("help", ""))

        rap = inputs["rap"]
        self.assertTrue(rap.get("optional"))
        self.assertEqual(rap["role"], "key")

        # Optional {input:rap} must stay in one argument so it is omitted cleanly when unset.
        pargs = m["prepare"]["args"]
        self.assertIn("--game={input:game}", pargs)
        self.assertIn("--rap={input:rap}", pargs)
        # start.args must not depend on {input:game} so keeps_copy + done work after deleting the ISO.
        self.assertNotIn("--game={input:game}", m["start"]["args"])


class LauncherIsoCTest(unittest.TestCase):
    def test_iso_reader_and_auto_discovery(self):
        zig = find_zig()
        if not zig:
            self.skipTest("zig not found (set ZIG or put zig.exe on PATH)")
        with tempfile.TemporaryDirectory() as tmp:
            tmp_p = Path(tmp)
            # 1. Synthetic ISOs with different TITLE_IDs.
            build_test_iso(tmp_p / "as_disc.iso", "BCAS20233", filler_count=40)
            build_test_iso(tmp_p / "npha.iso", "NPHA80203", filler_count=5)
            build_test_iso(tmp_p / "us_disc.iso", "NPUA80523", filler_count=0)
            build_test_iso(tmp_p / "eu_disc.iso", "NPEA00275", filler_count=10)
            build_test_iso(tmp_p / "other.iso", "BLUS99999", filler_count=3)
            (tmp_p / "fake.iso").write_bytes(b"this is not an ISO9660 image")

            # 2. Auto-discovery fixtures.
            (tmp_p / "case_iso_here").mkdir()
            shutil.copy2(tmp_p / "as_disc.iso", tmp_p / "case_iso_here" / "only.iso")

            (tmp_p / "case_parent" / "app").mkdir(parents=True)
            shutil.copy2(tmp_p / "npha.iso", tmp_p / "case_parent" / "game.iso")

            # Extracted folder next to launcher wins over an .iso in the same folder.
            (tmp_p / "case_extracted").mkdir()
            write_sfo_file(tmp_p / "case_extracted" / "mygame")
            shutil.copy2(tmp_p / "as_disc.iso", tmp_p / "case_extracted" / "z.iso")

            # Extracted folder inside gamedata\<name> is found too.
            (tmp_p / "case_gamedata").mkdir()
            write_sfo_file(tmp_p / "case_gamedata" / "gamedata" / "disccopy")

            # Truly isolated empty folder tree (isolated dir outside root so parent has no iso).
            isolated_parent = Path(tempfile.mkdtemp())
            empty_app = isolated_parent / "outer" / "inner" / "app"
            empty_app.mkdir(parents=True)
            env = dict(os.environ, LAUNCHER_ISO_EMPTY_DIR=str(empty_app))

            # 3. Compile harness with zig cc.
            exe = tmp_p / "launcher_iso_test.exe"
            cmd = [
                zig, "cc", "-target", "x86_64-windows-gnu", "-O1",
                "-DTJ_COMMIT=keepc",
                str(ROOT / "tests" / "test_launcher_iso.c"),
                "-o", str(exe),
                "-luser32", "-lgdi32", "-lcomctl32", "-ldwmapi", "-lshell32",
                "-lole32", "-lwindowscodecs", "-luuid", "-lwinhttp", "-lbcrypt",
            ]
            env_c = dict(os.environ)
            # Keep zig's caches on the same drive inside the workspace so sandboxed runs
            # never touch HOME, and zig's internal re-exec works reliably on Windows.
            env_c["ZIG_GLOBAL_CACHE_DIR"] = os.environ.get(
                "ZIG_GLOBAL_CACHE_DIR", str(ROOT / ".build" / "test-zig-cache"))
            env_c["ZIG_LOCAL_CACHE_DIR"] = os.environ.get(
                "ZIG_LOCAL_CACHE_DIR", str(ROOT / ".build" / "test-zig-local-cache"))
            c = subprocess.run(cmd, env=env_c, capture_output=True, text=True, timeout=300)
            self.assertEqual(c.returncode, 0, c.stdout + c.stderr)
            args = [str(exe), str(tmp_p)]
            # Also smoke-check against a real disc ISO if one is available locally (read-only).
            for real_iso in (Path(r"E:\game\Tokyo Jungle\Tokyo Jungle (Asia) (Zh,Ko).iso"),
                             ROOT / "NPHA80203.iso"):
                if real_iso.is_file():
                    args.append(str(real_iso))
                    break
            try:
                r = subprocess.run(args, env=env, capture_output=True, text=True, timeout=60)
                self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
                self.assertIn("OK launcher iso tests passed", r.stdout)
            finally:
                shutil.rmtree(isolated_parent, ignore_errors=True)


if __name__ == "__main__":
    unittest.main()
