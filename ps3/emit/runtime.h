/* Runtime C de la emision completa (tarea 1.6).
 *
 * Memoria del guest plana y little-endian. No hay diario (eso es solo del
 * difftest): aqui prima que el codigo generado compile rapido.
 *
 * Los nombres r/hi/lo/hi1/lo1/fpr/facc/cc los usa el codigo emitido por
 * ps3/backend_c.py. La implementacion de las funciones nativas (hle_*) llega
 * en la tarea 1.7.
 */
#ifndef CVS2_EMIT_RUNTIME_H
#define CVS2_EMIT_RUNTIME_H

#include <stdint.h>
#include <string.h>
#include <math.h>

#ifndef GUEST_SIZE
#define GUEST_SIZE 0x12100000u         /* cubre RAM + paginas de hardware 0x1200xxxx */
#endif

#define ADDR(reg, off) ((uint32_t)((uint32_t)r[reg] + (uint32_t)(int32_t)(off)))

extern uint8_t *M;
extern int guest_fault;
extern uint64_t guest_calls;
extern uint64_t plat_max_calls;
extern uint64_t r[32], hi, lo, hi1, lo1;
extern uint32_t fpr[32], facc[2], fcr31;
extern int cc;

void guest_call(uint32_t addr);
void rt_unimpl(uint32_t addr);
void plat_hle_call(const char *name, uint32_t addr);
void plat_unimpl(uint32_t addr);
void plat_bad_sp(uint32_t addr);
void plat_check_sp(uint32_t addr);
void plat_sp_note(uint32_t pc, uint64_t sp);
void plat_deep(uint32_t addr, int depth);
void plat_leak(uint32_t addr, uint64_t before, uint64_t after);
void plat_ret_pc(uint32_t pc);
void plat_pc(uint32_t pc);
void plat_stop(void);
void plat_frame(void);

static inline uint8_t rd8(uint32_t a)
{
    if (a >= GUEST_SIZE) { guest_fault = 1; return 0; }
    return M[a];
}
static inline uint16_t rd16(uint32_t a)
{
    uint16_t v; if (a > GUEST_SIZE - 2u) { guest_fault = 1; return 0; }
    memcpy(&v, M + a, 2); return v;
}
static inline uint32_t rd32(uint32_t a)
{
    uint32_t v; if (a > GUEST_SIZE - 4u) { guest_fault = 1; return 0; }
    memcpy(&v, M + a, 4); return v;
}
static inline uint64_t rd64(uint32_t a)
{
    uint64_t v; if (a > GUEST_SIZE - 8u) { guest_fault = 1; return 0; }
    memcpy(&v, M + a, 8); return v;
}
static inline void wr8(uint32_t a, uint32_t v)
{
    if (a >= GUEST_SIZE) { guest_fault = 1; return; }
    M[a] = (uint8_t)v;
}
static inline void wr16(uint32_t a, uint32_t v)
{
    if (a > GUEST_SIZE - 2u) { guest_fault = 1; return; }
    v &= 0xffffu; memcpy(M + a, &v, 2);
}
static inline void wr32(uint32_t a, uint32_t v)
{
    if (a > GUEST_SIZE - 4u) { guest_fault = 1; return; }
    memcpy(M + a, &v, 4);
}
static inline void wr64(uint32_t a, uint64_t v)
{
    if (a > GUEST_SIZE - 8u) { guest_fault = 1; return; }
    memcpy(M + a, &v, 8);
}

static inline uint64_t s32(uint32_t v) { return (uint64_t)(int64_t)(int32_t)v; }
static inline uint64_t s16(uint32_t v) { return (uint64_t)(int64_t)(int16_t)(v & 0xffffu); }
static inline uint64_t s8(uint32_t v)  { return (uint64_t)(int64_t)(int8_t)(v & 0xffu); }

static inline void lwl(uint64_t *p, uint32_t a)
{
    uint32_t k = a & 3u, v = (uint32_t)*p, mem = rd32(a & ~3u);
    static const uint32_t mask[4] = { 0x00ffffffu, 0x0000ffffu, 0x000000ffu, 0u };
    static const unsigned sh[4] = { 24, 16, 8, 0 };
    *p = s32((v & mask[k]) | (mem << sh[k]));
}
static inline void lwr(uint64_t *p, uint32_t a)
{
    uint32_t k = a & 3u, mem = rd32(a & ~3u);
    static const uint32_t mask[4] = { 0u, 0xff000000u, 0xffff0000u, 0xffffff00u };
    uint32_t v = ((uint32_t)*p & mask[k]) | (mem >> (k * 8u));
    if (k == 0) *p = s32(v); else *p = (*p & 0xffffffff00000000ULL) | v;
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
    lo = s32((uint32_t)p); hi = s32((uint32_t)(p >> 32));
}
static inline void multu32(uint32_t a, uint32_t b)
{
    uint64_t p = (uint64_t)a * (uint64_t)b;
    lo = s32((uint32_t)p); hi = s32((uint32_t)(p >> 32));
}
static inline void div32(uint32_t a, uint32_t b)
{
    int32_t x = (int32_t)a, y = (int32_t)b;
    if (y == 0) { lo = (x >= 0) ? 0xffffffffffffffffULL : 0; hi = s32(a); return; }
    lo = s32((uint32_t)(x / y)); hi = s32((uint32_t)(x % y));
}
static inline void divu32(uint32_t a, uint32_t b)
{
    if (b == 0) { lo = 0xffffffffffffffffULL; hi = s32(a); return; }
    lo = s32(a / b); hi = s32(a % b);
}
static inline void mult1_32(uint32_t a, uint32_t b)
{
    int64_t p = (int64_t)(int32_t)a * (int64_t)(int32_t)b;
    lo1 = s32((uint32_t)p); hi1 = s32((uint32_t)(p >> 32));
}
static inline void div1_32(uint32_t a, uint32_t b)
{
    int32_t x = (int32_t)a, y = (int32_t)b;
    if (y == 0) { lo1 = (x >= 0) ? 0xffffffffffffffffULL : 0; hi1 = s32(a); return; }
    lo1 = s32((uint32_t)(x / y)); hi1 = s32((uint32_t)(x % y));
}
static inline void divu1_32(uint32_t a, uint32_t b)
{
    if (b == 0) { lo1 = 0xffffffffffffffffULL; hi1 = s32(a); return; }
    lo1 = s32(a / b); hi1 = s32(a % b);
}

static inline float ff(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
static inline uint32_t fb(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
static inline void fpu_setcc(int v)
{
    cc = v ? 1 : 0;
    fcr31 = (fcr31 & ~(1u << 23)) | ((uint32_t)cc << 23);
}
static inline void fpu_cmp(int fn, uint32_t a, uint32_t b)
{
    float x = ff(a), y = ff(b);
    int u = isnan(x) || isnan(y);
    int v = 0;
    switch (fn) {
    case 48: v = 0; break;
    case 49: v = u; break;
    case 50: v = !u && x == y; break;
    case 51: v = u || x == y; break;
    case 52: v = !u && x < y; break;
    case 53: v = u || x < y; break;
    case 54: v = !u && x <= y; break;
    case 55: v = u || x <= y; break;
    case 56: v = 0; break;
    case 57: v = u || !(x <= y); break;
    case 58: v = !u && x == y; break;
    case 59: v = !u && x != y; break;
    case 60: v = !u && x < y; break;
    case 61: v = !u && !(x >= y); break;
    case 62: v = !u && x <= y; break;
    case 63: v = !u && !(x > y); break;
    }
    fpu_setcc(v);
}

#endif
