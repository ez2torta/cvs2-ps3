/* x86 check of rdx.c's output: a small rasteriser with the pipeline the RSX is given (shaders, depth, blend, alpha test) */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "rdx.h"

static float clampf(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float fac(int f, int dst, const float* s, const float* d, float sa, float da, int c) {
    switch (f & 7) {
    case 0: return 0;
    case 1: return 1;
    case 2: return dst ? s[c] : d[c];                 /* src: the other (dst for src factor; src for dst factor) */
    case 3: return 1 - (dst ? s[c] : d[c]);
    case 4: return sa;
    case 5: return 1 - sa;
    case 6: return da;
    default: return 1 - da;
    }
}

void rdx_view(const RDX_FRAME* f, uint32_t* out /* 640x480 ARGB */) {
    static float zbuf[640 * 480];
    static float col[640 * 480][4];
    uint32_t bi, i;
    int x, y;
    for (i = 0; i < 640 * 480; i++) {
        uint32_t c = f->bg_color;
        col[i][0] = ((c >> 16) & 255) / 255.0f; col[i][1] = ((c >> 8) & 255) / 255.0f; col[i][2] = (c & 255) / 255.0f; col[i][3] = 1;
        zbuf[i] = 0;
    }
    for (bi = 0; bi <= f->nbatches; bi++) {
        const RDX_BATCH* b = bi == 0 ? NULL : &f->batches[bi - 1];
        const RDX_VERT* vs = bi == 0 ? f->bgv : f->verts + b->first;
        uint32_t n = bi == 0 ? (f->bg_plane ? 6 : 0) : b->count, t;
        for (t = 0; t + 2 < n + 0 && t + 3 <= n; t += 3) {
            const RDX_VERT* v[3] = { &vs[t], &vs[t + 1], &vs[t + 2] };
            float sx[3], sy[3], iw[3], zn[3];
            float minx = 1e9, maxx = -1e9, miny = 1e9, maxy = -1e9, area;
            int k;
            for (k = 0; k < 3; k++) {
                iw[k] = 1.0f / v[k]->w;
                sx[k] = (v[k]->x * iw[k] * 0.5f + 0.5f) * 640.0f;
                sy[k] = (0.5f - v[k]->y * iw[k] * 0.5f) * 480.0f;
                zn[k] = v[k]->z * iw[k];
                if (sx[k] < minx) minx = sx[k]; if (sx[k] > maxx) maxx = sx[k];
                if (sy[k] < miny) miny = sy[k]; if (sy[k] > maxy) maxy = sy[k];
            }
            area = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sy[1] - sy[0]) * (sx[2] - sx[0]);
            if (area == 0) continue;
            for (y = (int)floorf(miny < 0 ? 0 : miny); y <= (int)ceilf(maxy > 479 ? 479 : maxy); y++)
            for (x = (int)floorf(minx < 0 ? 0 : minx); x <= (int)ceilf(maxx > 639 ? 639 : maxx); x++) {
                float px = x + 0.5f, py = y + 0.5f;
                float l0 = ((sx[1] - px) * (sy[2] - py) - (sy[1] - py) * (sx[2] - px)) / area;
                float l1 = ((sx[2] - px) * (sy[0] - py) - (sy[2] - py) * (sx[0] - px)) / area;
                float l2 = 1 - l0 - l1, z, ws, u, vv, src[4], base[4], off[4], fg[4], tex[4] = { 1, 1, 1, 1 }, r[4];
                int p = y * 640 + x, c;
                if (l0 < 0 || l1 < 0 || l2 < 0) continue;
                z = l0 * zn[0] + l1 * zn[1] + l2 * zn[2];
                z = z * 0.5f + 0.5f;
                {
                    int func = bi == 0 ? 7 : (b->list == 0 ? b->depth_func : 5), pass;
                    switch (func) {
                    case 0: pass = 0; break; case 1: pass = z < zbuf[p]; break; case 2: pass = z == zbuf[p]; break;
                    case 3: pass = z <= zbuf[p]; break; case 4: pass = z > zbuf[p]; break; case 5: pass = z != zbuf[p]; break;
                    case 6: pass = z >= zbuf[p]; break; default: pass = 1;
                    }
                    if (func == 5 && b && b->list != 0) pass = z >= zbuf[p];   /* RD_GEQUAL for the other lists */
                    if (!pass) continue;
                }
                ws = l0 * iw[0] + l1 * iw[1] + l2 * iw[2];
                u = (l0 * v[0]->u * iw[0] + l1 * v[1]->u * iw[1] + l2 * v[2]->u * iw[2]) / ws;
                vv = (l0 * v[0]->v * iw[0] + l1 * v[1]->v * iw[1] + l2 * v[2]->v * iw[2]) / ws;
                {
                    const float* a[3] = { &v[0]->r, &v[1]->r, &v[2]->r };
                    const float* o[3] = { &v[0]->or_, &v[1]->or_, &v[2]->or_ };
                    const float* g[3] = { &v[0]->fr, &v[1]->fr, &v[2]->fr };
                    for (c = 0; c < 4; c++) {
                        base[c] = (l0 * a[0][c] * iw[0] + l1 * a[1][c] * iw[1] + l2 * a[2][c] * iw[2]) / ws;
                        off[c] = (l0 * o[0][c] * iw[0] + l1 * o[1][c] * iw[1] + l2 * o[2][c] * iw[2]) / ws;
                        fg[c] = (l0 * g[0][c] * iw[0] + l1 * g[1][c] * iw[1] + l2 * g[2][c] * iw[2]) / ws;
                    }
                }
                if (b && b->has_tex) {
                    const RDX_TEX* tx = &f->tex[b->tex];
                    float fu = u, fv = vv;
                    int ix, iy;
                    uint32_t tc;
                    if (b->wrap_u == 2) fu = clampf(fu); else if (b->wrap_u == 1) { fu = fmodf(fabsf(fu), 2.0f); if (fu > 1) fu = 2 - fu; } else fu -= floorf(fu);
                    if (b->wrap_v == 2) fv = clampf(fv); else if (b->wrap_v == 1) { fv = fmodf(fabsf(fv), 2.0f); if (fv > 1) fv = 2 - fv; } else fv -= floorf(fv);
                    ix = (int)(fu * tx->w); iy = (int)(fv * tx->h);
                    if (ix >= tx->w) ix = tx->w - 1; if (iy >= tx->h) iy = tx->h - 1;
                    tc = tx->texels[iy * tx->w + ix];
                    tex[3] = (tc >> 24) / 255.0f; tex[0] = (tc >> 16 & 255) / 255.0f; tex[1] = (tc >> 8 & 255) / 255.0f; tex[2] = (tc & 255) / 255.0f;
                    switch (b->shading & 3) {
                    case 0: for (c = 0; c < 4; c++) src[c] = tex[c]; break;
                    case 1: for (c = 0; c < 3; c++) src[c] = tex[c] * base[c]; src[3] = tex[3]; break;
                    case 2: for (c = 0; c < 3; c++) src[c] = tex[3] * tex[c] + (1 - tex[3]) * base[c]; src[3] = base[3]; break;
                    default: for (c = 0; c < 4; c++) src[c] = tex[c] * base[c]; break;
                    }
                } else for (c = 0; c < 4; c++) src[c] = base[c];
                for (c = 0; c < 3; c++) { src[c] += off[c]; src[c] = src[c] * (1 - fg[3]) + fg[c] * fg[3]; }
                for (c = 0; c < 4; c++) src[c] = clampf(src[c]);
                if (b && b->punch && src[3] < 128.0f / 255.0f) continue;
                for (c = 0; c < 4; c++) r[c] = src[c];
                if (b && b->blend) {
                    for (c = 0; c < 3; c++)
                        r[c] = clampf(src[c] * fac(b->src, 1, src, col[p], src[3], col[p][3], c) + col[p][c] * fac(b->dst, 0, src, col[p], src[3], col[p][3], c));
                    r[3] = clampf(src[3] * fac(b->src, 1, src, col[p], src[3], col[p][3], 3) + col[p][3] * fac(b->dst, 0, src, col[p], src[3], col[p][3], 3));
                }
                if (getenv("CVS2_RDXPIX") && p == atoi(getenv("CVS2_RDXPIX")) ) {
                    fprintf(stderr, "pix batch %u list=%d shade=%d tex=%d ta=%d depth=%d zw=%d blend=%d src=%d dst=%d off=%d fog=%d bil=%d origin=%d | base %.2f %.2f %.2f %.2f off %.2f %.2f %.2f tex %.2f %.2f %.2f %.2f fogf %.2f -> src %.2f %.2f %.2f %.2f -> %.2f %.2f %.2f\n",
                        bi, b ? b->list : -1, b ? b->shading : -1, b ? b->has_tex : -1, b ? b->tex_alpha : -1, b ? b->depth_func : -1, b ? b->zwrite : -1, b ? b->blend : -1,
                        b ? b->src : -1, b ? b->dst : -1, b ? b->offset : -1, b ? b->fog : -1, b ? b->bilinear : -1, b ? b->origin : -1,
                        base[0], base[1], base[2], base[3], off[0], off[1], off[2], tex[0], tex[1], tex[2], tex[3], fg[3], src[0], src[1], src[2], src[3], r[0], r[1], r[2]);
                }
                for (c = 0; c < 4; c++) col[p][c] = r[c];
                if (bi == 0 || b->zwrite) zbuf[p] = z;
            }
        }
    }
    for (i = 0; i < 640 * 480; i++)
        out[i] = 0xFF000000u | (uint32_t)(col[i][0] * 255 + 0.5f) << 16 | (uint32_t)(col[i][1] * 255 + 0.5f) << 8 | (uint32_t)(col[i][2] * 255 + 0.5f);
}
