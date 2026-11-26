#ifndef CVS2_GS_RSX_H
#define CVS2_GS_RSX_H
/* Backend RSX de la GS (PS3): dibuja las primitivas de la GS con la GPU.
 * gs_soft.c sigue interpretando registros/GIF, mantiene la VRAM (subidas, CLUT) y entrega aqui
 * cada primitiva ya resuelta (gsr_prim).  Las texturas se decodifican desde la VRAM por la CPU
 * (gsw_tex_decode) y se cachean en memoria RSX. */
#include <stdint.h>

typedef struct {            /* estado de dibujo: todo enteros (se compara con memcmp) */
    int tme, abe, tfx, tcc, bilinear;
    int fbp, fbw, fpsm; uint32_t fbmsk;
    int zte, ztst, zmsk, zpsm; uint32_t zbp;
    int ate, atst, aref, afail;
    int scx0, scx1, scy0, scy1;
    int bA, bB, bC, bD, bfix;
    uint32_t tbp, tbw; int tpsm, tw, th, wms, wmt;
    uint32_t texgen, clutgen;   /* generacion de la VRAM de la textura y del CLUT */
} gsr_state_t;

typedef struct { float x, y, z, r, g, b, a, u, v; } gsr_vtx_t;   /* pixeles GS, z crudo, color 0..255, uv en texeles */

/* lo implementa gs_soft.c */
int      gsw_tex_decode_rows(const gsr_state_t *s, uint32_t *dst_argb, int ya, int yb);   /* filas [ya,yb) */
int      gsw_tex_decode(const gsr_state_t *s, uint32_t *dst_argb);   /* tw*th palabras A8R8G8B8; 0 = ok */
uint32_t gsw_tex_gen(const gsr_state_t *s);

/* lo implementa plat/ps3/gs_rsx.c */
extern int gsr_on;
int  gsr_init(void *gcm_ctx, uint32_t dw, uint32_t dh, uint32_t dpitch);
void gsr_prim(const gsr_state_t *s, int nv, const gsr_vtx_t *v);   /* nv = 3 triangulo, 2 sprite */
void gsr_set_display(uint32_t disp_off);                  /* buffer de pantalla del frame en curso */
void gsr_snapshot(void);                                 /* hay que mostrar ya lo dibujado (antes del clear) */
void gsr_present(uint32_t disp_off);                     /* deja la imagen en el buffer de pantalla (si no se hizo ya) */
void gsr_frame_end(void);                                /* tras el flip: limpia el buffer de dibujo */
void gsr_stats(char *buf, int n);
#endif
