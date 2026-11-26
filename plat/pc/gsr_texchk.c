/* Banco de pruebas en PC del decodificador de texturas del backend RSX: sustituye a gs_rsx.c.
 * Con CVS2_TEXCHK=1, gsw_tex_decode_rows compara el camino rapido con el lento (bit a bit) y lo registra.
 * Cada textura distinta (direccion, formato, tamano, generaciones) se decodifica una sola vez. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "gs_rsx.h"

int gsr_on = 1;
int gsr_init(void *c, uint32_t w, uint32_t h, uint32_t p) { (void)c; (void)w; (void)h; (void)p; return 0; }
void gsr_set_display(uint32_t o) { (void)o; }
void gsr_snapshot(void) {}
void gsr_present(uint32_t o) { (void)o; }
void gsr_frame_end(void) {}
void gsr_stats(char *b, int n) { if (n > 0) b[0] = 0; }

/* oraculo de cache: la primera vez que se ve una clave se guarda la huella de la textura decodificada; cuando se vuelve a ver
 * (cache hit en el backend real) se decodifica de nuevo y se comprueba que sigue igual. Una diferencia = textura vieja (huella de VRAM insuficiente). */
static uint32_t fnv(const uint32_t *p, size_t n) { uint32_t h = 2166136261u; size_t i; for (i = 0; i < n; i++) { h ^= p[i]; h *= 16777619u; } return h; }
static void stale_oracle(const gsr_state_t *s)
{
    static struct { uint32_t tbp, tbw, psm, tw, th, tg, cg, h; } o[8192]; static int no; static uint32_t *b; static unsigned hits, stale, ctr;
    int i;
    if (s->tw * s->th > 256 * 256) return;
    if (!b) b = (uint32_t *)malloc(256 * 256 * 4);
    for (i = 0; i < no; i++)
        if (o[i].tbp == s->tbp && o[i].tbw == s->tbw && o[i].psm == (uint32_t)s->tpsm && o[i].tw == (uint32_t)s->tw && o[i].th == (uint32_t)s->th &&
            o[i].tg == s->texgen && o[i].cg == s->clutgen) {
            if (s->tw * s->th > 4096 && (++ctr & 63) != 0) return;
            gsw_tex_decode(s, b); hits++;
            if (fnv(b, (size_t)s->tw * (size_t)s->th) != o[i].h) { stale++; if (stale < 20) fprintf(stderr, "staleorc: VIEJA tbp=%x tbw=%u psm=%02x %dx%d (%u de %u)\n", s->tbp, s->tbw, s->tpsm, s->tw, s->th, stale, hits); }
            else if ((hits & 1023) == 0) fprintf(stderr, "staleorc: %u hits comprobados, %u viejos\n", hits, stale);
            return;
        }
    if (no < 8192) { gsw_tex_decode(s, b); o[no].tbp = s->tbp; o[no].tbw = s->tbw; o[no].psm = (uint32_t)s->tpsm; o[no].tw = (uint32_t)s->tw; o[no].th = (uint32_t)s->th;
                     o[no].tg = s->texgen; o[no].cg = s->clutgen; o[no].h = fnv(b, (size_t)s->tw * (size_t)s->th); no++; }
}

void gsr_prim(const gsr_state_t *s, int nv, const gsr_vtx_t *v)
{
    if (s->tme && s->tw >= 1 && s->th >= 1) stale_oracle(s);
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
    {   /* franjas: decodificar por trozos (distintos tamanos y orden inverso) debe dar lo mismo que entera */
        static uint32_t *b2; static unsigned nchk, nbad;
        int bh = s->th >= 64 ? s->th / 64 : 1, y, k;
        if (!b2) b2 = (uint32_t *)malloc(1024 * 1024 * 4);
        memset(b2, 0xa5, (size_t)s->tw * (size_t)s->th * 4);
        for (k = 0; k < 2; k++)
            for (y = 0; y < s->th; y += bh * 3) {
                int ya = k ? s->th - y - bh * 3 : y, yb = ya + bh * 3;
                if (ya < 0) ya = 0;
                if (yb > s->th) yb = s->th;
                if (yb > ya) gsw_tex_decode_rows(s, b2, ya, yb);
            }
        nchk++;
        if (memcmp(buf, b2, (size_t)s->tw * (size_t)s->th * 4)) { nbad++; fprintf(stderr, "bandchk: DIFERENCIA %dx%d psm=%02x (%u de %u)\n", s->tw, s->th, s->tpsm, nbad, nchk); }
        else if ((nchk & 255) == 0) fprintf(stderr, "bandchk: %u texturas por franjas, %u distintas\n", nchk, nbad);
    }
}
