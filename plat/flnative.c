/* Versiones nativas de las rutinas fl* (matematica de vectores/matrices y
 * flMemcpy).  Mismas formulas que upstream/src/flmath.c y rt.c, pero leyendo
 * y escribiendo la memoria del guest con rd32/wr32 (orden de bytes correcto
 * tambien en la PPU big-endian).  Sin esto eran no-op: las matrices de
 * mundo/camara quedaban sin calcular y flMemcpy no copiaba nada. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include "runtime.h"
#include "flnative.h"
#include "plat.h"

static float gf(uint32_t a) { return ff(rd32(a)); }
static void pf(uint32_t a, float v) { wr32(a, fb(v)); }

/* m[i][j] con filas de 4 floats */
static float mm(uint32_t m, int i, int j) { return gf(m + (uint32_t)(i * 4 + j) * 4u); }

extern uint32_t plat_last_fn;
int fl_native_hle(const char *name)
{
    uint32_t a0 = (uint32_t)r[4], a1 = (uint32_t)r[5], a2 = (uint32_t)r[6];
    int i, j;

    if (!strcmp(name, "flMemcpy")) {
        int n = (int)a2;
        if (plat_watch_addr && a0 < plat_watch_addr + plat_watch_size && a0 + (uint32_t)n > plat_watch_addr) plat_log("[watch] flMemcpy dst=%08x src=%08x n=%d fn=%08x ra=%08x\n", a0, a1, n, plat_last_fn, (uint32_t)r[31]);
        if (n <= 0 || a0 == a1) return 1;
        if (a0 + (uint32_t)n <= a1 || a1 + (uint32_t)n <= a0) {
            memcpy(mem_ptr(a0, (uint32_t)n), mem_ptr(a1, (uint32_t)n), (size_t)n);
        } else {                               /* solapadas: copia hacia delante byte a byte, como upstream */
            for (; n > 0; n--) wr8(a0++, rd8(a1++));
        }
        return 1;
    }
    /* sceDmaDebug(src, dst, pitch, w, rows): tilepatch.py de upstream sustituye
     * los tres bucles de copia de tiles de flTransSS por esta llamada (copia
     * `rows` filas de `w` bytes de src contiguo a dst con paso `pitch`) y
     * devuelve w*rows para avanzar el puntero de origen.  Sin esto los
     * 128x128 de los luchadores quedaban en cero. */
    if (!strcmp(name, "sceDmaDebug")) {
        uint32_t src = a0, dst = a1, pitch = a2, w = (uint32_t)r[7], rows = (uint32_t)r[8];
        if ((int32_t)w <= 0) { r[2] = 0; r[3] = 0; return 1; }
        for (uint32_t y = 0; y < rows; y++, dst += pitch, src += w)
            memcpy(mem_ptr(dst, w), mem_ptr(src, w), w);
        r[2] = (uint64_t)(uint32_t)(w * rows); r[3] = 0;
        return 1;
    }
    if (!strcmp(name, "flvecApplyMat") || !strcmp(name, "apply_mat")) {
        float x = gf(a1), y = gf(a1 + 4), z = gf(a1 + 8), w = gf(a1 + 12), o[4];
        for (i = 0; i < 4; i++) o[i] = mm(a2, 0, i) * x + mm(a2, 1, i) * y + mm(a2, 2, i) * z + mm(a2, 3, i) * w;
        if (name[0] == 'a') {                  /* apply_mat: x e y a punto fijo 12.4 */
            for (i = 0; i < 2; i++) {
                float f = o[i] * 16.0f;
                int32_t v = f >= 2147483648.0f ? 0x7fffffff : f <= -2147483648.0f ? (int32_t)0x80000000 : (int32_t)f;
                wr32(a0 + (uint32_t)i * 4u, (uint32_t)v);
            }
            pf(a0 + 8, o[2]); pf(a0 + 12, o[3]);
        } else {
            for (i = 0; i < 4; i++) pf(a0 + (uint32_t)i * 4u, o[i]);
        }
        return 1;
    }
    if (!strcmp(name, "flvecApplyMat33")) {
        float x = gf(a1), y = gf(a1 + 4), z = gf(a1 + 8), o[3];
        for (i = 0; i < 3; i++) o[i] = mm(a2, 0, i) * x + mm(a2, 1, i) * y + mm(a2, 2, i) * z;
        for (i = 0; i < 3; i++) pf(a0 + (uint32_t)i * 4u, o[i]);
        return 1;
    }
    if (!strcmp(name, "flmatMul")) {           /* dst = a * b (4x4) */
        float o[4][4];
        for (i = 0; i < 4; i++) for (j = 0; j < 4; j++)
            o[i][j] = mm(a2, 0, j) * mm(a1, i, 0) + mm(a2, 1, j) * mm(a1, i, 1) +
                      mm(a2, 2, j) * mm(a1, i, 2) + mm(a2, 3, j) * mm(a1, i, 3);
        { static int bl; int bad = 0; for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) if (fabsf(o[i][j]) > 1e30f || o[i][j] != o[i][j]) bad = 1;
          if (bad && getenv("CVS2_VIFLOG") && bl++ < 3) { fprintf(stderr, "flmatMul BAD dst=%08x a=%08x b=%08x\n", a0, a1, a2);
            for (i = 0; i < 4; i++) fprintf(stderr, "  A %g %g %g %g | B %g %g %g %g | O %g %g %g %g\n", mm(a1,i,0), mm(a1,i,1), mm(a1,i,2), mm(a1,i,3), mm(a2,i,0), mm(a2,i,1), mm(a2,i,2), mm(a2,i,3), o[i][0], o[i][1], o[i][2], o[i][3]); } }
        for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) pf(a0 + (uint32_t)(i * 4 + j) * 4u, o[i][j]);
        return 1;
    }
    if (!strcmp(name, "flmatMul33")) {         /* 3x3 superior izquierdo */
        float o[3][3];
        for (i = 0; i < 3; i++) for (j = 0; j < 3; j++)
            o[i][j] = mm(a2, 0, j) * mm(a1, i, 0) + mm(a2, 1, j) * mm(a1, i, 1) + mm(a2, 2, j) * mm(a1, i, 2);
        for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) pf(a0 + (uint32_t)(i * 4 + j) * 4u, o[i][j]);
        return 1;
    }
    if (!strcmp(name, "flvecNormalize")) {
        float x = gf(a0), y = gf(a0 + 4), z = gf(a0 + 8);
        float l = x * x + y * y + z * z;
        float q = l > 0 ? 1.0f / sqrtf(l) : 0;
        { static int nl; if ((l == 0 || l > 1e30f || l != l) && getenv("CVS2_VIFLOG") && nl++ < 6) fprintf(stderr, "flvecNormalize BAD at=%08x v=(%g %g %g) l=%g\n", a0, x, y, z, l); }
        pf(a0, x * q); pf(a0 + 4, y * q); pf(a0 + 8, z * q);
        return 1;
    }
    if (!strcmp(name, "flvecOuterProduct")) {
        float ax = gf(a1), ay = gf(a1 + 4), az = gf(a1 + 8);
        float bx = gf(a2), by = gf(a2 + 4), bz = gf(a2 + 8);
        pf(a0, ay * bz - by * az); pf(a0 + 4, az * bx - bz * ax); pf(a0 + 8, ax * by - bx * ay);
        return 1;
    }
    if (!strcmp(name, "flSqrt")) {             /* arg f12 -> resultado f0 */
        fpr[0] = fb(sqrtf(ff(fpr[12])));
        return 1;
    }
    return 0;
}

/* ---- sceVu0*: macro-VU0 de libvu0, atendidas por direccion (plat_unimpl) ---- */
static void v4(uint32_t a, float x, float y, float z, float w) { pf(a, x); pf(a + 4, y); pf(a + 8, z); pf(a + 12, w); }
static float vc(uint32_t a, int i) { return gf(a + (uint32_t)i * 4u); }

int vu0_native(uint32_t addr)
{
    uint32_t a0 = (uint32_t)r[4], a1 = (uint32_t)r[5], a2 = (uint32_t)r[6];
    float t = ff((uint32_t)fpr[12]);
    int i, j;
    static int warned[64];
    switch (addr) {
    case 0x102c10: {                                    /* ApplyMatrix(v0, m, v1) */
        float x = vc(a2, 0), y = vc(a2, 1), z = vc(a2, 2), w = vc(a2, 3), o[4];
        for (i = 0; i < 4; i++) o[i] = mm(a1, 0, i) * x + mm(a1, 1, i) * y + mm(a1, 2, i) * z + mm(a1, 3, i) * w;
        v4(a0, o[0], o[1], o[2], o[3]); return 1;
    }
    case 0x102c40: {                                    /* MulMatrix(m0, m1, m2) = m1 * m2 */
        float o[4][4];
        for (i = 0; i < 4; i++) for (j = 0; j < 4; j++)
            o[i][j] = mm(a1, i, 0) * mm(a2, 0, j) + mm(a1, i, 1) * mm(a2, 1, j) + mm(a1, i, 2) * mm(a2, 2, j) + mm(a1, i, 3) * mm(a2, 3, j);
        for (i = 0; i < 4; i++) v4(a0 + (uint32_t)i * 16u, o[i][0], o[i][1], o[i][2], o[i][3]);
        return 1;
    }
    case 0x102c88: {                                    /* OuterProduct(v0, v1, v2): producto vectorial, w=0 */
        float ax = vc(a1, 0), ay = vc(a1, 1), az = vc(a1, 2), bx = vc(a2, 0), by = vc(a2, 1), bz = vc(a2, 2);
        v4(a0, ay * bz - az * by, az * bx - ax * bz, ax * by - ay * bx, 0.0f); return 1;
    }
    case 0x102ca8: {                                    /* InnerProduct(v0, v1) -> f0 */
        float s = vc(a0, 0) * vc(a1, 0) + vc(a0, 1) * vc(a1, 1) + vc(a0, 2) * vc(a1, 2);
        fpr[0] = fb(s); return 1;
    }
    case 0x102cd0: {                                    /* Normalize(v0, v1): xyz unitario, w=0 */
        float x = vc(a1, 0), y = vc(a1, 1), z = vc(a1, 2), l = x * x + y * y + z * z, q = l > 0 ? 1.0f / sqrtf(l) : 0;
        v4(a0, x * q, y * q, z * q, 0.0f); return 1;
    }
    case 0x102d08: {                                    /* TransposeMatrix(m0, m1) */
        float o[4][4];
        for (i = 0; i < 4; i++) for (j = 0; j < 4; j++) o[i][j] = mm(a1, j, i);
        for (i = 0; i < 4; i++) v4(a0 + (uint32_t)i * 16u, o[i][0], o[i][1], o[i][2], o[i][3]);
        return 1;
    }
    case 0x102d50: {                                    /* InversMatrix(m0, m1): rotacion ortonormal + traslacion */
        float o[4][4];
        for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) o[i][j] = mm(a1, j, i);
        for (j = 0; j < 3; j++) o[3][j] = -(mm(a1, 3, 0) * o[0][j] + mm(a1, 3, 1) * o[1][j] + mm(a1, 3, 2) * o[2][j]);
        for (i = 0; i < 3; i++) o[i][3] = 0.0f;
        o[3][3] = 1.0f;
        for (i = 0; i < 4; i++) v4(a0 + (uint32_t)i * 16u, o[i][0], o[i][1], o[i][2], o[i][3]);
        return 1;
    }
    case 0x102dc0: { float q = ff((uint32_t)fpr[12]); (void)q;
        float d = 1.0f / ff((uint32_t)fpr[12]);
        v4(a0, vc(a1, 0) * d, vc(a1, 1) * d, vc(a1, 2) * d, vc(a1, 3) * d); return 1; }   /* DivVector(v0, v1, q) */
    case 0x102de0: {
        float d = 1.0f / ff((uint32_t)fpr[12]);
        v4(a0, vc(a1, 0) * d, vc(a1, 1) * d, vc(a1, 2) * d, vc(a1, 3)); return 1; }       /* DivVectorXYZ */
    case 0x102e00: case 0x103770: {                     /* InterVector(v0, v1, v2, t) */
        float u = 1.0f - t;
        v4(a0, vc(a1, 0) * t + vc(a2, 0) * u, vc(a1, 1) * t + vc(a2, 1) * u, vc(a1, 2) * t + vc(a2, 2) * u,
           addr == 0x102e00 ? vc(a1, 3) * t + vc(a2, 3) * u : vc(a1, 3));
        return 1;
    }
    case 0x102e28: v4(a0, vc(a1, 0) + vc(a2, 0), vc(a1, 1) + vc(a2, 1), vc(a1, 2) + vc(a2, 2), vc(a1, 3) + vc(a2, 3)); return 1;
    case 0x102e40: v4(a0, vc(a1, 0) - vc(a2, 0), vc(a1, 1) - vc(a2, 1), vc(a1, 2) - vc(a2, 2), vc(a1, 3) - vc(a2, 3)); return 1;
    case 0x102e58: v4(a0, vc(a1, 0) * vc(a2, 0), vc(a1, 1) * vc(a2, 1), vc(a1, 2) * vc(a2, 2), vc(a1, 3) * vc(a2, 3)); return 1;
    case 0x102e70: v4(a0, vc(a1, 0) * t, vc(a1, 1) * t, vc(a1, 2) * t, vc(a1, 3) * t); return 1;   /* ScaleVector(v0, v1, s) */
    case 0x1037a0: v4(a0, vc(a1, 0) * t, vc(a1, 1) * t, vc(a1, 2) * t, vc(a1, 3)); return 1;
    case 0x102e88: {                                    /* TransMatrix(m0, m1, tv) */
        for (i = 0; i < 3; i++) v4(a0 + (uint32_t)i * 16u, mm(a1, i, 0), mm(a1, i, 1), mm(a1, i, 2), mm(a1, i, 3));
        v4(a0 + 48, mm(a1, 3, 0) + vc(a2, 0), mm(a1, 3, 1) + vc(a2, 1), mm(a1, 3, 2) + vc(a2, 2), mm(a1, 3, 3));
        return 1;
    }
    case 0x102ef0: case 0x102f00: {                     /* FTOI4 / FTOI0 (v0 enteros, v1 flotantes) */
        float k = addr == 0x102ef0 ? 16.0f : 1.0f;
        for (i = 0; i < 4; i++) { float f = vc(a1, i) * k; wr32(a0 + (uint32_t)i * 4u, (uint32_t)(int32_t)(f >= 2147483648.0f ? 2147483647.0f : f <= -2147483648.0f ? -2147483648.0f : f)); }
        return 1;
    }
    case 0x102f10: case 0x102f20: {                     /* ITOF4 / ITOF0 */
        float k = addr == 0x102f10 ? 1.0f / 16.0f : 1.0f;
        for (i = 0; i < 4; i++) pf(a0 + (uint32_t)i * 4u, (float)(int32_t)rd32(a1 + (uint32_t)i * 4u) * k);
        return 1;
    }
    case 0x102f30:                                      /* UnitMatrix(m) */
        v4(a0, 1, 0, 0, 0); v4(a0 + 16, 0, 1, 0, 0); v4(a0 + 32, 0, 0, 1, 0); v4(a0 + 48, 0, 0, 0, 1); return 1;
    case 0x102fd0: case 0x103078: case 0x103120: {      /* RotMatrixZ/X/Y(m0, m1, rot): m0 = m1 * R */
        float c = cosf(t), s = sinf(t), R[4][4] = {{1,0,0,0},{0,1,0,0},{0,0,1,0},{0,0,0,1}}, o[4][4];
        if (addr == 0x102fd0) { R[0][0] = c; R[0][1] = s; R[1][0] = -s; R[1][1] = c; }
        else if (addr == 0x103078) { R[1][1] = c; R[1][2] = s; R[2][1] = -s; R[2][2] = c; }
        else { R[0][0] = c; R[0][2] = -s; R[2][0] = s; R[2][2] = c; }
        for (i = 0; i < 4; i++) for (j = 0; j < 4; j++)
            o[i][j] = mm(a1, i, 0) * R[0][j] + mm(a1, i, 1) * R[1][j] + mm(a1, i, 2) * R[2][j] + mm(a1, i, 3) * R[3][j];
        for (i = 0; i < 4; i++) v4(a0 + (uint32_t)i * 16u, o[i][0], o[i][1], o[i][2], o[i][3]);
        return 1;
    }
    case 0x103218: {                                    /* ClampVector(v0, v1, min, max) con min en f12, max en f13 */
        float lo = ff((uint32_t)fpr[12]), hi = ff((uint32_t)fpr[13]);
        for (i = 0; i < 4; i++) { float f = vc(a1, i); pf(a0 + (uint32_t)i * 4u, f < lo ? lo : f > hi ? hi : f); }
        return 1;
    }
    case 0x1036b0: case 0x103708: case 0x1037b8: case 0x103800: case 0x103860: case 0x102f58: {
        int k = (int)((addr - 0x102c10) >> 3) & 63;
        if (!warned[k]) { warned[k] = 1; plat_log("sceVu0 sin implementar: %08x (RotTransPers/Clip/ecossin)\n", addr); }
        return 0;
    }
    }
    return 0;
}

