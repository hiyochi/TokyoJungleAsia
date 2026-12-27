"""Regression test: build.log must stay readable by Notepad / editors while the build runs.

Root cause: `... | Add-Content $Log` holds build.log with a lock that refuses readers for
the whole pipeline (the full 15-30 min cmake build), causing Notepad's
"file is being used by another process" (Win32 ERROR_SHARING_VIOLATION = 32).

Runs on Windows PowerShell; uses PowerShell's AST parser to load the ACTUAL logging
functions from scripts/tj_build_all.ps1 rather than re-declaring copies in the test.
"""
import ctypes
import os
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
IS_WINDOWS = sys.platform.startswith("win")

GENERIC_READ = 0x80000000
OPEN_EXISTING = 3
FILE_ATTRIBUTE_NORMAL = 0x80
FILE_SHARE_READ_WRITE = 0x3
ERROR_SHARING_VIOLATION = 32


class BuildLogSourceTest(unittest.TestCase):
    def test_no_piped_add_content_for_log(self):
        ps1 = (ROOT / "scripts" / "tj_build_all.ps1").read_text(encoding="utf-8")
        self.assertNotIn("| Add-Content", ps1)
        self.assertIn("function Write-LogLine(", ps1)
        self.assertIn("function Add-LogStream", ps1)
        self.assertIn("[IO.FileShare]::ReadWrite", ps1)
        self.assertIn("$sw.AutoFlush = $true", ps1)

        c = (ROOT / "tools" / "launcher" / "launcher.c").read_text(encoding="utf-8")
        self.assertNotIn('ForEach-Object { \\"$_\\" } | Add-Content', c)
        self.assertIn("[IO.FileShare]::ReadWrite", c)
        # Built-in live log view replaces external Notepad for Build log.
        self.assertIn("case ID_BUILDLOG:   log_view_enter(hwnd, 0); return 0;", c)
        self.assertIn('L"RICHEDIT50W"', c)
        self.assertIn("FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE", c)


@unittest.skipUnless(IS_WINDOWS, "Windows file sharing semantics test")
class BuildLogLiveSharingTest(unittest.TestCase):
    def test_build_log_readable_and_live_during_pipeline(self):
        powershell = shutil.which("powershell.exe") or shutil.which("powershell")
        if not powershell:
            self.skipTest("powershell.exe not found")

        ps1 = (ROOT / "scripts" / "tj_build_all.ps1").read_text(encoding="utf-8")
        with tempfile.TemporaryDirectory() as td:
            td_p = Path(td)
            log = td_p / "build.log"
            log.write_text("Tokyo Jungle build test\n", encoding="ascii")
            slow_py = td_p / "slow_child.py"
            slow_py.write_text(
                "import time\n"
                "for i in range(1, 31):\n"
                "    print('build line', i, flush=True)\n"
                "    time.sleep(0.12)\n",
                encoding="utf-8",
            )
            runner = td_p / "run_logging.ps1"
            escaped_log = str(log).replace("'", "''")
            py_exe = str(Path(sys.executable).resolve()).replace("'", "''")
            escaped_py = str(slow_py).replace("'", "''")
            # Extract the real functions via AST so we execute the shipped code verbatim.
            runner.write_text(
                "$ErrorActionPreference = 'Continue'\n"  # matches tj_build_all.ps1
                "[Console]::OutputEncoding = [Text.Encoding]::UTF8\n"
                "$env:PYTHONUTF8 = '1'\n"
                f"$ast = [System.Management.Automation.Language.Parser]::ParseFile('{str(ROOT / 'scripts' / 'tj_build_all.ps1').replace(chr(39), chr(39)*2)}', [ref]$null, [ref]$null)\n"
                "$wanted = @('Write-LogLine', 'Add-LogStream', 'Say-Progress', 'Say', 'Fail', 'Run')\n"
                "$code = ''\n"
                "foreach ($fn in $ast.FindAll({ param($n) $n -is [System.Management.Automation.Language.FunctionDefinitionAst] }, $true)) {\n"
                "    if ($wanted -contains $fn.Name) { $code += $fn.Extent.Text + \"`n\" }\n"
                "}\n"
                "Invoke-Expression $code\n"
                f"$Log = '{escaped_log}'\n"
                "$Progress = $false\n"
                "$script:At = 0.0\n"
                "Write-LogLine '==> start'\n"
                f"$py = '{py_exe}'; $pyScript = '{escaped_py}'\n"
                "Run 'slow command' { & $py -u $pyScript }\n"
                "Write-LogLine '==> done'\n",
                encoding="utf-8",
            )

            proc = subprocess.Popen(
                [powershell, "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(runner)],
                stdout=subprocess.PIPE, stderr=subprocess.PIPE, encoding="utf-8", errors="replace",
            )
            k32 = ctypes.windll.kernel32
            fails = []
            live_partial_ok = False
            saw_build_line_15_while_running = False
            t0 = time.time()
            while time.time() - t0 < 30 and proc.poll() is None:
                h = k32.CreateFileW(str(log), GENERIC_READ, FILE_SHARE_READ_WRITE, None,
                                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, None)
                if h in (0, -1, 0xFFFFFFFFFFFFFFFF):
                    err = k32.GetLastError()
                    if err == ERROR_SHARING_VIOLATION:
                        fails.append(round(time.time() - t0, 2))
                else:
                    buf = ctypes.create_string_buffer(65536)
                    n = ctypes.c_ulong(0)
                    k32.ReadFile(h, buf, 65536, ctypes.byref(n), None)
                    k32.CloseHandle(h)
                    content = buf.raw[:n.value].decode("utf-8", errors="replace")
                    if "build line 5" in content:
                        live_partial_ok = True
                    if "build line 15" in content:
                        saw_build_line_15_while_running = True
                time.sleep(0.05)

            out, err = proc.communicate(timeout=15)
            self.assertEqual(proc.returncode, 0, out + "\n" + err)
            self.assertEqual(fails, [], f"build.log hit ERROR_SHARING_VIOLATION at times: {fails[:10]}")
            self.assertTrue(live_partial_ok, "expected live flushed log lines while pipeline still running")
            self.assertTrue(saw_build_line_15_while_running, "expected log to flush continuously, not just at end")

            final = log.read_text(encoding="utf-8", errors="replace")
            self.assertIn("==> start", final)
            self.assertIn("build line 30", final)
            self.assertIn("==> done", final)


if __name__ == "__main__":
    unittest.main()
