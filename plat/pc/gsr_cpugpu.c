/* "GPU" en CPU para PC: replica la logica de plat/ps3/gs_rsx.c (escalas de color por variante, alpha test, z de 24 bits con GEQUAL,
 * factores de mezcla de set_blend, mascara de color) y rasteriza con muestreo al vecino. Sirve para ver en PC lo que produciria el
 * backend RSX con una GPU ideal y compararlo con la captura de la consola.
 *   CVS2_CPUGPU=frame  ->  escribe cpugpu_<frame>.ppm (640x448) con ese frame. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "gs_rsx.h"
extern uint64_t gs_fno;
#define plat_frames gs_fno

int gsr_on = 1;
int gsr_init(void *c, uint32_t w, uint32_t h, uint32_t p) { (void)c; (void)w; (void)h; (void)p; return 0; }
void gsr_set_display(uint32_t o) { (void)o; }
void gsr_snapshot(void) {}
void gsr_present(uint32_t o) { (void)o; }
void gsr_frame_end(void) {}
void gsr_stats(char *b, int n) { if (n > 0) b[0] = 0; }

#define W 640
#define H 512
enum { V_FLAT, V_MOD_TCC, V_MOD_NOTCC, V_DEC_TCC, V_DEC_NOTCC };
typedef struct { float x, y, z, u, v, r, g, b, a; } cv_t;

static float fb[H][W][4];
static uint32_t zb[H][W];
static int fb_frame = -1;

/* textura actual (decodificada entera) */
static struct { uint32_t tbp, tbw, tpsm, tw, th, tg, cg; uint32_t *px; int ok; } tc[64]; static int ntc;
static uint32_t *tex_get(const gsr_state_t *s)
{
    int i;
    for (i = 0; i < ntc; i++)
        if (tc[i].tbp == s->tbp && tc[i].tbw == s->tbw && tc[i].tpsm == (uint32_t)s->tpsm && tc[i].tw == (uint32_t)s->tw && tc[i].th == (uint32_t)s->th &&
            tc[i].tg == s->texgen && tc[i].cg == s->clutgen) return tc[i].px;
    if (ntc == 64) { int k; for (k = 0; k < 64; k++) free(tc[k].px); ntc = 0; }
    tc[ntc].px = (uint32_t *)malloc((size_t)s->tw * (size_t)s->th * 4);
    gsw_tex_decode(s, tc[ntc].px);
    tc[ntc].tbp = s->tbp; tc[ntc].tbw = s->tbw; tc[ntc].tpsm = (uint32_t)s->tpsm; tc[ntc].tw = (uint32_t)s->tw; tc[ntc].th = (uint32_t)s->th;
    tc[ntc].tg = s->texgen; tc[ntc].cg = s->clutgen;
    return tc[ntc++].px;
}

static float zscale(int zpsm) { return zpsm == 0x30 || zpsm == 0x31 ? 16777216.0f : 65536.0f; }

static void sample(const gsr_state_t *s, const uint32_t *px, float u, float v, float o[4])
{
    int x = (int)floorf(u), y = (int)floorf(v);
    uint32_t c;
    if (s->wms == 0) x = ((x % s->tw) + s->tw) % s->tw; else x = x < 0 ? 0 : x >= s->tw ? s->tw - 1 : x;
    if (s->wmt == 0) y = ((y % s->th) + s->th) % s->th; else y = y < 0 ? 0 : y >= s->th ? s->th - 1 : y;
    c = px[(size_t)y * (size_t)s->tw + (size_t)x];
    o[0] = (float)((c >> 16) & 255) / 255.0f; o[1] = (float)((c >> 8) & 255) / 255.0f; o[2] = (float)(c & 255) / 255.0f; o[3] = (float)(c >> 24) / 255.0f;
}

static float bfac(int f, const float src[4], const float dst[4], float cst, int ch)
{
    (void)dst;
    switch (f) {
    case 0: return 0.0f;                                  /* ZERO */
    case 1: return 1.0f;                                  /* ONE */
    case 2: return src[3];                                /* SRC_ALPHA */
    case 3: return 1.0f - src[3];                         /* ONE_MINUS_SRC_ALPHA */
    case 4: return dst[3];                                /* DST_ALPHA */
    case 5: return 1.0f - dst[3];                         /* ONE_MINUS_DST_ALPHA */
    case 6: return cst;                                   /* CONSTANT_ALPHA */
    default: return 1.0f - cst;
    }
    (void)ch;
}

typedef struct { int sf, df, eq; } blend_t;
static blend_t blend_of(const gsr_state_t *s)
{
    int A = s->bA, B = s->bB, C = s->bC, D = s->bD;
    int cf = C == 0 ? 2 : C == 1 ? 4 : 6, icf = C == 0 ? 3 : C == 1 ? 5 : 7;
    blend_t b = { 2, 3, 0 };
    if (A == 0 && B == 1 && D == 1) { b.sf = cf; b.df = icf; }
    else if (A == 0 && B == 2 && D == 1) { b.sf = cf; b.df = 1; }
    else if (A == 0 && B == 2 && D == 2) { b.sf = cf; b.df = 0; }
    else if (A == 1 && B == 0 && D == 0) { b.sf = icf; b.df = cf; }
    else if (A == 2 && B == 0 && D == 1) { b.sf = cf; b.df = 1; b.eq = 1; }
    else if (A == 2 && B == 1 && D == 1) { b.sf = 0; b.df = icf; }
    else if (A == 1 && B == 2 && D == 0) { b.sf = 1; b.df = cf; }
    else if (A == 1 && B == 2 && D == 2) { b.sf = 0; b.df = cf; }
    else if (A == B && D == 0) { b.sf = 1; b.df = 0; }
    else if (A == B && D == 1) { b.sf = 0; b.df = 1; }
    else if (A == B) { b.sf = 0; b.df = 0; }
    return b;
}

static void tri(const gsr_state_t *s, int var, int blend, const uint32_t *px, const cv_t *a, const cv_t *b, const cv_t *c)
{
    float minx = fminf(a->x, fminf(b->x, c->x)), maxx = fmaxf(a->x, fmaxf(b->x, c->x));
    float miny = fminf(a->y, fminf(b->y, c->y)), maxy = fmaxf(a->y, fmaxf(b->y, c->y));
    int x0 = (int)floorf(minx), x1 = (int)ceilf(maxx), y0 = (int)floorf(miny), y1 = (int)ceilf(maxy), x, y;
    float area = (b->x - a->x) * (c->y - a->y) - (b->y - a->y) * (c->x - a->x);
    float zs = zscale(s->zpsm);
    blend_t bl = blend_of(s);
    int sx0 = s->scx0, sx1 = s->scx1 + 1, sy0 = s->scy0, sy1 = s->scy1 + 1;
    uint32_t mask = 0;
    if ((s->fbmsk & 0xffu) != 0xffu) mask |= 1; if ((s->fbmsk & 0xff00u) != 0xff00u) mask |= 2;
    if ((s->fbmsk & 0xff0000u) != 0xff0000u) mask |= 4; if ((s->fbmsk & 0xff000000u) != 0xff000000u) mask |= 8;
    if (fabsf(area) < 1e-6f) return;
    if (x0 < sx0) x0 = sx0; if (y0 < sy0) y0 = sy0; if (x1 > sx1) x1 = sx1; if (y1 > sy1) y1 = sy1;
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > W) x1 = W; if (y1 > H) y1 = H;
    for (y = y0; y < y1; y++)
        for (x = x0; x < x1; x++) {
            float px_ = (float)x + 0.5f, py_ = (float)y + 0.5f;
            float w0 = ((b->x - px_) * (c->y - py_) - (b->y - py_) * (c->x - px_)) / area;
            float w1 = ((c->x - px_) * (a->y - py_) - (c->y - py_) * (a->x - px_)) / area;
            float w2 = 1.0f - w0 - w1;
            float col[4], src[4], t[4] = { 1, 1, 1, 1 }, z, u, v;
            uint32_t zi;
            if (w0 < -1e-4f || w1 < -1e-4f || w2 < -1e-4f) continue;
            z = w0 * a->z + w1 * b->z + w2 * c->z;                       /* NDC */
            if (z < -1.0f || z > 1.0f) continue;
            zi = (uint32_t)floorf((z * 0.5f + 0.5f) * 16777215.0f + 0.5f);
            if (s->zte) {
                uint32_t zd = zb[y][x]; int pass;
                switch (s->ztst) { case 0: pass = 0; break; case 1: pass = 1; break; case 2: pass = zi >= zd; break; default: pass = zi > zd; break; }
                if (!pass) continue;
            }
            u = w0 * a->u + w1 * b->u + w2 * c->u; v = w0 * a->v + w1 * b->v + w2 * c->v;
            col[0] = w0 * a->r + w1 * b->r + w2 * c->r; col[1] = w0 * a->g + w1 * b->g + w2 * c->g;
            col[2] = w0 * a->b + w1 * b->b + w2 * c->b; col[3] = w0 * a->a + w1 * b->a + w2 * c->a;
            if (var != V_FLAT) sample(s, px, u * (float)s->tw, v * (float)s->th, t);
            switch (var) {
            case V_FLAT: memcpy(src, col, sizeof src); break;
            case V_MOD_TCC: for (int k = 0; k < 4; k++) src[k] = t[k] * col[k]; break;
            case V_MOD_NOTCC: for (int k = 0; k < 3; k++) src[k] = t[k] * col[k]; src[3] = col[3]; break;
            case V_DEC_TCC: src[0] = t[0]; src[1] = t[1]; src[2] = t[2]; src[3] = t[3] * col[3]; break;
            default: src[0] = t[0]; src[1] = t[1]; src[2] = t[2]; src[3] = col[3]; break;
            }
            for (int k = 0; k < 4; k++) src[k] = src[k] < 0 ? 0 : src[k] > 1 ? 1 : src[k];
            if (s->ate && s->atst > 1) {                                  /* alpha test por hardware (8 bits) */
                int ai = (int)floorf(src[3] * 255.0f + 0.5f), ref = s->aref, pass;
                if (s->abe) { ref = ref * 255 / 128; if (ref > 255) ref = 255; }
                switch (s->atst) { case 2: pass = ai < ref; break; case 3: pass = ai <= ref; break; case 4: pass = ai == ref; break;
                                   case 5: pass = ai >= ref; break; case 6: pass = ai > ref; break; default: pass = ai != ref; break; }
                if (!pass) continue;
            }
            {
                float *d = fb[y][x], out[4];
                if (blend) {
                    float cst = fminf((float)(s->bfix * 255 / 128), 255.0f) / 255.0f;
                    float fs = bfac(bl.sf, src, d, cst, 0), fd = bfac(bl.df, src, d, cst, 0);
                    for (int k = 0; k < 3; k++) {
                        float r = bl.eq ? fs * src[k] - fd * d[k] : fs * src[k] + fd * d[k];
                        out[k] = r < 0 ? 0 : r > 1 ? 1 : r;
                    }
                    out[3] = src[3];
                } else memcpy(out, src, sizeof out);
                for (int k = 0; k < 4; k++) if (mask >> k & 1) d[k] = out[k];
                if (s->zte && !s->zmsk) zb[y][x] = zi;
            }
        }
}

static void dump(int frame)
{
    char fn[64]; FILE *f; int x, y;
    snprintf(fn, sizeof fn, "cpugpu_%d.ppm", frame);
    f = fopen(fn, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d 448\n255\n", W);
    for (y = 0; y < 448; y++) for (x = 0; x < W; x++) for (int k = 0; k < 3; k++) fputc((int)(fb[y][x][k] * 255.0f + 0.5f), f);
    fclose(f);
}

void gsr_prim(const gsr_state_t *s0, int nv, const gsr_vtx_t *v)
{
    extern uint64_t plat_frames;
    static long target = -1; static int done;
    gsr_state_t s = *s0;
    int var, blend = s.abe, i, static_fail = 0;
    float a_last = v[nv - 1].a, zs, rs, as, sx = 2.0f / W, sy = 2.0f / H;
    cv_t q[6], A;
    const uint32_t *px = 0;
    if (target < 0) { const char *e = getenv("CVS2_CPUGPU"); target = e ? atol(e) : 0; }
    if (target <= 0) return;
    if ((long)plat_frames > target) { if (!done) { dump((int)target); done = 1; } return; }
    if ((long)plat_frames != target) return;
    if (fb_frame != (int)target) { memset(fb, 0, sizeof fb); memset(zb, 0, sizeof zb); fb_frame = (int)target; }
    if (s.ate) {
        int pass = 1, ai = (int)(a_last + 0.5f);
        if (s.atst == 0) pass = 0;
        else if (s.atst == 1) pass = 1;
        else if (!s.tme) {
            switch (s.atst) { case 2: pass = ai < s.aref; break; case 3: pass = ai <= s.aref; break; case 4: pass = ai == s.aref; break;
                              case 5: pass = ai >= s.aref; break; case 6: pass = ai > s.aref; break; default: pass = ai != s.aref; break; }
        } else static_fail = -1;
        if (static_fail == 0) {
            if (!pass) {
                switch (s.afail) { case 0: return; case 1: s.zmsk = 1; break; case 2: s.fbmsk = 0xffffffffu; break; default: s.zmsk = 1; s.fbmsk |= 0xff000000u; break; }
            }
            s.ate = 0;
        }
    }
    var = !s.tme ? V_FLAT : (s.tfx == 1 ? (s.tcc ? V_DEC_TCC : V_DEC_NOTCC) : (s.tcc ? V_MOD_TCC : V_MOD_NOTCC));
    if (s.tme) { px = tex_get(&s); }
    switch (var) {
    case V_FLAT:      rs = 1.0f / 255.0f; as = blend ? 1.0f / 128.0f : 1.0f / 255.0f; break;
    case V_MOD_TCC:   rs = 1.0f / 128.0f; as = blend ? 255.0f / 16384.0f : 1.0f / 128.0f; break;
    case V_MOD_NOTCC: rs = 1.0f / 128.0f; as = blend ? 1.0f / 128.0f : 1.0f / 255.0f; break;
    case V_DEC_TCC:   rs = 1.0f / 128.0f; as = 0; break;
    default:          rs = 1.0f / 128.0f; as = blend ? 1.0f / 128.0f : 1.0f / 255.0f; break;
    }
    zs = zscale(s.zpsm);
    for (i = 0; i < nv; i++) {
        float zz = v[i].z; if (zz > zs - 1.0f) zz = zs - 1.0f;
        q[i].x = v[i].x; q[i].y = v[i].y;                         /* pixeles (equivale al viewport de la GPU) */
        q[i].z = zz / zs * 2.0f - 1.0f;
        q[i].u = v[i].u / (float)(s.tw ? s.tw : 1); q[i].v = v[i].v / (float)(s.th ? s.th : 1);
        q[i].r = v[i].r * rs; q[i].g = v[i].g * rs; q[i].b = v[i].b * rs;
        q[i].a = var == V_DEC_TCC ? (blend ? 255.0f / 128.0f : 1.0f) : v[i].a * as;
    }
    (void)sx; (void)sy; (void)A;
    if (nv == 2) {
        cv_t a = q[0], b = q[1], c, d;
        a.r = b.r; a.g = b.g; a.b = b.b; a.a = b.a; a.z = b.z;
        c = b; d = a;
        c.x = a.x; c.u = a.u; c.y = b.y; c.v = b.v;
        d.x = b.x; d.u = b.u; d.y = a.y; d.v = a.v;
        tri(&s, var, blend, px, &a, &d, &b);
        tri(&s, var, blend, px, &a, &b, &c);
    } else tri(&s, var, blend, px, &q[0], &q[1], &q[2]);
}
