#!/usr/bin/env python3
"""Offline checks for recomplauncher.json against RecompLauncher SDK rules.

Uses stdlib only so CI's pure-Python gate can run it without extra packages.
Checks manifest structure, Easy Setup / Full Support requirements, input safety,
settings -> real INI key/value mapping, and keyboard bindings key names against
cellPad.c's parser table.
"""
import json
import os
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MANIFEST = ROOT / "recomplauncher.json"


def parse_cellpad_keys(c_source: str):
    block = c_source.split("s_pad_key_names[] = {", 1)[1].split("};", 1)[0]
    names = set(re.findall(r'\{"([^"]+)",\s*VK_', block))

    def parse(name: str) -> bool:
        if len(name) == 1 and name.upper() in "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789":
            return True
        m = re.fullmatch(r"[Ff](\d{1,2})", name)
        if m and 3 <= int(m.group(1)) <= 24:
            return True
        low = name.lower()
        return any(n.lower() == low for n in names)

    return parse


class RecompLauncherSdkTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.m = json.loads(MANIFEST.read_text(encoding="utf-8"))
        cls.inputs = {i["id"]: i for i in cls.m.get("inputs", [])}
        cls.config_ids = {c.get("id", "main") for c in cls.m.get("config", [])}
        cls.cells_path = ROOT / ".build" / "ps3recomp_clean" / "libs" / "input" / "cellPad.c"
        if not cls.cells_path.is_file():
            cls.cells_path = ROOT.parent / "ps3recomp" / "libs" / "input" / "cellPad.c"
        cls.key_ok = staticmethod(parse_cellpad_keys(cls.cells_path.read_text(encoding="utf-8"))) \
            if cls.cells_path.is_file() else None

    def test_official_schema(self):
        required = os.environ.get("TJ_REQUIRE_JSONSCHEMA") == "1"
        try:
            import jsonschema  # type: ignore
        except ImportError:
            if required:
                self.fail("jsonschema is required for release schema validation (TJ_REQUIRE_JSONSCHEMA=1)")
            self.skipTest("jsonschema not installed (offline structural tests below still run)")
        import urllib.request
        schema_path = ROOT / ".build" / "rl_sdk" / "schema.json"
        if schema_path.is_file():
            schema = json.loads(schema_path.read_text(encoding="utf-8"))
        else:
            try:
                req = urllib.request.Request(
                    "https://recomplauncher.com/schema/recomplauncher.json",
                    headers={"User-Agent": "Mozilla/5.0"})
                with urllib.request.urlopen(req, timeout=15) as r:
                    schema = json.loads(r.read().decode("utf-8"))
            except Exception as e:
                if required:
                    self.fail(f"official schema could not be fetched: {e}")
                self.skipTest(f"schema unavailable offline: {e}")
        cls = jsonschema.validators.validator_for(schema)
        cls.check_schema(schema)
        errs = list(cls(schema).iter_errors(self.m))
        self.assertEqual(errs, [], [f"{list(e.absolute_path)}: {e.message}" for e in errs])

    def test_easy_setup_and_full_support_fields(self):
        m = self.m
        self.assertEqual(m["format"], 1)
        self.assertEqual(m["repo"], "hiyochi/TokyoJungleAsia")
        # Start goes straight into the game and says so for Full Support.
        # start.args must NOT include {input:game} so done + keeps_copy work without the source copy.
        self.assertEqual(m["start"]["opens"], "game")
        self.assertIn("TokyoJungle.exe", m["start"]["program"])
        self.assertNotIn("--game={input:game}", m["start"]["args"])
        # -play skips our own settings window on Play from RecompLauncher.
        self.assertTrue(any("play" in a for a in m["start"]["args"]))

        # Game input role/defaults: first input id game (role default "game").
        self.assertEqual(m["inputs"][0]["id"], "game")
        self.assertEqual(m["inputs"][0].get("role", "game"), "game")
        self.assertIn("check", self.inputs["game"])

        # Redump #87385 (http://redump.org/disc/87385/): Tokyo Jungle Asia disc BCAS 20233 /
        # BCKS 10217, v01.00, green [!] (2+ original-media dumps).
        # Track 1: 1,143,808 sectors * 2048 = 2,342,518,784 bytes, CRC-32 f6765a66,
        # MD5 a5ffc5fff6225bcf253f49b44080da63, SHA-1 981e2f18128dc3df15b6bab23bb22c14bec530b6.
        self.assertEqual(m["inputs"][0].get("dumps"), [
            {"name": "Asia", "size": 2342518784, "crc32": "f6765a66"}
        ])

        # prepare: single-arg --game and --rap so keeps_copy / omitted optional inputs drop cleanly.
        p = m["prepare"]
        self.assertTrue(p["keeps_copy"])
        self.assertIn("--game={input:game}", p["args"])
        self.assertIn("--rap={input:rap}", p["args"])
        self.assertTrue(p.get("done"))
        for path in p["done"]:
            self.assertTrue(path.startswith("{data}/"), path)
        self.assertEqual(m["start"]["program"], m["prepare"]["program"])
        # keeps_copy requires folders.game.
        self.assertEqual(m["folders"]["game"], [{"path": "{data}/gamedata"}])
        # RPCS3 download must be an explicit required prepare.options consent tick with license.
        opts = {o["id"]: o for o in p.get("options", [])}
        self.assertIn("rpcs3", opts)
        self.assertTrue(opts["rpcs3"].get("required"))
        self.assertEqual(opts["rpcs3"].get("os"), ["windows"])
        self.assertIn("--allow-rpcs3-download", opts["rpcs3"].get("args", []))
        self.assertTrue(opts["rpcs3"]["license"]["url"].startswith("https://"))

    def test_self_update_and_exit_codes_and_paths(self):
        m = self.m
        # exit_codes avoid crash-like codes 3, 5, 9 (guide: exit_codes).
        for k in m.get("exit_codes", {}):
            self.assertNotIn(int(k), (3, 5, 9))
            self.assertGreaterEqual(int(k), 1)
            self.assertLessEqual(int(k), 125)
        # --prepare's own failure codes must also avoid crash-like codes 3, 5, 9.
        lc = (ROOT / "tools" / "launcher" / "launcher.c").read_text(encoding="utf-8")
        m_cp = re.search(r"if \(!CreateProcessW\([^;]+\)\)\s*return (\d+);", lc)
        self.assertIsNotNone(m_cp)
        self.assertNotIn(int(m_cp.group(1)), (3, 5, 9))
        # Distinct name from upstream's entry, and documented CPU requirement in system.minimum.
        self.assertEqual(m["name"], "Tokyo Jungle Recomp (Asia)")
        self.assertIn("SSSE3", m["system"]["minimum"].get("cpu", ""))
        # Every manifest path stays inside {install} or {data} (no %APPDATA%, no .. escape).
        raw = json.dumps(m)
        self.assertNotIn("%APPDATA%", raw)
        self.assertNotIn("..", json.dumps([
            x for s in m.get("saves", []) for x in [s]
        ]))
        for s in m.get("saves", []):
            self.assertTrue(s.startswith("{data}/"), s)
        # Existing saves order preserved in-place when moving to {data} (positional backup/restore contract).
        self.assertEqual(m["saves"], [
            "{data}/savedata",
            "{data}/controls.ini",
            "{data}/launcher.ini",
        ])
        # Shader cache lives under {data}/cache and actions expose textures folder.
        self.assertEqual(m["folders"]["textures"], [{"path": "{data}/textures"}])
        actions = {a["id"]: a for a in m.get("actions", [])}
        self.assertEqual(actions["shaders"]["clear"], "cache/shader-cache")
        self.assertEqual(actions["textures"]["open"], "textures")
        # Invalid/no-op settings window toggle is not exposed when start.args passes -play.
        self.assertNotIn("window", {s["id"] for s in m["settings"]})
        # Mods disabled explicitly so store profiles don't add a Mods tab without a loader.
        self.assertIs(m.get("mods"), False)
        # launcher.ini must NOT be shipped in release zip (would overwrite settings on update).
        rel_ps1 = (ROOT / "scripts" / "make_release.ps1").read_text(encoding="utf-8")
        self.assertIn("recomplauncher.json", rel_ps1)
        self.assertNotIn("Copy-Item (Join-Path $Src 'launcher.ini')", rel_ps1)

    def test_settings_keys_match_game_and_launcher_ini_keys(self):
        m = self.m
        valid_game_ints = {
            "smoothing": {0, 1, 2, 3},
            "sharpness": set(range(0, 101)),
            "smaa_ultra": {0, 1},
            "post_sharp": set(range(0, 101)),
            "color_grade": {0, 1, 2, 3},
            "key_prompts": {0, 1},
            "vibration": {0, 1},
            "volume": set(range(0, 101)),
            "show_fps": {0, 1},
            "skip_intro": {0, 1},
            "language": {-1, 1, 9, 10, 18},
        }
        valid_other = {
            "video/scale": {"1", "2", "3"},
            "video/fullscreen": {"0", "1"},
            "video/output_res": {"internal", "monitor", "1280x720", "1600x900",
                                 "1920x1080", "2560x1080", "2560x1440",
                                 "3440x1440", "3840x2160"},
            "video/output_aspect": {"fit", "stretch"},
            "video/horplus": {"0", "1"},
            "video/aniso": {"0", "2", "4", "8", "16"},
            "video/shadow_scale": {"1", "2", "4"},
            "video/lod_bias": {"", "auto", "-0.5", "-1.0"},
            "video/offrt_scale": {"1", "2", "3"},
            "video/vblank_source": {"auto", "qpc", "display"},
            "video/backbuffer_10bit": {"0", "1"},
            "video/tex_replace": {"0", "1"},
            "video/tex_dump": {"0", "1"},
            "launcher/ui_lang": {"auto", "zh", "en"},
            "launcher/dont_ask": {"0", "1"},
        }

        def check_value(key: str, val: str):
            if key.startswith("game/") and key.split("/", 1)[1] in valid_game_ints:
                self.assertIn(int(val), valid_game_ints[key.split("/", 1)[1]], f"{key}={val}")
            elif key in valid_other:
                self.assertIn(val, valid_other[key], f"{key}={val}")
            else:
                self.fail(f"Unknown or unverified settings key in manifest: {key}={val}")

        seen_ids = set()
        for st in m["settings"]:
            self.assertNotIn(st["id"], seen_ids)
            seen_ids.add(st["id"])
            if "group" in st and st["group"] == "Advanced":
                self.assertIn("Advanced", {g["id"] for g in m.get("groups", [])})
            for k, v in st.get("defaults", {}).items():
                self.assertTrue(k in valid_other or (k.startswith("game/") and k[5:] in valid_game_ints)
                                or k.startswith("keyboard/"), k)
            for ch in st.get("choices", []):
                for k, v in ch.get("set", {}).items():
                    check_value(k, v)
                for k, v in st.get("when", {}).items():
                    check_value(k, v)
            if "slider" in st:
                sl = st["slider"]
                self.assertGreater(sl["max"], sl["min"])
                self.assertTrue(sl["key"] in valid_other or sl["key"].startswith("game/"), sl["key"])

        # Group list for Advanced group is declared so advanced=true hides the whole group.
        self.assertIn({"id": "Advanced", "advanced": True}, m["groups"])

    def test_keyboard_bindings_names_and_defaults_match_cellpad_parser(self):
        if not self.key_ok:
            self.skipTest("cellPad.c source not found locally")
        st = next(s for s in self.m["settings"] if s.get("id") == "keys")
        b = st["bindings"]
        self.assertEqual(st["in"], "controls")
        # controls config points at controls.ini as ini
        ctrl_cfg = next(c for c in self.m["config"] if c["id"] == "controls")
        self.assertEqual(ctrl_cfg["format"], "ini")
        self.assertIn("{data}/controls.ini", ctrl_cfg["file"][0]["path"])

        # Every default token is accepted by cellPad.c's pad_key_from_name.
        for k, v in st["defaults"].items():
            for tok in [x.strip() for x in v.split(",") if x.strip()]:
                self.assertTrue(self.key_ok(tok), f"default key {tok} for {k} rejected by cellPad")

        # Launcher key names + names-mapped names produce names cellPad accepts
        # (mimic profile.rs Bindings::file_name group behaviour for the relevant names).
        key_names_groups = [
            ["Return", "Enter"], ["Escape", "Esc"], ["Ctrl", "Control"], ["Space"],
            ["Backspace"], ["Delete", "Del"], ["Page Up", "PageUp"], ["Page Down", "PageDown"],
            ["Up"], ["Down"], ["Left"], ["Right"],
            ["Mouse Left", "MouseLeft"], ["Mouse Right", "MouseRight"],
            ["Mouse Middle", "MouseMiddle"], ["Mouse 4", "Mouse4"], ["Mouse 5", "Mouse5"],
        ]
        names = {k.lower(): v for k, v in b["names"].items()}
        samples = [g[0] for g in key_names_groups] + ["Caps Lock", "A", "Z", "5", "F3", "F12"]
        for name in samples:
            group = next((g for g in key_names_groups if any(n.lower() == name.lower() for n in g)), [name])
            tries = [name] + [n for n in group if n.lower() != name.lower()]
            mapped = next((names[t.lower()] for t in tries if t.lower() in names), name)
            self.assertTrue(self.key_ok(mapped), f"binding key '{name}' -> '{mapped}' rejected by cellPad")

        # Every action key points to keyboard/<valid action> in controls.ini.
        action_keys = {a["key"] for a in b["actions"]}
        expected_acts = {"cross", "circle", "square", "triangle", "l1", "r1", "l2", "r2",
                         "l3", "r3", "start", "select", "up", "down", "left", "right",
                         "lstick_up", "lstick_down", "lstick_left", "lstick_right",
                         "rstick_up", "rstick_down", "rstick_left", "rstick_right"}
        self.assertEqual(action_keys, {f"keyboard/{a}" for a in expected_acts})
        self.assertEqual(b["max"], 3)

    def test_build_script_supports_rebuild_without_game_arg(self):
        ps1 = (ROOT / "scripts" / "tj_build_all.ps1").read_text(encoding="utf-8")
        # Empty -Game branch must consult local-paths.ini / launcher.ini [paths] game= and gamedata subfolders.
        self.assertIn("[IO.File]::ReadAllLines($iniPath)", ps1)
        self.assertIn("local-paths.ini", ps1)
        self.assertIn("Join-Path $Root 'gamedata'", ps1)
        # UTF-8 console output and consent-gated RPCS3 download with mandatory SHA-256.
        self.assertIn("[Console]::OutputEncoding = $utf8NoBom", ps1)
        self.assertIn("AllowRpcs3Download", ps1)
        self.assertIn("if (-not $hash)", ps1)
        self.assertIn("if (-not $rap -and -not $Launcher)", ps1)
        # Launcher recognises an iso path by extension for the kept-extracted fallback,
        # without requiring the deleted .iso file to still exist in already_built().
        lc = (ROOT / "tools" / "launcher" / "launcher.c").read_text(encoding="utf-8")
        self.assertIn("static int path_is_iso_name(", lc)
        self.assertIn("if (!path_is_iso_name(iso)) return 0;", lc)
        self.assertIn("if (extracted_for_iso_built(game, tmp)) wcscpy(game, tmp);", lc)
        self.assertIn("if (extracted_for_iso_built(game, NULL)) return 1;", lc)
        self.assertNotIn("if (is_iso_file(game)) return extracted_for_iso_built(game, NULL);", lc)
        # RecompLauncher mode must never block on crash MessageBox or open native GUI on -play.
        self.assertIn("if (is_recomp_env() && arg_play) return 1;", lc)
        self.assertIn("if (!is_recomp_env() && (code >= 0xC0000000u || code == 0x80000003u))", lc)
        self.assertIn("RECOMPLAUNCHER_DATA", lc)
        self.assertIn("[Console]::OutputEncoding = $utf8NoBom", lc)


if __name__ == "__main__":
    unittest.main()
