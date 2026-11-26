/* GPU nula para perfilar en PC el camino completo del backend RSX (analisis de paquetes GS, armado de vertices, VU1) sin dibujar. */
#include <stdint.h>
#include "gs_rsx.h"
int gsr_on = 1;
int gsr_init(void *c, uint32_t w, uint32_t h, uint32_t p) { (void)c; (void)w; (void)h; (void)p; return 0; }
void gsr_set_display(uint32_t o) { (void)o; }
void gsr_snapshot(void) {}
void gsr_present(uint32_t o) { (void)o; }
void gsr_frame_end(void) {}
void gsr_stats(char *b, int n) { if (n > 0) b[0] = 0; }
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
extern uint64_t gs_fno;
#define plat_frames gs_fno
static uint32_t hsum = 2166136261u; static unsigned long np;
void gsr_prim(const gsr_state_t *s, int nv, const gsr_vtx_t *v)
{   /* huella de todo lo que recibiria la GPU (comparacion A/B de optimizaciones del front-end) */
    const uint8_t *b = (const uint8_t *)s; size_t i, n = sizeof *s;
    for (i = 0; i < n; i++) { hsum ^= b[i]; hsum *= 16777619u; }
    b = (const uint8_t *)v; n = (size_t)nv * sizeof *v;
    for (i = 0; i < n; i++) { hsum ^= b[i]; hsum *= 16777619u; }
    {   /* CVS2_FBSUM=frame: resumen de destinos de dibujo (fbp/fbw/psm/scissor) de ese frame y de lo que se lee como textura */
        extern uint64_t plat_frames; static long ff = -1; static struct { int fbp, fbw, fpsm, scy1, scx0, scx1, scy0, n, tn; } d[64]; static int nd;
        if (ff < 0) { const char *e = getenv("CVS2_FBSUM"); ff = e ? atol(e) : 0; }
        if (ff > 0 && (long)plat_frames == ff) {
            int k; for (k = 0; k < nd; k++) if (d[k].fbp == s->fbp && d[k].fbw == s->fbw && d[k].fpsm == s->fpsm && d[k].scy1 == s->scy1 && d[k].scx0 == s->scx0 && d[k].scx1 == s->scx1 && d[k].scy0 == s->scy0) break;
            if (k == nd && nd < 64) { d[nd].fbp = s->fbp; d[nd].fbw = s->fbw; d[nd].fpsm = s->fpsm; d[nd].scy1 = s->scy1; d[nd].scx0 = s->scx0; d[nd].scx1 = s->scx1; d[nd].scy0 = s->scy0; d[nd].n = 0; d[nd].tn = 0; nd++; }
            if (k < 64) { d[k].n++; if (s->tme) d[k].tn++; if (d[k].n == 1) fprintf(stderr, "FB new fbp=%d(vram page %d) fbw=%d fpsm=%d scy1=%d first prim tbp=%x tme=%d\n", s->fbp, s->fbp * 32, s->fbw, s->fpsm, s->scy1, s->tbp, s->tme); }
        }
        if (ff > 0 && (long)plat_frames == ff + 1 && nd) { int k; for (k = 0; k < nd; k++) fprintf(stderr, "FBSUM fbp=%d fbw=%d fpsm=%d scis x=%d..%d y=%d..%d prims=%d textured=%d\n", d[k].fbp, d[k].fbw, d[k].fpsm, d[k].scx0, d[k].scx1, d[k].scy0, d[k].scy1, d[k].n, d[k].tn); nd = 0; }
    }
    {   /* CVS2_HUDDUMP=frame: vuelca las primitivas de la franja superior (HUD) de ese frame */
        extern uint64_t plat_frames; static long hf = -1;
        if (hf < 0) { const char *e = getenv("CVS2_HUDDUMP"); hf = e ? atol(e) : 0; }
        if (hf > 0 && (long)plat_frames == hf && v[0].y < 70.f) {
            if (s->tme) {
                static uint32_t seen[64]; static int ns; int k, dup = 0; uint32_t key = s->tbp * 31u + s->clutgen;
                for (k = 0; k < ns; k++) if (seen[k] == key) dup = 1;
                if (!dup && ns < 64 && s->tw * s->th <= 512 * 512) {
                    static uint32_t buf[512 * 512]; char fn[96]; FILE *f;
                    seen[ns++] = key;
                    if (!gsw_tex_decode(s, buf)) {
                        snprintf(fn, sizeof fn, "build/snd/hudtex_%02d_%x.ppm", ns, s->tbp);
                        f = fopen(fn, "wb");
                        if (f) { int i; fprintf(f, "P6\n%d %d\n255\n", s->tw, s->th);
                            for (i = 0; i < s->tw * s->th; i++) { uint32_t c = buf[i]; fputc(c & 255, f); fputc((c >> 8) & 255, f); fputc((c >> 16) & 255, f); }
                            fclose(f); }
                    }
                }
            }
            fprintf(stderr, "HUD %s tme=%d tfx=%d tcc=%d psm=%02x tw=%d th=%d abe=%d A%dB%dC%dD%d fix=%d ate=%d atst=%d aref=%d afail=%d zte=%d ztst=%d zmsk=%d fbmsk=%x bil=%d clutgen=%x tbp=%x | (%.0f,%.0f z=%.0f c=%.0f,%.0f,%.0f,%.0f uv=%.0f,%.0f)-(%.0f,%.0f c=%.0f,%.0f,%.0f,%.0f uv=%.0f,%.0f)\n",
                    nv == 2 ? "spr" : "tri", s->tme, s->tfx, s->tcc, s->tpsm, s->tw, s->th, s->abe, s->bA, s->bB, s->bC, s->bD, s->bfix, s->ate, s->atst, s->aref, s->afail,
                    s->zte, s->ztst, s->zmsk, s->fbmsk, s->bilinear, s->clutgen, s->tbp,
                    v[0].x, v[0].y, v[0].z, v[0].r, v[0].g, v[0].b, v[0].a, v[0].u, v[0].v,
                    v[nv-1].x, v[nv-1].y, v[nv-1].r, v[nv-1].g, v[nv-1].b, v[nv-1].a, v[nv-1].u, v[nv-1].v);
        }
    }
    {   /* CVS2_ZSTAT=1: distribucion de z (rango real que usa el juego) */
        static int on = -1; static double zmax; static unsigned long nz, c21, c22, c23, c24, c26; int k;
        if (on < 0) { const char *e = getenv("CVS2_ZSTAT"); on = e && *e && *e != '0'; }
        if (on) {
            for (k = 0; k < nv; k++) { double z = v[k].z; nz++; if (z > zmax) zmax = z; if (z >= 2097152.0) c21++; if (z >= 4194304.0) c22++; if (z >= 8388608.0) c23++; if (z >= 16777216.0) c24++; if (z >= 67108864.0) c26++; }
            if ((np % 200000) == 0) fprintf(stderr, "zstat n=%lu max=%.0f >=2^21:%lu >=2^22:%lu >=2^23:%lu >=2^24:%lu >=2^26:%lu zpsm=%02x\n", nz, zmax, c21, c22, c23, c24, c26, s->zpsm);
        }
    }
    if ((++np % 500000) == 0) fprintf(stderr, "primsum n=%lu %08x\n", np, hsum);
}
