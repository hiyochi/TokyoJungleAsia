/*
 * tj_achievements.cpp — PS3 native trophies -> Recomp Achievements bridge.
 *
 * Tokyo Jungle's PS3 binary already calls sceNpTrophyUnlockTrophy for its native
 * trophies (commId NPWR01344; this PSN trophy set has 13 non-platinum trophies:
 * 1 gold, 3 silver, 9 bronze — id 0 is Gold, there is no platinum). ps3recomp's
 * HLE layer persists unlocks to JSON files in TJ_TROPHY_DIR (or gamedata/trophies
 * by default). This module wraps the original HLE functions via context-aware
 * NID hooks (ctx hooks run before the generic NID table) and:
 *   - reports each live unlock with rl_ach_native (earned now -> Ranked eligible);
 *   - once per process after trophy registration, reports previously saved unlocks
 *     with rl_ach_native_earlier (always kept as Casual in RecompLauncher);
 *   - feeds trophy names/descriptions from the player's own TROPHY.TRP via
 *     rl_ach_native_define so RecompLauncher's Achievements page works out of the
 *     box even before a hosted PS3 list is published (a hosted PS3 list can also map
 *     these trophy ids directly or via its "native" field).
 *
 * Inactive (no threads, no pipe, pass-through hooks only) unless RecompLauncher
 * started the process (RL_SESSION) or Test Mode is explicitly set (RL_ACH_TEST).
 */
#include "tj_achievements.h"
#include "tj_trp.h"

#include "ps3emu/ps3types.h"
#include "ps3emu/error_codes.h"
#include "ppu_context.h"
#include <rl_achievements.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <set>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

extern "C" {
/* ps3recomp libs/network/sceNpTrophy.c (s32 = int32_t, trophy handles/ids = s32). */
s32 sceNpTrophyUnlockTrophy(s32 context, s32 handle, s32 trophyId, s32* platinumId);
s32 sceNpTrophyRegisterContext(s32 context, s32 handle, u32 statusCb, u32 arg, u64 options);
void ps3_hle_register_ctx(uint32_t nid, const char* name, void (*fn)(ppu_context*));
}

namespace {

std::atomic<bool> g_enabled{false};
std::atomic<bool> g_stop{false};
std::atomic<bool> g_earlier_pending{false};
std::thread g_worker;
std::vector<tj_trp::Trophy> g_trophies;   /* built before worker starts, read-only afterwards */

FILE* open_read(const std::filesystem::path& p) {
#ifdef _WIN32
    FILE* f = nullptr;
    return _wfopen_s(&f, p.wstring().c_str(), L"rb") == 0 ? f : nullptr;
#else
    return fopen(p.string().c_str(), "rb");
#endif
}

bool is_platinum_id(uint32_t id) {
    for (const auto& t : g_trophies)
        if (t.id == id) return t.grade == 'P';
    return false;
}

bool is_known_nonplatinum_id(uint32_t id) {
    for (const auto& t : g_trophies)
        if (t.id == id) return t.grade != 'P';
    return g_trophies.empty() && id < 128;
}

bool find_trp_file(std::filesystem::path& out_path) {
    std::vector<std::filesystem::path> roots;
    if (const char* vfs = getenv("PS3_VFS_ROOT"); vfs && *vfs) roots.emplace_back(vfs);
    roots.emplace_back(".");

    std::vector<std::filesystem::path> found;
    std::error_code ec;
    for (const auto& r : roots) {
        for (const char* sub : { "TROPDIR", "PS3_GAME/TROPDIR" }) {
            const auto dir = r / sub;
            ec.clear();
            if (!std::filesystem::is_directory(dir, ec)) continue;
            std::filesystem::directory_iterator it(dir, ec), end;
            while (!ec && it != end) {
                std::error_code e2;
                if (it->is_directory(e2)) {
                    const auto trp = it->path() / "TROPHY.TRP";
                    if (std::filesystem::is_regular_file(trp, e2)) found.push_back(trp);
                }
                it.increment(ec);
            }
        }
    }
    std::sort(found.begin(), found.end());
    found.erase(std::unique(found.begin(), found.end()), found.end());
    if (found.empty()) return false;
    out_path = found.front();
    return true;
}

int game_language_code(void) {
    if (const char* v = getenv("TJ_SYSTEM_LANGUAGE")) {
        if (*v) {
            const int n = atoi(v);
            if (n >= 0 && n <= 99) return n;
        }
    }
#ifdef _WIN32
    char opt_file[MAX_PATH] = {};
    const DWORD n = GetEnvironmentVariableA("TJ_OPTIONS_FILE", opt_file, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        const int lang = GetPrivateProfileIntA("game", "language", -1, opt_file);
        if (lang >= 0 && lang <= 99) return lang;
    }
#endif
    return 1;   /* English */
}

std::string read_small_file(const std::filesystem::path& p) {
    std::error_code ec;
    const auto sz = std::filesystem::file_size(p, ec);
    if (ec || sz == 0 || sz > 16 * 1024 * 1024) return {};
    FILE* f = open_read(p);
    if (!f) return {};
    std::string s;
    s.resize((size_t)sz);
    const size_t got = fread(s.data(), 1, (size_t)sz, f);
    fclose(f);
    s.resize(got);
    return s;
}

void report_earlier_unlocks(void) {
    const char* dir_env = getenv("TJ_TROPHY_DIR");
    const std::filesystem::path dir(dir_env && *dir_env ? dir_env : "gamedata/trophies");
    std::set<uint32_t> ids;
    std::error_code ec;
    std::filesystem::directory_iterator it(dir, ec), end;
    while (!ec && it != end) {
        std::error_code e2;
        const auto name = it->path().filename().string();
        if (it->is_regular_file(e2) && name.size() >= 5 &&
            name.compare(name.size() - 5, 5, ".json") == 0) {
            const std::string text = read_small_file(it->path());
            size_t pos = 0;
            while (true) {
                pos = text.find("\"id\"", pos);
                if (pos == std::string::npos) break;
                pos += 4;
                const size_t colon = text.find(':', pos);
                if (colon == std::string::npos) break;
                pos = colon + 1;
                while (pos < text.size() && (text[pos] == ' ' || text[pos] == '\t')) pos++;
                if (pos < text.size() && text[pos] >= '0' && text[pos] <= '9') {
                    const unsigned long v = strtoul(text.c_str() + pos, nullptr, 10);
                    if (v < 65536 && is_known_nonplatinum_id((uint32_t)v)) ids.insert((uint32_t)v);
                }
            }
        }
        it.increment(ec);
    }
    for (uint32_t id : ids) rl_ach_native_earlier(id);
    if (!ids.empty())
        fprintf(stderr, "[tj-ach] reported %u saved trophy unlocks as earlier (Casual)\n", (unsigned)ids.size());
}

/* Test-only trigger: needs RL_ACH_TEST and TJ_ACH_TEST_UNLOCK and no RL_SESSION. */
bool parse_test_unlocks(std::vector<uint32_t>& out, int& delay_ms) {
    const char* s = getenv("TJ_ACH_TEST_UNLOCK");
    const char* t = getenv("RL_ACH_TEST");
    const char* rs = getenv("RL_SESSION");
    if (!s || !*s || !t || !*t || (rs && *rs)) return false;
    delay_ms = getenv("TJ_ACH_TEST_DELAY_MS") ? atoi(getenv("TJ_ACH_TEST_DELAY_MS")) : 10000;
    if (delay_ms < 1000) delay_ms = 1000;
    if (delay_ms > 120000) delay_ms = 120000;
    const char* p = s;
    while (*p) {
        char* end = nullptr;
        const unsigned long v = strtoul(p, &end, 10);
        if (end == p) break;
        if (v < 65536 && !is_platinum_id((uint32_t)v)) out.push_back((uint32_t)v);
        p = end;
        while (*p == ',' || *p == ' ') p++;
    }
    return !out.empty();
}

void hook_NpTrophyUnlockTrophy(ppu_context* ctx) {
    const int32_t context = (int32_t)ctx->gpr[3];
    const int32_t handle = (int32_t)ctx->gpr[4];
    const int32_t trophy_id = (int32_t)ctx->gpr[5];
    /* sceNpTrophy.c's GUEST_PTR expects the guest effective address in the pointer slot. */
    s32* plat_ptr = (s32*)(uintptr_t)(uint32_t)ctx->gpr[6];

    const s32 rc = sceNpTrophyUnlockTrophy(context, handle, trophy_id, plat_ptr);
    ctx->gpr[3] = (uint64_t)(int64_t)rc;

    if (rc == CELL_OK && g_enabled.load(std::memory_order_relaxed)) {
        const uint32_t tid = (uint32_t)trophy_id;
        if (!is_platinum_id(tid)) rl_ach_native(tid);
        fprintf(stderr, "[tj-ach] trophy unlock event: id=%u\n", tid);
    }
}

void hook_NpTrophyRegisterContext(ppu_context* ctx) {
    const s32 rc = sceNpTrophyRegisterContext((s32)ctx->gpr[3], (s32)ctx->gpr[4],
                                              (u32)ctx->gpr[5], (u32)ctx->gpr[6], (u64)ctx->gpr[7]);
    ctx->gpr[3] = (uint64_t)(int64_t)rc;
    if (rc == CELL_OK && g_enabled.load(std::memory_order_relaxed))
        g_earlier_pending.store(true, std::memory_order_release);
}

} // namespace

void tj_achievements_register_hle(void) {
    ps3_hle_register_ctx(0x8CEEDD21u, "sceNpTrophyUnlockTrophy", hook_NpTrophyUnlockTrophy);
    ps3_hle_register_ctx(0x1197B52Cu, "sceNpTrophyRegisterContext", hook_NpTrophyRegisterContext);
}

void tj_achievements_init(void) {
    static bool inited = false;
    if (inited) return;
    inited = true;

    const char* rs = getenv("RL_SESSION");
    const char* tm = getenv("RL_ACH_TEST");
    const bool launcher_session = rs && *rs;
    const bool test_mode = tm && *tm && strcmp(tm, "0") != 0;
    if (!launcher_session && !test_mode) return;

    const int lang = game_language_code();
    std::filesystem::path trp_path;
    if (find_trp_file(trp_path)) {
        if (FILE* f = open_read(trp_path)) {
            fseek(f, 0, SEEK_END);
            const long sz = ftell(f);
            fseek(f, 0, SEEK_SET);
            if (sz > 0 && sz < 64L * 1024 * 1024) {
                std::vector<uint8_t> data((size_t)sz);
                const size_t got = fread(data.data(), 1, data.size(), f);
                fclose(f);
                if (tj_trp::load_trophies(data.data(), got, lang, g_trophies))
                    fprintf(stderr, "[tj-ach] loaded %u trophies from %s (lang=%d)\n",
                            (unsigned)g_trophies.size(), trp_path.string().c_str(), lang);
            } else {
                fclose(f);
            }
        }
    } else {
        fprintf(stderr, "[tj-ach] TROPHY.TRP not found; reporting trophy ids without names\n");
    }

    unsigned defined = 0;
    for (const auto& t : g_trophies) {
        if (t.grade == 'P') continue;   /* SPEC: platinum omitted; completing the list earns Mastered */
        const std::string name = t.name.empty() ? ("Trophy " + std::to_string(t.id)) : t.name;
        rl_ach_native_define(t.id, name.c_str(), t.detail.c_str(), tj_trp::gamerscore_for_grade(t.grade));
        ++defined;
    }

    rl_ach_set_info(nullptr, "1.0.0");
    rl_ach_init("ps3", nullptr, nullptr);
    g_enabled.store(true, std::memory_order_release);
    fprintf(stderr, "[tj-ach] Recomp Achievements started (%s, %u trophies defined, console ps3)\n",
            launcher_session ? "RL_SESSION" : "RL_ACH_TEST", defined);

    std::vector<uint32_t> test_ids;
    int test_delay = 10000;
    const bool run_test_unlock = parse_test_unlocks(test_ids, test_delay);
    const auto test_at = std::chrono::steady_clock::now() + std::chrono::milliseconds(test_delay);

    g_stop.store(false, std::memory_order_release);
    g_worker = std::thread([run_test_unlock, test_ids, test_at]() {
        bool pending_test = run_test_unlock;
        while (!g_stop.load(std::memory_order_relaxed)) {
            rl_ach_frame();
            if (g_earlier_pending.exchange(false, std::memory_order_acq_rel))
                report_earlier_unlocks();
            if (pending_test && std::chrono::steady_clock::now() >= test_at) {
                for (uint32_t id : test_ids) {
                    rl_ach_native(id);
                    fprintf(stderr, "[tj-ach] test unlock fired: id=%u\n", id);
                }
                pending_test = false;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
    });
}

void tj_achievements_shutdown(void) {
    if (!g_enabled.exchange(false)) return;
    g_stop.store(true, std::memory_order_release);
    if (g_worker.joinable()) g_worker.join();
    rl_ach_shutdown();
}
