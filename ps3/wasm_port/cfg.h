/* cfg.h  What the start menu keeps between runs: config.ini (the active profile of each player, their pads, the options) and
   perfiles.ini (the profiles the user made, by name). Plain text, editable over FTP. Portable. docs/PLAN-LAUNCHER-MENU.md */
#ifndef CFG_H
#define CFG_H
#include "input.h"
typedef struct {
    char profile[2][17];    /* the active profile of each player, by name */
    int pad[2];             /* which physical pad each player uses (0 = the first) */
    int autoplay;           /* the first 3000 frames play themselves to the Ratio Match */
    int gputl;              /* the RSX turns and lights the models (the release 28 experiment) */
    int snd_thread;         /* the sound in a thread of its own */
    int scale2;             /* the game drawn at 1280x960 inside (sharper edges), then scaled to the screen */
    int stretch;            /* the game's picture stretched to the whole screen (default: kept 4:3) */
    int frame;              /* the side frame: 0 off, 1 original art, 2 the user's marco.png */
    int out;                /* the video output: 0 the console's own setting, 1 480p, 2 720p, 3 1080p */
    int tr_read;            /* training: the readout on screen (state, startup/active/recovery, advantage) */
    int tr_stats;           /* training: the data table (life, stun, guard, super, hit and combo damage) */
    int tr_meter;           /* training: the frame meter (coloured boxes per frame) */
    int tr_box;             /* training: the hitboxes (body, attack and push boxes) drawn over the fighters */
    int tr_dummy;           /* training: what player 2 does: 0 the pad, 1 still, 2 guards standing, 3 guards crouching */
    int tr_life;            /* training cheat: life refilled when the fighter is free */
    int tr_gauge;           /* training cheat: super gauge full */
    int tr_clock;           /* training cheat: the round clock stopped at 99 */
    int tr_ses;             /* the 1v1 training session: the game starts straight into a fight with the choices below */
    int tr_ch[2], tr_gr[2]; /* the session's character (pl_type) and groove (0 C, 1 A, 2 P, 3 S, 4 N, 5 K) of each side */
    int tr_ratio[2];        /* each side's ratio less one (0 to 3) */
    int tr_stage;           /* the session's stage (0 to 10) */
    int tr_go;              /* not saved: the menu asked for the session to start now (the game restarts) */
    int debug;              /* debug hotkeys (captures, modes) and the detailed text log; off by default */
} CFG;
#define PROF_MAX_CUSTOM 24
void cfg_set_dir(const char* dir);          /* where the files are (with the trailing slash) */
void cfg_defaults(CFG* c);
void cfg_load(CFG* c);                      /* also loads perfiles.ini */
int cfg_save(const CFG* c);
/* the profiles: the factory ones, then the user's */
int prof_count(void);
int prof_is_factory(int i);
int prof_get(int i, IN_PROFILE* out);       /* 0 = good */
int prof_find(const char* name);            /* index or -1 */
int prof_save(const IN_PROFILE* p);         /* the user's, by its name: new or over the old; the index or -1 (name empty or a factory one's) */
int prof_delete(int i);                     /* a user's one only */
void prof_clean_name(char* name);           /* letters, digits, space, - _ . only, trimmed; at most 16 */
#endif
