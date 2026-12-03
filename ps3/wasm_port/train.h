/* train.h  The training readout: reads both fighters' state out of the game's memory once per game frame and keeps what the
   SFA3 training mode shows (training_internals.md): the state of each side, startup / active / recovery of the current move,
   the frame advantage after a contact and the last result (hit, block, JD, parry).  Portable (the PS3 app and the x86 harness
   include it).  The classification is the lab's (tools/lab/labtrace.py), so the numbers on screen agree with the CSVs. */
#ifndef TRAIN_H
#define TRAIN_H
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include "lab_offsets.h"

enum { TS_FREE, TS_MOVE, TS_AIR, TS_HIT, TS_GUARD, TS_HELD, TS_KD, TS_OTHER };
typedef struct {
    uint32_t pl, plsz, sy;      /* where the data is in the module's memory */
    int st[2], t[2];            /* state, frames in the current move (hit-stop not counted) */
    int startup[2], active[2], last_active[2], rec[2];   /* rec: the recovery frames of the move that just ended (kept while free) */
    int free_at[2];             /* frame number at which each side last became FREE */
    int cls[2], froz[2];        /* this frame's meter class of each side, and whether it is held in hit-stop */
    int x[2];                   /* each side's x (the whole part), for which way is back */
    int fighting;               /* the round is live (Sys->fight_stop == 0) */
    int idle;                   /* frames both sides have been free (the meter holds once it is long enough) */
    int frame, pending;         /* the contact being measured */
    int adv, adv_valid;         /* P1's advantage after the last contact (positive: P2 gets free later) */
    int result[2];              /* last result of each side's attack: 0 none, 1 hit, 2 block, 3 JD, 4 parry */
    int life[2], combo[2], dmg[2], dmg_last[2];
    int stun[2], stun_max[2], guard[2], guard_max[2], gauge[2], vmax[2];   /* what the fighter has now */
    int hit_dmg[2], combo_best[2], dmg_best[2];   /* by attacker: the last single hit's damage, the most hits and the most damage of one combo */
#define TRAIN_HIST 60
    uint8_t hist[2][TRAIN_HIST];    /* the frame meter: the last frames of each side, newest last (TM_ classes) */
} TRAIN;
enum { TM_NONE, TM_STARTUP, TM_ACTIVE, TM_RECOVERY, TM_HIT, TM_GUARD, TM_AIR, TM_OTHER };

static int tr_s8(const uint8_t* m, uint32_t o) { return (int8_t)m[o]; }
static int tr_s16(const uint8_t* m, uint32_t o) { return (int16_t)(m[o] | (m[o + 1] << 8)); }

static int tr_state(const uint8_t* m, uint32_t b, const uint8_t* mem, uint32_t memsz) {
    int r1 = tr_s8(m, b + PW_routine_0 + 1), r2 = tr_s8(m, b + PW_routine_0 + 2);   /* the lab's r1 and r2 */
    int air = tr_s8(m, b + PW_jump_flag), atk = 0;
    uint32_t cg = (uint32_t)(m[b + PW_cg_adrs] | (m[b + PW_cg_adrs + 1] << 8) | (m[b + PW_cg_adrs + 2] << 16) | ((uint32_t)m[b + PW_cg_adrs + 3] << 24));
    if (cg > 0 && cg + 16 < memsz) atk = mem[cg + 9] != 0;
    if (r1 == 1) return tr_s8(m, b + PW_guard_flag) ? TS_GUARD : TS_HIT;
    if (r1 == 2 || r1 == 3) return TS_HELD;
    if (r1 == 6) return TS_KD;
    if (r1 != 0) return TS_OTHER;
    if (air || r2 == 3) return (r2 != 5 && !atk) ? TS_AIR : TS_MOVE;
    if (r2 == 0 || r2 == 1 || r2 == 2 || r2 == 4 || r2 == 6) return TS_FREE;
    return TS_MOVE;
}

static void train_reset(TRAIN* T, uint32_t pl, uint32_t plsz, uint32_t sy) {
    memset(T, 0, sizeof *T);
    T->pl = pl; T->plsz = plsz; T->sy = sy;
}

/* once per game frame, after it ran */
static void train_update(TRAIN* T, const uint8_t* mem, uint32_t memsz) {
    int i, fighting = tr_s8(mem, T->sy + SY_fight_stop) == 0;
    /* a fight scene only: both fighters exist and are in the fight (routine_0 = 1). On the select screens and in the menus the same memory
       holds other things, and the cheats and the boxes must not touch them */
    for (i = 0; i < 2; i++) {
        uint32_t b = T->pl + (uint32_t)i * T->plsz;
        if (!tr_s8(mem, b + PW_be_flag) || tr_s8(mem, b + PW_routine_0) != 1) fighting = 0;
    }
    T->frame++;
    T->fighting = fighting;
    if (!fighting) return;
    for (i = 0; i < 2; i++) T->x[i] = tr_s16(mem, T->pl + (uint32_t)i * T->plsz + PW_xyz + 2);
    for (i = 0; i < 2; i++) {
        uint32_t b = T->pl + (uint32_t)i * T->plsz;
        int st = tr_state(mem, b, mem, memsz);
        int frozen = tr_s8(mem, b + PW_hit_stop) > 0 || tr_s8(mem, b + PW_hit_stop2) > 0;
        uint32_t cg = (uint32_t)(mem[b + PW_cg_adrs] | (mem[b + PW_cg_adrs + 1] << 8) | (mem[b + PW_cg_adrs + 2] << 16) | ((uint32_t)mem[b + PW_cg_adrs + 3] << 24));
        int atk = cg > 0 && cg + 16 < memsz && mem[cg + 9] != 0;
        int hv = tr_s8(mem, b + PW_att_hit_ok) ? tr_s8(mem, b + PW_att_hit_ok) : tr_s8(mem, b + PW_shot_hit_ok);
        if (st != T->st[i] && !(st == TS_MOVE && T->st[i] == TS_MOVE)) {
            if (T->st[i] == TS_MOVE && T->startup[i]) T->rec[i] = T->t[i] - T->last_active[i];
            if (st == TS_MOVE || T->st[i] == TS_FREE) { T->t[i] = 0; T->startup[i] = T->active[i] = T->last_active[i] = 0; }
            if (st == TS_FREE) T->free_at[i] = T->frame;
        }
        if (st == TS_MOVE && !frozen) {
            T->t[i]++;
            if (atk) { if (!T->startup[i]) T->startup[i] = T->t[i]; T->active[i]++; T->last_active[i] = T->t[i]; }
        }
        T->st[i] = st;
        T->cls[i] = st == TS_MOVE ? (atk ? TM_ACTIVE : T->startup[i] ? TM_RECOVERY : TM_STARTUP) : st == TS_HIT ? TM_HIT : st == TS_GUARD ? TM_GUARD :
                    st == TS_AIR ? TM_AIR : st == TS_FREE ? TM_NONE : TM_OTHER;
        T->froz[i] = frozen;
        if (hv) {
            /* this side's attack made contact: how the other side took it */
            int d = 1 - i, ds = tr_state(mem, T->pl + (uint32_t)d * T->plsz, mem, memsz);
            int dr2 = tr_s8(mem, T->pl + (uint32_t)d * T->plsz + PW_routine_0 + 2);
            T->result[i] = hv == -2 ? 4 : (dr2 == 18 ? 3 : (hv < 0 || ds == TS_GUARD) ? 2 : 1);
            T->pending = 1; T->adv_valid = 0;
        }
        { int v = tr_s16(mem, b + PW_vitality);
          if (v < T->life[i]) T->dmg[i] += T->life[i] - v;
          if (v < T->life[i]) T->hit_dmg[1 - i] = T->life[i] - v;
          T->life[i] = v; T->combo[i] = tr_s8(mem, b + PW_combo_dm_cnt);
          T->stun[i] = (uint8_t)mem[b + PW_stun_point]; T->stun_max[i] = (uint8_t)mem[b + PW_stun_max];
          T->guard[i] = tr_s8(mem, b + PW_guard_point); T->guard_max[i] = tr_s8(mem, b + PW_guard_max);
          T->gauge[i] = tr_s16(mem, b + PW_gauge); T->vmax[i] = tr_s16(mem, b + PW_vital_max);
          if (T->combo[i] > T->combo_best[1 - i]) T->combo_best[1 - i] = T->combo[i];
          if (T->dmg[i] > T->dmg_best[1 - i]) T->dmg_best[1 - i] = T->dmg[i]; }
    }
    {   /* the meter moves one box per frame that is not a shared hit-stop, and only while something happens: once both sides have been free for
           20 frames it holds still, so the numbers can be checked against it; the next action starts it again from a clean row */
        int quiet = T->cls[0] == TM_NONE && T->cls[1] == TM_NONE;
        if (quiet) T->idle++; else { if (T->idle >= 20) memset(T->hist, 0, sizeof T->hist); T->idle = 0; }
        if (!(T->froz[0] && T->froz[1]) && T->idle < 20) {
            for (i = 0; i < 2; i++) { memmove(T->hist[i], T->hist[i] + 1, TRAIN_HIST - 1); T->hist[i][TRAIN_HIST - 1] = (uint8_t)T->cls[i]; }
        }
    }
    if (T->st[0] == TS_FREE && T->st[1] == TS_FREE) {
        if (T->pending) { T->adv = T->free_at[1] - T->free_at[0]; T->adv_valid = 1; T->pending = 0; T->dmg_last[0] = T->dmg[1]; T->dmg_last[1] = T->dmg[0]; }
        T->dmg[0] = T->dmg[1] = 0;
    }
}

/* the training cheats, written into the game's memory (little-endian, as the module sees it); once per frame after train_update.
   life: refilled while that fighter is free; gauge: three levels (48 each); clock: the round's seconds held at 99 */
static void tr_w16(uint8_t* m, uint32_t o, int v) { m[o] = (uint8_t)v; m[o + 1] = (uint8_t)(v >> 8); }
static void train_cheats(const TRAIN* T, uint8_t* mem, int life, int gauge, int clock) {
    int i;
    if (!T->fighting) return;
    for (i = 0; i < 2; i++) {
        uint32_t b = T->pl + (uint32_t)i * T->plsz;
        if (life && T->st[i] == TS_FREE) { int mx = tr_s16(mem, b + PW_vital_max); if (mx > 0) { tr_w16(mem, b + PW_vitality, mx); tr_w16(mem, b + PW_vital_old, mx); } }
        if (gauge) tr_w16(mem, b + PW_gauge, 144);
    }
    if (clock) tr_w16(mem, T->sy + SY_round_time, 99);
}

/* the dummy: what player 2's stick does instead of the pad's. mode 0 the pad, 1 stands still, 2 holds back (guards standing), 3 holds down-back (guards
   crouching). Back is away from player 1: JVS right 0x0400, left 0x0800, down 0x1000; START (0x8000) stays the pad's */
static uint32_t train_dummy(const TRAIN* T, int mode, uint32_t p2) {
    uint32_t back, bits;
    if (mode <= 0 || !T->fighting) return p2;
    back = T->x[1] > T->x[0] ? 0x0400u : 0x0800u;
    bits = mode == 1 ? 0 : mode == 2 ? back : (back | 0x1000u);
    return (p2 & 0x8000u) | bits;
}

/* the text: 4 short lines (left side, left side's move, right side, right side's move) plus the centre line */
/* the data table: one row of text per entry, a column per player. rows: 0 life, 1 stun, 2 guard, 3 super, 4 last hit, 5 combo, 6 combo damage, 7 best combo */
#define TRAIN_ROWS 6
static const char* const train_row_names[TRAIN_ROWS] = { "VIDA", "STUN", "GUARDIA", "ULTIMO GOLPE", "COMBO", "MEJOR COMBO" };
static void train_table(const TRAIN* T, int side, char out[TRAIN_ROWS][32]) {
    int o = 1 - side;   /* the other side takes this side's hits */
    snprintf(out[0], 32, "%d/%d", T->life[side] > 0 ? T->life[side] : 0, T->vmax[side]);
    snprintf(out[1], 32, "%d/%d", T->stun[side], T->stun_max[side]);
    snprintf(out[2], 32, "%d/%d", T->guard[side] > 0 ? T->guard[side] : 0, T->guard_max[side]);
    snprintf(out[3], 32, "%d", T->hit_dmg[side]);
    snprintf(out[4], 32, "%d golpes %d", T->combo[o], T->dmg[o] ? T->dmg[o] : T->dmg_last[side]);
    snprintf(out[5], 32, "%d golpes %d", T->combo_best[side], T->dmg_best[side]);
}

static void train_text(const TRAIN* T, char out[5][64]) {
    static const char* sn[] = { "LIBRE", "MOVE", "AIRE", "GOLPEADO", "GUARDIA", "AGARRE", "KD", "-" };
    static const char* rn[] = { "", " golpe", " guardado", " JD", " PARRY" };
    int i;
    for (i = 0; i < 2; i++) {
        snprintf(out[i * 2], 64, "P%d %s", i + 1, sn[T->st[i]]);
        /* the first active frame can be the one the hit-stop starts on: not counted yet, so it is the next one */
        int su = T->startup[i] ? T->startup[i] : (T->cls[i] == TM_ACTIVE && T->froz[i] ? T->t[i] + 1 : 0);
        if (su) snprintf(out[i * 2 + 1], 64, "S%d A%d R%d%s", su, T->active[i] ? T->active[i] : 1, T->st[i] == TS_MOVE && T->startup[i] ? T->t[i] - T->last_active[i] : T->rec[i], rn[T->result[i]]);
        else snprintf(out[i * 2 + 1], 64, "%s", rn[T->result[i]] + (rn[T->result[i]][0] ? 1 : 0));
    }
    if (T->adv_valid) snprintf(out[4], 64, "VENT P1 %+d   P2 %+d", T->adv, -T->adv); else snprintf(out[4], 64, "VENT P1 --   P2 --");
}
#endif
