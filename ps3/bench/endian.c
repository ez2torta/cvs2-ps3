/*
 * Benchmark de orden de bytes para la PPU de PS3 (ADR 0001).
 *
 * Mide lecturas y escrituras de 32 bits sobre 64 MB:
 *   lwz      -> acceso nativo big-endian (referencia)
 *   lwbrx    -> acceso con swap (capa de memoria del guest)
 *   bswap    -> lwz + __builtin_bswap32 (alternativa portable)
 *
 * Compilar:  ppu-gcc -O2 -m64 -o endian ps3/bench/endian.c
 * Ejecutar:  ./endian            (en PS3 real o RPCS3)
 *
 * En x86 compila igual y sirve de prueba de humo, pero el resultado no
 * representa a la PPU (x86 ya es little-endian).
 */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#if defined(__PPU__)
#include <malloc.h>
#endif

#define MB 64
#define N  (MB * 1024 * 1024 / 4)
#define ROUNDS 5

static volatile uint32_t sink;

#if defined(__PPU__) || defined(__powerpc__) || defined(__powerpc64__)
static inline uint64_t tb_read(void)
{
    uint64_t t;
    __asm__ volatile ("mftb %0" : "=r"(t));
    return t;
}
static inline uint32_t lwz(const uint32_t *p)
{
    uint32_t v;
    __asm__ volatile ("lwz %0,0(%1)" : "=r"(v) : "r"(p) : "memory");
    return v;
}
static inline uint32_t lwbrx(const uint32_t *p)
{
    uint32_t v;
    __asm__ volatile ("lwbrx %0,0,%1" : "=r"(v) : "r"(p) : "memory");
    return v;
}
static inline void stw(uint32_t *p, uint32_t v)
{
    __asm__ volatile ("stw %0,0(%1)" :: "r"(v), "r"(p) : "memory");
}
static inline void stwbrx(uint32_t *p, uint32_t v)
{
    __asm__ volatile ("stwbrx %0,0,%1" :: "r"(v), "r"(p) : "memory");
}
#else
#include <time.h>
static inline uint64_t tb_read(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + ts.tv_nsec;
}
static inline uint32_t lwz(const uint32_t *p)    { return *p; }
static inline uint32_t lwbrx(const uint32_t *p)  { uint32_t v; memcpy(&v, p, 4); return __builtin_bswap32(v); }
static inline void stw(uint32_t *p, uint32_t v)  { *p = v; }
static inline void stwbrx(uint32_t *p, uint32_t v){ v = __builtin_bswap32(v); memcpy(p, &v, 4); }
#endif

static uint32_t *alloc_buf(size_t bytes)
{
#if defined(__PPU__)
    void *p = memalign(128, bytes);   /* newlib de PSL1GHT */
#else
    void *p = NULL;
    if (posix_memalign(&p, 128, bytes) != 0) p = NULL;
#endif
    if (!p) {
        fprintf(stderr, "no se pudo reservar %zu bytes alineados\n", bytes);
        exit(1);
    }
    memset(p, 0xa5, bytes);
    return (uint32_t *)p;
}

static double ns_per_word(uint64_t ticks, uint64_t hz, size_t n)
{
    double ns = (double)ticks * 1e9 / (double)hz;
    return ns / (double)n;
}

int main(void)
{
    const size_t words = (size_t)N;
    uint32_t *a = alloc_buf((size_t)MB * 1024 * 1024);
    uint32_t *b = alloc_buf((size_t)MB * 1024 * 1024);
    uint64_t hz;
    double r_lwz = 1e30, r_brx = 1e30, r_c = 1e30;
    double w_lwz = 1e30, w_brx = 1e30;
    int r;

#if defined(__PPU__) || defined(__powerpc__) || defined(__powerpc64__)
    /* 79,8 MHz en retail; se lee del timebase para no depender de sysGetTimebaseFrequency. */
    hz = 79800000.0;
#else
    hz = 1000000000.0; /* tb_read ya devuelve ns en x86 */
#endif

    for (r = 0; r < ROUNDS; r++) {
        uint64_t t0, t1;
        uint32_t s = 0, i;

        t0 = tb_read();
        for (i = 0; i < words; i++) s += lwz(a + i);
        t1 = tb_read();
        sink = s;
        if (ns_per_word(t1 - t0, hz, words) < r_lwz) r_lwz = ns_per_word(t1 - t0, hz, words);

        t0 = tb_read();
        s = 0;
        for (i = 0; i < words; i++) s += lwbrx(a + i);
        t1 = tb_read();
        sink = s;
        if (ns_per_word(t1 - t0, hz, words) < r_brx) r_brx = ns_per_word(t1 - t0, hz, words);

        t0 = tb_read();
        s = 0;
        for (i = 0; i < words; i++) s += __builtin_bswap32(a[i]);
        t1 = tb_read();
        sink = s;
        if (ns_per_word(t1 - t0, hz, words) < r_c) r_c = ns_per_word(t1 - t0, hz, words);

        t0 = tb_read();
        for (i = 0; i < words; i++) stw(b + i, i);
        t1 = tb_read();
        if (ns_per_word(t1 - t0, hz, words) < w_lwz) w_lwz = ns_per_word(t1 - t0, hz, words);

        t0 = tb_read();
        for (i = 0; i < words; i++) stwbrx(b + i, i);
        t1 = tb_read();
        if (ns_per_word(t1 - t0, hz, words) < w_brx) w_brx = ns_per_word(t1 - t0, hz, words);
    }

    printf("endianness bench: %d MB, %zu palabras, mejor de %d rondas\n", MB, words, ROUNDS);
    printf("  leer   lwz      %8.3f ns/palabra\n", r_lwz);
    printf("  leer   lwbrx    %8.3f ns/palabra  (%.2fx lwz)\n", r_brx, r_brx / r_lwz);
    printf("  leer   bswap32  %8.3f ns/palabra  (%.2fx lwz)\n", r_c, r_c / r_lwz);
    printf("  escribir stw    %8.3f ns/palabra\n", w_lwz);
    printf("  escribir stwbrx %8.3f ns/palabra  (%.2fx stw)\n", w_brx, w_brx / w_lwz);
#if defined(__PPU__)
    printf("ADR 0001: %s (umbral 2.00x)\n",
           (r_brx / r_lwz <= 2.0 && w_brx / w_lwz <= 2.0) ? "PASA" : "REVISAR");
#else
    printf("nota: en x86 el resultado no es representativo; ejecutar en la PPU\n");
#endif

    free(a);
    free(b);
    return 0;
}
