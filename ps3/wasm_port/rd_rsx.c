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
#define RT_W 640
#define RT_H 480
#define RT_PITCH (RT_W * 4)
#define MAX_VERTS 140000u
#define ARENA_BYTES (40u << 20)

static gcmContextData* ctx;
static uint32_t dw, dh, dpitch, ddoff;
static uint32_t* rt; static uint32_t rtoff;
static uint32_t* zb; static uint32_t zoff;
static uint32_t* ddepth;
static rsxVertexProgram* vpo = (rsxVertexProgram*)rx_vp_vpo;
static void* vp_ucode;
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

int rdg_init(void* gcm_ctx, uint32_t w, uint32_t h, uint32_t pitch, const uint32_t* layout, void (*say)(const char*)) {
    int i;
    char b[128];
    ctx = (gcmContextData*)gcm_ctx; dw = w; dh = h; dpitch = pitch;
    { uint32_t sz; rsxVertexProgramGetUCode(vpo, &vp_ucode, &sz); }
    if (load_fp(P_FLAT, rx_fp_flat_fpo) || load_fp(P_DEC, rx_fp_dec_fpo) || load_fp(P_MOD, rx_fp_mod_fpo) ||
        load_fp(P_MODA, rx_fp_moda_fpo) || load_fp(P_DECA, rx_fp_deca_fpo) ||
        load_fp(P_DA, rx_fp_dbga_fpo) || load_fp(P_DB, rx_fp_dbgb_fpo) || load_fp(P_DC, rx_fp_dbgc_fpo) || load_fp(P_DD, rx_fp_dbgd_fpo) || load_fp(P_DE, rx_fp_dbge_fpo)) { say("rdg: sin memoria para fp"); return -1; }
    rt = alloc_rsx(64, RT_PITCH * RT_H, &rtoff);
    zb = alloc_rsx(64, RT_PITCH * RT_H, &zoff);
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

void rdg_draw(RDX_FRAME* f, uint32_t disp_off) {
    uint32_t i, total = f->nverts + 6, base = voff[par];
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
        if ((uint32_t)first + cnt > MAX_VERTS) break;
        if (b->has_tex && !(rdg_dbg & 8)) {
            static const int8_t prog_of[4] = { P_DEC, P_MOD, P_DECA, P_MODA };   /* RD_DECAL, MODULATE, DECAL_ALPHA, MODULATE_ALPHA */
            p = prog_of[b->shading & 3];
        } else p = P_FLAT;
        if (rdg_dbg & 0x1F0) p = (rdg_dbg & 16) ? P_DA : (rdg_dbg & 32) ? P_DB : (rdg_dbg & 64) ? P_DC : (rdg_dbg & 128) ? P_DD : P_DE;
        use_prog(p);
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
        rsxDrawVertexArray(ctx, GCM_TYPE_TRIANGLES, (uint32_t)first, cnt);
        drawn_batches++; drawn_verts += cnt;
    }
    (void)cur_tex;

    /* the display: the surface as a texture on a quad, 4:3, centred */
    {
        uint32_t dst_h = dh, dst_w = (dh * 4u) / 3u, x0, y0 = 0;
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
        if (total + 6 <= MAX_VERTS) {
            uint32_t at = f->nverts + 6 > MAX_VERTS - 6 ? MAX_VERTS - 6 : f->nverts + 6;
            memcpy(vb + at, q, sizeof q);
            set_surface(disp_off, dpitch, ddoff, dpitch, (int)dw, (int)dh);
            flat_state();
            rsxSetClearColor(ctx, 0xFF000000u);
            rsxClearSurface(ctx, GCM_CLEAR_R | GCM_CLEAR_G | GCM_CLEAR_B | GCM_CLEAR_A);
            rsxSetDepthTestEnable(ctx, GCM_FALSE); rsxSetDepthWriteEnable(ctx, GCM_FALSE);
            memset(&t, 0, sizeof t);
            t.format = GCM_TEXTURE_FORMAT_A8R8G8B8 | GCM_TEXTURE_FORMAT_LIN;
            t.mipmap = 1; t.dimension = GCM_TEXTURE_DIMS_2D; t.cubemap = GCM_FALSE; t.remap = 0x0000aae4u;
            t.width = RT_W; t.height = RT_H; t.depth = 1;
            t.location = GCM_LOCATION_RSX; t.pitch = RT_PITCH; t.offset = rtoff;
            rsxInvalidateTextureCache(ctx, GCM_INVALIDATE_TEXTURE);
            rsxLoadTexture(ctx, 0, &t);
            rsxTextureControl(ctx, 0, GCM_TRUE, 0 << 8, 12 << 8, GCM_TEXTURE_MAX_ANISO_1);
            rsxTextureFilter(ctx, 0, 0, GCM_TEXTURE_LINEAR, GCM_TEXTURE_LINEAR, GCM_TEXTURE_CONVOLUTION_QUINCUNX);
            rsxTextureWrapMode(ctx, 0, GCM_TEXTURE_CLAMP_TO_EDGE, GCM_TEXTURE_CLAMP_TO_EDGE, GCM_TEXTURE_CLAMP_TO_EDGE, 0, GCM_TEXTURE_ZFUNC_LESS, 0);
            use_prog(P_DEC);
            rsxDrawVertexArray(ctx, GCM_TYPE_TRIANGLES, at, 6);
        }
    }
    par ^= 1;
}

const uint32_t* rdg_rt(void) { return rt; }
void rdg_stats(char* buf, int n) {
    snprintf(buf, (size_t)n, "rdg: batches=%u verts=%u drop_verts=%u arena flush=%u tex_full=%u arena_pico=%u KB", drawn_batches, drawn_verts,
             dropped_verts, flushes, texfull, arena_peak >> 10);
}
