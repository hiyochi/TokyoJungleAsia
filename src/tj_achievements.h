#pragma once

#include <stdint.h>

/* Recomp Achievements bridge (RecompLauncher's achievement system).
 * Uses PS3 native trophies: hooks sceNpTrophyUnlockTrophy / RegisterContext via
 * context-aware HLE registration and passes through to ps3recomp's own handlers.
 * Only activates when RL_SESSION (launched by RecompLauncher) or RL_ACH_TEST is set;
 * standalone runs pay no threads and send no messages. */
void tj_achievements_init(void);
void tj_achievements_register_hle(void);
void tj_achievements_scene(uint32_t scene_id);
void tj_achievements_record_score(uint32_t leaderboard_id, int64_t score);
void tj_achievements_shutdown(void);
