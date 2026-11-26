/* GS (Graphics Synthesizer) de la PS2 por software.
 *
 * Consume paquetes GIF (PATH1 = XGKICK de VU1, PATH2 = VIF1 DIRECT, PATH3 =
 * DMA canal 2), mantiene los registros del GS y su memoria local de 4 MB con
 * la disposicion real de paginas/bloques, y rasteriza en esa memoria.  No es
 * rapido ni exacto al ciclo: sirve para ver lo que dibuja el juego (volcado a
 * PNG) y para validar la cadena VIF1 -> VU1 -> GIF -> GS antes del backend RSX.
 *
 * Solo opera con valores numericos (uint32/float), asi que es igual en x86
 * little-endian y en la PPU big-endian; la memoria local se toca byte a byte.
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "plat.h"
#include "gs_soft.h"
/* el GS puede ejecutarse en otro hilo: su numero de frame viene en cada paquete (ver dma.c) */
uint64_t gs_fno;
#define plat_frames gs_fno

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;

#define VRAM_SIZE (16u << 20)   /* 4 MB de la GS + zona para el buffer progresivo 640x448 */
static u8 vram[VRAM_SIZE] __attribute__((aligned(16)));
static uint32_t ring[24][4]; static int ringn, ringpath[24], cur_path;

int gsw_enabled;            /* procesar paquetes */
int gsw_raster = 1;
int gsw_autoclear = 1;
int gsw_zoff;
int gsw_out720 = 1;       /* volcados en lienzo 1280x720 con barras negras */         /* rasterizar (si no, solo se actualizan registros y transferencias) */
struct gsw_stats gsw_st;

/* ------------------------------------------------------------ tablas ---- */
static const u8 blk32[4][8] = {
    { 0,  1,  4,  5, 16, 17, 20, 21}, { 2,  3,  6,  7, 18, 19, 22, 23},
    { 8,  9, 12, 13, 24, 25, 28, 29}, {10, 11, 14, 15, 26, 27, 30, 31} };
static const u8 blk32z[4][8] = {
    {24, 25, 28, 29,  8,  9, 12, 13}, {26, 27, 30, 31, 10, 11, 14, 15},
    {16, 17, 20, 21,  0,  1,  4,  5}, {18, 19, 22, 23,  2,  3,  6,  7} };
static const u8 blk16[8][4] = {
    { 0,  2,  8, 10}, { 1,  3,  9, 11}, { 4,  6, 12, 14}, { 5,  7, 13, 15},
    {16, 18, 24, 26}, {17, 19, 25, 27}, {20, 22, 28, 30}, {21, 23, 29, 31} };
static const u8 blk16s[8][4] = {
    { 0,  2, 16, 18}, { 1,  3, 17, 19}, { 8, 10, 24, 26}, { 9, 11, 25, 27},
    { 4,  6, 20, 22}, { 5,  7, 21, 23}, {12, 14, 28, 30}, {13, 15, 29, 31} };
static const u8 blk16z[8][4] = {
    {24, 26, 16, 18}, {25, 27, 17, 19}, {28, 30, 20, 22}, {29, 31, 21, 23},
    { 8, 10,  0,  2}, { 9, 11,  1,  3}, {12, 14,  4,  6}, {13, 15,  5,  7} };
static const u8 blk16sz[8][4] = {
    {24, 26,  8, 10}, {25, 27,  9, 11}, {16, 18,  0,  2}, {17, 19,  1,  3},
    {28, 30, 12, 14}, {29, 31, 13, 15}, {20, 22,  4,  6}, {21, 23,  5,  7} };
/* T4 usa la misma tabla de bloques que 16 bits */

/* Columnas de 8 bits: 4 columnas de 4 filas x 16 px dentro del bloque de 16x16.
 * Patron base A (filas 0..3, valores 0..63); la columna c suma 64*c y las
 * impares (1 y 3) tienen la mitad alta intercambiada (^32). */
static const u8 col8_A[4][16] = {
    {  0,  4, 16, 20, 32, 36, 48, 52,  2,  6, 18, 22, 34, 38, 50, 54},
    {  8, 12, 24, 28, 40, 44, 56, 60, 10, 14, 26, 30, 42, 46, 58, 62},
    { 33, 37, 49, 53,  1,  5, 17, 21, 35, 39, 51, 55,  3,  7, 19, 23},
    { 41, 45, 57, 61,  9, 13, 25, 29, 43, 47, 59, 63, 11, 15, 27, 31} };
static inline u32 col8f(int x, int y)
{
    u32 base = col8_A[y & 3][x & 15], c = (u32)(y >> 2) & 3;
    return (c & 1) ? ((base + 64u * c) ^ 32u) : base + 64u * c;
}

/* Columnas de 4 bits (32 x 4 por columna): patron A4 (valores 0..127); la
 * columna c suma 128*c y las impares tienen ^64.  Las filas 0..3 son las
 * del patron A4; el resto se obtiene por regla (analogo al caso de 8 bits). */
static const u16 col4_A[4][32] = {
    {  0,  8, 32, 40, 64, 72, 96,104,  2, 10, 34, 42, 66, 74, 98,106,  4, 12, 36, 44, 68, 76,100,108,  6, 14, 38, 46, 70, 78,102,110},
    { 16, 24, 48, 56, 80, 88,112,120, 18, 26, 50, 58, 82, 90,114,122, 20, 28, 52, 60, 84, 92,116,124, 22, 30, 54, 62, 86, 94,118,126},
    { 65, 73, 97,105,  1,  9, 33, 41, 67, 75, 99,107,  3, 11, 35, 43, 69, 77,101,109,  5, 13, 37, 45, 71, 79,103,111,  7, 15, 39, 47},
    { 81, 89,113,121, 17, 25, 49, 57, 83, 91,115,123, 19, 27, 51, 59, 85, 93,117,125, 21, 29, 53, 61, 87, 95,119,127, 23, 31, 55, 63} };

static inline u32 col32(int x, int y) { return (u32)(((y >> 1) & 3) * 16 + ((x >> 1) & 3) * 4 + (y & 1) * 2 + (x & 1)); }
static inline u32 col16(int x, int y)
{   /* x 0..15, y 0..7 */
    return (u32)(((x & 1) ^ ((y >> 2) & 1)) * 2 + ((x >> 1) & 3) * 8 + (x >> 3) + (y & 1) * 4 + ((y >> 1) & 3) * 32);
}
static inline u32 col4(int x, int y)
{   /* x 0..31, y 0..15 */
    u32 base = col4_A[y & 3][x & 31], c = (u32)(y >> 2) & 3;
    return (c & 1) ? ((base + 128u * c) ^ 64u) : base + 128u * c;
}

/* direcciones: (palabra | halfword | byte | nibble) dentro de la memoria local */
static inline u32 a32(u32 bp, u32 bw, int x, int y, const u8 (*blk)[8])
{
    u32 page = (u32)(y >> 5) * bw + (u32)(x >> 6);
    return bp * 64u + page * 2048u + blk[(y >> 3) & 3][(x >> 3) & 7] * 64u + col32(x & 7, y & 7);
}
static inline u32 a16(u32 bp, u32 bw, int x, int y, const u8 (*blk)[4])
{
    u32 page = (u32)(y >> 6) * bw + (u32)(x >> 6);
    return bp * 128u + page * 4096u + blk[(y >> 3) & 7][(x >> 4) & 3] * 128u + col16(x & 15, y & 7);
}
static inline u32 a8(u32 bp, u32 bw, int x, int y)
{
    u32 pgw = (bw + 1) >> 1; if (!pgw) pgw = 1;
    u32 page = (u32)(y >> 6) * pgw + (u32)(x >> 7);
    return bp * 256u + page * 8192u + blk32[(y >> 4) & 3][(x >> 4) & 7] * 256u + col8f(x & 15, y & 15);
}
static inline u32 a4(u32 bp, u32 bw, int x, int y)
{
    u32 pgw = (bw + 1) >> 1; if (!pgw) pgw = 1;
    u32 page = (u32)(y >> 7) * pgw + (u32)(x >> 7);
    return bp * 512u + page * 16384u + blk16[(y >> 4) & 7][(x >> 5) & 3] * 512u + col4(x & 31, y & 15);
}

static inline u32 ld32(u32 w) { const u8 *p = vram + ((w * 4u) & (VRAM_SIZE - 1)); return p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }
static inline void st32(u32 w, u32 v) { u8 *p = vram + ((w * 4u) & (VRAM_SIZE - 1)); p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24); }
static inline u32 ld16(u32 h) { const u8 *p = vram + ((h * 2u) & (VRAM_SIZE - 1)); return p[0] | (u32)p[1] << 8; }
static inline void st16(u32 h, u32 v) { u8 *p = vram + ((h * 2u) & (VRAM_SIZE - 1)); p[0] = (u8)v; p[1] = (u8)(v >> 8); }

enum { CT32 = 0, CT24 = 1, CT16 = 2, CT16S = 10, T8 = 0x13, T4 = 0x14, T8H = 0x1b, T4HL = 0x24, T4HH = 0x2c,
       Z32 = 0x30, Z24 = 0x31, Z16 = 0x32, Z16S = 0x3a };

static u32 px_get(int psm, u32 bp, u32 bw, int x, int y)
{
    if (!bw) bw = 1;
    switch (psm) {
    case CT32:  return ld32(a32(bp, bw, x, y, blk32));
    case CT24:  return ld32(a32(bp, bw, x, y, blk32)) & 0xffffffu;
    case CT16:  return ld16(a16(bp, bw, x, y, blk16));
    case CT16S: return ld16(a16(bp, bw, x, y, blk16s));
    case T8:    return vram[a8(bp, bw, x, y) & (VRAM_SIZE - 1)];
    case T4:    { u32 n = a4(bp, bw, x, y); u8 b = vram[(n >> 1) & (VRAM_SIZE - 1)]; return (n & 1) ? b >> 4 : b & 15; }
    case T8H:   return ld32(a32(bp, bw, x, y, blk32)) >> 24;
    case T4HL:  return (ld32(a32(bp, bw, x, y, blk32)) >> 24) & 15;
    case T4HH:  return ld32(a32(bp, bw, x, y, blk32)) >> 28;
    case Z32:   return ld32(a32(bp, bw, x, y, blk32z));
    case Z24:   return ld32(a32(bp, bw, x, y, blk32z)) & 0xffffffu;
    case Z16:   return ld16(a16(bp, bw, x, y, blk16z));
    case Z16S:  return ld16(a16(bp, bw, x, y, blk16sz));
    }
    return 0;
}

/* escribe `v` bajo la mascara de bits `wmask` (1 = se escribe) */
static void px_put(int psm, u32 bp, u32 bw, int x, int y, u32 v, u32 wmask)
{
    u32 a, o;
    if (!bw) bw = 1;
    switch (psm) {
    case CT32: case Z32: case CT24: case Z24: case T8H: case T4HL: case T4HH: {
        const u8 (*b)[8] = (psm == Z32 || psm == Z24) ? blk32z : blk32;
        a = a32(bp, bw, x, y, b);
        if (psm == CT24 || psm == Z24) wmask &= 0xffffffu;
        if (psm == T8H) { v <<= 24; wmask = 0xff000000u; }
        else if (psm == T4HL) { v = (v & 15) << 24; wmask = 0x0f000000u; }
        else if (psm == T4HH) { v = (v & 15) << 28; wmask = 0xf0000000u; }
        if (wmask == 0xffffffffu) { st32(a, v); return; }
        o = ld32(a);
        st32(a, (o & ~wmask) | (v & wmask));
        return;
    }
    case CT16: case CT16S: case Z16: case Z16S: {
        a = psm == CT16 ? a16(bp, bw, x, y, blk16) : psm == CT16S ? a16(bp, bw, x, y, blk16s)
          : psm == Z16 ? a16(bp, bw, x, y, blk16z) : a16(bp, bw, x, y, blk16sz);
        wmask &= 0xffffu;
        if (wmask == 0xffffu) { st16(a, v); return; }
        o = ld16(a);
        st16(a, (o & ~wmask) | (v & wmask));
        return;
    }
    case T8:
        a = a8(bp, bw, x, y) & (VRAM_SIZE - 1);
        vram[a] = (u8)v;
        return;
    case T4: {
        u32 n = a4(bp, bw, x, y);
        u8 *p = &vram[(n >> 1) & (VRAM_SIZE - 1)];
        if (n & 1) *p = (u8)((*p & 0x0f) | ((v & 15) << 4)); else *p = (u8)((*p & 0xf0) | (v & 15));
        return;
    }
    }
}


/* relleno de un rectangulo con un valor constante (limpiezas de color y de Z).
   Misma direccion que px_put pero calculando por fila lo que no cambia con x. */
static void fill_rect(int psm, u32 bp, u32 bw, int x0, int x1, int y0, int y1, u32 v, u32 wmask)
{
    if (!bw) bw = 1;
    if (psm == CT32 || psm == Z32 || psm == CT24 || psm == Z24) {
        const u8 (*blk)[8] = (psm == Z32 || psm == Z24) ? blk32z : blk32;
        if (psm == CT24 || psm == Z24) wmask &= 0xffffffu;
        /* bloques de 8x8 completamente cubiertos con valor constante y mascara completa: 64 palabras contiguas */
        int ybs = (y0 + 7) & ~7, ybe = y1 & ~7, xbs = (x0 + 7) & ~7, xbe = x1 & ~7;
        int fast = wmask == 0xffffffffu && ybs < ybe && xbs < xbe;
        if (fast) {
            u32 pw = v;
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
            pw = __builtin_bswap32(v);          /* la VRAM guarda las palabras en little-endian */
#endif
            for (int by = ybs; by < ybe; by += 8) {
                const u8 *br = blk[(by >> 3) & 3];
                for (int bx = xbs; bx < xbe; bx += 8) {
                    u32 a = bp * 64u + (u32)(by >> 5) * bw * 2048u + (u32)(bx >> 6) * 2048u + br[(bx >> 3) & 7] * 64u;
                    u32 *d = (u32 *)(vram + ((a * 4u) & (VRAM_SIZE - 1)));
                    for (int i = 0; i < 64; i++) d[i] = pw;
                }
            }
        }
        for (int y = y0; y < y1; y++) {
            const u8 *br = blk[(y >> 3) & 3];
            u32 rowp = bp * 64u + (u32)(y >> 5) * bw * 2048u + (u32)(((y >> 1) & 3) * 16 + (y & 1) * 2);
            int inrow = fast && y >= ybs && y < ybe;
            for (int x = x0; x < x1; x++) {
                if (inrow && x >= xbs && x < xbe) { x = xbe - 1; continue; }
                u32 a = rowp + (u32)(x >> 6) * 2048u + br[(x >> 3) & 7] * 64u + (u32)(((x >> 1) & 3) * 4 + (x & 1));
                if (wmask == 0xffffffffu) st32(a, v); else st32(a, (ld32(a) & ~wmask) | (v & wmask));
            }
        }
        return;
    }
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) px_put(psm, bp, bw, x, y, v, wmask);
}


/* lee una fila de 640 pixeles de 32 bits (CT32/CT24) calculando por fila lo que no cambia con x */
static void read_row32(u32 bp, u32 bw, int y, u32 *out)
{
    const u8 *br;
    u32 rowp;
    if (!bw) bw = 1;
    br = blk32[(y >> 3) & 3];
    rowp = bp * 64u + (u32)(y >> 5) * bw * 2048u + (u32)(((y >> 1) & 3) * 16 + (y & 1) * 2);
    for (int x = 0; x < 640; x++)
        out[x] = ld32(rowp + (u32)(x >> 6) * 2048u + br[(x >> 3) & 7] * 64u + (u32)(((x >> 1) & 3) * 4 + (x & 1)));
}

/* --------------------------------------------------------- registros ---- */
typedef struct {
    u64 tex0, tex1, clamp, xyoffset, scissor, alpha, test, fba, frame, zbuf;
} ctxregs_t;

static struct {
    u64 prim, rgbaq, st, uv, fog, texa, fogcol, texclut, bitbltbuf, trxpos, trxreg, trxdir;
    u32 q;                               /* RGBAQ.Q (lo pone ST) */
    int colclamp, pabe, dthe;
    ctxregs_t c[2];
} g;

static u32 clut[256];                    /* RGBA8888 (alpha en escala GS 0..128..255) */
#ifdef CVS2_GS_RSX
#include "gs_rsx.h"
static u32 clut_gen = 1, wr_gen = 1, page_gen[1024];
static int nocache;   /* CVS2_NOCACHE=1: sin caches (A/B) */
static u32 clut_slot_gen[16];
static inline void clut_set(int e, u32 v) { if (clut[e] != v) { clut[e] = v; clut_gen++; clut_slot_gen[(e >> 4) & 15]++; } }
#else
static inline void clut_set(int e, u32 v) { clut[e] = v; }
#endif

/* vertice en cola */
typedef struct { float x, y; u32 z; float r, g, b, a, s, t, q, u, v; } vtx_t;
static vtx_t vq[3];
static int vqn;

/* frame de dibujo mas reciente (para el volcado) */
static struct { u32 fbp, fbw, psm; int valid, hires; } lastfb;
int gsw_progressive = 1;   /* dibuja los campos 640x224 a 640x448 (Y x2 en el rasterizador) */
#define HIRES_BASE 512     /* primera pagina (8 KB) tras los 4 MB de VRAM de la GS */
static inline int hires_of(int k);

static inline u64 bits(u64 v, int lo, int n) { return (v >> lo) & (n == 64 ? ~0ull : ((1ull << n) - 1)); }

/* ---- CLUT ---- */
static u32 conv16(u32 v, int tcc_alpha_mode_dummy)
{
    (void)tcc_alpha_mode_dummy;
    u32 r = (v & 31) << 3, gg = ((v >> 5) & 31) << 3, b = ((v >> 10) & 31) << 3;
    u32 a = (v & 0x8000) ? (u32)bits(g.texa, 32, 8) : (u32)bits(g.texa, 0, 8);
    if ((g.texa >> 15 & 1) && (v & 0x7fff) == 0) a = 0;
    return r | gg << 8 | b << 16 | a << 24;
}

static void clut_load(u64 tex0)
{
    int psm = (int)bits(tex0, 20, 6);
    u32 cbp = (u32)bits(tex0, 37, 14), cpsm = (u32)bits(tex0, 51, 4), csm = (u32)bits(tex0, 55, 1), csa = (u32)bits(tex0, 56, 5);
    int n = (psm == T4 || psm == T4HL || psm == T4HH) ? 16 : 256;
    int base = (n == 16) ? (int)csa * 16 : 0;
    if (!(psm == T8 || psm == T8H || n == 16)) return;
#ifdef CVS2_GS_RSX
    {   /* misma peticion y origen sin tocar desde la ultima carga de esa franja: la paleta ya esta
         * (el juego recarga la misma muchas veces por frame). Franjas: 16 de 16 colores y 1 de 256, que se invalidan entre si. */
        typedef struct { int ok; u32 cbp, cpsm, csm, csa; u64 texa, texclut; u32 gen; } cl_t;
        static cl_t slot[17];
        cl_t *l = n == 16 ? &slot[csa & 15] : &slot[16];
        u32 pg = cbp / 32, gen = page_gen[pg > 1023 ? 1023 : pg], gen2 = page_gen[pg + 1 > 1023 ? 1023 : pg + 1];
        if (gen2 > gen) gen = gen2;
        if (l->ok && l->cbp == cbp && l->cpsm == cpsm && l->csm == csm && l->csa == csa &&
            l->texa == g.texa && l->gen == gen && (csm == 0 || l->texclut == g.texclut)) {
            static int chk = -1; static unsigned nskip, nbad;
            if (chk < 0) { const char *e = getenv("CVS2_CLUTCHK"); chk = e && *e && *e != '0'; }
            if (!chk) return;
            {   /* verificacion: se hace la carga completa y se comprueba que la paleta no cambia */
                u32 keep[256]; memcpy(keep, clut, sizeof keep);
                l->ok = 0; clut_load(tex0);
                nskip++;
                if (memcmp(keep, clut, sizeof keep)) { nbad++; plat_log("clutchk: DIFERENCIA n=%d cbp=%u csa=%u (%u malas de %u)", n, cbp, csa, nbad, nskip); }
                else if ((nskip & 4095) == 0) plat_log("clutchk: %u omisiones verificadas, %u distintas", nskip, nbad);
                return;
            }
        }
        if (n == 16) slot[16].ok = 0; else for (int k = 0; k < 16; k++) slot[k].ok = 0;
        l->ok = 1; l->cbp = cbp; l->cpsm = cpsm; l->csm = csm; l->csa = csa; l->texa = g.texa; l->texclut = g.texclut; l->gen = gen;
    }
#endif
    for (int i = 0; i < n; i++) {
        int e = base + i, x, y;
        if (e > 255) break;
        if (csm == 0) {                           /* CSM1: bits 3 y 4 intercambiados */
            int i2 = (e & 0xe7) | ((e & 8) << 1) | ((e & 16) >> 1);
            x = i2 & 15; y = i2 >> 4;
        } else {                                  /* CSM2: lineal con TEXCLUT */
            int cbw = (int)bits(g.texclut, 0, 6), cou = (int)bits(g.texclut, 6, 6) * 16, cov = (int)bits(g.texclut, 12, 10);
            x = cou + e; y = cov; (void)cbw;
        }
        if (cpsm == CT32 || cpsm == CT24) {
            u32 v = px_get(CT32, cbp, 1, x, y);
            if (cpsm == CT24) { v &= 0xffffffu; u32 a = (u32)bits(g.texa, 0, 8); if ((g.texa >> 15 & 1) && v == 0) a = 0; v |= a << 24; }
            clut_set(e, v);
        } else {
            clut_set(e, conv16(px_get(cpsm == CT16S ? CT16S : CT16, cbp, 1, x, y), 0));
        }
    }
}

#ifdef CVS2_GS_RSX
/* paginas de VRAM (8 KB) que cubre un rectangulo: se marcan al subir/copiar y se consultan al cachear texturas */
static void pages_span(u32 bp, u32 bw, int psm, int y, int h, u32 *p0, u32 *p1)
{
    int pw = 64, ph = 32;
    u32 ppr, rows, first, last;
    switch (psm) {
    case CT16: case CT16S: case Z16: case Z16S: pw = 64; ph = 64; break;
    case T8: pw = 128; ph = 64; break;
    case T4: pw = 128; ph = 128; break;
    default: break;
    }
    ppr = ((bw ? bw : 1) * 64u + (u32)pw - 1) / (u32)pw;
    rows = ((u32)(y + h) + (u32)ph - 1) / (u32)ph;
    first = bp / 32; last = first + ppr * rows + 1;
    if (first > 1023) first = 1023;
    if (last > 1024) last = 1024;
    *p0 = first; *p1 = last;
}
static void mark_pages(u32 bp, u32 bw, int psm, int y, int h)
{
    u32 a, b, i;
    pages_span(bp, bw, psm, y, h, &a, &b);
    wr_gen++;
    for (i = a; i < b; i++) page_gen[i] = wr_gen;
}
/* generacion maxima de las paginas que ocupa la textura: huella ajustada (por bloques de 256 B) */
static u32 span_gen(u32 bp, u32 bw, int psm, int tw, int th)
{
    int bpp = 32;
    u32 width = (u32)tw, blocks, a, b, i, m = 0;
    switch (psm) {
    case CT16: case CT16S: case Z16: case Z16S: bpp = 16; break;
    case T8: bpp = 8; break;
    case T4: bpp = 4; break;
    default: break;
    }
    if (bw * 64u > width) width = bw * 64u;
    blocks = (width * (u32)th * (u32)bpp + 2047u) / 2048u; if (blocks < 1) blocks = 1;
    a = bp / 32; b = (bp + blocks - 1) / 32 + 1;
    if (a > 1023) a = 1023;
    if (b > 1024) b = 1024;
    for (i = a; i < b; i++) if (page_gen[i] > m) m = page_gen[i];
    return m;
}
/* huella del contenido de la paleta que usa la textura (16 o 256 entradas), cacheada por generacion de carga */
static u32 clut_hash_for(int psm, u64 tex0)
{
    /* cache por franja: 16 de 16 colores (clave: generacion de esa franja) y una de 256 (clave: generacion global) */
    static struct { u32 gen, h; } c16[16], c256;
    u32 i, h = 2166136261u;
    if (psm == T4 || psm == T4HL || psm == T4HH) {
        u32 csa = (u32)bits(tex0, 56, 5) & 15u, g16 = clut_slot_gen[csa] + 1u;
        if (!nocache && c16[csa].gen == g16) return c16[csa].h;
        for (i = 0; i < 16; i++) { h ^= clut[csa * 16u + i]; h *= 16777619u; }
        if (!h) h = 1;
        c16[csa].gen = g16; c16[csa].h = h;
        return h;
    }
    if (!nocache && c256.gen == clut_gen + 1u) return c256.h;
    for (i = 0; i < 256; i++) { h ^= clut[i]; h *= 16777619u; }
    if (!h) h = 1;
    c256.gen = clut_gen + 1u; c256.h = h;
    return h;
}
#define MARK_PAGES(bp, bw, psm, y, h) mark_pages(bp, bw, psm, y, h)
#else
#define MARK_PAGES(bp, bw, psm, y, h) ((void)0)
#endif

/* ---- transferencias ---- */
static struct {
    int active, dpsm, x, y, sx, sy0, rrw, rrh, remaining;
    u32 dbp, dbw;
    u32 acc; int accn;
} tr;

static void tr_start(void)
{
    tr.dbp = (u32)bits(g.bitbltbuf, 32, 14);
    tr.dbw = (u32)bits(g.bitbltbuf, 48, 6);
    tr.dpsm = (int)bits(g.bitbltbuf, 56, 6);
    tr.sx = (int)bits(g.trxpos, 32, 11);
    tr.y = (int)bits(g.trxpos, 48, 11); tr.sy0 = tr.y;
    tr.x = tr.sx;
    tr.rrw = (int)bits(g.trxreg, 0, 12);
    tr.rrh = (int)bits(g.trxreg, 32, 12);
    if (!tr.rrw) tr.rrw = 4096;
    if (!tr.rrh) tr.rrh = 4096;
    tr.remaining = tr.rrw * tr.rrh;
    MARK_PAGES(tr.dbp, tr.dbw, tr.dpsm, tr.y, tr.rrh);
    tr.acc = 0; tr.accn = 0;
    tr.active = 1;
    gsw_st.uploads++;
    { static int d; if (d++ < 40) plat_log("gs: upload dbp=%x dbw=%d psm=%x pos=%d,%d size=%dx%d\n", tr.dbp, tr.dbw, tr.dpsm, tr.sx, tr.y, tr.rrw, tr.rrh); }
}

static int slow_upload = -1;      /* CVS2_SLOWUPLOAD=1: camino original (verificacion A/B) */
static inline int slow_up(void)
{
    if (slow_upload < 0) { const char *e = getenv("CVS2_SLOWUPLOAD"); slow_upload = e && *e && *e != '0'; }
    return slow_upload;
}
static void tr_pixel(u32 v)
{
    if (!tr.active) return;
    if (slow_up()) px_put(tr.dpsm, tr.dbp, tr.dbw, tr.x, tr.y, v, 0xffffffffu);
    else {   /* escritura directa de los formatos habituales (mascara completa); el resto pasa por px_put */
        const u32 bw = tr.dbw ? tr.dbw : 1;
        switch (tr.dpsm) {
        case CT32: st32(a32(tr.dbp, bw, tr.x, tr.y, blk32), v); break;
        case Z32:  st32(a32(tr.dbp, bw, tr.x, tr.y, blk32z), v); break;
        case CT16: st16(a16(tr.dbp, bw, tr.x, tr.y, blk16), v); break;
        case CT16S: st16(a16(tr.dbp, bw, tr.x, tr.y, blk16s), v); break;
        case T8: vram[a8(tr.dbp, bw, tr.x, tr.y) & (VRAM_SIZE - 1)] = (u8)v; break;
        default: px_put(tr.dpsm, tr.dbp, tr.dbw, tr.x, tr.y, v, 0xffffffffu); break;
        }
    }
    gsw_st.upload_px++;
    if (++tr.x >= tr.sx + tr.rrw) { tr.x = tr.sx; tr.y++; }
    if (--tr.remaining <= 0) { tr.active = 0; MARK_PAGES(tr.dbp, tr.dbw, tr.dpsm, tr.sy0, tr.rrh); }   /* marca otra vez al terminar: una textura decodificada a mitad de subida no debe quedar vigente */
}

static void tr_byte(u8 b)
{
    switch (tr.dpsm) {
    case CT32: case Z32: tr.acc |= (u32)b << (8 * tr.accn);
        if (++tr.accn == 4) { tr_pixel(tr.acc); tr.acc = 0; tr.accn = 0; } break;
    case CT24: case Z24: tr.acc |= (u32)b << (8 * tr.accn);
        if (++tr.accn == 3) { tr_pixel(tr.acc); tr.acc = 0; tr.accn = 0; } break;
    case CT16: case CT16S: case Z16: case Z16S: tr.acc |= (u32)b << (8 * tr.accn);
        if (++tr.accn == 2) { tr_pixel(tr.acc); tr.acc = 0; tr.accn = 0; } break;
    case T8: case T8H: tr_pixel(b); break;
    case T4: case T4HL: case T4HH: tr_pixel(b & 15); tr_pixel(b >> 4); break;
    default: tr.active = 0; break;
    }
}

static void image_words(const u32 *w, int n)
{
    int i;
    if (tr.active && tr.accn == 0 && !slow_up()) {        /* alineado: se procesa por palabra en vez de por byte */
        switch (tr.dpsm) {
        case CT32: case Z32:
            for (i = 0; i < n && tr.active; i++) tr_pixel(w[i]);
            return;
        case CT16: case CT16S: case Z16: case Z16S:
            for (i = 0; i < n && tr.active; i++) { u32 v = w[i]; tr_pixel(v & 0xffffu); tr_pixel(v >> 16); }
            return;
        case T8: case T8H:
            for (i = 0; i < n && tr.active; i++) { u32 v = w[i]; tr_pixel(v & 255u); tr_pixel((v >> 8) & 255u); tr_pixel((v >> 16) & 255u); tr_pixel(v >> 24); }
            return;
        case T4: case T4HL: case T4HH:
            for (i = 0; i < n && tr.active; i++) {
                u32 v = w[i];
                for (int k = 0; k < 8; k++) tr_pixel((v >> (4 * k)) & 15u);
            }
            return;
        default: break;
        }
    }
    for (i = 0; i < n && tr.active; i++) {
        u32 v = w[i];
        tr_byte((u8)v); tr_byte((u8)(v >> 8)); tr_byte((u8)(v >> 16)); tr_byte((u8)(v >> 24));
    }
}

static void trx_local_copy(void)
{
    u32 sbp = (u32)bits(g.bitbltbuf, 0, 14), sbw = (u32)bits(g.bitbltbuf, 16, 6);
    int spsm = (int)bits(g.bitbltbuf, 24, 6);
    u32 dbp = (u32)bits(g.bitbltbuf, 32, 14), dbw = (u32)bits(g.bitbltbuf, 48, 6);
    int dpsm = (int)bits(g.bitbltbuf, 56, 6);
    int ssax = (int)bits(g.trxpos, 0, 11), ssay = (int)bits(g.trxpos, 16, 11);
    int dsax = (int)bits(g.trxpos, 32, 11), dsay = (int)bits(g.trxpos, 48, 11);
    int w = (int)bits(g.trxreg, 0, 12), h = (int)bits(g.trxreg, 32, 12);
    gsw_st.copies++;
    MARK_PAGES(dbp, dbw, dpsm, dsay, h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            px_put(dpsm, dbp, dbw, dsax + x, dsay + y, px_get(spsm, sbp, sbw, ssax + x, ssay + y), 0xffffffffu);
}

/* ---------------------------------------------------------- textura ---- */
typedef struct { int r, g, b, a; } rgba_t;

/* ------------------------------------------------------- rasterizado ---- */
static inline float fclampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

typedef struct {
    int tme, abe, fst, iip;
    u64 tex0, tex1, clamp, alpha, test, frame, zbuf;
    int scx0, scx1, scy0, scy1;
    int fbp, fbw, fpsm; u32 fbmsk;
    u32 zbp, zpsm, zmsk;
    int ate, atst, aref, afail, zte, ztst, date;
    int tcc, tfx, bilinear;
    int fba, ys;
    int bA, bB, bC, bD, bfix, texa_ck, texa_a0;
    u32 tbp, tbw; int tpsm, tw, th, wms, wmt, minu, maxu, minv, maxv;
} drawctx_t;

static drawctx_t dc;
static unsigned ptype_dummy_;
static unsigned ptype[8], tri_zero;

static inline rgba_t tex_texel(int iu, int iv)
{
    u32 raw;
    rgba_t o;
    switch (dc.wms) {
    case 0: iu &= dc.tw - 1; break;
    case 1: iu = iu < 0 ? 0 : iu > dc.tw - 1 ? dc.tw - 1 : iu; break;
    case 2: iu = iu < dc.minu ? dc.minu : iu > dc.maxu ? dc.maxu : iu; break;
    default: iu = (iu & dc.minu) | dc.maxu; break;
    }
    switch (dc.wmt) {
    case 0: iv &= dc.th - 1; break;
    case 1: iv = iv < 0 ? 0 : iv > dc.th - 1 ? dc.th - 1 : iv; break;
    case 2: iv = iv < dc.minv ? dc.minv : iv > dc.maxv ? dc.maxv : iv; break;
    default: iv = (iv & dc.minv) | dc.maxv; break;
    }
    raw = px_get(dc.tpsm, dc.tbp, dc.tbw, iu, iv);
    switch (dc.tpsm) {
    case CT32: o.r = raw & 255; o.g = raw >> 8 & 255; o.b = raw >> 16 & 255; o.a = raw >> 24; break;
    case CT24: o.r = raw & 255; o.g = raw >> 8 & 255; o.b = raw >> 16 & 255;
        o.a = dc.texa_ck && raw == 0 ? 0 : dc.texa_a0; break;
    case CT16: case CT16S: { u32 c = conv16(raw, 0); o.r = c & 255; o.g = c >> 8 & 255; o.b = c >> 16 & 255; o.a = c >> 24; break; }
    default: { u32 c = clut[raw & 255];  o.r = c & 255; o.g = c >> 8 & 255; o.b = c >> 16 & 255; o.a = c >> 24; break; }
    }
    return o;
}



static inline int hires_of(int k)
{
    const ctxregs_t *c = &g.c[k];
    return gsw_progressive && bits(c->frame, 16, 6) == 10 && bits(c->scissor, 48, 11) < 256;
}

static int nocache = -1;
static u32 ctx_ver = 1, setup_ver;   /* ctx_ver sube al escribir registros de estado; setup_ver = version con que se armo dc */
static void setup_ctx(void)
{
    if (nocache < 0) { const char *e = getenv("CVS2_NOCACHE"); nocache = e && *e && *e != '0'; }
    if (!nocache && setup_ver == ctx_ver) return;
    setup_ver = ctx_ver;
    int k = (int)bits(g.prim, 9, 1);
    const ctxregs_t *c = &g.c[k];
    dc.tme = (int)bits(g.prim, 4, 1); dc.abe = (int)bits(g.prim, 6, 1);
    dc.fst = (int)bits(g.prim, 8, 1); dc.iip = (int)bits(g.prim, 3, 1);
    dc.tex0 = c->tex0; dc.tex1 = c->tex1; dc.clamp = c->clamp; dc.alpha = c->alpha; dc.test = c->test;
    dc.frame = c->frame; dc.zbuf = c->zbuf;
    dc.scx0 = (int)bits(c->scissor, 0, 11); dc.scx1 = (int)bits(c->scissor, 16, 11);
    dc.scy0 = (int)bits(c->scissor, 32, 11); dc.scy1 = (int)bits(c->scissor, 48, 11);
    dc.fbp = (int)bits(c->frame, 0, 9); dc.fbw = (int)bits(c->frame, 16, 6); dc.fpsm = (int)bits(c->frame, 24, 6);
    dc.fbmsk = (u32)bits(c->frame, 32, 32);
    dc.zbp = (u32)bits(c->zbuf, 0, 9); dc.zpsm = 0x30 | (u32)bits(c->zbuf, 24, 4); dc.zmsk = (u32)bits(c->zbuf, 32, 1);
    dc.ate = (int)bits(c->test, 0, 1); dc.atst = (int)bits(c->test, 1, 3); dc.aref = (int)bits(c->test, 4, 8);
    dc.afail = (int)bits(c->test, 12, 2); dc.date = (int)bits(c->test, 14, 1);
    dc.zte = (int)bits(c->test, 16, 1); dc.ztst = (int)bits(c->test, 17, 2);
    dc.tcc = (int)bits(c->tex0, 34, 1); dc.tfx = (int)bits(c->tex0, 35, 2);
    dc.bilinear = bits(c->tex1, 5, 1) != 0 || bits(c->tex1, 6, 3) & 1;
    dc.fba = (int)bits(c->fba, 0, 1);
    dc.bA = (int)bits(dc.alpha, 0, 2); dc.bB = (int)bits(dc.alpha, 2, 2); dc.bC = (int)bits(dc.alpha, 4, 2);
    dc.bD = (int)bits(dc.alpha, 6, 2); dc.bfix = (int)bits(dc.alpha, 32, 8);
    dc.texa_ck = (int)(g.texa >> 15 & 1); dc.texa_a0 = (int)bits(g.texa, 0, 8);
    dc.tbp = (u32)bits(dc.tex0, 0, 14); dc.tbw = (u32)bits(dc.tex0, 14, 6); dc.tpsm = (int)bits(dc.tex0, 20, 6);
    dc.tw = 1 << bits(dc.tex0, 26, 4); dc.th = 1 << bits(dc.tex0, 30, 4);
    dc.wms = (int)bits(dc.clamp, 0, 2); dc.wmt = (int)bits(dc.clamp, 2, 2);
    dc.minu = (int)bits(dc.clamp, 4, 10); dc.maxu = (int)bits(dc.clamp, 14, 10);
    dc.minv = (int)bits(dc.clamp, 24, 10); dc.maxv = (int)bits(dc.clamp, 34, 10);
    dc.ys = hires_of(k) ? 2 : 1;
    if (dc.ys == 2) {
        dc.fbp = HIRES_BASE + 2 * dc.fbp; dc.zbp = (u32)(HIRES_BASE + 2 * (int)dc.zbp);
        dc.scy0 *= 2; dc.scy1 = (dc.scy1 + 1) * 2 - 1;
    }
    lastfb.fbp = (u32)dc.fbp; lastfb.fbw = (u32)dc.fbw; lastfb.psm = (u32)dc.fpsm; lastfb.valid = 1; lastfb.hires = dc.ys == 2;
}

static inline int clamp255(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

int gsw_texfilter = 1;   /* 1 = bilinear de textura segun TEX1 (como la GS) */
static void fragment(int x, int y, u32 z, float fr, float fg, float fb, float fa, float tu, float tv)
{
    int r = (int)(fr + 0.5f), gg = (int)(fg + 0.5f), b = (int)(fb + 0.5f), a = (int)(fa + 0.5f);
    u32 fbp = (u32)dc.fbp * 32u, zbp = dc.zbp * 32u;
    int fpsm = dc.fpsm;
    u32 dst = 0;
    int dr, dg, db, da;
    int wr_fb = 1, wr_z = 1;

    if (x < dc.scx0 || x > dc.scx1 || y < dc.scy0 || y > dc.scy1) return;
    r = clamp255(r); gg = clamp255(gg); b = clamp255(b); a = a < 0 ? 0 : a > 255 ? 255 : a;

    if (dc.tme) {
        rgba_t t;
        int iu = (int)floorf(tu), iv = (int)floorf(tv);
        if (dc.bilinear && gsw_texfilter) {
            /* GS: interpolacion bilineal de los 4 texels mas cercanos (tras el CLUT); tu,tv estan en el centro del pixel */
            float fu = tu - 0.5f, fv = tv - 0.5f;
            int u0 = (int)floorf(fu), v0 = (int)floorf(fv);
            int wu = (int)((fu - (float)u0) * 256.0f), wv = (int)((fv - (float)v0) * 256.0f);
            if (wu == 0 && wv == 0) t = tex_texel(u0, v0); else {
            rgba_t a = tex_texel(u0, v0), b = tex_texel(u0 + 1, v0);
            rgba_t c = tex_texel(u0, v0 + 1), d = tex_texel(u0 + 1, v0 + 1);
            t.r = (((a.r * (256 - wu) + b.r * wu) * (256 - wv) + (c.r * (256 - wu) + d.r * wu) * wv) >> 16);
            t.g = (((a.g * (256 - wu) + b.g * wu) * (256 - wv) + (c.g * (256 - wu) + d.g * wu) * wv) >> 16);
            t.b = (((a.b * (256 - wu) + b.b * wu) * (256 - wv) + (c.b * (256 - wu) + d.b * wu) * wv) >> 16);
            t.a = (((a.a * (256 - wu) + b.a * wu) * (256 - wv) + (c.a * (256 - wu) + d.a * wu) * wv) >> 16);
            }
        } else
        t = tex_texel(iu, iv);
        switch (dc.tfx) {
        case 0:  /* MODULATE */
            r = clamp255((t.r * r) >> 7); gg = clamp255((t.g * gg) >> 7); b = clamp255((t.b * b) >> 7);
            a = dc.tcc ? clamp255((t.a * a) >> 7) : a; break;
        case 1:  /* DECAL */
            r = t.r; gg = t.g; b = t.b; if (dc.tcc) a = t.a; break;
        case 2:  /* HIGHLIGHT */
            r = clamp255(((t.r * r) >> 7) + a); gg = clamp255(((t.g * gg) >> 7) + a); b = clamp255(((t.b * b) >> 7) + a);
            a = dc.tcc ? clamp255(t.a + a) : a; break;
        default: /* HIGHLIGHT2 */
            r = clamp255(((t.r * r) >> 7) + a); gg = clamp255(((t.g * gg) >> 7) + a); b = clamp255(((t.b * b) >> 7) + a);
            if (dc.tcc) a = t.a; break;
        }
    }

    /* alpha test */
    if (dc.ate) {
        int pass;
        switch (dc.atst) {
        case 0: pass = 0; break;
        case 1: pass = 1; break;
        case 2: pass = a < dc.aref; break;
        case 3: pass = a <= dc.aref; break;
        case 4: pass = a == dc.aref; break;
        case 5: pass = a >= dc.aref; break;
        case 6: pass = a > dc.aref; break;
        default: pass = a != dc.aref; break;
        }
        if (!pass) {
            switch (dc.afail) {
            case 0: return;                          /* KEEP */
            case 1: wr_z = 0; break;                 /* FB_ONLY */
            case 2: wr_fb = 0; break;                /* ZB_ONLY */
            default: wr_z = 0; break;                /* RGB_ONLY */
            }
        }
    }

    /* prueba de profundidad */
    if (dc.zte) {
        u32 zold = px_get((int)dc.zpsm, zbp, (u32)dc.fbw, x, y), zn = z;
        int pass;
        if (dc.zpsm == Z24) zn &= 0xffffffu; else if (dc.zpsm == Z16 || dc.zpsm == Z16S) zn &= 0xffffu;
        switch (dc.ztst) { case 0: pass = 0; break; case 1: pass = 1; break; case 2: pass = zn >= zold; break; default: pass = zn > zold; break; }
        if (gsw_zoff) pass = 1;
        if (!pass) return;
        z = zn;
    }

    /* mezcla */
    dst = px_get(fpsm, fbp, (u32)dc.fbw, x, y);
    if (fpsm == CT16 || fpsm == CT16S) { dr = (int)((dst & 31) << 3); dg = (int)(((dst >> 5) & 31) << 3); db = (int)(((dst >> 10) & 31) << 3); da = (dst & 0x8000) ? 128 : 0; }
    else { dr = (int)(dst & 255); dg = (int)((dst >> 8) & 255); db = (int)((dst >> 16) & 255); da = (fpsm == CT24) ? 128 : (int)(dst >> 24); }
    if (dc.abe && !(g.pabe && a < 128)) {
        int A = dc.bA, B = dc.bB, C = dc.bC, D = dc.bD, fix = dc.bfix;
        int sv[3] = { r, gg, b }, dv[3] = { dr, dg, db }, ov[3];
        int cc = C == 0 ? a : C == 1 ? da : fix;
        for (int i = 0; i < 3; i++) {
            int va = A == 0 ? sv[i] : A == 1 ? dv[i] : 0;
            int vb = B == 0 ? sv[i] : B == 1 ? dv[i] : 0;
            int vd = D == 0 ? sv[i] : D == 1 ? dv[i] : 0;
            int o = (((va - vb) * cc) >> 7) + vd;
            ov[i] = g.colclamp ? clamp255(o) : (o & 255);
        }
        r = ov[0]; gg = ov[1]; b = ov[2];
    }

    if (wr_fb) {
        u32 pix, wm = ~dc.fbmsk;
        if (fpsm == CT16 || fpsm == CT16S) {
            pix = (u32)((r >> 3) | ((gg >> 3) << 5) | ((b >> 3) << 10) | ((a >= 128 || dc.fba) ? 0x8000 : 0));
            wm &= 0xffffu;
        } else {
            pix = (u32)(r | gg << 8 | b << 16 | ((u32)(dc.fba ? (a | 0x80) : a) << 24));
        }
        px_put(fpsm, fbp, (u32)dc.fbw, x, y, pix, wm);
        gsw_st.pixels++;
    }
    if (wr_z && dc.zte && !dc.zmsk) px_put((int)dc.zpsm, zbp, (u32)dc.fbw, x, y, z, 0xffffffffu);
}

/* coordenadas de textura de un vertice */
static void vtx_uv(const vtx_t *v, float *u, float *w)
{
    int tw = 1 << bits(dc.tex0, 26, 4), th = 1 << bits(dc.tex0, 30, 4);
    if (dc.fst) { *u = v->u; *w = v->v; }
    else { float q = v->q != 0.0f ? v->q : 1.0f; *u = v->s / q * (float)tw; *w = v->t / q * (float)th; }
}

int gsw_dump_tex(const char *path);

/* perfilador por categorias (solo PPU): ticks del timebase */
uint64_t prof_cat[8];     /* 0 instantanea, 1 sprite liso, 2 sprite con textura, 3 triangulos, 4 get_frame, 5 autoclear, 6 subidas/copias */
#ifdef __PPU__
static inline uint64_t ptb(void) { uint64_t t; __asm__ volatile ("mftb %0" : "=r"(t)); return t; }
#define PROF_BEGIN() uint64_t _pt0 = ptb()
#define PROF_END(c) (prof_cat[c] += ptb() - _pt0)
#else
#define PROF_BEGIN() (void)0
#define PROF_END(c) (void)0
#endif

/* El EE limpia el framebuffer a negro (sprite opaco a pantalla completa) DESPUES de dibujar la escena y el GS real
   ya la ha mostrado; este GS es sincrono, asi que se guarda una copia antes de ese clear y se muestra esa. */
static u32 snap[640 * 448]; static int snap_valid, snap_h; static unsigned long long snap_px_mark;
static void take_snapshot(void)
{
    PROF_BEGIN();
    int h = lastfb.hires ? 448 : 224;
    if (lastfb.psm == CT32 || lastfb.psm == CT24) for (int y = 0; y < h; y++) read_row32(lastfb.fbp * 32u, lastfb.fbw, y, snap + y * 640);
    else for (int y = 0; y < h; y++) for (int x = 0; x < 640; x++) snap[y * 640 + x] = px_get((int)lastfb.psm, lastfb.fbp * 32u, lastfb.fbw, x, y);
    snap_valid = 1; snap_h = h;
    PROF_END(0);
}
static void draw_sprite(const vtx_t *a, const vtx_t *b)
{
    if (!dc.tme && !dc.abe && dc.fbmsk == 0 && lastfb.valid && a->x <= 0 && b->x >= 639 && a->y <= 0 && b->y >= (float)(lastfb.hires ? 447 : 223) &&
        !(dc.ate && dc.atst == 7 && dc.afail == 2) && gsw_st.pixels - snap_px_mark > 20000) {
        take_snapshot(); snap_px_mark = gsw_st.pixels;
    }
    { extern uint64_t plat_frames; static int d; float w_ = fabsf(b->x - a->x), h_ = fabsf(b->y - a->y); if (dc.tme && w_ < 8 && h_ > 100 && d++ < 6) { extern uint32_t vif_src_end; { extern void dma_dump_before(uint32_t, int); if (d == 1) { extern uint32_t dma_peek(uint32_t); static const uint32_t ad[] = {0x45f15c, 0x45f160, 0x45f154, 0x45f158, 0x45edf0, 0x45edd0}; for (int q = 0; q < 6; q++) { union { uint32_t u; float f; } c; c.u = dma_peek(ad[q]); plat_log("GLOB [%06x] = %08x (%g / %d)\n", ad[q], c.u, c.f, (int)c.u); } } } plat_log("STRIPE src_end=%08x path=%d f=%llu (%g,%g)-(%g,%g) tex0=%llx st(%g,%g,%g)-(%g,%g,%g) rgba=%g,%g,%g,%g\n", vif_src_end, cur_path, (unsigned long long)plat_frames, a->x, a->y, b->x, b->y, (unsigned long long)dc.tex0, a->s, a->t, a->q, b->s, b->t, b->q, b->r, b->g, b->b, b->a); } }
    float x0 = a->x < b->x ? a->x : b->x, x1 = a->x < b->x ? b->x : a->x;
    float y0 = a->y < b->y ? a->y : b->y, y1 = a->y < b->y ? b->y : a->y;
    int ix0 = (int)floorf(x0 + 0.5f), ix1 = (int)floorf(x1 + 0.5f), iy0 = (int)floorf(y0 + 0.5f), iy1 = (int)floorf(y1 + 0.5f);
    float ua, va, ub, vb;
    vtx_uv(a, &ua, &va); vtx_uv(b, &ub, &vb);
    float dx = b->x - a->x, dy = b->y - a->y;
    if (ix0 < dc.scx0) ix0 = dc.scx0;
    if (iy0 < dc.scy0) iy0 = dc.scy0;
    if (ix1 > dc.scx1 + 1) ix1 = dc.scx1 + 1;
    if (iy1 > dc.scy1 + 1) iy1 = dc.scy1 + 1;
    if (!dc.tme && !dc.abe && (!dc.zte || dc.ztst == 1) && ix1 > ix0 && iy1 > iy0) {
        /* sprite liso (sin textura ni mezcla, z siempre pasa): el resultado es el mismo en todos los
           pixeles; se decide una vez (como fragment) y se rellena */
        int r = clamp255((int)(b->r + 0.5f)), gg = clamp255((int)(b->g + 0.5f)), bl = clamp255((int)(b->b + 0.5f));
        int al = (int)(b->a + 0.5f); al = al < 0 ? 0 : al > 255 ? 255 : al;
        int wr_fb = 1, wr_z = 1, dead = 0;
        if (dc.ate) {
            int pass;
            switch (dc.atst) {
            case 0: pass = 0; break; case 1: pass = 1; break;
            case 2: pass = al < dc.aref; break; case 3: pass = al <= dc.aref; break;
            case 4: pass = al == dc.aref; break; case 5: pass = al >= dc.aref; break;
            case 6: pass = al > dc.aref; break; default: pass = al != dc.aref; break;
            }
            if (!pass) switch (dc.afail) { case 0: dead = 1; break; case 1: wr_z = 0; break; case 2: wr_fb = 0; break; default: wr_z = 0; break; }
        }
        if (!dead) {
            u32 fbp = (u32)dc.fbp * 32u, zbp = dc.zbp * 32u;
            u32 zn = b->z;
            if (dc.zpsm == Z24) zn &= 0xffffffu; else if (dc.zpsm == Z16 || dc.zpsm == Z16S) zn &= 0xffffu;
            if (wr_fb) {
                u32 pix, wm = ~dc.fbmsk;
                if (dc.fpsm == CT16 || dc.fpsm == CT16S) {
                    pix = (u32)((r >> 3) | ((gg >> 3) << 5) | ((bl >> 3) << 10) | ((al >= 128 || dc.fba) ? 0x8000 : 0)); wm &= 0xffffu;
                } else pix = (u32)(r | gg << 8 | bl << 16 | ((u32)(dc.fba ? (al | 0x80) : al) << 24));
                fill_rect(dc.fpsm, fbp, (u32)dc.fbw, ix0, ix1, iy0, iy1, pix, wm);
                gsw_st.pixels += (unsigned long long)(ix1 - ix0) * (unsigned long long)(iy1 - iy0);
            }
            if (wr_z && dc.zte && !dc.zmsk) fill_rect((int)dc.zpsm, zbp, (u32)dc.fbw, ix0, ix1, iy0, iy1, zn, 0xffffffffu);
        }
        gsw_st.sprites++;
        return;
    }
    if (!dc.tme && (dc.fpsm == CT32 || dc.fpsm == CT24) && (!dc.zte || dc.zpsm == Z32 || dc.zpsm == Z24) && ix1 > ix0 && iy1 > iy0) {
        /* sprite sin textura con mezcla y/o prueba de Z: color constante; direcciones por fila */
        int r = clamp255((int)(b->r + 0.5f)), gg = clamp255((int)(b->g + 0.5f)), bl = clamp255((int)(b->b + 0.5f));
        int al = (int)(b->a + 0.5f); al = al < 0 ? 0 : al > 255 ? 255 : al;
        int wr_fb = 1, wr_z = 1;
        if (dc.ate) {
            int pass;
            switch (dc.atst) {
            case 0: pass = 0; break; case 1: pass = 1; break;
            case 2: pass = al < dc.aref; break; case 3: pass = al <= dc.aref; break;
            case 4: pass = al == dc.aref; break; case 5: pass = al >= dc.aref; break;
            case 6: pass = al > dc.aref; break; default: pass = al != dc.aref; break;
            }
            if (!pass) switch (dc.afail) { case 0: gsw_st.sprites++; return; case 1: wr_z = 0; break; case 2: wr_fb = 0; break; default: wr_z = 0; break; }
        }
        {
            const int do_blend = dc.abe && !(g.pabe && al < 128);
            const int is24 = dc.fpsm == CT24;
            const u32 fbp = (u32)dc.fbp * 32u, zbp = dc.zbp * 32u, bw = dc.fbw ? (u32)dc.fbw : 1u;
            const u32 fwm = ~dc.fbmsk & (is24 ? 0xffffffu : 0xffffffffu);
            const int zmask24 = dc.zpsm == Z24;
            u32 zn = b->z; if (zmask24) zn &= 0xffffffu;
            const u32 zwm = zmask24 ? 0xffffffu : 0xffffffffu;
            const u32 pix = (u32)(r | gg << 8 | bl << 16 | ((u32)(dc.fba ? (al | 0x80) : al) << 24));
            const int A = dc.bA, B = dc.bB, C = dc.bC, D = dc.bD, fix = dc.bfix;
            const int sv[3] = { r, gg, bl };
            unsigned long long npx = 0;
            for (int y = iy0; y < iy1; y++) {
                const u8 *fbr = blk32[(y >> 3) & 3], *zbr = blk32z[(y >> 3) & 3];
                const u32 fy = (u32)(((y >> 1) & 3) * 16 + (y & 1) * 2);
                const u32 frow = fbp * 64u + (u32)(y >> 5) * bw * 2048u + fy, zrow = zbp * 64u + (u32)(y >> 5) * bw * 2048u + fy;
                for (int x = ix0; x < ix1; x++) {
                    const u32 xo = (u32)(((x >> 1) & 3) * 4 + (x & 1));
                    const u32 fa = frow + (u32)(x >> 6) * 2048u + fbr[(x >> 3) & 7] * 64u + xo;
                    const u32 za = zrow + (u32)(x >> 6) * 2048u + zbr[(x >> 3) & 7] * 64u + xo;
                    if (dc.zte) {
                        u32 zold = ld32(za); if (zmask24) zold &= 0xffffffu;
                        int pass;
                        switch (dc.ztst) { case 0: pass = 0; break; case 1: pass = 1; break; case 2: pass = zn >= zold; break; default: pass = zn > zold; break; }
                        if (gsw_zoff) pass = 1;
                        if (!pass) continue;
                    }
                    if (wr_fb) {
                        u32 out = pix;
                        if (do_blend) {
                            u32 dst = ld32(fa);
                            int dv[3] = { (int)(dst & 255), (int)((dst >> 8) & 255), (int)((dst >> 16) & 255) }, ov[3];
                            int da = is24 ? 128 : (int)(dst >> 24);
                            int cc = C == 0 ? al : C == 1 ? da : fix;
                            for (int i = 0; i < 3; i++) {
                                int va = A == 0 ? sv[i] : A == 1 ? dv[i] : 0;
                                int vb = B == 0 ? sv[i] : B == 1 ? dv[i] : 0;
                                int vd = D == 0 ? sv[i] : D == 1 ? dv[i] : 0;
                                int o = (((va - vb) * cc) >> 7) + vd;
                                ov[i] = g.colclamp ? clamp255(o) : (o & 255);
                            }
                            out = (u32)(ov[0] | ov[1] << 8 | ov[2] << 16 | ((u32)(dc.fba ? (al | 0x80) : al) << 24));
                        }
                        if (fwm == 0xffffffffu) st32(fa, out); else st32(fa, (ld32(fa) & ~fwm) | (out & fwm));
                        npx++;
                    }
                    if (wr_z && dc.zte && !dc.zmsk) { if (zwm == 0xffffffffu) st32(za, zn); else st32(za, (ld32(za) & ~zwm) | (zn & zwm)); }
                }
            }
            gsw_st.pixels += npx;
        }
        gsw_st.sprites++;
        return;
    }
    {   /* las coordenadas u por columna se calculan una vez (mismas formulas, sin dividir por pixel) */
        static float us[1024];
        int nx = ix1 - ix0;
        if (nx > 1024) nx = 1024;
        for (int i = 0; i < nx; i++) {
            float fx = dx != 0 ? ((float)(ix0 + i) + 0.5f - a->x) / dx : 0;
            us[i] = ua + (ub - ua) * fx;
        }
        for (int y = iy0; y < iy1; y++) {
            float fy = dy != 0 ? ((float)y + 0.5f - a->y) / dy : 0, vv = va + (vb - va) * fy;
            for (int i = 0; i < nx; i++)
                fragment(ix0 + i, y, b->z, b->r, b->g, b->b, b->a, us[i], vv);
        }
    }
    gsw_st.sprites++;
}

static void draw_tri(const vtx_t *a, const vtx_t *b, const vtx_t *c)
{
    double area = ((double)b->x - a->x) * ((double)c->y - a->y) - ((double)c->x - a->x) * ((double)b->y - a->y);
    int minx, maxx, miny, maxy;
    float ua, va, ub, vb, uc, vc;
    if (area == 0.0) { tri_zero++; { static int d; if (d++ < 6) plat_log("TRI0 a=(%g,%g,z%u) b=(%g,%g,z%u) c=(%g,%g,z%u)\n", a->x, a->y, a->z, b->x, b->y, b->z, c->x, c->y, c->z); } return; }
    {
        float fx0 = a->x < b->x ? a->x : b->x, fx1 = a->x > b->x ? a->x : b->x;
        float fy0 = a->y < b->y ? a->y : b->y, fy1 = a->y > b->y ? a->y : b->y;
        if (c->x < fx0) fx0 = c->x; if (c->x > fx1) fx1 = c->x;
        if (c->y < fy0) fy0 = c->y; if (c->y > fy1) fy1 = c->y;
        minx = (int)floorf(fx0 - 0.5f); maxx = (int)ceilf(fx1 + 0.5f);
        miny = (int)floorf(fy0 - 0.5f); maxy = (int)ceilf(fy1 + 0.5f);
    }
    if (minx < dc.scx0) minx = dc.scx0;
    if (miny < dc.scy0) miny = dc.scy0;
    if (maxx > dc.scx1) maxx = dc.scx1;
    if (maxy > dc.scy1) maxy = dc.scy1;
    vtx_uv(a, &ua, &va); vtx_uv(b, &ub, &vb); vtx_uv(c, &uc, &vc);
    /* con perspectiva: s,t,q se interpolan linealmente y se divide por pixel */
    int persp = !dc.fst;
    int tw = 1 << bits(dc.tex0, 26, 4), th = 1 << bits(dc.tex0, 30, 4);
    for (int y = miny; y <= maxy; y++)
        for (int x = minx; x <= maxx; x++) {
            double px = x + 0.5, py = y + 0.5;
            double w0 = ((double)b->x - px) * ((double)c->y - py) - ((double)c->x - px) * ((double)b->y - py);
            double w1 = ((double)c->x - px) * ((double)a->y - py) - ((double)a->x - px) * ((double)c->y - py);
            double w2 = ((double)a->x - px) * ((double)b->y - py) - ((double)b->x - px) * ((double)a->y - py);
            if (area < 0) { w0 = -w0; w1 = -w1; w2 = -w2; }
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            double s = fabs(area);
            float l0 = (float)(w0 / s), l1 = (float)(w1 / s), l2 = (float)(w2 / s);
            float tu, tv, cr, cg, cb, ca;
            u32 z = (u32)(l0 * (float)a->z + l1 * (float)b->z + l2 * (float)c->z);
            if (dc.iip) {
                cr = l0 * a->r + l1 * b->r + l2 * c->r; cg = l0 * a->g + l1 * b->g + l2 * c->g;
                cb = l0 * a->b + l1 * b->b + l2 * c->b; ca = l0 * a->a + l1 * b->a + l2 * c->a;
            } else { cr = c->r; cg = c->g; cb = c->b; ca = c->a; }
            if (persp) {
                float ss = l0 * a->s + l1 * b->s + l2 * c->s, tt = l0 * a->t + l1 * b->t + l2 * c->t, qq = l0 * a->q + l1 * b->q + l2 * c->q;
                if (qq == 0.0f) qq = 1.0f;
                tu = ss / qq * (float)tw; tv = tt / qq * (float)th;
            } else {
                tu = l0 * ua + l1 * ub + l2 * uc; tv = l0 * va + l1 * vb + l2 * vc;
            }
            fragment(x, y, z, cr, cg, cb, ca, tu, tv);
        }
    gsw_st.tris++;
}

static void draw_line(const vtx_t *a, const vtx_t *b)
{
    float dx = b->x - a->x, dy = b->y - a->y;
    int n = (int)(fabsf(dx) > fabsf(dy) ? fabsf(dx) : fabsf(dy)) + 1;
    float ua, va, ub, vb;
    vtx_uv(a, &ua, &va); vtx_uv(b, &ub, &vb);
    for (int i = 0; i <= n; i++) {
        float t = n ? (float)i / (float)n : 0;
        int x = (int)floorf(a->x + dx * t), y = (int)floorf(a->y + dy * t);
        fragment(x, y, b->z, dc.iip ? a->r + (b->r - a->r) * t : b->r, dc.iip ? a->g + (b->g - a->g) * t : b->g,
                 dc.iip ? a->b + (b->b - a->b) * t : b->b, dc.iip ? a->a + (b->a - a->a) * t : b->a,
                 ua + (ub - ua) * t, va + (vb - va) * t);
    }
    gsw_st.lines++;
}

#ifdef CVS2_GS_RSX
/* ---- decodificador rapido: calcula por fila lo que no cambia con x, lee por bloques y usa la paleta ya en ARGB ---- */
static inline u32 ldw_le(const u8 *p) { u32 v; memcpy(&v, p, 4);
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    v = __builtin_bswap32(v);
#endif
    return v; }
static inline u32 ldh_le(const u8 *p) { u16 v; memcpy(&v, p, 2);
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    v = __builtin_bswap16(v);
#endif
    return v; }

/* filas [ya, yb) de la textura; devuelve 0 si el formato/tamano no tiene camino rapido */
static int tex_decode_fast(int psm, u32 bp, u32 bw, int tw, int th, int ya, int yb, u32 *dst)
{
    static const u8 off32[8] = { 0, 4, 16, 20, 32, 36, 48, 52 };    /* bytes dentro de la fila de un bloque 8x8 de 32 bits */
    const u32 vmask = VRAM_SIZE - 1;
    u32 clutd[256], ta0 = (u32)bits(g.texa, 0, 8), ta1 = (u32)bits(g.texa, 32, 8);
    int ck = (int)(g.texa >> 15 & 1), y, i;
    (void)th;
    if (!bw) bw = 1;
    if (psm == T8 || psm == T4) {
        for (i = 0; i < 256; i++) { u32 c = clut[i]; clutd[i] = (c & 0xff00ff00u) | ((c & 255u) << 16) | ((c >> 16) & 255u); }
    }
    switch (psm) {
    case CT32: case CT24: {
        if (tw < 8) return 0;
        for (y = ya; y < yb; y++) {
            const u8 *br = blk32[(y >> 3) & 3];
            u32 rowp = bp * 64u + (u32)(y >> 5) * bw * 2048u + (u32)(((y >> 1) & 3) * 16 + (y & 1) * 2);
            u32 *o = dst + (size_t)y * (u32)tw;
            for (int x = 0; x < tw; x += 8) {
                const u8 *p = vram + (((rowp + (u32)(x >> 6) * 2048u + br[(x >> 3) & 7] * 64u) * 4u) & vmask);
                for (i = 0; i < 8; i++) {
                    u32 raw = ldw_le(p + off32[i]);
                    if (psm == CT32) o[x + i] = (raw & 0xff00ff00u) | ((raw & 255u) << 16) | ((raw >> 16) & 255u);
                    else { raw &= 0xffffffu; o[x + i] = ((ck && raw == 0) ? 0u : ta0 << 24) | (raw & 0xff00u) | ((raw & 255u) << 16) | (raw >> 16); }
                }
            }
        }
        return 1; }
    case CT16: case CT16S: {
        const u8 (*blk)[4] = psm == CT16 ? blk16 : blk16s;
        u8 c16[16];
        if (tw < 16) return 0;
        for (y = ya; y < yb; y++) {
            u32 *o = dst + (size_t)y * (u32)tw;
            for (i = 0; i < 16; i++) c16[i] = (u8)col16(i, y & 7);
            for (int x = 0; x < tw; x += 16) {
                u32 hb = bp * 128u + ((u32)(y >> 6) * bw + (u32)(x >> 6)) * 4096u + blk[(y >> 3) & 7][(x >> 4) & 3] * 128u;
                for (i = 0; i < 16; i++) {
                    u32 v = ldh_le(vram + (((hb + c16[i]) * 2u) & vmask));
                    u32 a = (v & 0x8000u) ? ta1 : ta0;
                    if (ck && (v & 0x7fffu) == 0) a = 0;
                    o[x + i] = a << 24 | (v & 31u) << 19 | ((v >> 5) & 31u) << 11 | ((v >> 10) & 31u) << 3;
                }
            }
        }
        return 1; }
    case T8: {
        u32 pgw = (bw + 1) >> 1; u8 c8[16];
        if (!pgw) pgw = 1;
        if (tw < 16) return 0;
        for (y = ya; y < yb; y++) {
            u32 *o = dst + (size_t)y * (u32)tw;
            for (i = 0; i < 16; i++) c8[i] = (u8)col8f(i, y & 15);
            for (int x = 0; x < tw; x += 16) {
                const u8 *p = vram + ((bp * 256u + ((u32)(y >> 6) * pgw + (u32)(x >> 7)) * 8192u + blk32[(y >> 4) & 3][(x >> 4) & 7] * 256u) & vmask);
                for (i = 0; i < 16; i++) o[x + i] = clutd[p[c8[i]]];
            }
        }
        return 1; }
    case T4: {
        u32 pgw = (bw + 1) >> 1; u16 c4[32];
        if (!pgw) pgw = 1;
        if (tw < 32) return 0;
        for (y = ya; y < yb; y++) {
            u32 *o = dst + (size_t)y * (u32)tw;
            for (i = 0; i < 32; i++) c4[i] = (u16)col4(i, y & 15);
            for (int x = 0; x < tw; x += 32) {
                u32 nb = bp * 512u + ((u32)(y >> 7) * pgw + (u32)(x >> 7)) * 16384u + blk16[(y >> 4) & 7][(x >> 5) & 3] * 512u;
                const u8 *p = vram + ((nb >> 1) & vmask);       /* nb es multiplo de 512: el bloque empieza en un byte entero */
                for (i = 0; i < 32; i++) { u8 b = p[c4[i] >> 1]; o[x + i] = clutd[(c4[i] & 1) ? b >> 4 : b & 15]; }
            }
        }
        return 1; }
    default: return 0;
    }
}

/* decodifica las filas [ya, yb) (camino rapido o, si no lo hay, texel a texel) */
int gsw_tex_decode_rows(const gsr_state_t *st, uint32_t *dst, int ya, int yb)
{
    drawctx_t saved = dc;
    static int chk = -1;
    setup_ver = 0;                /* esta funcion toca dc: obliga a rearmarlo */
    int x, y;
    if (ya < 0) ya = 0;
    if (yb > st->th) yb = st->th;
    dc.tpsm = st->tpsm; dc.tbp = st->tbp; dc.tbw = st->tbw; dc.tw = st->tw; dc.th = st->th; dc.wms = 1; dc.wmt = 1;
    dc.texa_ck = (int)(g.texa >> 15 & 1); dc.texa_a0 = (int)bits(g.texa, 0, 8);
    if (chk < 0) { const char *e = getenv("CVS2_TEXCHK"); chk = e && *e && *e != '0'; }
    if (!tex_decode_fast(st->tpsm, st->tbp, st->tbw, st->tw, st->th, ya, yb, dst) || chk) {
        uint32_t *ref = dst;
        static uint32_t *tmp; static size_t tmpn;
        int fast_ok = chk;
        if (chk) {      /* verificacion: el camino lento escribe en un buffer aparte y se compara con el rapido */
            size_t n = (size_t)st->tw * (size_t)st->th;
            if (tmpn < n) { free(tmp); tmp = (uint32_t *)malloc(n * 4); tmpn = n; }
            ref = tmp;
        }
        for (y = ya; y < yb; y++)
            for (x = 0; x < st->tw; x++) {
                rgba_t t = tex_texel(x, y);
                ref[(size_t)y * (size_t)st->tw + (size_t)x] = ((uint32_t)(t.a & 255) << 24) | ((uint32_t)(t.r & 255) << 16) | ((uint32_t)(t.g & 255) << 8) | (uint32_t)(t.b & 255);
            }
        if (fast_ok) {
            static unsigned nchk, nbad, nfast; size_t off = (size_t)ya * (size_t)st->tw, n = (size_t)(yb - ya) * (size_t)st->tw;
            int hadfast = tex_decode_fast(st->tpsm, st->tbp, st->tbw, st->tw, st->th, ya, yb, dst);
            nchk++;
            if (hadfast) { nfast++; if (memcmp(dst + off, ref + off, n * 4)) { nbad++; plat_log("texchk: DIFERENCIA psm=%02x %dx%d tbw=%u tbp=%u (%u malas de %u, %u rapidas)", st->tpsm, st->tw, st->th, st->tbw, st->tbp, nbad, nchk, nfast); } }
            else memcpy(dst + off, ref + off, n * 4);
            if ((nchk & 1023) == 0) plat_log("texchk: %u comprobadas, %u por camino rapido, %u distintas", nchk, nfast, nbad);
        }
    }
    dc = saved;
    return 0;
}

int gsw_tex_decode(const gsr_state_t *st, uint32_t *dst) { return gsw_tex_decode_rows(st, dst, 0, st->th); }

static void rsx_emit(int type)
{
    gsr_state_t st;
    gsr_vtx_t v[3];
    int nv = type == 6 ? 2 : 3, i;
    if (type < 3 || type > 6) return;
    memset(&st, 0, sizeof st);
    st.tme = dc.tme; st.abe = dc.abe; st.fbp = dc.fbp; st.fbw = dc.fbw; st.fpsm = dc.fpsm; st.fbmsk = dc.fbmsk;
    st.zte = dc.zte; st.ztst = dc.ztst; st.zmsk = (int)dc.zmsk; st.zpsm = (int)dc.zpsm; st.zbp = dc.zbp;
    st.ate = dc.ate; st.atst = dc.atst; st.aref = dc.aref; st.afail = dc.afail;
    st.scx0 = dc.scx0; st.scx1 = dc.scx1; st.scy0 = dc.scy0; st.scy1 = dc.scy1;
    if (dc.abe) { st.bA = dc.bA; st.bB = dc.bB; st.bC = dc.bC; st.bD = dc.bD; st.bfix = dc.bfix; }
    if (dc.tme) {
        static struct { u32 tbp, tbw; int psm, tw, th; u32 gen, wg; } tgc;
        st.tfx = dc.tfx; st.tcc = dc.tcc; st.bilinear = dc.bilinear && gsw_texfilter;
        st.tbp = dc.tbp; st.tbw = dc.tbw; st.tpsm = dc.tpsm; st.tw = dc.tw; st.th = dc.th; st.wms = dc.wms; st.wmt = dc.wmt;
        if (!(tgc.wg == wr_gen && tgc.tbp == dc.tbp && tgc.tbw == dc.tbw && tgc.psm == dc.tpsm && tgc.tw == dc.tw && tgc.th == dc.th)) {
            tgc.tbp = dc.tbp; tgc.tbw = dc.tbw; tgc.psm = dc.tpsm; tgc.tw = dc.tw; tgc.th = dc.th; tgc.wg = wr_gen;
            tgc.gen = span_gen(dc.tbp, dc.tbw, dc.tpsm, dc.tw, dc.th);
        }
        st.texgen = tgc.gen;
        st.clutgen = (dc.tpsm == T8 || dc.tpsm == T4 || dc.tpsm == T8H || dc.tpsm == T4HL || dc.tpsm == T4HH) ? clut_hash_for(dc.tpsm, dc.tex0) : 0;
    }
    for (i = 0; i < nv; i++) {
        float u, w;
        vtx_uv(&vq[i], &u, &w);
        v[i].x = vq[i].x; v[i].y = vq[i].y; v[i].z = (float)vq[i].z;
        v[i].r = vq[i].r; v[i].g = vq[i].g; v[i].b = vq[i].b; v[i].a = vq[i].a;
        v[i].u = u; v[i].v = w;
    }
    if (!dc.iip && nv == 3) for (i = 0; i < 2; i++) { v[i].r = v[2].r; v[i].g = v[2].g; v[i].b = v[2].b; v[i].a = v[2].a; }
    {   /* area aproximada (para el criterio del snapshot) */
        float x0 = v[0].x, x1 = v[nv - 1].x, y0 = v[0].y, y1 = v[nv - 1].y;
        if (nv == 3) { float xs[3] = { v[0].x, v[1].x, v[2].x }, ys[3] = { v[0].y, v[1].y, v[2].y }; x0 = xs[0] < xs[1] ? (xs[0] < xs[2] ? xs[0] : xs[2]) : (xs[1] < xs[2] ? xs[1] : xs[2]);
            x1 = xs[0] > xs[1] ? (xs[0] > xs[2] ? xs[0] : xs[2]) : (xs[1] > xs[2] ? xs[1] : xs[2]);
            y0 = ys[0] < ys[1] ? (ys[0] < ys[2] ? ys[0] : ys[2]) : (ys[1] < ys[2] ? ys[1] : ys[2]);
            y1 = ys[0] > ys[1] ? (ys[0] > ys[2] ? ys[0] : ys[2]) : (ys[1] > ys[2] ? ys[1] : ys[2]); }
        { float aw = fabsf(x1 - x0), ah = fabsf(y1 - y0); if (aw > 640) aw = 640; if (ah > 448) ah = 448; gsw_st.pixels += (u32)(aw * ah * (nv == 3 ? 0.5f : 1.0f)); }
    }
    if (type == 6 && !dc.tme && !dc.abe && dc.fbmsk == 0 && lastfb.valid && vq[0].x <= 0 && vq[1].x >= 639 && vq[0].y <= 0 &&
        vq[1].y >= (float)(lastfb.hires ? 447 : 223) && !(dc.ate && dc.atst == 7 && dc.afail == 2) && gsw_st.pixels - snap_px_mark > 20000) {
        gsr_snapshot(); snap_px_mark = gsw_st.pixels;
    }
    gsr_prim(&st, nv, v);
}
#endif


/* auditoria de estados (CVS2_AUDIT=1 en PC): una linea por combinacion nueva de estado de dibujo, con el frame en que aparece.
 * Marca con (~) lo que el backend RSX solo aproxima y con (!) lo que no soporta. */
static void audit_prim(int type)
{
    extern uint64_t plat_frames;
    static struct { u64 key; u32 n; } seen[512]; static int nseen; static int on = -1;
    u64 key; int i, approx = 0, bad = 0;
    char fl[8] = "";
    if (on < 0) { const char *e = getenv("CVS2_AUDIT"); on = e && *e && *e != '0'; }
    if (!on) return;
    key = (u64)type | (u64)dc.tme << 3 | (u64)dc.tfx << 4 | (u64)dc.tcc << 6 | (u64)dc.tpsm << 7 | (u64)dc.abe << 13 |
          (u64)dc.bA << 14 | (u64)dc.bB << 16 | (u64)dc.bC << 18 | (u64)dc.bD << 20 | (u64)dc.ate << 22 | (u64)dc.atst << 23 |
          (u64)dc.afail << 26 | (u64)dc.zte << 28 | (u64)dc.ztst << 29 | (u64)dc.zmsk << 31 | (u64)(dc.fbmsk != 0) << 32 |
          (u64)dc.fpsm << 33 | (u64)dc.zpsm << 38 | (u64)dc.iip << 44 | (u64)dc.fst << 45 | (u64)dc.bilinear << 46 | (u64)dc.wms << 47 | (u64)dc.wmt << 49 | (u64)(dc.tw > 512) << 51;
    for (i = 0; i < nseen; i++) if (seen[i].key == key) { seen[i].n++; return; }
    if (nseen >= 512) return;
    seen[nseen].key = key; seen[nseen].n = 1; nseen++;
    if (type < 3 || type > 6) bad = 1;
    if (dc.tme && dc.tfx >= 2) approx = 1;
    if (dc.fpsm != CT32 && dc.fpsm != CT24) approx = 1;
    if (dc.abe) {
        int A = dc.bA, B = dc.bB, D = dc.bD, ok =
            (A == 0 && B == 1 && D == 1) || (A == 0 && B == 2 && D == 1) || (A == 0 && B == 2 && D == 2) ||
            (A == 1 && B == 0 && D == 0) || (A == 2 && B == 0 && D == 1) || (A == 2 && B == 1 && D == 1);
        if (!ok) approx = 1;
        if (dc.bC == 1) approx = 1;
    }
    if (dc.ate && dc.atst > 1 && dc.tme && dc.afail != 0) approx = 1;
    if (dc.zte && dc.zpsm == Z16) approx = 1;
    if (dc.tme && dc.tw > 512 && dc.th > 512) bad = 1;
    if (dc.tme && !dc.fst) approx = 1;                 /* coordenadas ST (posible perspectiva) */
    if (dc.tme && (dc.wms == 0 || dc.wmt == 0)) approx = 1;   /* repeat en textura lineal */
    if (bad) strcpy(fl, "(!)"); else if (approx) strcpy(fl, "(~)");
    plat_log("audit: f=%llu%s %s tme=%d tfx=%d tcc=%d psm=%02x tw=%d th=%d abe=%d A%dB%dC%dD%d fix=%d ate=%d atst=%d afail=%d zte=%d ztst=%d zmsk=%d fbmsk=%x fpsm=%d zpsm=%02x iip=%d fst=%d bil=%d wm=%d,%d\n",
             (unsigned long long)plat_frames, fl, type == 6 ? "spr" : type >= 3 ? "tri" : "lin/pt", dc.tme, dc.tfx, dc.tcc, dc.tpsm, dc.tw, dc.th,
             dc.abe, dc.bA, dc.bB, dc.bC, dc.bD, dc.bfix, dc.ate, dc.atst, dc.afail, dc.zte, dc.ztst, dc.zmsk, dc.fbmsk, dc.fpsm, dc.zpsm, dc.iip, dc.fst, dc.bilinear, dc.wms, dc.wmt);
}

/* ------------------------------------------------------------ vertices -- */
int gsw_skip_until;   /* CVS2_GS_SKIP_UNTIL=N: no rasteriza antes del frame N (avance rapido) */
static void emit_prim(void)
{
    { extern uint64_t plat_frames; if (plat_frames < (uint64_t)gsw_skip_until) { gsw_st.prims++; return; } }
    int type = (int)bits(g.prim, 0, 3);
    ptype[type]++;
    if (!gsw_raster) return;
    setup_ctx();
    audit_prim(type);
#ifdef CVS2_GS_RSX
    if (gsr_on) { rsx_emit(type); gsw_st.prims++; return; }
#endif
    { static int dbg; if (dbg < 40 && type == 6 && dc.tme) { dbg++;
      plat_log("gs: sprite (%.1f,%.1f)-(%.1f,%.1f) z=%u scis=%d,%d,%d,%d fbp=%d fbw=%d psm=%d tme=%d prim=%llx tex0=%llx uv=%.1f,%.1f-%.1f,%.1f fst=%d\n",
        vq[0].x, vq[0].y, vq[1].x, vq[1].y, vq[1].z, dc.scx0, dc.scx1, dc.scy0, dc.scy1, dc.fbp, dc.fbw, dc.fpsm, dc.tme,
        (unsigned long long)g.prim, (unsigned long long)dc.tex0, vq[0].u, vq[0].v, vq[1].u, vq[1].v, dc.fst); } }
    switch (type) {
    case 0: { float u, v; vtx_uv(&vq[0], &u, &v);
              fragment((int)floorf(vq[0].x), (int)floorf(vq[0].y), vq[0].z, vq[0].r, vq[0].g, vq[0].b, vq[0].a, u, v); break; }
    case 1: case 2: draw_line(&vq[0], &vq[1]); break;
    case 3: case 4: case 5: { PROF_BEGIN(); draw_tri(&vq[0], &vq[1], &vq[2]); PROF_END(3); } break;
    case 6: { PROF_BEGIN(); draw_sprite(&vq[0], &vq[1]); PROF_END(dc.tme ? 2 : 1); } break;
    default: break;
    }
    gsw_st.prims++;
}

static void vertex_kick(u32 xr, u32 yr, u32 z, int draw)
{
    int type = (int)bits(g.prim, 0, 3);
    int k = (int)bits(g.prim, 9, 1);
    int need = type == 0 ? 1 : (type == 1 || type == 2 || type == 6) ? 2 : 3;
    u32 ofx = (u32)bits(g.c[k].xyoffset, 0, 16), ofy = (u32)bits(g.c[k].xyoffset, 32, 16);
    vtx_t v;
    v.x = (float)((int)xr - (int)ofx) / 16.0f;
    v.y = (float)((int)yr - (int)ofy) / 16.0f * (hires_of(k) ? 2.0f : 1.0f);
    v.z = z;
    v.r = (float)(g.rgbaq & 255); v.g = (float)(g.rgbaq >> 8 & 255); v.b = (float)(g.rgbaq >> 16 & 255); v.a = (float)(g.rgbaq >> 24 & 255);
    { u32 sl = (u32)g.st, sh = (u32)(g.st >> 32), ql = g.q; union { u32 i; float f; } c;
      c.i = sl; v.s = c.f; c.i = sh; v.t = c.f; c.i = ql; v.q = c.f; }
    v.u = (float)(g.uv & 0x3fff) / 16.0f; v.v = (float)(g.uv >> 16 & 0x3fff) / 16.0f;

    if (vqn < 3) vq[vqn++] = v;
    else { vq[0] = vq[1]; vq[1] = vq[2]; vq[2] = v; vqn = 3; }
    /* tira y abanico: tras dibujar se conservan vertices; las listas se vacian */
    if (!draw) return;
    if (vqn >= need) {
        /* en listas los vertices ocupan las primeras `need` posiciones */
        if (type == 3 || type == 1 || type == 6 || type == 0) {
            vtx_t s[3]; int n = vqn;
            /* reordenar: los `need` ultimos vertices a vq[0..need) */
            for (int i = 0; i < need; i++) s[i] = vq[n - need + i];
            for (int i = 0; i < need; i++) vq[i] = s[i];
            emit_prim();
            vqn = 0;
        } else if (type == 2 || type == 4) {   /* line strip / tri strip */
            vtx_t s[3]; int n = vqn;
            for (int i = 0; i < need; i++) s[i] = vq[n - need + i];
            for (int i = 0; i < need; i++) vq[i] = s[i];
            emit_prim();
            /* conservar los need-1 ultimos para el siguiente */
            for (int i = 0; i < need - 1; i++) vq[i] = vq[i + 1];
            vqn = need - 1;
        } else if (type == 5) {                 /* triangle fan */
            vtx_t s[3]; int n = vqn;
            for (int i = 0; i < 3; i++) s[i] = vq[n - 3 + i];
            for (int i = 0; i < 3; i++) vq[i] = s[i];
            emit_prim();
            vq[1] = vq[2];
            vqn = 2;
        } else vqn = 0;
    }
}

/* -------------------------------------------------------- registros ----- */
static void reg_write(int a, u64 d)
{
    if (a <= 0x1c ? (a != 0x01 && a != 0x02 && a != 0x03 && a != 0x04 && a != 0x05 && a != 0x0c && a != 0x0d) : (a == 0x3b || (a >= 0x40 && a <= 0x4f && a != 0x45 && a != 0x46 && a != 0x49))) ctx_ver++;
    switch (a) {
    case 0x00: g.prim = d & 0x7ff; vqn = 0; break;
    case 0x01: g.rgbaq = d & 0xffffffffull; g.q = (u32)(d >> 32); break;
    case 0x02: g.st = d; break;
    case 0x03: g.uv = (d & 0x3fff) | ((d >> 16 & 0x3fff) << 16); break;
    case 0x04: vertex_kick((u32)(d & 0xffff), (u32)(d >> 16 & 0xffff), (u32)(d >> 32 & 0xffffff), 1); break;
    case 0x05: vertex_kick((u32)(d & 0xffff), (u32)(d >> 16 & 0xffff), (u32)(d >> 32), 1); break;
    case 0x06: { g.c[0].tex0 = d; int cld = (int)bits(d, 61, 3); if (cld) clut_load(d); break; }
    case 0x07: { g.c[1].tex0 = d; int cld = (int)bits(d, 61, 3); if (cld) clut_load(d); break; }
    case 0x08: g.c[0].clamp = d; break;
    case 0x09: g.c[1].clamp = d; break;
    case 0x0a: break;
    case 0x0c: vertex_kick((u32)(d & 0xffff), (u32)(d >> 16 & 0xffff), (u32)(d >> 32 & 0xffffff), 0); break;
    case 0x0d: vertex_kick((u32)(d & 0xffff), (u32)(d >> 16 & 0xffff), (u32)(d >> 32), 0); break;
    case 0x14: g.c[0].tex1 = d; break;
    case 0x15: g.c[1].tex1 = d; break;
    case 0x18: g.c[0].xyoffset = d; break;
    case 0x19: g.c[1].xyoffset = d; break;
    case 0x1c: g.texclut = d; break;
    case 0x3b: g.texa = d; break;
    case 0x3d: g.fogcol = d; break;
    case 0x40: g.c[0].scissor = d; break;
    case 0x41: g.c[1].scissor = d; break;
    case 0x42: g.c[0].alpha = d; break;
    case 0x43: g.c[1].alpha = d; break;
    case 0x45: g.dthe = (int)(d & 1); break;
    case 0x46: g.colclamp = (int)(d & 1); break;
    case 0x47: g.c[0].test = d; break;
    case 0x48: g.c[1].test = d; break;
    case 0x49: g.pabe = (int)(d & 1); break;
    case 0x4a: g.c[0].fba = d; break;
    case 0x4b: g.c[1].fba = d; break;
    case 0x4c: g.c[0].frame = d; break;
    case 0x4d: g.c[1].frame = d; break;
    case 0x4e: g.c[0].zbuf = d; break;
    case 0x4f: g.c[1].zbuf = d; break;
    case 0x50: g.bitbltbuf = d; break;
    case 0x51: g.trxpos = d; break;
    case 0x52: g.trxreg = d; break;
    case 0x53:
        g.trxdir = d;
        if ((d & 3) == 0) tr_start();
        else if ((d & 3) == 2) trx_local_copy();
        break;
    case 0x54: { u32 w[2] = { (u32)d, (u32)(d >> 32) }; image_words(w, 2); break; }
    default: break;
    }
    gsw_st.regw++;
}

void gsw_reg(int a, uint64_t d) { reg_write(a, d); }

/* ------------------------------------------------------------- GIF ------ */
typedef struct { int nloop, flg, nreg, reg_i, eop; u8 regs[16]; } gifctx_t;
static gifctx_t gif_p1, gif_p2, gif_p3;

static void packed(int reg, const u32 *w)
{
    switch (reg) {
    case 0x00: reg_write(0x00, w[0] & 0x7ff); break;
    case 0x01: reg_write(0x01, (u64)(w[0] & 255) | (u64)(w[1] & 255) << 8 | (u64)(w[2] & 255) << 16 | (u64)(w[3] & 255) << 24 | (u64)g.q << 32); break;
    case 0x02: g.st = (u64)w[0] | (u64)w[1] << 32; g.q = w[2]; break;
    case 0x03: g.uv = (w[0] & 0x3fff) | ((w[1] & 0x3fff) << 16); break;
    case 0x04: vertex_kick(w[0] & 0xffff, w[1] & 0xffff, (w[2] >> 4) & 0xffffff, !((w[3] >> 15) & 1)); break;
    case 0x05: vertex_kick(w[0] & 0xffff, w[1] & 0xffff, w[2], !((w[3] >> 15) & 1)); break;
    case 0x0c: vertex_kick(w[0] & 0xffff, w[1] & 0xffff, (w[2] >> 4) & 0xffffff, 0); break;
    case 0x0d: vertex_kick(w[0] & 0xffff, w[1] & 0xffff, w[2], 0); break;
    case 0x0a: break;
    case 0x0e: reg_write((int)(w[2] & 0xff), (u64)w[0] | (u64)w[1] << 32); break;
    case 0x0f: break;
    default: reg_write(reg, (u64)w[0] | (u64)w[1] << 32); break;   /* TEX0, CLAMP... */
    }
}

static void gif_qword(gifctx_t *c, const u32 *w)
{
    memcpy(ring[ringn % 24], w, 16); ringpath[ringn % 24] = cur_path; ringn++;
    if (c->nloop == 0) {
        c->nloop = (int)(w[0] & 0x7fff);
        c->eop = (int)((w[0] >> 15) & 1);
        c->flg = (int)((w[1] >> 26) & 3);
        c->nreg = (int)((w[1] >> 28) & 15); if (!c->nreg) c->nreg = 16;
        for (int i = 0; i < 8; i++) { c->regs[i] = (u8)((w[2] >> (4 * i)) & 15); c->regs[8 + i] = (u8)((w[3] >> (4 * i)) & 15); }
        c->reg_i = 0;
        if ((w[1] >> 14) & 1) reg_write(0x00, (w[1] >> 15) & 0x7ff);          /* PRE: PRIM de la etiqueta */
        gsw_st.gif_tags++;
        return;
    }
    switch (c->flg) {
    case 0:
        packed(c->regs[c->reg_i], w);
        if (++c->reg_i >= c->nreg) { c->reg_i = 0; c->nloop--; }
        break;
    case 1:
        for (int k = 0; k < 2 && c->nloop > 0; k++) {
            reg_write(c->regs[c->reg_i], (u64)w[2 * k] | (u64)w[2 * k + 1] << 32);
            if (++c->reg_i >= c->nreg) { c->reg_i = 0; c->nloop--; }
        }
        break;
    default:
        image_words(w, 4); c->nloop--;
        break;
    }
}

static void gsw_gif_words_impl(int path, const uint32_t *w, int nwords);
extern uint64_t prof_gs;
void gsw_gif_words(int path, const uint32_t *w, int nwords)
{
#ifdef __PPU__
    uint64_t t0, t1;
    __asm__ volatile ("mftb %0" : "=r"(t0));
    gsw_gif_words_impl(path, w, nwords);
    __asm__ volatile ("mftb %0" : "=r"(t1));
    prof_gs += t1 - t0;
#else
    gsw_gif_words_impl(path, w, nwords);
#endif
}
static void gsw_gif_words_impl(int path, const uint32_t *w, int nwords)
{
    gifctx_t *c = path == 1 ? &gif_p1 : path == 2 ? &gif_p2 : &gif_p3;
    cur_path = path;
    if (!gsw_enabled) return;
    for (int i = 0; i + 3 < nwords; i += 4) gif_qword(c, w + i);
    gsw_st.gif_qw[path & 3] += (u32)(nwords / 4);
}

/* XGKICK: `mem` es la memoria de datos de VU1 (1024 quadwords), addr en quadwords */
static void gs_path1_impl(const uint32_t *mem, int addr)

{
    int guard = 0;
    if (!gsw_enabled) return;
    { static int d; if (d++ < 4) { plat_log("KICK addr=%d:", addr); for (int k = 0; k < 8; k++) plat_log(" [%08x %08x %08x %08x]", mem[((addr + k) & 0x3ff) * 4], mem[((addr + k) & 0x3ff) * 4 + 1], mem[((addr + k) & 0x3ff) * 4 + 2], mem[((addr + k) & 0x3ff) * 4 + 3]); plat_log("\n"); } }
    { static int dd; extern void vu1_dump(int, int); extern uint64_t plat_frames; if (getenv("CVS2_VIFLOG") && plat_frames >= 900 && mem[addr * 4 + 2] == 0x412 && dd++ == 3) { vu1_dump(addr, 14); } }
    gif_p1.nloop = 0;
    for (;;) {
        u32 q[4];
        int idx = addr & 0x3ff;
        memcpy(q, mem + idx * 4, 16);
        addr++;
        int was_tag = gif_p1.nloop == 0;
        gif_qword(&gif_p1, q);
        if (!was_tag && gif_p1.nloop == 0 && gif_p1.eop) break;
        if (was_tag && gif_p1.nloop == 0 && gif_p1.eop) break;   /* etiqueta vacia con EOP */
        if (++guard > 1024) break;
    }
    gsw_st.kicks++;
}
void gs_path1(const uint32_t *mem, int addr)
{
#ifdef __PPU__
    uint64_t t0, t1;
    __asm__ volatile ("mftb %0" : "=r"(t0));
    gs_path1_impl(mem, addr);
    __asm__ volatile ("mftb %0" : "=r"(t1));
    prof_gs += t1 - t0;
#else
    gs_path1_impl(mem, addr);
#endif
}


/* ------------------------------------------------------------- PNG ------ */
static u32 crc_tab[256];
static void crc_init(void)
{
    if (crc_tab[1]) return;
    for (u32 n = 0; n < 256; n++) { u32 c = n; for (int k = 0; k < 8; k++) c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1; crc_tab[n] = c; }
}
static u32 crc_upd(u32 c, const u8 *p, size_t n) { while (n--) c = crc_tab[(c ^ *p++) & 255] ^ (c >> 8); return c; }
static void be32(u8 *p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }

#ifdef __PPU__
#define F_OPEN(p) plat_file_open(p, 1)
#define F_WRITE(f, b, n) plat_file_write(f, b, n)
#define F_CLOSE(f) plat_file_close(f)
typedef plat_file *gfile;
#else
#define F_OPEN(p) fopen(p, "wb")
#define F_WRITE(f, b, n) fwrite(b, 1, (size_t)(n), f)
#define F_CLOSE(f) fclose(f)
typedef FILE *gfile;
#endif

static int png_write(const char *path, const u8 *rgb, int w, int h)
{
    gfile f = F_OPEN(path);
    size_t raw = (size_t)(w * 3 + 1) * (size_t)h, nblk = (raw + 65534) / 65535;
    size_t zlen = 2 + raw + nblk * 5 + 4;
    u8 *z = (u8 *)malloc(zlen), *row;
    size_t zp = 0, rp = 0;
    u32 a = 1, b = 0;
    u8 hdr[13], tmp[12];
    if (!f || !z) { if (f) F_CLOSE(f); free(z); return -1; }
    crc_init();
    row = (u8 *)malloc(raw);
    if (!row) { F_CLOSE(f); free(z); return -1; }
    for (int y = 0; y < h; y++) { row[(size_t)y * (w * 3 + 1)] = 0; memcpy(row + (size_t)y * (w * 3 + 1) + 1, rgb + (size_t)y * w * 3, (size_t)w * 3); }
    z[zp++] = 0x78; z[zp++] = 0x01;
    while (rp < raw) {
        size_t n = raw - rp > 65535 ? 65535 : raw - rp;
        z[zp++] = (rp + n == raw) ? 1 : 0;
        z[zp++] = (u8)n; z[zp++] = (u8)(n >> 8); z[zp++] = (u8)~n; z[zp++] = (u8)(~n >> 8);
        memcpy(z + zp, row + rp, n);
        for (size_t i = 0; i < n; i++) { a = (a + row[rp + i]) % 65521; b = (b + a) % 65521; }
        zp += n; rp += n;
    }
    be32(z + zp, b << 16 | a); zp += 4;
    F_WRITE(f, "\x89PNG\r\n\x1a\n", 8);
    be32(hdr, (u32)w); be32(hdr + 4, (u32)h); hdr[8] = 8; hdr[9] = 2; hdr[10] = 0; hdr[11] = 0; hdr[12] = 0;
    #define CHUNK(type, data, len) do { u32 c_; be32(tmp, (u32)(len)); memcpy(tmp + 4, type, 4); F_WRITE(f, tmp, 8); \
        if (len) F_WRITE(f, data, (int)(len)); c_ = crc_upd(0xffffffffu, (const u8 *)type, 4); c_ = crc_upd(c_, (const u8 *)(data), (len)) ^ 0xffffffffu; \
        be32(tmp, c_); F_WRITE(f, tmp, 4); } while (0)
    CHUNK("IHDR", hdr, 13);
    CHUNK("IDAT", z, zp);
    CHUNK("IEND", (const u8 *)"", 0);
    F_CLOSE(f);
    free(z); free(row);
    return 0;
}

/* Rellena rgb con la imagen de 640x448 (campo 640x224 con lineas duplicadas). */
int gsw_vfilter = 1;      /* 1 = interpolacion vertical bilineal del campo; 0 = duplicar lineas */
int gsw_get_frame(uint8_t *rgb)
{
    PROF_BEGIN();
    static u8 fld[640 * 448 * 3];
    if (!lastfb.valid) { memset(rgb, 0, 640 * 448 * 3); return -1; }
    int sh = lastfb.hires ? 448 : (dc.scy1 > 0 && dc.scy1 < 300) ? dc.scy1 + 1 : 448;
    static u32 rowbuf[640];
    for (int y = 0; y < sh; y++) {
        const u32 *src = 0;
        if (snap_valid && y < snap_h) src = snap + y * 640;
        else if (lastfb.psm == CT32 || lastfb.psm == CT24) { read_row32(lastfb.fbp * 32u, lastfb.fbw, y, rowbuf); src = rowbuf; }
        for (int x = 0; x < 640; x++) {
            u32 p = src ? src[x] : px_get((int)lastfb.psm, lastfb.fbp * 32u, lastfb.fbw, x, y);
            u8 *o = fld + ((size_t)y * 640 + x) * 3;
            if (lastfb.psm == CT16 || lastfb.psm == CT16S) { o[0] = (u8)((p & 31) << 3); o[1] = (u8)(((p >> 5) & 31) << 3); o[2] = (u8)(((p >> 10) & 31) << 3); }
            else { o[0] = (u8)p; o[1] = (u8)(p >> 8); o[2] = (u8)(p >> 16); }
        }
    }
    for (int y = 0; y < 448; y++) {
        u8 *o = rgb + (size_t)y * 640 * 3;
        if (sh == 448 || !gsw_vfilter) { memcpy(o, fld + (size_t)(sh == 448 ? y : y * sh / 448) * 640 * 3, 640 * 3); continue; }
        float fy = ((float)y + 0.5f) * (float)sh / 448.0f - 0.5f;
        int y0 = (int)floorf(fy); float t = fy - (float)y0;
        int ya = y0 < 0 ? 0 : y0, yb = y0 + 1 >= sh ? sh - 1 : y0 + 1;
        const u8 *A = fld + (size_t)ya * 640 * 3, *B = fld + (size_t)yb * 640 * 3;
        for (int i = 0; i < 640 * 3; i++) o[i] = (u8)(A[i] + (B[i] - A[i]) * t + 0.5f);
    }
    PROF_END(4);
    return 0;
}

int gsw_dump(const char *path)
{
    int w = 640, h = 448;
    u8 *rgb = (u8 *)malloc((size_t)w * h * 3);
    if (!rgb) return -1;
    if (gsw_get_frame(rgb) < 0) { free(rgb); return -1; }
    if (gsw_out720 && w == 640) {
        /* 640x448 (relacion 10:7) en un lienzo 1280x720: escala 1.5 bilineal, centrado, barras negras */
        const int OW = 1280, OH = 720, SW = 960, SH = 672, X0 = (OW - SW) / 2, Y0 = (OH - SH) / 2;
        u8 *out = (u8 *)calloc((size_t)OW * OH, 3);
        if (!out) { free(rgb); return -1; }
        for (int y = 0; y < SH; y++) {
            float fy = ((float)y + 0.5f) / 1.5f - 0.5f; int y0 = (int)floorf(fy); float ty = fy - (float)y0;
            int ya = y0 < 0 ? 0 : y0, yb = y0 + 1 > 447 ? 447 : y0 + 1;
            for (int x = 0; x < SW; x++) {
                float fx = ((float)x + 0.5f) / 1.5f - 0.5f; int x0 = (int)floorf(fx); float tx = fx - (float)x0;
                int xa = x0 < 0 ? 0 : x0, xb = x0 + 1 > 639 ? 639 : x0 + 1;
                for (int c = 0; c < 3; c++) {
                    float v = (rgb[((size_t)ya * 640 + xa) * 3 + c] * (1 - tx) + rgb[((size_t)ya * 640 + xb) * 3 + c] * tx) * (1 - ty) +
                              (rgb[((size_t)yb * 640 + xa) * 3 + c] * (1 - tx) + rgb[((size_t)yb * 640 + xb) * 3 + c] * tx) * ty;
                    out[((size_t)(y + Y0) * OW + x + X0) * 3 + c] = (u8)(v + 0.5f);
                }
            }
        }
        int r2 = png_write(path, out, OW, OH);
        free(out); free(rgb);
        return r2;
    }
    int r = png_write(path, rgb, w, h);
    free(rgb);
    return r;
}

/* diagnostico: vuelca la textura de la ultima TEX0 usada (CT16/CT32) */
int gsw_dump_tex(const char *path)
{
    u64 t0 = dc.tex0;
    u32 tbp = (u32)bits(t0, 0, 14), tbw = (u32)bits(t0, 14, 6);
    int psm = (int)bits(t0, 20, 6), w = 256, h = 256;
    u8 *rgb = (u8 *)malloc((size_t)w * h * 3);
    if (!rgb) return -1;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        rgba_t c;
        u32 p = px_get(psm, tbp, tbw, x, y); u8 *o = rgb + ((size_t)y * w + x) * 3;
        if (psm == CT16 || psm == CT16S) { o[0] = (u8)((p & 31) << 3); o[1] = (u8)(((p >> 5) & 31) << 3); o[2] = (u8)(((p >> 10) & 31) << 3); }
        else if (psm == CT32 || psm == CT24) { o[0] = (u8)p; o[1] = (u8)(p >> 8); o[2] = (u8)(p >> 16); }
        else { c = tex_texel(x, y); o[0] = (u8)c.r; o[1] = (u8)c.g; o[2] = (u8)c.b; }
    }
    int r = png_write(path, rgb, w, h);
    free(rgb);
    return r;
}

/* ---------------------------------------------------------- autotest ---- */
/* Comprueba que cada direccion de pagina es una biyeccion (detecta tablas mal copiadas) */
int gsw_selftest(void)
{
    static u16 seen[512];
    int bad = 0;
    memset(seen, 0, sizeof seen);
    for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) seen[col8f(x, y)]++;
    for (int i = 0; i < 256; i++) if (seen[i] != 1) bad++;
    memset(seen, 0, sizeof seen);
    for (int y = 0; y < 16; y++) for (int x = 0; x < 32; x++) { u32 v = col4(x, y); if (v < 512) seen[v]++; else bad++; }
    for (int i = 0; i < 512; i++) if (seen[i] != 1) bad++;
    memset(seen, 0, sizeof seen);
    for (int y = 0; y < 8; y++) for (int x = 0; x < 16; x++) seen[col16(x, y)]++;
    for (int i = 0; i < 128; i++) if (seen[i] != 1) bad++;
    memset(seen, 0, sizeof seen);
    for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) seen[col32(x, y)]++;
    for (int i = 0; i < 64; i++) if (seen[i] != 1) bad++;
    #define CHK(tab, R, C) do { u8 s_[32]; memset(s_, 0, 32); for (int i_ = 0; i_ < R; i_++) for (int j_ = 0; j_ < C; j_++) s_[tab[i_][j_]]++; \
        for (int i_ = 0; i_ < 32; i_++) if (s_[i_] != 1) bad++; } while (0)
    CHK(blk32, 4, 8); CHK(blk32z, 4, 8); CHK(blk16, 8, 4); CHK(blk16s, 8, 4); CHK(blk16z, 8, 4); CHK(blk16sz, 8, 4);
    return bad;
}

void gsw_init(void)
{
    memset(vram, 0, sizeof vram);
    memset(&g, 0, sizeof g); ctx_ver++;
    memset(clut, 0, sizeof clut);
    memset(&gif_p1, 0, sizeof gif_p1); memset(&gif_p2, 0, sizeof gif_p2); memset(&gif_p3, 0, sizeof gif_p3);
    vqn = 0;
    g.colclamp = 1;
    /* sceGsSetDefDBuffDc/sceGsPutDrawEnv son HLE vacios: el entorno de dibujo por
       defecto del SDK (640x224 campo, CT32, offset 2048-320/2048-112) se pone aqui. */
    for (int k = 0; k < 2; k++) {
        g.c[k].frame = 10ull << 16;
        g.c[k].zbuf = 140ull;
        g.c[k].xyoffset = (0x6c00ull) | (0x7000ull << 32);
        g.c[k].scissor = 639ull << 16 | 223ull << 48;
        g.c[k].test = 0x30000ull;       /* ZTE=1 ZTST=GEQUAL, ATE off */
    }
    lastfb.valid = 0;
    memset(&gsw_st, 0, sizeof gsw_st);
}

/* ------------------------------------------------- arranque y por frame -- */
extern int dma_gs_on;
extern uint64_t plat_frames;
#ifdef __PPU__
static int shot_every = 0, shot_n;      /* en la PS3 no se guardan capturas por defecto (escribir el PNG frena el juego) */
#else
static int shot_every = 300, shot_n;
#endif
static const char *shot_dir = ".";

static void gsw_ctor(void) __attribute__((constructor));
static void gsw_ctor(void)
{
    int on =
#if defined(__PPU__) && !defined(CVS2_GS_ON)
        0;
#else
        1;
#endif
#ifndef __PPU__
    const char *e = getenv("CVS2_GS");
    if (e) on = atoi(e);
    if ((e = getenv("CVS2_SHOT_EVERY"))) shot_every = atoi(e);
    if ((e = getenv("CVS2_SHOT_DIR"))) shot_dir = e;
    if ((e = getenv("CVS2_GS_RASTER"))) gsw_raster = atoi(e);
    if ((e = getenv("CVS2_GS_CLEAR"))) gsw_autoclear = atoi(e);
    if ((e = getenv("CVS2_SHOT_RAW"))) gsw_out720 = !atoi(e);
    if ((e = getenv("CVS2_VFILTER"))) gsw_vfilter = atoi(e);
    if ((e = getenv("CVS2_ZOFF"))) gsw_zoff = atoi(e);
    if ((e = getenv("CVS2_GS_SKIP_UNTIL"))) gsw_skip_until = atoi(e);
    if ((e = getenv("CVS2_PROGRESSIVE"))) gsw_progressive = atoi(e);
    if ((e = getenv("CVS2_TEXFILTER"))) gsw_texfilter = atoi(e);
#else
    shot_dir = "/dev_hdd0/game/CVS2BEN01/USRDIR";
#endif
    gsw_init();
    { extern void vu1_init(void); vu1_init(); }   /* vf0 = (0,0,0,1), Q = 1 */
    gsw_enabled = on; dma_gs_on = on;
    if (on && gsw_selftest()) plat_log("gs: AUTOTEST de tablas FALLA\n");
}

/* llamar una vez por frame (despues de incrementar plat_frames) */
extern void sdl_present(void) __attribute__((weak));
void gsw_frame(void)
{
    char path[256];
    if (!gsw_enabled) return;
    {   /* CVS2_VRAMSUM=N: huella de la VRAM emulada y de la paleta cada N frames (comparar ejecuciones A/B) */
        static int every = -1;
        if (every < 0) { const char *e = getenv("CVS2_VRAMSUM"); every = e ? atoi(e) : 0; }
        if (every > 0 && plat_frames && (plat_frames % (uint64_t)every) == 0) {
            u32 h = 2166136261u; size_t i;
            for (i = 0; i < VRAM_SIZE; i++) { h ^= vram[i]; h *= 16777619u; }
            for (i = 0; i < 256; i++) { h ^= clut[i]; h *= 16777619u; }
            plat_log("vramsum f=%llu %08x", (unsigned long long)plat_frames, h);
        }
    }
    /* sceGsSetDefClear/sceGsSwapDBuffDc son HLE vacios: nadie limpia el buffer entre frames.
       Se vuelca antes de limpiar y se limpia el area visible 640x224 (provisional). */
    if (shot_every > 0 && plat_frames && (plat_frames % (uint64_t)shot_every) == 0 && shot_n < 200) {
        snprintf(path, sizeof path, "%s/gs_%05llu.png", shot_dir, (unsigned long long)plat_frames);
        shot_n++;
        plat_log("gs: volcado %s -> %d\n", path, gsw_dump(path));
    }
    if (sdl_present) sdl_present();
    snap_valid = 0; snap_px_mark = gsw_st.pixels;
    { PROF_BEGIN();
    if (gsw_autoclear && lastfb.valid
#ifdef CVS2_GS_RSX
        && !gsr_on
#endif
        )
        fill_rect((int)lastfb.psm, lastfb.fbp * 32u, lastfb.fbw, 0, 640, 0, lastfb.hires ? 448 : 224, 0, 0xffffffffu);
    PROF_END(5); }
    { extern struct { int runs, instr, xgkick, badop, bail; } vu1_st; if ((plat_frames % 60) == 0) plat_log("vu1: runs=%d instr=%d xgkick=%d badop=%d bail=%d\n", vu1_st.runs, vu1_st.instr, vu1_st.xgkick, vu1_st.badop, vu1_st.bail); }
    if ((plat_frames % 60) == 0)
        plat_log("gs: types p%u l%u ls%u t%u ts%u tf%u s%u tzero=%u\n", ptype[0], ptype[1], ptype[2], ptype[3], ptype[4], ptype[5], ptype[6], tri_zero);
    if ((plat_frames % 60) == 0)
        plat_log("gs: f=%llu kicks=%u prims=%u tris=%u spr=%u px=%u up=%u/%u regw=%u\n", (unsigned long long)plat_frames,
                 gsw_st.kicks, gsw_st.prims, gsw_st.tris, gsw_st.sprites, gsw_st.pixels, gsw_st.uploads, gsw_st.upload_px, gsw_st.regw);
}
