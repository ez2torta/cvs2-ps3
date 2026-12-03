/* train_boot.h  The 1v1 training session: from the game's start to a live fight between the characters, grooves and stage the user chose,
   with nothing but the pad presses the player would make and a few writes over what the selects picked (the selects are only a way to
   get to the fight). Portable: the x86 lab boots its fights with it (lab.inc.c) and the PS3 app starts the session with it. */
#ifndef TRAIN_BOOT_H
#define TRAIN_BOOT_H
#include <stdint.h>
#include "lab_offsets.h"

typedef struct {
    int ch[2], gr[2];           /* each side's character (pl_type) and groove (0 C, 1 A, 2 P, 3 S, 4 N, 5 K); ch < 0: leave the select's choice */
    int ratio[2];               /* each side's ratio less one (0 to 3), or -1 for the select's */
    int stage;                  /* stage_no (0 to 10), or -1 for the select's own */
    uint32_t pl, plsz, sy, stage_addr;   /* where the data is in the module's memory */
    unsigned force_at;          /* the frame from which the teams are written */
} TBOOT;

/* the pad presses of each side at frame f (free play): coins, both starts, then a button every 100 frames so the player select, the
   ratios and the stage all confirm. The fight is loaded at about frame 2200, live at about 2500 */
static uint32_t tb_bits(int side, unsigned f, int* coin) {
    uint32_t bits = 0;
    if (side == 0 && (f == 100 || f == 130)) *coin = 1;
    if (f >= (side ? 420u : 400u) && f < (side ? 425u : 405u)) bits |= 0x8000;
    if (f >= 900 && f < 3300) {
        unsigned k = (f - 900) % 100 - (side ? 50 : 0);
        if (k < 5) bits |= 0x0200;
    }
    return bits;
}
/* while neither fighter is in the fight: the team of each side is written over what the select chose, and the stage */
static void tb_force(const TBOOT* b, uint8_t* mem, unsigned f) {
    int i;
    if (b->ch[0] < 0 || f < b->force_at) return;
    for (i = 0; i < 2; i++) {
        uint8_t* p = mem + b->pl + (uint32_t)i * b->plsz;
        int snk = b->gr[i] >= 3 && b->gr[i] != 6;
        if ((int8_t)p[PW_be_flag]) continue;
        p[PW_team_pl_type] = (uint8_t)b->ch[i];       /* the character; snk_groove picks the SNK-groove data set */
        p[PW_team_order] = 0; p[PW_team_order + 1] = 0xff;
        p[PW_team_pl_type + 1] = 0xff;
        p[PW_team_cnt] = 1;
        p[PW_team_no] = 0;
        if (b->ratio[i] >= 0) p[PW_team_ratio] = (uint8_t)b->ratio[i];
        p[PW_groove] = (uint8_t)b->gr[i];
        p[PW_snk_groove] = (uint8_t)snk;
    }
    if (b->stage >= 0 && b->stage_addr && !(int8_t)mem[b->pl + PW_be_flag] && !(int8_t)mem[b->pl + b->plsz + PW_be_flag]) mem[b->stage_addr] = (uint8_t)b->stage;
}
/* the round is live: past the banner, both fighters in their normal routine */
static int tb_live(const TBOOT* b, const uint8_t* mem) {
    int i;
    if ((int8_t)mem[b->sy + SY_fight_stop]) return 0;
    for (i = 0; i < 2; i++) {
        const uint8_t* p = mem + b->pl + (uint32_t)i * b->plsz;
        if (!(int8_t)p[PW_be_flag] || (int8_t)p[PW_routine_0] != 1 || (int8_t)p[PW_routine_0 + 1] != 0 || (int8_t)p[PW_routine_0 + 2] != 0) return 0;
    }
    return 1;
}
#endif
