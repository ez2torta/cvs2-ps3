/* Banco de pruebas en PC del decodificador de texturas del backend RSX: sustituye a gs_rsx.c.
 * Con CVS2_TEXCHK=1, gsw_tex_decode_rows compara el camino rapido con el lento (bit a bit) y lo registra.
 * Cada textura distinta (direccion, formato, tamano, generaciones) se decodifica una sola vez. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "gs_rsx.h"

int gsr_on = 1;
int gsr_init(void *c, uint32_t w, uint32_t h, uint32_t p) { (void)c; (void)w; (void)h; (void)p; return 0; }
void gsr_set_display(uint32_t o) { (void)o; }
void gsr_snapshot(void) {}
void gsr_present(uint32_t o) { (void)o; }
void gsr_frame_end(void) {}
void gsr_stats(char *b, int n) { if (n > 0) b[0] = 0; }

void gsr_prim(const gsr_state_t *s, int nv, const gsr_vtx_t *v)
{
    static struct { uint32_t tbp, tbw, psm, tw, th, tg, cg; } seen[4096];
    static uint32_t *buf; static int n;
    int i;
    (void)nv; (void)v;
    if (!s->tme || s->tw < 1 || s->th < 1 || s->tw * s->th > 1024 * 1024) return;
    for (i = 0; i < n; i++)
        if (seen[i].tbp == s->tbp && seen[i].tbw == s->tbw && seen[i].psm == (uint32_t)s->tpsm && seen[i].tw == (uint32_t)s->tw &&
            seen[i].th == (uint32_t)s->th && seen[i].tg == s->texgen && seen[i].cg == s->clutgen) return;
    if (n < 4096) { seen[n].tbp = s->tbp; seen[n].tbw = s->tbw; seen[n].psm = (uint32_t)s->tpsm; seen[n].tw = (uint32_t)s->tw;
                    seen[n].th = (uint32_t)s->th; seen[n].tg = s->texgen; seen[n].cg = s->clutgen; n++; }
    if (!buf) buf = (uint32_t *)malloc(1024 * 1024 * 4);
    gsw_tex_decode(s, buf);
}
