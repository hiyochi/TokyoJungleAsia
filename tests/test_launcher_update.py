"""Tests for TokyoJungle.exe release update detection and self-upgrade.

Runs static wiring checks everywhere. With zig available (ZIG env, PATH, or .build/zig_dl)
also compiles a C harness against tools/launcher/launcher.c, serves tiny synthetic release
packages on a loopback HTTP server (no external network needed), and exercises the real
WinHTTP download, CNG SHA-256 verification, System32 tar extraction and transactional apply.
"""
import hashlib
import io
import json
import os
import shutil
import subprocess
import threading
import unittest
import zipfile
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TAG = "v9.9.9"
ZIP_NAME = f"TokyoJungle-Recomp-{TAG}-Windows-x64.zip"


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


def make_release_zip(include_license: bool = True) -> bytes:
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w", zipfile.ZIP_DEFLATED) as zf:
        zf.writestr("TokyoJungle.exe", b"MZ" + b"\x00" * (70 * 1024 - 2) + b"NEW-PAYLOAD")
        zf.writestr("recomplauncher.json", '{"format":1,"repo":"local-test"}')
        if include_license:
            zf.writestr("LICENSE", "new license")
        zf.writestr("THIRD-PARTY.txt", "new third party")
        zf.writestr("version.txt", TAG + "\n")
        zf.writestr("source/tokyojungle/scripts/tj_build_all.ps1", "# new build script\n")
        zf.writestr("source/tokyojungle/tools/launcher/launcher.c", "/* new source */\n")
        zf.writestr("source/ps3recomp/marker.txt", "new ps3recomp\n")
        zf.writestr("tools/zig/zig.exe", b"MZ-new-zig")
    return buf.getvalue()


class LauncherUpdateWiringTest(unittest.TestCase):
    def test_sources_wire_release_version_hashes_and_safety_guards(self):
        c = (ROOT / "tools" / "launcher" / "launcher.c").read_text(encoding="utf-8")
        self.assertIn("https://api.github.com/repos/", c)
        self.assertIn("hiyochi/TokyoJungleAsia", c)
        self.assertIn('"SHA256SUMS.txt"', c)
        self.assertIn("update_apply_staged(", c)
        self.assertIn("BCryptHashData(", c)
        self.assertIn("update_can_self_update(", c)
        self.assertIn('L"check_updates"', c)
        self.assertIn('L"--check-update"', c)
        # External managers must never be overwritten by launcher self-update.
        self.assertIn('L"RECOMPLAUNCHER"', c)
        self.assertIn('L"RECOMPLAUNCHER_MODE"', c)
        self.assertIn('L".git"', c)
        # RecompLauncher-managed copies defer to RecompLauncher even without env vars:
        # library.json ownership (standard or portable) and pending RL swap folder.
        self.assertIn("library.json", c)
        self.assertIn("com.recomplauncher.app", c)
        self.assertIn('L".recomplauncher-game-update"', c)
        self.assertIn("S_UPD_MANAGED_BY_RL", c)
        self.assertIn("update_owner_kind(", c)
        self.assertIn("if (g_update_owner_kind != 1) add(hwnd, ID_UPDATE", c)
        self.assertIn("if (!g_update_supported || !g_upd_available || g_building || g_upd_wnd) return;", c)
        wmain = c[c.index("int WINAPI wWinMain"):]
        self.assertLess(wmain.index("if (arg_prepare) return prepare(arg_game);"),
                        wmain.index("init_version_info();"))
        # RecompLauncher machine protocol and version.txt output stay unchanged.
        self.assertIn('"progress 1 Already built\\n"', c)
        self.assertIn('wcsncmp(text, L"ERROR:", 6)', c)
        # Token-free HTML 302 tag check primary + scoped GH_TOKEN API fallback + 403 diagnostics.
        self.assertIn("https://github.com/hiyochi/TokyoJungleAsia/releases/latest", c)
        self.assertIn("L\"GH_TOKEN\"", c)
        self.assertIn("L\"GITHUB_TOKEN\"", c)
        self.assertIn("update_attach_token_for(", c)
        self.assertIn("update_check_via_tag_page(", c)
        self.assertIn('L"X-RateLimit-Remaining"', c)

        mr = (ROOT / "scripts" / "make_release.ps1").read_text(encoding="utf-8")
        self.assertIn('"-DTJ_VERSION=$Version"', mr)
        self.assertIn("-lwinhttp -lbcrypt", mr)
        self.assertIn("'version.txt'", mr)
        self.assertIn("Set-Content -LiteralPath (Join-Path $Stage 'version.txt')", mr)

        build = (ROOT / "scripts" / "tj_build_all.ps1").read_text(encoding="utf-8")
        self.assertIn('"-DTJ_VERSION=$rv"', build)
        self.assertIn("-lwinhttp -lbcrypt", build)
        self.assertIn("winhttp.lib bcrypt.lib", build)
        # Rebuilds inside a release bundle keep launcher.ini and engine intact. A bundled
        # rebuild started by a running launcher also keeps its own exe (-KeepLauncher), without
        # faking RECOMPLAUNCHER=1; manual script runs still rebuild/replace the launcher.
        self.assertIn("[switch]$KeepLauncher", build)
        self.assertIn(
            "$keepLauncher = ($KeepLauncher -or $env:RECOMPLAUNCHER -eq '1') -and (Test-Path -LiteralPath $launcherDest)",
            build,
        )
        self.assertIn("[switch]$KeepLauncher)", c)
        self.assertIn("if ($KeepLauncher) { $a += '-KeepLauncher' }", c)
        self.assertIn('g_commit[0] ? L" -KeepLauncher" : L""', c)
        self.assertLess(c.index("if ($KeepLauncher) { $a += '-KeepLauncher' }"),
                        c.index("# DLC from a source checkout"))

        iso_py = (ROOT / "tests" / "test_launcher_iso.py").read_text(encoding="utf-8")
        self.assertIn('"-lwinhttp", "-lbcrypt"', iso_py)

        wf = (ROOT / ".github" / "workflows" / "release.yml").read_text(encoding="utf-8")
        self.assertIn("test_launcher_update.py", wf)
        self.assertIn("'version.txt'", wf)


class _ReleaseHandler(BaseHTTPRequestHandler):
    server_version = "TJUpdateTest/1.0"

    def log_message(self, fmt, *args):
        pass

    def _send_bytes(self, code: int, body: bytes, ctype: str = "application/octet-stream", extra=None):
        if self.headers.get("Authorization"):
            self.server.saw_auth = True
        try:
            self.send_response(code)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(body)))
            for k, v in (extra or {}).items():
                self.send_header(k, v)
            self.end_headers()
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError):
            pass

    def _json_release(self, tag: str, prerelease: bool):
        base = f"http://127.0.0.1:{self.server.server_port}"
        payload = {
            "tag_name": tag,
            "draft": False,
            "prerelease": prerelease,
            "html_url": f"{base}/release-page",
            "assets": [
                {"name": f"TokyoJungle-Recomp-{tag}-Windows-x64.zip",
                 "browser_download_url": f"{base}/pkg/{ZIP_NAME}"},
                {"name": "SHA256SUMS.txt",
                 "browser_download_url": f"{base}/pkg/SHA256SUMS.txt"},
            ],
        }
        body = json.dumps(payload).encode("utf-8")
        self._send_bytes(200, body, "application/json")

    def do_GET(self):
        srv = self.server
        path = self.path
        if path == "/api/redirect":
            self._send_bytes(302, b"", extra={"Location": "/api/releases/latest"})
        elif path == "/api/releases/latest":
            self._json_release(TAG, False)
        elif path == "/api/prerelease":
            self._json_release("v10.0.0-rc.1", True)
        elif path == "/web/releases/latest":
            self._send_bytes(302, b"", extra={"Location": "/releases/tag/v9.9.9"})
        elif path == "/web/unexpected":
            self._send_bytes(302, b"", extra={"Location": "/somewhere/not-a-tag"})
        elif path == "/web/no-redirect":
            self._send_bytes(200, b'{"tag_name":"v9.9.9"}', "application/json")
        elif path == "/api/ratelimit403":
            body = b'{"message":"API rate limit exceeded for 1.2.3.4 (But here is the good news)"}'
            self._send_bytes(403, body, "application/json", {"X-RateLimit-Remaining": "0"})
        elif path == f"/releases/download/v9.9.9/{ZIP_NAME}":
            self._send_bytes(200, srv.zip_bytes)
        elif path == "/releases/download/v9.9.9/SHA256SUMS.txt":
            body = f"{srv.zip_hash}  {ZIP_NAME}\r\n".encode("ascii")
            self._send_bytes(200, body, "text/plain")
        elif path in (f"/pkg/{ZIP_NAME}", "/redir/package.zip"):
            self._send_bytes(200, srv.zip_bytes)
        elif path == "/pkg/SHA256SUMS.txt":
            body = f"{srv.zip_hash}  {ZIP_NAME}\r\n".encode("ascii")
            self._send_bytes(200, body, "text/plain")
        elif path == "/badsum/SHA256SUMS.txt":
            body = ("0" * 64 + f"  {ZIP_NAME}\n").encode("ascii")
            self._send_bytes(200, body, "text/plain")
        elif path == "/incomplete/package.zip":
            self._send_bytes(200, srv.incomplete_zip)
        elif path == "/incomplete/SHA256SUMS.txt":
            body = f"{srv.incomplete_hash}  {ZIP_NAME}\n".encode("ascii")
            self._send_bytes(200, body, "text/plain")
        elif path == "/slow/SHA256SUMS.txt":
            body = f"{srv.slow_hash}  {ZIP_NAME}\n".encode("ascii")
            self._send_bytes(200, body, "text/plain")
        elif path == "/slow/package.zip":
            self._send_bytes(200, srv.slow_zip)
        else:
            self._send_bytes(404, b"not found")


class LauncherUpdateCTest(unittest.TestCase):
    def test_c_harness_and_gui_binary_build(self):
        zig = find_zig()
        if not zig:
            self.skipTest("zig not found (set ZIG or put zig.exe on PATH)")

        zip_bytes = make_release_zip()
        incomplete_zip = make_release_zip(include_license=False)
        slow_buf = io.BytesIO()
        with zipfile.ZipFile(slow_buf, "w", zipfile.ZIP_STORED) as zf:
            zf.writestr("padding.bin", bytes(range(256)) * (6 * 1024 * 1024 // 256))
        slow_zip = slow_buf.getvalue()

        httpd = ThreadingHTTPServer(("127.0.0.1", 0), _ReleaseHandler)
        httpd.daemon_threads = True
        httpd.zip_bytes = zip_bytes
        httpd.zip_hash = hashlib.sha256(zip_bytes).hexdigest()
        httpd.incomplete_zip = incomplete_zip
        httpd.incomplete_hash = hashlib.sha256(incomplete_zip).hexdigest()
        httpd.slow_zip = slow_zip
        httpd.slow_hash = hashlib.sha256(slow_zip).hexdigest()
        t = threading.Thread(target=httpd.serve_forever, kwargs={"poll_interval": 0.05}, daemon=True)
        t.start()

        try:
            with __import__("tempfile").TemporaryDirectory() as tmp:
                tmp_p = Path(tmp)
                harness = tmp_p / "launcher_update_test.exe"
                cmd = [
                    zig, "cc", "-target", "x86_64-windows-gnu", "-O1",
                    str(ROOT / "tests" / "test_launcher_update.c"),
                    "-o", str(harness),
                    "-luser32", "-lgdi32", "-lcomctl32", "-ldwmapi", "-lshell32",
                    "-lole32", "-lwindowscodecs", "-luuid", "-lwinhttp", "-lbcrypt",
                ]
                env = dict(os.environ)
                env["ZIG_GLOBAL_CACHE_DIR"] = os.environ.get(
                    "ZIG_GLOBAL_CACHE_DIR", str(ROOT / ".build" / "test-zig-cache"))
                env["ZIG_LOCAL_CACHE_DIR"] = os.environ.get(
                    "ZIG_LOCAL_CACHE_DIR", str(ROOT / ".build" / "test-zig-local-cache"))
                c = subprocess.run(cmd, env=env, capture_output=True, text=True, timeout=300)
                self.assertEqual(c.returncode, 0, c.stdout + c.stderr)

                base_url = f"http://127.0.0.1:{httpd.server_port}"
                env_run = dict(env)
                env_run["TJ_UPDATE_ALLOW_LOCAL_HTTP"] = "1"
                env_run["TJ_UPDATE_TEST_BASE_URL"] = base_url
                env_run["GH_TOKEN"] = "ghp_testSecretToken_1234567890abcdefXYZ"
                env_run.pop("RECOMPLAUNCHER", None)
                env_run.pop("RECOMPLAUNCHER_MODE", None)
                env_run.pop("RECOMPLAUNCHER_DATA", None)
                r = subprocess.run([str(harness), str(tmp_p / "work")], env=env_run,
                                   capture_output=True, text=True, errors="replace", timeout=120)
                self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
                self.assertIn("OK all launcher update tests passed", r.stdout)
                self.assertFalse(getattr(httpd, "saw_auth", False),
                                 "Bearer token must never be sent to loopback/local HTTP server")

                # Also build the real Windows GUI executable exactly like make_release.ps1
                # (-municode, windows subsystem, TJ_COMMIT + TJ_VERSION, icon .rc).
                gui_exe = tmp_p / "TokyoJungle.exe"
                gui_cmd = [
                    zig, "cc", "-target", "x86_64-windows-gnu", "-O1", "-municode",
                    "-Wl,--subsystem,windows", "-DTJ_COMMIT=0123456789abcdef0123456789abcdef01234567",
                    "-DTJ_VERSION=v1.2.3",
                    str(ROOT / "tools" / "launcher" / "launcher.c"),
                    str(ROOT / "tools" / "launcher" / "launcher.rc"),
                    "-luser32", "-lgdi32", "-lcomctl32", "-ldwmapi", "-lshell32",
                    "-lole32", "-lwindowscodecs", "-luuid", "-lwinhttp", "-lbcrypt",
                    "-o", str(gui_exe),
                ]
                g = subprocess.run(gui_cmd, env=env, capture_output=True, text=True, timeout=300)
                self.assertEqual(g.returncode, 0, g.stdout + g.stderr)
                self.assertTrue(gui_exe.is_file())
                self.assertIn(b"v1.2.3", gui_exe.read_bytes())
        finally:
            httpd.shutdown()
            httpd.server_close()
            t.join(timeout=5)


if __name__ == "__main__":
    unittest.main()
