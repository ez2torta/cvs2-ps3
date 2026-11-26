/* Backend RSX de la GS: dibuja las primitivas con la GPU de la PS3.
 *
 *  - Superficies de dibujo: una por FBP de la GS (A8R8G8B8 lineal, 1024x512 reservado), con Z24S8 compartido.
 *    El juego usa dos buffers (FBP distintos) que se alternan.
 *  - Los vertices se acumulan en un anillo (en memoria RSX, doble por paridad de frame) y se dibujan por
 *    lotes: un lote = primitivas consecutivas con el mismo estado (gsr_state_t).
 *  - Texturas: la CPU las decodifica desde la VRAM de gs_soft.c (swizzle, CLUT, PSM) a A8R8G8B8 y las deja en
 *    un anillo de memoria RSX; hay cache por (tbp,tbw,psm,tw,th) con generaciones de paginas de VRAM y de CLUT.
 *  - Shaders escritos a mano (plat/ps3/shaders): el color de los vertices viaja en TEX1 sin saturar
 *    (la GS permite 0..255 con 128 = 1.0); la escala se aplica en la CPU al armar los vertices.
 *  - Presentacion: un cuadrilatero con la superficie como textura, escalado a la pantalla con barras negras.
 *    Se hace en gsr_snapshot() (justo antes del clear a negro del juego) o, si no hubo, en gsr_present().
 */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <malloc.h>
#include <rsx/rsx.h>
#include <sys/systime.h>

#include "gs_rsx.h"
#include "plat.h"

#include "gs_vp.h"
#include "fp_flat.h"
#include "fp_mod_tcc.h"
#include "fp_mod_notcc.h"
#include "fp_dec_tcc.h"
#include "fp_dec_notcc.h"

int gsr_on;

enum { V_FLAT, V_MOD_TCC, V_MOD_NOTCC, V_DEC_TCC, V_DEC_NOTCC, NVAR };

typedef struct { float x, y, z, w, u, v, r, g, b, a; } rv_t;   /* 40 bytes */

#define SURF_W 1024
#define SURF_H 512
#define SURF_PITCH (SURF_W * 4)
#define NSURF 8
#define VBUF_VERTS (150000u)
#define TEX_RING (64u << 20)
#define NTEX 1024
#define MAXTEX_PX (512 * 1024)

static gcmContextData *ctx;
static uint32_t dw, dh, dpitch;
static uint32_t *ddepth; static uint32_t ddoff;

/* programas */
static rsxVertexProgram *vpo = (rsxVertexProgram *)gs_vp_vpo;
static void *vp_ucode;
static rsxFragmentProgram *fpo[NVAR];
static uint32_t fp_off[NVAR];

/* superficies */
static struct { int fbp; uint32_t *mem; uint32_t off; } surf[NSURF];
static int nsurf;
static uint32_t *zmem; static uint32_t zoff;
static int cur_sfp = -2, cur_sw, cur_sh;        /* superficie activa (fbp; -1 = pantalla) */
static int gsr_prog = 1;   /* salida progresiva: los campos 640x224 se dibujan a 640x448 */
static int draw_fbp = -1, draw_w = 640, draw_h = 224;   /* ultimo destino de dibujo (para presentar y limpiar) */

/* vertices */
static rv_t *vbuf[2]; static uint32_t voff[2]; static int vpar;
static uint32_t vcount, bfirst;

/* texturas */
typedef struct { uint32_t tbp, tbw, tpsm, tw, th, texgen, clutgen, pos, wrap, used; uint64_t bands; } tex_t;   /* bands: franjas de filas ya decodificadas */
static tex_t tcache[NTEX];
static uint8_t *tring; static uint32_t troff, tpos, twrap, tring_size;


/* lote actual */
static gsr_state_t bst; static int bopen, bvar, bblend;
static tex_t *btex;

static uint32_t st_prims, st_batches, st_texnew, st_texhit, st_drop, st_verts, st_texdrop;
static uint64_t st_dec_us;
static int snap_done;
static uint32_t frames;

static void say(const char *m) { plat_status(m); }

/* ------------------------------------------------------------------ */
static void *alloc_rsx(uint32_t align, uint32_t size, uint32_t *off)
{
    void *p = rsxMemalign(align, size);
    if (!p) return 0;
    if (rsxAddressToOffset(p, off) != 0) return 0;
    return p;
}

static int load_fp(int v, const unsigned char *blob)
{
    void *uc; uint32_t sz;
    fpo[v] = (rsxFragmentProgram *)blob;
    rsxFragmentProgramGetUCode(fpo[v], &uc, &sz);
    void *m = alloc_rsx(128, sz, &fp_off[v]);
    if (!m) return -1;
    memcpy(m, uc, sz);
    return 0;
}

int gsr_init(void *gcm_ctx, uint32_t w, uint32_t h, uint32_t pitch)
{
    uint32_t i;
    { FILE *f = fopen("/dev_hdd0/game/CVS2BEN01/USRDIR/cvs2_sw.txt", "rb");   /* salida de emergencia: GS por software */
      if (f) { fclose(f); say("gsr: desactivado por cvs2_sw.txt (GS por software)"); return -1; } }
    ctx = (gcmContextData *)gcm_ctx; dw = w; dh = h; dpitch = pitch;
    { uint32_t sz; rsxVertexProgramGetUCode(vpo, &vp_ucode, &sz); }
    if (load_fp(V_FLAT, fp_flat_fpo) || load_fp(V_MOD_TCC, fp_mod_tcc_fpo) || load_fp(V_MOD_NOTCC, fp_mod_notcc_fpo) ||
        load_fp(V_DEC_TCC, fp_dec_tcc_fpo) || load_fp(V_DEC_NOTCC, fp_dec_notcc_fpo)) { say("gsr: sin memoria para fp"); return -1; }
    for (i = 0; i < 2; i++) {
        vbuf[i] = alloc_rsx(128, VBUF_VERTS * sizeof(rv_t), &voff[i]);
        if (!vbuf[i]) { say("gsr: sin memoria para vertices"); return -1; }
    }
    {   /* anillo de texturas: se intenta con tamanos menores si no hay memoria */
        uint32_t sz = TEX_RING;
        while (sz >= (8u << 20) && !(tring = alloc_rsx(128, sz, &troff))) sz >>= 1;
        tring_size = tring ? sz : 0;
        { char b[96]; snprintf(b, sizeof b, "gsr: anillo de texturas %u MB (%s)", sz >> 20, tring ? "ok" : "FALLO"); say(b); }
    }
    zmem = alloc_rsx(64, SURF_PITCH * SURF_H, &zoff);
    if (!zmem) say("gsr: FALLO z");
    ddepth = alloc_rsx(64, dpitch * dh, &ddoff);
    if (!ddepth) say("gsr: FALLO z de pantalla");
    if (!tring || !zmem || !ddepth) { say("gsr: sin memoria (texturas/z)"); return -1; }
    memset(zmem, 0, SURF_PITCH * SURF_H);       /* z = 0 (la GS limpia a 0 con GEQUAL) */
    memset(ddepth, 0, dpitch * dh);
    gsr_on = 1;
    say("gsr: backend RSX activo");
    return 0;
}

/* ------------------------------------------------------------------ superficies */
static void set_surface(int fbp, uint32_t off, uint32_t pitch, uint32_t zo, uint32_t zpitch, int w, int h)
{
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
    cur_sfp = fbp; cur_sw = w; cur_sh = h;
}

static int surf_index(int fbp)
{
    int i;
    for (i = 0; i < nsurf; i++) if (surf[i].fbp == fbp) return i;
    if (nsurf >= NSURF) i = NSURF - 1;
    else i = nsurf++;
    surf[i].fbp = fbp;
    if (!surf[i].mem) surf[i].mem = alloc_rsx(64, SURF_PITCH * SURF_H, &surf[i].off);
    if (surf[i].mem) {
        char b[64];
        memset(surf[i].mem, 0, SURF_PITCH * SURF_H);
        snprintf(b, sizeof b, "gsr: superficie %d para fbp=%d", i, fbp);
        say(b);
    }
    return i;
}

static void use_target(int fbp, int w, int h)
{
    int i = surf_index(fbp);
    if (!surf[i].mem) return;
    if (cur_sfp != fbp || cur_sw != w || cur_sh != h) set_surface(fbp, surf[i].off, SURF_PITCH, zoff, SURF_PITCH, w, h);
}

/* ------------------------------------------------------------------ texturas */
static int tex_alive(const tex_t *e)
{
    if (!e->used) return 0;
    if (e->wrap == twrap) return 1;
    return e->wrap + 1 == twrap && e->pos >= tpos;
}

static tex_t *tex_lookup(const gsr_state_t *s)
{
    uint32_t h = (s->tbp * 131u + (uint32_t)s->tpsm * 7u + (uint32_t)s->tw * 3u + (uint32_t)s->th + s->tbw * 17u) & (NTEX - 1);
    tex_t *e = &tcache[h];
    uint32_t size = (uint32_t)s->tw * (uint32_t)s->th * 4u;
    if (e->used && e->tbp == s->tbp && e->tbw == s->tbw && e->tpsm == (uint32_t)s->tpsm && e->tw == (uint32_t)s->tw &&
        e->th == (uint32_t)s->th && e->texgen == s->texgen && e->clutgen == s->clutgen && tex_alive(e)) {
        st_texhit++;
        return e;
    }
    if ((uint32_t)(s->tw * s->th) > MAXTEX_PX || s->tw < 1 || s->th < 1) { st_texdrop++; return 0; }
    {
        if (tpos + size > tring_size) { tpos = 0; twrap++; }
        /* se reserva el hueco; las filas se decodifican bajo demanda (tex_need), directo en el anillo (solo escrituras: leer memoria de video desde la PPU es muy lento) */
        e->tbp = s->tbp; e->tbw = s->tbw; e->tpsm = (uint32_t)s->tpsm; e->tw = (uint32_t)s->tw; e->th = (uint32_t)s->th;
        e->texgen = s->texgen; e->clutgen = s->clutgen; e->pos = tpos; e->wrap = twrap; e->used = 1; e->bands = 0;
        tpos += (size + 127u) & ~127u;
        st_texnew++;
    }
    return e;
}

/* decodifica las franjas de filas de la textura que usa esta primitiva y aun no estan (con margen para el bilineal y el envoltorio) */
static void tex_need_rows(tex_t *e, const gsr_state_t *s, int lo, int hi)
{
    int th = (int)e->th, bh = th >= 64 ? th / 64 : 1, nb = th / bh, b0, b1, b;
    uint64_t want, miss;
    uint32_t *dst = (uint32_t *)(tring + e->pos);
    if (lo < 0) lo = 0;
    if (hi > th) hi = th;
    if (hi <= lo) return;
    b0 = lo / bh; b1 = (hi - 1) / bh;
    want = (b1 >= 63 ? ~0ull : ((1ull << (b1 + 1)) - 1)) & ~((1ull << b0) - 1);
    miss = want & ~e->bands;
    if (!miss) return;
    {
        uint64_t t0 = sysGetSystemTime();
        for (b = b0; b <= b1; b++) {
            int run;
            if (!(miss >> b & 1)) continue;
            for (run = b; run + 1 <= b1 && (miss >> (run + 1) & 1); run++) ;
            gsw_tex_decode_rows(s, dst, b * bh, (run + 1) * bh > th ? th : (run + 1) * bh);
            b = run;
        }
        st_dec_us += sysGetSystemTime() - t0;
    }
    e->bands |= want;
    (void)nb;
}
static void tex_need(tex_t *e, const gsr_state_t *s, float vlo, float vhi)
{
    int th = (int)e->th, lo, hi;
    if (!(vlo == vlo) || !(vhi == vhi) || vlo < -1e6f || vhi > 1e6f) { tex_need_rows(e, s, 0, th); return; }   /* NaN o fuera de rango: entera */
    lo = (int)floorf(vlo) - 1; hi = (int)ceilf(vhi) + 1;
    if (s->wmt == 1) { tex_need_rows(e, s, lo, hi); return; }                                          /* clamp */
    if (s->wmt == 0) {                                                                                /* repeat */
        if (hi - lo >= th) { tex_need_rows(e, s, 0, th); return; }
        {
            int l = ((lo % th) + th) % th, h = l + (hi - lo);
            if (h <= th) tex_need_rows(e, s, l, h);
            else { tex_need_rows(e, s, l, th); tex_need_rows(e, s, 0, h - th); }
        }
        return;
    }
    tex_need_rows(e, s, 0, th);                                                                        /* region: entera */
}

static void bind_tex(const tex_t *e, int bilinear, int wms, int wmt)
{
    gcmTexture t;
    memset(&t, 0, sizeof t);
    t.format = GCM_TEXTURE_FORMAT_A8R8G8B8 | GCM_TEXTURE_FORMAT_LIN;
    t.mipmap = 1; t.dimension = GCM_TEXTURE_DIMS_2D; t.cubemap = GCM_FALSE;
    t.remap = 0x0000aae4u;
    t.width = (uint16_t)e->tw; t.height = (uint16_t)e->th; t.depth = 1;
    t.location = GCM_LOCATION_RSX; t.pitch = e->tw * 4; t.offset = troff + e->pos;
    rsxInvalidateTextureCache(ctx, GCM_INVALIDATE_TEXTURE);
    rsxLoadTexture(ctx, 0, &t);
    rsxTextureControl(ctx, 0, GCM_TRUE, 0 << 8, 12 << 8, GCM_TEXTURE_MAX_ANISO_1);
    rsxTextureFilter(ctx, 0, 0, bilinear ? GCM_TEXTURE_LINEAR : GCM_TEXTURE_NEAREST,
                     bilinear ? GCM_TEXTURE_LINEAR : GCM_TEXTURE_NEAREST, GCM_TEXTURE_CONVOLUTION_QUINCUNX);
    rsxTextureWrapMode(ctx, 0, wms == 0 ? GCM_TEXTURE_REPEAT : GCM_TEXTURE_CLAMP_TO_EDGE,
                       wmt == 0 ? GCM_TEXTURE_REPEAT : GCM_TEXTURE_CLAMP_TO_EDGE, GCM_TEXTURE_CLAMP_TO_EDGE, 0, GCM_TEXTURE_ZFUNC_LESS, 0);
}

/* ------------------------------------------------------------------ estado */
static void set_blend(const gsr_state_t *s)
{
    int A = s->bA, B = s->bB, C = s->bC, D = s->bD;
    uint16_t cf, icf, sf = GCM_SRC_ALPHA, df = GCM_ONE_MINUS_SRC_ALPHA, eq = GCM_FUNC_ADD;
    if (!s->abe) { rsxSetBlendEnable(ctx, GCM_FALSE); return; }
    cf  = C == 0 ? GCM_SRC_ALPHA : C == 1 ? GCM_DST_ALPHA : GCM_CONSTANT_ALPHA;
    icf = C == 0 ? GCM_ONE_MINUS_SRC_ALPHA : C == 1 ? GCM_ONE_MINUS_DST_ALPHA : GCM_ONE_MINUS_CONSTANT_ALPHA;
    /* resultado = (A - B) * C + D ; A,B,D: 0 = Cs, 1 = Cd, 2 = 0 */
    if (A == 0 && B == 1 && D == 1) { sf = cf; df = icf; }
    else if (A == 0 && B == 2 && D == 1) { sf = cf; df = GCM_ONE; }
    else if (A == 0 && B == 2 && D == 2) { sf = cf; df = GCM_ZERO; }
    else if (A == 1 && B == 0 && D == 0) { sf = icf; df = cf; }
    else if (A == 2 && B == 0 && D == 1) { sf = cf; df = GCM_ONE; eq = GCM_FUNC_REVERSE_SUBTRACT; }
    else if (A == 2 && B == 1 && D == 1) { sf = GCM_ZERO; df = icf; }
    else if (A == 1 && B == 2 && D == 0) { sf = GCM_ONE; df = cf; }      /* Cd*C + Cs (aditivo con el destino) */
    else if (A == 1 && B == 2 && D == 2) { sf = GCM_ZERO; df = cf; }     /* Cd*C */
    else if (A == B && D == 0) { sf = GCM_ONE; df = GCM_ZERO; }          /* (A-A)*C + Cs = Cs */
    else if (A == B && D == 1) { sf = GCM_ZERO; df = GCM_ONE; }          /* = Cd */
    else if (A == B) { sf = GCM_ZERO; df = GCM_ZERO; }                   /* = 0 */
    rsxSetBlendEnable(ctx, GCM_TRUE);
    rsxSetBlendFunc(ctx, sf, df, GCM_ONE, GCM_ZERO);
    rsxSetBlendEquation(ctx, eq, GCM_FUNC_ADD);
    if (C == 2) {
        uint32_t a = (uint32_t)(s->bfix * 255 / 128); if (a > 255) a = 255;
        rsxSetBlendColor(ctx, a << 24, a << 24);
    }
}

static uint32_t alpha_func(int atst)
{
    switch (atst) {
    case 0: return GCM_NEVER; case 1: return GCM_ALWAYS; case 2: return GCM_LESS; case 3: return GCM_LEQUAL;
    case 4: return GCM_EQUAL; case 5: return GCM_GEQUAL; case 6: return GCM_GREATER; default: return GCM_NOTEQUAL;
    }
}

static void apply_state(const gsr_state_t *s, tex_t *t, int var)
{
    uint32_t mask = 0;
    int lh = s->scy1 + 1 > 256 ? SURF_H : 256;                 /* altura logica de la GS */
    int ys = gsr_prog ? SURF_H / lh : 1;                         /* progresivo: campos de 224 lineas se dibujan a 448 (Y x2) */
    int h = lh * ys;
    int w = s->fbw * 64; if (w < 64 || w > SURF_W) w = 640;
    int x0 = s->scx0, y0 = s->scy0 * ys, x1 = s->scx1 + 1, y1 = (s->scy1 + 1) * ys;
    use_target(s->fbp, w, h);
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > w) x1 = w; if (y1 > h) y1 = h;
    if (x1 <= x0 || y1 <= y0) { x0 = 0; y0 = 0; x1 = 1; y1 = 1; }
    rsxSetScissor(ctx, (uint16_t)x0, (uint16_t)y0, (uint16_t)(x1 - x0), (uint16_t)(y1 - y0));
    if (s->zte) {
        rsxSetDepthTestEnable(ctx, GCM_TRUE);
        rsxSetDepthFunc(ctx, s->ztst == 0 ? GCM_NEVER : s->ztst == 1 ? GCM_ALWAYS : s->ztst == 2 ? GCM_GEQUAL : GCM_GREATER);
        rsxSetDepthWriteEnable(ctx, s->zmsk ? GCM_FALSE : GCM_TRUE);
    } else {
        rsxSetDepthTestEnable(ctx, GCM_FALSE);
        rsxSetDepthWriteEnable(ctx, GCM_FALSE);
    }
    if ((s->fbmsk & 0x000000ffu) != 0x000000ffu) mask |= GCM_COLOR_MASK_R;
    if ((s->fbmsk & 0x0000ff00u) != 0x0000ff00u) mask |= GCM_COLOR_MASK_G;
    if ((s->fbmsk & 0x00ff0000u) != 0x00ff0000u) mask |= GCM_COLOR_MASK_B;
    if ((s->fbmsk & 0xff000000u) != 0xff000000u) mask |= GCM_COLOR_MASK_A;
    rsxSetColorMask(ctx, mask);
    if (s->ate && s->atst > 1) {
        int ref = s->aref;
        if (s->abe) { ref = ref * 255 / 128; if (ref > 255) ref = 255; }
        rsxSetAlphaTestEnable(ctx, GCM_TRUE);
        rsxSetAlphaFunc(ctx, alpha_func(s->atst), (uint32_t)ref);
    } else rsxSetAlphaTestEnable(ctx, GCM_FALSE);
    set_blend(s);
    rsxSetCullFaceEnable(ctx, GCM_FALSE);
    rsxLoadVertexProgram(ctx, vpo, vp_ucode);
    rsxLoadFragmentProgramLocation(ctx, fpo[var], fp_off[var], GCM_LOCATION_RSX);
    if (t) bind_tex(t, s->bilinear, s->wms, s->wmt);
}

static void draw_verts(uint32_t first, uint32_t count)
{
    uint32_t base = voff[vpar];
    rsxInvalidateVertexCache(ctx);
    rsxBindVertexArrayAttrib(ctx, GCM_VERTEX_ATTRIB_POS, 0, base, sizeof(rv_t), 4, GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
    rsxBindVertexArrayAttrib(ctx, GCM_VERTEX_ATTRIB_TEX0, 0, base + 16, sizeof(rv_t), 2, GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
    rsxBindVertexArrayAttrib(ctx, GCM_VERTEX_ATTRIB_TEX1, 0, base + 24, sizeof(rv_t), 4, GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
    rsxDrawVertexArray(ctx, GCM_TYPE_TRIANGLES, first, count);
}

static void flush(void)
{
    if (bopen && vcount > bfirst) {
        apply_state(&bst, btex, bvar);
        draw_verts(bfirst, vcount - bfirst);
        st_batches++;
    }
    bfirst = vcount;
    bopen = 0;
}

/* ------------------------------------------------------------------ primitivas */
/* Escala de z: el juego usa z de 24 bits (maximo observado 16777006) tambien en buffers Z32; dividir por 2^32 dejaba 256 unidades por nivel
 * del buffer de 24 bits del RSX y las capas del HUD (z separados por ~16) quedaban al mismo nivel y se pintaban por orden de dibujo. */
static inline float zscale(int zpsm) { return zpsm == 0x30 || zpsm == 0x31 ? 16777216.0f : 65536.0f; }

void gsr_prim(const gsr_state_t *s0, int nv, const gsr_vtx_t *v)
{
    gsr_state_t s = *s0;
    int var, blend = s.abe, i;
    float a_last = v[nv - 1].a, zs, rs, as;
    int static_fail = 0;
    int w = s.fbw * 64; if (w < 64 || w > SURF_W) w = 640;
    int h = s.scy1 + 1 > 256 ? SURF_H : 256;
    rv_t q[6];
    int n;

    st_prims++;
    /* alpha test decidido en la CPU: NEVER/ALWAYS, y primitivas sin textura (alpha constante) */
    if (s.ate) {
        int pass = 1, ai = (int)(a_last + 0.5f);
        if (s.atst == 0) pass = 0;
        else if (s.atst == 1) pass = 1;
        else if (!s.tme) {
            switch (s.atst) {
            case 2: pass = ai < s.aref; break; case 3: pass = ai <= s.aref; break; case 4: pass = ai == s.aref; break;
            case 5: pass = ai >= s.aref; break; case 6: pass = ai > s.aref; break; default: pass = ai != s.aref; break;
            }
        } else static_fail = -1;                    /* textura: lo hace el hardware */
        if (static_fail == 0) {
            if (!pass) {
                switch (s.afail) {
                case 0: return;                                      /* KEEP */
                case 1: s.zmsk = 1; break;                           /* FB_ONLY */
                case 2: s.fbmsk = 0xffffffffu; break;                /* ZB_ONLY */
                default: s.zmsk = 1; s.fbmsk |= 0xff000000u; break;  /* RGB_ONLY */
                }
            }
            s.ate = 0;
        }
    }
    var = !s.tme ? V_FLAT : (s.tfx == 1 ? (s.tcc ? V_DEC_TCC : V_DEC_NOTCC) : (s.tcc ? V_MOD_TCC : V_MOD_NOTCC));
    if (s.tme && !s.tcc && s.tfx == 1) var = V_DEC_NOTCC;
    n = nv == 2 ? 6 : 3;
    if (vcount + (uint32_t)n > VBUF_VERTS) { st_drop++; return; }

    /* ¿cambia el estado? */
    if (bopen) {
        gsr_state_t cmp = s;
        if (memcmp(&cmp, &bst, sizeof cmp) != 0) flush();
    }
    if (!bopen) {
        btex = 0;
        if (s.tme) {
            btex = tex_lookup(&s);
            if (!btex) { var = V_FLAT; s.tme = 0; }       /* textura no disponible: color plano */
        }
        bst = s; bvar = var; bblend = blend; bopen = 1;
        bfirst = vcount;
    }
    var = bvar;
    if (btex && bst.tme) {      /* filas de la textura que usa esta primitiva (cada primitiva del lote puede usar otra zona) */
        float vlo = v[0].v, vhi = v[0].v;
        for (i = 1; i < nv; i++) { if (v[i].v < vlo) vlo = v[i].v; if (v[i].v > vhi) vhi = v[i].v; }
        tex_need(btex, &bst, vlo, vhi);
    }

    /* escalas del color segun variante (ver cabecera) */
    switch (var) {
    case V_FLAT:      rs = 1.0f / 255.0f; as = blend ? 1.0f / 128.0f : 1.0f / 255.0f; break;
    case V_MOD_TCC:   rs = 1.0f / 128.0f; as = blend ? 255.0f / 16384.0f : 1.0f / 128.0f; break;
    case V_MOD_NOTCC: rs = 1.0f / 128.0f; as = blend ? 1.0f / 128.0f : 1.0f / 255.0f; break;
    case V_DEC_TCC:   rs = 1.0f / 128.0f; as = 0; break;
    default:          rs = 1.0f / 128.0f; as = blend ? 1.0f / 128.0f : 1.0f / 255.0f; break;
    }
    zs = zscale(s.zpsm);
    {
        float sx = 2.0f / (float)w, sy = 2.0f / (float)h;
        for (i = 0; i < nv; i++) {
            rv_t *o = &q[i];
            o->x = v[i].x * sx - 1.0f; o->y = 1.0f - v[i].y * sy;
            { float zz = v[i].z; if (zz > zs - 1.0f) zz = zs - 1.0f; o->z = zz / zs * 2.0f - 1.0f; } o->w = 1.0f;
            o->u = v[i].u / (float)(s.tw ? s.tw : 1); o->v = v[i].v / (float)(s.th ? s.th : 1);
            o->r = v[i].r * rs; o->g = v[i].g * rs; o->b = v[i].b * rs;
            o->a = var == V_DEC_TCC ? (blend ? 255.0f / 128.0f : 1.0f) : v[i].a * as;
        }
    }
    if (nv == 2) {
        /* sprite: esquinas de v[0] y v[1]; color y z del segundo vertice */
        rv_t a = q[0], b = q[1], c, d;
        a.r = b.r; a.g = b.g; a.b = b.b; a.a = b.a; a.z = b.z;
        c = b; d = a;
        c.x = a.x; c.u = a.u; c.y = b.y; c.v = b.v;       /* abajo-izquierda */
        d.x = b.x; d.u = b.u; d.y = a.y; d.v = a.v;       /* arriba-derecha */
        q[0] = a; q[1] = d; q[2] = b; q[3] = a; q[4] = b; q[5] = c;
        for (i = 0; i < 6; i++) { q[i].r = b.r; q[i].g = b.g; q[i].b = b.b; q[i].a = b.a; q[i].z = b.z; }
    }
    memcpy(&vbuf[vpar][vcount], q, (size_t)n * sizeof(rv_t));
    vcount += (uint32_t)n;
    st_verts += (uint32_t)n;
    draw_fbp = s.fbp; draw_w = w; draw_h = s.scy1 + 1 > 0 && s.scy1 + 1 <= 512 ? s.scy1 + 1 : 224;
    if (gsr_prog && s.scy1 + 1 <= 256) draw_h *= 2;
}

/* ------------------------------------------------------------------ presentacion */
static void blit_to_display(uint32_t disp_off)
{
    int i = surf_index(draw_fbp < 0 ? 0 : draw_fbp);
    uint32_t dst_h = dh, dst_w = (dh * 640u) / 448u, x0, base;
    float cx0, cx1, v1;
    rv_t q[6];
    gcmTexture t;
    uint32_t zp = 0;
    (void)zp;
    flush();
    if (!surf[i].mem || vcount + 6 > VBUF_VERTS) return;
    if (dst_w > dw) { dst_w = dw; dst_h = (dw * 448u) / 640u; }
    x0 = (dw - dst_w) / 2;
    set_surface(-1, disp_off, dpitch, ddoff, dpitch, (int)dw, (int)dh);
    rsxSetScissor(ctx, 0, 0, (uint16_t)dw, (uint16_t)dh);
    rsxSetClearColor(ctx, 0xff000000u);
    rsxClearSurface(ctx, GCM_CLEAR_R | GCM_CLEAR_G | GCM_CLEAR_B | GCM_CLEAR_A);
    rsxSetDepthTestEnable(ctx, GCM_FALSE); rsxSetDepthWriteEnable(ctx, GCM_FALSE);
    rsxSetBlendEnable(ctx, GCM_FALSE); rsxSetAlphaTestEnable(ctx, GCM_FALSE);
    rsxSetColorMask(ctx, GCM_COLOR_MASK_R | GCM_COLOR_MASK_G | GCM_COLOR_MASK_B | GCM_COLOR_MASK_A);
    rsxSetCullFaceEnable(ctx, GCM_FALSE);
    rsxSetScissor(ctx, (uint16_t)x0, (uint16_t)((dh - dst_h) / 2), (uint16_t)dst_w, (uint16_t)dst_h);

    cx0 = (float)x0 * 2.0f / (float)dw - 1.0f; cx1 = (float)(x0 + dst_w) * 2.0f / (float)dw - 1.0f;
    v1 = (float)draw_h / (float)SURF_H;
    {
        float y0 = 1.0f - 2.0f * (float)((dh - dst_h) / 2) / (float)dh, y1 = 1.0f - 2.0f * (float)((dh - dst_h) / 2 + dst_h) / (float)dh;
        float u1 = (float)draw_w / (float)SURF_W;
        rv_t A = { cx0, y0, 0, 1, 0, 0, 1, 1, 1, 1 }, B = { cx1, y0, 0, 1, u1, 0, 1, 1, 1, 1 };
        rv_t C = { cx1, y1, 0, 1, u1, v1, 1, 1, 1, 1 }, D = { cx0, y1, 0, 1, 0, v1, 1, 1, 1, 1 };
        q[0] = A; q[1] = B; q[2] = C; q[3] = A; q[4] = C; q[5] = D;
    }
    base = vcount;
    memcpy(&vbuf[vpar][vcount], q, sizeof q);
    vcount += 6; bfirst = vcount;

    memset(&t, 0, sizeof t);
    t.format = GCM_TEXTURE_FORMAT_A8R8G8B8 | GCM_TEXTURE_FORMAT_LIN;
    t.mipmap = 1; t.dimension = GCM_TEXTURE_DIMS_2D; t.cubemap = GCM_FALSE; t.remap = 0x0000aae4u;
    t.width = SURF_W; t.height = SURF_H; t.depth = 1;
    t.location = GCM_LOCATION_RSX; t.pitch = SURF_PITCH; t.offset = surf[i].off;
    rsxInvalidateTextureCache(ctx, GCM_INVALIDATE_TEXTURE);
    rsxLoadTexture(ctx, 0, &t);
    rsxTextureControl(ctx, 0, GCM_TRUE, 0 << 8, 12 << 8, GCM_TEXTURE_MAX_ANISO_1);
    rsxTextureFilter(ctx, 0, 0, GCM_TEXTURE_LINEAR, GCM_TEXTURE_LINEAR, GCM_TEXTURE_CONVOLUTION_QUINCUNX);
    rsxTextureWrapMode(ctx, 0, GCM_TEXTURE_CLAMP_TO_EDGE, GCM_TEXTURE_CLAMP_TO_EDGE, GCM_TEXTURE_CLAMP_TO_EDGE, 0, GCM_TEXTURE_ZFUNC_LESS, 0);
    rsxLoadVertexProgram(ctx, vpo, vp_ucode);
    rsxLoadFragmentProgramLocation(ctx, fpo[V_DEC_NOTCC], fp_off[V_DEC_NOTCC], GCM_LOCATION_RSX);
    draw_verts(base, 6);
    cur_sfp = -2;     /* la superficie de dibujo hay que volver a fijarla */
}

static uint32_t cur_disp_off;
void gsr_snapshot(void)
{
    if (snap_done) return;
    blit_to_display(cur_disp_off);
    snap_done = 1;
}

void gsr_set_display(uint32_t disp_off) { cur_disp_off = disp_off; }

void gsr_present(uint32_t disp_off)
{
    cur_disp_off = disp_off;
    if (!snap_done) { blit_to_display(disp_off); snap_done = 1; }
}

void gsr_frame_end(void)
{
    /* tras el flip: limpiar el buffer de dibujo (el juego no lo hace) y pasar al otro anillo de vertices */
    flush();
    if (draw_fbp >= 0) {
        int i = surf_index(draw_fbp);
        if (surf[i].mem) {
            set_surface(draw_fbp, surf[i].off, SURF_PITCH, zoff, SURF_PITCH, draw_w, SURF_H);
            rsxSetScissor(ctx, 0, 0, (uint16_t)draw_w, (uint16_t)SURF_H);
            rsxSetColorMask(ctx, GCM_COLOR_MASK_R | GCM_COLOR_MASK_G | GCM_COLOR_MASK_B | GCM_COLOR_MASK_A);
            rsxSetClearColor(ctx, 0xff000000u);
            rsxClearSurface(ctx, GCM_CLEAR_R | GCM_CLEAR_G | GCM_CLEAR_B | GCM_CLEAR_A);
        }
    }
    cur_sfp = -2;
    snap_done = 0;
    vpar ^= 1; vcount = 0; bfirst = 0;
    frames++;
}

void gsr_stats(char *buf, int n)
{
    snprintf(buf, (size_t)n, "gsr: f=%u prims=%u lotes=%u verts=%u tex nuevas=%u hit=%u descartadas=%u dec=%.1fms drop=%u",
             frames, st_prims, st_batches, st_verts, st_texnew, st_texhit, st_texdrop, (double)st_dec_us / 1000.0, st_drop);
}
