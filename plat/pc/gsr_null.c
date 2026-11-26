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
static uint32_t hsum = 2166136261u; static unsigned long np;
void gsr_prim(const gsr_state_t *s, int nv, const gsr_vtx_t *v)
{   /* huella de todo lo que recibiria la GPU (comparacion A/B de optimizaciones del front-end) */
    const uint8_t *b = (const uint8_t *)s; size_t i, n = sizeof *s;
    for (i = 0; i < n; i++) { hsum ^= b[i]; hsum *= 16777619u; }
    b = (const uint8_t *)v; n = (size_t)nv * sizeof *v;
    for (i = 0; i < n; i++) { hsum ^= b[i]; hsum *= 16777619u; }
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
            fprintf(stderr, "HUD %s tme=%d tfx=%d tcc=%d psm=%02x tw=%d th=%d abe=%d A%dB%dC%dD%d fix=%d ate=%d atst=%d afail=%d zte=%d ztst=%d zmsk=%d fbmsk=%x bil=%d clutgen=%x | (%.0f,%.0f z=%.0f c=%.0f,%.0f,%.0f,%.0f uv=%.0f,%.0f)-(%.0f,%.0f c=%.0f,%.0f,%.0f,%.0f uv=%.0f,%.0f)\n",
                    nv == 2 ? "spr" : "tri", s->tme, s->tfx, s->tcc, s->tpsm, s->tw, s->th, s->abe, s->bA, s->bB, s->bC, s->bD, s->bfix, s->ate, s->atst, s->afail,
                    s->zte, s->ztst, s->zmsk, s->fbmsk, s->bilinear, s->clutgen,
                    v[0].x, v[0].y, v[0].z, v[0].r, v[0].g, v[0].b, v[0].a, v[0].u, v[0].v,
                    v[nv-1].x, v[nv-1].y, v[nv-1].r, v[nv-1].g, v[nv-1].b, v[nv-1].a, v[nv-1].u, v[nv-1].v);
        }
    }
    if ((++np % 500000) == 0) fprintf(stderr, "primsum n=%lu %08x\n", np, hsum);
}
