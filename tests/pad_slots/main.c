/* Which host pad plays as player 1 and gets its vibration (libs/input/cellPad.c), with made-up
 * XInput slots and PlayStation pads. */
#include <windows.h>
#include <xinput.h>

static int  s_xi_on[4], s_sony_on[4];
static WORD s_buttons[4], s_sony_buttons[4];
static int  s_xi_motor[4], s_sony_motor[4];

static DWORD WINAPI fake_get(DWORD i, XINPUT_STATE* st)
{
    if (!s_xi_on[i]) return ERROR_DEVICE_NOT_CONNECTED;
    memset(st, 0, sizeof(*st));
    st->Gamepad.wButtons = s_buttons[i];
    return ERROR_SUCCESS;
}
static DWORD WINAPI fake_set(DWORD i, XINPUT_VIBRATION* v)
{
    if (!s_xi_on[i]) return ERROR_DEVICE_NOT_CONNECTED;
    s_xi_motor[i] = v->wLeftMotorSpeed >> 8;
    return ERROR_SUCCESS;
}
#define XInputGetState fake_get
#define XInputSetState fake_set
#include "cellPad.c"

int pad_sony_get(int i, XINPUT_GAMEPAD* gp)
{
    if (!s_sony_on[i]) return 0;
    memset(gp, 0, sizeof(*gp));
    gp->wButtons = s_sony_buttons[i];
    return 1;
}
void pad_sony_rumble(int i, unsigned char strong, unsigned char weak) { (void)weak; s_sony_motor[i] = strong; }

/* Guest memory: linked in, not used here. */
u8   vm_read8(u64 a) { (void)a; return 0; }
void vm_write8(u64 a, u8 v) { (void)a; (void)v; }
void vm_write16(u64 a, u16 v) { (void)a; (void)v; }
void vm_write32(u64 a, u32 v) { (void)a; (void)v; }

static int s_failed;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); s_failed = 1; } } while (0)

static void poll_and_rumble(u8 large)
{
    pad_state_lock();
    pad_poll_xinput();
    if (s_host_state[0].connected) pad_host_rumble(0, large, 0);
    pad_state_unlock();
}

int main(void)
{
    /* Steam's case: the real pad is in slot 2 and slots 0 and 1 are empty. */
    s_xi_on[2] = 1; s_buttons[2] = XINPUT_GAMEPAD_A;
    poll_and_rumble(200);
    CHECK(s_host_state[0].connected && s_host_state[0].buttons == CELL_PAD_CTRL_CROSS);
    CHECK(!s_host_state[2].connected);
    CHECK(s_xi_motor[2] == 200);
    cellPad_rumble_set(0);              /* Options > Vibration off, and closing the game */
    CHECK(s_xi_motor[2] == 0);
    cellPad_rumble_set(1);

    /* A PlayStation pad next to an Xbox one: nothing changes until it is used... */
    s_sony_on[0] = 1;
    s_buttons[2] = 0;
    poll_and_rumble(100);
    CHECK(!s_host_state[0].buttons && s_xi_motor[2] == 100 && s_sony_motor[0] == 0);
    s_sony_buttons[0] = XINPUT_GAMEPAD_Y;
    poll_and_rumble(100);
    CHECK(!s_host_state[0].buttons);
    Sleep(150);
    poll_and_rumble(100);               /* ...then it is player 1, and the other one's motors stop */
    CHECK(s_host_state[0].buttons == CELL_PAD_CTRL_TRIANGLE && !s_host_state[1].connected);
    CHECK(s_sony_motor[0] == 100 && s_xi_motor[2] == 0);
    s_sony_buttons[0] = 0;
    poll_and_rumble(100);
    CHECK(s_use_sony);                  /* at rest it stays the one in use */
    s_buttons[2] = XINPUT_GAMEPAD_A;
    poll_and_rumble(80);                /* the Xbox one takes over at once */
    CHECK(s_host_state[0].buttons == CELL_PAD_CTRL_CROSS && s_xi_motor[2] == 80 && s_sony_motor[0] == 0);

    /* Steam Input, DS4Windows: the same press on both, a little later on XInput. It never plays twice. */
    for (int k = 0; k < 6; k++) {
        s_sony_buttons[0] = XINPUT_GAMEPAD_A;
        poll_and_rumble(0);
        Sleep(10);
        s_buttons[2] = XINPUT_GAMEPAD_A;
        poll_and_rumble(0);
        CHECK(!s_use_sony && s_host_state[0].buttons == CELL_PAD_CTRL_CROSS && !s_host_state[1].connected);
        Sleep(40);
        poll_and_rumble(0);
        s_sony_buttons[0] = 0;
        poll_and_rumble(0);
        s_buttons[2] = 0;
        poll_and_rumble(0);
        CHECK(!s_use_sony && !s_host_state[0].buttons);
    }

    /* The Xbox pad goes: the PlayStation one is player 1 without waiting, a second one player 2. */
    s_xi_on[2] = 0; s_sony_on[1] = 1; s_sony_buttons[1] = XINPUT_GAMEPAD_X;
    poll_and_rumble(60);
    CHECK(s_use_sony && s_host_state[1].buttons == CELL_PAD_CTRL_SQUARE && s_sony_motor[0] == 60);

    /* An Xbox pad plugged into slot 0 (empty slots are asked once a second) counts when it is used. */
    s_xi_on[0] = 1;
    s_sony_buttons[1] = 0;
    Sleep(1100);
    poll_and_rumble(70);
    CHECK(s_use_sony);
    s_buttons[0] = XINPUT_GAMEPAD_B;
    poll_and_rumble(70);
    CHECK(s_host_state[0].buttons == CELL_PAD_CTRL_CIRCLE && s_xi_motor[0] == 70);
    if (!s_failed) puts("pad_slots: ok");
    return s_failed;
}
