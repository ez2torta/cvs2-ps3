/* Runtime C minimo para el backend de validacion y los difftests (tarea 1.5).
 *
 * Memoria del guest plana, little-endian, direcciones absolutas 0..MEMSZ.
 * `M` lo fija el runner. Cada escritura se anota en un diario para comparar
 * el estado de memoria entre el interprete y el codigo traducido.
 */
#ifndef CVS2_C_RUNTIME_H
#define CVS2_C_RUNTIME_H

#include <stdint.h>
#include <string.h>
#include <math.h>

#ifndef MEMSZ
#define MEMSZ 0x200000u
/* hooks de depuracion del backend: en el difftest son no-ops */
static inline void plat_check_sp(uint32_t a) { (void)a; }
static inline void plat_ret_pc(uint32_t a) { (void)a; }
static inline void plat_pc(uint32_t a) { (void)a; }
static inline void plat_sp_note(uint32_t a, uint64_t v) { (void)a; (void)v; }
static inline void plat_deep(uint32_t a, int d) { (void)a; (void)d; }
static inline void plat_leak(uint32_t a, uint64_t b, uint64_t c) { (void)a; (void)b; (void)c; }

#endif

extern uint32_t fpr[32];
extern uint32_t facc[2];
extern uint32_t fcr31;
extern int cc;

static inline float ff(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
static inline uint32_t fb(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }

static inline void fpu_setcc(int v)
{
    cc = v ? 1 : 0;
    fcr31 = (fcr31 & ~(1u << 23)) | ((uint32_t)cc << 23);
}

/* condiciones c.<op>.s (MIPS COP1 fmt 16, fn 48..63) */
static inline void fpu_cmp(int fn, uint32_t a, uint32_t b)
{
    float x = ff(a), y = ff(b);
    int u = isnan(x) || isnan(y);
    int v = 0;
    switch (fn) {
    case 48: v = 0; break;                       /* c.f.s   */
    case 49: v = u; break;                       /* c.un.s  */
    case 50: v = !u && x == y; break;            /* c.eq.s  */
    case 51: v = u || x == y; break;             /* c.ueq.s */
    case 52: v = !u && x < y; break;             /* c.olt.s */
    case 53: v = u || x < y; break;              /* c.ult.s */
    case 54: v = !u && x <= y; break;            /* c.ole.s */
    case 55: v = u || x <= y; break;             /* c.ule.s */
    case 56: v = 0; break;                       /* c.sf.s  */
    case 57: v = u || !(x <= y); break;          /* c.ngle.s*/
    case 58: v = !u && x == y; break;            /* c.seq.s */
    case 59: v = !u && x != y; break;            /* c.ngl.s */
    case 60: v = !u && x < y; break;             /* c.lt.s  */
    case 61: v = !u && !(x >= y); break;         /* c.nge.s */
    case 62: v = !u && x <= y; break;            /* c.le.s  */
    case 63: v = !u && !(x > y); break;          /* c.ngt.s */
    }
    fpu_setcc(v);
}

#define ADDR(reg, off) ((uint32_t)((uint32_t)r[reg] + (uint32_t)(int32_t)(off)))

extern uint8_t *M;
extern int mem_bad;
extern int jov;
extern int jcount;
extern uint32_t jaddr[8192];
extern uint32_t jval_lo[8192];
extern uint32_t jval_hi[8192];
extern uint8_t jsz[8192];

static inline void jrec(uint32_t a, uint64_t v, unsigned sz)
{
    if (jcount >= 8192) { jov = 1; return; }
    jaddr[jcount] = a;
    jsz[jcount] = (uint8_t)sz;
    jval_lo[jcount] = (uint32_t)v;
    jval_hi[jcount] = (uint32_t)(v >> 32);
    jcount++;
}

static inline uint8_t rd8(uint32_t a)
{
    if (a >= MEMSZ) { mem_bad = 1; return 0; }
    return M[a];
}

static inline uint16_t rd16(uint32_t a)
{
    uint16_t v;
    if (a > MEMSZ - 2u) { mem_bad = 1; return 0; }
    memcpy(&v, M + a, 2);
    return v;
}

static inline uint32_t rd32(uint32_t a)
{
    uint32_t v;
    if (a > MEMSZ - 4u) { mem_bad = 1; return 0; }
    memcpy(&v, M + a, 4);
    return v;
}

static inline uint64_t rd64(uint32_t a)
{
    uint64_t v;
    if (a > MEMSZ - 8u) { mem_bad = 1; return 0; }
    memcpy(&v, M + a, 8);
    return v;
}

static inline void wr8(uint32_t a, uint32_t v)
{
    if (a >= MEMSZ) { mem_bad = 1; return; }
    jrec(a, v & 0xffu, 1);
    M[a] = (uint8_t)v;
}

static inline void wr16(uint32_t a, uint32_t v)
{
    if (a > MEMSZ - 2u) { mem_bad = 1; return; }
    jrec(a, v & 0xffffu, 2);
    v &= 0xffffu;
    memcpy(M + a, &v, 2);
}

static inline void wr32(uint32_t a, uint32_t v)
{
    if (a > MEMSZ - 4u) { mem_bad = 1; return; }
    jrec(a, v, 4);
    memcpy(M + a, &v, 4);
}

static inline void wr64(uint32_t a, uint64_t v)
{
    if (a > MEMSZ - 8u) { mem_bad = 1; return; }
    jrec(a, v, 8);
    memcpy(M + a, &v, 8);
}

/* extensiones de la maquina: los resultados de 32 bits se extienden a 64 */
static inline uint64_t gse32(uint32_t v) { return (uint64_t)(int64_t)(int32_t)v; }
static inline uint64_t gse16(uint32_t v) { return (uint64_t)(int64_t)(int16_t)(v & 0xffffu); }
static inline uint64_t gse8(uint32_t v)  { return (uint64_t)(int64_t)(int8_t)(v & 0xffu); }

/* LWL/LWR/SWL/SWR con la semantica del R5900 (PCSX2) */
static inline void lwl(uint64_t *p, uint32_t a)
{
    uint32_t k = a & 3u, v = (uint32_t)*p, mem = rd32(a & ~3u);
    static const uint32_t mask[4] = { 0x00ffffffu, 0x0000ffffu, 0x000000ffu, 0u };
    static const unsigned sh[4] = { 24, 16, 8, 0 };
    *p = gse32((v & mask[k]) | (mem << sh[k]));
}

static inline void lwr(uint64_t *p, uint32_t a)
{
    uint32_t k = a & 3u, mem = rd32(a & ~3u);
    static const uint32_t mask[4] = { 0u, 0xff000000u, 0xffff0000u, 0xffffff00u };
    uint32_t v = ((uint32_t)*p & mask[k]) | (mem >> (k * 8u));
    if (k == 0) *p = gse32(v);
    else *p = (*p & 0xffffffff00000000ULL) | v;
}

static inline void swl(uint64_t *p, uint32_t a)
{
    uint32_t k = a & 3u, v = (uint32_t)*p, mem = rd32(a & ~3u);
    static const uint32_t mask[4] = { 0xffffff00u, 0xffff0000u, 0xff000000u, 0u };
    static const unsigned sh[4] = { 24, 16, 8, 0 };
    wr32(a & ~3u, (v >> sh[k]) | (mem & mask[k]));
}

static inline void swr(uint64_t *p, uint32_t a)
{
    uint32_t k = a & 3u, v = (uint32_t)*p, mem = rd32(a & ~3u);
    static const uint32_t mask[4] = { 0u, 0x000000ffu, 0x0000ffffu, 0x00ffffffu };
    static const unsigned sh[4] = { 0, 8, 16, 24 };
    wr32(a & ~3u, (v << sh[k]) | (mem & mask[k]));
}

static inline void mult32(uint32_t a, uint32_t b)
{
    int64_t p = (int64_t)(int32_t)a * (int64_t)(int32_t)b;
    /* hi/lo son globales del runner; LO/HI se extienden con signo */
    extern uint64_t hi, lo;
    lo = gse32((uint32_t)p);
    hi = gse32((uint32_t)(p >> 32));
}

static inline void multu32(uint32_t a, uint32_t b)
{
    uint64_t p = (uint64_t)a * (uint64_t)b;
    extern uint64_t hi, lo;
    lo = gse32((uint32_t)p);
    hi = gse32((uint32_t)(p >> 32));
}

static inline void div32(uint32_t a, uint32_t b)
{
    extern uint64_t hi, lo;
    int32_t x = (int32_t)a, y = (int32_t)b;
    if (y == 0) { lo = (x >= 0) ? 0xffffffffffffffffULL : 0; hi = gse32(a); return; }
    lo = gse32((uint32_t)(x / y));
    hi = gse32((uint32_t)(x % y));
}

static inline void divu32(uint32_t a, uint32_t b)
{
    extern uint64_t hi, lo;
    if (b == 0) { lo = 0xffffffffffffffffULL; hi = gse32(a); return; }
    lo = gse32(a / b);
    hi = gse32(a % b);
}

static inline void mult1_32(uint32_t a, uint32_t b)
{
    int64_t p = (int64_t)(int32_t)a * (int64_t)(int32_t)b;
    extern uint64_t hi1, lo1;
    lo1 = gse32((uint32_t)p);
    hi1 = gse32((uint32_t)(p >> 32));
}

static inline void div1_32(uint32_t a, uint32_t b)
{
    extern uint64_t hi1, lo1;
    int32_t x = (int32_t)a, y = (int32_t)b;
    if (y == 0) { lo1 = (x >= 0) ? 0xffffffffffffffffULL : 0; hi1 = gse32(a); return; }
    lo1 = gse32((uint32_t)(x / y));
    hi1 = gse32((uint32_t)(x % y));
}

static inline void divu1_32(uint32_t a, uint32_t b)
{
    extern uint64_t hi1, lo1;
    if (b == 0) { lo1 = 0xffffffffffffffffULL; hi1 = gse32(a); return; }
    lo1 = gse32(a / b);
    hi1 = gse32(a % b);
}

#endif
