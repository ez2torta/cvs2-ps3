/*
 * lab.inc.c  The interaction lab's core, #included by harness.c (x86 only): reads the game's own PLAYER_WORK out of the
 * module's memory and drives frames with inputs the lab chooses. See docs/PLAN-LAB-INTERACCIONES.md.
 *   CVS2_LAB=probe   print both fighters' state every CVS2_LAB_EVERY frames (default 60)
 */
#include "lab_offsets.h"
#include "train.h"
#include "train_view.h"
#include "train_boot.h"

static uint32_t lab_pl_base, lab_pl_size;
static TBOOT tbt = { { -1, -1 }, { 0, 0 }, { -1, -1 }, -1, 0, 0, 0, 0, 2150 };

static uint8_t* lab_pl(int i) { return MEM + lab_pl_base + (uint32_t)i * lab_pl_size; }
static int lab_s8(int i, int o) { return *(int8_t*)(lab_pl(i) + o); }
static int lab_s16(int i, int o) { int16_t v; memcpy(&v, lab_pl(i) + o, 2); return v; }
static int32_t lab_s32(int i, int o) { int32_t v; memcpy(&v, lab_pl(i) + o, 4); return v; }
/* a 16.16 position: the whole part */
static int lab_fix(int i, int o) { return lab_s32(i, o) >> 16; }

static uint32_t lab_sys_base;
static int lab_sy8(int o) { return *(int8_t*)(MEM + lab_sys_base + o); }
static int lab_sy16(int o) { int16_t v; memcpy(&v, MEM + lab_sys_base + o, 2); return v; }

static void lab_frame(uint32_t p1, uint32_t p2) {
    w2c_cvs2_cvs2_input(&inst, p1, p2, 0, 0);
    w2c_cvs2_cvs2_frame(&inst, 0);
}

static void lab_init_addrs(void) {
    lab_pl_base = w2c_cvs2_cvs2_lab_addr(&inst, 0);
    lab_pl_size = w2c_cvs2_cvs2_lab_addr(&inst, 1);
    lab_sys_base = w2c_cvs2_cvs2_lab_addr(&inst, 2);
    tbt.pl = lab_pl_base; tbt.plsz = lab_pl_size; tbt.sy = lab_sys_base; tbt.stage_addr = w2c_cvs2_cvs2_lab_addr(&inst, 7);
}

static void lab_print_state(unsigned f) {
    int i;
    printf("f=%u", f);
    for (i = 0; i < 2; i++)
        printf(" | P%d be=%d type=%d r=%d.%d.%d.%d x=%d y=%d face=%d life=%d stop=%d hit=%d air=%d grv=%d",
               i + 1, lab_s8(i, PW_be_flag), lab_s8(i, PW_pl_type), lab_s8(i, PW_routine_0), lab_s8(i, PW_routine_0 + 1),
               lab_s8(i, PW_routine_0 + 2), lab_s8(i, PW_routine_0 + 3), lab_fix(i, PW_xyz), lab_fix(i, PW_xyz + 4),
               lab_s8(i, PW_rl_flag), lab_s16(i, PW_vitality), lab_s8(i, PW_hit_stop), lab_s8(i, PW_att_hit_ok),
               lab_s8(i, PW_jump_flag), lab_s8(i, PW_groove_type));
    for (i = 0; i < 2; i++)
        printf(" | T%d team=%d,%d,%d cnt=%d grv=%d snk=%d load=%d", i + 1, lab_s8(i, PW_team_pl_type), lab_s8(i, PW_team_pl_type + 1),
               lab_s8(i, PW_team_pl_type + 2), lab_s8(i, PW_team_cnt), lab_s8(i, PW_groove), lab_s8(i, PW_snk_groove), lab_s8(i, PW_load_pl_type));
    printf("\n");
}

/* CVS2_LAB_FORCE="Kyo:K,Cammy:C" style: "char:groove,char:groove" (numbers: 16:5,12:0). While neither fighter is in the fight,
   the team of each side is written over what the select chose (the select is only a way to get to the fight) */
static unsigned lab_frame_no;
static void lab_force_parse(void) {
    const char* e = getenv("CVS2_LAB_FORCE");
    if (e) sscanf(e, "%d:%d,%d:%d", &tbt.ch[0], &tbt.gr[0], &tbt.ch[1], &tbt.gr[1]);
    if (getenv("CVS2_LAB_FORCE_AT")) tbt.force_at = (unsigned)atoi(getenv("CVS2_LAB_FORCE_AT"));
    if (getenv("CVS2_LAB_STAGE")) tbt.stage = atoi(getenv("CVS2_LAB_STAGE"));
    if (getenv("CVS2_LAB_RATIO")) sscanf(getenv("CVS2_LAB_RATIO"), "%d,%d", &tbt.ratio[0], &tbt.ratio[1]);
}
static void lab_force_apply(void) { tb_force(&tbt, MEM, lab_frame_no); }

/* the built-in boot to a versus fight (free play): coins, both starts, then both sides press a button every 100 frames so
   the player select, the ratios and the stage all confirm. The fight is loaded at about frame 2200, live at about 2500 */
static uint32_t lab_boot_bits(int side, unsigned f, int* coin) { return tb_bits(side, f, coin); }
static int lab_fight_live(void) { return tb_live(&tbt, MEM); }

/* ---- input scripts ----
   A script is words separated by spaces. A word is directions (numpad, 6 = toward the opponent, 4 = away) then buttons
   (LP MP HP LK MK HK), then *N. Each direction but the last lasts one frame; the last one, with the buttons, lasts N frames
   (default 1). "." or "5" is neutral. Examples: "2 3 6HP" (a quarter circle and heavy punch), "5*20", "6*10", "2MK". */
#define LAB_MAXF 1200
typedef struct { uint8_t dir[LAB_MAXF]; uint16_t btn[LAB_MAXF]; int n; } lab_script;
static const uint16_t lab_btn_bits[6] = { 0x0200, 0x0100, 0x0080, 0x0040, 0x0020, 0x0010 };   /* LP MP HP LK MK HK = JVS B1..B6 */
static void lab_script_parse(lab_script* sc, const char* text) {
    const char* p = text;
    sc->n = 0;
    while (p && *p) {
        char w[64]; int n = 0, rep = 1, k;
        uint16_t b = 0; char dirs[16]; int nd = 0;
        while (*p == ' ') p++;
        while (*p && *p != ' ' && n < 63) w[n++] = *p++;
        w[n] = 0;
        if (!n) break;
        for (k = 0; w[k]; ) {
            if (w[k] >= '1' && w[k] <= '9' && nd < 15) dirs[nd++] = w[k++];
            else if (w[k] == '.') { dirs[nd++] = '5'; k++; }
            else if (w[k] == '*') { rep = atoi(w + k + 1); break; }
            else if (k + 1 < n && (w[k] == 'L' || w[k] == 'M' || w[k] == 'H') && (w[k + 1] == 'P' || w[k + 1] == 'K')) {
                b |= lab_btn_bits[(w[k + 1] == 'K' ? 3 : 0) + (w[k] == 'L' ? 0 : w[k] == 'M' ? 1 : 2)]; k += 2;
            } else k++;
        }
        if (nd == 0) dirs[nd++] = '5';
        for (k = 0; k < nd; k++) {
            int times = (k == nd - 1) ? rep : 1, t;
            for (t = 0; t < times && sc->n < LAB_MAXF; t++) { sc->dir[sc->n] = (uint8_t)dirs[k]; sc->btn[sc->n] = (k == nd - 1) ? b : 0; sc->n++; }
        }
    }
}
/* the JVS bits of one frame of a script, for a fighter facing right (1) or left (0) */
static uint32_t lab_script_bits(const lab_script* sc, unsigned f, int facing_right) {
    uint32_t bits = 0; int d;
    if (f >= (unsigned)sc->n) return 0;
    d = sc->dir[f] - '0';
    {   /* numpad -> up/down/forward/back */
        int up = d >= 7, down = d >= 1 && d <= 3, fwd = d == 3 || d == 6 || d == 9, back = d == 1 || d == 4 || d == 7;
        if (up) bits |= 0x2000;
        if (down) bits |= 0x1000;
        if (fwd) bits |= facing_right ? 0x0400 : 0x0800;
        if (back) bits |= facing_right ? 0x0800 : 0x0400;
    }
    return bits | sc->btn[f];
}

/* ---- the trace: one CSV row per frame, both fighters ---- */
static void lab_trace_header(FILE* o) {
    int i; const char* c[] = { "x", "y", "rl", "r0", "r1", "r2", "r3", "vit", "stop", "stop2", "hit", "guardf", "ch", "air", "stun", "guard",
        "atk", "box", "spr", "blk", "jd", "par", "gauge", "dmrl", "combo", "lvl", "inv", "kd", "atype", "cancel", "ctr", "shot", "spk" };
    fprintf(o, "f,inp1,inp2");
    for (i = 1; i <= 2; i++) { size_t k; for (k = 0; k < sizeof c / sizeof *c; k++) fprintf(o, ",p%d_%s", i, c[k]); }
    fprintf(o, "\n");
}
static void lab_trace_row(FILE* o, int f, uint32_t in1, uint32_t in2) {
    int i;
    fprintf(o, "%d,%x,%x", f, in1, in2);
    for (i = 0; i < 2; i++) {
        uint32_t cg = (uint32_t)lab_s32(i, PW_cg_adrs); int atk = 0, box = 0;
        if (cg > 0 && cg + 16 < inst.w2c_memory.size) { atk = MEM[cg + 9]; box = MEM[cg + 8]; }
        fprintf(o, ",%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d",
                lab_fix(i, PW_xyz), lab_fix(i, PW_xyz + 4), lab_s8(i, PW_rl_flag),
                lab_s8(i, PW_routine_0), lab_s8(i, PW_routine_0 + 1), lab_s8(i, PW_routine_0 + 2), lab_s8(i, PW_routine_0 + 3),
                lab_s16(i, PW_vitality), lab_s8(i, PW_hit_stop), lab_s8(i, PW_hit_stop2), lab_s8(i, PW_att_hit_ok), lab_s8(i, PW_guard_flag),
                lab_s8(i, PW_counter_hit), lab_s8(i, PW_jump_flag), lab_s8(i, PW_stun_point), lab_s8(i, PW_guard_point), atk, box,
                lab_s16(i, PW_spr_no), lab_s8(i, PW_block_flag), lab_s8(i, PW_jd_nml), lab_s8(i, PW_block_nml), lab_s16(i, PW_gauge),
                lab_s8(i, PW_dm_rl), lab_s8(i, PW_combo_dm_cnt), lab_s8(i, PW_atck_level), lab_s8(i, PW_muteki_timer), lab_s8(i, PW_ko_flag),
                lab_s8(i, PW_atck_type), lab_s8(i, PW_cancel_timer), lab_s8(i, PW_cg_ctr), lab_s8(i, PW_shot_hit_ok), lab_s8(i, PW_pl_sp_kind));
    }
    fprintf(o, "\n");
}

/* ---- boot to a live fight, then one forked child per job ----
   job file: one job per line, tab separated: id, distance, frames, p1 script, p2 script, options ("key=val,key=val")
   options: center=<x>, swap=1 (P1 on the right), settle=<frames of neutral before the scripts, default 4>, vit1/vit2=<n>, gauge1/gauge2=<n> */
static int lab_boot_live(unsigned maxf) {
    unsigned f, stable = 0;
    static TRAIN bt; int stress = getenv("CVS2_TRAIN_STRESS") != NULL;   /* what the PS3 app does with every training option on, from the first frame */
    if (stress) train_reset(&bt, lab_pl_base, lab_pl_size, lab_sys_base);
    for (f = 0; f < maxf; f++) {
        int coin = 0;
        uint32_t p1 = lab_boot_bits(0, f, &coin), p2 = lab_boot_bits(1, f, &coin);
        lab_frame_no = f;
        lab_force_apply();
        w2c_cvs2_cvs2_input(&inst, p1, p2, coin, 0);
        w2c_cvs2_cvs2_frame(&inst, 0);
        if (stress) {
            train_update(&bt, MEM, inst.w2c_memory.size);
            train_cheats(&bt, MEM, 1, 1, 1);
            if (bt.fighting) { w2c_cvs2_cvs2_hitboxes(&inst); if (!(f % 600)) fprintf(stderr, "lab: stress f=%u en combate\n", f); }
            if (!(f % 500)) fprintf(stderr, "lab: stress f=%u fighting=%d fight_stop=%d be=%d,%d r0=%d,%d\n", f, bt.fighting, lab_sy8(SY_fight_stop), lab_s8(0, PW_be_flag), lab_s8(1, PW_be_flag), lab_s8(0, PW_routine_0), lab_s8(1, PW_routine_0));
        }
        if (f > 2300 && lab_fight_live()) { if (++stable >= 30) return (int)f; } else stable = 0;
    }
    return -1;
}
static const char* lab_opt(const char* opts, const char* key, char* buf, int n) {
    size_t kl = strlen(key); const char* p = opts;
    while (p && *p) {
        if (!strncmp(p, key, kl) && p[kl] == '=') { int k = 0; p += kl + 1; while (*p && *p != ',' && k < n - 1) buf[k++] = *p++; buf[k] = 0; return buf; }
        p = strchr(p, ','); if (p) p++;
    }
    return NULL;
}

/* a picture of what the training view shows over the game, for checking it with no console: the captured soft picture (640x480 BGRA in the module)
   scaled 2x, with the readout strip and the hitbox layer blended over it exactly as train_view.h draws them. P6 file. */
static void lab_compose(const char* path, const TRAIN* T, int read, int meter, int boxes, int stats) {
    static uint32_t bx[TV_BW * TV_BH]; int y1 = 0, x, y; uint32_t* sp = tv_strip(T, read, meter, stats, &y1); FILE* o = fopen(path, "wb");
    const uint8_t* fb = MEM + w2c_cvs2_cvs2_fb(&inst);
    if (boxes) tv_boxes(bx, MEM + w2c_cvs2_cvs2_hitbox_ptr(&inst), (int)w2c_cvs2_cvs2_hitboxes(&inst)); else memset(bx, 0, sizeof bx);
    if (!o) return;
    fprintf(o, "P6\n%d %d\n255\n", UI_PW, UI_PH);
    for (y = 0; y < UI_PH; y++) for (x = 0; x < UI_PW; x++) {
        const uint8_t* g = fb + ((y / 2) * 640 + x / 2) * 4; int c[3] = { g[2], g[1], g[0] }, k;
        uint32_t l = bx[(y / 4) * TV_BW + x / 4];
        if (l >> 24) for (k = 0; k < 3; k++) c[k] = (int)((((l >> (16 - 8 * k)) & 255) * (l >> 24) + (unsigned)c[k] * (255 - (l >> 24))) / 255);
        if (y >= TRN_Y0 * 2 && y < y1 * 2) { uint32_t q = sp[(y - TRN_Y0 * 2) * UI_PW + x]; unsigned a = q >> 24;
            for (k = 0; k < 3; k++) c[k] = (int)((((q >> (16 - 8 * k)) & 255) * a + (unsigned)c[k] * (255 - a)) / 255); }
        fputc(c[0], o); fputc(c[1], o); fputc(c[2], o);
    }
    fclose(o);
}
static void lab_job_child(const char* outdir, char* id, int dist, int frames, const char* s1, const char* s2, const char* opts) {
    static lab_script a, b; char path[512], v[64]; FILE* o; int f, center = 0, swap = 0, settle = 4, shot_at = -9999, view_at = -9999; uint8_t* p;
    if (lab_opt(opts, "center", v, sizeof v)) center = atoi(v);
    if (lab_opt(opts, "swap", v, sizeof v)) swap = atoi(v);
    if (lab_opt(opts, "settle", v, sizeof v)) settle = atoi(v);
    if (lab_opt(opts, "shot", v, sizeof v)) shot_at = atoi(v);
    if (lab_opt(opts, "view", v, sizeof v)) view_at = atoi(v);      /* view=<frame>: a picture of the training view (all of it on) at that frame */
    lab_script_parse(&a, s1); lab_script_parse(&b, s2);
    snprintf(path, sizeof path, "%s/%s.csv", outdir, id);
    o = fopen(path, "w"); if (!o) _exit(3);
    lab_trace_header(o);
    {   /* place the fighters: x is the high half of the 16.16, the low half cleared */
        int x1 = swap ? center + dist - dist / 2 : center - dist / 2, x2 = swap ? center - dist / 2 : center + dist - dist / 2, i;
        int xs[2] = { x1, x2 };
        for (i = 0; i < 2; i++) { int32_t fx = (int32_t)((uint32_t)xs[i] << 16); memcpy(lab_pl(i) + PW_xyz, &fx, 4); lab_pl(i)[PW_rl_flag] = (uint8_t)((xs[i] < xs[1 - i]) ? 1 : 0); }
    }
    p = lab_pl(0);
    if (lab_opt(opts, "vit1", v, sizeof v)) { int16_t t = (int16_t)atoi(v); memcpy(p + PW_vitality, &t, 2); memcpy(p + PW_vitality + 2, &t, 2); }
    if (lab_opt(opts, "gauge1", v, sizeof v)) { int16_t t = (int16_t)atoi(v); memcpy(p + PW_gauge, &t, 2); }
    p = lab_pl(1);
    if (lab_opt(opts, "vit2", v, sizeof v)) { int16_t t = (int16_t)atoi(v); memcpy(p + PW_vitality, &t, 2); memcpy(p + PW_vitality + 2, &t, 2); }
    if (lab_opt(opts, "gauge2", v, sizeof v)) { int16_t t = (int16_t)atoi(v); memcpy(p + PW_gauge, &t, 2); }
    static TRAIN tr; int tr_on = getenv("CVS2_TRAIN_TEST") != NULL || view_at > -9999, last_adv_f = -1;
    if (tr_on) train_reset(&tr, lab_pl_base, lab_pl_size, lab_sys_base);
    for (f = -settle; f < frames; f++) {
        uint32_t i1 = 0, i2 = 0;
        if (f >= 0) { i1 = lab_script_bits(&a, (unsigned)f, lab_s8(0, PW_rl_flag)); i2 = lab_script_bits(&b, (unsigned)f, lab_s8(1, PW_rl_flag)); }
        if (tr_on && getenv("CVS2_TRAIN_CHEATS")) train_cheats(&tr, MEM, 1, 1, 1);   /* the training cheats (vida, super, reloj) as the app applies them */
        if (tr_on && getenv("CVS2_TRAIN_DUMMY")) i2 = train_dummy(&tr, atoi(getenv("CVS2_TRAIN_DUMMY")), i2);
        w2c_cvs2_cvs2_input(&inst, i1, i2, 0, 0);
        w2c_cvs2_cvs2_frame(&inst, (f == shot_at || f == view_at) ? 1 : 0);
        if (f == shot_at) {     /* option shot=<frame>: the game's picture and the boxes the training view would draw, for checking them by eye */
            char nm[600]; FILE* so; int n = w2c_cvs2_cvs2_hitboxes(&inst), k; const int16_t* hb = (const int16_t*)(MEM + w2c_cvs2_cvs2_hitbox_ptr(&inst));
            snprintf(nm, sizeof nm, "%s/%s_shot.raw", outdir, id); so = fopen(nm, "wb"); fwrite(MEM + w2c_cvs2_cvs2_fb(&inst), 4, 640 * 480, so); fclose(so);
            snprintf(nm, sizeof nm, "%s/%s_boxes.txt", outdir, id); so = fopen(nm, "w");
            for (k = 0; k < n; k++) fprintf(so, "%d %d %d %d kind=%d p=%d\n", hb[k*6], hb[k*6+1], hb[k*6+2], hb[k*6+3], hb[k*6+4], hb[k*6+5]);
            fclose(so);
        }
        if (f >= 0) lab_trace_row(o, f, i1, i2);
        if (tr_on) {
            train_update(&tr, MEM, inst.w2c_memory.size);
            if (f == view_at) { char vp[600]; snprintf(vp, sizeof vp, "%s/%s_view.ppm", outdir, id); lab_compose(vp, &tr, 1, 1, 1, getenv("CVS2_LAB_STATS") != NULL); }
            if (tr.adv_valid && last_adv_f < 0) { char tx[5][64]; train_text(&tr, tx); last_adv_f = f;
                fprintf(stderr, "train %s f=%d: [%s | %s] [%s | %s] [%s] dano ult %d/%d\n", id, f, tx[0], tx[1], tx[2], tx[3], tx[4], tr.dmg_last[0], tr.dmg_last[1]); }
        }
    }
    fclose(o);
    (void)id;
    _exit(0);
}
#include <sys/wait.h>
#include <unistd.h>
static int lab_run_jobs(void) {
    const char* jobs = getenv("CVS2_LAB_JOBS"); const char* out = getenv("CVS2_LAB_OUT");
    int par = getenv("CVS2_LAB_PAR") ? atoi(getenv("CVS2_LAB_PAR")) : 4, running = 0, njobs = 0, bad = 0;
    FILE* jf; char line[8192]; int live;
    if (!jobs || !out) { fprintf(stderr, "lab run: set CVS2_LAB_JOBS and CVS2_LAB_OUT\n"); return 2; }
    lab_init_addrs(); lab_force_parse();
    live = lab_boot_live(6000);
    if (live < 0) { fprintf(stderr, "lab: the fight never went live\n"); return 3; }
    fprintf(stderr, "lab: live fight at frame %d (P1 type %d groove %d, P2 type %d groove %d)\n", live, lab_s8(0, PW_pl_type), lab_s8(0, PW_groove_type), lab_s8(1, PW_pl_type), lab_s8(1, PW_groove_type));
    jf = fopen(jobs, "r"); if (!jf) { perror(jobs); return 2; }
    while (fgets(line, sizeof line, jf)) {
        char* t[6]; int k = 0; char* q = line; size_t L = strlen(line);
        while (L && (line[L - 1] == '\n' || line[L - 1] == '\r')) line[--L] = 0;
        if (!L || line[0] == '#') continue;
        t[k++] = q; while (*q && k < 6) { if (*q == '\t') { *q = 0; t[k++] = q + 1; } q++; }
        while (k < 6) t[k++] = (char*)"";
        if (running >= par) { int st; wait(&st); running--; if (!WIFEXITED(st) || WEXITSTATUS(st)) bad++; }
        fflush(NULL);
        { pid_t pid = fork();
          if (pid == 0) lab_job_child(out, t[0], atoi(t[1]), atoi(t[2]), t[3], t[4], t[5]);
          if (pid < 0) { perror("fork"); return 4; }
          running++; njobs++; }
    }
    while (running > 0) { int st; wait(&st); running--; if (!WIFEXITED(st) || WEXITSTATUS(st)) bad++; }
    fprintf(stderr, "lab: %d jobs, %d failed\n", njobs, bad);
    return bad ? 1 : 0;
}

static int lab_main(int argc, char** argv) {
    unsigned frames = argc > 2 ? (unsigned)atoi(argv[2]) : 600, f;
    unsigned every = getenv("CVS2_LAB_EVERY") ? (unsigned)atoi(getenv("CVS2_LAB_EVERY")) : 60;
    if (getenv("CVS2_LAB") && !strcmp(getenv("CVS2_LAB"), "run")) return lab_run_jobs();
    lab_init_addrs();
    lab_force_parse();
    fprintf(stderr, "lab: pl_work at %u, size %u\n", lab_pl_base, lab_pl_size);
    if (getenv("CVS2_LAB_SESSION")) {   /* what the PS3's 1v1 session does (app_ps3.c trn_session), then idle frames with the game's own picture saved at +60 and +120 */
        int stable = 0; unsigned k;
        for (f = 0; f < 6000; f++) {
            int coin = 0; uint32_t p1, p2;
            lab_frame_no = f; p1 = tb_bits(0, f, &coin); p2 = tb_bits(1, f, &coin);
            lab_force_apply();
            w2c_cvs2_cvs2_input(&inst, p1, p2, coin, 0);
            w2c_cvs2_cvs2_frame(&inst, 0);
            if (f > 2300 && tb_live(&tbt, MEM)) { if (++stable >= 30) break; } else stable = 0;
        }
        fprintf(stderr, "lab: session live at frame %u\n", f);
        for (k = 1; k <= 120; k++) {
            int want = k == 60 || k == 120;
            w2c_cvs2_cvs2_input(&inst, 0, 0, 0, 0);
            w2c_cvs2_cvs2_frame(&inst, want ? 1 : 0);
            if (k == 60) fprintf(stderr, "lab: P1 vital_max=%d dm_rate=%d team_ratio=%d | P2 vital_max=%d dm_rate=%d team_ratio=%d\n", lab_s16(0, PW_vital_max), lab_s8(0, PW_dm_rate), lab_s8(0, PW_team_ratio), lab_s16(1, PW_vital_max), lab_s8(1, PW_dm_rate), lab_s8(1, PW_team_ratio));
            if (want) { char name[64]; FILE* o; snprintf(name, sizeof name, "sess_%u.raw", k); o = fopen(name, "wb"); fwrite(MEM + w2c_cvs2_cvs2_fb(&inst), 4, 640 * 480, o); fclose(o); }
        }
        return 0;
    }
    for (f = 0; f < frames; f++) {
        int coin = 0;
        uint32_t p1, p2;
        lab_frame_no = f;
        if (getenv("CVS2_LAB_BOOT")) { p1 = lab_boot_bits(0, f, &coin); p2 = lab_boot_bits(1, f, &coin); }
        else { p1 = pressed(0, f, &coin); p2 = pressed(1, f, &coin); }
        lab_force_apply();
        w2c_cvs2_cvs2_input(&inst, p1, p2, coin, 0);
        w2c_cvs2_cvs2_frame(&inst, wanted(f));
        if (wanted(f)) {
            char name[64];
            u32 fb = w2c_cvs2_cvs2_fb(&inst);
            FILE* o;
            snprintf(name, sizeof name, "wshot_%u.raw", f);
            o = fopen(name, "wb"); fwrite(MEM + fb, 4, 640 * 480, o); fclose(o);
        }
        if (f % every == 0) lab_print_state(f);
    }
    return 0;
}
