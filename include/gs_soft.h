#ifndef CVS2_GS_SOFT_H
#define CVS2_GS_SOFT_H
/* GS de la PS2 por software (ver plat/gs_soft.c). */
#include <stdint.h>

struct gsw_stats {
    uint32_t regw, gif_tags, kicks, prims, tris, sprites, lines, pixels;
    uint32_t uploads, upload_px, copies;
    uint32_t gif_qw[4];
};
extern struct gsw_stats gsw_st;
extern int gsw_enabled;      /* procesar paquetes GIF */
extern int gsw_raster;       /* rasterizar primitivas */

void gsw_init(void);
int  gsw_selftest(void);                                   /* 0 = tablas coherentes */
void gsw_gif_words(int path, const uint32_t *w, int nwords);  /* path 2 = DIRECT, 3 = GIF DMA */
void gs_path1(const uint32_t *vu1_mem, int qword_addr);   /* XGKICK de VU1 */
void gsw_frame(void);
int  gsw_get_frame(uint8_t *rgb640x448);                  /* imagen actual, RGB 640x448 */
int  gsw_dump(const char *path);                          /* PNG del ultimo buffer de dibujo */
void gsw_reg(int addr, uint64_t data);                   /* escribe un registro del GS (direccion de A+D) */
int  gs_hle_call(const char *name);                       /* HLE de libgraph (sceGs*); 1 si lo atendio */
#endif
