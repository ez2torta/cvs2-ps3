/* input.c on the PC: the stick's dead zone, the profiles, the hotkeys. cc -Ips3/wasm_port tests/input_test.c ps3/wasm_port/input.c */
#include <stdio.h>
#include <string.h>
#include "input.h"
static int bad;
#define CHECK(c) do { if (!(c)) { printf("FALLA %d: %s\n", __LINE__, #c); bad++; } } while (0)
int main(void) {
    IN_STATE st[2]; IN_OUT o; PAD_RAW r;
    const IN_PROFILE *s = in_factory(0), *a = in_factory(1);
    int i;
    /* dead zone: rest, just inside, just outside */
    CHECK(in_stick(128, 128, 40, 1) == 0);
    CHECK(in_stick(128 + 50, 128, 40, 1) == 0);          /* 50 < 51 (40% of 128) */
    CHECK(in_stick(128 + 60, 128, 40, 1) == 8);          /* right */
    CHECK(in_stick(128 - 100, 128, 40, 1) == 4);
    CHECK(in_stick(128, 128 - 100, 40, 1) == 1);         /* up (y grows downward) */
    CHECK(in_stick(128, 128 + 100, 40, 1) == 2);
    CHECK(in_stick(128 + 90, 128 - 90, 40, 1) == (1 | 8)); /* diagonal */
    CHECK(in_stick(128 + 100, 128 - 20, 40, 1) == 8);     /* mostly right: no diagonal */
    CHECK(in_stick(128 + 90, 128 - 90, 40, 0) != 0 && (in_stick(128 + 90, 128 - 90, 40, 0) & (in_stick(128 + 90, 128 - 90, 40, 0) - 1)) == 0); /* 4-way: one */
    CHECK(in_stick(128 + 20, 128, 0, 1) == 8);           /* 0%: any push */
    CHECK(in_stick(128 + 120, 128, 90, 1) == 8);         /* 90% = 115 of travel: 120 is past it */
    CHECK(in_stick(128 + 110, 128, 90, 1) == 0);
    memset(st, 0, sizeof st);
    memset(&r, 0, sizeof r); r.connected = 1; r.lx = r.ly = r.rx = r.ry = 128;
    in_step(&st[0], a, &r, &o); CHECK(o.jvs == 0);
    /* arcade defaults */
    r.buttons = 1u << PI_SQUARE; in_step(&st[0], a, &r, &o); CHECK(o.jvs == IN_B1);
    r.buttons = 1u << PI_R2 | 1u << PI_UP; in_step(&st[0], a, &r, &o); CHECK(o.jvs == (IN_B6 | IN_UP));
    r.buttons = 1u << PI_START; in_step(&st[0], a, &r, &o); CHECK(o.jvs == IN_START);
    /* coin on SELECT: an event once, at the press */
    r.buttons = 1u << PI_SELECT; in_step(&st[0], a, &r, &o); CHECK(o.events[HK_COIN] == 1);
    in_step(&st[0], a, &r, &o); CHECK(o.events[HK_COIN] == 0);
    /* L1 and L2 do nothing in the default profile (they were the debug keys) */
    r.buttons = 1u << PI_L1 | 1u << PI_L2; in_step(&st[0], a, &r, &o); CHECK(o.jvs == 0 && !o.events[HK_DEBUG] && !o.events[HK_SWEEP]);
    /* L3+R3: the shot, once */
    r.buttons = 1u << PI_L3 | 1u << PI_R3; in_step(&st[0], a, &r, &o); CHECK(o.events[HK_SHOT] == 1);
    in_step(&st[0], a, &r, &o); CHECK(o.events[HK_SHOT] == 0);
    /* the stick as the d-pad, with its dead zone, and the plain profile ignoring it */
    r.buttons = 0; r.lx = 255; in_step(&st[0], s, &r, &o); CHECK(o.jvs == IN_RIGHT);
    in_step(&st[1], a, &r, &o); CHECK(o.jvs == 0);
    r.lx = 128; r.ly = 0; in_step(&st[0], s, &r, &o); CHECK(o.jvs == IN_UP);
    r.lx = 128 + 45; r.ly = 128; in_step(&st[0], s, &r, &o); CHECK(o.jvs == 0);
    r.rx = 255; in_step(&st[0], s, &r, &o); CHECK(o.jvs == 0);   /* the right stick is off by default */
    { IN_PROFILE q = *s; q.stick_on[1] = 1; in_step(&st[0], &q, &r, &o); CHECK(o.jvs == IN_RIGHT); q.stick_on[0] = 0; r.rx = 128; r.lx = 255; in_step(&st[0], &q, &r, &o); CHECK(o.jvs == 0); r.lx = 128 + 45; }
    /* stick and d-pad against each other cancel */
    r.rx = 128; r.lx = 255; r.buttons = 1u << PI_LEFT; in_step(&st[0], s, &r, &o); CHECK(o.jvs == 0);
    /* the two players are independent: other state, other profile */
    { IN_PROFILE p2 = *a; p2.bind[PI_L1].jvs = IN_B2 | IN_B3; p2.bind[PI_LS_LEFT].jvs = IN_LEFT; p2.deadzone[0] = 10; p2.stick_on[0] = 1;
      r.buttons = 1u << PI_L1; r.lx = 128 - 20; in_step(&st[0], a, &r, &o); CHECK(o.jvs == 0);
      in_step(&st[1], &p2, &r, &o); CHECK(o.jvs == (IN_B2 | IN_B3 | IN_LEFT)); }
    /* a pad that isn't there gives nothing */
    r.connected = 0; in_step(&st[0], s, &r, &o); CHECK(o.jvs == 0);
    for (i = 0; i < in_factory_count(); i++) CHECK(in_factory(i)->name[0]);
    printf(bad ? "%d fallos\n" : "input_test: todo bien\n", bad);
    return bad != 0;
}
