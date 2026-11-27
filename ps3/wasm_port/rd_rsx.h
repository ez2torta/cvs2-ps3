#ifndef RD_RSX_H
#define RD_RSX_H
#include <stdint.h>
#include "rdx.h"
int rdg_init(void* gcm_ctx, uint32_t w, uint32_t h, uint32_t pitch, const uint32_t* layout, void (*say)(const char*));
/* debug switches (L1 cycles them): 1 no fog, 2 depth test off, 4 blend off, 8 flat program only, 16 texture only, 32 fog factor, 64 fog colour, 128 base colour */
extern uint32_t rdg_dbg;
void rdg_draw(RDX_FRAME* f, uint32_t disp_off);
const uint32_t* rdg_rt(void);
void rdg_stats(char* buf, int n);
#endif
