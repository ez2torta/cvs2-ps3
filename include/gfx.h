/* Interfaz grafica del port (tareas 1.7, 2.1 y 5.1).
 *
 * `gs.c` de upstream decodifica paquetes GIF y estado del GS. Esta interfaz
 * separa esa logica del destino: stub en 1.7, rasterizador por software en
 * 2.2 y RSX/libgcm en 5.1.
 */
#ifndef CVS2_GFX_H
#define CVS2_GFX_H

#include <stdint.h>

typedef struct {
    float x, y, z;
    float u, v;
    uint32_t rgba;
} gfx_vertex;

typedef struct {
    const void *pixels;
    int w, h, psm;
    int swizzle;
    uint32_t clut;
} gfx_texture;

typedef struct {
    int blend;
    int depth_test;
    int depth_write;
    int cull;
    int scissor_x, scissor_y, scissor_w, scissor_h;
} gfx_state;

int  gfx_init(int width, int height, const char *title);
void gfx_shutdown(void);
void gfx_begin_frame(void);
void gfx_end_frame(void);

void gfx_set_state(const gfx_state *s);
void gfx_set_texture(const gfx_texture *t);
void gfx_draw_tris(const gfx_vertex *v, int n);
void gfx_clear(uint32_t rgba, float depth);
void gfx_flip(void);
int  gfx_should_quit(void);

/* Backend nulo: valida el flujo sin dibujar (tarea 2.1). */
int  gfx_stub_init(int width, int height, const char *title);

#endif
