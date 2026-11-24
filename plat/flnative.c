/* Versiones nativas de las rutinas fl* (matematica de vectores/matrices y
 * flMemcpy).  Mismas formulas que upstream/src/flmath.c y rt.c, pero leyendo
 * y escribiendo la memoria del guest con rd32/wr32 (orden de bytes correcto
 * tambien en la PPU big-endian).  Sin esto eran no-op: las matrices de
 * mundo/camara quedaban sin calcular y flMemcpy no copiaba nada. */
#include <math.h>
#include <string.h>
#include "runtime.h"
#include "flnative.h"

static float gf(uint32_t a) { return ff(rd32(a)); }
static void pf(uint32_t a, float v) { wr32(a, fb(v)); }

/* m[i][j] con filas de 4 floats */
static float mm(uint32_t m, int i, int j) { return gf(m + (uint32_t)(i * 4 + j) * 4u); }

int fl_native_hle(const char *name)
{
    uint32_t a0 = (uint32_t)r[4], a1 = (uint32_t)r[5], a2 = (uint32_t)r[6];
    int i, j;

    if (!strcmp(name, "flMemcpy")) {
        int n = (int)a2;
        if (n <= 0 || a0 == a1) return 1;
        if (a0 + (uint32_t)n <= a1 || a1 + (uint32_t)n <= a0) {
            memcpy(mem_ptr(a0, (uint32_t)n), mem_ptr(a1, (uint32_t)n), (size_t)n);
        } else {                               /* solapadas: copia hacia delante byte a byte, como upstream */
            for (; n > 0; n--) wr8(a0++, rd8(a1++));
        }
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
