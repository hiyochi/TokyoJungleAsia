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
    SetEnvironmentVariableW(L"RECOMPLAUNCHER", NULL);
    SetEnvironmentVariableW(L"RECOMPLAUNCHER_MODE", NULL);
    SetEnvironmentVariableW(L"RECOMPLAUNCHER_DATA", NULL);

    if (!test_versions_and_parsers()) return 1;
    printf("PASS version comparison, JSON/SHA256SUMS parsers and CNG SHA-256\n");
    if (!test_guards_and_transactions(work)) return 1;
    printf("PASS install guards and transactional apply/rollback\n");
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

    printf("OK all launcher update tests passed\n");
    return 0;
}
