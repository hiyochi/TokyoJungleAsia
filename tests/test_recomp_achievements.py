#!/usr/bin/env python3
"""Tests for Recomp Achievements PS3 native trophy integration.

1. TRP parser unit test (src/tj_trp.h) against real TROPHY.TRP (when game data is present)
   and malformed synthetic inputs.
2. Bridge integration test: compiles the production src/tj_achievements.cpp together with
   the vendored Recomp Achievements SDK sources, stubs only the ps3recomp HLE originals and
   ps3_hle_register_ctx, and talks over a real Windows named pipe server (as RecompLauncher).
3. Hosted list JSON structure checks (source=native, console=ps3, points 5/10/25, win, bonus).
"""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from ctypes import wintypes, byref, create_string_buffer, windll
import ctypes
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SDK = ROOT / "third_party" / "recomp-achievements" / "sdk"
RECOMP = ROOT / ".build" / "ps3recomp_clean"
if not (RECOMP / "include" / "ps3emu" / "ps3types.h").is_file():
    for env_name in ("PS3RECOMP_DIR", "PS3RECOMP_SRC"):
        env_ps3 = os.environ.get(env_name)
        if env_ps3 and (Path(env_ps3) / "include" / "ps3emu" / "ps3types.h").is_file():
            RECOMP = Path(env_ps3)
            break


def find_zig() -> Path | None:
    env_zig = os.environ.get("ZIG")
    if env_zig and Path(env_zig).is_file():
        return Path(env_zig)
    local = sorted(ROOT.glob(".build/zig_dl/zig-*/zig.exe"))
    if local:
        return local[-1]
    on_path = shutil.which("zig")
    return Path(on_path) if on_path else None


HARNESS_CPP = r"""
#include "tj_trp.h"
#include "tj_achievements.h"
#include "ps3emu/ps3types.h"
#include "ps3emu/error_codes.h"
#include "ppu_context.h"
#include <rl_achievements.h>

#include <thread>
#include <atomic>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

extern "C" uint8_t* vm_base = nullptr;
static uint8_t* s_vm_alloc = nullptr;

/* Stubs for ps3recomp HLE originals and registry (link bridge + real rl_achievements SDK). */
static void (*s_unlock_hook)(ppu_context*) = nullptr;
static void (*s_reg_hook)(ppu_context*) = nullptr;
static void (*s_create_hook)(ppu_context*) = nullptr;
static void (*s_gameinfo_hook)(ppu_context*) = nullptr;
static void (*s_info_hook)(ppu_context*) = nullptr;
static void (*s_state_hook)(ppu_context*) = nullptr;
static void (*s_prog_hook)(ppu_context*) = nullptr;
static int g_orig_unlock_calls = 0;
static int g_unexpected_ptr_arg = 0;
static uint32_t g_expected_plat_ea = 0x11223344u;

extern "C" void ps3_hle_register_ctx(uint32_t nid, const char*, void (*fn)(ppu_context*)) {
    if (nid == 0x8CEEDD21u) s_unlock_hook = fn;
    else if (nid == 0x1197B52Cu) s_reg_hook = fn;
    else if (nid == 0xE3BF9A28u) s_create_hook = fn;
    else if (nid == 0x49D18217u) s_gameinfo_hook = fn;
    else if (nid == 0xFCE6D30Au) s_info_hook = fn;
    else if (nid == 0xB3AC3478u) s_state_hook = fn;
    else if (nid == 0x079F0E87u) s_prog_hook = fn;
}

static uint32_t rd_be32(const uint8_t* p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}
static uint64_t rd_be64(const uint8_t* p) {
    return (uint64_t(rd_be32(p)) << 32) | rd_be32(p + 4);
}

extern "C" s32 sceNpTrophyUnlockTrophy(s32 context, s32 handle, s32 trophyId, s32* platinumId) {
    g_orig_unlock_calls++;
    if (trophyId == 12 && g_expected_plat_ea && (uintptr_t)platinumId != (uintptr_t)g_expected_plat_ea)
        g_unexpected_ptr_arg = 1;
    (void)context; (void)handle;
    if (trophyId == 77) return 0x8055160A;   /* ALREADY_UNLOCKED */
    return CELL_OK;
}
extern "C" s32 sceNpTrophyRegisterContext(s32 context, s32 handle, u32 statusCb, u32 arg, u64 options) {
    (void)context; (void)handle; (void)statusCb; (void)arg; (void)options;
    return CELL_OK;
}
extern "C" s32 sceNpTrophyCreateContext(s32* context, const void* commId, const void* commSign, u64 options) {
    (void)commId; (void)commSign; (void)options;
    /* Mimic ps3recomp GUEST_PTR: pointer value holds guest EA, writes BE32 handle 0. */
    uint8_t* p = vm_base + (uint32_t)(uintptr_t)context;
    p[0] = 0; p[1] = 0; p[2] = 0; p[3] = 0;
    return CELL_OK;
}
extern "C" s32 sceNpTrophyGetTrophyInfo(s32, s32, s32, void*, void*) { return CELL_OK; }

static int test_trp_parser(const char* trp_path) {
    std::vector<uint8_t> data;
    if (trp_path && *trp_path) {
        FILE* f = fopen(trp_path, "rb");
        if (!f) { printf("cannot open TRP\n"); return 1; }
        fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
        data.resize((size_t)sz);
        size_t got = fread(data.data(), 1, data.size(), f); fclose(f);
        if (got != data.size()) return 2;

        std::vector<tj_trp::Trophy> list;
        if (!tj_trp::load_trophies(data.data(), data.size(), 10, list)) { printf("zh load failed\n"); return 3; }
        if (list.size() != 13) { printf("expected 13 trophies, got %zu\n", list.size()); return 4; }
        if (list[0].id != 0 || list[0].grade != 'G' || list[0].name != "叢林之王") {
            printf("trophy 0 wrong: grade=%c name=%s\n", list[0].grade, list[0].name.c_str()); return 5;
        }
        if (list[1].grade != 'S' || list[3].grade != 'S' || list[4].grade != 'B' || list[12].grade != 'B') {
            return 6;
        }
        if (list[10].name != "全球首次亮相") { printf("t10 zh name: %s\n", list[10].name.c_str()); return 7; }

        std::vector<tj_trp::Trophy> en;
        tj_trp::load_trophies(data.data(), data.size(), 1, en);
        if (en[0].name != "King of the Jungle" || en[10].name != "World Debut") return 8;
        if (en[10].detail != "Enter the online rankings.") return 9;
        if (en[5].detail.find('\n') != std::string::npos || en[5].detail.empty()) return 10;  /* &#x0a; normalized */

        std::vector<tj_trp::Trophy> ko;
        tj_trp::load_trophies(data.data(), data.size(), 9, ko);
        if (ko[0].name != "정글 킹") return 11;
    }

    /* Malformed / truncated / entity decode checks. */
    if (tj_trp::load_trophies(nullptr, 0, 1, *(new std::vector<tj_trp::Trophy>()))) return 12;
    uint8_t bad[64] = {0}; bad[0] = 0xDC; bad[1] = 0xA2;
    if (tj_trp::load_trophies(bad, sizeof bad, 1, *(new std::vector<tj_trp::Trophy>()))) return 13;
    if (tj_trp::decode_text("A &amp; B&#x0a;C &lt;tag&gt;") != "A & B C <tag>") {
        printf("entity decode: %s\n", tj_trp::decode_text("A &amp; B&#x0a;C &lt;tag&gt;").c_str());
        return 14;
    }
    if (tj_trp::gamerscore_for_grade('B') != 5 || tj_trp::gamerscore_for_grade('S') != 15 ||
        tj_trp::gamerscore_for_grade('G') != 40 || tj_trp::gamerscore_for_grade('P') != 0) return 15;
    printf("TRP parser unit tests OK\n");
    return 0;
}

int main(int argc, char** argv) {
    if (argc < 2) return 90;
    const std::string mode = argv[1];
    if (mode == "trp") return test_trp_parser(argc > 2 ? argv[2] : "");

    if (mode == "standalone") {
        _putenv("RL_SESSION="); _putenv("RL_ACH_TEST="); _putenv("TJ_ACH_TEST_UNLOCK=0,9");
        tj_achievements_register_hle();
        tj_achievements_init();
        if (!s_unlock_hook || !s_reg_hook) { printf("hooks not registered\n"); return 1; }
        ppu_context ctx{};
        ctx.gpr[3] = 0; ctx.gpr[4] = 1; ctx.gpr[5] = 12; ctx.gpr[6] = g_expected_plat_ea;
        s_unlock_hook(&ctx);
        if ((int32_t)ctx.gpr[3] != CELL_OK || g_orig_unlock_calls != 1 || g_unexpected_ptr_arg) return 2;
        if (rl_ach_connected()) return 3;
        tj_achievements_shutdown();
        printf("standalone no-op bridge test OK\n");
        return 0;
    }

    if (mode == "query_hle") {
        s_vm_alloc = (uint8_t*)calloc(1, 8 * 1024 * 1024);
        vm_base = s_vm_alloc;
        const char* game_root = argc > 2 ? argv[2] : "";
        const char* tdir = argc > 3 ? argv[3] : "";
        _putenv_s("PS3_VFS_ROOT", game_root);
        _putenv_s("TJ_TROPHY_DIR", tdir);
        _putenv_s("TJ_SYSTEM_LANGUAGE", "10");
        _putenv_s("RL_SESSION", "");
        _putenv_s("RL_ACH_TEST", "");

        tj_achievements_register_hle();
        tj_achievements_init();
        if (!s_create_hook || !s_reg_hook || !s_unlock_hook || !s_gameinfo_hook ||
            !s_info_hook || !s_state_hook || !s_prog_hook) {
            printf("missing registered hooks\n"); return 1;
        }

        memcpy(s_vm_alloc + 0x1000, "NPWR01344", 10);
        ppu_context c{};
        c.gpr[3] = 0x2000; c.gpr[4] = 0x1000;
        s_create_hook(&c);
        if ((int32_t)c.gpr[3] != CELL_OK || rd_be32(s_vm_alloc + 0x2000) != 0) return 2;

        ppu_context r{};
        r.gpr[3] = 0; r.gpr[4] = 0;
        s_reg_hook(&r);
        if ((int32_t)r.gpr[3] != CELL_OK) return 3;

        /* 1. GameInfo before any unlock in this test (pre-seeded JSON has trophy 4 = Bronze). */
        memset(s_vm_alloc + 0x10000, 0xAA, 0x3000);
        ppu_context gi{};
        gi.gpr[3] = 0; gi.gpr[5] = 0x10000; gi.gpr[6] = 0x20000;
        s_gameinfo_hook(&gi);
        if ((int32_t)gi.gpr[3] != CELL_OK) return 4;
        uint8_t* gd = s_vm_alloc + 0x10000;
        if (rd_be32(gd) != 13 || rd_be32(gd + 4) != 0 || rd_be32(gd + 8) != 1 ||
            rd_be32(gd + 12) != 3 || rd_be32(gd + 16) != 9) {
            printf("game counts wrong: %u %u %u %u %u\n", rd_be32(gd), rd_be32(gd+4), rd_be32(gd+8), rd_be32(gd+12), rd_be32(gd+16));
            return 5;
        }
        if (strcmp((const char*)(gd + 20), "TOKYO JUNGLE") != 0) { printf("title: %s\n", gd + 20); return 6; }
        uint8_t* gdata = s_vm_alloc + 0x20000;
        if (rd_be32(gdata) != 1 || rd_be32(gdata + 8) != 0 || rd_be32(gdata + 16) != 1) {
            printf("unlocked counts wrong\n"); return 7;
        }

        /* 2. TrophyInfo for id 0 (Gold): locked data first, guard byte past 1164 bytes intact. */
        memset(s_vm_alloc + 0x30000, 0xAA, 0x1200);
        ppu_context ti{};
        ti.gpr[3] = 0; ti.gpr[5] = 0; ti.gpr[6] = 0x30000; ti.gpr[7] = 0x31000;
        s_info_hook(&ti);
        if ((int32_t)ti.gpr[3] != CELL_OK) return 8;
        uint8_t* td = s_vm_alloc + 0x30000;
        if (rd_be32(td) != 0 || rd_be32(td + 4) != 2) { printf("trophy0 id/grade BE wrong\n"); return 9; }
        if (strcmp((const char*)(td + 8), "叢林之王") != 0) { printf("trophy0 name: %s\n", td + 8); return 10; }
        if (td[1160] != 0 || td[1164] != 0xAA || td[1165] != 0xAA) { printf("guard byte overwritten!\n"); return 11; }
        uint8_t* tdat = s_vm_alloc + 0x31000;
        if (tdat[12] != 0 || rd_be64(tdat) != 0 || rd_be32(tdat + 8) != 0) return 12;

        /* 3. Live unlock of trophy 0 via hook -> query shows unlocked and non-zero BE timestamp. */
        ppu_context u0{};
        u0.gpr[3] = 0; u0.gpr[5] = 0;
        s_unlock_hook(&u0);
        s_info_hook(&ti);
        if (tdat[12] != 1 || rd_be64(tdat) == 0) { printf("trophy0 data after unlock wrong\n"); return 13; }

        /* 4. UnlockState flags (bits 4 and 0 in BE32 word 0, word 1 == 0, count 13). */
        ppu_context us{};
        us.gpr[3] = 0; us.gpr[5] = 0x40000; us.gpr[6] = 0x41000;
        s_state_hook(&us);
        if ((int32_t)us.gpr[3] != CELL_OK) return 14;
        if (rd_be32(s_vm_alloc + 0x40000) != ((1u << 4) | 1u) || rd_be32(s_vm_alloc + 0x40004) != 0 ||
            rd_be32(s_vm_alloc + 0x41000) != 13) { printf("flag bits/count wrong\n"); return 15; }

        /* 5. Progress = 2 * 100 / 13 = 15. */
        ppu_context pg{};
        pg.gpr[3] = 0; pg.gpr[5] = 0x42000;
        s_prog_hook(&pg);
        if (rd_be32(s_vm_alloc + 0x42000) != 15) { printf("progress pct wrong: %u\n", rd_be32(s_vm_alloc + 0x42000)); return 16; }

        /* 6. Error paths never dereference null/out-of-range guest pointers. */
        ppu_context bad{};
        bad.gpr[3] = 99; bad.gpr[5] = 0x30000;
        s_prog_hook(&bad);
        if ((uint32_t)bad.gpr[3] != 0x80551607u) return 17;
        ppu_context bad_id{};
        bad_id.gpr[3] = 0; bad_id.gpr[5] = 500; bad_id.gpr[6] = 0x30000;
        s_info_hook(&bad_id);
        if ((uint32_t)bad_id.gpr[3] != 0x80551603u) return 18;
        ppu_context nullp{};
        nullp.gpr[3] = 0; nullp.gpr[5] = 0;
        s_prog_hook(&nullp);
        if ((uint32_t)nullp.gpr[3] != 0x80551603u) return 19;

        tj_achievements_shutdown();
        free(s_vm_alloc); vm_base = nullptr;
        printf("trophy query HLE ABI tests OK\n");
        return 0;
    }

    if (mode == "session") {
        /* TJ_TROPHY_DIR has trophy 9 already unlocked from a previous session. */
        tj_achievements_register_hle();
        tj_achievements_init();
        if (!s_unlock_hook || !s_reg_hook) return 1;

        /* 1. Registration hook -> triggers earlier report of saved trophy 9. */
        ppu_context rc_ctx{};
        rc_ctx.gpr[3] = 0; rc_ctx.gpr[4] = 0; rc_ctx.gpr[5] = 0x34DFF8; rc_ctx.gpr[6] = 0; rc_ctx.gpr[7] = 0;
        s_reg_hook(&rc_ctx);
        if ((int32_t)rc_ctx.gpr[3] != CELL_OK) return 2;

        /* Let worker thread send queued hello/native_list/earlier. */
        std::this_thread::sleep_for(std::chrono::milliseconds(600));

        /* Rich Presence scene updates and event leaderboard score are queued
         * from the game thread and serialized by the achievements worker. */
        tj_achievements_scene(30);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        tj_achievements_record_score(7, 1234567890);
        tj_achievements_scene(300);

        /* Cheat session -> Casual bridge: repeated calls emit only one "casual" message. */
        tj_achievements_cheat_casual();
        tj_achievements_cheat_casual();

        /* 2. Live unlock of trophy 12 -> native id 12 (live, no earlier). */
        ppu_context u1{};
        u1.gpr[3] = 0; u1.gpr[4] = 1; u1.gpr[5] = 12; u1.gpr[6] = g_expected_plat_ea;
        s_unlock_hook(&u1);
        if ((int32_t)u1.gpr[3] != CELL_OK) return 3;

        /* 3. Live unlock of trophy 0 (id 0 is GOLD here, must NOT be treated as platinum!). */
        ppu_context u0{};
        u0.gpr[3] = 0; u0.gpr[4] = 1; u0.gpr[5] = 0; u0.gpr[6] = 0;
        s_unlock_hook(&u0);
        if ((int32_t)u0.gpr[3] != CELL_OK) return 4;

        /* 4. Already-unlocked result from runtime -> must NOT send a duplicate event. */
        ppu_context dup{};
        dup.gpr[3] = 0; dup.gpr[4] = 1; dup.gpr[5] = 77; dup.gpr[6] = 0;
        s_unlock_hook(&dup);

        std::this_thread::sleep_for(std::chrono::milliseconds(600));
        tj_achievements_shutdown();
        if (g_unexpected_ptr_arg || g_orig_unlock_calls != 3) {
            printf("orig calls=%d unexpected_ptr=%d\n", g_orig_unlock_calls, g_unexpected_ptr_arg);
            return 5;
        }
        printf("session bridge hooks done\n");
        return 0;
    }
    return 91;
}
"""


class PipeServer:
    """Minimal Windows named pipe server speaking Recomp Achievements line protocol."""

    def __init__(self, name: str):
        self.path = "\\\\.\\pipe\\" + name
        self.messages: list[dict] = []
        self.lines: list[str] = []
        self.error: str | None = None
        self._stop = False
        self._thread = threading.Thread(target=self._run, daemon=True)
        self._ready = threading.Event()

    def start(self):
        self._thread.start()
        assert self._ready.wait(timeout=5), "named pipe server did not become ready"

    def _run(self):
        k32 = windll.kernel32
        k32.CreateNamedPipeW.restype = wintypes.HANDLE
        k32.CreateNamedPipeW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD,
                                        wintypes.DWORD, wintypes.DWORD, wintypes.DWORD,
                                        wintypes.DWORD, ctypes.c_void_p]
        k32.ReadFile.argtypes = [wintypes.HANDLE, ctypes.c_void_p, wintypes.DWORD,
                                ctypes.POINTER(wintypes.DWORD), ctypes.c_void_p]
        k32.ConnectNamedPipe.argtypes = [wintypes.HANDLE, ctypes.c_void_p]
        k32.DisconnectNamedPipe.argtypes = [wintypes.HANDLE]
        k32.CloseHandle.argtypes = [wintypes.HANDLE]
        # CreateNamedPipeW pipe mode: PIPE_TYPE_BYTE(0) | PIPE_READMODE_BYTE(0) | PIPE_WAIT(0)
        h = k32.CreateNamedPipeW(self.path, 3, 0, 1, 65536, 65536, 0, None)
        if not h or h == wintypes.HANDLE(-1).value:
            self.error = f"CreateNamedPipeW failed ({k32.GetLastError()})"
            self._ready.set()
            return
        self._ready.set()
        try:
            connected = k32.ConnectNamedPipe(h, None)
            if not connected and k32.GetLastError() != 535:  # ERROR_PIPE_CONNECTED
                self.error = f"ConnectNamedPipe failed ({k32.GetLastError()})"
                return
            buf = create_string_buffer(1)
            stream = bytearray()
            while not self._stop:
                read = wintypes.DWORD(0)
                ok = k32.ReadFile(h, buf, 1, byref(read), None)
                if not ok or read.value == 0:
                    break
                stream.extend(buf.raw[:read.value])
                while b"\n" in stream:
                    idx = stream.index(b"\n")
                    line = bytes(stream[:idx]).decode("utf-8").strip()
                    del stream[:idx + 1]
                    if line:
                        self.lines.append(line)
                        self.messages.append(json.loads(line))
        except Exception as e:
            self.error = repr(e)
        finally:
            k32.DisconnectNamedPipe(h)
            k32.CloseHandle(h)

    def close(self):
        self._stop = True
        try:
            k32 = windll.kernel32
            k32.CreateFileW.restype = wintypes.HANDLE
            k32.CreateFileW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD,
                                       ctypes.c_void_p, wintypes.DWORD, wintypes.DWORD, wintypes.HANDLE]
            k32.CloseHandle.argtypes = [wintypes.HANDLE]
            ch = k32.CreateFileW(self.path, 0xC0000000, 0, None, 3, 0, None)
            if ch and ch != wintypes.HANDLE(-1).value:
                k32.CloseHandle(ch)
        except Exception:
            pass
        self._thread.join(timeout=5)


class RecompAchievementsTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if sys.platform != "win32":
            raise unittest.SkipTest("Windows named pipe test")
        cls.zig = find_zig()
        if not cls.zig:
            raise unittest.SkipTest("zig compiler not found")
        cls.tmp_root = Path(tempfile.mkdtemp(prefix="tj_ra_test_"))
        cls.exe = cls.tmp_root / "ra_bridge_test.exe"
        env = dict(os.environ)
        env["ZIG_GLOBAL_CACHE_DIR"] = os.environ.get(
            "ZIG_GLOBAL_CACHE_DIR", str(ROOT / ".build" / "zig-cache-ra-test"))
        env["ZIG_LOCAL_CACHE_DIR"] = os.environ.get(
            "ZIG_LOCAL_CACHE_DIR", str(ROOT / ".build" / "zig-local-cache-ra-test"))
        cls._build_harness(env)

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp_root, ignore_errors=True)

    @classmethod
    def _build_harness(cls, env):
        tdp = cls.tmp_root
        obj_dir = ROOT / ".build" / "ra-test-obj"
        obj_dir.mkdir(parents=True, exist_ok=True)
        cpp_path = tdp / "harness.cpp"
        cpp_path.write_text(HARNESS_CPP, encoding="utf-8")

        cc = str(cls.zig)
        env_base = dict(env)
        c_flags = [
            cc, "cc", "-target", "x86_64-windows-gnu", "-O1", "-DRC_DISABLE_LUA", "-fms-extensions",
            f"-I{SDK / 'include'}", f"-I{SDK / 'third_party/cjson'}",
            f"-I{SDK / 'third_party/rcheevos/include'}", f"-I{SDK / 'third_party/rcheevos/src'}",
            f"-I{SDK / 'third_party/rcheevos/src/runtime'}", f"-I{SDK / 'third_party/rcheevos/src/util'}",
        ]
        c_srcs = [
            SDK / "src" / "rl_achievements.c", SDK / "src" / "rl_ra.c", SDK / "src" / "rl_ra_http.c",
            SDK / "third_party" / "cjson" / "cJSON.c",
        ] + sorted((SDK / "third_party" / "rcheevos/src/runtime").glob("*.c")) \
          + sorted((SDK / "third_party" / "rcheevos/src/util").glob("*.c"))

        from concurrent.futures import ThreadPoolExecutor

        def compile_one(src: Path) -> str:
            obj = obj_dir / (src.stem + ".o")
            if not obj.is_file() or obj.stat().st_mtime < src.stat().st_mtime:
                r = subprocess.run(c_flags + ["-c", str(src), "-o", str(obj)], env=env_base,
                                   capture_output=True, text=True, timeout=180)
                if r.returncode != 0:
                    raise AssertionError(f"C compile failed for {src}:\n{r.stderr}")
            return str(obj)

        with ThreadPoolExecutor(max_workers=8) as pool:
            objs = list(pool.map(compile_one, c_srcs))

        r = subprocess.run([
            cc, "c++", "-target", "x86_64-windows-gnu", "-O1", "-std=c++20", "-fms-extensions",
            f"-I{ROOT / 'src'}", f"-I{SDK / 'include'}",
            f"-I{RECOMP / 'include'}", f"-I{RECOMP / 'runtime/ppu'}",
            str(cpp_path), str(ROOT / "src" / "tj_achievements.cpp"),
            *objs, "-o", str(cls.exe), "-lws2_32",
        ], env=env_base, capture_output=True, text=True, timeout=180)
        if r.returncode != 0:
            raise AssertionError(f"C++ bridge test link failed:\n{r.stderr}")

    def test_01_trp_parser_real_and_malformed(self):
        trp = ROOT / "gamedata" / "NPHA80203" / "TROPDIR" / "NPWR01344_00" / "TROPHY.TRP"
        cmd = [str(self.exe), "trp"]
        if trp.is_file():
            cmd.append(str(trp))
        p = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        self.assertIn("TRP parser unit tests OK", p.stdout)

    def test_02_hosted_list_json_structure(self):
        lp = ROOT / "tools" / "achievements" / "ps3-native-list.json"
        obj = json.loads(lp.read_text(encoding="utf-8"))
        self.assertEqual(obj["format"], 1)
        self.assertEqual(obj["source"], "native")
        self.assertEqual(obj["console"], "ps3")
        self.assertNotIn("versions", obj)  # never version-paused
        self.assertIsInstance(obj["game"], str) and obj["game"]
        ach = obj["achievements"]
        self.assertEqual(len(ach), 13)
        ids = [a["id"] for a in ach]
        self.assertEqual(ids, list(range(13)))   # id 0 is Gold here (not platinum)
        for a in ach:
            self.assertIn(a["points"], (5, 10, 25, 50))
            self.assertTrue(a["title"])
            self.assertTrue(a["description"])
        wins = [a["id"] for a in ach if a.get("type") == "win"]
        self.assertEqual(wins, [1])
        bonus = [a["id"] for a in ach if a.get("bonus")]
        self.assertEqual(bonus, [10])   # online-only trophy excluded from Mastered

        # Regeneration must match committed file byte-for-byte when local TRP exists.
        trp = ROOT / "gamedata" / "NPHA80203" / "TROPDIR" / "NPWR01344_00" / "TROPHY.TRP"
        if trp.is_file():
            sys.path.insert(0, str(ROOT / "scripts"))
            import importlib
            mod = importlib.import_module("gen_achievement_list")
            rebuilt = mod.build_list(trp.read_bytes(), obj["game"])
            self.assertEqual(rebuilt, obj)

    def test_02b_hosted_upload_list_mapping(self):
        """Hosted upload JSON keeps existing list ids and maps PS3 trophy 0 via native."""
        obj = json.loads((ROOT / "tools" / "achievements" / "ps3-hosted-list.json").read_text(encoding="utf-8"))
        self.assertEqual(obj["game"], "tokyojungleasia")
        self.assertEqual(obj["source"], "native")
        self.assertEqual(obj["console"], "ps3")
        ach = obj["achievements"]
        self.assertEqual(len(ach), 13)
        ids = [a["id"] for a in ach]
        self.assertEqual(ids, list(range(1, 14)))  # all positive; 0 omitted per platform rule
        # Every existing online list id (1-9, 11, 12) keeps native == id (no player progress moved).
        for lid in list(range(1, 10)) + [11, 12]:
            e = next(a for a in ach if a["id"] == lid)
            self.assertEqual(e["native"], lid)
        b10 = next(a for a in ach if a["id"] == 10)
        self.assertEqual(b10["native"], 10)
        self.assertTrue(b10.get("bonus"))
        gold = next(a for a in ach if a["id"] == 13)
        self.assertEqual(gold["native"], 0)
        self.assertEqual(gold["points"], 25)
        self.assertEqual(gold["title"], "King of the Jungle")
        self.assertEqual([a["id"] for a in ach if a.get("type") == "win"], [1])
        self.assertEqual([a["id"] for a in ach if a.get("bonus")], [10])
        self.assertEqual(sum(a["points"] for a in ach if not a.get("bonus")), 95)

        # Same mapping rule as RecompLauncher ach.rs: native message nid -> list entry id.
        for nid in range(13):
            mapped = next((a["id"] for a in ach if a.get("native") == nid), nid)
            self.assertIn(mapped, ids)
            self.assertEqual(mapped, 13 if nid == 0 else nid)

        # Rebuild from ps3-native-list.json (no TRP needed; keeps scripts/ out of engine fingerprint).
        native = json.loads((ROOT / "tools" / "achievements" / "ps3-native-list.json").read_text(encoding="utf-8"))
        src = native["achievements"]
        next_list_id = max(a["id"] for a in src) + 1
        expected = []
        for a in src:
            tid = a["id"]
            e = {"id": next_list_id if tid == 0 else tid, "native": tid,
                 "title": a["title"], "description": a["description"], "points": a["points"]}
            if "type" in a:
                e["type"] = a["type"]
            if a.get("bonus"):
                e["bonus"] = True
            expected.append(e)
        expected.sort(key=lambda e: e["id"])
        rebuilt = {"format": 1, "game": native["game"], "source": "native", "console": "ps3",
                   "achievements": expected}
        self.assertEqual(rebuilt, obj)

    def test_03_standalone_mode_inactive(self):
        p = subprocess.run([str(self.exe), "standalone"], capture_output=True, text=True, timeout=30)
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        self.assertIn("standalone no-op bridge test OK", p.stdout)

    def test_05_trophy_query_hle_sony_abi(self):
        trp_dir = ROOT / "gamedata" / "NPHA80203"
        if not (trp_dir / "TROPDIR" / "NPWR01344_00" / "TROPHY.TRP").is_file():
            self.skipTest("TROPHY.TRP not present locally")
        tdir = self.tmp_root / "trophies_query_hle"
        tdir.mkdir(parents=True, exist_ok=True)
        (tdir / "NPWR01344.json").write_text(
            '{\n  "trophies": [\n    { "id": 4, "timestamp": 1700000000 }\n  ]\n}\n', encoding="utf-8")
        p = subprocess.run([str(self.exe), "query_hle", str(trp_dir), str(tdir)],
                           capture_output=True, text=True, timeout=30)
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        self.assertIn("trophy query HLE ABI tests OK", p.stdout)

    def test_04_live_session_named_pipe_protocol(self):
        name = f"TjAchTest-{os.getpid()}"
        pipe = PipeServer(name)
        pipe.start()
        self.assertIsNone(pipe.error, pipe.error)

        # Isolated trophy store with trophy 9 already unlocked in previous sessions.
        trophy_dir = self.tmp_root / f"trophies_{int(time.time() * 1000)}"
        trophy_dir.mkdir(parents=True, exist_ok=True)
        (trophy_dir / "NPWR01344.json").write_text(
            '{\n  "trophies": [\n    { "id": 9, "timestamp": 1700000000 }\n  ]\n}\n', encoding="utf-8")

        trp_dir = ROOT / "gamedata" / "NPHA80203"
        env = dict(os.environ)
        env.pop("RL_ACH_TEST", None)
        env.pop("TJ_ACH_TEST_UNLOCK", None)
        env["RL_SESSION"] = pipe.path
        env["TJ_TROPHY_DIR"] = str(trophy_dir)
        env["TJ_SYSTEM_LANGUAGE"] = "10"   # Traditional Chinese
        if trp_dir.is_dir():
            env["PS3_VFS_ROOT"] = str(trp_dir)
        else:
            env.pop("PS3_VFS_ROOT", None)

        try:
            p = subprocess.run([str(self.exe), "session"], env=env,
                               capture_output=True, text=True, timeout=45)
        finally:
            # Give reader a moment to consume trailing pipe bytes before closing handle.
            time.sleep(0.4)
            pipe.close()
        self.assertEqual(p.returncode, 0, p.stdout + p.stderr)
        self.assertIsNone(pipe.error, pipe.error)

        types = [m["t"] for m in pipe.messages]
        self.assertIn("hello", types)
        hello = pipe.messages[types.index("hello")]
        self.assertEqual(hello.get("console"), "ps3")
        self.assertEqual(hello.get("sdk"), 1)
        self.assertFalse(hello.get("memory", True))
        self.assertFalse(hello.get("game"))   # NULL game id omitted from hello

        if trp_dir.is_dir():
            self.assertIn("native_list", types)
            nl = next(m for m in pipe.messages if m["t"] == "native_list")["achievements"]
            self.assertEqual(len(nl), 13)
            n0 = next(x for x in nl if x["id"] == 0)
            self.assertEqual(n0["title"], "叢林之王")
            self.assertEqual(n0["gamerscore"], 40)   # maps to 25 points in launcher
            n1 = next(x for x in nl if x["id"] == 1)
            self.assertEqual(n1["gamerscore"], 15)   # maps to 10 points
        # Earlier unlock of trophy 9 from trophy JSON file, with earlier=true.
        natives = [m for m in pipe.messages if m["t"] == "native"]
        self.assertTrue(any(m.get("id") == 9 and m.get("earlier") is True for m in natives),
                        f"natives: {natives}")
        # Live unlock of 12 and 0, no earlier field, id 12 sent exactly once (no duplicate on ALREADY_UNLOCKED).
        live12 = [m for m in natives if m.get("id") == 12 and "earlier" not in m]
        self.assertEqual(len(live12), 1)
        self.assertIn("frame", live12[0])
        self.assertTrue(any(m.get("id") == 0 and "earlier" not in m for m in natives),
                        "trophy id 0 (Gold) must be reported, not filtered as platinum")
        self.assertFalse(any(m.get("id") == 77 for m in natives),
                         "ALREADY_UNLOCKED return from runtime must not emit a duplicate unlock")

        presences = [m.get("text") for m in pipe.messages if m["t"] == "presence"]
        self.assertIn("At the Tokyo Jungle main menu", presences)
        self.assertIn("Viewing run results", presences)
        boards = [m for m in pipe.messages if m["t"] == "lboard"]
        self.assertTrue(any(m.get("id") == 7 and m.get("value") == 1234567890 for m in boards), boards)
        casuals = [m for m in pipe.messages if m["t"] == "casual"]
        self.assertEqual(len(casuals), 1, casuals)
        self.assertEqual(casuals[0].get("reason"), "cheats")


if __name__ == "__main__":
    unittest.main()
