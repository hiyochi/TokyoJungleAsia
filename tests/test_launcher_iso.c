/* Tests for tools/launcher/launcher.c's .iso reading and auto-discovery.
 * Built by including launcher.c with its GUI entry point renamed. */
#define wWinMain tj_launcher_wWinMain
#include "../tools/launcher/launcher.c"
#undef wWinMain

#include <stdio.h>

static int expect_rel(const wchar_t* path, const wchar_t* want, int want_license, int line) {
    const wchar_t* got = game_release(path);
    if ((got == NULL) != (want == NULL) || (got && wcscmp(got, want))) {
        printf("FAIL line %d: game_release wrong id for a test input\n", line);
        return 0;
    }
    if (got && needs_license(got) != want_license) {
        printf("FAIL line %d: needs_license mismatch\n", line);
        return 0;
    }
    return 1;
}

static void set_base(const wchar_t* dir) {
    wcsncpy(g_base, dir, MAXP - 1);
    g_base[MAXP - 1] = 0;
    swprintf(g_ini, MAXP, L"%ls\\launcher.ini", g_base);
}

static void join_rel(const wchar_t* root, const wchar_t* rel, wchar_t* out) {
    swprintf(out, MAXP, L"%ls\\%ls", root, rel);
}

static int check_auto(const wchar_t* root, const wchar_t* dir_rel,
                      const wchar_t* expected_rel, const wchar_t* want_id, int line) {
    wchar_t dir[MAXP], want_path[MAXP], out[MAXP];
    join_rel(root, dir_rel, dir);
    join_rel(root, expected_rel, want_path);
    set_base(dir);
    if (!auto_find_game_input(out)) {
        printf("FAIL line %d: auto_find_game_input found nothing\n", line);
        return 0;
    }
    if (_wcsicmp(out, want_path)) {
        printf("FAIL line %d: auto_find picked wrong candidate\n", line);
        return 0;
    }
    return expect_rel(out, want_id, 0, line);
}

int main(int argc, char** argv) {
    wchar_t root[MAXP], p[MAXP];
    if (argc < 2) return 2;
    MultiByteToWideChar(CP_UTF8, 0, argv[1], -1, root, MAXP);
    if (argc >= 3) {
        wchar_t realIso[MAXP];
        MultiByteToWideChar(CP_UTF8, 0, argv[2], -1, realIso, MAXP);
        if (!expect_rel(realIso, L"BCAS20233", 0, __LINE__)) {
            printf("FAIL real ISO did not read as BCAS20233\n");
            return 1;
        }
    }
    set_base(root);

    join_rel(root, L"as_disc.iso", p);
    if (!expect_rel(p, L"BCAS20233", 0, __LINE__)) return 1;
    if (!is_iso_file(p)) { printf("FAIL is_iso_file on real iso\n"); return 1; }
    normalize_game_dir(p);   /* must not touch .iso paths */
    if (!expect_rel(p, L"BCAS20233", 0, __LINE__)) return 1;

    join_rel(root, L"npha.iso", p);
    if (!expect_rel(p, L"NPHA80203", 0, __LINE__)) return 1;
    join_rel(root, L"us_disc.iso", p);
    if (!expect_rel(p, L"NPUA80523", 1, __LINE__)) return 1;
    join_rel(root, L"eu_disc.iso", p);
    if (!expect_rel(p, L"NPEA00275", 1, __LINE__)) return 1;
    join_rel(root, L"other.iso", p);
    if (!expect_rel(p, NULL, 0, __LINE__)) return 1;
    join_rel(root, L"fake.iso", p);
    if (!expect_rel(p, NULL, 0, __LINE__)) return 1;
    join_rel(root, L"missing.iso", p);
    if (!expect_rel(p, NULL, 0, __LINE__)) return 1;
    if (is_iso_file(p)) { printf("FAIL is_iso_file on missing file\n"); return 1; }

    if (!check_auto(root, L"case_iso_here", L"case_iso_here\\only.iso", L"BCAS20233", __LINE__)) return 1;
    if (!check_auto(root, L"case_parent\\app", L"case_parent\\game.iso", L"NPHA80203", __LINE__)) return 1;
    if (!check_auto(root, L"case_extracted", L"case_extracted\\mygame", L"BCAS20233", __LINE__)) return 1;
    if (!check_auto(root, L"case_gamedata", L"case_gamedata\\gamedata\\disccopy", L"BCAS20233", __LINE__)) return 1;

    /* A deeply nested empty tree whose parent chain (up to root) holds no .iso finds nothing.
     * Note: root itself holds .iso files, so place the tree's grandparent where no iso exists:
     * use an isolated subfolder passed as root-of-g_base's parent. */
    {
        wchar_t base[MAXP], out[MAXP];
        /* Create two nested levels inside a subfolder that has no sibling .iso: g_base's parent
         * is check_auto-free below by using a fresh isolated directory. */
        if (GetEnvironmentVariableW(L"LAUNCHER_ISO_EMPTY_DIR", base, MAXP)) {
            set_base(base);
            if (auto_find_game_input(out)) {
                printf("FAIL auto_find found something in isolated empty tree\n");
                return 1;
            }
        }
    }

    printf("OK launcher iso tests passed\n");
    return 0;
}
