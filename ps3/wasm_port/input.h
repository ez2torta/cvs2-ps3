/*
 * input.h  The controls: a pad's state in, the board's switches (JVS bits) and hotkey events out, through a profile.
 * Portable C (no PS3 headers): the PC tests it with a simulated pad (tests/input_test.c). docs/PLAN-LAUNCHER-MENU.md, F0.
 *
 * Every player has a profile of their own (what each physical input does, the hotkeys, how their sticks read) and a pad.
 * A stick is four more inputs, one a direction (PI_LS_UP...), with its own dead zone, so that "the stick as the d-pad" is a
 * profile whose stick inputs are bound to the d-pad's switches, and any other use is the same table.
 */
#ifndef INPUT_H
#define INPUT_H
#include <stdint.h>

/* the board's switches, as naomi_input.h's JVS_* */
#define IN_START   0x8000u
#define IN_SERVICE 0x4000u
#define IN_UP      0x2000u
#define IN_DOWN    0x1000u
#define IN_LEFT    0x0800u
#define IN_RIGHT   0x0400u
#define IN_B1      0x0200u
#define IN_B2      0x0100u
#define IN_B3      0x0080u
#define IN_B4      0x0040u
#define IN_B5      0x0020u
#define IN_B6      0x0010u

/* the physical inputs of a pad */
enum {
    PI_UP, PI_DOWN, PI_LEFT, PI_RIGHT, PI_CROSS, PI_CIRCLE, PI_SQUARE, PI_TRIANGLE,
    PI_L1, PI_L2, PI_L3, PI_R1, PI_R2, PI_R3, PI_START, PI_SELECT,
    PI_LS_UP, PI_LS_DOWN, PI_LS_LEFT, PI_LS_RIGHT, PI_RS_UP, PI_RS_DOWN, PI_RS_LEFT, PI_RS_RIGHT,
    PI_COUNT
};
#define PI_BUTTONS 16       /* the first 16 are the pad's buttons: one bit each in PAD_RAW.buttons */

/* what a hotkey does (what the program makes of the events; none of these is a switch of the board) */
enum { HK_NONE, HK_COIN, HK_SHOT, HK_DEBUG, HK_SWEEP, HK_MENU, HK_COVER, HK_COUNT };

typedef struct {
    int connected;
    uint32_t buttons;       /* bit PI_* of the buttons */
    uint8_t lx, ly, rx, ry; /* sticks, 0 to 255, about 128 at rest; y grows downward */
} PAD_RAW;

typedef struct { uint16_t jvs; uint8_t hotkey; } IN_BIND;          /* an input gives these switches and, at its press, a hotkey */
typedef struct { uint8_t a, b, hotkey; uint16_t hold; } IN_CHORD;  /* a and b down together (b = 0xFF: a alone) for hold frames */
#define IN_MAX_CHORDS 8

typedef struct {
    char name[17];
    IN_BIND bind[PI_COUNT];
    IN_CHORD chord[IN_MAX_CHORDS];
    uint8_t nchord;
    uint8_t stick_on[2];    /* left and right stick: read at all (by default only the left one) */
    uint8_t deadzone[2];    /* left and right stick: percent of the travel (0 to 90) */
    uint8_t eight_way[2];   /* 1: diagonals too; 0: the stronger axis only */
} IN_PROFILE;

typedef struct {            /* what is kept from a frame to the next */
    uint32_t down[2];       /* the inputs held last frame, as bits of PI_* (0..31) */
    uint16_t held[IN_MAX_CHORDS];
    uint8_t fired[IN_MAX_CHORDS];
    uint8_t hk_down[HK_COUNT];
} IN_STATE;

typedef struct {
    uint16_t jvs;           /* the switches held this frame */
    uint8_t events[HK_COUNT];   /* a hotkey pressed this frame */
    uint32_t pressed;       /* the inputs held now, bits of PI_*, for a screen that shows them */
} IN_OUT;

/* a stick's four direction inputs from its position (0 to 255, 128 at rest), by dead zone and 4 or 8 ways: bit 0 up, 1 down, 2 left, 3 right */
unsigned in_stick(int x, int y, int deadzone_pct, int eight_way);
/* a frame: the pad through the profile */
void in_step(IN_STATE* st, const IN_PROFILE* p, const PAD_RAW* raw, IN_OUT* out);
/* the factory profiles */
int in_factory_count(void);
const IN_PROFILE* in_factory(int i);
const char* in_pi_name(int pi);
#endif
