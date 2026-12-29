/* Tests for tools/launcher/launcher.c's release version check and self-update.
 * Built by #including launcher.c with its GUI entry point renamed, like test_launcher_iso.c.
 * Python's test_launcher_update.py starts a local HTTP server on 127.0.0.1 with tiny fake
 * release zips and passes its base URL in TJ_UPDATE_TEST_BASE_URL.
 */
#define wWinMain tj_launcher_wWinMain
#include "../tools/launcher/launcher.c"
#undef wWinMain

#include <stdio.h>

#define CHECK(cond) do { \
    if (!(cond)) { \
        printf("FAIL line %d: %s\n", __LINE__, #cond); \
        fflush(stdout); \
        return 0; \
    } \
} while (0)

static void to_wide(const char* s, wchar_t* out, size_t cap) {
    MultiByteToWideChar(CP_UTF8, 0, s, -1, out, (int)cap);
}

static void wjoin(const wchar_t* a, const wchar_t* b, wchar_t* out) {
    path_join_cap(out, MAXP, a, b);
}

static int write_file_w(const wchar_t* path, const char* text) {
    return write_small_ascii(path, text);
}

static int write_file_in(const wchar_t* dir, const wchar_t* rel, const char* text) {
    wchar_t p[MAXP], parent[MAXP];
    wcsncpy(parent, dir, MAXP - 1); parent[MAXP - 1] = 0;
    wchar_t full[MAXP];
    wjoin(dir, rel, full);
    wcsncpy(parent, full, MAXP - 1); parent[MAXP - 1] = 0;
    wchar_t* slash = wcsrchr(parent, L'\\');
    if (slash) *slash = 0;
    make_dirs_w(parent);
    wcsncpy(p, full, MAXP - 1); p[MAXP - 1] = 0;
    return write_file_w(p, text);
}

static int file_text_eq(const wchar_t* dir, const wchar_t* rel, const char* want) {
    wchar_t p[MAXP];
    char buf[4096];
    wjoin(dir, rel, p);
    HANDLE f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    DWORD got = 0;
    BOOL ok = ReadFile(f, buf, sizeof buf - 1, &got, NULL);
    CloseHandle(f);
    if (!ok) return 0;
    buf[got] = 0;
    return strcmp(buf, want) == 0;
}

static void make_fake_bundle_tree(const wchar_t* root, int old_files) {
    make_dirs_w(root);
    if (old_files) {
        write_file_in(root, L"TokyoJungle.exe", "OLD_LAUNCHER");
        write_file_in(root, L"recomplauncher.json", "OLD_JSON");
        write_file_in(root, L"LICENSE", "OLD_LICENSE");
        write_file_in(root, L"THIRD-PARTY.txt", "OLD_THIRDPARTY");
        write_file_in(root, L"version.txt", "v0.0.1\r\n");
        write_file_in(root, L"source\\old-only.txt", "OLD_SOURCE");
        write_file_in(root, L"source\\tokyojungle\\scripts\\tj_build_all.ps1", "old script");
        write_file_in(root, L"tools\\zig\\zig.exe", "OLD_ZIG");
    } else {
        write_file_in(root, L"source\\tokyojungle\\scripts\\tj_build_all.ps1", "script");
        write_file_in(root, L"source\\ps3recomp\\.keep", "1");
        write_file_in(root, L"tools\\zig\\zig.exe", "zig");
    }
    /* User-owned data that self-update must never touch. */
    write_file_in(root, L"launcher.ini", "[launcher]\r\nui_lang=zh\r\ndont_ask=1\r\n");
    write_file_in(root, L"engine\\version.txt", "engine-commit");
    write_file_in(root, L"engine\\savedata\\slot1.sav", "SAVE-DATA");
    write_file_in(root, L"gamedata\\copy\\USRDIR\\EBOOT.BIN", "EBOOT");
    write_file_in(root, L"Tokyo Jungle.iso", "USER-ISO");
    write_file_in(root, L"UP9000-NPUA80523_00-TOKYOJUNGLE00001.rap", "RAP");
}

static void make_extract_tree(const wchar_t* dir, int complete) {
    make_dirs_w(dir);
    write_file_in(dir, L"TokyoJungle.exe", "NEW_LAUNCHER");
    write_file_in(dir, L"recomplauncher.json", "NEW_JSON");
    if (complete) write_file_in(dir, L"LICENSE", "NEW_LICENSE");
    write_file_in(dir, L"THIRD-PARTY.txt", "NEW_THIRDPARTY");
    write_file_in(dir, L"version.txt", "v9.9.9\n");
    write_file_in(dir, L"source\\tokyojungle\\scripts\\tj_build_all.ps1", "new script");
    write_file_in(dir, L"source\\new-in-source.txt", "NEW_SOURCE");
    write_file_in(dir, L"tools\\zig\\zig.exe", "NEW_ZIG");
    write_file_in(dir, L"source\\ps3recomp\\.keep", "2");
}

static int user_data_intact(const wchar_t* root) {
    return file_text_eq(root, L"launcher.ini", "[launcher]\r\nui_lang=zh\r\ndont_ask=1\r\n") &&
           file_text_eq(root, L"engine\\version.txt", "engine-commit") &&
           file_text_eq(root, L"engine\\savedata\\slot1.sav", "SAVE-DATA") &&
           file_text_eq(root, L"gamedata\\copy\\USRDIR\\EBOOT.BIN", "EBOOT") &&
           file_text_eq(root, L"Tokyo Jungle.iso", "USER-ISO") &&
           file_text_eq(root, L"UP9000-NPUA80523_00-TOKYOJUNGLE00001.rap", "RAP");
}

static int test_versions_and_parsers(void) {
    CHECK(update_compare_versions("v0.2.0", "v0.1.9") > 0);
    CHECK(update_compare_versions("v0.10.0", "v0.2.0") > 0);
    CHECK(update_compare_versions("0.2.0", "v0.10.0") < 0);
    CHECK(update_compare_versions("1.2.3", "v1.2.3") == 0);
    CHECK(update_compare_versions("v1.2", "v1.2.0") == 0);
    CHECK(update_compare_versions("v0.2.0-rc.1", "v0.2.0") < 0);
    CHECK(update_compare_versions("v0.2.0", "v0.2.0-rc.1") > 0);
    CHECK(update_compare_versions("v0.2.0-alpha.2", "v0.2.0-alpha.10") < 0);
    CHECK(update_compare_versions("v0.2.0-alpha.1", "v0.2.0-alpha.1.1") < 0);
    CHECK(update_compare_versions("v0.2.0+build5", "v0.2.0+build9") == 0);
    CHECK(update_compare_versions("v0.1.1", "v0.1.1") == 0);

    CHECK(update_valid_tag("v0.2.0"));
    CHECK(update_valid_tag("0.2.0-rc.1"));
    CHECK(!update_valid_tag(""));
    CHECK(!update_valid_tag("."));
    CHECK(!update_valid_tag("..v1"));
    CHECK(!update_valid_tag("v1.0/../../x"));
    CHECK(!update_valid_tag("v1.0\\x"));
    CHECK(!update_valid_tag("v1.0\"x"));
    CHECK(!update_valid_tag("v1.0 tag"));
    CHECK(!update_valid_tag("versiontagwithoutdigits"));

    const char* sums =
        "0000000000000000000000000000000000000000000000000000000000000000  other.zip\r\n"
        "ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789  TokyoJungle-Recomp-v0.2.0-Windows-x64.zip\r\n"
        "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef *binary.zip\n";
    char hex[65];
    CHECK(update_parse_sha256_sums(sums, strlen(sums), "TokyoJungle-Recomp-v0.2.0-Windows-x64.zip", hex));
    CHECK(!strcmp(hex, "abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789"));
    CHECK(update_parse_sha256_sums(sums, strlen(sums), "binary.zip", hex));
    CHECK(!update_parse_sha256_sums(sums, strlen(sums), "missing.zip", hex));
    CHECK(!update_parse_sha256_sums("abc  x.zip", 10, "x.zip", hex));

    /* Realistic JSON: assets array appears BEFORE tag_name and contains nested objects. */
    const char* json =
        "{ \"assets\": ["
        "  {\"name\": \"TokyoJungle-Recomp-v9.8.7-Windows-x64.zip.txt\", \"uploader\": {\"login\": \"a\\\"b\", \"ids\": [1, 2, {\"x\": \"}\"}]},"
        "   \"browser_download_url\": \"https://github.com/hiyochi/TokyoJungleAsia/releases/download/v9.8.7/decoy.zip\"},"
        "  {\"name\": \"SHA256SUMS.txt\", \"browser_download_url\": \"https://github.com/hiyochi/TokyoJungleAsia/releases/download/v9.8.7/SHA256SUMS.txt\"},"
        "  {\"name\": \"TokyoJungle-Recomp-v9.8.7-Windows-x64.zip\", \"browser_download_url\": \"https://github.com/hiyochi/TokyoJungleAsia/releases/download/v9.8.7/TokyoJungle-Recomp-v9.8.7-Windows-x64.zip\"}"
        " ], \"html_url\": \"https://github.com/hiyochi/TokyoJungleAsia/releases/tag/v9.8.7\","
        " \"draft\": false, \"prerelease\": false, \"tag_name\": \"v\\u0039.8.7\", \"body\": \"notes { }\" }";
    UpdateRelease rel;
    CHECK(update_parse_release_json(json, strlen(json), &rel));
    CHECK(!strcmp(rel.tag, "v9.8.7"));
    CHECK(!rel.draft && !rel.prerelease);
    CHECK(!strcmp(rel.sums_url, "https://github.com/hiyochi/TokyoJungleAsia/releases/download/v9.8.7/SHA256SUMS.txt"));
    CHECK(strstr(rel.zip_url, "TokyoJungle-Recomp-v9.8.7-Windows-x64.zip") != NULL);

    const char* bad_json = "{\"tag_name\":\"../../escape\",\"assets\":[]}";
    CHECK(!update_parse_release_json(bad_json, strlen(bad_json), &rel));
    const char* no_sums = "{\"tag_name\":\"v1.2.3\",\"assets\":[{\"name\":\"other.zip\",\"browser_download_url\":\"https://github.com/x\"}]}";
    CHECK(!update_parse_release_json(no_sums, strlen(no_sums), &rel));

    /* Known SHA-256 vectors through Windows CNG. */
    wchar_t dir[MAXP], f[MAXP];
    wchar_t wtmp[MAXP];
    GetTempPathW(MAXP, wtmp);
    wjoin(wtmp, L"tj-update-sha-test", dir);
    make_dirs_w(dir);
    write_file_in(dir, L"abc.txt", "abc");
    wjoin(dir, L"abc.txt", f);
    char digest[65];
    CHECK(update_sha256_file(f, digest, NULL, NULL, NULL, 0, 100) == 1);
    CHECK(!strcmp(digest, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    write_file_in(dir, L"empty.txt", "");
    wjoin(dir, L"empty.txt", f);
    CHECK(update_sha256_file(f, digest, NULL, NULL, NULL, 0, 100) == 1);
    CHECK(!strcmp(digest, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
    wjoin(dir, L"missing.txt", f);
    CHECK(update_sha256_file(f, digest, NULL, NULL, NULL, 0, 100) == 0);
    remove_tree_w(dir);
    return 1;
}

static int test_guards_and_transactions(const wchar_t* work) {
    SetEnvironmentVariableW(L"TJ_UPDATE_ALLOW_LOCAL_HTTP", L"0");
    wchar_t root[MAXP];
    wjoin(work, L"guard_bundle", root);
    make_fake_bundle_tree(root, 0);
    SetEnvironmentVariableW(L"RECOMPLAUNCHER", NULL);
    SetEnvironmentVariableW(L"RECOMPLAUNCHER_VERSION", NULL);
    SetEnvironmentVariableW(L"RECOMPLAUNCHER_MODE", NULL);
    SetEnvironmentVariableW(L"RECOMPLAUNCHER_DATA", NULL);
    CHECK(update_can_self_update(root) == 1);

    wchar_t gitdir[MAXP];
    wjoin(root, L".git", gitdir);
    make_dirs_w(gitdir);
    CHECK(update_can_self_update(root) == 0);   /* git checkout: Git owns updates */
    RemoveDirectoryW(gitdir);

    SetEnvironmentVariableW(L"RECOMPLAUNCHER", L"1");
    CHECK(update_can_self_update(root) == 0);
    SetEnvironmentVariableW(L"RECOMPLAUNCHER", NULL);
    SetEnvironmentVariableW(L"RECOMPLAUNCHER_MODE", L"bigpicture");
    CHECK(update_can_self_update(root) == 0);
    SetEnvironmentVariableW(L"RECOMPLAUNCHER_MODE", NULL);
    SetEnvironmentVariableW(L"RECOMPLAUNCHER_DATA", L"C:\\rl-data");
    CHECK(update_can_self_update(root) == 0);
    SetEnvironmentVariableW(L"RECOMPLAUNCHER_DATA", NULL);

    /* URL policy: loopback cleartext only accepted while explicit local test env is on. */
    CHECK(!release_asset_url_allowed("http://127.0.0.1:1/a.zip"));
    CHECK(!release_asset_url_allowed("http://evil.example/a.zip"));
    CHECK(release_asset_url_allowed("https://github.com/hiyochi/TokyoJungleAsia/releases/download/v1/a.zip"));
    SetEnvironmentVariableW(L"TJ_UPDATE_ALLOW_LOCAL_HTTP", L"1");
    CHECK(release_asset_url_allowed("http://127.0.0.1:12345/a.zip"));
    SetEnvironmentVariableW(L"TJ_UPDATE_ALLOW_LOCAL_HTTP", L"0");
    CHECK(!release_asset_url_allowed("http://127.0.0.1:12345/a.zip"));

    /* 1) Successful transactional replacement preserves user data. */
    wchar_t live1[MAXP], ex1[MAXP], bk1[MAXP], err[1024];
    wjoin(work, L"apply_ok_live", live1);
    wjoin(work, L"apply_ok_extract", ex1);
    wjoin(work, L"apply_ok_backup", bk1);
    make_fake_bundle_tree(live1, 1);
    make_extract_tree(ex1, 1);
    CHECK(update_apply_staged(live1, ex1, bk1, "v9.9.9", err, 1024) == 1);
    CHECK(file_text_eq(live1, L"TokyoJungle.exe", "NEW_LAUNCHER"));
    CHECK(file_text_eq(live1, L"recomplauncher.json", "NEW_JSON"));
    CHECK(file_text_eq(live1, L"source\\new-in-source.txt", "NEW_SOURCE"));
    CHECK(!file_text_eq(live1, L"source\\old-only.txt", "OLD_SOURCE"));
    wchar_t oldp[MAXP];
    wjoin(live1, L"source\\old-only.txt", oldp);
    CHECK(!path_is_file(oldp));
    CHECK(file_text_eq(live1, L"version.txt", "v9.9.9\r\n"));
    CHECK(user_data_intact(live1));
    wjoin(bk1, L"INCOMPLETE_APPLY", oldp);
    CHECK(!path_is_file(oldp));   /* committed transaction clears recovery marker */

    /* 2) Mid-swap failure on item #5 rolls back dirs and files already replaced. */
    wchar_t live2[MAXP], ex2[MAXP], bk2[MAXP], locked[MAXP];
    wjoin(work, L"apply_rb_live", live2);
    wjoin(work, L"apply_rb_extract", ex2);
    wjoin(work, L"apply_rb_backup", bk2);
    make_fake_bundle_tree(live2, 1);
    make_extract_tree(ex2, 1);
    wjoin(live2, L"THIRD-PARTY.txt", locked);
    HANDLE lock = CreateFileW(locked, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(lock != INVALID_HANDLE_VALUE);   /* no FILE_SHARE_DELETE: rename must fail */
    int ok = update_apply_staged(live2, ex2, bk2, "v9.9.9", err, 1024);
    CloseHandle(lock);
    CHECK(ok == 0);
    CHECK(file_text_eq(live2, L"TokyoJungle.exe", "OLD_LAUNCHER"));
    CHECK(file_text_eq(live2, L"recomplauncher.json", "OLD_JSON"));
    CHECK(file_text_eq(live2, L"source\\old-only.txt", "OLD_SOURCE"));
    CHECK(file_text_eq(live2, L"tools\\zig\\zig.exe", "OLD_ZIG"));
    CHECK(file_text_eq(live2, L"version.txt", "v0.0.1\r\n"));
    CHECK(user_data_intact(live2));
    wjoin(bk2, L"INCOMPLETE_APPLY", locked);
    CHECK(!path_is_file(locked)); /* fully rolled-back transaction clears recovery marker */

    /* 3) Incomplete staged tree fails preflight without touching live root. */
    wchar_t live3[MAXP], ex3[MAXP], bk3[MAXP];
    wjoin(work, L"apply_pre_live", live3);
    wjoin(work, L"apply_pre_extract", ex3);
    wjoin(work, L"apply_pre_backup", bk3);
    make_fake_bundle_tree(live3, 1);
    make_extract_tree(ex3, 0);   /* no LICENSE */
    CHECK(update_apply_staged(live3, ex3, bk3, "v9.9.9", err, 1024) == 0);
    CHECK(file_text_eq(live3, L"TokyoJungle.exe", "OLD_LAUNCHER"));
    CHECK(file_text_eq(live3, L"source\\old-only.txt", "OLD_SOURCE"));
    return 1;
}

static void json_escape_str(const char* in, char* out, size_t cap) {
    size_t n = 0;
    if (!cap) return;
    for (const unsigned char* p = (const unsigned char*)in; *p; p++) {
        if (n + 7 >= cap) break;
        if (*p == '\\' || *p == '"') { out[n++] = '\\'; out[n++] = (char)*p; }
        else if (*p < 0x20) { int w = snprintf(out + n, cap - n, "\\u%04x", *p); n += (size_t)(w > 0 ? w : 0); }
        else out[n++] = (char)*p;
    }
    out[n] = 0;
}

/* Write a library.json shaped like RecompLauncher (BTreeMap in "installed").
 * mode 0: backslash paths; 1: forward slashes + trailing slash; 2: \\?\ prefix; 3: corrupt.
 * nested_only_root is placed only inside nested fields (must never match a root path). */
static int write_library_fixture(const wchar_t* lib_path, const wchar_t* listed_root,
                                 const wchar_t* nested_only_root, int mode) {
    wchar_t parent[MAXP];
    wcsncpy(parent, lib_path, MAXP - 1); parent[MAXP - 1] = 0;
    wchar_t* slash = wcsrchr(parent, L'\\');
    if (slash) *slash = 0;
    make_dirs_w(parent);
    if (mode == 3) return write_file_w(lib_path, "{\"installed\": {\"broken\": [1, 2, {\"path\":");

    char u8a[2048] = { 0 }, u8b[2048] = { 0 };
    WideCharToMultiByte(CP_UTF8, 0, listed_root, -1, u8a, sizeof u8a, NULL, NULL);
    if (nested_only_root) WideCharToMultiByte(CP_UTF8, 0, nested_only_root, -1, u8b, sizeof u8b, NULL, NULL);
    if (!u8b[0]) strcpy(u8b, "D:\\unused-decoy");

    char raw_a[2200];
    if (mode == 2) snprintf(raw_a, sizeof raw_a, "\\\\?\\%s", u8a);
    else strncpy(raw_a, u8a, sizeof raw_a - 1);
    raw_a[sizeof raw_a - 1] = 0;
    if (mode == 1) {
        size_t m = strlen(raw_a);
        for (size_t i = 0; i < m; i++) if (raw_a[i] == '\\') raw_a[i] = '/';
        if (m + 2 < sizeof raw_a) { raw_a[m] = '/'; raw_a[m + 1] = 0; }
    }

    char esc_a[8192], esc_b[8192];
    json_escape_str(raw_a, esc_a, sizeof esc_a);
    json_escape_str(u8b, esc_b, sizeof esc_b);
    char* json = (char*)malloc(40000);
    if (!json) return 0;
    int n = snprintf(json, 40000,
        "{\"format\":4,\"installed\":{"
        "\"aaa-first\":{\"id\":\"aaa-first\",\"repo\":\"someone/else\",\"tag\":\"v1.0\",\"path\":\"C:\\\\OtherGame\"},"
        "\"tokyo\":{\"id\":\"tokyo\",\"repo\":\"hiyochi/TokyoJungleAsia\",\"tag\":\"v0.1.1\","
          "\"files\":[\"TokyoJungle.exe\",\"recomplauncher.json\"],\"path\":\"%s\","
          "\"extra\":{\"path\":\"%s\"},\"arr\":[{\"path\":\"%s\"}]}"
        "},\"settings\":{\"library_dir\":\"C:\\\\Recomp Library\"}}",
        esc_a, esc_b, esc_b);
    int ok = n > 0 && n < 40000 && write_file_w(lib_path, json);
    free(json);
    return ok;
}

static int test_recomp_launcher_ownership(const wchar_t* work) {
    wchar_t libdir[MAXP], libfile[MAXP], rl_root[MAXP], other_root[MAXP], nested_root[MAXP];
    wjoin(work, L"test_appdata\\com.recomplauncher.app", libdir);
    make_dirs_w(libdir);
    wjoin(libdir, L"library.json", libfile);
    wjoin(work, L"rl_ownership_target", rl_root);
    wjoin(work, L"rl_ownership_other", other_root);
    wjoin(work, L"rl_ownership_nested", nested_root);
    make_fake_bundle_tree(rl_root, 0);
    make_fake_bundle_tree(other_root, 0);
    make_fake_bundle_tree(nested_root, 0);
    DeleteFileW(libfile);

    /* Pure path helper: directory boundary and case-insensitive matching. */
    CHECK(path_is_under_folder(L"c:\\recomp library\\game\\sub", L"C:\\Recomp Library"));
    CHECK(!path_is_under_folder(L"C:\\Recomp Library2\\game", L"C:\\Recomp Library"));
    CHECK(!path_is_under_folder(L"C:\\Recomp Library", L"C:\\Recomp Library"));

    CHECK(update_owner_kind(rl_root) == 0 && update_can_self_update(rl_root) == 1);

    /* 1) RecompLauncher child-process environment variables. */
    SetEnvironmentVariableW(L"RECOMPLAUNCHER", L"1");
    CHECK(update_owner_kind(rl_root) == 1 && !update_can_self_update(rl_root));
    SetEnvironmentVariableW(L"RECOMPLAUNCHER", NULL);
    SetEnvironmentVariableW(L"RECOMPLAUNCHER_MODE", L"desktop");   /* desktop mode also sets it */
    CHECK(update_is_recomp_launcher_managed(rl_root));
    SetEnvironmentVariableW(L"RECOMPLAUNCHER_MODE", NULL);
    SetEnvironmentVariableW(L"RECOMPLAUNCHER_VERSION", L"0.5.0");
    CHECK(update_is_recomp_launcher_managed(rl_root));
    SetEnvironmentVariableW(L"RECOMPLAUNCHER_VERSION", NULL);
    SetEnvironmentVariableW(L"RECOMPLAUNCHER_DATA", L"D:\\data");
    CHECK(update_is_recomp_launcher_managed(rl_root));
    SetEnvironmentVariableW(L"RECOMPLAUNCHER_DATA", NULL);

    /* 2) Pending or crashed RecompLauncher swap folder in the game directory. */
    wchar_t swapdir[MAXP];
    wjoin(rl_root, L".recomplauncher-game-update", swapdir);
    make_dirs_w(swapdir);
    CHECK(update_owner_kind(rl_root) == 1);
    RemoveDirectoryW(swapdir);
    CHECK(update_owner_kind(rl_root) == 0);

    /* 3) library.json ownership (covers double-clicking TokyoJungle.exe without env vars). */
    CHECK(write_library_fixture(libfile, rl_root, nested_root, 0));
    CHECK(update_is_recomp_launcher_managed(rl_root));
    CHECK(update_owner_kind(rl_root) == 1 && !update_can_self_update(rl_root));
    CHECK(update_owner_kind(other_root) == 0 && update_can_self_update(other_root));
    CHECK(!update_is_recomp_launcher_managed(nested_root));   /* nested fields never match */

    CHECK(write_library_fixture(libfile, rl_root, NULL, 1));  /* forward slashes + trailing slash */
    CHECK(!same_folder_path(rl_root, other_root));
    CHECK(update_is_recomp_launcher_managed(rl_root));
    CHECK(write_library_fixture(libfile, rl_root, NULL, 2));  /* \\?\C:\... verbatim path */
    CHECK(update_is_recomp_launcher_managed(rl_root));

    /* Non-ASCII (UTF-8) install path as serde_json writes it. */
    wchar_t cjk_root[MAXP];
    wjoin(work, L"玩家下载目录\\游戏副本", cjk_root);
    make_fake_bundle_tree(cjk_root, 0);
    CHECK(write_library_fixture(libfile, cjk_root, NULL, 0));
    CHECK(update_is_recomp_launcher_managed(cjk_root));
    CHECK(update_owner_kind(cjk_root) == 1);

    /* Damaged library.json fails safe (no crash, no false match outside default root). */
    CHECK(write_library_fixture(libfile, NULL, NULL, 3));
    CHECK(!library_file_lists_install(libfile, rl_root));
    CHECK(!update_is_recomp_launcher_managed(rl_root));

    /* 4) Portable RecompLauncher: ancestor has portable.txt and data\\library.json. */
    write_file_in(work, L"portable_rl\\portable.txt", "1");
    wchar_t port_lib[MAXP], port_root[MAXP], port_other[MAXP];
    wjoin(work, L"portable_rl\\data\\library.json", port_lib);
    wjoin(work, L"portable_rl\\games\\tokyo\\app", port_root);
    wjoin(work, L"portable_rl\\games\\other\\app", port_other);
    make_fake_bundle_tree(port_root, 0);
    make_fake_bundle_tree(port_other, 0);
    CHECK(write_library_fixture(port_lib, port_root, NULL, 0));
    CHECK(update_is_recomp_launcher_managed(port_root));
    CHECK(update_owner_kind(port_root) == 1 && !update_can_self_update(port_root));
    CHECK(update_owner_kind(port_other) == 0 && update_can_self_update(port_other));

    /* 5) UI: no Updates button, reflowed bottom row, read-only hint, hard apply guard. */
    CHECK(write_library_fixture(libfile, rl_root, NULL, 0));
    wcsncpy(g_base, rl_root, MAXP - 1); g_base[MAXP - 1] = 0;
    init_version_info();
    g_ui_zh = 0;
    update_idle_status();
    CHECK(!g_update_supported && g_update_owner_kind == 1);
    CHECK(wcscmp(g_upd_status, ui_str_lang(S_UPD_MANAGED_BY_RL, 0)) == 0);
    g_ui_zh = 1;
    update_idle_status();
    CHECK(wcscmp(g_upd_status, ui_str_lang(S_UPD_MANAGED_BY_RL, 1)) == 0);

    g_dpi = 96;
    int old_setup = g_setup, old_langs = g_lang_count, old_4k = g_4k_ok;
    g_lang_count = 0; g_4k_ok = 1;

    g_setup = 0; g_update_owner_kind = 1;
    HWND p1 = CreateWindowExW(0, L"STATIC", L"", WS_OVERLAPPED, 0, 0, S(WIN_W), S(700), NULL, NULL, GetModuleHandleW(NULL), NULL);
    CHECK(p1 != NULL);
    layout(p1);
    CHECK(GetDlgItem(p1, ID_UPDATE) == NULL);
    CHECK(GetDlgItem(p1, ID_SAVES) && GetDlgItem(p1, ID_LOGS) && GetDlgItem(p1, ID_DLC) &&
          GetDlgItem(p1, ID_QUIT) && GetDlgItem(p1, ID_PLAY));
    RECT cr, cr_next;
    GetWindowRect(GetDlgItem(p1, ID_SAVES), &cr); CHECK(cr.right - cr.left == 82);
    GetWindowRect(GetDlgItem(p1, ID_LOGS), &cr); CHECK(cr.right - cr.left == 82);
    GetWindowRect(GetDlgItem(p1, ID_DLC), &cr); CHECK(cr.right - cr.left == 68);
    GetWindowRect(GetDlgItem(p1, ID_QUIT), &cr_next); CHECK(cr.right <= cr_next.left);
    GetWindowRect(GetDlgItem(p1, ID_QUIT), &cr); CHECK(cr.right - cr.left == 92);
    GetWindowRect(GetDlgItem(p1, ID_PLAY), &cr); CHECK(cr.right - cr.left == 140);
    update_refresh_ui(p1);   /* safe with missing ID_UPDATE */
    /* Hard guard: even with g_upd_available forced on, start_update_apply must not act. */
    g_upd_available = 1; g_upd_wnd = NULL; g_building = 0;
    HANDLE prev_ev = g_upd_cancel_event;
    start_update_apply(p1);
    CHECK(g_upd_wnd == NULL && g_upd_cancel_event == prev_ev);
    g_upd_available = 0;
    DestroyWindow(p1);

    g_update_owner_kind = 0;
    HWND p2 = CreateWindowExW(0, L"STATIC", L"", WS_OVERLAPPED, 0, 0, S(WIN_W), S(700), NULL, NULL, GetModuleHandleW(NULL), NULL);
    CHECK(p2 != NULL);
    layout(p2);
    CHECK(GetDlgItem(p2, ID_UPDATE) != NULL);
    CHECK(GetDlgItem(p2, ID_DLC) != NULL);
    GetWindowRect(GetDlgItem(p2, ID_SAVES), &cr); CHECK(cr.right - cr.left == 54);
    GetWindowRect(GetDlgItem(p2, ID_LOGS), &cr); CHECK(cr.right - cr.left == 54);
    GetWindowRect(GetDlgItem(p2, ID_DLC), &cr); CHECK(cr.right - cr.left == 46);
    GetWindowRect(GetDlgItem(p2, ID_UPDATE), &cr); CHECK(cr.right - cr.left == 88);
    GetWindowRect(GetDlgItem(p2, ID_QUIT), &cr_next); CHECK(cr.right <= cr_next.left);
    DestroyWindow(p2);

    g_setup = 1; g_update_owner_kind = 1;
    HWND p3 = CreateWindowExW(0, L"STATIC", L"", WS_OVERLAPPED, 0, 0, S(WIN_W), S(700), NULL, NULL, GetModuleHandleW(NULL), NULL);
    CHECK(p3 != NULL);
    layout(p3);
    CHECK(GetDlgItem(p3, ID_UPDATE) == NULL && GetDlgItem(p3, ID_BUILD) && GetDlgItem(p3, ID_BUILDLOG));
    DestroyWindow(p3);

    g_update_owner_kind = 0;
    HWND p4 = CreateWindowExW(0, L"STATIC", L"", WS_OVERLAPPED, 0, 0, S(WIN_W), S(700), NULL, NULL, GetModuleHandleW(NULL), NULL);
    CHECK(p4 != NULL);
    layout(p4);
    CHECK(GetDlgItem(p4, ID_UPDATE) != NULL);
    DestroyWindow(p4);

    g_setup = old_setup; g_lang_count = old_langs; g_4k_ok = old_4k;
    wcsncpy(g_base, work, MAXP - 1); g_base[MAXP - 1] = 0;
    return 1;
}

typedef struct { int calls, saw_dl, saw_verify, saw_extract, max_pct; } ProgStats;
static void count_progress(int pct, int phase, uint64_t done, uint64_t total, void* ctx) {
    (void)done; (void)total;
    ProgStats* s = (ProgStats*)ctx;
    s->calls++;
    if (pct > s->max_pct && pct <= 100) s->max_pct = pct;
    if (phase == UPD_PHASE_DOWNLOAD) s->saw_dl = 1;
    if (phase == UPD_PHASE_VERIFY) s->saw_verify = 1;
    if (phase == UPD_PHASE_EXTRACT) s->saw_extract = 1;
}

static void cancel_when_big_enough(int pct, int phase, uint64_t done, uint64_t total, void* ctx) {
    (void)pct; (void)total;
    HANDLE* ev = (HANDLE*)ctx;
    if (phase == UPD_PHASE_DOWNLOAD && done >= 256 * 1024) SetEvent(*ev);
}

static void url_from_base(const wchar_t* base_w, const char* suffix, char* out, size_t cap) {
    char b[512];
    WideCharToMultiByte(CP_UTF8, 0, base_w, -1, b, sizeof b, NULL, NULL);
    snprintf(out, cap, "%s%s", b, suffix);
}

static int test_local_http_pipeline(const wchar_t* work) {
    wchar_t base_w[512];
    DWORD n = GetEnvironmentVariableW(L"TJ_UPDATE_TEST_BASE_URL", base_w, 512);
    if (!n || n >= 512) return 1;   /* local server part is optional when run standalone */

    SetEnvironmentVariableW(L"TJ_UPDATE_ALLOW_LOCAL_HTTP", L"1");
    wchar_t api_url[512], redir_api[512], pre_url[512];
    char u8[1024];
    url_from_base(base_w, "/api/releases/latest", u8, sizeof u8);
    to_wide(u8, api_url, 512);
    url_from_base(base_w, "/api/redirect", u8, sizeof u8);
    to_wide(u8, redir_api, 512);
    url_from_base(base_w, "/api/prerelease", u8, sizeof u8);
    to_wide(u8, pre_url, 512);

    SetEnvironmentVariableW(L"TJ_UPDATE_API_URL", api_url);
    UpdateRelease rel;
    wchar_t err[1200];
    CHECK(update_check_latest(NULL, NULL, &rel, err, 1200) == 1);   /* env feed override */
    CHECK(!strcmp(rel.tag, "v9.9.9"));
    CHECK(update_check_latest(redir_api, NULL, &rel, err, 1200) == 1);  /* relative 302 redirect */
    CHECK(!strcmp(rel.tag, "v9.9.9"));
    CHECK(update_check_latest(pre_url, NULL, &rel, err, 1200) == 0);    /* prerelease skipped */

    /* --- 302 tag-page primary path, token scoping and 403 diagnostics --- */
    CHECK(update_attach_token_for(L"api.github.com", WINHTTP_FLAG_SECURE, 1) == 1);
    CHECK(update_attach_token_for(L"api.github.com", 0, 1) == 0);                       /* plain HTTP never */
    CHECK(update_attach_token_for(L"api.github.com", WINHTTP_FLAG_SECURE, 0) == 0);     /* opt disabled */
    CHECK(update_attach_token_for(L"github.com", WINHTTP_FLAG_SECURE, 1) == 0);         /* HTML/downloads */
    CHECK(update_attach_token_for(L"objects.githubusercontent.com", WINHTTP_FLAG_SECURE, 1) == 0);
    CHECK(update_attach_token_for(L"127.0.0.1", 0, 1) == 0);                            /* loopback never */
    CHECK(update_attach_token_for(L"api.github.com.evil.test", WINHTTP_FLAG_SECURE, 1) == 0);
    char tg[64];
    CHECK(update_extract_tag_from_location("https://github.com/hiyochi/TokyoJungleAsia/releases/tag/v1.2.3", tg, 64) && !strcmp(tg, "v1.2.3"));
    CHECK(update_extract_tag_from_location("https://github.com/x/releases/tag/v1.2.3-rc.1?foo=1", tg, 64) && !strcmp(tg, "v1.2.3-rc.1"));
    CHECK(!update_extract_tag_from_location("https://github.com/x/releases/tag/../../etc", tg, 64));
    CHECK(!update_extract_tag_from_location("https://github.com/x/releases/latest", tg, 64));

    wchar_t page_w[512];
    char prefix_n[1024], dlbase_n[1024];
    url_from_base(base_w, "/web/releases/latest", u8, sizeof u8); to_wide(u8, page_w, 512);
    url_from_base(base_w, "/releases/tag/", prefix_n, sizeof prefix_n);
    url_from_base(base_w, "/releases", dlbase_n, sizeof dlbase_n);
    UpdateRelease tagrel;
    memset(&tagrel, 0, sizeof tagrel);
    int tprc = update_check_via_tag_page(page_w, prefix_n, dlbase_n, NULL, &tagrel, err, 1200);
    if (tprc != 1) printf("tag-page fail rc=%d err=[%ls] loc-exp-prefix=[%s]\n", tprc, err, prefix_n);
    CHECK(tprc == 1);
    CHECK(!strcmp(tagrel.tag, "v9.9.9") && !tagrel.draft && !tagrel.prerelease);
    CHECK(strstr(tagrel.zip_url, "/releases/download/v9.9.9/TokyoJungle-Recomp-v9.9.9-Windows-x64.zip") != NULL);
    /* Tag-built URLs download + verify real sums/zip end to end. */
    wchar_t tag_stage[MAXP], tag_extract[MAXP];
    wjoin(work, L"tag_stage", tag_stage);
    CHECK(update_stage_release(tag_stage, &tagrel, NULL, NULL, NULL, tag_extract, MAXP, err, 1200) == 1);

    /* Unexpected redirect target / non-redirect must fail cleanly, cancel propagates -1. */
    url_from_base(base_w, "/web/unexpected", u8, sizeof u8); to_wide(u8, page_w, 512);
    UpdateRelease keep = tagrel;
    CHECK(update_check_via_tag_page(page_w, prefix_n, dlbase_n, NULL, &tagrel, err, 1200) == 0);
    CHECK(!strcmp(tagrel.tag, keep.tag) && !strcmp(tagrel.zip_url, keep.zip_url));
    url_from_base(base_w, "/web/no-redirect", u8, sizeof u8); to_wide(u8, page_w, 512);
    CHECK(update_check_via_tag_page(page_w, prefix_n, dlbase_n, NULL, &tagrel, err, 1200) == 0);
    url_from_base(base_w, "/web/releases/latest", u8, sizeof u8); to_wide(u8, page_w, 512);
    HANDLE ev_cancel = CreateEventW(NULL, TRUE, TRUE, NULL);
    CHECK(update_check_via_tag_page(page_w, prefix_n, dlbase_n, ev_cancel, &tagrel, err, 1200) == -1);
    CloseHandle(ev_cancel);

    /* HTTP 403 surfaces x-ratelimit-remaining and GitHub message, never leaks token. */
    wchar_t w403[512];
    url_from_base(base_w, "/api/ratelimit403", u8, sizeof u8); to_wide(u8, w403, 512);
    HttpGetOpts opts403; memset(&opts403, 0, sizeof opts403); opts403.allow_api_token = 1;
    unsigned char* d403 = NULL; size_t l403 = 0;
    err[0] = 0;
    CHECK(http_get(w403, NULL, 1024 * 1024, &d403, &l403, NULL, NULL, NULL, &opts403, err, 1200) == 0);
    free(d403);
    CHECK(wcsstr(err, L"HTTP 403") != NULL);
    CHECK(wcsstr(err, L"x-ratelimit-remaining=0") != NULL);
    CHECK(wcsstr(err, L"API rate limit exceeded") != NULL);
    CHECK(wcsstr(err, L"ghp_testSecretToken") == NULL);

    /* Full pipeline into a staging dir, then transactional apply into a live root. */
    wchar_t stage[MAXP], live[MAXP], backup[MAXP], extract[MAXP];
    wjoin(work, L"e2e_stage", stage);
    wjoin(work, L"e2e_live", live);
    wjoin(work, L"e2e_backup", backup);
    make_fake_bundle_tree(live, 1);
    CHECK(!strcmp(rel.tag, "v9.9.9"));   /* failed prerelease check must not mutate out */
    ProgStats ps = { 0 };
    int rc = update_stage_release(stage, &rel, NULL, count_progress, &ps,
                                  extract, MAXP, err, 1200);
    if (rc != 1) wprintf(L"stage error: %ls\n", err);
    CHECK(rc == 1);
    CHECK(ps.calls > 5 && ps.saw_dl && ps.saw_verify && ps.saw_extract && ps.max_pct >= 95);
    CHECK(update_apply_staged(live, extract, backup, rel.tag, err, 1200) == 1);
    wchar_t new_ex[MAXP];
    wjoin(live, L"TokyoJungle.exe", new_ex);
    CHECK(path_is_file(new_ex));
    wjoin(live, L"source\\old-only.txt", new_ex);
    CHECK(!path_is_file(new_ex));
    CHECK(file_text_eq(live, L"version.txt", "v9.9.9\r\n"));
    CHECK(user_data_intact(live));

    /* SHA-256 mismatch is rejected before extraction or touching live root. */
    UpdateRelease bad = rel;
    url_from_base(base_w, "/badsum/SHA256SUMS.txt", bad.sums_url, sizeof bad.sums_url);
    wchar_t bad_stage[MAXP], untouched[MAXP], ex_unused[MAXP];
    wjoin(work, L"badsum_stage", bad_stage);
    wjoin(work, L"untouched_live", untouched);
    make_fake_bundle_tree(untouched, 1);
    err[0] = 0;
    CHECK(update_stage_release(bad_stage, &bad, NULL, NULL, NULL, ex_unused, MAXP, err, 1200) == 0);
    CHECK(wcsstr(err, L"SHA-256 mismatch") != NULL);
    CHECK(file_text_eq(untouched, L"TokyoJungle.exe", "OLD_LAUNCHER"));
    CHECK(file_text_eq(untouched, L"source\\old-only.txt", "OLD_SOURCE"));

    /* Incomplete archive fails layout preflight and never touches live root. */
    UpdateRelease incomplete = rel;
    url_from_base(base_w, "/incomplete/package.zip", incomplete.zip_url, sizeof incomplete.zip_url);
    url_from_base(base_w, "/incomplete/SHA256SUMS.txt", incomplete.sums_url, sizeof incomplete.sums_url);
    wchar_t inc_stage[MAXP];
    wjoin(work, L"incomplete_stage", inc_stage);
    err[0] = 0;
    CHECK(update_stage_release(inc_stage, &incomplete, NULL, NULL, NULL, ex_unused, MAXP, err, 1200) == 0);
    CHECK(wcsstr(err, L"missing expected file") != NULL);
    CHECK(file_text_eq(untouched, L"TokyoJungle.exe", "OLD_LAUNCHER"));

    /* Pre-signalled cancel event stops immediately. */
    HANDLE ev = CreateEventW(NULL, TRUE, FALSE, NULL);
    SetEvent(ev);
    wchar_t c_stage[MAXP];
    wjoin(work, L"cancel_stage", c_stage);
    CHECK(update_stage_release(c_stage, &rel, ev, NULL, NULL, ex_unused, MAXP, err, 1200) == -1);
    CloseHandle(ev);
    CHECK(file_text_eq(untouched, L"TokyoJungle.exe", "OLD_LAUNCHER"));

    /* Mid-download cancel triggered from progress callback stops streaming download. */
    HANDLE ev2 = CreateEventW(NULL, TRUE, FALSE, NULL);
    UpdateRelease slow = rel;
    url_from_base(base_w, "/slow/package.zip", slow.zip_url, sizeof slow.zip_url);
    url_from_base(base_w, "/slow/SHA256SUMS.txt", slow.sums_url, sizeof slow.sums_url);
    wchar_t slow_stage[MAXP];
    wjoin(work, L"slow_stage", slow_stage);
    CHECK(update_stage_release(slow_stage, &slow, ev2, cancel_when_big_enough, &ev2,
                               ex_unused, MAXP, err, 1200) == -1);
    CloseHandle(ev2);
    CHECK(file_text_eq(untouched, L"TokyoJungle.exe", "OLD_LAUNCHER"));
    CHECK(file_text_eq(untouched, L"version.txt", "v0.0.1\r\n"));
    return 1;
}

int main(int argc, char** argv) {
    if (argc < 2) { printf("usage: test_launcher_update <workdir>\n"); return 2; }
    wchar_t work[MAXP];
    to_wide(argv[1], work, MAXP);
    make_dirs_w(work);
    wcsncpy(g_base, work, MAXP - 1); g_base[MAXP - 1] = 0;

    /* Sandbox APPDATA so library.json tests never read the developer's real RecompLauncher data. */
    wchar_t saved_appdata[MAXP];
    DWORD saved_appdata_len = GetEnvironmentVariableW(L"APPDATA", saved_appdata, MAXP);
    wchar_t fake_appdata[MAXP];
    wjoin(work, L"test_appdata", fake_appdata);
    make_dirs_w(fake_appdata);
    SetEnvironmentVariableW(L"APPDATA", fake_appdata);

    SetEnvironmentVariableW(L"RECOMPLAUNCHER", NULL);
    SetEnvironmentVariableW(L"RECOMPLAUNCHER_VERSION", NULL);
    SetEnvironmentVariableW(L"RECOMPLAUNCHER_MODE", NULL);
    SetEnvironmentVariableW(L"RECOMPLAUNCHER_DATA", NULL);

    if (!test_versions_and_parsers()) return 1;
    printf("PASS version comparison, JSON/SHA256SUMS parsers and CNG SHA-256\n");
    if (!test_guards_and_transactions(work)) return 1;
    printf("PASS install guards and transactional apply/rollback\n");
    if (!test_recomp_launcher_ownership(work)) return 1;
    printf("PASS RecompLauncher ownership detection (env, swap folder, library.json, portable, CJK paths)\n");
    SetEnvironmentVariableW(L"TJ_UPDATE_ALLOW_LOCAL_HTTP", L"1");
    if (!test_local_http_pipeline(work)) return 1;
    printf("PASS local HTTP check/download/verify/extract/apply, bad hash, incomplete zip and cancel\n");

    /* version.txt fallback when TJ_VERSION wasn't compiled in. */
    wchar_t vdir[MAXP];
    wjoin(work, L"version_fallback", vdir);
    make_dirs_w(vdir);
    write_file_in(vdir, L"version.txt", "v4.5.6\r\n");
    wcsncpy(g_base, vdir, MAXP - 1); g_base[MAXP - 1] = 0;
    init_version_info();
    CHECK(!strcmp(g_version, "v4.5.6"));

    SetEnvironmentVariableW(L"APPDATA", saved_appdata_len && saved_appdata_len < MAXP ? saved_appdata : NULL);
    printf("OK all launcher update tests passed\n");
    return 0;
}
