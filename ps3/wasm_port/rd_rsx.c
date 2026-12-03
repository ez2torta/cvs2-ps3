/*
 * rd_rsx.c  The RSX back end's GPU half: draws what rdx.c made (batches of vertices with a pipeline state each) into a
 * 640x480 surface, then shows it on the display letterboxed. PPU only.
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <malloc.h>
#include <rsx/rsx.h>
#include "rdx.h"
#include <unistd.h>
#include "rd_rsx.h"

#include "rx_vp.h"
#include "rx_vp_tl.h"
#include "rx_fp_flat.h"
#include "rx_fp_dec.h"
#include "rx_fp_mod.h"
#include "rx_fp_moda.h"
#include "rx_fp_deca.h"
#include "rx_fp_dbga.h"
#include "rx_fp_dbgb.h"
#include "rx_fp_dbgc.h"
#include "rx_fp_dbgd.h"
#include "rx_fp_dbge.h"

enum { P_FLAT, P_DEC, P_MOD, P_MODA, P_DECA, P_DA, P_DB, P_DC, P_DD, P_DE, NP };
static int rt_s = 1;                 /* the surface the game draws on is rt_s times 640x480 (1 or 2): the geometry is in 640x480 units, so it only gets sharper */
#define RT_W (640 * rt_s)
#define RT_H (480 * rt_s)
#define RT_PITCH (RT_W * 4)
#define MAX_VERTS 140000u
#define ARENA_BYTES (40u << 20)

static gcmContextData* ctx;
static uint32_t dw, dh, dpitch, ddoff;
static uint32_t* rt; static uint32_t rtoff;
static float disp_aspect = 16.0f / 9.0f; static int disp_stretch;
static uint32_t* box_tex; static uint32_t box_off; static int box_on;   /* the hitbox layer: a 640x480 ARGB picture over the whole game picture */
static uint32_t* ovl_tex; static uint32_t ovl_off, ovl_w, ovl_h; static int ovl_on, ovl_y0, ovl_y1;   /* a strip of text over the game picture (the training readout): rows ovl_y0..ovl_y1 of the 480 */
static uint32_t* frame_tex; static uint32_t frame_off; static int frame_on;   /* the side frame: a picture the size of the display, drawn under the game's 4:3 picture */

static uint32_t* zb; static uint32_t zoff;
static uint32_t* ddepth;
static rsxVertexProgram* vpo = (rsxVertexProgram*)rx_vp_vpo;
static void* vp_ucode;
static rsxVertexProgram* vpo_tl = (rsxVertexProgram*)rx_vp_tl_vpo;     /* the one that turns and lights a model */
static void* vptl_ucode;
static rsxFragmentProgram* fpo[NP];
static uint32_t fp_off[NP];
static RDX_VERT* vbuf[2]; static uint32_t voff[2];
static struct { uint8_t* base; uint32_t off, pos, size; } arena[2];
static int par;
uint32_t rdg_dbg;
static uint32_t dropped_verts, flushes, texfull;
static uint32_t drawn_batches, drawn_verts;

static void* alloc_rsx(uint32_t align, uint32_t size, uint32_t* off) {
    void* p = rsxMemalign(align, size);
    if (!p || rsxAddressToOffset(p, off) != 0) return NULL;
    return p;
}
static int load_fp(int v, const unsigned char* blob) {
    void* uc; uint32_t sz;
    fpo[v] = (rsxFragmentProgram*)blob;
    rsxFragmentProgramGetUCode(fpo[v], &uc, &sz);
    {
        void* m = alloc_rsx(128, sz, &fp_off[v]);
        if (!m) return -1;
        memcpy(m, uc, sz);
    }
    return 0;
}

static void* tex_alloc(int a, size_t bytes, uint32_t* off) {
    uint32_t n = (uint32_t)((bytes + 127u) & ~127u);
    if (arena[a].pos + n > arena[a].size) { texfull++; return NULL; }
    *off = arena[a].off + arena[a].pos;
    {
        void* p = arena[a].base + arena[a].pos;
        arena[a].pos += n;
        return p;
    }
}
static uint32_t arena_peak;
static void tex_flush(int a) { { uint32_t n = 0; while (gcmGetFlipStatus() != 0 && n++ < 20000) usleep(200); } if (arena[a].pos > arena_peak) arena_peak = arena[a].pos; arena[a].pos = 0; flushes++; }
static double now_ms(void) { return (double)__builtin_ppc_get_timebase() / 79800.0; }
static uint32_t tex_room(int a) { return arena[a].size - arena[a].pos; }
static const RDX_HOST rhost = { tex_alloc, tex_flush, now_ms, tex_room };


/* ---- the models the RSX turns and lights (the library's rd_gpu_tl; docs/PLAN-GPU-TL.md): their meshes, kept in the RSX's
   memory in one pool, vertices (x y z u v nx ny nz, the colour's bytes r g b a) then triangles' indices (16 bits), all
   big-endian. A freed mesh's room is given back three frames later: a frame still queued may read it ---- */
#define MESH_POOL (24u << 20)
#define MAX_MESHES 4096
#define MESH_STRIDE 36
typedef struct { uint32_t voff, ioff, size; int nv, nidx, nspan; struct { uint16_t first, count; uint8_t cull, flat; } span[64]; uint8_t used; } GMESH;
static GMESH gmesh[MAX_MESHES];
static uint8_t* mpool; static uint32_t mpool_off;
static struct { uint32_t off, size; } mfree[512]; static int nmfree;
static struct { uint32_t off, size, frame; } mdead[1024]; static int nmdead;
static uint32_t gframe, mesh_made, mesh_freed, mesh_fail, mpool_free, drawn_groups, drawn_gtris;
static int mesh_hint;

static void mfree_add(uint32_t off, uint32_t size) {
    int i, j;
    for (i = 0; i < nmfree && mfree[i].off < off; i++) {}
    if (i > 0 && mfree[i - 1].off + mfree[i - 1].size == off) { mfree[i - 1].size += size; i--; }
    else if (nmfree < 512) { for (j = nmfree; j > i; j--) mfree[j] = mfree[j - 1]; mfree[i].off = off; mfree[i].size = size; nmfree++; }
    else return;
    if (i + 1 < nmfree && mfree[i].off + mfree[i].size == mfree[i + 1].off) {
        mfree[i].size += mfree[i + 1].size;
        for (j = i + 1; j + 1 < nmfree; j++) mfree[j] = mfree[j + 1];
        nmfree--;
    }
}
static int mpool_alloc(uint32_t size, uint32_t* off) {
    int i;
    for (i = 0; i < nmfree; i++) {
        if (mfree[i].size >= size) {
            *off = mfree[i].off;
            mfree[i].off += size; mfree[i].size -= size;
            if (mfree[i].size == 0) { int j; for (j = i; j + 1 < nmfree; j++) mfree[j] = mfree[j + 1]; nmfree--; }
            mpool_free -= size;
            return 1;
        }
    }
    return 0;
}
static void mesh_reap(void) {
    int i = 0;
    while (i < nmdead) {
        if (gframe >= mdead[i].frame + 3) {
            mfree_add(mdead[i].off, mdead[i].size);
            mpool_free += mdead[i].size;
            mdead[i] = mdead[--nmdead];
        } else i++;
    }
}
static uint32_t le32(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static void put_be32(uint8_t* d, uint32_t v) { d[0] = (uint8_t)(v >> 24); d[1] = (uint8_t)(v >> 16); d[2] = (uint8_t)(v >> 8); d[3] = (uint8_t)v; }

/* mem + m: the module's NL_MESH (kind, nv, ntri, nspan, v, idx, span: 32-bit words and pointers, little-endian) */
int rdg_mesh_make(const uint8_t* mem, uint32_t m) {
    const uint8_t* h = mem + m;
    int nv = (int)le32(h + 4), ntri = (int)le32(h + 8), nspan = (int)le32(h + 12), k, id = -1;
    uint32_t vp = le32(h + 16), ip = le32(h + 20), sp = le32(h + 24), vsize, isize, size, off;
    GMESH* g;
    uint8_t* d;
    if (!mpool || nv <= 0 || nv > 4096 || ntri <= 0 || ntri > 4096 || nspan <= 0 || nspan > 64) { mesh_fail++; return -1; }
    vsize = ((uint32_t)nv * MESH_STRIDE + 15u) & ~15u;
    isize = ((uint32_t)ntri * 6u + 15u) & ~15u;
    size = vsize + isize;
    mesh_reap();
    for (k = 0; k < MAX_MESHES; k++) {
        int c = (mesh_hint + k) % MAX_MESHES;
        if (!gmesh[c].used) { id = c; break; }
    }
    if (id < 0 || !mpool_alloc(size, &off)) { mesh_fail++; return -1; }
    mesh_hint = (id + 1) % MAX_MESHES;
    g = &gmesh[id];
    g->used = 1; g->nv = nv; g->nidx = ntri * 3; g->nspan = nspan; g->size = size;
    g->voff = mpool_off + off; g->ioff = g->voff + vsize;
    d = mpool + off;
    for (k = 0; k < nv; k++) {
        const uint8_t* s = mem + vp + (uint32_t)k * MESH_STRIDE;
        uint8_t* o = d + (uint32_t)k * MESH_STRIDE;
        int w;
        for (w = 0; w < 8; w++) put_be32(o + w * 4, le32(s + w * 4));
        o[32] = s[34]; o[33] = s[33]; o[34] = s[32]; o[35] = s[35];        /* ARGB in a little-endian word: B G R A in memory */
    }
    d += vsize;
    for (k = 0; k < ntri * 3; k++) { const uint8_t* s = mem + ip + (uint32_t)k * 2; d[k * 2] = s[1]; d[k * 2 + 1] = s[0]; }
    for (k = 0; k < nspan; k++) {
        const uint8_t* s = mem + sp + (uint32_t)k * 6;
        g->span[k].first = (uint16_t)(s[0] | s[1] << 8); g->span[k].count = (uint16_t)(s[2] | s[3] << 8); g->span[k].cull = s[4]; g->span[k].flat = s[5];
    }
    __sync_synchronize();
    mesh_made++;
    return id;
}
void rdg_mesh_free(int id) {
    GMESH* g;
    if (id < 0 || id >= MAX_MESHES || !gmesh[id].used) return;
    g = &gmesh[id];
    g->used = 0;
    if (nmdead < 1024) { mdead[nmdead].off = g->voff - mpool_off; mdead[nmdead].size = g->size; mdead[nmdead].frame = gframe; nmdead++; }
    mesh_freed++;
}
uint32_t rdg_mesh_room(void) { return mpool_free; }

int rdg_init(void* gcm_ctx, uint32_t w, uint32_t h, uint32_t pitch, const uint32_t* layout, void (*say)(const char*)) {
    int i;
    char b[128];
    ctx = (gcmContextData*)gcm_ctx; dw = w; dh = h; dpitch = pitch;
    { uint32_t sz; rsxVertexProgramGetUCode(vpo, &vp_ucode, &sz); rsxVertexProgramGetUCode(vpo_tl, &vptl_ucode, &sz); }
    if (load_fp(P_FLAT, rx_fp_flat_fpo) || load_fp(P_DEC, rx_fp_dec_fpo) || load_fp(P_MOD, rx_fp_mod_fpo) ||
        load_fp(P_MODA, rx_fp_moda_fpo) || load_fp(P_DECA, rx_fp_deca_fpo) ||
        load_fp(P_DA, rx_fp_dbga_fpo) || load_fp(P_DB, rx_fp_dbgb_fpo) || load_fp(P_DC, rx_fp_dbgc_fpo) || load_fp(P_DD, rx_fp_dbgd_fpo) || load_fp(P_DE, rx_fp_dbge_fpo)) { say("rdg: sin memoria para fp"); return -1; }
    rt = alloc_rsx(64, (640 * rt_s) * 4 * (480 * rt_s), &rtoff);
    zb = alloc_rsx(64, (640 * rt_s) * 4 * (480 * rt_s), &zoff);
    ddepth = alloc_rsx(64, dpitch * dh, &ddoff);
    if (!rt || !zb || !ddepth) { say("rdg: sin memoria para superficies"); return -1; }
    memset(rt, 0, RT_PITCH * RT_H);
    for (i = 0; i < 2; i++) {
        vbuf[i] = alloc_rsx(128, MAX_VERTS * sizeof(RDX_VERT), &voff[i]);
        if (!vbuf[i]) { say("rdg: sin memoria para vertices"); return -1; }
        if (i > 0) continue;            /* one texture arena that lives across frames */
        arena[i].size = ARENA_BYTES;
        while (arena[i].size >= (4u << 20) && !(arena[i].base = alloc_rsx(128, arena[i].size, &arena[i].off))) arena[i].size >>= 1;
        if (!arena[i].base) { say("rdg: sin memoria para texturas"); return -1; }
        snprintf(b, sizeof b, "rdg: arena de texturas %d: %u MB", i, arena[i].size >> 20);
        say(b);
    }
    mpool = alloc_rsx(128, MESH_POOL, &mpool_off);
    if (mpool) { mfree[0].off = 0; mfree[0].size = MESH_POOL; nmfree = 1; mpool_free = MESH_POOL; say("rdg: fondo de mallas de modelos: 24 MB"); }
    else say("rdg: sin memoria para mallas de modelos (el T&L en el RSX no funcionara)");
    rdx_init(&rhost, layout);
    say("rdg: backend RSX listo");
    return 0;
}

static void set_surface(uint32_t off, uint32_t pitch, uint32_t zo, uint32_t zpitch, int w, int h) {
    gcmSurface sf;
    f32 scale[4], offs[4];
    int i;
    memset(&sf, 0, sizeof sf);
    sf.colorFormat = GCM_SURFACE_A8R8G8B8;
    sf.colorTarget = GCM_SURFACE_TARGET_0;
    sf.colorLocation[0] = GCM_LOCATION_RSX; sf.colorOffset[0] = off; sf.colorPitch[0] = pitch;
    for (i = 1; i < 4; i++) { sf.colorLocation[i] = GCM_LOCATION_RSX; sf.colorOffset[i] = 0; sf.colorPitch[i] = 64; }
    sf.depthFormat = GCM_SURFACE_ZETA_Z24S8;
    sf.depthLocation = GCM_LOCATION_RSX; sf.depthOffset = zo; sf.depthPitch = zpitch;
    sf.type = GCM_SURFACE_TYPE_LINEAR; sf.antiAlias = GCM_SURFACE_CENTER_1;
    sf.width = (uint16_t)w; sf.height = (uint16_t)h; sf.x = 0; sf.y = 0;
    rsxSetSurface(ctx, &sf);
    scale[0] = w * 0.5f; scale[1] = h * -0.5f; scale[2] = 0.5f; scale[3] = 0.f;
    offs[0] = w * 0.5f; offs[1] = h * 0.5f; offs[2] = 0.5f; offs[3] = 0.f;
    rsxSetViewport(ctx, 0, 0, (uint16_t)w, (uint16_t)h, 0.f, 1.f, scale, offs);
    rsxSetScissor(ctx, 0, 0, (uint16_t)w, (uint16_t)h);
}

static void bind_arrays(uint32_t base) {
    rsxInvalidateVertexCache(ctx);
    rsxBindVertexArrayAttrib(ctx, GCM_VERTEX_ATTRIB_POS, 0, base, sizeof(RDX_VERT), 4, GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
    rsxBindVertexArrayAttrib(ctx, GCM_VERTEX_ATTRIB_TEX0, 0, base + 16, sizeof(RDX_VERT), 2, GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
    rsxBindVertexArrayAttrib(ctx, GCM_VERTEX_ATTRIB_TEX1, 0, base + 24, sizeof(RDX_VERT), 4, GCM_VERTEX_DATA_TYPE_U8, GCM_LOCATION_RSX);
    rsxBindVertexArrayAttrib(ctx, GCM_VERTEX_ATTRIB_TEX2, 0, base + 28, sizeof(RDX_VERT), 4, GCM_VERTEX_DATA_TYPE_U8, GCM_LOCATION_RSX);
    rsxBindVertexArrayAttrib(ctx, GCM_VERTEX_ATTRIB_TEX3, 0, base + 32, sizeof(RDX_VERT), 1, GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
}

static void load_tex(const RDX_TEX* tx, int bilinear, int wu, int wv) {
    uint32_t off = tx->gpu_off;
    int w = tx->w, h = tx->h;
    static const uint8_t gfmt[4] = { GCM_TEXTURE_FORMAT_A8R8G8B8, GCM_TEXTURE_FORMAT_A1R5G5B5, GCM_TEXTURE_FORMAT_R5G6B5, GCM_TEXTURE_FORMAT_A4R4G4B4 };
    uint32_t bpp = tx->fmt16 ? 2u : 4u;
    gcmTexture t;
    static const uint8_t wrap[3] = { GCM_TEXTURE_REPEAT, GCM_TEXTURE_MIRRORED_REPEAT, GCM_TEXTURE_CLAMP_TO_EDGE };
    memset(&t, 0, sizeof t);
    t.format = gfmt[tx->fmt16] | GCM_TEXTURE_FORMAT_LIN;
    t.mipmap = 1; t.dimension = GCM_TEXTURE_DIMS_2D; t.cubemap = GCM_FALSE;
    t.remap = tx->force_alpha ? 0x0000a9e4u : 0x0000aae4u;
    t.width = (uint16_t)w; t.height = (uint16_t)h; t.depth = 1;
    t.location = GCM_LOCATION_RSX; t.pitch = (uint32_t)w * bpp; t.offset = off;
    rsxInvalidateTextureCache(ctx, GCM_INVALIDATE_TEXTURE);
    rsxLoadTexture(ctx, 0, &t);
    rsxTextureControl(ctx, 0, GCM_TRUE, 0 << 8, 12 << 8, GCM_TEXTURE_MAX_ANISO_1);
    rsxTextureFilter(ctx, 0, 0, bilinear ? GCM_TEXTURE_LINEAR : GCM_TEXTURE_NEAREST,
                     bilinear ? GCM_TEXTURE_LINEAR : GCM_TEXTURE_NEAREST, GCM_TEXTURE_CONVOLUTION_QUINCUNX);
    rsxTextureWrapMode(ctx, 0, wrap[wu], wrap[wv], GCM_TEXTURE_CLAMP_TO_EDGE, 0, GCM_TEXTURE_ZFUNC_LESS, 0);
}

static uint16_t sfac(int f) {
    static const uint16_t t[8] = { GCM_ZERO, GCM_ONE, GCM_DST_COLOR, GCM_ONE_MINUS_DST_COLOR, GCM_SRC_ALPHA,
                                   GCM_ONE_MINUS_SRC_ALPHA, GCM_DST_ALPHA, GCM_ONE_MINUS_DST_ALPHA };
    return t[f & 7];
}
static uint16_t dfac(int f) {
    static const uint16_t t[8] = { GCM_ZERO, GCM_ONE, GCM_SRC_COLOR, GCM_ONE_MINUS_SRC_COLOR, GCM_SRC_ALPHA,
                                   GCM_ONE_MINUS_SRC_ALPHA, GCM_DST_ALPHA, GCM_ONE_MINUS_DST_ALPHA };
    return t[f & 7];
}

static void use_prog(int p) {
    rsxLoadVertexProgram(ctx, vpo, vp_ucode);
    rsxLoadFragmentProgramLocation(ctx, fpo[p], fp_off[p], GCM_LOCATION_RSX);
}

static void flat_state(void) {
    rsxSetBlendEnable(ctx, GCM_FALSE);
    rsxSetAlphaTestEnable(ctx, GCM_FALSE);
    rsxSetCullFaceEnable(ctx, GCM_FALSE);
    rsxSetColorMask(ctx, GCM_COLOR_MASK_R | GCM_COLOR_MASK_G | GCM_COLOR_MASK_B | GCM_COLOR_MASK_A);
}


static int cull_flip;
static void draw_group(const RDX_GROUP* g, float depth_a, float depth_c) {
    const GMESH* me;
    float c[9][4];
    int k;
    if (g->mesh < 0 || g->mesh >= MAX_MESHES || !gmesh[g->mesh].used) return;
    me = &gmesh[g->mesh];
    c[0][0] = g->m[0]; c[0][1] = g->m[4]; c[0][2] = g->m[8];  c[0][3] = g->m[12];
    c[1][0] = g->m[1]; c[1][1] = g->m[5]; c[1][2] = g->m[9];  c[1][3] = g->m[13];
    c[2][0] = g->m[2]; c[2][1] = g->m[6]; c[2][2] = g->m[10]; c[2][3] = g->m[14];
    c[3][0] = g->l[0]; c[3][1] = g->l[1]; c[3][2] = g->l[2];  c[3][3] = g->ambient;
    c[4][0] = g->face[0]; c[4][1] = g->face[1]; c[4][2] = g->face[2]; c[4][3] = g->face[3];
    c[5][0] = g->kind == 2 ? 1.0f : 0.0f; c[5][1] = g->kind == 1 ? 1.0f : 0.0f; c[5][2] = 0; c[5][3] = 0;
    c[6][0] = c[6][1] = c[6][2] = c[6][3] = 1.0f;
    c[7][0] = 2.0f / 640.0f; c[7][1] = 2.0f / 480.0f; c[7][2] = 0; c[7][3] = 0;
    c[8][0] = depth_a; c[8][1] = depth_c; c[8][2] = 0; c[8][3] = 0;
    rsxLoadVertexProgramParameterBlock(ctx, 0, 9, &c[0][0]);
    rsxInvalidateVertexCache(ctx);
    rsxBindVertexArrayAttrib(ctx, GCM_VERTEX_ATTRIB_POS, 0, me->voff, MESH_STRIDE, 3, GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
    rsxBindVertexArrayAttrib(ctx, GCM_VERTEX_ATTRIB_TEX0, 0, me->voff + 12, MESH_STRIDE, 2, GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
    rsxBindVertexArrayAttrib(ctx, GCM_VERTEX_ATTRIB_TEX1, 0, me->voff + 20, MESH_STRIDE, 3, GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
    rsxBindVertexArrayAttrib(ctx, GCM_VERTEX_ATTRIB_TEX2, 0, me->voff + 32, MESH_STRIDE, 4, GCM_VERTEX_DATA_TYPE_U8, GCM_LOCATION_RSX);
    for (k = 0; k < me->nspan; k++) {
        int cull = me->span[k].cull;
        if (me->span[k].count == 0) continue;
        if (cull >= 2) {
            /* 2 drops what the game's area (in pixels) says is negative, 3 positive: with the front face counter-clockwise, the back's and the front's */
            rsxSetFrontFace(ctx, GCM_FRONTFACE_CCW);
            rsxSetCullFace(ctx, (cull == 2) != (cull_flip != 0) ? GCM_CULL_BACK : GCM_CULL_FRONT);
            rsxSetCullFaceEnable(ctx, GCM_TRUE);
        } else rsxSetCullFaceEnable(ctx, GCM_FALSE);
        rsxDrawIndexArray(ctx, GCM_TYPE_TRIANGLES, me->ioff + (uint32_t)me->span[k].first * 6u, (uint32_t)me->span[k].count * 3u, GCM_INDEX_TYPE_16B, GCM_LOCATION_RSX);
        drawn_gtris += me->span[k].count;
    }
    rsxSetCullFaceEnable(ctx, GCM_FALSE);
    drawn_groups++;
}
void rdg_set_cull_flip(int v) { cull_flip = v; }

void rdg_draw(RDX_FRAME* f, uint32_t disp_off) {
    uint32_t i, total = f->nverts + 12, base = voff[par];
    RDX_VERT* vb = vbuf[par];
    int cur_tex = -2;
    if (total > MAX_VERTS) { dropped_verts += total - MAX_VERTS; }
    memcpy(vb, f->bgv, 6 * sizeof(RDX_VERT));
    {
        uint32_t n = f->nverts;
        if (n + 6 > MAX_VERTS) n = MAX_VERTS - 6;
        memcpy(vb + 6, f->verts, (size_t)n * sizeof(RDX_VERT));
    }
    set_surface(rtoff, RT_PITCH, zoff, RT_PITCH, RT_W, RT_H);
    flat_state();
    rsxSetClearColor(ctx, f->bg_color | 0xFF000000u);
    rsxSetClearDepthStencil(ctx, 0);
    rsxClearSurface(ctx, GCM_CLEAR_R | GCM_CLEAR_G | GCM_CLEAR_B | GCM_CLEAR_A | GCM_CLEAR_Z | GCM_CLEAR_S);
    bind_arrays(base);
    rsxSetDepthTestEnable(ctx, GCM_TRUE);
    if (f->bg_plane) {
        use_prog(P_FLAT);
        rsxSetDepthFunc(ctx, GCM_ALWAYS);
        rsxSetDepthWriteEnable(ctx, GCM_TRUE);
        rsxDrawVertexArray(ctx, GCM_TYPE_TRIANGLES, 0, 6);
    }
    for (i = 0; i < f->nbatches; i++) {
        const RDX_BATCH* b = &f->batches[i];
        int p, first = (int)b->first + 6;
        uint32_t cnt = b->count;
        if (!b->is_group && (uint32_t)first + cnt > MAX_VERTS) break;
        if (b->has_tex && !(rdg_dbg & 8)) {
            static const int8_t prog_of[4] = { P_DEC, P_MOD, P_DECA, P_MODA };   /* RD_DECAL, MODULATE, DECAL_ALPHA, MODULATE_ALPHA */
            p = prog_of[b->shading & 3];
        } else p = P_FLAT;
        if (rdg_dbg & 0x1F0) p = (rdg_dbg & 16) ? P_DA : (rdg_dbg & 32) ? P_DB : (rdg_dbg & 64) ? P_DC : (rdg_dbg & 128) ? P_DD : P_DE;
        use_prog(p);
        if (b->is_group) rsxLoadVertexProgram(ctx, vpo_tl, vptl_ucode);
        if (b->has_tex && (!(rdg_dbg & 8) || (rdg_dbg & 16) || (rdg_dbg & 256))) {
            const RDX_TEX* t = &f->tex[b->tex];
            load_tex(t, b->bilinear, b->wrap_u, b->wrap_v);
            cur_tex = b->tex;
        }
        if (rdg_dbg & 2) rsxSetDepthFunc(ctx, GCM_ALWAYS);
        else if (b->list == 0) rsxSetDepthFunc(ctx, GCM_NEVER + b->depth_func);
        else rsxSetDepthFunc(ctx, GCM_GEQUAL);
        rsxSetDepthWriteEnable(ctx, b->zwrite ? GCM_TRUE : GCM_FALSE);
        if (b->blend && !(rdg_dbg & 4)) {
            rsxSetBlendEnable(ctx, GCM_TRUE);
            rsxSetBlendFunc(ctx, sfac(b->src), dfac(b->dst), sfac(b->src), dfac(b->dst));
            rsxSetBlendEquation(ctx, GCM_FUNC_ADD, GCM_FUNC_ADD);
        } else rsxSetBlendEnable(ctx, GCM_FALSE);
        if (b->punch) { rsxSetAlphaTestEnable(ctx, GCM_TRUE); rsxSetAlphaFunc(ctx, GCM_GEQUAL, 128); }
        else rsxSetAlphaTestEnable(ctx, GCM_FALSE);
        if (b->is_group) {
            draw_group(&f->groups[b->first], f->depth_a, f->depth_c);
            bind_arrays(base);          /* the triangles of the CPU again */
            drawn_batches++;
            continue;
        }
        rsxDrawVertexArray(ctx, GCM_TYPE_TRIANGLES, (uint32_t)first, cnt);
        drawn_batches++; drawn_verts += cnt;
    }
    (void)cur_tex;

    /* the display: the surface as a texture on a quad, 4:3, centred */
    {
        uint32_t dst_h = dh, dst_w = rdg_dst_w(dw, dh), x0, y0 = 0;
        float cx0, cx1, cy0, cy1;
        RDX_VERT q[6];
        gcmTexture t;
        if (dst_w > dw) { dst_w = dw; dst_h = (dw * 3u) / 4u; y0 = (dh - dst_h) / 2; }
        x0 = (dw - dst_w) / 2;
        cx0 = (float)x0 * 2.0f / (float)dw - 1.0f; cx1 = (float)(x0 + dst_w) * 2.0f / (float)dw - 1.0f;
        cy0 = 1.0f - 2.0f * (float)y0 / (float)dh; cy1 = 1.0f - 2.0f * (float)(y0 + dst_h) / (float)dh;
        {
            RDX_VERT A = { cx0, cy0, 0, 1, 0, 0, 255, 255, 255, 255, 0, 0, 0, 0, 0 }, B = { cx1, cy0, 0, 1, 1, 0, 255, 255, 255, 255, 0, 0, 0, 0, 0 };
            RDX_VERT C = { cx1, cy1, 0, 1, 1, 1, 255, 255, 255, 255, 0, 0, 0, 0, 0 }, D = { cx0, cy1, 0, 1, 0, 1, 255, 255, 255, 255, 0, 0, 0, 0, 0 };
            q[0] = A; q[1] = B; q[2] = C; q[3] = A; q[4] = C; q[5] = D;
        }
        if (total + 24 <= MAX_VERTS) {
            uint32_t at = f->nverts + 6 > MAX_VERTS - 24 ? MAX_VERTS - 24 : f->nverts + 6;
            RDX_VERT fa = { -1.f, 1.f, 0, 1, 0, 0, 255, 255, 255, 255, 0, 0, 0, 0, 0 }, fb_ = { 1.f, 1.f, 0, 1, 1, 0, 255, 255, 255, 255, 0, 0, 0, 0, 0 };
            RDX_VERT fc = { 1.f, -1.f, 0, 1, 1, 1, 255, 255, 255, 255, 0, 0, 0, 0, 0 }, fd = { -1.f, -1.f, 0, 1, 0, 1, 255, 255, 255, 255, 0, 0, 0, 0, 0 };
            RDX_VERT fq[6];
            fq[0] = fa; fq[1] = fb_; fq[2] = fc; fq[3] = fa; fq[4] = fc; fq[5] = fd;
            memcpy(vb + at, fq, sizeof fq);
            memcpy(vb + at + 6, q, sizeof q);
            memcpy(vb + at + 18, q, sizeof q);   /* the hitbox layer covers the game picture exactly */
            if (ovl_on) {   /* the strip: the same x range as the game picture, the rows ovl_y0..ovl_y1 of its 480 */
                float ya = cy0 + (cy1 - cy0) * (float)ovl_y0 / 480.0f, yb = cy0 + (cy1 - cy0) * (float)ovl_y1 / 480.0f;
                RDX_VERT oa = { cx0, ya, 0, 1, 0, 0, 255, 255, 255, 255, 0, 0, 0, 0, 0 }, ob = { cx1, ya, 0, 1, 1, 0, 255, 255, 255, 255, 0, 0, 0, 0, 0 };
                RDX_VERT oc = { cx1, yb, 0, 1, 1, 1, 255, 255, 255, 255, 0, 0, 0, 0, 0 }, od = { cx0, yb, 0, 1, 0, 1, 255, 255, 255, 255, 0, 0, 0, 0, 0 };
                RDX_VERT oq[6];
                oq[0] = oa; oq[1] = ob; oq[2] = oc; oq[3] = oa; oq[4] = oc; oq[5] = od;
                memcpy(vb + at + 12, oq, sizeof oq);
            }
            set_surface(disp_off, dpitch, ddoff, dpitch, (int)dw, (int)dh);
            flat_state();
            rsxSetClearColor(ctx, 0xFF000000u);
            rsxClearSurface(ctx, GCM_CLEAR_R | GCM_CLEAR_G | GCM_CLEAR_B | GCM_CLEAR_A);
            rsxSetDepthTestEnable(ctx, GCM_FALSE); rsxSetDepthWriteEnable(ctx, GCM_FALSE);
            use_prog(P_DEC);
            {
                int pass;
                for (pass = frame_on ? 0 : 1; pass < 2; pass++) {
                    memset(&t, 0, sizeof t);
                    t.format = GCM_TEXTURE_FORMAT_A8R8G8B8 | GCM_TEXTURE_FORMAT_LIN;
                    t.mipmap = 1; t.dimension = GCM_TEXTURE_DIMS_2D; t.cubemap = GCM_FALSE; t.remap = 0x0000aae4u;
                    t.width = pass ? RT_W : dw; t.height = pass ? RT_H : dh; t.depth = 1;
                    t.location = GCM_LOCATION_RSX; t.pitch = pass ? RT_PITCH : dpitch; t.offset = pass ? rtoff : frame_off;
                    rsxInvalidateTextureCache(ctx, GCM_INVALIDATE_TEXTURE);
                    rsxLoadTexture(ctx, 0, &t);
                    rsxTextureControl(ctx, 0, GCM_TRUE, 0 << 8, 12 << 8, GCM_TEXTURE_MAX_ANISO_1);
                    rsxTextureFilter(ctx, 0, 0, GCM_TEXTURE_LINEAR, GCM_TEXTURE_LINEAR, GCM_TEXTURE_CONVOLUTION_QUINCUNX);
                    rsxTextureWrapMode(ctx, 0, GCM_TEXTURE_CLAMP_TO_EDGE, GCM_TEXTURE_CLAMP_TO_EDGE, GCM_TEXTURE_CLAMP_TO_EDGE, 0, GCM_TEXTURE_ZFUNC_LESS, 0);
                    rsxDrawVertexArray(ctx, GCM_TYPE_TRIANGLES, at + (pass ? 6 : 0), 6);
                }
                if (ovl_on) {
                    memset(&t, 0, sizeof t);
                    t.format = GCM_TEXTURE_FORMAT_A8R8G8B8 | GCM_TEXTURE_FORMAT_LIN;
                    t.mipmap = 1; t.dimension = GCM_TEXTURE_DIMS_2D; t.cubemap = GCM_FALSE; t.remap = 0x0000aae4u;
                    t.width = ovl_w; t.height = ovl_h; t.depth = 1;
                    t.location = GCM_LOCATION_RSX; t.pitch = ovl_w * 4; t.offset = ovl_off;
                    use_prog(P_DEC);   /* the texture as it is, alpha included (P_DECA mixes with the fog colour and writes alpha 0) */
                    rsxSetBlendEnable(ctx, GCM_TRUE);
                    rsxSetBlendFunc(ctx, GCM_SRC_ALPHA, GCM_ONE_MINUS_SRC_ALPHA, GCM_SRC_ALPHA, GCM_ONE_MINUS_SRC_ALPHA);
                    rsxSetBlendEquation(ctx, GCM_FUNC_ADD, GCM_FUNC_ADD);
                    rsxInvalidateTextureCache(ctx, GCM_INVALIDATE_TEXTURE);
                    rsxLoadTexture(ctx, 0, &t);
                    rsxTextureControl(ctx, 0, GCM_TRUE, 0 << 8, 12 << 8, GCM_TEXTURE_MAX_ANISO_1);
                    rsxTextureFilter(ctx, 0, 0, GCM_TEXTURE_LINEAR, GCM_TEXTURE_LINEAR, GCM_TEXTURE_CONVOLUTION_QUINCUNX);
                    rsxTextureWrapMode(ctx, 0, GCM_TEXTURE_CLAMP_TO_EDGE, GCM_TEXTURE_CLAMP_TO_EDGE, GCM_TEXTURE_CLAMP_TO_EDGE, 0, GCM_TEXTURE_ZFUNC_LESS, 0);
                    rsxDrawVertexArray(ctx, GCM_TYPE_TRIANGLES, at + 12, 6);
                    rsxSetBlendEnable(ctx, GCM_FALSE);
                }
                if (box_on) {
                    memset(&t, 0, sizeof t);
                    t.format = GCM_TEXTURE_FORMAT_A8R8G8B8 | GCM_TEXTURE_FORMAT_LIN;
                    t.mipmap = 1; t.dimension = GCM_TEXTURE_DIMS_2D; t.cubemap = GCM_FALSE; t.remap = 0x0000aae4u;
                    t.width = 320; t.height = 240; t.depth = 1;
                    t.location = GCM_LOCATION_RSX; t.pitch = 320 * 4; t.offset = box_off;
                    use_prog(P_DEC);
                    rsxSetBlendEnable(ctx, GCM_TRUE);
                    rsxSetBlendFunc(ctx, GCM_SRC_ALPHA, GCM_ONE_MINUS_SRC_ALPHA, GCM_SRC_ALPHA, GCM_ONE_MINUS_SRC_ALPHA);
                    rsxSetBlendEquation(ctx, GCM_FUNC_ADD, GCM_FUNC_ADD);
                    rsxInvalidateTextureCache(ctx, GCM_INVALIDATE_TEXTURE);
                    rsxLoadTexture(ctx, 0, &t);
                    rsxTextureControl(ctx, 0, GCM_TRUE, 0 << 8, 12 << 8, GCM_TEXTURE_MAX_ANISO_1);
                    rsxTextureFilter(ctx, 0, 0, GCM_TEXTURE_LINEAR, GCM_TEXTURE_LINEAR, GCM_TEXTURE_CONVOLUTION_QUINCUNX);
                    rsxTextureWrapMode(ctx, 0, GCM_TEXTURE_CLAMP_TO_EDGE, GCM_TEXTURE_CLAMP_TO_EDGE, GCM_TEXTURE_CLAMP_TO_EDGE, 0, GCM_TEXTURE_ZFUNC_LESS, 0);
                    rsxDrawVertexArray(ctx, GCM_TYPE_TRIANGLES, at + 18, 6);
                    rsxSetBlendEnable(ctx, GCM_FALSE);
                }
            }
        }
    }
    par ^= 1;
    gframe++;
}

const uint32_t* rdg_rt(void) { return rt; }
void rdg_set_scale(int s) { rt_s = s >= 2 ? 2 : 1; }   /* before rdg_init */
int rdg_scale(void) { return rt_s; }
void rdg_set_layout(float aspect, int stretch) { if (aspect > 1.0f) disp_aspect = aspect; disp_stretch = stretch; }
/* a pixel of the display is as wide as it is tall on a flat 16:9 screen at 1280x720, but a 720x480 mode on a 4:3 CRT has pixels taller than wide:
   the picture must be 4:3 on the glass, so its width in pixels is dw * (4/3) / the screen's aspect */
uint32_t rdg_dst_w(uint32_t dw, uint32_t dh) {
    uint32_t w = disp_stretch ? dw : (uint32_t)((float)dw * (4.0f / 3.0f) / disp_aspect + 0.5f);
    (void)dh;
    return w > dw ? dw : w;
}
/* the side frame: argb is dw x dh (the display's size), or NULL to take it off; copied into video memory */
int rdg_set_frame(const uint32_t* argb) {
    if (!argb) { frame_on = 0; return 0; }
    if (!frame_tex) { frame_tex = alloc_rsx(64, dpitch * dh, &frame_off); if (!frame_tex) return -1; }
    memcpy(frame_tex, argb, (size_t)dpitch * dh);
    frame_on = 1;
    return 0;
}
/* the readout strip: argb is w x h pixels (w * 4 a multiple of 64), shown over rows y0..y1 of the game's 480; NULL takes it off.
   alpha blended: the texture's own alpha */
int rdg_set_overlay(const uint32_t* argb, uint32_t w, uint32_t h, int y0, int y1) {
    if (!argb) { ovl_on = 0; return 0; }
    if (w * 4 * h > 1280u * 4 * 360u) return -1;
    if (!ovl_tex) { ovl_tex = alloc_rsx(64, 1280u * 4 * 360u, &ovl_off); if (!ovl_tex) return -1; }
    {   /* the copy into video memory is slow: of the strip only the rows that differ from the last one sent go (the meter moves, the text rarely) */
        static uint32_t shadow[1280u * 360u]; static uint32_t sh_w, sh_h;
        uint32_t r, r0 = 0, r1 = h;
        if (sh_w == w && sh_h == h) {
            while (r0 < h && !memcmp(shadow + (size_t)r0 * w, argb + (size_t)r0 * w, (size_t)w * 4)) r0++;
            r1 = h;
            while (r1 > r0 && !memcmp(shadow + (size_t)(r1 - 1) * w, argb + (size_t)(r1 - 1) * w, (size_t)w * 4)) r1--;
        }
        r = r1 > r0 ? r1 - r0 : 0;
        if (r) { memcpy(ovl_tex + (size_t)r0 * w, argb + (size_t)r0 * w, (size_t)r * w * 4); memcpy(shadow + (size_t)r0 * w, argb + (size_t)r0 * w, (size_t)r * w * 4); }
        sh_w = w; sh_h = h;
    }
    ovl_w = w; ovl_h = h;
    ovl_y0 = y0; ovl_y1 = y1; ovl_on = 1;
    return 0;
}
/* the hitbox layer: argb is 320x240 (half the game picture), copied into video memory; NULL takes it off */
int rdg_set_boxes(const uint32_t* argb) { return rdg_set_boxes_rows(argb, 0, 239); }
/* only rows y0..y1 changed: the copy into video memory (slow, uncached) is the cost, so it is limited to them */
int rdg_set_boxes_rows(const uint32_t* argb, int y0, int y1) {
    if (!argb) { box_on = 0; return 0; }
    if (!box_tex) { box_tex = alloc_rsx(64, 320u * 4 * 240u, &box_off); if (!box_tex) return -1; y0 = 0; y1 = 239; }
    if (y0 < 0) y0 = 0; if (y1 > 239) y1 = 239;
    if (y0 <= y1) memcpy(box_tex + (size_t)y0 * 320, argb + (size_t)y0 * 320, (size_t)(y1 - y0 + 1) * 320u * 4u);
    box_on = 1;
    return 0;
}
void rdg_stats(char* buf, int n) {
    snprintf(buf, (size_t)n, "rdg: batches=%u verts=%u drop_verts=%u arena flush=%u tex_full=%u arena_pico=%u KB | modelos: %u grupos, %u triangulos, mallas hechas %u liberadas %u fallidas %u, libre %u KB",
             drawn_batches, drawn_verts, dropped_verts, flushes, texfull, arena_peak >> 10, drawn_groups, drawn_gtris, mesh_made, mesh_freed, mesh_fail, mpool_free >> 10);
}
