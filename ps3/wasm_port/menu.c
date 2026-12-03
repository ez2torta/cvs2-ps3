#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "menu.h"
#include "ui.h"
#include "frame.h"

#define C_TEXT   RGB(240, 240, 245)
#define C_DIM    RGB(150, 155, 175)
#define C_GOLD   RGB(255, 214, 90)
#define C_GREEN  RGB(110, 220, 130)
#define C_RED    RGB(235, 90, 90)
#define C_PANEL  RGBA(10, 14, 30, 190)
#define C_SEL    RGBA(255, 214, 90, 70)

enum { N_UP = 1, N_DOWN = 2, N_LEFT = 4, N_RIGHT = 8, N_OK = 16, N_BACK = 32, N_START = 64, N_TRI = 128 };
enum { S_MAIN, S_EDIT, S_MAP, S_OPT, S_CRED, S_KEY, S_ADV, S_TRN, S_SES };

static struct {
    const MENU_HOST* h;
    CFG* cfg;
    const char* dir;
    int scr, sel[9], frame, play, done;
    IN_PROFILE cur[2], snap[2];   /* each player's working profile and what it was when loaded */
    int ply;                      /* the player being edited */
    int rom_ok;
    char rom_txt[80];
    uint32_t* covers[2];
    int ncovers;
    /* capture of a button */
    int cap, cap_t, cap_hk; unsigned cap_mask;
    uint32_t cap_prev;
    /* the name keyboard */
    char name[17]; int kx, ky, kret;
    int confirm_del;
    IN_STATE live;                /* the live test of the profile being edited */
    PAD_RAW raw[2];
} M;

static uint32_t cover_a[UI_W * UI_H], cover_b[UI_W * UI_H];
static uint32_t bg[UI_PW * UI_PH];      /* the backdrop: the side-frame art (or the user's marco.png), darkened */

/* ---------- input ---------- */
static unsigned nav_prev, nav_cnt[8];
static unsigned nav_poll(void) {
    unsigned raw = 0, press, i;
    int p;
    for (p = 0; p < 7; p++) {
        PAD_RAW r;
        if (!M.h->pad(p, &r) || !r.connected) continue;
        if (r.buttons >> PI_UP & 1) raw |= N_UP;
        if (r.buttons >> PI_DOWN & 1) raw |= N_DOWN;
        if (r.buttons >> PI_LEFT & 1) raw |= N_LEFT;
        if (r.buttons >> PI_RIGHT & 1) raw |= N_RIGHT;
        if (r.buttons >> PI_CROSS & 1) raw |= N_OK;
        if (r.buttons >> PI_CIRCLE & 1) raw |= N_BACK;
        if (r.buttons >> PI_START & 1) raw |= N_START;
        if (r.buttons >> PI_TRIANGLE & 1) raw |= N_TRI;
        { unsigned s = in_stick(r.lx, r.ly, 55, 0);
          raw |= (s & 1 ? N_UP : 0) | (s & 2 ? N_DOWN : 0) | (s & 4 ? N_LEFT : 0) | (s & 8 ? N_RIGHT : 0); }
    }
    press = raw & ~nav_prev;
    for (i = 0; i < 8; i++) {
        unsigned b = 1u << i;
        if (!(raw & b)) { nav_cnt[i] = 0; continue; }
        nav_cnt[i]++;
        if (i < 4 && nav_cnt[i] > 14 && nav_cnt[i] % 3 == 0) press |= b;    /* a held direction repeats */
    }
    nav_prev = raw;
    return press;
}
static void step_sel(int* sel, int n, unsigned nav) {
    if (nav & N_UP) *sel = (*sel + n - 1) % n;
    if (nav & N_DOWN) *sel = (*sel + 1) % n;
}

/* ---------- drawing pieces ---------- */
static void backdrop(const char* title, const char* sub) {
    ui_background(bg);
    ui_rect(0, 0, UI_W, 68, RGBA(0, 0, 0, 120));
    ui_rect(0, 68, UI_W, 2, C_GOLD);
    ui_text(22, 2, title, C_TEXT, 1);
    if (sub) ui_text(24, 38, sub, C_GOLD, 0);
}
static void footer(const char* s) {
    ui_rect(0, UI_H - 30, UI_W, 30, RGBA(0, 0, 0, 140));
    ui_text_c(UI_W / 2, UI_H - 29, s, C_DIM, 0);
}
static void row(int x, int y, int w, int h, int sel) {
    ui_rect(x, y, w, h, C_PANEL);
    if (sel) { ui_rect(x, y, w, h, C_SEL); ui_frame(x, y, w, h, 2, C_GOLD); }
}
static const char* onoff(int v) { return v ? "Sí" : "No"; }

/* ---------- profiles ---------- */
static int dirty(int p) { return memcmp(&M.cur[p], &M.snap[p], sizeof M.cur[p]) != 0; }
static void load_player(int p, int idx) {
    IN_PROFILE t;
    if (prof_get(idx, &t) != 0) prof_get(0, &t);
    M.cur[p] = M.snap[p] = t;
    snprintf(M.cfg->profile[p], sizeof M.cfg->profile[p], "%s", t.name);
}
static int cur_index(int p) { int i = prof_find(M.snap[p].name); return i < 0 ? 0 : i; }
static void sel_text(char* o, int n, const IN_PROFILE* p) {
    snprintf(o, (size_t)n, "%s%s%s", p->stick_on[0] ? "Stick izq. " : "", p->stick_on[0] && p->stick_on[1] ? "+ " : "", p->stick_on[1] ? "Stick der." : "");
    if (!p->stick_on[0] && !p->stick_on[1]) snprintf(o, (size_t)n, "Sin sticks");
}

/* ---------- the main screen ---------- */
void app_say(const char* s);
#define TR(s) do { if (menu_ingame) app_say(s); } while (0)
int menu_ingame;     /* opened from the game (SELECT held): the first item goes back to it */
static const char* const main_items[] = { "JUGAR", "ENTRENAMIENTO", "1P", "2P", "Opciones", "Salir del juego" };
static void draw_pad_dot(int x, int y, int p) {
    PAD_RAW r;
    int ok = M.h->pad(M.cfg->pad[p], &r) && r.connected;
    ui_circle(x, y, 5, ok ? C_GREEN : C_RED, 1);
}
static int main_n(void) { return menu_ingame && M.cfg->tr_ses ? 7 : 6; }   /* the 7th: back to the normal mode, only while training */
static void draw_main(void) {
    int i, y = 86, cw = 296, ch = 222;
    backdrop("Capcom vs. SNK 2", "Millionaire Fighting 2001  ·  Naomi (arcade)  ·  versión japonesa");
    ui_text_r(UI_W - 18, 8, "PORT NATIVO PARA PS3", C_GOLD, 0);
    /* the picture of the game */
    ui_rect(18, y - 4, cw + 8, ch + 8, RGB(0, 0, 0));
    if (M.ncovers > 0) ui_image(M.covers[(M.frame / 200) % M.ncovers], UI_W, UI_H, 22, y, cw, ch);
    else {
        ui_rect(22, y, cw, ch, RGB(30, 34, 60));
        ui_text_c(22 + cw / 2, y + 60, "CvS2", C_TEXT, 1);
        ui_text_c(22 + cw / 2, y + 110, "Aquí saldrá una captura", C_DIM, 0);
        ui_text_c(22 + cw / 2, y + 134, "de tu juego la primera vez", C_DIM, 0);
    }
    ui_frame(18, y - 4, cw + 8, ch + 8, 2, C_GOLD);
    y += ch + 18;
    ui_circle(26, y + 12, 6, M.rom_ok ? C_GREEN : C_RED, 1);
    ui_text(40, y, M.rom_ok ? "Versión verificada" : "ROM no reconocida", M.rom_ok ? C_GREEN : C_RED, 0);
    ui_text(20, y + 22, M.rom_txt, C_DIM, 0);
    ui_text(20, y + 42, "Nativo en PS3, no es emulación", C_DIM, 0);
    /* the items */
    {
        int x = 338, w = 284, ys[7] = { 78, 128, 170, 232, 300, 336, 372 }, hs[7] = { 44, 34, 58, 58, 30, 30, 30 }, n = main_n();
        for (i = 0; i < n; i++) {
            int sel = M.sel[S_MAIN] == i, yy = ys[i];
            row(x, yy, w, hs[i], sel);
            if (i == 0) ui_text_c(x + w / 2, yy - 1, menu_ingame ? "CONTINUAR" : main_items[0], sel ? C_GOLD : C_TEXT, 1);
            else if (i == 1) ui_text_c(x + w / 2, yy + 7, main_items[1], sel ? C_GOLD : C_TEXT, 0);
            else if (i <= 3) {
                int p = i - 2;
                char t[64], s[64];
                snprintf(t, sizeof t, "%dP", p + 1);
                ui_text(x + 12, yy + 4, t, C_GOLD, 0);
                snprintf(t, sizeof t, "◄ %s ►", M.cur[p].name);
                ui_text(x + 52, yy + 4, t, sel ? C_GOLD : C_TEXT, 0);
                sel_text(s, sizeof s, &M.cur[p]);
                if (dirty(p)) strncat(s, "  (sin guardar)", sizeof s - strlen(s) - 1);
                ui_text(x + 52, yy + 30, s, C_DIM, 0);
                draw_pad_dot(x + w - 18, yy + 16, p);
            } else ui_text_c(x + w / 2, yy + 5, i == 6 ? "MODO ARCADE (reinicia el juego)" : main_items[i], sel ? C_GOLD : C_TEXT, 0);
        }
        if (n == 6) {
        ui_text(x, 384, "JUGAR: contra la máquina. 1P y 2P: perfil, sticks y mando", C_DIM, 0);
        ui_text(x, 402, "propios. ENTRENAMIENTO: sesión 1v1 con", C_DIM, 0);
        ui_text(x, 420, "medidor, tabla y trucos (solo ahí).", C_DIM, 0);
        }
    }
    footer("X / START: jugar     ◄ ►: cambiar perfil     X en 1P o 2P: editar");
}

/* ---------- the profile editor ---------- */
static const char* const ed_items[] = { "Perfil", "Stick izquierdo", "   zona muerta", "   ocho direcciones", "Stick derecho", "   zona muerta", "   ocho direcciones", "Mando", "Botones y atajos...", "Guardar", "Guardar como...", "Borrar perfil", "Atrás" };
#define ED_N 13
static void draw_stick(int cx, int cy, int r, const IN_PROFILE* p, int side, const PAD_RAW* raw) {
    int on = p->stick_on[side], dz = p->deadzone[side] * r / 100;
    uint8_t sx = side ? raw->rx : raw->lx, sy = side ? raw->ry : raw->ly;
    int px = cx + ((int)sx - 128) * r / 128, py = cy + ((int)sy - 128) * r / 128;
    unsigned st = on ? in_stick(sx, sy, p->deadzone[side], p->eight_way[side]) : 0;
    ui_circle(cx, cy, r, on ? RGB(70, 76, 110) : RGB(40, 42, 58), 1);
    ui_circle(cx, cy, r, on ? C_TEXT : C_DIM, 0);
    ui_circle(cx, cy, dz, on ? RGBA(255, 214, 90, 120) : RGBA(120, 120, 120, 90), 1);
    ui_circle(cx, cy, dz, on ? C_GOLD : C_DIM, 0);
    ui_circle(px, py, 5, st ? C_GREEN : on ? C_TEXT : C_DIM, 1);
    if (!on) ui_text_c(cx, cy - 10, "apagado", C_DIM, 0);
}
static void out_names(char* o, int n, uint16_t jvs) {
    static const struct { uint16_t m; const char* s; } t[] = { { IN_UP, "Arriba" }, { IN_DOWN, "Abajo" }, { IN_LEFT, "Izq." }, { IN_RIGHT, "Der." },
        { IN_B1, "B1" }, { IN_B2, "B2" }, { IN_B3, "B3" }, { IN_B4, "B4" }, { IN_B5, "B5" }, { IN_B6, "B6" }, { IN_START, "START" } };
    unsigned i;
    o[0] = 0;
    for (i = 0; i < sizeof t / sizeof *t; i++) if (jvs & t[i].m) { if (o[0]) strncat(o, " ", (size_t)n - strlen(o) - 1); strncat(o, t[i].s, (size_t)n - strlen(o) - 1); }
    if (!o[0]) snprintf(o, (size_t)n, "-");
}
static void draw_edit(void) {
    int i, p = M.ply, x = 14, w = 396;
    IN_PROFILE* pr = &M.cur[p];
    char t[96], a[64];
    IN_OUT out;
    snprintf(t, sizeof t, "Controles del jugador %d", p + 1);
    backdrop(t, "Edita el perfil de este jugador; el otro jugador no cambia");
    for (i = 0; i < ED_N; i++) {
        int yy = 78 + i * 28, sel = M.sel[S_EDIT] == i;
        row(x, yy, w, 26, sel);
        ui_text(x + 10, yy + 1, ed_items[i], sel ? C_GOLD : C_TEXT, 0);
        a[0] = 0;
        switch (i) {
        case 0: snprintf(a, sizeof a, "◄ %s%s ►", pr->name, dirty(p) ? " *" : ""); break;
        case 1: snprintf(a, sizeof a, "%s", onoff(pr->stick_on[0])); break;
        case 2: snprintf(a, sizeof a, "◄ %d %% ►", pr->deadzone[0]); break;
        case 3: snprintf(a, sizeof a, "%s", onoff(pr->eight_way[0])); break;
        case 4: snprintf(a, sizeof a, "%s", onoff(pr->stick_on[1])); break;
        case 5: snprintf(a, sizeof a, "◄ %d %% ►", pr->deadzone[1]); break;
        case 6: snprintf(a, sizeof a, "%s", onoff(pr->eight_way[1])); break;
        case 7: snprintf(a, sizeof a, "◄ mando %d ►", M.cfg->pad[p] + 1); break;
        case 11: if (M.confirm_del) snprintf(a, sizeof a, "¿seguro? X de nuevo"); break;
        }
        ui_text_r(x + w - 10, yy + 1, a, sel ? C_GOLD : C_DIM, 0);
    }
    /* the live test */
    ui_rect(424, 78, 204, 366, C_PANEL);
    ui_text_c(526, 80, "Prueba en vivo", C_GOLD, 0);
    {
        PAD_RAW r = M.raw[p];
        draw_stick(526, 160, 50, pr, 0, &r);
        ui_text_c(526, 214, "stick izquierdo", C_DIM, 0);
        draw_stick(526, 300, 50, pr, 1, &r);
        ui_text_c(526, 354, "stick derecho", C_DIM, 0);
        in_step(&M.live, pr, &r, &out);
        out_names(a, sizeof a, out.jvs);
        ui_text_c(526, 388, "El tablero recibe:", C_DIM, 0);
        ui_text_c(526, 412, M.raw[p].connected ? a : "(mando no conectado)", M.raw[p].connected ? C_GREEN : C_RED, 0);
    }
    footer("X: elegir     ◄ ►: cambiar     O: volver");
}

/* ---------- buttons and hotkeys ---------- */
static const struct { const char* name; uint16_t jvs; int hk; } outs[] = {
    { "Arriba", IN_UP, 0 }, { "Abajo", IN_DOWN, 0 }, { "Izquierda", IN_LEFT, 0 }, { "Derecha", IN_RIGHT, 0 },
    { "Botón 1 (B1)", IN_B1, 0 }, { "Botón 2 (B2)", IN_B2, 0 }, { "Botón 3 (B3)", IN_B3, 0 },
    { "Botón 4 (B4)", IN_B4, 0 }, { "Botón 5 (B5)", IN_B5, 0 }, { "Botón 6 (B6)", IN_B6, 0 }, { "START", IN_START, 0 },
    { "Atajo: moneda", 0, HK_COIN }, { "Atajo: captura (depuración)", 0, HK_SHOT }, { "Atajo: modos (depuración)", 0, HK_DEBUG }, { "Atajo: barrido (depuración)", 0, HK_SWEEP },
};
#define OUT_N ((int)(sizeof outs / sizeof outs[0]))
static const char* short_pi(int pi) {
    static const char* s[PI_COUNT] = { "Arriba", "Abajo", "Izq.", "Der.", "Cruz", "Círculo", "Cuadrado", "Triángulo", "L1", "L2", "L3", "R1", "R2", "R3", "START", "SELECT",
        "Stick I arriba", "Stick I abajo", "Stick I izq.", "Stick I der.", "Stick D arriba", "Stick D abajo", "Stick D izq.", "Stick D der." };
    return pi >= 0 && pi < PI_COUNT ? s[pi] : "?";
}
static void binding_text(char* o, int n, const IN_PROFILE* p, int k) {
    int pi, c;
    o[0] = 0;
    for (pi = 0; pi < PI_COUNT; pi++) {
        int has = outs[k].jvs ? (p->bind[pi].jvs & outs[k].jvs) != 0 : (p->bind[pi].hotkey == outs[k].hk);
        if (!has) continue;
        if (pi >= PI_BUTTONS && !p->stick_on[(pi - PI_BUTTONS) / 4 & 1]) continue;   /* a stick that is off gives nothing */
        if (o[0]) strncat(o, ", ", (size_t)n - strlen(o) - 1);
        strncat(o, short_pi(pi), (size_t)n - strlen(o) - 1);
    }
    if (outs[k].hk) for (c = 0; c < p->nchord; c++) if (p->chord[c].hotkey == outs[k].hk) {
        if (o[0]) strncat(o, ", ", (size_t)n - strlen(o) - 1);
        strncat(o, short_pi(p->chord[c].a), (size_t)n - strlen(o) - 1);
        if (p->chord[c].b != 0xFF) { strncat(o, " + ", (size_t)n - strlen(o) - 1); strncat(o, short_pi(p->chord[c].b), (size_t)n - strlen(o) - 1); }
    }
    if (!o[0]) snprintf(o, (size_t)n, "-");
}
static void bind_clear(IN_PROFILE* p, int k, int group) {   /* take the output off the inputs of the same group (buttons, left stick, right stick) */
    int pi, c, lo = group == 0 ? 0 : group == 1 ? 16 : 20, hi = group == 0 ? 16 : group == 1 ? 20 : 24;
    for (pi = lo; pi < hi; pi++) {
        if (outs[k].jvs) p->bind[pi].jvs &= (uint16_t)~outs[k].jvs;
        else if (p->bind[pi].hotkey == outs[k].hk) p->bind[pi].hotkey = 0;
    }
    if (outs[k].hk && group == 0) {
        for (c = 0; c < p->nchord;) {
            if (p->chord[c].hotkey == outs[k].hk) { memmove(&p->chord[c], &p->chord[c + 1], (size_t)(p->nchord - c - 1) * sizeof p->chord[0]); p->nchord--; } else c++;
        }
    }
}
static void bind_set(IN_PROFILE* p, int k, int pi) {
    bind_clear(p, k, pi < 16 ? 0 : pi < 20 ? 1 : 2);
    if (outs[k].jvs) p->bind[pi].jvs |= outs[k].jvs; else p->bind[pi].hotkey = (uint8_t)outs[k].hk;
}
static void draw_map(void) {
    int i, x = 14, w = 612, first = M.sel[S_MAP] < 9 ? 0 : OUT_N - 13 > 0 ? (M.sel[S_MAP] - 8 > OUT_N - 13 ? OUT_N - 13 : M.sel[S_MAP] - 8) : 0;
    char t[128];
    snprintf(t, sizeof t, "Botones del jugador %d", M.ply + 1);
    backdrop(t, "Qué hace cada botón del mando en el tablero");
    for (i = first; i < OUT_N && i < first + 13; i++) {
        int yy = 78 + (i - first) * 28, sel = M.sel[S_MAP] == i;
        char b[128];
        row(x, yy, w, 26, sel);
        ui_text(x + 10, yy + 1, outs[i].name, sel ? C_GOLD : C_TEXT, 0);
        binding_text(b, sizeof b, &M.cur[M.ply], i);
        ui_text_r(x + w - 10, yy + 1, b, sel ? C_GOLD : C_DIM, 0);
    }
    footer("X: asignar (pulsa el botón)     Triángulo: quitar     O: volver");
    if (M.cap) {
        ui_rect(0, 0, UI_W, UI_H, RGBA(0, 0, 0, 170));
        ui_rect(100, 170, 440, 130, RGB(24, 28, 56)); ui_frame(100, 170, 440, 130, 2, C_GOLD);
        snprintf(t, sizeof t, "Pulsa el botón del mando para");
        ui_text_c(320, 184, t, C_TEXT, 0);
        ui_text_c(320, 214, outs[M.sel[S_MAP]].name, C_GOLD, 1);
        snprintf(t, sizeof t, "%d s  (sin pulsar nada se cancela)", (M.cap_t + 29) / 30);
        ui_text_c(320, 262, t, C_DIM, 0);
    }
}

/* ---------- options / credits / keyboard ---------- */
static const char* const opt_items[] = { "Pasar solas las pantallas iniciales", "Marco lateral", "Imagen del juego", "Resolución del juego", "Créditos", "Opciones avanzadas...", "Restaurar valores de fábrica", "Atrás" };
#define OPT_N 8
static const char* const adv_items[] = { "Salida de video", "Sonido en un hilo propio", "Modelos 3D en la GPU (más rápido)", "Depuración (atajos y registro)", "Atrás" };
#define ADV_N 5
static const char* const trn_items[] = { "Sesión 1v1: personajes, groove, ratio y escenario...", "Lectura en pantalla (estado, S/A/R, ventaja)", "Medidor de frames (cajitas de colores)", "Cajas de golpe (hitboxes)", "Tabla de datos (vida, stun, guardia, combos)", "Rival (dummy)", "Vida infinita", "Barra de super llena", "Reloj detenido", "Atrás" };
#define TRN_N 10
static const char* const ses_names[48] = { "Ryu", "Ken", "Chun-Li", "Guile", "Zangief", "Dhalsim", "E. Honda", "Blanka", "Vega", "Sagat", "M. Bison", "Sakura", "Cammy", "Akuma", "Morrigan", "Evil Ryu",
    "Kyo", "Iori", "Terry", "Ryo", "Mai", "Kim", "Geese", "Yamazaki", "Raiden", "Rugal", "Vice", "Benimaru", "Yuri", "King", "Nakoruru", "Orochi Iori",
    "Balrog", "Dan", "Joe", "Eagle", "Maki", "Kyosuke", "Athena", "Chang", "Todoh", "Rock", "Hibiki", "Haohmaru", "Yun", "Shin Gouki", "God Rugal", "Rolento" };
static const char* const ses_grooves[6] = { "C (Capcom)", "A (Capcom)", "P (Capcom)", "S (SNK)", "N (SNK)", "K (SNK)" };
static const char* const ses_stages[11] = { "0  Japón: festival de linternas", "1  China: salón rojo", "2  Desierto: dunas", "3  Países Bajos: molinos", "4  Inglaterra: calle del bus", "5  Glaciar", "6  EE. UU.: ciudad al atardecer",
    "7  Osaka: ring", "8  Techo bajo la lluvia", "9  Ciudad en llamas", "10 Entrenamiento: cuadrícula" };
static const char* const ses_items[] = { "Personaje del jugador 1", "Groove del jugador 1", "Personaje del jugador 2", "Groove del jugador 2", "Escenario", "EMPEZAR entrenamiento 1v1", "Volver al modo normal (reinicia el juego)", "Atrás" };
#define SES_N 7
static int ses_col;   /* the column the cursor is in: 0 player 1, 1 player 2 */
static const char* onoff(int v);
static void draw_list(const char* title, const char* sub, const char* const* items, int n, int sel_i, const char* help[], int nhelp, int is_adv) {
    int i, pitch = n > 8 ? 30 : 34;
    backdrop(title, sub);
    for (i = 0; i < n; i++) {
        int yy = 76 + i * pitch, sel = sel_i == i;
        const char* v = NULL;
        row(30, yy, 580, pitch, sel);
        ui_text(44, yy + 5, items[i], sel ? C_GOLD : C_TEXT, 0);
        if (is_adv == 2) {
            if (i == 0 && M.cfg->tr_ses) v = "(activo)";
            if (i == 1) v = onoff(M.cfg->tr_read);
            if (i == 2) v = onoff(M.cfg->tr_meter);
            if (i == 3) v = onoff(M.cfg->tr_box);
            if (i == 4) v = onoff(M.cfg->tr_stats);
            if (i == 5) v = M.cfg->tr_dummy == 0 ? "Lo juega el mando 2" : M.cfg->tr_dummy == 1 ? "Quieto" : M.cfg->tr_dummy == 2 ? "Guarda de pie" : "Guarda agachado";
            if (i == 6) v = onoff(M.cfg->tr_life);
            if (i == 7) v = onoff(M.cfg->tr_gauge);
            if (i == 8) v = onoff(M.cfg->tr_clock);
        } else if (is_adv == 3) {
            if (i == 0) v = ses_names[M.cfg->tr_ch[0]];
            if (i == 1) v = ses_grooves[M.cfg->tr_gr[0]];
            if (i == 2) v = ses_names[M.cfg->tr_ch[1]];
            if (i == 3) v = ses_grooves[M.cfg->tr_gr[1]];
            if (i == 4) v = ses_stages[M.cfg->tr_stage];
            if (i == 5 && M.cfg->tr_ses) v = "(activo)";
        } else if (!is_adv) {
            if (i == 0) v = onoff(M.cfg->autoplay);
            if (i == 1) v = M.cfg->frame == 0 ? "Apagado" : M.cfg->frame == 1 ? "Predeterminado" : "Personalizado (marco.png)";
            if (i == 2) v = M.cfg->stretch ? "Estirada a toda la pantalla" : "4:3 (original)";
            if (i == 3) v = M.cfg->scale2 ? "2x (más nítida)" : "Original (1x)";
        } else {
            if (i == 0) v = M.cfg->out == 0 ? "Automática" : M.cfg->out == 1 ? "480p" : M.cfg->out == 2 ? "720p" : "1080p (más pesado)";
            if (i == 1) v = onoff(M.cfg->snd_thread);
            if (i == 2) v = onoff(M.cfg->gputl);
            if (i == 3) v = onoff(M.cfg->debug);
        }
        if (v) ui_text_r(596, yy + 5, v, sel ? C_GOLD : C_DIM, 0);
    }
    { int hy = 76 + n * pitch + 6; if (hy < 332) hy = 332; for (i = 0; i < nhelp; i++) ui_text(30, hy + i * 22, help[i], C_DIM, 0); }
    footer("X / ◄ ►: cambiar     O: volver");
}
static void draw_opt(void) {
    static const char* h[] = { "Pasar solas: pulsa START hasta el Ratio Match; guarda la portada (1 vez).", "Marco: arte en las barras de los lados; propio = marco.png.",
        "Imagen: 4:3 original, o estirada para llenar la pantalla.", "Resolución 2x: bordes más lisos en 720p/1080p; pide más a la GPU.", "Restaurar: perfiles activos, mandos y opciones; tus perfiles se quedan." };
    draw_list("Opciones", "Los controles se editan en 1P y 2P; se guardan en config.ini", opt_items, OPT_N, M.sel[S_OPT], h, 5, 0);
}
static void draw_trn(void) {
    static const char* h[] = { "Se aplican al volver al juego, sin reiniciar. Abre este menú con SELECT sostenido.", "Medidor: verde = arranque, rojo = activo, azul = recuperación, amarillo = golpeado, naranja = guardia.",
        "Cajas: azul = cuerpo (donde te pegan), rojo = golpe, verde = empuje.  Rival: sustituye al mando 2 (guarda atrás; con K groove también hace JD).", "Barra de super: 3 niveles (48 por nivel); en grooves con otra barra puede quedar a medias." };
    draw_list("Entrenamiento", "Todo esto solo vale en el entrenamiento (el modo normal no lo usa)", trn_items, TRN_N, M.sel[S_TRN], h, 4, 2);
}
static void draw_ses(void) {
    static const char* lab[3] = { "Personaje", "Groove", "Ratio" };
    static const char* h[] = { "◄ ►: cambiar valor     Triángulo: pasar de columna (jugador 1 / jugador 2)", "EMPEZAR: el juego arranca solo hasta una pelea 1v1 con lo elegido (tarda unos segundos).",
        "Ratio: más ratio = más vida y más daño recibido por golpe (el 1 es el más débil, el 4 el más resistente)." };
    int c, r, sel = M.sel[S_SES];
    char rt[16];
    backdrop("Entrenamiento 1v1", "Elige personajes, groove, ratio y escenario");
    for (c = 0; c < 2; c++) {
        int x = 30 + c * 296;
        ui_text(x + 8, 74, c ? "JUGADOR 2" : "JUGADOR 1", c ? C_GOLD : C_TEXT, 0);
        for (r = 0; r < 3; r++) {
            int yy = 98 + r * 52, on = sel == r && ses_col == c;
            const char* v = r == 0 ? ses_names[M.cfg->tr_ch[c]] : r == 1 ? ses_grooves[M.cfg->tr_gr[c]] : (snprintf(rt, sizeof rt, "%d", M.cfg->tr_ratio[c] + 1), rt);
            row(x, yy, 282, 46, on);
            ui_text(x + 12, yy + 4, lab[r], C_DIM, 0);
            ui_text(x + 12, yy + 22, v, on ? C_GOLD : C_TEXT, 0);
        }
    }
    for (r = 3; r < SES_N; r++) {
        int yy = 98 + 3 * 52 + (r - 3) * 32, on = sel == r;
        row(30, yy, 578, 30, on);
        ui_text(44, yy + 4, ses_items[r + 1], on ? C_GOLD : C_TEXT, 0);
        if (r == 3) ui_text_r(596, yy + 4, ses_stages[M.cfg->tr_stage], on ? C_GOLD : C_DIM, 0);
        if (r == 4 && M.cfg->tr_ses) ui_text_r(596, yy + 4, "(activo)", on ? C_GOLD : C_DIM, 0);
    }
    for (r = 0; r < 3; r++) ui_text(30, 400 + r * 20, h[r], C_DIM, 0);
    footer("X / ◄ ►: cambiar     Triángulo: columna     O: volver");
}
static void draw_adv(void) {
    static const char* h[] = { "Salida: automática = la de la consola (720p si es 1080p); 4:3 sin bordes.", "Sonido en hilo propio: lo normal; apagado es para pruebas.", "Modelos 3D en la GPU: el RSX calcula los modelos; en China el juego baja de 11 a 5 ms por frame.",
        "Depuración: captura con L3+R3, atajos y registro detallado." };
    draw_list("Opciones avanzadas", "Para pruebas; lo normal es dejarlas como están", adv_items, ADV_N, M.sel[S_ADV], h, 4, 1);
}
static void draw_cred(void) {
    backdrop("Créditos", NULL);
    ui_text(40, 84, "Port nativo a PlayStation 3", C_GOLD, 0);
    ui_text(40, 108, "Tortita / ONTortita  (GitHub: ez2torta)", C_TEXT, 1);
    ui_text(40, 150, "Inspiración", C_GOLD, 0);
    ui_text(40, 174, "Rukus   x.com/Old_Man_Rukus", C_TEXT, 0);
    ui_text(40, 214, "Código fuente del juego para Naomi y Dreamcast", C_GOLD, 0);
    ui_text(40, 238, "github.com/gibletto/cvs2-naomi-dc  (AGPL v3)", C_TEXT, 0);
    ui_text(40, 278, "Este port", C_GOLD, 0);
    ui_text(40, 302, "github.com/ez2torta/cvs2-ps3  (AGPL v3, con su código fuente)", C_TEXT, 0);
    ui_text(40, 342, "Herramientas: PSL1GHT / ps3dev, wabt (wasm2c), zstd, Noto Sans.", C_DIM, 0);
    ui_text(40, 372, "Capcom vs. SNK 2 es de Capcom y SNK. No se distribuye el juego:", C_DIM, 0);
    ui_text(40, 396, "hace falta tu propia copia del disco de Naomi (SNKGD_SL.BIN).", C_DIM, 0);
    footer("O: volver");
}
static const char* const kb[] = { "ABCDEFGHIJKLM", "NOPQRSTUVWXYZ", "abcdefghijklm", "nopqrstuvwxyz", "0123456789 -_." };
static void draw_key(void) {
    int r, c;
    char t[32];
    backdrop("Nombre del perfil", "Escribe un nombre para guardarlo y usarlo otras veces");
    ui_rect(110, 84, 420, 44, C_PANEL); ui_frame(110, 84, 420, 44, 2, C_GOLD);
    snprintf(t, sizeof t, "%s%s", M.name, (M.frame / 15) & 1 ? "_" : " ");
    ui_text(124, 90, t, C_TEXT, 1);
    for (r = 0; r < 5; r++) for (c = 0; kb[r][c]; c++) {
        int x = 60 + c * 40, y = 160 + r * 46, sel = (r == M.ky && c == M.kx);
        char g[2] = { kb[r][c], 0 };
        ui_rect(x, y, 36, 40, C_PANEL);
        if (sel) { ui_rect(x, y, 36, 40, C_SEL); ui_frame(x, y, 36, 40, 2, C_GOLD); }
        ui_text_c(x + 18, y + 5, g[0] == ' ' ? "esp" : g, sel ? C_GOLD : C_TEXT, 0);
    }
    footer("X: escribir     O: borrar     START: aceptar");
}
static void kb_clamp(void) { int n = (int)strlen(kb[M.ky]); if (M.kx >= n) M.kx = n - 1; }

/* ---------- logic ---------- */
static void goto_scr(int s) { M.scr = s; M.confirm_del = 0; }
static void start_cap(int k) {
    PAD_RAW r;
    M.cap = 1; M.cap_t = 150; M.cap_mask = 0;
    M.h->pad(M.cfg->pad[M.ply], &r);
    M.cap_prev = r.connected ? r.buttons : 0xFFFFFFu;
    (void)k;
}
static void do_save(int as_new) {
    int p = M.ply;
    if (as_new || prof_is_factory(cur_index(p))) {
        snprintf(M.name, sizeof M.name, "%s", prof_is_factory(cur_index(p)) ? "Mi perfil" : M.cur[p].name);
        M.kx = M.ky = 0; goto_scr(S_KEY);
        return;
    }
    if (prof_save(&M.cur[p]) >= 0) { M.snap[p] = M.cur[p]; cfg_save(M.cfg); }
}
static void update_main(unsigned nav) {
    int* s = &M.sel[S_MAIN];
    step_sel(s, main_n(), nav);
    if (nav & N_START) { if (!menu_ingame) M.cfg->tr_ses = 0; M.play = 1; M.done = 1; return; }   /* from the start menu START and JUGAR are the normal game: against the machine */
    if (*s >= 2 && *s <= 3) {
        int p = *s - 2, d = (nav & N_RIGHT) ? 1 : (nav & N_LEFT) ? -1 : 0;
        if (d) { int n = prof_count(); load_player(p, (cur_index(p) + n + d) % n); }
        if (nav & N_OK) { M.ply = p; M.sel[S_EDIT] = 0; memset(&M.live, 0, sizeof M.live); goto_scr(S_EDIT); }
    } else if (nav & N_OK) {
        if (*s == 0) { if (!menu_ingame) M.cfg->tr_ses = 0; M.play = 1; M.done = 1; }
        else if (*s == 1) { M.sel[S_TRN] = 0; goto_scr(S_TRN); }
        else if (*s == 4) { M.sel[S_OPT] = 0; goto_scr(S_OPT); }
        else if (*s == 6) { M.cfg->tr_ses = 0; M.cfg->tr_go = 1; cfg_save(M.cfg); M.play = 1; M.done = 1; }   /* from the training: the normal game, which restarts */
        else if (*s == 5) { M.play = 0; M.done = 1; }       /* leave: menu_run gives 0 */
    }
}
static void update_edit(unsigned nav) {
    int* s = &M.sel[S_EDIT], p = M.ply, d = (nav & N_RIGHT) ? 1 : (nav & N_LEFT) ? -1 : 0, ok = (nav & N_OK) != 0;
    IN_PROFILE* pr = &M.cur[p];
    step_sel(s, ED_N, nav);
    if (nav & (N_UP | N_DOWN)) M.confirm_del = 0;
    if (nav & N_BACK) { goto_scr(S_MAIN); return; }
    switch (*s) {
    case 0: if (d) { int n = prof_count(); load_player(p, (cur_index(p) + n + d) % n); } break;
    case 1: if (d || ok) pr->stick_on[0] ^= 1; break;
    case 4: if (d || ok) pr->stick_on[1] ^= 1; break;
    case 2: case 5: { int k = *s == 2 ? 0 : 1, v = pr->deadzone[k] + d * 5; pr->deadzone[k] = (uint8_t)(v < 0 ? 0 : v > 90 ? 90 : v); } break;
    case 3: if (d || ok) pr->eight_way[0] ^= 1; break;
    case 6: if (d || ok) pr->eight_way[1] ^= 1; break;
    case 7: if (d) { int v = M.cfg->pad[p] + d; M.cfg->pad[p] = v < 0 ? 6 : v > 6 ? 0 : v; } break;
    case 8: if (ok) { M.sel[S_MAP] = 0; goto_scr(S_MAP); } break;
    case 9: if (ok) do_save(0); break;
    case 10: if (ok) do_save(1); break;
    case 11: if (ok) {
        int i = cur_index(p);
        if (prof_is_factory(i)) break;
        if (!M.confirm_del) { M.confirm_del = 1; break; }
        prof_delete(i); M.confirm_del = 0; load_player(p, 0);
        { int q; for (q = 0; q < 2; q++) if (prof_find(M.snap[q].name) < 0) load_player(q, 0); }
        cfg_save(M.cfg);
    } break;
    case 12: if (ok) goto_scr(S_MAIN); break;
    }
}
static void update_map(unsigned nav) {
    int* s = &M.sel[S_MAP], p = M.ply;
    if (M.cap) {
        PAD_RAW r;
        uint32_t newly;
        int pi;
        M.h->pad(M.cfg->pad[p], &r);
        newly = r.connected ? r.buttons & ~M.cap_prev : 0;
        if (r.connected) M.cap_prev &= r.buttons;
        for (pi = 0; pi < PI_BUTTONS; pi++) if (newly >> pi & 1) { bind_set(&M.cur[p], *s, pi); M.cap = 0; return; }
        if (r.connected) {
            int sd;
            for (sd = 0; sd < 2; sd++) if (M.cur[p].stick_on[sd]) {
                unsigned st = in_stick(sd ? r.rx : r.lx, sd ? r.ry : r.ly, 60, 0);
                int dir = st & 1 ? 0 : st & 2 ? 1 : st & 4 ? 2 : st & 8 ? 3 : -1;
                if (dir >= 0) { bind_set(&M.cur[p], *s, PI_LS_UP + sd * 4 + dir); M.cap = 0; return; }
            }
        }
        if (--M.cap_t <= 0) M.cap = 0;
        return;
    }
    step_sel(s, OUT_N, nav);
    if (nav & N_BACK) goto_scr(S_EDIT);
    else if (nav & N_OK) start_cap(*s);
    else if (nav & N_TRI) { bind_clear(&M.cur[p], *s, 0); bind_clear(&M.cur[p], *s, 1); bind_clear(&M.cur[p], *s, 2); }
}
static void update_opt(unsigned nav) {
    int* s = &M.sel[S_OPT], t = (nav & (N_OK | N_LEFT | N_RIGHT)) != 0;
    step_sel(s, OPT_N, nav);
    if (nav & N_BACK) { cfg_save(M.cfg); goto_scr(S_MAIN); return; }
    if (!t) return;
    switch (*s) {
    case 0: M.cfg->autoplay ^= 1; break;
    case 1: M.cfg->frame = (M.cfg->frame + ((nav & N_LEFT) ? 2 : 1)) % 3; break;
    case 2: M.cfg->stretch ^= 1; break;
    case 3: M.cfg->scale2 ^= 1; break;
    case 4: if (nav & N_OK) goto_scr(S_CRED); break;
    case 5: if (nav & N_OK) { M.sel[S_ADV] = 0; goto_scr(S_ADV); } break;
    case 6: if (nav & N_OK) { cfg_defaults(M.cfg); load_player(0, 0); load_player(1, 0); cfg_save(M.cfg); } break;
    case 7: if (nav & N_OK) { cfg_save(M.cfg); goto_scr(S_MAIN); } break;
    }
}
static void update_trn(unsigned nav) {
    int* s = &M.sel[S_TRN], t = (nav & (N_OK | N_LEFT | N_RIGHT)) != 0;
    step_sel(s, TRN_N, nav);
    if (nav & N_BACK) { cfg_save(M.cfg); goto_scr(S_MAIN); return; }
    if (!t) return;
    switch (*s) {
    case 0: if (nav & N_OK) { M.sel[S_SES] = 0; goto_scr(S_SES); } break;
    case 1: M.cfg->tr_read ^= 1; break;
    case 2: M.cfg->tr_meter ^= 1; break;
    case 3: M.cfg->tr_box ^= 1; break;
    case 4: M.cfg->tr_stats ^= 1; break;
    case 5: M.cfg->tr_dummy = (M.cfg->tr_dummy + ((nav & N_LEFT) ? 3 : 1)) % 4; break;
    case 6: M.cfg->tr_life ^= 1; break;
    case 7: M.cfg->tr_gauge ^= 1; break;
    case 8: M.cfg->tr_clock ^= 1; break;
    case 9: if (nav & N_OK) { cfg_save(M.cfg); goto_scr(S_MAIN); } break;
    }
}
static int ses_wrap(int v, int n, unsigned nav) { return (v + ((nav & N_LEFT) ? n - 1 : 1)) % n; }
static void update_ses(unsigned nav) {
    int* s = &M.sel[S_SES], t = (nav & (N_OK | N_LEFT | N_RIGHT)) != 0, c = ses_col;
    step_sel(s, SES_N, nav);
    if (nav & N_TRI) ses_col = 1 - ses_col;
    if (nav & N_BACK) { cfg_save(M.cfg); goto_scr(S_TRN); return; }
    if (!t) return;
    switch (*s) {
    case 0: do M.cfg->tr_ch[c] = ses_wrap(M.cfg->tr_ch[c], 48, nav); while (M.cfg->tr_ch[c] == 45 || M.cfg->tr_ch[c] == 46); break;   /* the bosses are left out */
    case 1: M.cfg->tr_gr[c] = ses_wrap(M.cfg->tr_gr[c], 6, nav); break;
    case 2: M.cfg->tr_ratio[c] = ses_wrap(M.cfg->tr_ratio[c], 4, nav); break;
    case 3: M.cfg->tr_stage = ses_wrap(M.cfg->tr_stage, 11, nav); break;
    case 4: if (nav & N_OK) { M.cfg->tr_ses = 1; M.cfg->tr_go = 1; cfg_save(M.cfg); M.play = 1; M.done = 1; } break;
    case 5: if (nav & N_OK) { M.cfg->tr_ses = 0; M.cfg->tr_go = 1; cfg_save(M.cfg); M.play = 1; M.done = 1; } break;
    case 6: if (nav & N_OK) { cfg_save(M.cfg); goto_scr(S_TRN); } break;
    }
}
static void update_adv(unsigned nav) {
    int* s = &M.sel[S_ADV], t = (nav & (N_OK | N_LEFT | N_RIGHT)) != 0;
    step_sel(s, ADV_N, nav);
    if (nav & N_BACK) { cfg_save(M.cfg); goto_scr(S_OPT); return; }
    if (!t) return;
    switch (*s) {
    case 0: M.cfg->out = (M.cfg->out + ((nav & N_LEFT) ? 3 : 1)) % 4; break;
    case 1: M.cfg->snd_thread ^= 1; break;
    case 2: M.cfg->gputl ^= 1; break;
    case 3: M.cfg->debug ^= 1; break;
    case 4: if (nav & N_OK) { cfg_save(M.cfg); goto_scr(S_OPT); } break;
    }
}
static void update_key(unsigned nav) {
    int len = (int)strlen(M.name);
    if (nav & N_UP) { M.ky = (M.ky + 4) % 5; kb_clamp(); }
    if (nav & N_DOWN) { M.ky = (M.ky + 1) % 5; kb_clamp(); }
    if (nav & N_LEFT) M.kx = (M.kx + (int)strlen(kb[M.ky]) - 1) % (int)strlen(kb[M.ky]);
    if (nav & N_RIGHT) M.kx = (M.kx + 1) % (int)strlen(kb[M.ky]);
    if ((nav & N_OK) && len < 16) { M.name[len] = kb[M.ky][M.kx]; M.name[len + 1] = 0; }
    if ((nav & N_BACK) && len > 0) M.name[len - 1] = 0;
    if (nav & N_START) {
        int p = M.ply, i;
        IN_PROFILE t = M.cur[p];
        prof_clean_name(M.name);
        snprintf(t.name, sizeof t.name, "%s", M.name);
        i = M.name[0] ? prof_save(&t) : -1;
        if (i >= 0) { M.cur[p] = M.snap[p] = t; snprintf(M.cfg->profile[p], sizeof M.cfg->profile[p], "%s", t.name); cfg_save(M.cfg); goto_scr(S_EDIT); }
    }
}

/* ---------- the loop ---------- */
static int contains(const uint8_t* h, int n, const char* s) {
    int l = (int)strlen(s), i;
    for (i = 0; i + l <= n; i++) if (!memcmp(h + i, s, (size_t)l)) return 1;
    return 0;
}
uint32_t menu_rom_size;     /* the size of SNKGD_SL.BIN, set by the app before menu_run (0: not known) */
int menu_run(const MENU_HOST* h, const uint8_t* hdr, int len, const char* dir, CFG* cfg, IN_PROFILE prof[2]) {
    char path[300];
    int p;
    TR("menu_run: inicio");
    memset(&M, 0, sizeof M);
    M.h = h; M.cfg = cfg; M.dir = dir;
    for (p = 0; p < 2; p++) {
        int idx = prof_find(cfg->profile[p]);
        load_player(p, idx < 0 ? 0 : idx);
    }
    if (hdr && len >= 64) {
        int a = contains(hdr, len, "NAOMI"), b = contains(hdr, len, "CAPCOM VS SNK 2"), c = contains(hdr, len, "JAPAN");
        M.rom_ok = a && b && c;
        snprintf(M.rom_txt, sizeof M.rom_txt, "NAOMI · CAPCOM VS SNK 2 · JAPAN");
        if (!M.rom_ok) snprintf(M.rom_txt, sizeof M.rom_txt, "Cabecera no reconocida: ¿cifrado u otro juego?");
    }
    if (menu_rom_size && menu_rom_size != MENU_ROM_BYTES) {    /* a truncated copy (FTP in ASCII mode, a cut transfer) or another disc */
        M.rom_ok = 0;
        snprintf(M.rom_txt, sizeof M.rom_txt, "Tamaño %u bytes, se esperan %u", (unsigned)menu_rom_size, (unsigned)MENU_ROM_BYTES);
    }
    TR("menu_run: perfiles cargados");
    snprintf(path, sizeof path, "%smarco.png", dir);
    {
        int i2;
        frame_build(bg, UI_PW, UI_PH, cfg->frame == 2 ? 2 : 1, path);
        for (i2 = 0; i2 < UI_PW * UI_PH; i2++) { uint32_t c = bg[i2]; bg[i2] = 0xFF000000u | ((c >> 16 & 255) * 40 / 100) << 16 | ((c >> 8 & 255) * 40 / 100) << 8 | (c & 255) * 40 / 100; }
    }
    TR("menu_run: fondo hecho");
    snprintf(path, sizeof path, "%scover_warning.ppm", dir);
    if (ui_load_ppm(path, cover_a) == 0) M.covers[M.ncovers++] = cover_a;
    snprintf(path, sizeof path, "%scover_ratio.ppm", dir);
    if (ui_load_ppm(path, cover_b) == 0) M.covers[M.ncovers++] = cover_b;
    TR("menu_run: portadas cargadas");
    nav_prev = 0xFF; memset(nav_cnt, 0, sizeof nav_cnt);
    nav_poll();     /* what is held at the start doesn't count */
    while (!M.done && !h->quit()) {
        unsigned nav = nav_poll();
        M.frame++;
        for (p = 0; p < 2; p++) { PAD_RAW r; memset(&r, 0, sizeof r); h->pad(M.cfg->pad[p], &r); M.raw[p] = r; }
        switch (M.scr) {
        case S_MAIN: update_main(nav); draw_main(); break;
        case S_EDIT: update_edit(nav); draw_edit(); break;
        case S_MAP: update_map(nav); draw_map(); break;
        case S_OPT: update_opt(nav); draw_opt(); break;
        case S_ADV: update_adv(nav); draw_adv(); break;
        case S_TRN: update_trn(nav); draw_trn(); break;
        case S_SES: update_ses(nav); draw_ses(); break;
        case S_CRED: if (nav & (N_BACK | N_OK)) goto_scr(S_OPT); draw_cred(); break;
        case S_KEY: update_key(nav); draw_key(); break;
        }
        h->present(ui_px);
    }
    TR("menu_run: fin del bucle");
    if (M.play) {
        prof[0] = M.cur[0]; prof[1] = M.cur[1];
        cfg_save(cfg);
    }
    return M.play;
}
