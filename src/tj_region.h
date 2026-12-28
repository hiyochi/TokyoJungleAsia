/* Which Tokyo Jungle release this build is for, and US -> region guest addresses.
 *
 * Hand-written guest addresses in the port are the North American release's (NPUA80523 v1.00).
 * The European (NPEA00275 v1.00) and Asian (NPHA80203 / BCAS20233 v1.00) releases share the
 * program with shifted code and read-only data; TJ_ADDR() gives the address in the release
 * being built. CMake defines TJ_REGION_EU / TJ_REGION_AS for -DTJ_REGION=EU / AS and
 * force-includes this header in the runtime and the game.
 *
 * Same table as scripts/tj_region.py (keep them in step).
 */
#ifndef TJ_REGION_H
#define TJ_REGION_H

#include <stdint.h>
#include <stdlib.h>

#if defined(TJ_REGION_AS)
#define TJ_TITLE_ID "NPHA80203"
/* The Asian binary's embedded save directory prefix is BCAS20233-AUTO- even for NPHA80203. */
#define TJ_SAVE_DIR_PREFIX "BCAS20233-AUTO-"
#define TJ_DEFAULT_LANGUAGE 10 /* CELL_SYSUTIL_LANG_CHINESE_T */
#elif defined(TJ_REGION_EU)
#define TJ_TITLE_ID "NPEA00275"
#define TJ_SAVE_DIR_PREFIX TJ_TITLE_ID "-AUTO-"
/* PS3 system language when the launcher sets none: the European data has no lang/EN (US). */
#define TJ_DEFAULT_LANGUAGE 18 /* CELL_SYSUTIL_LANG_ENGLISH_GB */
#else
#define TJ_TITLE_ID "NPUA80523"
#define TJ_SAVE_DIR_PREFIX TJ_TITLE_ID "-AUTO-"
#define TJ_DEFAULT_LANGUAGE 1  /* CELL_SYSUTIL_LANG_ENGLISH_US */
#endif

static inline uint32_t tj_addr(uint32_t us)
{
#if defined(TJ_REGION_AS)
    static const struct { uint32_t us, as; } exact[] = {
        { 0x003591F8u, 0x003591E0u },
        { 0x0035925Cu, 0x00359244u },
        { 0x003B439Cu, 0x003B42ECu }, /* CheckFlipMode30 */
        { 0x003B43A0u, 0x003B42F0u }, /* Flip30ModeLimitNum */
        { 0x00BCC1E0u, 0x00BCC160u },
        { 0x00BCC308u, 0x00BCC288u },
        { 0x00BCC30Cu, 0x00BCC28Cu },
        { 0x00C0410Cu, 0x00C0408Cu }, /* flip governor mode N (1=60, 2=30) */
        { 0x00C0411Cu, 0x00C0409Cu }, /* flip governor ahead counter */
    };
    for (unsigned i = 0; i < sizeof exact / sizeof exact[0]; i++)
        if (us == exact[i].us) return exact[i].as;
    static const struct { uint32_t lo, hi; int32_t delta; } shifts[] = {
        { 0x00077A28u, 0x000DF7FCu, 52 },
        { 0x000DF7FCu, 0x0010A92Cu, -152 },
        { 0x0010A92Cu, 0x0014F94Cu, -108 },
        { 0x0014F94Cu, 0x00159520u, -460 },
        { 0x00159520u, 0x001A4470u, -516 },
        { 0x001A4470u, 0x001B3134u, -600 },
        { 0x001B3134u, 0x001D0F0Cu, -628 },
        { 0x001D0F0Cu, 0x001E21F4u, -512 },
        { 0x001E21F4u, 0x001E83F4u, -1200 },
        { 0x001E83F4u, 0x001EC6D4u, -1460 },
        { 0x001EC6D4u, 0x001F0598u, -1348 },
        { 0x001F0598u, 0x001F1A98u, -1388 },
        { 0x001F1A98u, 0x001F8C6Cu, -1396 },
        { 0x001F8C6Cu, 0x001F8C90u, -1428 },
        { 0x001F8C90u, 0x00208344u, -1396 },
        { 0x00208344u, 0x00228ED4u, -1380 },
        { 0x00228ED4u, 0x00248F90u, -1396 },
        { 0x00248F90u, 0x00257850u, -1392 },
        { 0x00257850u, 0x00260000u, -1436 },
        { 0x002AE900u, 0x00336268u, -1408 } /* 18 embedded SPU images */
    };
    for (unsigned i = 0; i < sizeof shifts / sizeof shifts[0]; i++)
        if (us >= shifts[i].lo && us < shifts[i].hi)
            return (uint32_t)((int32_t)us + shifts[i].delta);
#elif defined(TJ_REGION_EU)
    /* Inside func_001E7404, which EU rewrote: mapped one by one. */
    if (us == 0x001E9190u) return 0x001E9184u;
    if (us == 0x001E93E8u) return 0x001E9358u;
    static const struct { uint32_t lo, hi; int32_t delta; } shifts[] = {
        { 0x001A1FECu, 0x001CF384u, -0x20 },
        { 0x001CF384u, 0x001D3FE4u, -0x0C },
        { 0x001D3FE4u, 0x001ED6E0u, +0x08 },
        { 0x001ED6E0u, 0x001ED9C8u, -0x0C },
        { 0x001ED9C8u, 0x001F0848u, +0x60 },
        { 0x001F0848u, 0x0029CC60u, +0xD0 },
        /* 0x0029CC60..0x0029D810: a string pool whose entries move by different amounts. */
        { 0x0029D810u, 0x002A2878u, +0xD0 },
        { 0x002A2878u, 0x00336268u, +0x100 },
    };
    for (unsigned i = 0; i < sizeof shifts / sizeof shifts[0]; i++)
        if (us >= shifts[i].lo && us < shifts[i].hi)
            return (uint32_t)((int32_t)us + shifts[i].delta);
#endif
    return us;
}

/* TOC-relative pointer offsets that differ in the Asian data segment (identity for US and EU). */
static inline uint32_t tj_toc_off(uint32_t us_off)
{
#if defined(TJ_REGION_AS)
    switch (us_off) {
    case 0x1308u: return 0x12D0u;
    case 0x1324u: return 0x12ECu;
    case 0x1328u: return 0x12F0u;
    case 0x135Cu: return 0x1324u;
    case 0x1378u: return 0x1340u;
    case 0x08CCu: return 0x08B4u;
    case 0x0C80u: return 0x0C98u;
    default: break;
    }
#endif
    return us_off;
}

#define TJ_ADDR(us) tj_addr(us)
#define TJ_TOC_OFF(us) tj_toc_off(us)

/* The PS3 system language the game sees (CELL_SYSUTIL_SYSTEMPARAM_ID_LANG): TJ_SYSTEM_LANGUAGE
 * from the launcher (0-19, CELL_SYSUTIL_LANG_*), else TJ_DEFAULT_LANGUAGE. */
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"  /* getenv: read once, no reuse */
#endif
static inline int tj_system_language(void)
{
    const char* v = getenv("TJ_SYSTEM_LANGUAGE");
    if (v && *v >= '0' && *v <= '9') {
        int n = atoi(v);
        if (n >= 0 && n <= 19) return n;
    }
    return TJ_DEFAULT_LANGUAGE;
}

/* Confirm button assignment (CELL_SYSUTIL_SYSTEMPARAM_ID_ENTER_BUTTON_ASSIGN):
 * 0 = CIRCLE (Asian default), 1 = CROSS; TJ_ENTER_BUTTON_ASSIGN overrides. */
static inline int tj_enter_button_assign(void)
{
    const char* v = getenv("TJ_ENTER_BUTTON_ASSIGN");
    if (v && (*v == '0' || *v == '1') && v[1] == '\0') return *v - '0';
    return 0;
}
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#endif
