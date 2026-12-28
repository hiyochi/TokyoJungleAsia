/* In-game Cheat menu (F3) backend.
 *
 * Owns the session-only cheat toggles and applies them to guest memory using
 * the runtime's bounds-checked big-endian vm_read / vm_write helpers. Values
 * are deliberately not persisted to launcher.ini or saves: every run starts
 * with all cheats Off. The F3 page itself lives in libs/input/cellPad.c
 * (patches/ps3recomp/tj-cheat-menu.patch).
 */
#ifndef TJ_CHEATS_H
#define TJ_CHEATS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    TJ_CHEAT_INF_HP = 0,       /* keep current HP topped to max HP */
    TJ_CHEAT_NO_HUNGER,        /* stomach gauge top-up (NeverSubFood stays 0!) */
    TJ_CHEAT_INF_STAMINA,      /* NeverStaminaOut flag */
    TJ_CHEAT_STRONG_ATK,       /* StrongMode flag (100,000 base attack damage) */
    TJ_CHEAT_NO_TOXIN,         /* keep toxicity meter at 0 */
    TJ_CHEAT_REFILL_NOW,       /* action: refill HP and stomach once */
    TJ_CHEAT_MOVE_SPEED,       /* 0..10 -> 1.0x..2.0x player movement speed */
    TJ_CHEAT_COUNT
};

void tj_cheats_init(void);
void tj_cheats_shutdown(void);

/* Testable state/apply API (the F3 page binds its own get/set thunks to it). */
int  tj_cheat_value(int index);
int  tj_cheat_set_value(int index, int v);   /* 1 ok, -1 invalid/unavailable */
void tj_cheats_apply_once(void);

#ifdef __cplusplus
}
#endif

#ifdef __cplusplus
/* Called by the post-lift C++ movement hook (func_0006A4EC at loc_0006A660):
 * plain C++ linkage, like tj_prompt_rewrite_job / tj_font_requests_pending. */
extern "C++" float tj_move_speed_mult(uint32_t actor_ea);
#endif

#endif /* TJ_CHEATS_H */
