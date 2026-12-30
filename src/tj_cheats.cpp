#include "tj_cheats.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <thread>

/* ps3recomp bounds-checked big-endian guest memory accessors (ppu_loader.cpp). */
extern "C" {
uint8_t  vm_read8(uint64_t a);
uint32_t vm_read32(uint64_t a);
void     vm_write8(uint64_t a, uint8_t v);
void     vm_write32(uint64_t a, uint32_t v);
}

/* F3 cheat page in libs/input/cellPad.c (patches/ps3recomp/tj-cheat-menu.patch). */
extern "C" int cellPad_overlay_register_cheat(const char* label, const char* help,
                                             const char* const* values, int count,
                                             int (*get)(void), int (*set)(int));
/* Recomp Achievements bridge (C++ linkage, defined in tj_achievements.cpp). */
void tj_achievements_cheat_casual(void);

namespace {

/* ELFv1 TOC base is 0x00359220 in US, EU and AS (see src/tj_region.h). All slots
 * below are negative offsets from r2, which tj_toc_off leaves unchanged in AS
 * and EU. Reading the slot content resolves the release's own global address. */
constexpr uint32_t kTocBase            = 0x00359220u;
constexpr int32_t  kTocArrPlayers      = -0x5bb0;  /* -> player ptr array base */
constexpr int32_t  kTocStrongMode      = -0x59e8;  /* -> StrongMode byte */
constexpr int32_t  kTocNeverStaminaOut = -0x59e0;  /* -> NeverStaminaOut byte */
constexpr int32_t  kTocNeverSubFood    = -0x59d8;  /* -> NeverSubFood byte */

/* Verified player structure fields (P = *(u32*)(player_array + slot*4)):
 *   +0x108 current HP (float)     +0x110 max HP (float)
 *   +0x188 stomach now (float)    +0x18c stomach max (float, derived)
 *   +0x19c toxicity 0..100 (float, 0 = clean) */
constexpr uint32_t kOffHpCur     = 0x108u;
constexpr uint32_t kOffHpMax     = 0x110u;
constexpr uint32_t kOffStomCur   = 0x188u;
constexpr uint32_t kOffStomMax   = 0x18cu;
constexpr uint32_t kOffToxicity  = 0x19cu;

constexpr uint32_t kArrEa = kTocBase - uint32_t(-kTocArrPlayers); /* 0x353670 */

const float kSpeedMults[] = {1.0f, 1.1f, 1.2f, 1.3f, 1.4f, 1.5f, 1.6f, 1.7f, 1.8f, 1.9f, 2.0f};
constexpr int kSpeedSteps = (int)(sizeof(kSpeedMults) / sizeof(kSpeedMults[0]));

std::atomic<int> g_cheat[TJ_CHEAT_COUNT] = {};
std::atomic<bool> g_cheat_dirty{false};
std::atomic<bool> g_stop{false};
std::thread g_worker;
std::atomic<bool> g_started{false};
std::atomic<bool> g_registered{false};

bool in_range(uint32_t v, uint32_t lo, uint32_t hi_excl)
{
    return v >= lo && v < hi_excl;
}

float read_f32(uint32_t ea)
{
    const uint32_t u = vm_read32(ea);
    float f;
    std::memcpy(&f, &u, sizeof(f));
    return f;
}

void write_f32(uint32_t ea, float f)
{
    uint32_t u;
    std::memcpy(&u, &f, sizeof(u));
    vm_write32(ea, u);
}

/* Global debug flags live in .bss and are single-byte booleans (lbz/stb).
 * NeverSubFood is NEVER set to 1: in func_0005BEB8 (0x5BFB8) a non-zero value
 * branches around the normal eat path at 0x5BFF8 and skips `bl 0x4C980`, which
 * subtracts the prey/food amount, so carcasses can be eaten forever. Never
 * Hungry instead keeps NeverSubFood at 0 and only tops up stomach fullness. */
bool write_flag(int32_t toc_off, uint8_t value)
{
    const uint32_t slot_ea = uint32_t(int32_t(kTocBase) + toc_off);
    const uint32_t addr = vm_read32(slot_ea);
    if (!in_range(addr, 0x00300000u, 0x02000000u)) return false;
    const uint8_t cur = vm_read8(addr);
    if (cur > 1) return false;
    if (cur != value) vm_write8(addr, value);
    return true;
}

/* Refills HP and/or stomach only when the values in guest memory look like a
 * live player struct. Never lowers buffed values and never writes on menus
 * (null/stale player pointers). Returns 1 when at least one slot was valid. */
int touch_players(bool hp, bool stomach, bool toxin)
{
    const uint32_t arr = vm_read32(kArrEa);
    if (!in_range(arr, 0x00300000u, 0x02000000u)) return 0;
    int valid = 0;
    for (uint32_t slot = 0; slot < 2u; ++slot) {
        const uint32_t p = vm_read32(arr + slot * 4u);
        if (!in_range(p, 0x00100000u, 0x10000000u) || (p & 3u) != 0) continue;
        ++valid;
        if (hp) {
            const float mx = read_f32(p + kOffHpMax);
            const float cur = read_f32(p + kOffHpCur);
            if (std::isfinite(mx) && mx >= 1.0f && mx <= 1.0e7f &&
                std::isfinite(cur) && cur >= 0.0f && cur < mx) {
                write_f32(p + kOffHpCur, mx);
            }
        }
        if (stomach) {
            const float mx = read_f32(p + kOffStomMax);
            const float cur = read_f32(p + kOffStomCur);
            if (std::isfinite(mx) && mx >= 1.0f && mx <= 1.0e5f &&
                std::isfinite(cur) && cur >= 0.0f && cur < mx) {
                write_f32(p + kOffStomCur, mx);
            }
        }
        if (toxin) {
            const float tox = read_f32(p + kOffToxicity);
            if (std::isfinite(tox) && tox > 0.0f && tox <= 10000.0f) {
                write_f32(p + kOffToxicity, 0.0f);
            }
        }
    }
    return valid;
}

int cheat_get(int index)
{
    if (index < 0 || index >= TJ_CHEAT_COUNT) return 0;
    return g_cheat[index].load(std::memory_order_relaxed);
}

int cheat_set(int index, int v)
{
    if (index < 0 || index >= TJ_CHEAT_COUNT) return -1;
    if (index == TJ_CHEAT_REFILL_NOW) {
        if (v != 0) return -1;
        /* Immediate one-shot refill (works with every toggle left Off). */
        const int ok = touch_players(true, true, false);
        if (ok) g_cheat_dirty.store(true, std::memory_order_relaxed);
        return ok ? 1 : -1;
    }
    if (index == TJ_CHEAT_MOVE_SPEED) {
        if (v < 0 || v >= kSpeedSteps) return -1;
        const int old = g_cheat[index].exchange(v, std::memory_order_relaxed);
        if (old != v) g_cheat_dirty.store(true, std::memory_order_relaxed);
        return 1;
    }
    if (v != 0 && v != 1) return -1;
    const int old = g_cheat[index].exchange(v, std::memory_order_relaxed);
    if (old != v) g_cheat_dirty.store(true, std::memory_order_relaxed);
    /* Never Hungry never uses NeverSubFood (it disables carcass consumption);
     * actively clear it both on enable and disable so stale values never linger. */
    if (index == TJ_CHEAT_NO_HUNGER) {
        write_flag(kTocNeverSubFood, 0);
        return 1;
    }
    if (!v) {
        /* Restore built-in debug flags right away on disable. */
        if (index == TJ_CHEAT_INF_STAMINA) write_flag(kTocNeverStaminaOut, 0);
        if (index == TJ_CHEAT_STRONG_ATK)  write_flag(kTocStrongMode, 0);
    } else {
        /* Apply flag immediately; worker keeps it set across scene resets. */
        if (index == TJ_CHEAT_INF_STAMINA) write_flag(kTocNeverStaminaOut, 1);
        if (index == TJ_CHEAT_STRONG_ATK)  write_flag(kTocStrongMode, 1);
    }
    return 1;
}

int g0(void) { return cheat_get(TJ_CHEAT_INF_HP); }
int s0(int v) { return cheat_set(TJ_CHEAT_INF_HP, v); }
int g1(void) { return cheat_get(TJ_CHEAT_NO_HUNGER); }
int s1(int v) { return cheat_set(TJ_CHEAT_NO_HUNGER, v); }
int g2(void) { return cheat_get(TJ_CHEAT_INF_STAMINA); }
int s2(int v) { return cheat_set(TJ_CHEAT_INF_STAMINA, v); }
int g3(void) { return cheat_get(TJ_CHEAT_STRONG_ATK); }
int s3(int v) { return cheat_set(TJ_CHEAT_STRONG_ATK, v); }
int g4(void) { return cheat_get(TJ_CHEAT_NO_TOXIN); }
int s4(int v) { return cheat_set(TJ_CHEAT_NO_TOXIN, v); }
int g5(void) { return 0; }
int s5(int v) { return cheat_set(TJ_CHEAT_REFILL_NOW, v); }
int g_ms(void) { return cheat_get(TJ_CHEAT_MOVE_SPEED); }
int s_ms(int v) { return cheat_set(TJ_CHEAT_MOVE_SPEED, v); }

} /* namespace */

int tj_cheat_value(int index)
{
    return cheat_get(index);
}

int tj_cheat_set_value(int index, int v)
{
    return cheat_set(index, v);
}

float tj_move_speed_mult(uint32_t actor_ea)
{
    const int idx = g_cheat[TJ_CHEAT_MOVE_SPEED].load(std::memory_order_relaxed);
    if (idx <= 0 || idx >= kSpeedSteps || !actor_ea) return 1.0f;
    const uint32_t arr = vm_read32(kArrEa);
    if (!in_range(arr, 0x00300000u, 0x02000000u)) return 1.0f;
    for (uint32_t slot = 0; slot < 2u; ++slot) {
        const uint32_t p = vm_read32(arr + slot * 4u);
        if (p && p == actor_ea) return kSpeedMults[idx];
    }
    return 1.0f;
}

void tj_cheats_apply_once(void)
{
    if (g_cheat[TJ_CHEAT_INF_STAMINA].load(std::memory_order_relaxed))
        write_flag(kTocNeverStaminaOut, 1);
    if (g_cheat[TJ_CHEAT_STRONG_ATK].load(std::memory_order_relaxed))
        write_flag(kTocStrongMode, 1);
    const int no_hunger = g_cheat[TJ_CHEAT_NO_HUNGER].load(std::memory_order_relaxed);
    if (no_hunger) write_flag(kTocNeverSubFood, 0);

    const int hp = g_cheat[TJ_CHEAT_INF_HP].load(std::memory_order_relaxed);
    const int toxin = g_cheat[TJ_CHEAT_NO_TOXIN].load(std::memory_order_relaxed);
    if (hp || no_hunger || toxin)
        touch_players(hp != 0, no_hunger != 0, toxin != 0);

    /* Emit from the worker thread only; tj_achievements_cheat_casual() dedups per session. */
    if (g_cheat_dirty.exchange(false, std::memory_order_acq_rel))
        tj_achievements_cheat_casual();
}

void tj_cheats_init(void)
{
    if (!g_registered.exchange(true)) {
        static const char* const off_on[] = {"Off", "On"};
        static const char* const refill[] = {"Refill"};
        static const char* const speeds[] = {
            "1x", "1.1x", "1.2x", "1.3x", "1.4x", "1.5x", "1.6x", "1.7x", "1.8x", "1.9x", "2x"
        };
        cellPad_overlay_register_cheat("Infinite Health",
            "Restores health to maximum whenever it drops.", off_on, 2, g0, s0);
        cellPad_overlay_register_cheat("Never Hungry",
            "Keeps the hunger gauge full; prey and food are still consumed normally.", off_on, 2, g1, s1);
        cellPad_overlay_register_cheat("Infinite Stamina",
            "Stamina never runs out.", off_on, 2, g2, s2);
        cellPad_overlay_register_cheat("Move Speed",
            "Player running speed multiplier (1x to 2x).", speeds, kSpeedSteps, g_ms, s_ms);
        cellPad_overlay_register_cheat("Strong Attack",
            "Attacks deal massive damage (game Strong Mode).", off_on, 2, g3, s3);
        cellPad_overlay_register_cheat("Zero Toxicity",
            "Keeps the toxicity meter at 0.", off_on, 2, g4, s4);
        cellPad_overlay_register_cheat("Refill Health & Food",
            "Instantly refills health and hunger to full once.", refill, 1, g5, s5);
    }
    if (!g_started.exchange(true)) {
        g_stop.store(false);
        g_worker = std::thread([] {
            while (!g_stop.load(std::memory_order_relaxed)) {
                tj_cheats_apply_once();
                std::this_thread::sleep_for(std::chrono::milliseconds(15));
            }
        });
    }
}

void tj_cheats_shutdown(void)
{
    g_stop.store(true);
    if (g_worker.joinable()) g_worker.join();
    for (int i = 0; i < TJ_CHEAT_COUNT; ++i)
        g_cheat[i].store(0, std::memory_order_relaxed);
    write_flag(kTocNeverSubFood, 0);
    write_flag(kTocNeverStaminaOut, 0);
    write_flag(kTocStrongMode, 0);
    g_started.store(false);
}
