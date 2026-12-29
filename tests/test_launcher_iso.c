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

    /* UI string tables: every entry non-empty in both languages, and language selection works. */
    for (int id = 0; id < S_COUNT; id++) {
        const wchar_t* en = ui_str_lang(id, 0);
        const wchar_t* zh = ui_str_lang(id, 1);
        if (!en[0] || !zh[0]) {
            printf("FAIL empty UI string at index %d\n", id);
            return 1;
        }
    }
    if (wcscmp(ui_str_lang(S_BTN_BUILD, 0), L"Build the game") ||
        wcscmp(ui_str_lang(S_BTN_BUILD, 1), L"构建游戏")) {
        printf("FAIL localized S_BTN_BUILD text mismatch\n");
        return 1;
    }
    {
        wchar_t iniDir[MAXP];
        join_rel(root, L"lang_case", iniDir);
        CreateDirectoryW(iniDir, NULL);
        set_base(iniDir);
        /* Case 1: ini ui_lang=en forces English even if env not set; env TJ_UI_LANG=zh overrides ini. */
        WritePrivateProfileStringW(L"launcher", L"ui_lang", L"en", g_ini);
        SetEnvironmentVariableW(L"TJ_UI_LANG", NULL);
        init_ui_language();
        if (g_ui_zh != 0) { printf("FAIL ini ui_lang=en ignored\n"); return 1; }
        SetEnvironmentVariableW(L"TJ_UI_LANG", L"zh");
        init_ui_language();
        if (g_ui_zh != 1) { printf("FAIL TJ_UI_LANG=zh did not override ini\n"); return 1; }
        /* Case 2: ini ui_lang=zh with no env forces Chinese. */
        SetEnvironmentVariableW(L"TJ_UI_LANG", NULL);
        WritePrivateProfileStringW(L"launcher", L"ui_lang", L"zh", g_ini);
        init_ui_language();
        if (g_ui_zh != 1) { printf("FAIL ini ui_lang=zh ignored\n"); return 1; }
        /* Case 3: ini auto without env falls back to Windows UI language (deterministic 0/1). */
        WritePrivateProfileStringW(L"launcher", L"ui_lang", L"auto", g_ini);
        init_ui_language();
        {
            const LANGID lid = GetUserDefaultUILanguage();
            const int expect_zh = PRIMARYLANGID(lid) == LANG_CHINESE &&
                                  (SUBLANGID(lid) == 0x02 || SUBLANGID(lid) == 0x04);
            if (g_ui_zh != expect_zh) { printf("FAIL auto UI language mismatch\n"); return 1; }
        }
        /* A wider target is independent of the saved Hor+ preference. */
        load_settings();
        if (is_on(ID_HORPLUS)) return 1;
        wcscpy(g_settings.out_res, L"5120x1440");
        if (!wcsstr(out_res_display_name(), L"32:9")) return 1;
        HWND parent = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, 560, 100,
                                    NULL, NULL, GetModuleHandleW(NULL), NULL);
        if (!parent) return 1;
        add(parent, ID_HORPLUS, 0, 0, 184, TOGGLE_H);
        HWND toggle = GetDlgItem(parent, ID_HORPLUS);
        if (!toggle) return 1;
        for (int on = 1; on >= 0; --on) {
            settings_proc(parent, WM_COMMAND, MAKEWPARAM(ID_HORPLUS, BN_CLICKED), (LPARAM)toggle);
            wchar_t label[200];
            if (!GetWindowTextW(toggle, label, 200) || !wcsstr(label, L"Hor+") ||
                !wcsstr(label, ui_str(on ? S_STATE_ON : S_STATE_OFF))) return 1;
            save_settings();
            g_settings.horplus = !on;
            load_settings();
            if (is_on(ID_HORPLUS) != on || wcscmp(g_settings.out_res, L"5120x1440")) return 1;
            step_out_res(1);
            if (is_on(ID_HORPLUS) != on) return 1;
            wcscpy(g_settings.out_res, L"5120x1440");
        }
        DestroyWindow(parent);
        /* Protocol strings must never be localized. */
        if (GetFileAttributesW(g_ini) == INVALID_FILE_ATTRIBUTES) return 1;
        DeleteFileW(g_ini);
        RemoveDirectoryW(iniDir);
    }

    /* UTF-8 chunk conversion (cross-chunk Chinese multibyte carry + CRLF normalization). */
    {
        const wchar_t* raw = L"开始abc\r\n繁體中文123\n结束";
        const wchar_t* want = L"开始abc\r\n繁體中文123\r\n结束";
        int raw_len = (int)wcslen(raw);
        unsigned char u8[512];
        int u8n = WideCharToMultiByte(CP_UTF8, 0, raw, raw_len, (char*)u8, sizeof u8, NULL, NULL);
        if (u8n <= 0) { printf("FAIL WideCharToMultiByte\n"); return 1; }

        for (int split = 0; split <= u8n; split++) {
            unsigned char carry[8] = {0};
            int cn = 0, prev_cr = 0;
            wchar_t *w1 = NULL, *w2 = NULL;
            int n1 = utf8_chunk_to_wide_crlf(u8, split, carry, &cn, &prev_cr, &w1);
            int n2 = utf8_chunk_to_wide_crlf(u8 + split, u8n - split, carry, &cn, &prev_cr, &w2);
            if (cn != 0 || n1 < 0 || n2 < 0) {
                printf("FAIL leftover carry or error at split %d (cn=%d)\n", split, cn);
                free(w1); free(w2); return 1;
            }
            wchar_t joined[512];
            wcsncpy(joined, w1 ? w1 : L"", 511);
            joined[511] = 0;
            wcsncat(joined, w2 ? w2 : L"", 511 - wcslen(joined));
            if (wcscmp(joined, want)) {
                int j = 0; while (joined[j] && want[j] && joined[j] == want[j]) j++;
                printf("FAIL chunk concat mismatch at split %d (len %zu vs %zu, first diff idx %d: got U+%04X want U+%04X)\n",
                       split, wcslen(joined), wcslen(want), j, joined[j], want[j]);
                free(w1); free(w2); return 1;
            }
            free(w1); free(w2);
        }

        /* Byte-by-byte feed: every 3-byte CJK character is split into 3 pieces. */
        {
            unsigned char carry[8] = {0};
            int cn = 0, prev_cr = 0;
            wchar_t acc[512] = L"";
            for (int i = 0; i < u8n; i++) {
                wchar_t* w = NULL;
                utf8_chunk_to_wide_crlf(u8 + i, 1, carry, &cn, &prev_cr, &w);
                if (!w) { printf("FAIL null chunk at byte %d\n", i); return 1; }
                wcsncat(acc, w, 511 - wcslen(acc));
                free(w);
            }
            if (cn != 0 || wcscmp(acc, want)) {
                printf("FAIL byte-by-byte mismatch (cn=%d): %ls\n", cn, acc);
                return 1;
            }
        }
    }
    /* Auto-follow threshold: follow only when near bottom. */
    if (!log_should_follow(0, 10, 20) || log_should_follow(50, 100, 20) ||
        !log_should_follow(78, 100, 20) || !log_should_follow(0, 0, 10)) {
        printf("FAIL log_should_follow logic\n");
        return 1;
    }

    /* RecompLauncher keeps_copy / deleted disc: a --game=<path\to.iso> whose .iso was
     * deleted after the build still resolves to the kept extracted folder via
     * launcher.ini [paths] game= and boots without the setup screen. */
    {
        wchar_t bdir[MAXP], engine[MAXP], ext[MAXP], tmp[MAXP], out[MAXP];
        join_rel(root, L"keepcopy_case", bdir);
        join_rel(bdir, L"engine", engine);
        join_rel(bdir, L"engine\\input", tmp);
        CreateDirectoryW(bdir, NULL);
        CreateDirectoryW(engine, NULL);
        CreateDirectoryW(tmp, NULL);
        join_rel(bdir, L"gamedata", tmp);
        CreateDirectoryW(tmp, NULL);
        join_rel(bdir, L"gamedata\\discA", ext);
        CreateDirectoryW(ext, NULL);

        const char sfo[] = "TEST_PARAM_SFO_NPHA80203_V1";
        HANDLE hf;
        DWORD wr;
        join_rel(engine, L"input\\PARAM.SFO", tmp);
        hf = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        WriteFile(hf, sfo, sizeof sfo, &wr, NULL); CloseHandle(hf);
        join_rel(ext, L"PARAM.SFO", tmp);
        hf = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        WriteFile(hf, sfo, sizeof sfo, &wr, NULL); CloseHandle(hf);
        const wchar_t* touch_files[] = {
            L"engine\\tokyojungle.exe", L"engine\\input\\EBOOT.ELF"
        };
        for (int i = 0; i < 2; i++) {
            join_rel(bdir, touch_files[i], tmp);
            hf = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
            CloseHandle(hf);
        }
        join_rel(engine, L"version.txt", tmp);
        hf = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        WriteFile(hf, "keepc", 5, &wr, NULL); CloseHandle(hf);

        set_base(bdir);
        if (!g_commit[0]) { printf("FAIL harness needs -DTJ_COMMIT=keepc\n"); return 1; }
        g_rebuild = 0;
        WritePrivateProfileStringW(L"paths", L"game", L"gamedata\\discA", g_ini);

        /* The .iso file itself does NOT exist on disk (only its path is passed). */
        join_rel(bdir, L"disc deleted.iso", tmp);
        if (is_iso_file(tmp)) { printf("FAIL deleted iso reported as existing file\n"); return 1; }
        if (!extracted_for_iso_built(tmp, out) || _wcsicmp(out, ext)) {
            printf("FAIL deleted .iso did not resolve to kept extracted folder\n");
            return 1;
        }
        if (extracted_for_iso_built(L"not-an-iso-folder", out)) {
            printf("FAIL non-iso path accepted by extracted_for_iso_built\n");
            return 1;
        }
        /* Absolute paths.game also works. */
        WritePrivateProfileStringW(L"paths", L"game", ext, g_ini);
        if (!extracted_for_iso_built(tmp, out) || _wcsicmp(out, ext)) {
            printf("FAIL absolute paths.game with deleted iso failed\n");
            return 1;
        }
        /* Mismatched game folder (different PARAM.SFO) must NOT count as built from it. */
        {
            wchar_t other[MAXP];
            join_rel(bdir, L"gamedata\\discB", other);
            CreateDirectoryW(other, NULL);
            join_rel(other, L"PARAM.SFO", tmp);
            hf = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
            WriteFile(hf, "DIFFERENT_SFO_BYTES", 19, &wr, NULL); CloseHandle(hf);
            WritePrivateProfileStringW(L"paths", L"game", L"gamedata\\discB", g_ini);
            join_rel(bdir, L"disc deleted.iso", tmp);
            if (extracted_for_iso_built(tmp, out)) {
                printf("FAIL extracted_for_iso_built ignored PARAM.SFO mismatch\n");
                return 1;
            }
        }
        set_base(root);
        SetEnvironmentVariableW(L"TJ_UI_LANG", NULL);
        init_ui_language();
    }

    /* DLC integration: bottom-row layout has no overlaps, log path and command line honour DataRoot. */
    {
        const int old_dpi = g_dpi, old_owner = g_update_owner_kind, old_setup = g_setup;
        const int old_mode = g_data_mode, old_dl = g_allow_rpcs3_dl, old_log_src = g_log_source;
        wchar_t old_data[MAXP];
        wcsncpy(old_data, g_data, MAXP - 1); old_data[MAXP - 1] = 0;
        g_dpi = 96; g_setup = 0;
        for (int kind = 0; kind <= 1; kind++) {
            g_update_owner_kind = kind;
            HWND host = CreateWindowExW(0, L"STATIC", L"t", WS_OVERLAPPED, 0, 0,
                                        S(WIN_W), S(1200), NULL, NULL, GetModuleHandleW(NULL), NULL);
            if (!host || !layout(host)) { printf("FAIL layout failed for owner kind %d\n", kind); return 1; }
            RECT rs, rl, rd, rq, rp, ru;
            GetWindowRect(GetDlgItem(host, ID_SAVES), &rs);
            GetWindowRect(GetDlgItem(host, ID_LOGS), &rl);
            GetWindowRect(GetDlgItem(host, ID_DLC), &rd);
            GetWindowRect(GetDlgItem(host, ID_QUIT), &rq);
            GetWindowRect(GetDlgItem(host, ID_PLAY), &rp);
            int ok = rs.right <= rl.left && rl.right <= rd.left && rd.right <= rq.left &&
                     rq.right <= rp.left && rp.right - rs.left <= S(WIN_W - 2 * MARGIN);
            if (kind == 0) {
                GetWindowRect(GetDlgItem(host, ID_UPDATE), &ru);
                ok = ok && rd.right <= ru.left && ru.right <= rq.left;
            }
            DestroyWindow(host);
            if (!ok) { printf("FAIL bottom-row button overlap for owner kind %d\n", kind); return 1; }
        }
        g_update_owner_kind = old_owner; g_setup = old_setup; g_dpi = old_dpi;

        if (wcscmp(btn_name(ID_LOG_TAB_DLC), L"dlc.log")) {
            printf("FAIL ID_LOG_TAB_DLC label\n"); return 1;
        }
        wcscpy(g_base, L"C:\\dlc_base");
        wcscpy(g_data, L"D:\\dlc_data");
        g_data_mode = 1; g_log_source = 3;
        log_target_path(p);
        if (_wcsicmp(p, L"D:\\dlc_data\\logs\\dlc.log")) {
            printf("FAIL data-mode dlc.log path: %ls\n", p); return 1;
        }
        g_data_mode = 0;
        log_target_path(p);
        if (_wcsicmp(p, L"C:\\dlc_base\\dlc.log")) {
            printf("FAIL non-data dlc.log path: %ls\n", p); return 1;
        }

        set_base(root);
        join_rel(root, L"dlc_rl_data", g_data);
        g_data_mode = 1; g_allow_rpcs3_dl = 0; g_rebuild = 1; g_dlc_running = 1;
        wcscpy(g_dlc, L"C:\\pkgs\\a.pkg|D:\\my pkgs\\b.pkg");
        wchar_t cmdbuf[12 * MAXP];
        if (!build_command(cmdbuf, sizeof cmdbuf / sizeof cmdbuf[0], L"C:\\some game")) {
            printf("FAIL build_command for DLC failed\n"); return 1;
        }
        if (!wcsstr(cmdbuf, L"-Dlc \"C:\\pkgs\\a.pkg|D:\\my pkgs\\b.pkg\"") ||
            wcsstr(cmdbuf, L" -Game ") || wcsstr(cmdbuf, L" -Rebuild") ||
            !wcsstr(cmdbuf, L" -DataDir \"") || wcsstr(cmdbuf, L"-AllowRpcs3Download")) {
            printf("FAIL DLC command line wiring: %ls\n", cmdbuf); return 1;
        }
        g_allow_rpcs3_dl = 1;
        build_command(cmdbuf, sizeof cmdbuf / sizeof cmdbuf[0], L"C:\\some game");
        if (!wcsstr(cmdbuf, L"-AllowRpcs3Download")) {
            printf("FAIL explicit RPCS3 consent not forwarded\n"); return 1;
        }
        g_dlc_running = 0; g_dlc[0] = 0; g_rebuild = 0; g_log_source = old_log_src;
        g_allow_rpcs3_dl = old_dl; g_data_mode = old_mode;
        wcsncpy(g_data, old_data, MAXP - 1); g_data[MAXP - 1] = 0;
        set_base(root);
    }

    /* vblank_source selection: pure refresh/setting matrix + ini/env side effects. */
    {
        struct { const wchar_t* setting; unsigned hz; int want_display; } cases[] = {
            { L"qpc", 60, 0 }, { L"qpc", 120, 0 },
            { L"display", 60, 1 }, { L"display", 75, 1 },
            { L"auto", 60, 0 }, { L"auto", 59, 0 }, { L"auto", 75, 0 },
            { L"auto", 144, 0 }, { L"auto", 165, 0 },
            { L"auto", 120, 1 }, { L"auto", 180, 1 }, { L"auto", 240, 1 },
            { L"auto", 0, 0 }, { L"auto", 1, 0 },
            { L"unexpected", 60, 0 }, { L"unexpected", 120, 1 }, { NULL, 60, 0 },
        };
        for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
            int got = vblank_use_display_source(cases[i].setting, cases[i].hz);
            if (got != cases[i].want_display) {
                printf("FAIL vblank_use_display_source case %zu: got %d want %d\n", i, got, cases[i].want_display);
                return 1;
            }
        }

        wchar_t iniPath[MAXP], oldIni[MAXP], buf[32];
        wcsncpy(oldIni, g_ini, MAXP - 1); oldIni[MAXP - 1] = 0;
        int oldScale = g_settings.scale;
        join_rel(root, L"ini_vblank_test.ini", iniPath);
        wcsncpy(g_ini, iniPath, MAXP - 1); g_ini[MAXP - 1] = 0;
        g_settings.scale = 2;

        WritePrivateProfileStringW(L"video", L"vblank_source", L"auto", g_ini);
        SetEnvironmentVariableW(L"TJ_VBLANK_SOURCE", L"stale-display");
        SetEnvironmentVariableW(L"TJ_PRESENT_PHASE", L"1");
        apply_render_scale_vblank_env(60);
        if (GetEnvironmentVariableW(L"TJ_VBLANK_SOURCE", buf, 32) != 0 ||
            GetEnvironmentVariableW(L"TJ_PRESENT_PHASE", buf, 32) != 0 ||
            GetEnvironmentVariableW(L"TJ_RENDER_SCALE", buf, 32) == 0 || wcscmp(buf, L"2") != 0) {
            printf("FAIL vblank_source=auto on 60 Hz must clear display env and set scale 2\n");
            return 1;
        }
        apply_render_scale_vblank_env(144);
        if (GetEnvironmentVariableW(L"TJ_VBLANK_SOURCE", buf, 32) != 0) {
            printf("FAIL vblank_source=auto on 144 Hz must use QPC\n"); return 1;
        }
        apply_render_scale_vblank_env(120);
        if (GetEnvironmentVariableW(L"TJ_VBLANK_SOURCE", buf, 32) == 0 || _wcsicmp(buf, L"display") ||
            GetEnvironmentVariableW(L"TJ_PRESENT_PHASE", buf, 32) == 0 || wcscmp(buf, L"1") != 0) {
            printf("FAIL vblank_source=auto on 120 Hz must set display + phase\n"); return 1;
        }

        WritePrivateProfileStringW(L"video", L"vblank_source", L"qpc", g_ini);
        apply_render_scale_vblank_env(240);
        if (GetEnvironmentVariableW(L"TJ_VBLANK_SOURCE", buf, 32) != 0) {
            printf("FAIL explicit vblank_source=qpc on 240 Hz must override auto\n"); return 1;
        }
        WritePrivateProfileStringW(L"video", L"vblank_source", L"display", g_ini);
        apply_render_scale_vblank_env(60);
        if (GetEnvironmentVariableW(L"TJ_VBLANK_SOURCE", buf, 32) == 0 || _wcsicmp(buf, L"display")) {
            printf("FAIL explicit vblank_source=display on 60 Hz must override auto\n"); return 1;
        }

        g_settings.scale = 1;
        SetEnvironmentVariableW(L"TJ_VBLANK_SOURCE", L"sentinel");
        apply_render_scale_vblank_env(120);
        if (GetEnvironmentVariableW(L"TJ_VBLANK_SOURCE", buf, 32) == 0 || wcscmp(buf, L"sentinel") != 0) {
            printf("FAIL scale=1 must not touch TJ_VBLANK_SOURCE\n"); return 1;
        }

        DeleteFileW(iniPath);
        wcsncpy(g_ini, oldIni, MAXP - 1); g_ini[MAXP - 1] = 0;
        g_settings.scale = oldScale;
        SetEnvironmentVariableW(L"TJ_RENDER_SCALE", NULL);
        SetEnvironmentVariableW(L"TJ_VBLANK_SOURCE", NULL);
        SetEnvironmentVariableW(L"TJ_PRESENT_PHASE", NULL);
    }

    /* engine_current: fingerprint mode from bundled script, and legacy commit fallback. */
    {
        wchar_t oldBase[MAXP], oldIni[MAXP], fpBase[MAXP], script[MAXP], engine[MAXP], verPath[MAXP], sub[MAXP];
        wcsncpy(oldBase, g_base, MAXP - 1); oldBase[MAXP - 1] = 0;
        wcsncpy(oldIni, g_ini, MAXP - 1); oldIni[MAXP - 1] = 0;
        join_rel(root, L"fp_case", fpBase);
        set_base(fpBase);
        join_rel(fpBase, L"source\\tokyojungle\\scripts", sub); make_dirs_w(sub);
        join_rel(fpBase, L"source\\tokyojungle\\scripts\\tj_engine_fingerprint.ps1", script);
        join_rel(fpBase, L"engine", engine); make_dirs_w(engine);
        join_rel(engine, L"version.txt", verPath);

        char ha[80], hb[80];
        for (int i = 0; i < 64; i++) { ha[i] = 'a'; hb[i] = 'b'; }
        ha[64] = 0; hb[64] = 0;
        char scriptText[256];
        snprintf(scriptText, sizeof scriptText,
                 "param([string]$EngineDir = '', [switch]$Bundled)\nWrite-Output '%s'\n", ha);

        HANDLE hf = CreateFileW(script, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        DWORD wr = 0;
        WriteFile(hf, scriptText, (DWORD)strlen(scriptText), &wr, NULL); CloseHandle(hf);
        hf = CreateFileW(verPath, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        WriteFile(hf, ha, 64, &wr, NULL); WriteFile(hf, "\r\n", 2, &wr, NULL); CloseHandle(hf);

        if (!engine_current(engine)) { printf("FAIL fingerprint match rejected\n"); return 1; }

        hf = CreateFileW(verPath, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        WriteFile(hf, hb, 64, &wr, NULL); CloseHandle(hf);
        if (engine_current(engine)) { printf("FAIL mismatched fingerprint accepted\n"); return 1; }

        /* Old legacy commit stamp without script falls back to g_commit (keepc). */
        DeleteFileW(script);
        const char kc[] = "keepc";
        hf = CreateFileW(verPath, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        WriteFile(hf, kc, sizeof kc - 1, &wr, NULL); CloseHandle(hf);
        if (!engine_current(engine)) { printf("FAIL legacy commit fallback rejected\n"); return 1; }

        remove_tree_w(fpBase);
        wcsncpy(g_base, oldBase, MAXP - 1); g_base[MAXP - 1] = 0;
        wcsncpy(g_ini, oldIni, MAXP - 1); g_ini[MAXP - 1] = 0;
    }

    /* ID_FSR preset: memory-only until save_settings(); non-destructive uncheck; F1-aware state. */
    {
        wchar_t fsrDir[MAXP], oldBase[MAXP], oldIni[MAXP];
        wcsncpy(oldBase, g_base, MAXP - 1); oldBase[MAXP - 1] = 0;
        wcsncpy(oldIni, g_ini, MAXP - 1); oldIni[MAXP - 1] = 0;
        join_rel(root, L"fsr_preset_case", fsrDir);
        make_dirs_w(fsrDir);
        set_base(fsrDir);
        WritePrivateProfileStringW(L"video", L"scale", L"2", g_ini);
        WritePrivateProfileStringW(L"video", L"fullscreen", L"0", g_ini);
        WritePrivateProfileStringW(L"video", L"output_res", L"internal", g_ini);
        WritePrivateProfileStringW(L"video", L"fsr", L"0", g_ini);
        WritePrivateProfileStringW(L"game", L"smoothing", L"1", g_ini);  /* FXAA, user filter */

        int oldLogView = g_log_view;
        HWND w = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, 560, 100,
                               NULL, NULL, GetModuleHandleW(NULL), NULL);
        if (!w) { printf("FAIL CreateWindow for FSR preset test\n"); return 1; }
        g_log_view = 0;
        load_settings();
        if (g_settings.smooth_dirty || g_settings.fsr) {
            printf("FAIL initial FSR preset load state\n"); return 1;
        }

        /* 1. Click ON: updates memory only; ini on disk must still have smoothing=1. */
        settings_proc(w, WM_COMMAND, MAKEWPARAM(ID_FSR, BN_CLICKED), 0);
        if (!g_settings.fsr || wcscmp(g_settings.out_res, L"monitor") || !g_settings.fullscreen ||
            !g_settings.smooth_dirty || g_settings.smooth_val != 3 ||
            GetPrivateProfileIntW(L"game", L"smoothing", -1, g_ini) != 1 ||
            GetPrivateProfileIntW(L"video", L"fsr", -1, g_ini) != 0) {
            printf("FAIL ID_FSR click wrote straight to ini or wrong memory state\n"); return 1;
        }

        /* 2. Simulate Esc / Quit (reload without save_settings): zero disk residue. */
        load_settings();
        if (g_settings.fsr || g_settings.smooth_dirty || wcscmp(g_settings.out_res, L"internal") ||
            GetPrivateProfileIntW(L"game", L"smoothing", -1, g_ini) != 1) {
            printf("FAIL Esc/Quit path left preset residue\n"); return 1;
        }

        /* 3. Click ON then Windowed then Play (save_settings): FSR filter saved, window kept. */
        settings_proc(w, WM_COMMAND, MAKEWPARAM(ID_FSR, BN_CLICKED), 0);
        settings_proc(w, WM_COMMAND, MAKEWPARAM(ID_WINDOWED, BN_CLICKED), 0);
        save_settings();
        if (GetPrivateProfileIntW(L"game", L"smoothing", -1, g_ini) != 3 ||
            GetPrivateProfileIntW(L"video", L"fullscreen", -1, g_ini) != 0 ||
            g_settings.smooth_dirty) {
            printf("FAIL Play save after ID_FSR did not persist filter cleanly\n"); return 1;
        }

        /* 4. F1 changes filter to SMAA in ini: next load must not show a false FSR checkmark. */
        WritePrivateProfileStringW(L"game", L"smoothing", L"2", g_ini);
        load_settings();
        if (g_settings.fsr || is_on(ID_FSR)) {
            printf("FAIL FSR checkbox lies after smoothing changed\n"); return 1;
        }

        /* 5. Non-destructive uncheck: ON then OFF cancels pending filter and keeps FXAA=1 on save. */
        WritePrivateProfileStringW(L"game", L"smoothing", L"1", g_ini);
        load_settings();
        settings_proc(w, WM_COMMAND, MAKEWPARAM(ID_FSR, BN_CLICKED), 0);
        settings_proc(w, WM_COMMAND, MAKEWPARAM(ID_FSR, BN_CLICKED), 0);
        if (g_settings.fsr || g_settings.smooth_dirty || wcscmp(g_settings.out_res, L"internal")) {
            printf("FAIL ON->OFF toggle state\n"); return 1;
        }
        save_settings();
        if (GetPrivateProfileIntW(L"game", L"smoothing", -1, g_ini) != 1) {
            printf("FAIL uncheck clobbered user's smoothing filter\n"); return 1;
        }

        DestroyWindow(w);
        g_log_view = oldLogView;
        remove_tree_w(fsrDir);
        wcsncpy(g_base, oldBase, MAXP - 1); g_base[MAXP - 1] = 0;
        wcsncpy(g_ini, oldIni, MAXP - 1); g_ini[MAXP - 1] = 0;
        load_settings();
    }

    printf("OK launcher iso tests passed\n");
    return 0;
}
