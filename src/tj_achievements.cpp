/*
 * tj_achievements.cpp — PS3 native trophies -> Recomp Achievements bridge and
 * accurate sceNpTrophy query HLE overrides backed by the player's TROPHY.TRP.
 *
 * Game calls into ps3recomp's sceNpTrophy.c for lifecycle and persistence; we wrap
 * CreateContext/RegisterContext/UnlockTrophy via context-aware NID hooks (ctx hooks
 * run before the generic NID table) to keep ps3recomp's behavior and storage, while
 * also tracking a small in-memory mirror of unlocks per context so our four query
 * overrides (GetTrophyInfo, GetGameInfo, GetTrophyUnlockState, GetGameProgress) can
 * answer with the real trophy metadata from TROPHY.TRP using Sony's official ABI
 * struct layouts and big-endian guest fields (the generic ps3recomp GetTrophyUnlockState
 * path dereferences guest pointers as host addresses and writes host-endian values).
 *
 * Recomp Achievements reporting is active only when RL_SESSION (launched by
 * RecompLauncher) or RL_ACH_TEST (Test Mode) is present. In standalone mode no
 * thread is created and no pipe is opened; TRP metadata is still loaded (read-only)
 * so in-game trophy queries get real names/grades/counts.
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
#include <ctime>
#include <filesystem>
#include <map>
#include <mutex>
#include <climits>
#include <set>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

extern "C" {
extern uint8_t* vm_base;

/* ps3recomp libs/network/sceNpTrophy.c (pointer args receive guest EAs in pointer slots). */
s32 sceNpTrophyUnlockTrophy(s32 context, s32 handle, s32 trophyId, s32* platinumId);
s32 sceNpTrophyRegisterContext(s32 context, s32 handle, u32 statusCb, u32 arg, u64 options);
s32 sceNpTrophyCreateContext(s32* context, const void* commId, const void* commSign, u64 options);
s32 sceNpTrophyGetTrophyInfo(s32 context, s32 handle, s32 trophyId, void* details, void* data);
void ps3_hle_register_ctx(uint32_t nid, const char* name, void (*fn)(ppu_context*));
}

namespace {

/* Error codes as defined in ps3recomp libs/network/sceNpTrophy.h (kept consistent with HLE). */
constexpr int32_t ERR_INVALID_ARGUMENT         = (int32_t)0x80551603u;
constexpr int32_t ERR_INVALID_CONTEXT          = (int32_t)0x80551605u;
constexpr int32_t ERR_CONTEXT_NOT_REGISTERED   = (int32_t)0x80551607u;

/* Sony official ABI layouts (same as RPCS3 be_t<> layouts, see SceNpTrophyGrade 1..4). */
constexpr size_t DETAILS_SIZE      = 1164;  /* u32 id, u32 grade, char name[128], char desc[1024], u8 hidden, u8 pad[3] */
constexpr size_t DATA_SIZE         = 16;    /* u64 timestamp (CellRtcTick), u32 id, u8 unlocked, u8 pad[3] */
constexpr size_t GAME_DETAILS_SIZE = 1176;  /* 5 u32 counts, char title[128], char desc[1024], u8 res[4] */
constexpr size_t GAME_DATA_SIZE    = 20;    /* 5 u32 unlocked counts */
constexpr size_t FLAG_ARRAY_SIZE   = 16;    /* u32 flag_bits[4] (128 bits) */

std::atomic<bool> g_enabled{false};
std::atomic<bool> g_stop{false};
std::atomic<bool> g_earlier_pending{false};
std::thread g_worker;

std::vector<tj_trp::Trophy> g_trophies;   /* loaded once in init before guest threads run */
std::string g_game_title;
std::string g_game_detail;

struct CtxState {
    bool registered = false;
    std::string comm_id;
    std::map<uint32_t, uint64_t> unlocked;   /* trophy id -> unix seconds */
};
std::mutex g_state_mutex;
std::map<int32_t, CtxState> g_ctx;
std::atomic<uint32_t> g_scene_id{UINT32_MAX};
std::mutex g_pending_mutex;
std::vector<std::pair<uint32_t, int32_t>> g_pending_scores;

const char* presence_for_scene(uint32_t id) {
    switch (id) {
        case 10: case 20: return "At the Tokyo Jungle title screen";
        case 30: return "At the Tokyo Jungle main menu";
        case 40: return "Choosing a Story chapter";
        case 300: return "Viewing run results";
        case 400: return "Viewing the rankings";
        case 600: return "Checking game stats";
        default: return "Playing Tokyo Jungle";
    }
}

FILE* open_read(const std::filesystem::path& p) {
#ifdef _WIN32
    FILE* f = nullptr;
    return _wfopen_s(&f, p.wstring().c_str(), L"rb") == 0 ? f : nullptr;
#else
    return fopen(p.string().c_str(), "rb");
#endif
}

uint8_t* guest_ptr(uint32_t ea, size_t bytes) {
    if (ea == 0 || bytes == 0) return nullptr;
    if (uint64_t(ea) + uint64_t(bytes) > 0x100000000ull) return nullptr;
    return (uint8_t*)(uintptr_t)((uint64_t)(uintptr_t)vm_base + uint64_t(ea));
}

void write_be32(void* p, uint32_t v) {
    uint8_t* b = (uint8_t*)p;
    b[0] = uint8_t(v >> 24); b[1] = uint8_t(v >> 16); b[2] = uint8_t(v >> 8); b[3] = uint8_t(v);
}

void write_be64(void* p, uint64_t v) {
    write_be32(p, uint32_t(v >> 32));
    write_be32((uint8_t*)p + 4, uint32_t(v));
}

uint32_t read_be32_mem(const uint8_t* b) {
    return (uint32_t(b[0]) << 24) | (uint32_t(b[1]) << 16) | (uint32_t(b[2]) << 8) | uint32_t(b[3]);
}

void copy_str_field(uint8_t* dst, size_t cap, const std::string& s) {
    if (!cap) return;
    const size_t n = s.size() < cap - 1 ? s.size() : cap - 1;
    if (n) memcpy(dst, s.data(), n);
    dst[n] = '\0';
}

const tj_trp::Trophy* find_trophy(uint32_t id) {
    for (const auto& t : g_trophies)
        if (t.id == id) return &t;
    return nullptr;
}

uint32_t grade_code(char grade) {
    switch (grade) {
        case 'P': return 1;
        case 'G': return 2;
        case 'S': return 3;
        default:  return 4;   /* 'B' */
    }
}

std::filesystem::path trophy_store_dir(void) {
    const char* dir_env = getenv("TJ_TROPHY_DIR");
    return std::filesystem::path(dir_env && *dir_env ? dir_env : "gamedata/trophies");
}

bool safe_comm_id(const std::string& id) {
    if (id.empty() || id.size() > 12) return false;
    for (char c : id)
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') || c == '_')) return false;
    return true;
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

std::map<uint32_t, uint64_t> parse_trophy_json_ids(const std::string& text) {
    std::map<uint32_t, uint64_t> out;
    size_t pos = 0;
    while (true) {
        pos = text.find("\"id\"", pos);
        if (pos == std::string::npos) break;
        const size_t obj_end = text.find('}', pos);
        pos += 4;
        const size_t colon = text.find(':', pos);
        if (colon == std::string::npos || (obj_end != std::string::npos && colon > obj_end)) break;
        size_t vp = colon + 1;
        while (vp < text.size() && (text[vp] == ' ' || text[vp] == '\t')) vp++;
        if (vp < text.size() && text[vp] >= '0' && text[vp] <= '9') {
            const unsigned long id = strtoul(text.c_str() + vp, nullptr, 10);
            unsigned long ts = 1;
            const size_t tsp = text.find("\"timestamp\"", colon);
            if (tsp != std::string::npos && (obj_end == std::string::npos || tsp < obj_end)) {
                const size_t tc = text.find(':', tsp);
                if (tc != std::string::npos) ts = strtoul(text.c_str() + tc + 1, nullptr, 10);
            }
            if (id < 65536) out[(uint32_t)id] = ts ? (uint64_t)ts : (uint64_t)time(nullptr);
        }
    }
    return out;
}

std::map<uint32_t, uint64_t> load_saved_unlocks_file(const std::string& comm_id) {
    if (!safe_comm_id(comm_id)) return {};
    return parse_trophy_json_ids(read_small_file(trophy_store_dir() / (comm_id + ".json")));
}

bool is_platinum_id(uint32_t id) {
    const auto* t = find_trophy(id);
    return t ? t->grade == 'P' : false;
}

bool is_known_nonplatinum_id(uint32_t id) {
    const auto* t = find_trophy(id);
    return t ? t->grade != 'P' : (g_trophies.empty() && id < 128);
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

void report_earlier_unlocks(void) {
    /* Collect from all context caches first (covers the just-registered context), and
     * also read the store files in case multiple commIds exist. */
    std::set<uint32_t> ids;
    for (const auto& kv : load_saved_unlocks_file("NPWR01344"))
        if (is_known_nonplatinum_id(kv.first)) ids.insert(kv.first);
    {
        std::error_code ec;
        std::filesystem::directory_iterator it(trophy_store_dir(), ec), end;
        while (!ec && it != end) {
            std::error_code e2;
            const auto name = it->path().filename().string();
            if (it->is_regular_file(e2) && name.size() >= 5 &&
                name.compare(name.size() - 5, 5, ".json") == 0) {
                for (const auto& kv : parse_trophy_json_ids(read_small_file(it->path())))
                    if (is_known_nonplatinum_id(kv.first)) ids.insert(kv.first);
            }
            it.increment(ec);
        }
    }
    for (uint32_t id : ids) rl_ach_native_earlier(id);
    if (!ids.empty())
        fprintf(stderr, "[tj-ach] reported %u saved trophy unlocks as earlier (Casual)\n", (unsigned)ids.size());
}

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

/* ---- Pass-through lifecycle hooks that maintain our context cache ---------------- */

void hook_NpTrophyCreateContext(ppu_context* ctx) {
    const uint32_t ctx_out_ea = (uint32_t)ctx->gpr[3];
    const uint32_t comm_ea = (uint32_t)ctx->gpr[4];
    const s32 rc = sceNpTrophyCreateContext((s32*)(uintptr_t)ctx_out_ea,
                                            (const void*)(uintptr_t)comm_ea,
                                            (const void*)(uintptr_t)(uint32_t)ctx->gpr[5], ctx->gpr[6]);
    ctx->gpr[3] = (uint64_t)(int64_t)rc;
    if (rc == CELL_OK) {
        int32_t cid = -1;
        std::string comm_id;
        if (uint8_t* cb = guest_ptr(ctx_out_ea, 4)) cid = (int32_t)read_be32_mem(cb);
        if (const uint8_t* nb = guest_ptr(comm_ea, 11)) {
            size_t len = 0;
            while (len < 11 && nb[len]) len++;
            comm_id.assign((const char*)nb, len);
        }
        if (cid >= 0) {
            std::lock_guard<std::mutex> lk(g_state_mutex);
            g_ctx[cid] = CtxState{};
            g_ctx[cid].comm_id = comm_id;
        }
    }
}

void hook_NpTrophyUnlockTrophy(ppu_context* ctx) {
    const int32_t context = (int32_t)ctx->gpr[3];
    const int32_t handle = (int32_t)ctx->gpr[4];
    const int32_t trophy_id = (int32_t)ctx->gpr[5];
    s32* plat_ptr = (s32*)(uintptr_t)(uint32_t)ctx->gpr[6];

    const s32 rc = sceNpTrophyUnlockTrophy(context, handle, trophy_id, plat_ptr);
    ctx->gpr[3] = (uint64_t)(int64_t)rc;

    if (rc == CELL_OK) {
        {
            std::lock_guard<std::mutex> lk(g_state_mutex);
            auto& st = g_ctx[context];
            st.unlocked[(uint32_t)trophy_id] = (uint64_t)time(nullptr);
        }
        if (g_enabled.load(std::memory_order_relaxed)) {
            const uint32_t tid = (uint32_t)trophy_id;
            if (!is_platinum_id(tid)) rl_ach_native(tid);
            fprintf(stderr, "[tj-ach] trophy unlock event: id=%u\n", tid);
        }
    }
}

void hook_NpTrophyRegisterContext(ppu_context* ctx) {
    const int32_t context = (int32_t)ctx->gpr[3];
    const s32 rc = sceNpTrophyRegisterContext(context, (s32)ctx->gpr[4],
                                              (u32)ctx->gpr[5], (u32)ctx->gpr[6], (u64)ctx->gpr[7]);
    ctx->gpr[3] = (uint64_t)(int64_t)rc;
    if (rc == CELL_OK) {
        std::string comm_id;
        {
            std::lock_guard<std::mutex> lk(g_state_mutex);
            comm_id = g_ctx[context].comm_id;
        }
        auto saved = load_saved_unlocks_file(comm_id);
        {
            std::lock_guard<std::mutex> lk(g_state_mutex);
            auto& st = g_ctx[context];
            st.registered = true;
            st.unlocked = std::move(saved);
        }
        if (g_enabled.load(std::memory_order_relaxed))
            g_earlier_pending.store(true, std::memory_order_release);
    }
}

/* ---- Query overrides using real TROPHY.TRP data and Sony ABI layouts ------------- */

bool context_ready(int32_t context, CtxState& snapshot) {
    std::lock_guard<std::mutex> lk(g_state_mutex);
    auto it = g_ctx.find(context);
    if (it == g_ctx.end() || !it->second.registered) return false;
    snapshot = it->second;
    return true;
}

void hook_NpTrophyGetGameInfo(ppu_context* ctx) {
    const int32_t context = (int32_t)ctx->gpr[3];
    const uint32_t details_ea = (uint32_t)ctx->gpr[5];
    const uint32_t data_ea = (uint32_t)ctx->gpr[6];

    CtxState cs;
    if (!context_ready(context, cs)) {
        ctx->gpr[3] = (uint64_t)(int64_t)ERR_CONTEXT_NOT_REGISTERED;
        return;
    }
    if (!details_ea && !data_ea) {
        ctx->gpr[3] = (uint64_t)(int64_t)ERR_INVALID_ARGUMENT;
        return;
    }

    uint32_t n_all = (uint32_t)g_trophies.size(), n_p = 0, n_g = 0, n_s = 0, n_b = 0;
    for (const auto& t : g_trophies) {
        if (t.grade == 'P') n_p++;
        else if (t.grade == 'G') n_g++;
        else if (t.grade == 'S') n_s++;
        else n_b++;
    }
    if (!n_all) n_all = 128;

    uint32_t u_all = 0, u_p = 0, u_g = 0, u_s = 0, u_b = 0;
    for (const auto& kv : cs.unlocked) {
        const tj_trp::Trophy* t = find_trophy(kv.first);
        if (g_trophies.empty() ? kv.first < 128 : (t != nullptr)) u_all++;
        if (t) {
            if (t->grade == 'P') u_p++;
            else if (t->grade == 'G') u_g++;
            else if (t->grade == 'S') u_s++;
            else u_b++;
        }
    }

    if (details_ea) {
        uint8_t* d = guest_ptr(details_ea, GAME_DETAILS_SIZE);
        if (!d) { ctx->gpr[3] = (uint64_t)(int64_t)ERR_INVALID_ARGUMENT; return; }
        memset(d, 0, GAME_DETAILS_SIZE);
        write_be32(d + 0, n_all);
        write_be32(d + 4, n_p);
        write_be32(d + 8, n_g);
        write_be32(d + 12, n_s);
        write_be32(d + 16, n_b);
        copy_str_field(d + 20, 128, g_game_title.empty() ? "TOKYO JUNGLE" : g_game_title);
        copy_str_field(d + 148, 1024, g_game_detail.empty() ? "Tokyo Jungle Trophies" : g_game_detail);
    }
    if (data_ea) {
        uint8_t* d = guest_ptr(data_ea, GAME_DATA_SIZE);
        if (!d) { ctx->gpr[3] = (uint64_t)(int64_t)ERR_INVALID_ARGUMENT; return; }
        memset(d, 0, GAME_DATA_SIZE);
        write_be32(d + 0, u_all);
        write_be32(d + 4, u_p);
        write_be32(d + 8, u_g);
        write_be32(d + 12, u_s);
        write_be32(d + 16, u_b);
    }
    ctx->gpr[3] = CELL_OK;
}

void hook_NpTrophyGetTrophyInfo(ppu_context* ctx) {
    const int32_t context = (int32_t)ctx->gpr[3];
    const int32_t trophy_id = (int32_t)ctx->gpr[5];
    const uint32_t details_ea = (uint32_t)ctx->gpr[6];
    const uint32_t data_ea = (uint32_t)ctx->gpr[7];

    CtxState cs;
    if (!context_ready(context, cs)) {
        ctx->gpr[3] = (uint64_t)(int64_t)ERR_CONTEXT_NOT_REGISTERED;
        return;
    }
    if (!details_ea && !data_ea) {
        ctx->gpr[3] = (uint64_t)(int64_t)ERR_INVALID_ARGUMENT;
        return;
    }
    const tj_trp::Trophy* t = (trophy_id >= 0) ? find_trophy((uint32_t)trophy_id) : nullptr;
    if (g_trophies.empty()) {
        /* No TRP metadata: delegate safely with guest EAs (original applies GUEST_PTR once). */
        const s32 rc = sceNpTrophyGetTrophyInfo(context, (s32)ctx->gpr[4], trophy_id,
                                               (void*)(uintptr_t)details_ea,
                                               (void*)(uintptr_t)data_ea);
        ctx->gpr[3] = (uint64_t)(int64_t)rc;
        return;
    }
    if (!t) {
        ctx->gpr[3] = (uint64_t)(int64_t)ERR_INVALID_ARGUMENT;
        return;
    }

    if (details_ea) {
        uint8_t* d = guest_ptr(details_ea, DETAILS_SIZE);
        if (!d) { ctx->gpr[3] = (uint64_t)(int64_t)ERR_INVALID_ARGUMENT; return; }
        memset(d, 0, DETAILS_SIZE);
        write_be32(d + 0, t->id);
        write_be32(d + 4, grade_code(t->grade));
        copy_str_field(d + 8, 128, t->name);
        copy_str_field(d + 136, 1024, t->detail);
        d[1160] = t->hidden ? 1 : 0;
    }
    if (data_ea) {
        uint8_t* d = guest_ptr(data_ea, DATA_SIZE);
        if (!d) { ctx->gpr[3] = (uint64_t)(int64_t)ERR_INVALID_ARGUMENT; return; }
        memset(d, 0, DATA_SIZE);
        auto it = cs.unlocked.find(t->id);
        const bool un = (it != cs.unlocked.end());
        write_be64(d + 0, un ? it->second * 1000000ull : 0);   /* CellRtcTick (microseconds) */
        write_be32(d + 8, t->id);
        d[12] = un ? 1 : 0;
    }
    ctx->gpr[3] = CELL_OK;
}

void hook_NpTrophyGetTrophyUnlockState(ppu_context* ctx) {
    const int32_t context = (int32_t)ctx->gpr[3];
    const uint32_t flags_ea = (uint32_t)ctx->gpr[5];
    const uint32_t count_ea = (uint32_t)ctx->gpr[6];

    CtxState cs;
    if (!context_ready(context, cs)) {
        ctx->gpr[3] = (uint64_t)(int64_t)ERR_CONTEXT_NOT_REGISTERED;
        return;
    }
    if (!flags_ea || !count_ea) {
        ctx->gpr[3] = (uint64_t)(int64_t)ERR_INVALID_ARGUMENT;
        return;
    }
    uint8_t* f = guest_ptr(flags_ea, FLAG_ARRAY_SIZE);
    uint8_t* c = guest_ptr(count_ea, 4);
    if (!f || !c) {
        ctx->gpr[3] = (uint64_t)(int64_t)ERR_INVALID_ARGUMENT;
        return;
    }
    uint32_t words[4] = {0, 0, 0, 0};
    for (const auto& kv : cs.unlocked) {
        if (kv.first < 128) words[kv.first / 32] |= (1u << (kv.first % 32));
    }
    for (int i = 0; i < 4; i++) write_be32(f + i * 4, words[i]);
    write_be32(c, g_trophies.empty() ? 128u : (uint32_t)g_trophies.size());
    ctx->gpr[3] = CELL_OK;
}

void hook_NpTrophyGetGameProgress(ppu_context* ctx) {
    const int32_t context = (int32_t)ctx->gpr[3];
    const uint32_t pct_ea = (uint32_t)ctx->gpr[5];

    CtxState cs;
    if (!context_ready(context, cs)) {
        ctx->gpr[3] = (uint64_t)(int64_t)ERR_CONTEXT_NOT_REGISTERED;
        return;
    }
    if (!pct_ea) {
        ctx->gpr[3] = (uint64_t)(int64_t)ERR_INVALID_ARGUMENT;
        return;
    }
    uint8_t* p = guest_ptr(pct_ea, 4);
    if (!p) {
        ctx->gpr[3] = (uint64_t)(int64_t)ERR_INVALID_ARGUMENT;
        return;
    }
    uint32_t unlocked_valid = 0;
    for (const auto& kv : cs.unlocked)
        if (g_trophies.empty() ? kv.first < 128 : find_trophy(kv.first) != nullptr) unlocked_valid++;
    const uint32_t total = g_trophies.empty() ? 128u : (uint32_t)g_trophies.size();
    write_be32(p, total ? (unlocked_valid * 100u / total) : 0u);
    ctx->gpr[3] = CELL_OK;
}

} // namespace

void tj_achievements_register_hle(void) {
    ps3_hle_register_ctx(0xE3BF9A28u, "sceNpTrophyCreateContext", hook_NpTrophyCreateContext);
    ps3_hle_register_ctx(0x8CEEDD21u, "sceNpTrophyUnlockTrophy", hook_NpTrophyUnlockTrophy);
    ps3_hle_register_ctx(0x1197B52Cu, "sceNpTrophyRegisterContext", hook_NpTrophyRegisterContext);
    ps3_hle_register_ctx(0x49D18217u, "sceNpTrophyGetGameInfo", hook_NpTrophyGetGameInfo);
    ps3_hle_register_ctx(0xFCE6D30Au, "sceNpTrophyGetTrophyInfo", hook_NpTrophyGetTrophyInfo);
    ps3_hle_register_ctx(0xB3AC3478u, "sceNpTrophyGetTrophyUnlockState", hook_NpTrophyGetTrophyUnlockState);
    ps3_hle_register_ctx(0x079F0E87u, "sceNpTrophyGetGameProgress", hook_NpTrophyGetGameProgress);
}

void tj_achievements_init(void) {
    static bool inited = false;
    if (inited) return;
    inited = true;

    /* Load TRP metadata unconditionally (read-only) so query HLE overrides have real
     * trophy names/grades/counts even outside RecompLauncher. */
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
                if (tj_trp::load_trophies_ex(data.data(), got, lang, g_trophies,
                                             &g_game_title, &g_game_detail))
                    fprintf(stderr, "[tj-ach] loaded %u trophies from %s (lang=%d)\n",
                            (unsigned)g_trophies.size(), trp_path.string().c_str(), lang);
            } else {
                fclose(f);
            }
        }
    } else {
        fprintf(stderr, "[tj-ach] TROPHY.TRP not found; query hooks use fallback metadata\n");
    }

    const char* rs = getenv("RL_SESSION");
    const char* tm = getenv("RL_ACH_TEST");
    const bool launcher_session = rs && *rs;
    const bool test_mode = tm && *tm && strcmp(tm, "0") != 0;
    if (!launcher_session && !test_mode) return;

    unsigned defined = 0;
    for (const auto& t : g_trophies) {
        if (t.grade == 'P') continue;   /* SPEC: platinum omitted; completing the list earns Mastered */
        const std::string name = t.name.empty() ? ("Trophy " + std::to_string(t.id)) : t.name;
        rl_ach_native_define(t.id, name.c_str(), t.detail.c_str(), tj_trp::gamerscore_for_grade(t.grade));
        ++defined;
    }

    rl_ach_set_info(nullptr, "1.0.0");
    rl_ach_init("ps3", nullptr, nullptr);
    rl_ach_presence("Playing Tokyo Jungle");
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
        uint32_t last_scene = UINT32_MAX;
        while (!g_stop.load(std::memory_order_relaxed)) {
            rl_ach_frame();
            if (g_earlier_pending.exchange(false, std::memory_order_acq_rel))
                report_earlier_unlocks();
            std::vector<std::pair<uint32_t, int32_t>> scores;
            {
                std::lock_guard<std::mutex> lk(g_pending_mutex);
                scores.swap(g_pending_scores);
            }
            for (const auto& score : scores) {
                rl_ach_presence("Submitting a Tokyo Jungle score");
                rl_ach_lboard(score.first, score.second);
            }
            const uint32_t scene_id = g_scene_id.load(std::memory_order_relaxed);
            if (scene_id != last_scene || !scores.empty()) {
                rl_ach_presence(presence_for_scene(scene_id));
                last_scene = scene_id;
            }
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

void tj_achievements_scene(uint32_t scene_id) {
    g_scene_id.store(scene_id, std::memory_order_relaxed);
}

void tj_achievements_record_score(uint32_t leaderboard_id, int64_t score) {
    if (!g_enabled.load(std::memory_order_relaxed)) return;
    if (score > INT32_MAX) score = INT32_MAX;
    if (score < INT32_MIN) score = INT32_MIN;
    std::lock_guard<std::mutex> lk(g_pending_mutex);
    g_pending_scores.emplace_back(leaderboard_id, (int32_t)score);
}

void tj_achievements_cheat_casual(void) {
    if (!g_enabled.load(std::memory_order_relaxed)) return;
    /* Launcher Casual state is session-sticky; the SDK sends a message per call, so dedup here. */
    static std::atomic<bool> s_sent{false};
    if (s_sent.exchange(true, std::memory_order_acq_rel)) return;
    rl_ach_casual("cheats");
    fprintf(stderr, "[tj-ach] cheat used -> session marked Casual (reason=cheats)\n");
}
