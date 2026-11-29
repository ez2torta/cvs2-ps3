#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "rdx.h"
#if defined(__ALTIVEC__) && defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#include <altivec.h>
#define RDX_VMX 1       /* the PPU's vector unit builds the vertices (docs/PLAN-OPTIM-PPU.md, step 3) */
#endif
int rdx_novmx;          /* 1: the scalar path (novmx.txt in the app) */
int rdx_selfcheck;      /* 1: every triangle the vector path keeps is also made the scalar way and compared (vmxcheck.txt) */
static uint32_t chk_n, chk_dec, chk_vtx; static float chk_err_ndc, chk_err_w, chk_err_uv;

static RDX_HOST host;
static double acc_pre, acc_sort, acc_tex, acc_tri, acc_all; static uint32_t acc_n; static double acc_pxn[8], acc_pxt[8];
static inline double nowms(void) { return host.ms ? host.ms() : 0.0; }
#define RDX_FOG 0   /* per-vertex fog: off while the shaders have none */
static uint32_t lay[L_WORDS];
static uint32_t arena_gen[2];
static int need_reset;                 /* the texture arena filled up: emptied at the start of the next frame */

static inline uint32_t rd32(const uint8_t* m, uint32_t a) {
    uint32_t v;
    memcpy(&v, m + a, 4);
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    v = __builtin_bswap32(v);
#endif
    return v;
}
static inline float rdf(const uint8_t* m, uint32_t a) {
    uint32_t v = rd32(m, a);
    float f;
    memcpy(&f, &v, 4);
    return f;
}
static inline uint32_t rd16(const uint8_t* m, uint32_t a) { return (uint32_t)m[a] | (uint32_t)m[a + 1] << 8; }

typedef struct { float x, y, z, u, v; uint32_t base, offset; } V;   /* RD_VTX */
static void read_vtx(const uint8_t* m, uint32_t a, V* o) {
    o->x = rdf(m, a); o->y = rdf(m, a + 4); o->z = rdf(m, a + 8); o->u = rdf(m, a + 12); o->v = rdf(m, a + 16);
    o->base = rd32(m, a + 20); o->offset = rd32(m, a + 24);
}

int rdx_init(const RDX_HOST* h, const uint32_t* layout) {
    host = *h;
    memcpy(lay, layout, sizeof lay);
    arena_gen[0] = arena_gen[1] = 1;
    return 0;
}

/* ---- textures ---- */
#define NHASH 8192
typedef struct { uint32_t addr, serial, pal, key, gen, tx; int arena; RDX_TEX t; int used; } TE;
static TE hash_tab[NHASH];
static RDX_TEX* texlist;
static int ntexlist, maxtexlist;
static uint8_t five[32];

static uint32_t pal_hash(const uint8_t* m, uint32_t pal, int n) {
    uint32_t h = 2166136261u;
    int i;
    for (i = 0; i < n; i++) h = (h ^ rd32(m, lay[L_PALETTE] + (((pal + i) & 1023) << 2))) * 16777619u;
    return h;
}

/* texture index in the frame's table, or -1 */
static int texture(const uint8_t* m, uint32_t tex_addr, int palette, int tex_alpha, int arena, RDX_STATS* st) {
    int w = (int)rd32(m, tex_addr + lay[L_T_WIDTH]), h = (int)rd32(m, tex_addr + lay[L_T_HEIGHT]);
    arena = 0;      /* one arena that lives across frames: a texture is kept while its serial and palette are the same */
    int fmt = (int)rd32(m, tex_addr + lay[L_T_FORMAT]);
    uint32_t texels = rd32(m, tex_addr + lay[L_T_TEXELS]), serial = rd32(m, tex_addr + lay[L_T_SERIAL]);
    int pal = fmt == 5 || fmt == 6;
    int entries = fmt == 5 ? 16 : 256;
    uint32_t ph = pal ? pal_hash(m, (uint32_t)palette, entries) : 0;
    uint32_t key = (uint32_t)(fmt * 3 + tex_alpha) * 2654435761u ^ texels * 40503u ^ serial * 9973u ^ ph * 31u;
    uint32_t slot = key & (NHASH - 1), tries;
    TE* e = NULL;
    size_t n = (size_t)w * (size_t)h, i;
    uint32_t pa[256];
    if (w < 1 || h < 1 || w > 1024 || h > 1024 || texels == 0) { st->tex_fail++; return -1; }
    for (tries = 0; tries < 8; tries++) {
        TE* c = &hash_tab[(slot + tries) & (NHASH - 1)];
        if (c->used && c->addr == tex_addr && c->serial == serial && c->pal == ph && c->key == (uint32_t)(fmt * 3 + tex_alpha) &&
            c->t.w == w && c->t.h == h && c->tx == texels && c->t.gen == arena_gen[c->arena] && c->arena == arena) {
            e = c;
            break;
        }
        if (!c->used || c->t.gen != arena_gen[c->arena]) { if (!e) e = c; if (!c->used) break; }
    }
    if (e && e->used && e->addr == tex_addr && e->serial == serial && e->pal == ph && e->key == (uint32_t)(fmt * 3 + tex_alpha) &&
        e->t.w == w && e->t.h == h && e->tx == texels && e->t.gen == arena_gen[e->arena] && e->arena == arena) {
        st->tex_hit++;
        goto found;
    }
    if (!e) e = &hash_tab[slot];       /* replace the first of the run */
    {
        double tt = nowms();
        uint32_t off = 0;
#ifdef RDX_NATIVE16
        /* the 16-bit formats go to the GPU as they are, each word byte-swapped (it reads them big-endian): half the bytes
           of ARGB8 written to the GPU's memory, and no per-pixel decode */
        if (!pal && fmt <= 2) {
            uint16_t* d = host.alloc(arena, n * 2, &off);
            const uint64_t M = 0x00FF00FF00FF00FFull;
            if (!d) { need_reset = 1; st->tex_fail++; return -1; }
            for (i = 0; i + 4 <= n; i += 4) {
                uint64_t x;
                memcpy(&x, m + texels + i * 2, 8);
                x = ((x & M) << 8) | ((x >> 8) & M);
                memcpy(d + i, &x, 8);
            }
            for (; i < n; i++) d[i] = (uint16_t)(m[texels + i * 2] << 8 | m[texels + i * 2 + 1]);
            e->used = 1; e->addr = tex_addr; e->serial = serial; e->pal = ph; e->key = (uint32_t)(fmt * 3 + tex_alpha);
            e->tx = texels; e->arena = arena; e->t.w = w; e->t.h = h; e->t.texels = (uint32_t*)d; e->t.gpu_off = off; e->t.gen = arena_gen[arena];
            e->t.fmt16 = fmt + 1; e->t.force_alpha = !tex_alpha && fmt != 1;
            st->tex_new++;
            { double dt = nowms() - tt; acc_tex += dt; acc_pxn[fmt & 7] += (double)n; acc_pxt[fmt & 7] += dt; }
            goto found;
        }
#endif
        uint32_t* px = host.alloc(arena, n * 4, &off);
        if (!px) { need_reset = 1; st->tex_fail++; return -1; }
        if (pal) {
            for (i = 0; i < (size_t)entries; i++) pa[i] = rd32(m, lay[L_PALETTE] + (((uint32_t)(palette + (int)i) & 1023) << 2));
            if (!tex_alpha) for (i = 0; i < (size_t)entries; i++) pa[i] |= 0xFF000000u;
            for (i = 0; i < n; i++) {
                uint8_t t = m[texels + i];
                px[i] = pa[fmt == 5 ? t & 15 : t];
            }
        } else {
            for (i = 0; i < n; i++) {
                uint32_t p = rd16(m, texels + (uint32_t)i * 2), c;
                if (fmt == 0) c = (p & 0x8000 ? 0xFF000000u : 0) | (uint32_t)five[p >> 10 & 31] << 16 | (uint32_t)five[p >> 5 & 31] << 8 | five[p & 31];
                else if (fmt == 1) c = 0xFF000000u | (uint32_t)five[p >> 11] << 16 | (uint32_t)((p >> 5 & 63) * 255 / 63) << 8 | five[p & 31];
                else c = (p >> 12) * 0x11000000u | (p >> 8 & 15) * 0x110000u | (p >> 4 & 15) * 0x1100u | (p & 15) * 0x11u;
                if (!tex_alpha) c |= 0xFF000000u;
                px[i] = c;
            }
        }
        e->used = 1; e->addr = tex_addr; e->serial = serial; e->pal = ph; e->key = (uint32_t)(fmt * 3 + tex_alpha);
        e->tx = texels; e->arena = arena; e->t.w = w; e->t.h = h; e->t.texels = px; e->t.gpu_off = off; e->t.gen = arena_gen[arena];
        e->t.fmt16 = 0; e->t.force_alpha = 0;
        st->tex_new++;
        { double dt = nowms() - tt; acc_tex += dt; acc_pxn[fmt & 7] += (double)n; acc_pxt[fmt & 7] += dt; }
    }
found:
    if (ntexlist == maxtexlist) {
        maxtexlist = maxtexlist ? maxtexlist * 2 : 256;
        texlist = realloc(texlist, (size_t)maxtexlist * sizeof *texlist);
    }
    texlist[ntexlist] = e->t;
    return ntexlist++;
}

/* ---- vertices ---- */
static void grow_v(RDX_FRAME* f, uint32_t n) {
    if (f->nverts + n > f->maxverts) {
        f->maxverts = f->maxverts ? f->maxverts * 2 : 65536;
        while (f->nverts + n > f->maxverts) f->maxverts *= 2;
        f->verts = realloc(f->verts, (size_t)f->maxverts * sizeof *f->verts);
    }
}
static void col_unused(uint32_t argb, float* r, float* g, float* b, float* a) {
    *a = (float)(argb >> 24) * (1.0f / 255.0f); *r = (float)(argb >> 16 & 255) * (1.0f / 255.0f);
    *g = (float)(argb >> 8 & 255) * (1.0f / 255.0f); *b = (float)(argb & 255) * (1.0f / 255.0f);
}

static uint32_t zbits(float z) { uint32_t u; memcpy(&u, &z, 4); return u; }
static float zlo_, zhi_;
/* 1/w to depth in [-1, 1] by the float's bits: keeps the order, with every exponent its share of the buffer */
static float depth_of(float z) {
    double lo = zbits(zlo_), hi = zbits(zhi_), b = zbits(z);
    double n = hi > lo ? (b - lo) / (hi - lo) : 0.5;
    if (n < 0) n = 0; if (n > 1) n = 1;
    return (float)(n * 2.0 - 1.0);
}

static float fog_table[128], fog_density, fog_r, fog_g, fog_b;
static int fog_on;
int rdx_nofog;
static float fog_value(float z) {
    float q = fog_density * z, mm, pos;
    uint32_t bits;
    int e, i;
    if (!(q >= 1.0f)) q = 1.0f; else if (q > 255.9999f) q = 255.9999f;
    memcpy(&bits, &q, 4);
    e = (int)(bits >> 23) - 126;
    bits = (bits & 0x007FFFFFu) | 0x3F000000u;
    memcpy(&mm, &bits, 4);
    pos = (mm * 2.0f - 1.0f) * 16.0f + (float)((e - 1) * 16);
    i = (int)pos;
    if (i < 0) return fog_table[0];
    if (i >= 127) return fog_table[127];
    return fog_table[i] + (fog_table[i + 1] - fog_table[i]) * (pos - (float)i);
}

static void put_corner(RDX_VERT* o, const V* v, uint32_t base, uint32_t offset, int use_alpha, int fogged) {
    float wc = 1.0f / v->z;
    float nx = v->x * (2.0f / 640.0f) - 1.0f, ny = 1.0f - v->y * (2.0f / 480.0f), nz = depth_of(v->z);
    uint32_t bc = use_alpha ? base : base | 0xFF000000u;
    o->x = nx * wc; o->y = ny * wc; o->z = nz * wc; o->w = wc;
    o->u = v->u; o->v = v->v;
    o->a = (uint8_t)(bc >> 24); o->r = (uint8_t)(bc >> 16); o->g = (uint8_t)(bc >> 8); o->b = (uint8_t)bc;
    o->oa = 0; o->or_ = (uint8_t)(offset >> 16); o->og = (uint8_t)(offset >> 8); o->ob = (uint8_t)offset;
    o->ff = (RDX_FOG && fogged) ? fog_value(v->z) : 0.0f;
}


/* ---- one triangle: the corners' clip-space vertices, or why it is dropped (1: culled, 2: no usable 1/w) ---- */
static int sc_tri(const uint8_t* m, uint32_t ta_v, int s_cull, int s_flat, int s_off, int s_use_alpha, int fogged, RDX_VERT* o, int* flatz) {
    V v[3];
    double area, mag;
    int k;
    read_vtx(m, ta_v, &v[0]); read_vtx(m, ta_v + 28, &v[1]); read_vtx(m, ta_v + 56, &v[2]);
    /* dropped as rd_soft drops it: no area, or culled by its state */
    area = ((double)v[1].x - v[0].x) * ((double)v[2].y - v[0].y) - ((double)v[1].y - v[0].y) * ((double)v[2].x - v[0].x);
    mag = fabs(area);
    if (s_cull != 0 ? !(mag >= 0.02) : !(mag > 0.0)) return 1;
    if ((s_cull == 2 && area < 0.0) || (s_cull == 3 && area > 0.0)) return 1;
    if (!(v[0].z > 1e-30f) || !(v[1].z > 1e-30f) || !(v[2].z > 1e-30f)) return 2;
    *flatz = v[0].z == v[1].z && v[1].z == v[2].z;
    {
        uint32_t flat_base = v[2].base, flat_off = v[2].offset;
        for (k = 0; k < 3; k++)
            put_corner(&o[k], &v[k], s_flat ? flat_base : v[k].base, s_off ? (s_flat ? flat_off : v[k].offset) : 0, s_use_alpha, fogged);
    }
    return 0;
}

#ifdef RDX_VMX
static __vector unsigned int vLO, vHI;
static __vector float vINV;
/* 16 bytes at p, any alignment, each word byte-swapped: the wasm memory's little-endian floats straight into a vector
   register, with no trip through the integer registers and the store-to-load stall it costs */
static inline __vector float vld_le(const uint8_t* p) {
    const __vector unsigned char swapw = { 3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12 };
    __vector unsigned char a = vec_ld(0, p), b = vec_ld(15, p), sh = vec_lvsl(0, p);
    return (__vector float)vec_perm(a, b, vec_perm(sh, sh, swapw));
}
static inline __vector float vrecip(__vector float z) {
    const __vector float one = { 1.0f, 1.0f, 1.0f, 1.0f };
    __vector float r = vec_re(z), e = vec_nmsub(z, r, one);
    r = vec_madd(r, e, r);
    e = vec_nmsub(z, r, one);
    return vec_madd(r, e, r);
}
static inline void vcorner(const uint8_t* m, uint32_t a, __vector float Ak, __vector float Zk, RDX_VERT* o, uint32_t base, uint32_t offset, int use_alpha) {
    const __vector float sc = { 2.0f / 640.0f, -2.0f / 480.0f, 0.0f, 0.0f }, ofs = { -1.0f, 1.0f, 0.0f, 0.0f };
    const __vector float zero = { 0.0f, 0.0f, 0.0f, 0.0f }, one = { 1.0f, 1.0f, 1.0f, 1.0f }, neg1 = { -1.0f, -1.0f, -1.0f, -1.0f };
    const __vector unsigned int m2 = { 0, 0, ~0u, 0 }, m3 = { 0, 0, 0, ~0u };
    __vector float wc = vrecip(Zk), T, B, R, nz;
    __vector unsigned int c = vec_min(vec_max((__vector unsigned int)Zk, vLO), vHI);
    float* p = (float*)o;
    uint32_t bc = use_alpha ? base : base | 0xFF000000u;
    nz = vec_madd(vec_ctf(vec_sub(c, vLO), 0), vINV, neg1);
    T = vec_madd(Ak, sc, ofs);                      /* (x, y) to [-1, 1]; z and u cleared */
    T = vec_sel(vec_sel(T, nz, m2), one, m3);       /* (nx, ny, nz, 1) */
    R = vec_madd(T, wc, zero);                      /* times 1/w: (x, y, z, w) */
    B = vld_le(m + a + 16);                         /* (v, base, offset, next x) */
    vec_ste(vec_splat(R, 0), 0, p); vec_ste(vec_splat(R, 1), 4, p); vec_ste(vec_splat(R, 2), 8, p); vec_ste(vec_splat(R, 3), 12, p);
    vec_ste(vec_splat(Ak, 3), 16, p); vec_ste(vec_splat(B, 0), 20, p);
    *(uint32_t*)((uint8_t*)o + 24) = bc << 8 | bc >> 24;            /* r, g, b, a as bytes */
    *(uint32_t*)((uint8_t*)o + 28) = offset << 8;                   /* or, og, ob, 0 */
    o->ff = 0.0f;
}
static int vmx_tri(const uint8_t* m, uint32_t va, int s_cull, int s_flat, int s_off, int s_use_alpha, RDX_VERT* o, int* flatz) {
    const __vector float zero = { 0.0f, 0.0f, 0.0f, 0.0f }, t002 = { 0.02f, 0.02f, 0.02f, 0.02f }, tiny = { 1e-30f, 1e-30f, 1e-30f, 1e-30f };
    const __vector unsigned char swapxy = { 4, 5, 6, 7, 0, 1, 2, 3, 8, 9, 10, 11, 12, 13, 14, 15 };
    __vector float A0 = vld_le(m + va), A1 = vld_le(m + va + 28), A2 = vld_le(m + va + 56);     /* x y z u */
    __vector float D1 = vec_sub(A1, A0), D2 = vec_sub(A2, A0);
    __vector float P = vec_madd(D1, vec_perm(D2, D2, swapxy), zero);                             /* d1x*d2y, d1y*d2x */
    __vector float area = vec_splat(vec_sub(P, vec_sld(P, P, 4)), 0), mag = vec_abs(area);
    __vector float Z0, Z1, Z2;
    uint32_t b0, b1, b2, o0, o1, o2;
    if (s_cull != 0 ? !vec_all_ge(mag, t002) : !vec_all_gt(mag, zero)) return 1;
    if ((s_cull == 2 && vec_all_lt(area, zero)) || (s_cull == 3 && vec_all_gt(area, zero))) return 1;
    Z0 = vec_splat(A0, 2); Z1 = vec_splat(A1, 2); Z2 = vec_splat(A2, 2);
    if (!(vec_all_gt(Z0, tiny) && vec_all_gt(Z1, tiny) && vec_all_gt(Z2, tiny))) return 2;
    *flatz = vec_all_eq(Z0, Z1) && vec_all_eq(Z1, Z2);
    b0 = rd32(m, va + 20); b1 = rd32(m, va + 48); b2 = rd32(m, va + 76);
    o0 = rd32(m, va + 24); o1 = rd32(m, va + 52); o2 = rd32(m, va + 80);
    if (s_flat) { b0 = b1 = b2; o0 = o1 = o2; }
    if (!s_off) o0 = o1 = o2 = 0;
    vcorner(m, va, A0, Z0, &o[0], b0, o0, s_use_alpha);
    vcorner(m, va + 28, A1, Z1, &o[1], b1, o1, s_use_alpha);
    vcorner(m, va + 56, A2, Z2, &o[2], b2, o2, s_use_alpha);
    return 0;
}
static void vmx_compare(const uint8_t* m, uint32_t va, int s_cull, int s_flat, int s_off, int s_use_alpha, int rc, const RDX_VERT* o) {
    RDX_VERT r[3];
    int fz, rr, k;
    chk_n++;
    rr = sc_tri(m, va, s_cull, s_flat, s_off, s_use_alpha, 0, r, &fz);
    if (rr != rc) { chk_dec++; return; }
    if (rc) return;
    for (k = 0; k < 3; k++) {
        float w = fabsf(r[k].w), e;
        const float *a = &o[k].x, *b = &r[k].x;
        if (!(w > 0.0f)) continue;
        e = fmaxf(fmaxf(fabsf(a[0] - b[0]), fabsf(a[1] - b[1])), fabsf(a[2] - b[2])) / w;
        if (e > chk_err_ndc) chk_err_ndc = e;
        e = fabsf(a[3] - b[3]) / w; if (e > chk_err_w) chk_err_w = e;
        e = fmaxf(fabsf(a[4] - b[4]), fabsf(a[5] - b[5])); if (e > chk_err_uv) chk_err_uv = e;
        if (memcmp(&o[k].r, &r[k].r, 8) != 0) chk_vtx++;
    }
}
#endif

typedef struct { float key; uint32_t idx; } SK;
static int cmp_sk(const void* a, const void* b) {
    const SK *x = a, *y = b;
    if (x->key < y->key) return -1;
    if (x->key > y->key) return 1;
    return x->idx < y->idx ? -1 : x->idx > y->idx;
}
static SK* sorted;
static uint32_t maxsorted;


/* a new batch for the state at sa in list: the pipeline's settings and its texture */
static RDX_BATCH* make_batch(RDX_FRAME* f, const uint8_t* m, uint32_t sa, int list, int arena, RDX_STATS* st) {
    uint8_t s_depth = m[sa + 1], s_zwrite = m[sa + 2], s_src = m[sa + 3], s_dst = m[sa + 4], s_shading = m[sa + 5], s_tex_alpha = m[sa + 7],
            s_bil = m[sa + 8], s_off = m[sa + 9], s_fog = m[sa + 11], s_uv = m[sa + 12], s_origin = m[sa + 15];
    uint32_t ta2 = rd32(m, sa + lay[L_S_TEX]);
    RDX_BATCH* b;
    if (f->nbatches == f->maxbatches) {
        f->maxbatches = f->maxbatches ? f->maxbatches * 2 : 2048;
        f->batches = realloc(f->batches, (size_t)f->maxbatches * sizeof *f->batches);
    }
    b = &f->batches[f->nbatches++];
    memset(b, 0, sizeof *b);
    b->first = f->nverts; b->list = (uint8_t)list; b->shading = s_shading; b->tex_alpha = s_tex_alpha;
    b->depth_func = s_depth; b->zwrite = list == 0 ? s_zwrite : (list == 1 ? 1 : 0);
    b->src = s_src; b->dst = s_dst;
    b->blend = list != 0 && !(s_src == 1 && s_dst == 0);
    b->bilinear = s_bil;
    b->wrap_u = s_uv & 2 ? 2 : s_uv & 8 ? 1 : 0;
    b->wrap_v = s_uv & 1 ? 2 : s_uv & 4 ? 1 : 0;
    b->punch = list == 1; b->fog = s_fog; b->offset = s_off; b->origin = s_origin;
    b->tex = -1;
    if (ta2) {
        int fmt = (int)rd32(m, ta2 + lay[L_T_FORMAT]);
        st->fmt_count[fmt & 7]++;
        b->tex = texture(m, ta2, (int)rd16(m, sa + lay[L_S_PALETTE]), s_tex_alpha, arena, st);
        b->has_tex = b->tex >= 0;
    }
    return b;
}

void rdx_build(const uint8_t* m, RDX_FRAME* f, int arena) {
    uint32_t frame = rd32(m, lay[L_RD_FRAME_PTR]);
    uint32_t nstates = rd32(m, frame + lay[L_F_NSTATES]);
    uint32_t list, i;
    int k;
    RDX_STATS* st = &f->st;
    float zl = 1.0f, zh = 2.0f;
    uint32_t glist_n[3] = { 0, 0, 0 }, glist[3][RDX_MAX_GROUPS], gat[RDX_MAX_GROUPS], gsa[RDX_MAX_GROUPS], gi;
    float gzl = 3.0e38f, gzh = 0.0f;
    uint32_t last_state[3] = { ~0u, ~0u, ~0u };
    double t0 = nowms(), t1, t2, tsort = 0;
    if (!five[31]) for (k = 0; k < 32; k++) five[k] = (uint8_t)(k * 255 / 31);
    /* textures stay in the arena from frame to frame; it is emptied only when it filled up (the host waits for the GPU) */
    (void)arena;
    /* a texture that finds the arena full is not drawn that frame (a blank sprite), and the arena can't be emptied in the
       middle of a frame, the GPU not having drawn it yet: so it is emptied here, with room to spare, before it fills */
    if (host.room && host.room(0) < (12u << 20)) need_reset = 1;
    if (need_reset) { need_reset = 0; arena_gen[0]++; host.flush(0); }
    f->nverts = 0; f->nbatches = 0; ntexlist = 0;
    st->frames++;
    st->tris_out = 0; st->dropped_cull = st->dropped_z = 0; st->tex_new = st->tex_hit = st->tex_fail = 0;
    st->states_fog = st->tris_fog = st->tris_offset = st->tris_flat = 0; st->flat_layers = 0;
    memset(st->fmt_count, 0, sizeof st->fmt_count);

    {
        float mx = 0;
        for (k = 0; k < 128; k++) { float t = rdf(m, lay[L_FOG] + (uint32_t)k * 4); if (t > mx) mx = t; }
        for (k = 0; k < 128; k++) fog_table[k] = rdf(m, lay[L_FOG] + (uint32_t)k * 4);
        fog_density = rdf(m, lay[L_FOG] + 516);
        { uint32_t c = rd32(m, lay[L_FOG] + 512); fog_r = (float)(c >> 16 & 255) / 255.0f; fog_g = (float)(c >> 8 & 255) / 255.0f; fog_b = (float)(c & 255) / 255.0f; }
        fog_on = mx != 0.0f && !rdx_nofog;
        st->fog_tmax = mx; st->fog_color = rd32(m, lay[L_FOG] + 512); st->fog_density = rdf(m, lay[L_FOG] + 516);
    }
    /* the models the RSX turns and lights (rd_gpu_tl): where each is drawn among its list's triangles, and its 1/w range */
    f->ngroups = 0;
    if (lay[L_F_NGROUPS]) {
        uint32_t ng = rd32(m, frame + lay[L_F_NGROUPS]), np = rd32(m, frame + lay[L_F_NPUTS]);
        for (gi = 0; gi < ng && f->ngroups < RDX_MAX_GROUPS; gi++) {
            uint32_t ga = frame + lay[L_F_GROUPS] + gi * lay[L_GRP_SIZE];
            uint32_t put = rd16(m, ga + lay[L_G_PUT]), state = rd16(m, ga + lay[L_G_STATE]), sa, pa;
            int list;
            RDX_GROUP* g;
            float wlo, whi, fa, fr, fg, fb;
            if (put >= np || state >= nstates) continue;
            sa = frame + lay[L_F_STATES] + state * lay[L_STATE_SIZE];
            list = m[sa];
            if (list > 2) continue;
            g = &f->groups[f->ngroups];
            g->mesh = (int)rd32(m, ga + lay[L_G_MESH]); g->kind = (int)rd32(m, ga + lay[L_G_KIND]);
            fa = rdf(m, ga + lay[L_G_FACE]); fr = rdf(m, ga + lay[L_G_FACE] + 4); fg = rdf(m, ga + lay[L_G_FACE] + 8); fb = rdf(m, ga + lay[L_G_FACE] + 12);
            g->face[0] = fr; g->face[1] = fg; g->face[2] = fb; g->face[3] = fa;
            for (k = 0; k < 3; k++) g->l[k] = rdf(m, ga + lay[L_G_L] + (uint32_t)k * 4);
            g->ambient = rdf(m, ga + lay[L_G_AMBIENT]);
            pa = frame + lay[L_F_PUTS] + put * lay[L_PUT_SIZE];
            for (k = 0; k < 16; k++) g->m[k] = rdf(m, pa + (uint32_t)k * 4);
            wlo = rdf(m, ga + lay[L_G_WLO]); whi = rdf(m, ga + lay[L_G_WHI]);
            if (wlo > 0.0f && whi >= wlo && whi < 1e30f) {
                float z0 = 1.0f / whi, z1 = 1.0f / wlo;
                if (z0 > 1e-30f && z0 < gzl) gzl = z0;
                if (z1 < 1e30f && z1 > gzh) gzh = z1;
            }
            gat[f->ngroups] = rd32(m, ga + lay[L_G_AT]); gsa[f->ngroups] = sa;
            glist[list][glist_n[list]++] = f->ngroups;
            f->ngroups++;
        }
    }
    /* the frame's 1/w range, from every corner with a usable one. A positive float's bits keep its order, so it is all
       integer compares: no float register, no trip through memory */
    {
        uint32_t zlb = 0x7F800000u, zhb = 0, minb, maxb;
        float one_e30 = 1e30f, tiny = 1e-30f;
        memcpy(&maxb, &one_e30, 4); memcpy(&minb, &tiny, 4);
        for (list = 0; list < 3; list++) {
            uint32_t n = rd32(m, frame + lay[L_F_NTRIS] + list * 4), tp = rd32(m, frame + lay[L_F_TRIS] + list * 4);
            st->tris_in[list] = n;
            for (i = 0; i < n; i++) {
                uint32_t t = tp + i * lay[L_TRI_SIZE] + lay[L_TRI_V];
                for (k = 0; k < 3; k++) {
                    uint32_t b = rd32(m, t + (uint32_t)k * 28 + 8);
                    if (b > minb && b < maxb) { if (b < zlb) zlb = b; if (b > zhb) zhb = b; }
                }
            }
        }
        {
            uint32_t bg = frame + lay[L_F_BG];
            for (k = 0; k < 3; k++) {
                uint32_t b = rd32(m, bg + (uint32_t)k * 28 + 8);
                if (b > minb && b < maxb) { if (b < zlb) zlb = b; if (b > zhb) zhb = b; }
            }
        }
        if (gzh > 0.0f) {
            uint32_t b0, b1;
            memcpy(&b0, &gzl, 4); memcpy(&b1, &gzh, 4);
            if (b0 < zlb) zlb = b0;
            if (b1 > zhb) zhb = b1;
        }
        if (zhb == 0) { zl = 1.0f; zh = 2.0f; } else { memcpy(&zl, &zlb, 4); memcpy(&zh, &zhb, 4); }
    }
    /* a margin: the lowest and highest values keep a level to themselves */
    zlo_ = zl * 0.5f; zhi_ = zh * 2.0f;
    st->zlo = zl; st->zhi = zh;
    {
        uint32_t lob = zbits(zlo_), hib = zbits(zhi_);
        double l0 = (double)lob / 8388608.0 - 127.0, r = (double)(hib > lob ? hib - lob : 1u) / 8388608.0, a = 2.0 / r;
        f->depth_a = (float)a;
        f->depth_c = (float)(-(1.0 + l0) * a - 1.0);
    }
#ifdef RDX_VMX
    {
        uint32_t lob = zbits(zlo_), hib = zbits(zhi_);
        float inv = hib > lob ? 2.0f / (float)(hib - lob) : 0.0f;
        uint32_t lv[4] __attribute__((aligned(16))) = { lob, lob, lob, lob }, hv[4] __attribute__((aligned(16))) = { hib, hib, hib, hib };
        float iv[4] __attribute__((aligned(16))) = { inv, inv, inv, inv };
        vLO = vec_ld(0, lv); vHI = vec_ld(0, hv); vINV = vec_ld(0, iv);
    }
#endif

    t1 = nowms();
    /* background: three corners; flat when they agree */
    {
        uint32_t bg = frame + lay[L_F_BG];
        V a, b, c;
        double area;
        read_vtx(m, bg, &a); read_vtx(m, bg + 28, &b); read_vtx(m, bg + 56, &c);
        area = ((double)b.x - a.x) * ((double)c.y - a.y) - ((double)b.y - a.y) * ((double)c.x - a.x);
        f->bg_color = a.base;
        f->bg_plane = !((a.base == b.base && a.base == c.base && a.z == b.z && a.z == c.z) || area == 0.0 || !(area == area));
        if (f->bg_plane) {
            /* the plane's colour and 1/w at the screen's corners, from its three points */
            static const float cx[4] = { 0, 640, 640, 0 }, cy[4] = { 0, 0, 480, 480 };
            static const int ord[6] = { 0, 1, 2, 0, 2, 3 };
            RDX_VERT q[4];
            for (k = 0; k < 4; k++) {
                double px = cx[k], py = cy[k];
                double w0 = (((double)c.x - b.x) * (py - b.y) - ((double)c.y - b.y) * (px - b.x)) / area;
                double w1 = (((double)a.x - c.x) * (py - c.y) - ((double)a.y - c.y) * (px - c.x)) / area;
                double w2 = 1 - w0 - w1;
                uint32_t out = 0;
                int sh;
                V v;
                for (sh = 24; sh >= 0; sh -= 8) {
                    double val = w0 * (a.base >> sh & 255) + w1 * (b.base >> sh & 255) + w2 * (c.base >> sh & 255) + 0.5;
                    out |= (uint32_t)(val < 0 ? 0 : val > 255 ? 255 : (int)val) << sh;
                }
                memset(&v, 0, sizeof v);
                v.x = (float)px; v.y = (float)py;
                v.z = (float)(w0 * a.z + w1 * b.z + w2 * c.z);
                if (!(v.z > 1e-30f)) v.z = zh;
                put_corner(&q[k], &v, out | 0xFF000000u, 0, 1, 0);
            }
            for (k = 0; k < 6; k++) f->bgv[k] = q[ord[k]];
        }
    }

    for (list = 0; list < 3; list++) {
        uint32_t n = rd32(m, frame + lay[L_F_NTRIS] + list * 4), tp = rd32(m, frame + lay[L_F_TRIS] + list * 4);
        RDX_BATCH* cur = NULL;
        uint32_t cur_state = ~0u;
        if (list == 2) {
            /* the PowerVR2 sorts a pixel's translucent fragments far to near, those at one depth in the order sent:
               here by triangle, on the mean 1/w, the order sent breaking ties */
            if (n > maxsorted) { maxsorted = n + 1024; sorted = realloc(sorted, maxsorted * sizeof *sorted); }
            for (i = 0; i < n; i++) {
                uint32_t t = tp + i * lay[L_TRI_SIZE] + lay[L_TRI_V];
                sorted[i].key = (rdf(m, t + 8) + rdf(m, t + 36) + rdf(m, t + 64)) * (1.0f / 3.0f);
                sorted[i].idx = i;
            }
            { double ts = nowms(); qsort(sorted, n, sizeof *sorted, cmp_sk); tsort += nowms() - ts; }
        }
        uint32_t gp = 0;
        for (i = 0; ; i++) {
            uint32_t ta, state, sa;
            /* the models drawn at this place among the list's triangles */
            while (gp < glist_n[list] && gat[glist[list][gp]] <= i) {
                uint32_t gk = glist[list][gp++];
                RDX_BATCH* gb = make_batch(f, m, gsa[gk], list, arena, st);
                gb->is_group = 1; gb->first = gk;
                cur = NULL; cur_state = ~0u; last_state[list] = ~0u;
            }
            if (i >= n) break;
            ta = tp + (list == 2 ? sorted[i].idx : i) * lay[L_TRI_SIZE];
            RDX_VERT* o;
            int rc, flatz = 0;
            uint8_t s_list, s_depth, s_zwrite, s_src, s_dst, s_shading, s_use_alpha, s_tex_alpha, s_bil, s_off, s_flat, s_fog,
                s_uv, s_cull, s_origin;
            state = rd16(m, ta);
            if (state >= nstates) { st->dropped_pool++; continue; }
            sa = frame + lay[L_F_STATES] + state * lay[L_STATE_SIZE];
            s_list = m[sa]; s_depth = m[sa + 1]; s_zwrite = m[sa + 2]; s_src = m[sa + 3]; s_dst = m[sa + 4];
            s_shading = m[sa + 5]; s_use_alpha = m[sa + 6]; s_tex_alpha = m[sa + 7]; s_bil = m[sa + 8]; s_off = m[sa + 9];
            s_flat = m[sa + 10]; s_fog = m[sa + 11]; s_uv = m[sa + 12]; s_cull = m[sa + 14]; s_origin = m[sa + 15];
            grow_v(f, 3);
            o = &f->verts[f->nverts];
#ifdef RDX_VMX
            if (!rdx_novmx) {
                rc = vmx_tri(m, ta + lay[L_TRI_V], s_cull, s_flat, s_off, s_use_alpha, o, &flatz);
                if (rdx_selfcheck) vmx_compare(m, ta + lay[L_TRI_V], s_cull, s_flat, s_off, s_use_alpha, rc, o);
            } else
#endif
            rc = sc_tri(m, ta + lay[L_TRI_V], s_cull, s_flat, s_off, s_use_alpha, s_fog == 0 && fog_on, o, &flatz);
            if (rc == 1) { st->dropped_cull++; continue; }
            if (rc == 2) { st->dropped_z++; continue; }
            if (s_fog != 2) { if (cur_state != state) st->states_fog++; st->tris_fog++; }
            if (s_off) st->tris_offset++;
            if (s_flat) st->tris_flat++;
            if (flatz) st->flat_layers++;
            if (cur == NULL || cur_state != state || last_state[list] != state) {
                cur = make_batch(f, m, sa, list, arena, st); cur_state = state; last_state[list] = state;
            }
            f->nverts += 3;
            cur->count += 3;
            st->tris_out++;
        }
    }
    t2 = nowms();
    acc_pre += t1 - t0; acc_sort += tsort; acc_tri += t2 - t1 - tsort; acc_all += t2 - t0; acc_n++;
    f->tex = texlist; f->ntex = ntexlist;
    f->st.batches = f->nbatches; f->st.verts = f->nverts;
}

const char* rdx_summary(const RDX_FRAME* f, char* buf, int n) {
    const RDX_STATS* s = &f->st;
    snprintf(buf, (size_t)n, "rdx: f=%u in=%u/%u/%u out=%u cull=%u z=%u batches=%u tex new=%u hit=%u fail=%u fog=%u off=%u flat=%u z=[%g,%g] fogtab=%g dens=%g col=%08x fmt=%u,%u,%u,%u,%u,%u,%u",
             s->frames, s->tris_in[0], s->tris_in[1], s->tris_in[2], s->tris_out, s->dropped_cull, s->dropped_z, s->batches,
             s->tex_new, s->tex_hit, s->tex_fail, s->tris_fog, s->tris_offset, s->tris_flat, (double)s->zlo, (double)s->zhi,
             (double)s->fog_tmax, (double)s->fog_density, s->fog_color,
             s->fmt_count[0], s->fmt_count[1], s->fmt_count[2], s->fmt_count[3], s->fmt_count[4], s->fmt_count[5], s->fmt_count[6]);
    {
        size_t l = strlen(buf);
        if (chk_n && l + 8 < (size_t)n) {
            snprintf(buf + l, n - l, " | vmx check: %u tris, %u decisions differ, %u colour mismatches, max err ndc %.2e w %.2e uv %.2e", chk_n, chk_dec, chk_vtx,
                     (double)chk_err_ndc, (double)chk_err_w, (double)chk_err_uv);
            l = strlen(buf);
        }
        if (acc_n && l + 8 < (size_t)n) {
            snprintf(buf + l, n - l, " | build ms: total %.2f = pre %.2f + sort %.2f + tex %.2f (decode) + tri %.2f (sin tex)", acc_all / acc_n, acc_pre / acc_n,
                     acc_sort / acc_n, acc_tex / acc_n, (acc_tri - acc_tex) / acc_n);
            l = strlen(buf);
            { int q; for (q = 0; q < 8; q++) if (acc_pxn[q] > 0 && l + 64 < (size_t)n) { snprintf(buf + l, n - l, " fmt%d:%.0fKpx/f %.2fms", q, acc_pxn[q] / acc_n / 1000.0, acc_pxt[q] / acc_n); l = strlen(buf); acc_pxn[q] = acc_pxt[q] = 0; } }
            acc_pre = acc_sort = acc_tex = acc_tri = acc_all = 0; acc_n = 0;
        }
    }
    return buf;
}
