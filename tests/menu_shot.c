/* The start menu on the PC with a scripted pad: writes the picture of chosen frames as PPM. docs/PLAN-LAUNCHER-MENU.md
   cc -Ips3/wasm_port tests/menu_shot.c ps3/wasm_port/{menu,ui,cfg,input}.c ; ./a.out outdir covers_dir */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "menu.h"
#include "ui.h"
static int frame;
static const char* outdir;
/* script: a key every 4 frames: letters d u l r x(cross) o(circle) s(start) t(triangle) 1(L1) ; '.' waits ; '!' = shot (numbered) */
static const char* seq = "...! d! x! j.. dddddddddd! x! x r x s! o o u u u u u u u u u u x! x . x . dd x d x x! o o o o s";
static uint32_t cur_b; static int cur_until;
static const char* seq_at(int f) { int k = f / 4; return (k < (int)strlen(seq)) ? seq + k : NULL; }
static int shots[64], nshots;
static int h_pad(int port, PAD_RAW* r) {
    const char* c = seq_at(frame);
    memset(r, 0, sizeof *r);
    r->lx = r->ly = r->rx = r->ry = 128;
    if (port != 0 && port != 1) return 0;
    r->connected = 1;
    if (port == 0 && c && frame % 4 < 2) {
        switch (*c) {
        case 'd': r->buttons = 1u << PI_DOWN; break; case 'u': r->buttons = 1u << PI_UP; break;
        case 'l': r->buttons = 1u << PI_LEFT; break; case 'r': r->buttons = 1u << PI_RIGHT; break;
        case 'x': r->buttons = 1u << PI_CROSS; break; case 'o': r->buttons = 1u << PI_CIRCLE; break;
        case 's': r->buttons = 1u << PI_START; break; case 't': r->buttons = 1u << PI_TRIANGLE; break;
        case '1': r->buttons = 1u << PI_L1; break; case 'j': r->lx = 190; break;
        }
    }
    (void)cur_b; (void)cur_until; (void)shots; (void)nshots;
    return 1;
}
static int shot_no;
static void h_present(const uint32_t* px) {
    const char* c = seq_at(frame);
    frame++;
    if (c && *c == '!' && frame % 4 == 3) {
        char n[200]; FILE* f; int k;
        snprintf(n, sizeof n, "%s/menu_%02d.ppm", outdir, ++shot_no);
        f = fopen(n, "wb"); fprintf(f, "P6\n%d %d\n255\n", UI_PW, UI_PH);
        for (k = 0; k < UI_PW * UI_PH; k++) { unsigned char c3[3] = { (unsigned char)(px[k] >> 16), (unsigned char)(px[k] >> 8), (unsigned char)px[k] }; fwrite(c3, 1, 3, f); }
        fclose(f);
    }
}
static int h_quit(void) { return frame > 4 * (int)strlen(seq) + 40; }
static void init_seq(void) { if (getenv("MENU_SEQ")) seq = getenv("MENU_SEQ"); }
int main(int argc, char** argv) {
    static CFG cfg; IN_PROFILE prof[2];
    uint8_t hdr[256];
    char dir[300];
    int r;
    init_seq();
    outdir = argc > 1 ? argv[1] : ".";
    snprintf(dir, sizeof dir, "%s/", argc > 2 ? argv[2] : outdir);
    memset(hdr, 0, sizeof hdr); memcpy(hdr, "NAOMI           CAPCOM.,LTD.                    CAPCOM VS SNK 2  JAPAN          ", 80);
    cfg_set_dir(dir); cfg_load(&cfg);
    { MENU_HOST h = { h_pad, h_present, h_quit }; r = menu_run(&h, hdr, 256, dir, &cfg, prof); }
    printf("menu: %d, 1P=%s (stick %d,%d dz %d,%d), 2P=%s (stick %d,%d)\n", r, prof[0].name, prof[0].stick_on[0], prof[0].stick_on[1], prof[0].deadzone[0], prof[0].deadzone[1], prof[1].name, prof[1].stick_on[0], prof[1].stick_on[1]);
    return 0;
}
