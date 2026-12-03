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
/* the meshes of models the RSX turns and lights (the library's rd_gpu_tl): made from the module's NL_MESH at mem + m, an id or -1 */
int rdg_mesh_make(const uint8_t* mem, uint32_t m);
void rdg_mesh_free(int id);
uint32_t rdg_mesh_room(void);
void rdg_set_cull_flip(int v);
/* the screen: its physical aspect (4/3 for a CRT, 16/9 for a flat screen) and whether the game's picture is stretched to fill it instead of kept 4:3 */
void rdg_set_layout(float aspect, int stretch);
uint32_t rdg_dst_w(uint32_t dw, uint32_t dh);      /* the width in pixels of the game's picture on a dw x dh display */
void rdg_set_scale(int s);   /* the internal resolution: 1 = 640x480, 2 = 1280x960 (before rdg_init) */
int rdg_scale(void);
int rdg_set_frame(const uint32_t* argb);   /* the side frame (display-sized ARGB), NULL = none */
int rdg_set_overlay(const uint32_t* argb, uint32_t w, uint32_t h, int y0, int y1);   /* a text strip over the game picture (training readout); NULL = off */
int rdg_set_boxes_rows(const uint32_t* argb, int y0, int y1);   /* the same, copying only rows y0..y1 (the rest unchanged since the last call) */
int rdg_set_boxes(const uint32_t* argb);   /* the hitbox layer: 320x240 ARGB over the whole game picture; NULL = off */
#endif
