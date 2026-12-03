/* menu.h  The start menu: shown before the game loads. Confirms (or changes) each player's controls, shows what this is, and credits.
   Portable: the host gives the pads, the screen and the clock. docs/PLAN-LAUNCHER-MENU.md */
#ifndef MENU_H
#define MENU_H
#include "cfg.h"
typedef struct {
    int (*pad)(int port, PAD_RAW* r);       /* the physical pad `port` (0..6): 1 if connected */
    void (*present)(const uint32_t* px);    /* a 640x480 ARGB picture to the screen (and waits for it) */
    int (*quit)(void);                      /* the system asked to exit */
} MENU_HOST;
/* 1: play (prof[] are the two players' profiles, cfg is saved); 0: leave. rom_hdr: the first bytes of the ROM; covers are read from `dir` */
extern int menu_ingame;   /* 1 when opened from the game: "CONTINUAR" instead of "JUGAR" */
#define MENU_ROM_BYTES 159383552u     /* GDL-0007A, decrypted (SHA-1 27186663ebae9e8c7206327ba012296b63c29568) */
extern uint32_t menu_rom_size;
int menu_run(const MENU_HOST* h, const uint8_t* rom_hdr, int rom_len, const char* dir, CFG* cfg, IN_PROFILE prof[2]);
#endif
