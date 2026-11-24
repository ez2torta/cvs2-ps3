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

#if defined(__PPU__) || (defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
#define CVS2_GUEST_BSWAP 1
#endif

#ifndef GUEST_SIZE
#define GUEST_SIZE 0x12100000u         /* cubre RAM + paginas de hardware 0x1200xxxx */
#endif
#ifndef GUEST_RAM
#define GUEST_RAM GUEST_SIZE
#endif
#ifndef HW_SIZE
#define HW_SIZE 0x200000u
#endif

#define ADDR(reg, off) ((uint32_t)((uint32_t)r[reg] + (uint32_t)(int32_t)(off)))

extern uint8_t *M;
extern uint8_t *SCRATCH;             /* scratchpad del EE: 16 KB en 0x70000000 */
extern uint32_t plat_watch_addr;     /* depuracion: avisa de escrituras a esta direccion */
extern uint32_t plat_watch_size;
void plat_watch_wr32(uint32_t a, uint32_t v);
extern int guest_fault;
extern uint64_t guest_calls;
extern uint64_t plat_max_calls;
extern uint64_t r[32], rh[32], hi, lo, hi1, lo1;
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
void plat_set_intc(int cause, uint32_t handler);
void plat_stop(void);
void plat_frame(void);

/* colas DMA (plat/dma.c): flPS2DmaAddQueue acumula y flPS2DmaWait vacia */
void dma_add_queue(uint32_t entry, uint32_t control);
void dma_flush(void);

extern uint8_t *HW;

static inline uint8_t *mem_ptr(uint32_t a, uint32_t n)
{
    /* Scratchpad del EE y su alias uncached (0xf0000000 = 0x80000000|0x70000000). */
    if ((a & 0xffffc000u) == 0x70000000u || (a & 0xffffc000u) == 0xf0000000u)
        return SCRATCH + (a & 0x3fffu);
#ifdef CVS2_HW_PAGE
    if (a >= 0x10000000u)
        return HW + ((a - 0x10000000u) & (HW_SIZE - 1u));
    if (a > GUEST_RAM - n) { guest_fault = 1; return HW; }
    return M + a;
#else
    if (a > GUEST_SIZE - n) { guest_fault = 1; return M; }
    return M + a;
#endif
}

static inline uint8_t rd8(uint32_t a)
{
    return *mem_ptr(a, 1);
}
static inline uint16_t rd16(uint32_t a)
{
    uint16_t v; memcpy(&v, mem_ptr(a, 2), 2);
#ifdef CVS2_GUEST_BSWAP
    v = (uint16_t)((v >> 8) | (v << 8));
#endif
    return v;
}
static inline uint32_t rd32(uint32_t a)
{
    uint32_t v; memcpy(&v, mem_ptr(a, 4), 4);
#ifdef CVS2_GUEST_BSWAP
    v = __builtin_bswap32(v);
#endif
    return v;
}
static inline uint64_t rd64(uint32_t a)
{
    uint64_t v; memcpy(&v, mem_ptr(a, 8), 8);
#ifdef CVS2_GUEST_BSWAP
    v = __builtin_bswap64(v);
#endif
    return v;
}
static inline void wr8(uint32_t a, uint32_t v)
{
#ifdef CVS2_WATCH_ALL
    if (plat_watch_addr && a >= plat_watch_addr && a < plat_watch_addr + plat_watch_size)
        plat_watch_wr32(a, v & 0xffu);
#endif
    *mem_ptr(a, 1) = (uint8_t)v;
}
static inline void wr16(uint32_t a, uint32_t v)
{
    if (plat_watch_addr && a >= plat_watch_addr && a < plat_watch_addr + plat_watch_size)
        plat_watch_wr32(a, v & 0xffffu);
    /* OJO: v es uint32_t; en big-endian memcpy(&v, 2) copiaria la mitad ALTA
     * (siempre 0).  Se usa un uint16_t para que funcione en ambos ordenes. */
    uint16_t w = (uint16_t)(v & 0xffffu);
#ifdef CVS2_GUEST_BSWAP
    w = (uint16_t)((w >> 8) | (w << 8));
#endif
    memcpy(mem_ptr(a, 2), &w, 2);
}
static inline void wr32(uint32_t a, uint32_t v)
{
    if (plat_watch_addr && a >= plat_watch_addr && a < plat_watch_addr + plat_watch_size)
        plat_watch_wr32(a, v);
#ifdef CVS2_GUEST_BSWAP
    v = __builtin_bswap32(v);
#endif
    memcpy(mem_ptr(a, 4), &v, 4);
}
static inline void wr64(uint32_t a, uint64_t v)
{
#ifdef CVS2_WATCH_ALL
    if (plat_watch_addr && a >= plat_watch_addr && a < plat_watch_addr + plat_watch_size)
        plat_watch_wr32(a, (uint32_t)v);
#endif
#ifdef CVS2_GUEST_BSWAP
    v = __builtin_bswap64(v);
#endif
    memcpy(mem_ptr(a, 8), &v, 8);
}

/* R5900: los GPR son de 128 bits.  r[] guarda los 64 bajos y rh[] los 64
   altos; las operaciones de 64 bits extienden el signo al registro completo. */
static inline void setreg(int n, uint64_t v)
{
    if (!n) return;
    r[n] = v;
    rh[n] = (uint64_t)((int64_t)v >> 63);
}

static inline uint64_t gse32(uint32_t v) { return (uint64_t)(int64_t)(int32_t)v; }
static inline uint64_t gse16(uint32_t v) { return (uint64_t)(int64_t)(int16_t)(v & 0xffffu); }
static inline uint64_t gse8(uint32_t v)  { return (uint64_t)(int64_t)(int8_t)(v & 0xffu); }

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
    if (k == 0) *p = gse32(v); else *p = (*p & 0xffffffff00000000ULL) | v;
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
    lo = gse32((uint32_t)p); hi = gse32((uint32_t)(p >> 32));
}
static inline void multu32(uint32_t a, uint32_t b)
{
    uint64_t p = (uint64_t)a * (uint64_t)b;
    lo = gse32((uint32_t)p); hi = gse32((uint32_t)(p >> 32));
}
static inline void div32(uint32_t a, uint32_t b)
{
    int32_t x = (int32_t)a, y = (int32_t)b;
    if (y == 0) { lo = (x >= 0) ? 0xffffffffffffffffULL : 0; hi = gse32(a); return; }
    lo = gse32((uint32_t)(x / y)); hi = gse32((uint32_t)(x % y));
}
static inline void divu32(uint32_t a, uint32_t b)
{
    if (b == 0) { lo = 0xffffffffffffffffULL; hi = gse32(a); return; }
    lo = gse32(a / b); hi = gse32(a % b);
}
static inline void mult1_32(uint32_t a, uint32_t b)
{
    int64_t p = (int64_t)(int32_t)a * (int64_t)(int32_t)b;
    lo1 = gse32((uint32_t)p); hi1 = gse32((uint32_t)(p >> 32));
}
static inline void div1_32(uint32_t a, uint32_t b)
{
    int32_t x = (int32_t)a, y = (int32_t)b;
    if (y == 0) { lo1 = (x >= 0) ? 0xffffffffffffffffULL : 0; hi1 = gse32(a); return; }
    lo1 = gse32((uint32_t)(x / y)); hi1 = gse32((uint32_t)(x % y));
}
static inline void divu1_32(uint32_t a, uint32_t b)
{
    if (b == 0) { lo1 = 0xffffffffffffffffULL; hi1 = gse32(a); return; }
    lo1 = gse32(a / b); hi1 = gse32(a % b);
}

/* FPU del EE: sin inf/NaN (exponente 255 = numero maximo), denormales a cero.
 * Lectura y escritura normalizan, para que 1/0, 0/0 o sqrt(-x) den ±FLT_MAX como en PS2. */
static inline float ff(uint32_t u)
{
    float f;
    uint32_t e = u & 0x7f800000u;
    if (e == 0x7f800000u) u = (u & 0x80000000u) | 0x7f7fffffu;
    else if (e == 0) u &= 0x80000000u;
    memcpy(&f, &u, 4);
    return f;
}
static inline uint32_t fb(float f)
{
    uint32_t u, e;
    memcpy(&u, &f, 4);
    e = u & 0x7f800000u;
    if (e == 0x7f800000u) return (u & 0x80000000u) | 0x7f7fffffu;
    if (e == 0) return u & 0x80000000u;
    return u;
}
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
