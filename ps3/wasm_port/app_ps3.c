/*
 * app_ps3.c  The PS3 application (F3): the arcade game as wasm2c in this process, drawn by the RSX back end, with a
 * log and captures to read over FTP. Included at the end of harness.c when built with -DCVS2_APP.
 *
 * Files (FTP): /dev_hdd0/game/CVS2NAT01/USRDIR/ and /dev_hdd0/tmp/
 *   cvs2_rsx.txt        the log: boot steps, memory, ms per stage each 120 frames, back end counters
 *   shot_NNNNN_soft.ppm the game's own software render (640x480), the reference
 *   shot_NNNNN_rt.ppm   the RSX surface (640x480): compare with the one above
 *   shot_NNNNN_disp.ppm the display buffer
 * Captures: frames 900 1800 3600 3640 3700 and L3+R3 on the pad (at most 14).
 * The pad is read too; without it the game plays itself to a match (autoplay) unless noauto.txt exists in USRDIR.
 */
#include <unistd.h>
#include <malloc.h>
#include <math.h>
#include <sysutil/video.h>
#include <sysutil/sysutil.h>
#include <io/pad.h>
#include <audio/audio.h>
#include <sys/event_queue.h>
#include <sys/thread.h>
#include <sys/process.h>
#include <rsx/rsx.h>
#include "rd_rsx.h"
#include "input.h"
#include "menu.h"
#include "ui.h"
#include "frame.h"
#include "train.h"
#include "train_view.h"
#include "train_boot.h"

#define USR "/dev_hdd0/game/CVS2NAT01/USRDIR/"
#define TB_HZ 79800000.0
static FILE *logf1, *logf2;
static void say(const char* s) {
    fprintf(stdout, "%s\n", s);
    if (logf1) { fprintf(logf1, "%s\n", s); fflush(logf1); }
    if (logf2) { fprintf(logf2, "%s\n", s); fflush(logf2); }
}
static void sayf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void app_say(const char* s);
#include <stdarg.h>
static void sayf(const char* fmt, ...) {
    char b[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    say(b);
}
static uint64_t now_tb(void) { return __builtin_ppc_get_timebase(); }
static double ms_since(uint64_t t0) { return (double)(now_tb() - t0) * 1000.0 / TB_HZ; }

SYS_PROCESS_PARAM(1001, 0x100000)

static gcmContextData* gctx;
static uint32_t dw, dh, dpitch;
static uint32_t* fbuf[2];
static uint32_t foff[2];
static int quit_req;
static volatile int xmb_open;   /* the PS button XMB is over the app: no scaling (CPU), but keep flipping the last picture */
static void sysutil_cb(u64 status, u64 param, void* usrdata) {
    (void)param; (void)usrdata;
    if (status == SYSUTIL_MENU_OPEN) xmb_open = 1;
    if (status == SYSUTIL_MENU_CLOSE) xmb_open = 0;
    if (status == SYSUTIL_EXIT_GAME) { quit_req = 1; say("sysutil: EXIT_GAME recibido"); }
}

static CFG cfg;
static float disp_aspect = 16.0f / 9.0f;   /* the screen's shape: 4:3 on a CRT or a 4:3 setting, else 16:9 */
static int video_init(void) {
    videoState st; videoResolution res; videoConfiguration vc;
    void* host = memalign(1024 * 1024, 16u << 20);
    uint32_t id, i;
    if (!host || rsxInit(&gctx, 0x100000, 16u << 20, host) != 0) { say("rsx: rsxInit fallo"); return -1; }
    if (videoGetState(0, 0, &st) != 0 || st.state != 0) { say("rsx: sin salida de video"); return -1; }
    /* the output: the console's own setting by default (a 480p 4:3 TV gets no side bars, the wider modes do), or the one the
       user picked (cfg.out: 1 480p, 2 720p, 3 1080p) when the console takes it; the shape always follows the console's setting */
    id = st.displayMode.resolution;
    /* a console set to 1080p is given 720p: its own scaler does the rest for nothing, where a 1080p picture costs the PPU
       2.25 times the pixels (the menu got sluggish). 1080p stays a choice (cfg.out 3) */
    if (cfg.out == 0 && id == VIDEO_RESOLUTION_1080 && videoGetResolutionAvailability(VIDEO_PRIMARY, VIDEO_RESOLUTION_720, VIDEO_ASPECT_AUTO, 0) == 1) id = VIDEO_RESOLUTION_720;
    {
        static const int want[4] = { 0, VIDEO_RESOLUTION_480, VIDEO_RESOLUTION_720, VIDEO_RESOLUTION_1080 };
        int a0 = st.displayMode.aspect == VIDEO_ASPECT_4_3 || st.displayMode.aspect == VIDEO_ASPECT_16_9 ? st.displayMode.aspect : VIDEO_ASPECT_AUTO;
        if (cfg.out > 0 && cfg.out < 4) {
            if (videoGetResolutionAvailability(VIDEO_PRIMARY, (u32)want[cfg.out], a0, 0) == 1) id = (u32)want[cfg.out];
            else sayf("rsx: la consola no ofrece la salida pedida (%d): se usa la suya", cfg.out);
        }
    }
    if (videoGetResolution(id, &res) != 0) { say("rsx: videoGetResolution fallo"); return -1; }
    memset(&vc, 0, sizeof vc);
    vc.resolution = id; vc.format = VIDEO_BUFFER_FORMAT_XRGB; vc.pitch = res.width * 4; vc.aspect = st.displayMode.aspect == VIDEO_ASPECT_4_3 || st.displayMode.aspect == VIDEO_ASPECT_16_9 ? st.displayMode.aspect : VIDEO_ASPECT_AUTO;
    if (videoConfigure(VIDEO_PRIMARY, &vc, NULL, 0) != 0) { say("rsx: videoConfigure fallo"); return -1; }
    dw = res.width; dh = res.height; dpitch = res.width * 4;
    {
        /* the console's own setting says the shape of the screen; with none, the pixels are taken as square */
        int a = st.displayMode.aspect;
        disp_aspect = a == VIDEO_ASPECT_4_3 ? 4.0f / 3.0f : a == VIDEO_ASPECT_16_9 ? 16.0f / 9.0f : (float)dw / (float)dh;
        sayf("rsx: video %ux%u, pantalla %s (aspecto del sistema %d)", dw, dh, disp_aspect < 1.5f ? "4:3" : "16:9", a);
    }
    gcmSetFlipMode(GCM_FLIP_VSYNC);
    for (i = 0; i < 2; i++) {
        fbuf[i] = rsxMemalign(64, dpitch * dh);
        if (!fbuf[i] || rsxAddressToOffset(fbuf[i], &foff[i]) != 0) { say("rsx: sin memoria de video"); return -1; }
        gcmSetDisplayBuffer(i, foff[i], dpitch, dw, dh);
        memset(fbuf[i], 0, dpitch * dh);
    }
    gcmResetFlipStatus();
    return 0;
}

static uint64_t nflip;
static void wait_flip(void) {
    uint32_t n = 0;
    while (gcmGetFlipStatus() != 0) {
        usleep(200);
        if (++n == 15000) {
            static int rep;
            if (rep++ < 5) {
                gcmControlRegister* c = gcmGetControlRegister();
                sayf("rsx: FLIP COLGADO 3 s: get=%08x put=%08x ref=%08x frame=%llu", c->get, c->put, c->ref, (unsigned long long)nflip);
            }
            break;
        }
    }
    gcmResetFlipStatus();
}

/* pad -> the board's bits (JVS) through each player's profile (input.c, set in the start menu: menu.c). Player n reads the
   physical pad cfg.pad[n]. */
static padInfo pinfo;
static int pad_coin, pad_shot, pad_dbg, pad_sweep;
static IN_PROFILE prof[2];
static IN_STATE in_st[2];
static int dbg;      /* debug hotkeys and the detailed log: the menu's option or a debug.txt in USRDIR */
static uint32_t pad_empty[2];     /* reads with no new data (counted, for the log) */
static int pad_raw(int port, PAD_RAW* r) {
    padData d;
    static PAD_RAW last[7];     /* a poll with no new data (len 0) or a failed read isn't the pad letting go: the last state holds */
    memset(r, 0, sizeof *r);
    r->lx = r->ly = r->rx = r->ry = 128;
    if (port < 0 || port > 6 || ioPadGetInfo(&pinfo) != 0 || !pinfo.status[port]) { if (port >= 0 && port <= 6) memset(&last[port], 0, sizeof last[port]); return 0; }
    if (ioPadGetData((u32)port, &d) != 0 || d.len == 0) { pad_empty[port < 2 ? port : 1]++; *r = last[port]; return r->connected; }
    r->connected = 1;
    r->lx = (uint8_t)d.ANA_L_H; r->ly = (uint8_t)d.ANA_L_V; r->rx = (uint8_t)d.ANA_R_H; r->ry = (uint8_t)d.ANA_R_V;
    r->buttons = (d.BTN_UP ? 1u << PI_UP : 0) | (d.BTN_DOWN ? 1u << PI_DOWN : 0) | (d.BTN_LEFT ? 1u << PI_LEFT : 0) | (d.BTN_RIGHT ? 1u << PI_RIGHT : 0)
        | (d.BTN_CROSS ? 1u << PI_CROSS : 0) | (d.BTN_CIRCLE ? 1u << PI_CIRCLE : 0) | (d.BTN_SQUARE ? 1u << PI_SQUARE : 0) | (d.BTN_TRIANGLE ? 1u << PI_TRIANGLE : 0)
        | (d.BTN_L1 ? 1u << PI_L1 : 0) | (d.BTN_L2 ? 1u << PI_L2 : 0) | (d.BTN_L3 ? 1u << PI_L3 : 0)
        | (d.BTN_R1 ? 1u << PI_R1 : 0) | (d.BTN_R2 ? 1u << PI_R2 : 0) | (d.BTN_R3 ? 1u << PI_R3 : 0)
        | (d.BTN_START ? 1u << PI_START : 0) | (d.BTN_SELECT ? 1u << PI_SELECT : 0);
    last[port] = *r;
    return 1;
}
void app_say(const char* s) { say(s); }
static int pad_menu, sel_hold[2], restart_req;
static uint32_t pad_bits(int player) {
    PAD_RAW r;
    IN_OUT o;
    pad_raw(cfg.pad[player], &r);
    in_step(&in_st[player], &prof[player], &r, &o);
    if (dbg) {
        /* the log of what the pad gives and what the board gets, at each change (the first 600), to find a held direction that lets go */
        static uint16_t lj[2]; static uint32_t lb[2], n; static unsigned fr;
        fr++;
        if ((o.jvs != lj[player] || r.buttons != lb[player]) && n < 600) {
            n++;
            sayf("pad%d: lectura %u botones=%06x stick=%02x,%02x,%02x,%02x -> tablero=%04x (lecturas vacias %u)", player + 1, fr, r.buttons, r.lx, r.ly, r.rx, r.ry, o.jvs, pad_empty[player]);
            lj[player] = o.jvs; lb[player] = r.buttons;
        }
    }
    /* SELECT held for 1.5 s: the settings menu (the coin is the free play's, so it costs nothing) */
    if (o.pressed & (1u << PI_SELECT)) { if (++sel_hold[player] == 90) pad_menu = 1; } else sel_hold[player] = 0;
    if (o.events[HK_COIN]) pad_coin = 1;
    if (dbg && o.events[HK_SHOT]) pad_shot = 1;
    if (dbg && o.events[HK_DEBUG]) pad_dbg = 1;
    if (dbg && o.events[HK_SWEEP]) pad_sweep = 1;
    return o.jvs;
}

/* the start menu's screen: its canvas (UI_PW x UI_PH) scaled smoothly to the 4:3 box of the display */
static int menu_cur, menu_first = 1;
static int menu_quit(void) { sysUtilCheckCallback(); return quit_req; }

/* the training readout (docs/PLAN-LAB-INTERACCIONES.md, phase 5): what the menu's Entrenamiento screen switches, live (cfg.tr_*; a
   training.txt in USRDIR also turns the readout on). The state of both fighters, the current move's startup / active / recovery, the frame
   advantage after each contact, the frame meter and the cheats; the numbers are the lab's (train.h) */
static TRAIN trn; static int trn_ready;
static uint32_t trn_sig, trn_hsig; static int trn_shown, trn_skip;
static uint32_t box_px[TV_BW * TV_BH]; static int box_shown;
static double trn_ms, trn_box_ms, trn_pre_ms, trn_cmp_ms, trn_up_ms;   /* what the training costs a frame, summed over the 120 of a log line */
static int trn_nhb; static uint32_t trn_hbptr;   /* the boxes of this frame, asked of the module in trn_pre: the sound's thread is inside it once snd_kick has run */
static void box_frame(int on) {
    if (!on) { if (box_shown) { rdg_set_boxes(NULL); box_shown = 0; } return; }
    static int plo, phi;   /* rows the previous frame's boxes covered: they are cleared in box_px, so they are copied too */
    int lo, hi;
    if (!box_shown) { plo = 0; phi = TV_BH - 1; }   /* first frame (or after being off): everything */
    tv_boxes(box_px, MEM + trn_hbptr, trn_nhb);
    lo = plo < tv_ylo ? plo : tv_ylo; hi = phi > tv_yhi ? phi : tv_yhi;
    rdg_set_boxes_rows(box_px, lo, hi);
    plo = tv_ylo; phi = tv_yhi;
    box_shown = 1;
}
/* everything that calls into the module, before snd_kick (the module is one thread at a time: they share its shadow stack pointer) */
static void trn_pre(const CFG* cfg) {
    if (!cfg->tr_ses) { trn.fighting = 0; trn_nhb = 0; return; }   /* the training view, cheats and dummy belong to the training mode only */
    train_update(&trn, MEM, (uint32_t)inst.w2c_memory.size);
    train_cheats(&trn, MEM, cfg->tr_life, cfg->tr_gauge, cfg->tr_clock);
    trn_nhb = 0;
    if (cfg->tr_box && trn.fighting) { trn_nhb = (int)w2c_cvs2_cvs2_hitboxes(&inst); trn_hbptr = w2c_cvs2_cvs2_hitbox_ptr(&inst); }
}
static void trn_frame(const CFG* cfg, int on_screen) {
    int i, j, show = cfg->tr_read || cfg->tr_meter || cfg->tr_stats, y1;
    uint32_t sig = 2166136261u, hsig = 2166136261u, *p;
    char tx[5][64];
    if (!on_screen) return;
    { uint64_t tb0 = now_tb(); box_frame(cfg->tr_box && trn.fighting); trn_box_ms += ms_since(tb0); }
    if (!show || !trn.fighting) { if (trn_shown) { rdg_set_overlay(NULL, 0, 0, 0, 0); trn_shown = 0; } trn_sig = 0; trn_hsig = 0; return; }   /* menus, select, intros: nothing on screen */
    train_text(&trn, tx);
    if (cfg->tr_stats) { char tb[TRAIN_ROWS][32]; int sd; for (sd = 0; sd < 2; sd++) { train_table(&trn, sd, tb); for (i = 0; i < TRAIN_ROWS; i++) for (j = 0; tb[i][j]; j++) sig = (sig ^ (uint8_t)tb[i][j]) * 16777619u; } }
    for (i = 0; i < 5; i++) for (j = 0; tx[i][j]; j++) sig = (sig ^ (uint8_t)tx[i][j]) * 16777619u;
    sig = (sig ^ (uint32_t)(cfg->tr_read * 4 + cfg->tr_meter * 2 + cfg->tr_stats)) * 16777619u;
    for (i = 0; i < 2; i++) for (j = 0; j < TRAIN_HIST; j++) hsig = (hsig ^ trn.hist[i][j]) * 16777619u;
    /* the strip is a lot of pixels to compose and to copy (3 ms measured on the PS3 when done every frame): it is redrawn when something
       changed, but no more often than every third frame (20 Hz reads the same to the eye) */
    if (trn_shown && ++trn_skip < 3) return;
    if (trn_shown && sig == trn_sig && hsig == trn_hsig) { trn_skip = 2; return; }   /* nothing changed: look again next frame */
    trn_sig = sig; trn_hsig = hsig; trn_skip = 0;
    { uint64_t t0 = now_tb(); p = tv_strip(&trn, cfg->tr_read, cfg->tr_meter, cfg->tr_stats, &y1); trn_cmp_ms += ms_since(t0); }
    { uint64_t t0 = now_tb(); rdg_set_overlay(p, UI_PW, (uint32_t)(y1 - TRN_Y0) * UI_S, TRN_Y0, y1); trn_up_ms += ms_since(t0); }
    trn_shown = 1;
}

/* the 1v1 training session (cfg.tr_ses): the game runs by itself, with no picture and no sound, from its start to a live fight between the
   characters, grooves and stage of the menu (train_boot.h: the pad presses a player would make, and a few writes over what the selects
   picked). A progress bar keeps the screen alive; the module is the only thread running. */
static void menu_present(const uint32_t* px);
static void trn_session(const CFG* cfg, int* curp) {
    TBOOT tb;
    unsigned f; int stable = 0;
    memset(&tb, 0, sizeof tb);
    tb.ch[0] = cfg->tr_ch[0]; tb.ch[1] = cfg->tr_ch[1]; tb.gr[0] = cfg->tr_gr[0]; tb.gr[1] = cfg->tr_gr[1]; tb.stage = cfg->tr_stage; tb.ratio[0] = cfg->tr_ratio[0]; tb.ratio[1] = cfg->tr_ratio[1];
    tb.pl = w2c_cvs2_cvs2_lab_addr(&inst, 0); tb.plsz = w2c_cvs2_cvs2_lab_addr(&inst, 1); tb.sy = w2c_cvs2_cvs2_lab_addr(&inst, 2);
    tb.stage_addr = w2c_cvs2_cvs2_lab_addr(&inst, 7); tb.force_at = 1000;   /* before the select loads the faces: the portraits then match the fighters */
    sayf("sesion 1v1: P1 %d/%d, P2 %d/%d, escenario %d", tb.ch[0], tb.gr[0], tb.ch[1], tb.gr[1], tb.stage);
    menu_cur = *curp; menu_first = 1;
    for (f = 0; f < 6000 && !quit_req; f++) {
        int coin = 0;
        uint32_t p1 = tb_bits(0, f, &coin), p2 = tb_bits(1, f, &coin);
        if (f % 8 == 0) sysUtilCheckCallback();
        tb_force(&tb, MEM, f);
        w2c_cvs2_cvs2_input(&inst, p1, p2, coin, 0);
        w2c_cvs2_cvs2_frame(&inst, 0);
        w2c_cvs2_cvs2_snd_frame(&inst);   /* the sound's frame as in normal play (its output dropped): the game's music commands are taken in order, not all at once when it starts */
        if (f % 25 == 0) {
            unsigned w = f > 2500 ? 500 : f / 5;
            ui_clear(RGB(10, 12, 28));
            ui_text_c(UI_W / 2, 190, "Preparando el entrenamiento 1v1...", RGB(255, 255, 255), 1);
            ui_rect(70, 250, 500, 14, RGB(40, 44, 70));
            ui_rect(70, 250, (int)w, 14, RGB(240, 200, 70));
            menu_present(ui_px);
        }
        if (f > 2300 && tb_live(&tb, MEM)) { if (++stable >= 30) break; } else stable = 0;
    }
    sayf("sesion 1v1: la pelea esta lista (frame %u)", f);
    *curp = menu_cur;
    wait_flip();
}

static inline uint32_t lerp8(uint32_t a, uint32_t b, uint32_t t) {   /* a to b by t/256, the channels in two halves */
    uint32_t rb = (((a & 0x00FF00FFu) * (256 - t) + (b & 0x00FF00FFu) * t) >> 8) & 0x00FF00FFu;
    uint32_t g = (((a & 0x0000FF00u) * (256 - t) + (b & 0x0000FF00u) * t) >> 8) & 0x0000FF00u;
    return rb | g;
}
static void menu_present(const uint32_t* px) {
    uint32_t w = rdg_dst_w(dw, dh), x0 = (dw - w) / 2, x, y;
    static uint32_t xi[2048], xf[2048];
    uint32_t* dst;
    static unsigned np;
    static uint32_t prev[UI_PW * UI_PH];
    static int was_xmb;
    sysUtilCheckCallback();
    /* the XMB needs the app to keep flipping, so when nothing is drawn the last picture is flipped again (cheap) */
    if (!menu_first && xmb_open) {
        static int xmb_ms = -1;
        wait_flip();
        if (xmb_ms < 0) {   /* xmb.txt in USRDIR: ms between flips while the XMB is open (default 15) */
            FILE* t = fopen(USR "xmb.txt", "rb");
            int v = 15;
            if (t) { if (fscanf(t, "%d", &v) != 1) v = 15; fclose(t); }
            xmb_ms = v < 1 ? 1 : v > 1000 ? 1000 : v;
            sayf("xmb: flip cada %d ms", xmb_ms);
        }
        if (!was_xmb) {     /* the XMB just opened: a still picture (pausa.png in USRDIR, else the side-frame art), in both buffers */
            static uint32_t* still;
            uint32_t yy, b2;
            if (!still && (still = malloc((size_t)dw * dh * 4))) sayf("xmb: imagen fija %s", frame_build(still, (int)dw, (int)dh, 2, USR "pausa.png") == 2 ? "pausa.png" : "arte propio");
            if (still) for (b2 = 0; b2 < 2; b2++) for (yy = 0; yy < dh; yy++) memcpy(fbuf[b2] + (size_t)yy * (dpitch / 4), still + (size_t)yy * dw, (size_t)dw * 4);
            was_xmb = 1;
        }
        gcmSetFlip(gctx, menu_cur); rsxFlushBuffer(gctx); gcmSetWaitFlip(gctx);   /* both buffers hold the same picture: normal double buffering */
        menu_cur ^= 1;
        usleep((useconds_t)xmb_ms * 1000);
        return;
    }
    if (menu_first) np = 0;
    /* nothing changed on the canvas: no new picture, just a short wait (scaling to the screen is the heavy part) */
    if (!menu_first && !was_xmb && !memcmp(prev, px, sizeof prev)) {
        wait_flip(); gcmSetFlip(gctx, menu_cur ^ 1); rsxFlushBuffer(gctx); gcmSetWaitFlip(gctx); usleep(15000); return;
    }
    was_xmb = 0;
    memcpy(prev, px, sizeof prev);
    if (np < 2 || (menu_ingame && np % 120 == 0)) sayf("menu: cuadro %u%s", np, menu_ingame ? " (en el juego)" : "");
    np++;
    if (!menu_first) wait_flip();
    menu_first = 0;
    dst = fbuf[menu_cur];
    if (w > 2048) w = 2048;
    for (x = 0; x < w; x++) {       /* bilinear: the canvas is sampled at the middle of each screen pixel */
        int64_t p = ((int64_t)(2 * x + 1) * UI_PW * 128) / w - 128;       /* in 1/256 of a canvas pixel */
        if (p < 0) p = 0;
        xi[x] = (uint32_t)(p >> 8); xf[x] = (uint32_t)(p & 255);
        if (xi[x] >= UI_PW - 1) { xi[x] = UI_PW - 2; xf[x] = 255; }
    }
    for (y = 0; y < dh; y++) {
        int64_t p = ((int64_t)(2 * y + 1) * UI_PH * 128) / dh - 128;
        uint32_t yi, yf;
        const uint32_t *r0, *r1;
        uint32_t* d = dst + (size_t)y * (dpitch / 4) + x0;
        if (p < 0) p = 0;
        yi = (uint32_t)(p >> 8); yf = (uint32_t)(p & 255);
        if (yi >= UI_PH - 1) { yi = UI_PH - 2; yf = 255; }
        r0 = px + (size_t)yi * UI_PW; r1 = r0 + UI_PW;
        for (x = 0; x < w; x++) {
            uint32_t i = xi[x], f = xf[x];
            d[x] = lerp8(lerp8(r0[i], r0[i + 1], f), lerp8(r1[i], r1[i + 1], f), yf);
        }
    }
    gcmSetFlip(gctx, menu_cur);
    rsxFlushBuffer(gctx);
    gcmSetWaitFlip(gctx);
    menu_cur ^= 1;
    usleep(15000);
}


/* ---- audio: the game's frames (44100 Hz) resampled to cellAudio's 48000 Hz into a ring; a thread feeds the blocks ---- */
#define ARING 16384u
static float aring[ARING * 2];
static volatile uint32_t aw, ar;
static volatile int a_quit, a_ok;
static uint32_t a_under, a_over, a_pushed;
static double a_x, a_ratio_adj;
static float a_carry[2];
static sys_ppu_thread_t a_thread;
static u32 a_port = 0xffffffffu;
static audioPortConfig a_cfg;
static sys_event_queue_t a_q;
static sys_ipc_key_t a_key;
#define A_BLOCKS 8

static int audio_open(void) {
    audioPortParam par;
    if (audioInit() != 0) return -1;
    memset(&par, 0, sizeof par);
    par.numChannels = AUDIO_PORT_2CH; par.numBlocks = AUDIO_BLOCK_8; par.attrib = 0; par.level = 1.0f;
    if (audioPortOpen(&par, &a_port) != 0) return -2;
    if (audioGetPortConfig(a_port, &a_cfg) != 0) return -3;
    if (audioCreateNotifyEventQueue(&a_q, &a_key) != 0) return -4;
    if (audioSetNotifyEventQueue(a_key) != 0) return -5;
    sysEventQueueDrain(a_q);
    memset((void*)(uintptr_t)a_cfg.audioDataStart, 0, (size_t)A_BLOCKS * 2 * AUDIO_BLOCK_SAMPLES * sizeof(float));
    if (audioPortStart(a_port) != 0) return -6;
    return 0;
}

static void audio_thread(void* arg) {
    uint32_t last = (uint32_t)(*(volatile u64*)(uintptr_t)a_cfg.readIndex % A_BLOCKS), wi = (last + 1) % A_BLOCKS;
    int queued = 1;
    (void)arg;
    while (!a_quit) {
        float* dst;
        uint32_t avail, k, i;
        for (;;) {
            uint32_t cur = (uint32_t)(*(volatile u64*)(uintptr_t)a_cfg.readIndex % A_BLOCKS);
            int d = (int)((cur + A_BLOCKS - last) % A_BLOCKS);
            last = cur; queued -= d;
            if (queued < 1) { wi = (cur + 1) % A_BLOCKS; queued = 1; }
            if (queued < A_BLOCKS - 1) break;
            { sys_event_t ev; sysEventQueueReceive(a_q, &ev, 50 * 1000); }
            if (a_quit) goto out;
        }
        dst = (float*)(uintptr_t)a_cfg.audioDataStart + (size_t)wi * 2 * AUDIO_BLOCK_SAMPLES;
        __sync_synchronize();
        avail = aw - ar;
        k = avail < AUDIO_BLOCK_SAMPLES ? avail : AUDIO_BLOCK_SAMPLES;
        for (i = 0; i < k; i++) { uint32_t r = (ar + i) & (ARING - 1); dst[2 * i] = aring[2 * r]; dst[2 * i + 1] = aring[2 * r + 1]; }
        for (; i < AUDIO_BLOCK_SAMPLES; i++) { dst[2 * i] = 0; dst[2 * i + 1] = 0; }
        if (k < AUDIO_BLOCK_SAMPLES && a_pushed > 4) a_under++;
        __sync_synchronize();
        ar += k;
        wi = (wi + 1) % A_BLOCKS; queued++;
    }
out:
    sysThreadExit(0);
}

/* n stereo frames of 16-bit little-endian samples at 44100 Hz, as the module's memory has them */
static void audio_push(const uint8_t* le, uint32_t n) {
    uint32_t w = aw, fill = aw - ar;
    double target = 2400.0, adj = ((double)fill - target) / target * 0.01;
    double ratio, x = a_x;
    int32_t i;
    if (adj > 0.02) adj = 0.02; if (adj < -0.02) adj = -0.02;
    a_ratio_adj = adj;
    ratio = 44100.0 / 48000.0 * (1.0 + adj);
    while (x < (double)n - 1.0) {
        int i0 = (int)floor(x);
        double fr = x - (double)i0;
        float l0, r0, l1, r1;
        if (i0 < 0) { l0 = a_carry[0]; r0 = a_carry[1]; }
        else { int16_t a = (int16_t)(le[i0 * 4] | le[i0 * 4 + 1] << 8), b = (int16_t)(le[i0 * 4 + 2] | le[i0 * 4 + 3] << 8); l0 = (float)a / 32768.0f; r0 = (float)b / 32768.0f; }
        { int16_t a = (int16_t)(le[(i0 + 1) * 4] | le[(i0 + 1) * 4 + 1] << 8), b = (int16_t)(le[(i0 + 1) * 4 + 2] | le[(i0 + 1) * 4 + 3] << 8); l1 = (float)a / 32768.0f; r1 = (float)b / 32768.0f; }
        if (w - ar >= ARING - 1) { a_over++; }
        else {
            aring[(w & (ARING - 1)) * 2] = l0 + (l1 - l0) * (float)fr;
            aring[(w & (ARING - 1)) * 2 + 1] = r0 + (r1 - r0) * (float)fr;
            w++;
        }
        x += ratio;
    }
    x -= (double)n;
    i = (int32_t)n - 1;
    if (n) {
        int16_t a = (int16_t)(le[i * 4] | le[i * 4 + 1] << 8), b = (int16_t)(le[i * 4 + 2] | le[i * 4 + 3] << 8);
        a_carry[0] = (float)a / 32768.0f; a_carry[1] = (float)b / 32768.0f;
    }
    a_x = x;
    __sync_synchronize();
    aw = w;
    a_pushed++;
}

/* ---- the sound's frame on a thread of its own (docs/PLAN-OPTIM-PPU.md, step 5) ----
   The game's frame is over; the sound is made from what it left, and nothing in the module runs again until it is done:
   the thread works while the main one builds and sends the picture (rdx_build, the GPU), then sn_join waits for it before
   the next call into the module (they share its globals, the shadow stack's pointer among them). The same calls in the
   same order as before, so the sound is the same; only when it runs changes. novsnd.txt: back to one thread. */
static sys_sem_t sn_go, sn_done;
static volatile int sn_quit, sn_busy, sn_on;
static volatile double sn_ms;
static sys_ppu_thread_t sn_thread;
static void snd_job(void) {
    uint64_t ts = now_tb();
    u32 n = w2c_cvs2_cvs2_snd_frame(&inst), p = w2c_cvs2_cvs2_snd_ptr(&inst);
    if (a_ok && p && n && n < 4096) audio_push(inst.w2c_memory.data + p, n);
    sn_ms += ms_since(ts);
}
static void snd_thread_main(void* arg) {
    (void)arg;
    for (;;) {
        sysSemWait(sn_go, 0);
        if (sn_quit) break;
        snd_job();
        __sync_synchronize();
        sysSemPost(sn_done, 1);
    }
    sysThreadExit(0);
}
static void snd_start(void) {
    sys_sem_attr_t at;
    memset(&at, 0, sizeof at);
    at.attr_protocol = SYS_SEM_ATTR_PROTOCOL; at.attr_pshared = SYS_SEM_ATTR_PSHARED;
    if (sysSemCreate(&sn_go, &at, 0, 1) != 0 || sysSemCreate(&sn_done, &at, 0, 1) != 0) return;
    if (sysThreadCreate(&sn_thread, snd_thread_main, NULL, 900, 1u << 20, THREAD_JOINABLE, "snd") == 0) sn_on = 1;
}
static void snd_kick(void) { if (sn_on) { sn_busy = 1; __sync_synchronize(); sysSemPost(sn_go, 1); } else snd_job(); }
static double snd_join(void) {
    uint64_t t0;
    if (!sn_busy) return 0.0;
    t0 = now_tb();
    sysSemWait(sn_done, 0);
    sn_busy = 0;
    return ms_since(t0);
}

/* heartbeat: every 5 s, where cvs2_init is (counters of the host's calls), into trace.txt; stops when the game is up */
extern volatile uint32_t tr_create, tr_restart, tr_switch, tr_last_to, tr_rom_off, tr_rom_size;
static volatile int hb_stop;
static sys_ppu_thread_t hb_thread;
static void hb_run(void* arg) {
    uint32_t n = 0;
    (void)arg;
    while (!hb_stop) {
        FILE* f;
        sysUsleep(5000000);
        if (hb_stop) break;
        f = fopen(USR "trace.txt", "a");
        if (f) {
            fprintf(f, "t=%us rom_reads=%u (ultima off=%u size=%u) coro: crear=%u reiniciar=%u switch=%u (a id %u)\n",
                    (unsigned)(++n * 5), (unsigned)rom_reads, (unsigned)tr_rom_off, (unsigned)tr_rom_size, (unsigned)tr_create,
                    (unsigned)tr_restart, (unsigned)tr_switch, (unsigned)tr_last_to);
            fclose(f);
        }
    }
    sysThreadExit(0);
}

/* the menu's picture of the game: the RSX surface at 640x480, averaged down if it was drawn at twice that */
static void save_cover(const char* name);
static int shots_done;
static uint32_t auto_cool, auto_last, slow_run;
static int shot_lite;
static const char* cover_name;     /* a capture for the start menu: the game's Japan warning and its Ratio Match, taken once from the user's own copy */
static uint32_t tfail_acc, tfail_logged;
static void save_ppm(const char* name, const uint8_t* mem_or_null, const uint32_t* px, uint32_t w, uint32_t h, uint32_t pitch_words, int le_raw) {
    char path[160], hd[32];
    uint32_t y, x;
    uint8_t* row;
    FILE* f;
    snprintf(path, sizeof path, USR "%s", name);
    f = fopen(path, "wb");
    if (!f) { snprintf(path, sizeof path, "/dev_hdd0/tmp/%s", name); f = fopen(path, "wb"); }
    if (!f) { sayf("no pude escribir %s", name); return; }
    fprintf(f, "P6\n%u %u\n255\n", w, h);
    (void)hd; (void)mem_or_null;
    row = malloc(w * 3);
    for (y = 0; row && y < h; y++) {
        for (x = 0; x < w; x++) {
            uint32_t c = px[(size_t)y * pitch_words + x];
            if (le_raw) c = __builtin_bswap32(c);
            row[x * 3] = (uint8_t)(c >> 16); row[x * 3 + 1] = (uint8_t)(c >> 8); row[x * 3 + 2] = (uint8_t)c;
        }
        fwrite(row, 1, w * 3, f);
    }
    free(row);
    fclose(f);
}

static void save_cover(const char* name) {
    static uint32_t small[640 * 480];
    const uint32_t* r = rdg_rt();
    int sc = rdg_scale(), x, y, i, j;
    for (y = 0; y < 480; y++) for (x = 0; x < 640; x++) {
        uint32_t rr = 0, gg = 0, bb = 0;
        for (j = 0; j < sc; j++) for (i = 0; i < sc; i++) { uint32_t c = r[(size_t)(y * sc + j) * 640 * sc + x * sc + i]; rr += c >> 16 & 255; gg += c >> 8 & 255; bb += c & 255; }
        rr /= (uint32_t)(sc * sc); gg /= (uint32_t)(sc * sc); bb /= (uint32_t)(sc * sc);
        small[y * 640 + x] = rr << 16 | gg << 8 | bb;
    }
    save_ppm(name, NULL, small, 640, 480, 640, 0);
}
int main(void) {
    static const char* roms[] = { "/dev_usb000/SNKGD_SL.BIN", "/dev_usb001/SNKGD_SL.BIN", USR "SNKGD_SL.BIN",
        "/dev_hdd0/tmp/SNKGD_SL.BIN", "/dev_hdd0/SNKGD_SL.BIN" };
    static const unsigned shot_frames[] = { 0xFFFFFFFFu };   /* no fixed captures: they froze the intro for a second */
    static char press[512] = "1000:start";
    static RDX_FRAME rf;
    unsigned f, k;
    int autoplay = 1, stage = 9;
    uint64_t t_start, tg, tb, td, tw;
    double sg = 0, sb = 0, sd = 0, sw = 0, wmax = 0, ss = 0, sj = 0;
    uint32_t lay[L_WORDS];
    int pending_shot = -1;
    uint32_t pend_dbg = 0;
    char sb_[1024];
    for (k = 1500; k <= 2580; k += 120) { char b[32]; snprintf(b, sizeof b, ",%u:b1", k); strcat(press, b); }
    setenv("CVS2_PRESS", press, 1);
    logf1 = fopen(USR "cvs2_rsx.txt", "w");
    logf2 = fopen("/dev_hdd0/tmp/cvs2_rsx.txt", "w");
    say("cvs2 arcade: wasm2c + RSX (F3)");
    /* stage.txt (one digit) stops the start at a step, to find what hangs: 1 memory+ROM, 2 video+audio, 3 module
       instantiated, 4 cvs2_init, 5 render ready; no file: everything */
    { FILE* t = fopen(USR "stage.txt", "rb"); if (t) { int c = fgetc(t); fclose(t); if (c >= '1' && c <= '9') stage = c - '0'; sayf("stage.txt: etapa %d", stage); } }
#define STAGE_STOP(n) do { if (stage == (n)) { sayf("etapa %d ok: fin", (n)); return 0; } } while (0)
    { FILE* t = fopen(USR "novmx.txt", "rb"); if (t) { fclose(t); rdx_novmx = 1; say("vertices por la ruta escalar (novmx.txt)"); } }
    { FILE* t = fopen(USR "vmxcheck.txt", "rb"); if (t) { fclose(t); rdx_selfcheck = 1; say("comprobacion vmx contra escalar (vmxcheck.txt)"); } }
    {
        void* p = malloc(120u << 20);
        sayf("sonda de memoria: malloc(120 MB) = %s", p ? "ok" : "FALLA");
        free(p);
    }
    for (k = 0; k < sizeof roms / sizeof roms[0] && rom == NULL; k++) {
        rom = fopen(roms[k], "rb");
        if (rom) sayf("imagen: %s", roms[k]);
    }
    if (!rom) { say("SNKGD_SL.BIN no encontrado (USB o USRDIR)"); return 1; }
    fseek(rom, 0, SEEK_END); rom_size = (uint32_t)ftell(rom);
    menu_rom_size = rom_size;
    sayf("imagen: %u bytes (se esperan %u)%s", (unsigned)rom_size, (unsigned)MENU_ROM_BYTES, rom_size == MENU_ROM_BYTES ? "" : " TAMANO INCORRECTO");
    {
        sys_sem_attr_t at;
        memset(&at, 0, sizeof at);
        at.attr_protocol = SYS_SEM_ATTR_PROTOCOL; at.attr_pshared = SYS_SEM_ATTR_PSHARED;
        sysSemCreate(&main_coro.sem, &at, 0, 1);
    }
    STAGE_STOP(1);
    sysUtilRegisterCallback(0, sysutil_cb, NULL);
    cfg_set_dir(USR);
    cfg_load(&cfg);
    if (video_init() != 0) return 3;
    ioPadInit(7);
    rdg_set_layout(disp_aspect, cfg.stretch);
    {
        /* the start menu, before anything of the game loads. nomenu.txt skips it (for testing over FTP) */
        FILE* t = fopen(USR "nomenu.txt", "rb");
        int skip = t != NULL, k2;
        if (t) fclose(t);
        { FILE* o = fopen(USR "sesion_ya.tmp", "rb"); if (o) { fclose(o); remove(USR "sesion_ya.tmp"); skip = 1; } }   /* the in-game menu asked for a session or the normal mode: straight to the game */
        for (k2 = 0; k2 < 2; k2++) { int i = prof_find(cfg.profile[k2]); prof_get(i < 0 ? 0 : i, &prof[k2]); }
        if (skip) say("menu de arranque omitido (nomenu.txt o reinicio pedido por el menu)");
        else {
            uint8_t hdr[256];
            MENU_HOST mh = { pad_raw, menu_present, menu_quit };
            long pos = ftell(rom);
            memset(hdr, 0, sizeof hdr);
            fseek(rom, 0, SEEK_SET); fread(hdr, 1, sizeof hdr, rom); fseek(rom, pos, SEEK_SET);
            say("menu de arranque");
            if (!menu_run(&mh, hdr, sizeof hdr, USR, &cfg, prof)) { say("menu: salida sin jugar"); sysProcessExit(0); }
            cfg.tr_go = 0;      /* the session (if asked for) starts with this run of the game */
        }
        rdg_set_layout(disp_aspect, cfg.stretch);       /* the menu may have changed it */
        sayf("controles: 1P %s (mando %d), 2P %s (mando %d); autoplay %d, modelos RSX %d, sonido en hilo %d", prof[0].name, cfg.pad[0] + 1, prof[1].name, cfg.pad[1] + 1, cfg.autoplay, cfg.gputl, cfg.snd_thread);
        autoplay = cfg.autoplay;
        { FILE* t = fopen(USR "debug.txt", "rb"); int has = t != NULL; if (t) fclose(t); dbg = cfg.debug || has; }
        sayf("depuracion: %s", dbg ? "si (atajos y registro detallado)" : "no");
    }
    {
        int rc = audio_open();
        if (rc == 0 && sysThreadCreate(&a_thread, audio_thread, NULL, 800, 0x10000, THREAD_JOINABLE, "audio") == 0) { a_ok = 1; say("audio: cellAudio 48 kHz abierto"); }
        else sayf("audio: no disponible (%d): sin sonido", rc);
    }
    STAGE_STOP(2);
    t_start = now_tb();
    say("modulo: instanciando");
    wasm_rt_init();
    wasm2c_cvs2_instantiate(&inst, &env_i, &wasi_i);
    say("modulo: _initialize");
    w2c_cvs2_0x5Finitialize(&inst);
    say("modulo: listo");
    main_coro.wsp = inst.w2c_0x5F_stack_pointer;
    STAGE_STOP(3);
    if (dbg) { FILE* f = fopen(USR "trace.txt", "w"); if (f) { fputs("heartbeat de cvs2_init\n", f); fclose(f); } }
    if (dbg) sysThreadCreate(&hb_thread, hb_run, NULL, 900, 0x4000, THREAD_JOINABLE, "hb");
    if (w2c_cvs2_cvs2_init(&inst) != 0) { say("cvs2_init fallo"); return 2; }
    hb_stop = 1;
    STAGE_STOP(4);
    sayf("juego listo en %.2f s", ms_since(t_start) / 1000.0);
    {
        u32 lp = w2c_cvs2_malloc(&inst, 4 * L_WORDS);
        w2c_cvs2_cvs2_rd_layout(&inst, lp);
        memcpy(lay, MEM + lp, sizeof lay);
        for (k = 0; k < L_WORDS; k++) lay[k] = __builtin_bswap32(lay[k]);   /* the module's memory is little-endian */
        sayf("layout: frame=%u tri=%u state=%u", lay[L_FRAME], lay[L_TRI_SIZE], lay[L_STATE_SIZE]);
    }
    rdg_set_scale(cfg.scale2 ? 2 : 1);
    sayf("resolucion interna: %s; pantalla %s%s; marco %d", cfg.scale2 ? "2x (1280x960)" : "1x (640x480)", disp_aspect < 1.5f ? "4:3" : "16:9", cfg.stretch ? " estirada" : "", cfg.frame);
    if (rdg_init(gctx, dw, dh, dpitch, lay, say) != 0) { say("rdg_init fallo: sin render"); return 4; }
    if (cfg.frame && rdg_dst_w(dw, dh) < dw) {
        uint32_t* fp = malloc((size_t)dw * dh * 4);
        if (fp) {
            int used = frame_build(fp, (int)dw, (int)dh, cfg.frame, USR "marco.png");
            rdg_set_frame(fp);
            sayf("marco lateral: %s", used == 2 ? "marco.png" : cfg.frame == 2 ? "arte propio (marco.png no se pudo leer)" : "arte propio");
            free(fp);
        }
    }
    { FILE* t = fopen(USR "training.txt", "rb"); if (t) { fclose(t); cfg.tr_read = 1; say("training.txt: lectura en pantalla activada"); }
    }
    { train_reset(&trn, w2c_cvs2_cvs2_lab_addr(&inst, 0), w2c_cvs2_cvs2_lab_addr(&inst, 1), w2c_cvs2_cvs2_lab_addr(&inst, 2)); trn_ready = 1; }
    STAGE_STOP(5);
    say("bucle");
    {
        int cur = menu_cur;
        uint64_t t_loop = now_tb(), t_all = now_tb();
        /* the arcade board's speed: 59.79 game frames a second (rate.txt in USRDIR: another number from 50 to 70, or 0 for one
           game frame per refresh). The game's sound and timer follow it (cvs2_set_rate); the display is slightly faster, so
           the game waits and the last picture is shown again once in a while */
        double rate = 59.79, pace_off = 0, gdone = 0;
        uint64_t t_pace = now_tb();
        unsigned repeats = 0;
        { FILE* t = fopen(USR "rate.txt", "rb"); if (t) { double v; if (fscanf(t, "%lf", &v) == 1 && (v == 0 || (v >= 50 && v <= 70))) rate = v; fclose(t); } }
        { FILE* t = fopen(USR "novsnd.txt", "rb"); if (t || !cfg.snd_thread) { if (t) fclose(t); say("sonido en el hilo del juego"); } else { snd_start(); say(sn_on ? "sonido en un hilo propio" : "sonido: no se pudo crear el hilo"); } }
        { FILE* t = fopen(USR "gputl.txt", "rb"); if (t) fclose(t); if (t || cfg.gputl) { w2c_cvs2_cvs2_set_gpu_tl(&inst, 1); rdg_set_cull_flip(1); say("modelos 3D en el RSX (culling de caras invertido: verificado en la consola)"); } }
        { FILE* t = fopen(USR "cullflip.txt", "rb"); if (t) { fclose(t); rdg_set_cull_flip(1); say("culling de los modelos invertido (cullflip.txt)"); } }
        if (rate > 0) w2c_cvs2_cvs2_set_rate(&inst, (int)(rate * 1000.0 + 0.5));
        sayf("ritmo del juego: %.2f frames/s%s", rate, rate > 0 ? "" : " (uno por refresco)");
        if (cfg.tr_ses) { trn_session(&cfg, &cur); t_pace = now_tb(); gdone = 0; pace_off = 0; }
        for (f = 0; !quit_req; f++) {
            int coin = 0, shot = 0;
            uint32_t p1, p2;
            sysUtilCheckCallback();
            if (rate > 0) {
                double due = ms_since(t_pace) * rate / 1000.0 + pace_off;
                if (due - gdone > 3.0) { pace_off -= due - gdone - 1.0; due = gdone + 1.0; }   /* a long stall is not caught up */
                if (gdone >= due + 0.5) {
                    /* ahead of the board: show the last picture again (the other buffer) and wait for the next refresh */
                    wait_flip();
                    gcmSetFlip(gctx, cur ^ 1);
                    rsxFlushBuffer(gctx);
                    gcmSetWaitFlip(gctx);
                    repeats++;
                    f--;
                    continue;
                }
            }
            if (pad_menu) {
                /* the settings menu over the paused game; what needs the picture or the sound rebuilt restarts the game */
                CFG old = cfg;
                uint8_t hdr2[256];
                int p2i;
                pad_menu = 0; sel_hold[0] = sel_hold[1] = 0;
                memset(hdr2, 0, sizeof hdr2);
                { long pos = ftell(rom); fseek(rom, 0, SEEK_SET); fread(hdr2, 1, sizeof hdr2, rom); fseek(rom, pos, SEEK_SET); }
                menu_cur = cur; menu_first = 1; menu_ingame = 1;
                say("menu: abierto desde el juego (SELECT)");
                { MENU_HOST mh = { pad_raw, menu_present, menu_quit }; if (!menu_run(&mh, hdr2, sizeof hdr2, USR, &cfg, prof)) { say("menu: salir del juego"); quit_req = 1; break; } }
                menu_ingame = 0; cur = menu_cur; wait_flip();
                for (p2i = 0; p2i < 2; p2i++) memset(&in_st[p2i], 0, sizeof in_st[p2i]);
                dbg = cfg.debug || dbg;
                if (cfg.tr_go) { FILE* o = fopen(USR "sesion_ya.tmp", "wb"); if (o) fclose(o); cfg.tr_go = 0; say(cfg.tr_ses ? "menu: empezar la sesion de entrenamiento 1v1 (reinicia)" : "menu: volver al modo normal (reinicia)"); restart_req = 1; break; }
                if (cfg.scale2 != old.scale2 || cfg.gputl != old.gputl || cfg.snd_thread != old.snd_thread || cfg.out != old.out || cfg.frame != old.frame || cfg.stretch != old.stretch) {
                    say("menu: cambios que piden reiniciar el juego");
                    restart_req = 1; break;
                }
                t_pace = now_tb(); gdone = 0; pace_off = 0;
                continue;
            }
            gdone += 1.0;
            p1 = pad_bits(0); p2 = pad_bits(1);
            if (autoplay && f < 3000) { int c2 = 0; p1 |= pressed(0, f, &c2); p2 |= pressed(1, f, &c2); coin |= c2; }
            if (pad_coin) { coin = 1; pad_coin = 0; }
            if (cfg.tr_ses && (f == 60 || f == 120)) { FILE* t = fopen(USR "sesshot.txt", "rb"); if (t) { fclose(t); shot = 1; shot_lite = 0; } }   /* sesshot.txt: the session's own frames 60 and 120, to compare with x86 (the same script, the same frames) */
            for (k = 0; k < sizeof shot_frames / sizeof shot_frames[0]; k++) if (shot_frames[k] == f) shot = 1;
            if (pad_shot) { shot = 1; pad_shot = 0; shot_lite = 0; }
            if (autoplay && !cover_name && (f == 300 || f == 2250)) {
                const char* nm = f == 300 ? "cover_warning.ppm" : "cover_ratio.ppm";
                char cp[160];
                FILE* t;
                snprintf(cp, sizeof cp, USR "%s", nm);
                t = fopen(cp, "rb");
                if (t) fclose(t); else { cover_name = nm; shot = 1; shot_lite = 1; sayf("portada del menu: %s", nm); }
            }
            {
                /* remote trigger: an empty shot.txt in USRDIR makes 4 captures, 10 frames apart */
                static int burst;
                if (dbg && auto_last && f == auto_last + 300) { burst = 2; shot_lite = 1; shots_done = 0; auto_last = 0; sayf("captura automatica tras la parada (frame %u)", f); }
                if (dbg && f % 30 == 15) { FILE* t = fopen(USR "shot.txt", "rb"); if (t) { fclose(t); remove(USR "shot.txt"); burst = 4; shot_lite = 0; shots_done = 0; say("captura remota pedida (shot.txt)"); } }
                if (burst > 0 && f % 10 == 0) { shot = 1; burst--; }
            }
            {
                /* L2: every debug mode for 40 frames each, a capture at the end of each */
                static const uint32_t sw[] = { 0, 1, 2, 4, 8, 16, 32, 64, 128, 256 };
                static int sw_on; static unsigned sw_f0;
                if (pad_sweep) { pad_sweep = 0; sw_on = 1; sw_f0 = f; shots_done = 0; say("barrido de depuracion: 10 modos x 40 frames"); }
                if (sw_on) {
                    unsigned i = (f - sw_f0) / 40, r = (f - sw_f0) % 40;
                    if (i >= sizeof sw / sizeof sw[0]) { sw_on = 0; rdg_dbg = 0; rdx_nofog = 0; say("barrido terminado"); }
                    else {
                        if (r == 0) { rdg_dbg = sw[i]; rdx_nofog = rdg_dbg & 1; sayf("barrido: modo %u desde el frame %u", rdg_dbg, f); }
                        if (r == 39) shot = 1;
                    }
                }
            }
            if (pad_dbg) {
                static const uint32_t presets[] = { 0, 1, 2, 4, 8, 3, 5, 9, 16, 32, 64, 128, 256 };
                static unsigned pi;
                pad_dbg = 0; pi = (pi + 1) % (sizeof presets / sizeof presets[0]);
                rdg_dbg = presets[pi]; rdx_nofog = rdg_dbg & 1;
                sayf("depuracion: modo %u (1 sin niebla, 2 sin prueba de z, 4 sin mezcla, 8 plano) desde el frame %u", rdg_dbg, f);
            }
            if (shots_done >= 40) shot = 0;
            sj += snd_join();
            if (trn_ready) p2 = train_dummy(&trn, cfg.tr_dummy, p2);   /* the training dummy stands in for the second pad */
            w2c_cvs2_cvs2_input(&inst, p1, p2, coin, 0);
            tg = now_tb();
            w2c_cvs2_cvs2_frame(&inst, 2 | shot);
            { double gm = ms_since(tg); sg += gm;
              /* a stage load that stalls: 30 game frames in a row over 100 ms; capture 5 s after it ends, once per 3000 frames */
              if (gm > 100.0) { slow_run++; if (slow_run >= 30 && f > auto_cool) { auto_cool = f + 3000; say("parada larga del juego (30 frames seguidos)"); } if (slow_run >= 30) auto_last = f; }
              else slow_run = 0; }
            if (trn_ready) { uint64_t tt = now_tb(); trn_pre(&cfg); trn_pre_ms += ms_since(tt); trn_ms += ms_since(tt); }
            snd_kick();
            if (trn_ready) { uint64_t tt = now_tb(); trn_frame(&cfg, 1); trn_ms += ms_since(tt); }
            tb = now_tb();
            rdx_build(MEM, &rf, (int)(f & 1));
            sb += ms_since(tb);
            tfail_acc += (uint32_t)rf.st.tex_fail;
            if (rf.st.tex_fail && tfail_logged < 20) { tfail_logged++; sayf("tex_fail %d en el frame %u (nuevas %d)", (int)rf.st.tex_fail, f, (int)rf.st.tex_new); }
            td = now_tb();
            rdg_draw(&rf, foff[cur]);
            sd += ms_since(td);
            sj += snd_join();       /* the module is next: the picture of the game's own, and the lists begun again */
            if (shot) {
                /* the game's own picture, now; the RSX ones when the GPU has finished (next frame) */
                u32 fb = w2c_cvs2_cvs2_fb(&inst);
                char nm[48];
                snprintf(nm, sizeof nm, "shot_%05u_d%u_soft.ppm", f, (unsigned)rdg_dbg);
                if (!cover_name) save_ppm(nm, MEM, (const uint32_t*)(MEM + fb), 640, 480, 640, 1);
                pending_shot = (int)f; pend_dbg = rdg_dbg;
            }
            w2c_cvs2_cvs2_rd_begin(&inst);
            tw = now_tb();
            wait_flip();
            gcmSetFlip(gctx, cur);
            rsxFlushBuffer(gctx);
            gcmSetWaitFlip(gctx);
            { double w = ms_since(tw); sw += w; if (w > wmax) wmax = w; }
            if (pending_shot >= 0) {
                /* the previous flip is done and this frame's commands are queued: wait for the GPU to be idle */
                uint32_t n = 0;
                while (gcmGetFlipStatus() != 0 && n++ < 20000) usleep(200);
                if (cover_name) { save_cover(cover_name); cover_name = NULL; }
                else {
                    char nm[48];
                    snprintf(nm, sizeof nm, "shot_%05d_d%u_rt.ppm", pending_shot, (unsigned)pend_dbg);
                    save_ppm(nm, NULL, rdg_rt(), 640 * (uint32_t)rdg_scale(), 480 * (uint32_t)rdg_scale(), 640 * (uint32_t)rdg_scale(), 0);
                    if (!shot_lite) {
                        snprintf(nm, sizeof nm, "shot_%05d_d%u_disp.ppm", pending_shot, (unsigned)pend_dbg);
                        save_ppm(nm, NULL, fbuf[cur], dw, dh, dpitch / 4, 0);
                    }
                    sayf("captura %d guardada (soft, rt, disp)", pending_shot);
                    shots_done++;
                }
                pending_shot = -1;
            }
            cur ^= 1;
            nflip++;
            if (dbg && f % 30 == 29) { char tk[48]; snprintf(tk, sizeof tk, "tick %u", f + 1); say(tk); }
            if (f % 120 == 119 && !dbg) { sg = sb = sd = sw = wmax = ss = sj = 0; sn_ms = 0; trn_ms = trn_box_ms = trn_pre_ms = trn_cmp_ms = trn_up_ms = 0; t_loop = now_tb(); }
            else if (f % 120 == 119) {
                double el = ms_since(t_loop);
                sayf("frames %u: %.1f fps | repetidos %u | juego %.2f ms | sonido %.2f (en su hilo, espera %.2f) | build %.2f | gpu-submit %.2f | espera flip %.2f (max %.1f)", f + 1,
                     120.0 * 1000.0 / el, repeats, sg / 120, sn_ms / 120, sj / 120, sb / 120, sd / 120, sw / 120, wmax);
                sayf("entrenamiento: %.2f ms por frame (estado y cajas del modulo %.2f, capa de cajas %.2f, franja: dibujo %.2f + copia %.2f; lectura %d medidor %d cajas %d)", trn_ms / 120, trn_pre_ms / 120, trn_box_ms / 120, trn_cmp_ms / 120, trn_up_ms / 120, cfg.tr_read, cfg.tr_meter, cfg.tr_box);
                sayf("audio: ring %u/%u, underruns %u, overruns %u, ajuste %+.3f", aw - ar, ARING, a_under, a_over, a_ratio_adj);
                sayf("memoria wasm: %.1f MB, crecimientos rechazados %u", (double)inst.w2c_memory.size / 1048576.0, (unsigned)grow_fails);
                { static uint64_t pr, pb; sayf("rom: %u lecturas, %.1f MB, %.1f ms (max %.1f ms)", (unsigned)(rom_reads - pr), (double)(rom_bytes - pb) / 1048576.0, rom_ms_acc, rom_ms_max); pr = rom_reads; pb = rom_bytes; rom_ms_acc = 0; rom_ms_max = 0; { static uint32_t pc, pr_, ps_; sayf("coro: +%u crear, +%u reiniciar, +%u switch; tex_fail %u", (unsigned)(tr_create - pc), (unsigned)(tr_restart - pr_), (unsigned)(tr_switch - ps_), (unsigned)tfail_acc); pc = tr_create; pr_ = tr_restart; ps_ = tr_switch; tfail_acc = 0; } if (sv_n) { sayf("guardado: %u escrituras, %.1f ms", (unsigned)sv_n, sv_ms); sv_n = 0; sv_ms = 0; } }
                sg = sb = sd = sw = wmax = ss = sj = 0; sn_ms = 0; trn_ms = trn_box_ms = trn_pre_ms = trn_cmp_ms = trn_up_ms = 0; t_loop = now_tb();
            }
            if (dbg && (f % 600 == 599 || f == 1 || f == 1000 || f == 1500)) {
                say(rdx_summary(&rf, sb_, sizeof sb_));
                rdg_stats(sb_, sizeof sb_);
                say(sb_);
            }
        }
        a_quit = 1;
        sayf("fin: %u frames en %.1f s", f, ms_since(t_all) / 1000.0);
        if (a_ok) {
            u64 rv;
            sysThreadJoin(a_thread, &rv);
            say("cierre: hilo de audio unido");
            audioPortStop(a_port);
            audioRemoveNotifyEventQueue(a_key);
            audioPortClose(a_port);
            audioQuit();
            say("cierre: audio cerrado");
        }
        usleep(200000);
        /* the coroutine threads are parked on semaphores: leave the process explicitly */
        if (restart_req) { const char* argv[] = { USR "game.self", NULL }; say("reiniciando el juego"); sysProcessExitSpawn2(USR "game.self", argv, NULL, NULL, 0, 1001, SYS_PROCESS_SPAWN_STACK_SIZE_1M); }
        sysProcessExit(0);
    }
    return 0;
}
