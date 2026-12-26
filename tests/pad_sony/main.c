/* PlayStation pads (patches/ps3recomp/tj-pad-sony.patch): input reports to XInput's layout, and
 * the vibration reports, whose Bluetooth CRC is checked against Windows' own CRC-32. */
#include "pad_sony.c"

static int s_failed;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); s_failed = 1; } } while (0)

/* A report with the controls from byte `at`: sticks, then triggers and buttons in either order. */
static void report(BYTE* r, BYTE id, int at, int full, const BYTE sticks[4], BYTE l2, BYTE r2, const BYTE b[3])
{
    memset(r, 0, 78);
    r[0] = id;
    memcpy(r + at, sticks, 4);
    r[at + (full ? 4 : 7)] = l2;
    r[at + (full ? 5 : 8)] = r2;
    memcpy(r + at + (full ? 7 : 4), b, 3);
}

int main(void)
{
    static const BYTE rest[4] = {128, 128, 128, 128}, ends[4] = {0, 0, 255, 255};
    static const BYTE none[3] = {8, 0, 0};
    static const struct { int ds5; USHORT pid; int bt; BYTE id; int at, full; DWORD n; } kinds[] = {
        {1, 0x0CE6, 0, 0x01, 1, 1, 64},   /* DualSense, USB */
        {1, 0x0DF2, 1, 0x31, 2, 1, 78},   /* DualSense Edge, Bluetooth */
        {1, 0x0CE6, 1, 0x01, 1, 0, 78},   /* DualSense, Bluetooth before the first vibration */
        {0, 0x09CC, 0, 0x01, 1, 0, 64},   /* DualShock 4, USB */
        {0, 0x05C4, 1, 0x11, 3, 0, 78},   /* DualShock 4, Bluetooth */
    };
    static const struct { BYTE b[3]; WORD want; } buttons[] = {
        {{0x28, 0, 0}, XINPUT_GAMEPAD_A}, {{0x48, 0, 0}, XINPUT_GAMEPAD_B},
        {{0x18, 0, 0}, XINPUT_GAMEPAD_X}, {{0x88, 0, 0}, XINPUT_GAMEPAD_Y},
        {{0x00, 0, 0}, XINPUT_GAMEPAD_DPAD_UP}, {{0x02, 0, 0}, XINPUT_GAMEPAD_DPAD_RIGHT},
        {{0x04, 0, 0}, XINPUT_GAMEPAD_DPAD_DOWN}, {{0x06, 0, 0}, XINPUT_GAMEPAD_DPAD_LEFT},
        {{0x07, 0, 0}, XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_UP},
        {{8, 0x01, 0}, XINPUT_GAMEPAD_LEFT_SHOULDER}, {{8, 0x02, 0}, XINPUT_GAMEPAD_RIGHT_SHOULDER},
        {{8, 0x0C, 0}, 0},                /* L2 and R2 count by how far they are in */
        {{8, 0x10, 0}, XINPUT_GAMEPAD_BACK}, {{8, 0x20, 0}, XINPUT_GAMEPAD_START},
        {{8, 0x40, 0}, XINPUT_GAMEPAD_LEFT_THUMB}, {{8, 0x80, 0}, XINPUT_GAMEPAD_RIGHT_THUMB},
        {{8, 0, 0x02}, XINPUT_GAMEPAD_BACK}, {{8, 0, 0x01}, 0},   /* touchpad, PS */
    };
    BYTE r[78];
    XINPUT_GAMEPAD gp;
    for (size_t k = 0; k < sizeof(kinds) / sizeof(kinds[0]); k++) {
        report(r, kinds[k].id, kinds[k].at, kinds[k].full, rest, 0, 0, none);
        CHECK(sony_parse(kinds[k].ds5, kinds[k].pid, kinds[k].bt, r, kinds[k].n, &gp));
        CHECK(!gp.wButtons && !gp.bLeftTrigger && !gp.bRightTrigger);
        CHECK(!gp.sThumbLX && !gp.sThumbLY && !gp.sThumbRX && !gp.sThumbRY);
        report(r, kinds[k].id, kinds[k].at, kinds[k].full, ends, 40, 255, none);
        CHECK(sony_parse(kinds[k].ds5, kinds[k].pid, kinds[k].bt, r, kinds[k].n, &gp));
        CHECK(gp.bLeftTrigger == 40 && gp.bRightTrigger == 255);
        CHECK(gp.sThumbLX == -32768 && gp.sThumbLY == 32767);     /* left, up */
        CHECK(gp.sThumbRX > 32000 && gp.sThumbRY < -32000);       /* right, down */
        for (size_t i = 0; i < sizeof(buttons) / sizeof(buttons[0]); i++) {
            report(r, kinds[k].id, kinds[k].at, kinds[k].full, rest, 0, 0, buttons[i].b);
            CHECK(sony_parse(kinds[k].ds5, kinds[k].pid, kinds[k].bt, r, kinds[k].n, &gp));
            CHECK(gp.wButtons == buttons[i].want);
        }
        CHECK(!sony_parse(kinds[k].ds5, kinds[k].pid, kinds[k].bt, r, 5, &gp));
    }
    report(r, 0x01, 1, 0, rest, 0, 0, none);
    r[31] = 0x04;
    CHECK(!sony_parse(0, 0x0BA0, 0, r, 64, &gp));   /* the USB adapter with no pad */
    CHECK(sony_parse(0, 0x09CC, 0, r, 64, &gp));

    BYTE out[78];
    CHECK(sony_rumble_report(1, 0, 0, 200, 100, out, 48) && out[0] == 0x02 && out[3] == 100 && out[4] == 200);
    CHECK(sony_rumble_report(0, 0, 0, 200, 100, out, 32) && out[0] == 0x05 && out[4] == 100 && out[5] == 200);
    CHECK(!sony_rumble_report(1, 1, 0, 0, 0, out, 77));
    DWORD (NTAPI* crc32)(DWORD, const void*, INT) =
        (DWORD (NTAPI*)(DWORD, const void*, INT))(void*)GetProcAddress(GetModuleHandleW(L"ntdll"), "RtlComputeCrc32");
    CHECK(crc32 != NULL);
    for (int ds5 = 0; ds5 < 2 && crc32; ds5++) {
        BYTE seeded[75] = {0xA2};
        DWORD crc;
        CHECK(sony_rumble_report(ds5, 1, 3, 200, 100, out, 78));
        CHECK(out[0] == (ds5 ? 0x31 : 0x11) && out[ds5 ? 5 : 6] == 100 && out[ds5 ? 6 : 7] == 200);
        memcpy(seeded + 1, out, 74);
        memcpy(&crc, out + 74, 4);
        CHECK(crc == crc32(0, seeded, 75));
    }

    /* The threads start, and a pad that isn't there is simply absent. */
    pad_sony_get(0, &gp);
    Sleep(500);
    CHECK(!pad_sony_get(SONY_PADS, &gp));
    pad_sony_rumble(SONY_PADS, 255, 255);
    printf("pad 0: %s\n", pad_sony_get(0, &gp) ? "connected" : "none");
    if (!s_failed) puts("pad_sony: ok");
    return s_failed;
}
