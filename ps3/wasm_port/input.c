#include <string.h>
#include "input.h"

static const char* const pi_names[PI_COUNT] = {
    "Arriba", "Abajo", "Izquierda", "Derecha", "Cruz", "Circulo", "Cuadrado", "Triangulo", "L1", "L2", "L3", "R1", "R2", "R3", "START", "SELECT",
    "Stick izq. arriba", "Stick izq. abajo", "Stick izq. izquierda", "Stick izq. derecha",
    "Stick der. arriba", "Stick der. abajo", "Stick der. izquierda", "Stick der. derecha",
};
const char* in_pi_name(int pi) { return pi >= 0 && pi < PI_COUNT ? pi_names[pi] : "?"; }

unsigned in_stick(int x, int y, int deadzone_pct, int eight_way) {
    int dx = x - 128, dy = y - 128, ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    int thr, up_down, left_right;
    unsigned m = 0;
    if (deadzone_pct < 0) deadzone_pct = 0;
    if (deadzone_pct > 90) deadzone_pct = 90;
    thr = deadzone_pct * 128 / 100;
    /* inside a circle of the dead zone's radius: nothing */
    if (dx * dx + dy * dy <= thr * thr || (ax == 0 && ay == 0)) return 0;
    if (eight_way) {
        /* an axis counts unless the other is more than about 2.4 times it (the eight sectors of 45 degrees, their edges at 22.5) */
        left_right = ay * 12 <= ax * 29 && ax > 0;
        up_down = ax * 12 <= ay * 29 && ay > 0;
        /* both within the ratio: a diagonal; the one far from the other: that axis alone */
        if (ay * 12 < ax * 5) up_down = 0;
        if (ax * 12 < ay * 5) left_right = 0;
    } else {
        left_right = ax >= ay;
        up_down = !left_right;
    }
    if (up_down) m |= dy < 0 ? 1u : 2u;
    if (left_right) m |= dx < 0 ? 4u : 8u;
    return m;
}

void in_step(IN_STATE* st, const IN_PROFILE* p, const PAD_RAW* raw, IN_OUT* out) {
    uint32_t now = 0, prev = st->down[0];
    uint16_t jvs = 0;
    int i;
    memset(out, 0, sizeof *out);
    if (raw && raw->connected) {
        unsigned l = p->stick_on[0] ? in_stick(raw->lx, raw->ly, p->deadzone[0], p->eight_way[0]) : 0;
        unsigned r = p->stick_on[1] ? in_stick(raw->rx, raw->ry, p->deadzone[1], p->eight_way[1]) : 0;
        now = raw->buttons & ((1u << PI_BUTTONS) - 1u);
        now |= (uint32_t)l << PI_LS_UP;
        now |= (uint32_t)r << PI_RS_UP;
    }
    for (i = 0; i < PI_COUNT; i++) {
        if (!(now >> i & 1u)) continue;
        jvs |= p->bind[i].jvs;
        if (!(prev >> i & 1u) && p->bind[i].hotkey) out->events[p->bind[i].hotkey] = 1;
    }
    /* chords: held together long enough, once until let go */
    for (i = 0; i < p->nchord; i++) {
        const IN_CHORD* c = &p->chord[i];
        int a = c->a < 32 && (now >> c->a & 1u), b = c->b == 0xFF || (c->b < 32 && (now >> c->b & 1u));
        if (a && b) {
            if (st->held[i] < 0xFFFF) st->held[i]++;
            if (st->held[i] > c->hold && !st->fired[i]) { st->fired[i] = 1; if (c->hotkey) out->events[c->hotkey] = 1; }
        } else { st->held[i] = 0; st->fired[i] = 0; }
    }
    /* opposite directions together count as neither, as a stick can't give both */
    if ((jvs & (IN_LEFT | IN_RIGHT)) == (IN_LEFT | IN_RIGHT)) jvs &= (uint16_t)~(IN_LEFT | IN_RIGHT);
    if ((jvs & (IN_UP | IN_DOWN)) == (IN_UP | IN_DOWN)) jvs &= (uint16_t)~(IN_UP | IN_DOWN);
    st->down[0] = now;
    out->jvs = jvs;
    out->pressed = now;
}

/* ---- the factory profiles ---- */
#define NFACTORY 3
static IN_PROFILE factory[NFACTORY];
static int factory_made;

static void base_arcade(IN_PROFILE* p, const char* name) {
    memset(p, 0, sizeof *p);
    strncpy(p->name, name, sizeof p->name - 1);
    p->bind[PI_UP].jvs = IN_UP; p->bind[PI_DOWN].jvs = IN_DOWN; p->bind[PI_LEFT].jvs = IN_LEFT; p->bind[PI_RIGHT].jvs = IN_RIGHT;
    p->bind[PI_SQUARE].jvs = IN_B1; p->bind[PI_TRIANGLE].jvs = IN_B2; p->bind[PI_R1].jvs = IN_B3;
    p->bind[PI_CROSS].jvs = IN_B4; p->bind[PI_CIRCLE].jvs = IN_B5; p->bind[PI_R2].jvs = IN_B6;
    p->bind[PI_START].jvs = IN_START;
    p->bind[PI_SELECT].hotkey = HK_COIN;
    /* both sticks are bound to the d-pad, but only the left one is on: a stick is on by choice */
    p->bind[PI_LS_UP].jvs = p->bind[PI_RS_UP].jvs = IN_UP; p->bind[PI_LS_DOWN].jvs = p->bind[PI_RS_DOWN].jvs = IN_DOWN;
    p->bind[PI_LS_LEFT].jvs = p->bind[PI_RS_LEFT].jvs = IN_LEFT; p->bind[PI_LS_RIGHT].jvs = p->bind[PI_RS_RIGHT].jvs = IN_RIGHT;
    p->stick_on[0] = 1; p->stick_on[1] = 0;
    p->chord[0].a = PI_L3; p->chord[0].b = PI_R3; p->chord[0].hotkey = HK_SHOT; p->chord[0].hold = 0;
    p->nchord = 1;
    p->deadzone[0] = p->deadzone[1] = 40;
    p->eight_way[0] = p->eight_way[1] = 1;
}
static void make_factory(void) {
    if (factory_made) return;
    factory_made = 1;
    base_arcade(&factory[0], "Arcade");
    base_arcade(&factory[1], "Sin sticks");
    factory[1].stick_on[0] = 0;
    base_arcade(&factory[2], "Hombros dobles");
    factory[2].bind[PI_L1].jvs = IN_B3; factory[2].bind[PI_L2].jvs = IN_B6;
}
int in_factory_count(void) { return NFACTORY; }
const IN_PROFILE* in_factory(int i) { make_factory(); return i >= 0 && i < NFACTORY ? &factory[i] : &factory[0]; }
